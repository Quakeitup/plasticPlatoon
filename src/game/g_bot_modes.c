/* Team decisions run together, twice a second. Orders supply destinations to
 * the existing movement planner. They never confer sight or permission to fire. */
#include "header/local.h"
#include "header/bot_combat.h"
#include "header/bot_graph.h"
#include "header/bot_modes.h"
#include <float.h>

typedef struct
{
	vec3_t trail;
	int next_sample, seen_until;
} human_track_t;

/* Indexed by client edict number, with zero reserved for no target. */
static human_track_t tracks[MAX_CLIENTS + 1];
static bot_order_t orders[MAX_CLIENTS + 1];
static struct
{
	int attacker, until;
} calls[MAX_CLIENTS + 1];
/* A sweep has a fixed destination for its duration. Only a sighting
 * or a sound can turn it into a chase. */
static struct
{
	vec3_t point;
	int next, until;
} patrols[MAX_CLIENTS + 1];
static int next_update, forage_until;

static qboolean
Active(const edict_t *p)
{
	return p->inuse && p->client && p->client->pers.connected && !p->client->resp.spectator &&
		!p->client->pers.spectator && !p->deadflag && p->health > 0;
}

static float
Distance(const vec3_t a, const vec3_t b)
{
	vec3_t d;
	VectorSubtract(a, b, d);
	return VectorLength(d);
}

void
BotOrders_Reset(void)
{
	memset(tracks, 0, sizeof(tracks));
	memset(calls, 0, sizeof(calls));
	memset(orders, 0, sizeof(orders));
	memset(patrols, 0, sizeof(patrols));
	forage_until = level.framenum + 40;
	next_update = 0;
}

void
BotOrders_Forget(edict_t *ent)
{
	int n = ent - g_edicts;
	if (n < 1 || n > game.maxclients) return;
	memset(&tracks[n], 0, sizeof(tracks[n]));
	memset(&orders[n], 0, sizeof(orders[n]));
	calls[n].until = 0;
	patrols[n].next = patrols[n].until = 0;
	for (int i = 1; i <= game.maxclients; ++i)
		if (calls[i].attacker == n) calls[i].until = 0;
	next_update = 0;
}

/* A short call for help tells the team who hit a teammate. It never
 * supplies the attacker's position or lets a bot shoot without sight. */
void
BotOrders_Hit(edict_t *victim, edict_t *attacker)
{
	if (!DM_IsTeamMatch() || !attacker || !attacker->client || attacker == victim ||
		OnSameTeam(victim, attacker)) return;
	int n = victim - g_edicts, enemy = attacker - g_edicts;
	if (n < 1 || n > game.maxclients || enemy < 1 || enemy > game.maxclients) return;
	calls[n].attacker = enemy;
	calls[n].until = level.framenum + 25;
}

const bot_order_t *
BotOrders_Get(const edict_t *bot)
{
	return &orders[bot - g_edicts];
}

static void
Assign(int slot, bot_role_t role, const vec3_t destination, float radius, int focus)
{
	bot_order_t *order = &orders[slot];
	order->role = role;
	order->radius = radius;
	order->focus = focus;
	VectorCopy(destination, order->point);
}

/* Pick an actual standing position near a desired offset. A sparse or
 * unlearned map falls back to the anchor, never an arbitrary point in a wall. */
static const float *
Nearby(const vec3_t anchor, float angle, float radius)
{
	vec3_t ideal;
	VectorSet(ideal, anchor[0] + radius * cosf(angle), anchor[1] + radius * sinf(angle), anchor[2]);
	float best = radius * .85f;
	const float *choice = anchor;
	for (int i = 0; i < GRAPH_MAX_NODES; i++)
	{
		const float *node = BotGraph_Node(i);
		if (!node) break;
		if (fabsf(node[2] - anchor[2]) > 72) continue;
		float d = Distance(ideal, node);
		if (d < best)
		{
			best = d;
			choice = node;
		}
	}
	return choice;
}

void
BotOrders_Sighting(edict_t *bot, int enemy)
{
	if (dm_match_mode != MATCH_ZOMBIES || !bot->client->deathmatch_round.infected ||
		enemy < 1 || enemy > game.maxclients) return;
	edict_t *p = &g_edicts[enemy];
	if (!Active(p) || !p->client->deathmatch_round.in_round || p->client->deathmatch_round.infected) return;
	VectorCopy(p->s.origin, tracks[enemy].trail);
	tracks[enemy].seen_until = level.framenum + 25;
}

/* A player can lead a group. In an all-bot round let one bot forage
 * and seek high ground while the others keep within supporting distance. */
static void
Survivors(const int *humans, int count, const bot_order_t *previous)
{
	for (int j = 0; j < count; ++j)
	{
		int n = humans[j];
		edict_t *bot = &g_edicts[n];
		if (!(bot->svflags & SVF_BOT)) continue;
		int leader = humans[0];
		float best = FLT_MAX;
		for (int k = 0; k < count; ++k)
		{
			int candidate = humans[k];
			edict_t *player = &g_edicts[candidate];
			if (player->svflags & SVF_BOT) continue;
			float cost = Distance(bot->s.origin, player->s.origin);
			if (previous[n].ally == candidate) cost -= 180;
			if (cost < best)
			{
				best = cost;
				leader = candidate;
			}
		}
		if (leader == n) continue;
		const float *anchor = g_edicts[leader].s.origin;
		orders[n].ally = leader;
		/* Hysteresis leaves room to collect nearby supplies and avoids
		 * constantly changing routes as the leader moves. */
		float leash = previous[n].role == BOT_REGROUP ? 155 : 245;
		if (Distance(bot->s.origin, anchor) > leash)
			Assign(n, BOT_REGROUP, anchor, 130, 0);
	}
}

/* Work from the same trail for both arrival estimates. A hunter out in
 * front can take a wider line or give its partner a moment to catch up
 * behind cover. Never delay a climb or wait for a distant respawn. */
static void
PackApproach(int slot, const bot_order_t *previous)
{
	bot_order_t *order = &orders[slot];
	edict_t *bot = &g_edicts[slot];
	if (order->role != BOT_HUNT || BotCombat_SkillOf(bot) < 2) return;
	vec3_t run;
	VectorSubtract(order->point, bot->s.origin, run);
	float distance = hypotf(run[0], run[1]);
	if (fabsf(run[2]) > 44 || distance < 180 || distance > 1100) return;

	int partner = 0;
	float nearest = 750;
	for (int j = 1; j <= game.maxclients; ++j)
	{
		if (j == slot || orders[j].focus != order->focus ||
			(orders[j].role != BOT_HUNT && orders[j].role != BOT_FLANK)) continue;
		float d = Distance(bot->s.origin, g_edicts[j].s.origin);
		if (d < nearest && fabsf(g_edicts[j].s.origin[2] - order->point[2]) <= 44)
		{
			partner = j;
			nearest = d;
		}
	}
	if (!partner) return;
	vec3_t other;
	VectorSubtract(order->point, g_edicts[partner].s.origin, other);
	float gap = hypotf(other[0], other[1]) - distance;
	/* Widen the angle they already have. Break a single-file tie by slot. */
	float cross = (run[0] * other[1] - run[1] * other[0]) / distance;
	int side = fabsf(cross) < 1 ? (slot < partner ? 1 : -1) : cross > 0 ? -1 : 1;
	if (DotProduct(run, other) > 0 && fabsf(cross) < 300)
		order->flank = side * (gap > 90 ? 225 : gap < -90 ? 75 : 155);

	if (previous->focus == order->focus) order->rally_until = previous->rally_until;
	if (!order->rally_until && gap > 140 && gap < 440 && distance > 280 && distance < 720 &&
		bot->groundentity && bot->waterlevel < 2)
	{
		vec3_t eye, target;
		VectorCopy(bot->s.origin, eye);
		VectorCopy(order->point, target);
		eye[2] += bot->viewheight;
		target[2] += 22;
		if (gi.trace(eye, NULL, NULL, target, bot, MASK_SOLID).fraction < 1)
			order->rally_until = level.framenum + Q_min(8, (int)(gap / 38));
	}
	if (gap < 80 && order->rally_until > level.framenum)
		order->rally_until = level.framenum;
	if (order->flank && distance > 310 && level.framenum >= order->rally_until)
	{
		float angle = atan2f(run[1], run[0]) - copysignf(M_PI / 2, order->flank);
		const float *point = Nearby(order->point, angle, 175);
		if (point != order->point)
			Assign(slot, BOT_FLANK, point, 72, order->focus);
	}
}

static void
Hunt(const bot_order_t *previous)
{
	int hunters[MAX_CLIENTS + 1] = {0};
	int humans[MAX_CLIENTS], count = 0;
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!Active(p) || (p->flags & FL_NOTARGET) ||
			!p->client->deathmatch_round.in_round || p->client->deathmatch_round.infected) continue;
		humans[count++] = i;
		human_track_t *track = &tracks[i];
		/* A periodic trail keeps a quiet, hidden player discoverable. Between
		 * samples the pack only knows the old location or a shared sighting. */
		if (level.framenum >= track->next_sample)
		{
			VectorCopy(p->s.origin, track->trail);
			track->next_sample = level.framenum + 35;
		}
	}
	if (!count) return;
	/* The last survivor's waypoint is public to the pack, even through walls. */
	if (count == 1)
	{
		int last = humans[0];
		VectorCopy(g_edicts[last].s.origin, tracks[last].trail);
		tracks[last].seen_until = level.framenum + 5;
	}
	Survivors(humans, count, previous);
	/* Estimate mutual cover from sampled positions, never live hidden players. */
	int support[MAX_CLIENTS + 1] = {0};
	for (int j = 0; j < count; ++j)
		for (int k = 0; k < j; ++k)
			if (Distance(tracks[humans[j]].trail, tracks[humans[k]].trail) < 360)
			{
				support[humans[j]]++;
				support[humans[k]]++;
			}
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *bot = &g_edicts[i];
		if (!Active(bot) || !(bot->svflags & SVF_BOT) || !bot->client->deathmatch_round.infected)
			continue;
		int enemy = 0;
		float best = 0;
		const float *goal = NULL;
		qboolean senses = Z_HasMutation(bot, MUT_UNNATURAL_SENSES);
		qboolean coordinated = BotCombat_SkillOf(bot) >= 2;
		for (int j = 0; j < count; j++)
		{
			int n = humans[j];
			human_track_t *track = &tracks[n];
			qboolean sighted = senses || level.framenum < track->seen_until;
			const float *point = senses ? g_edicts[n].s.origin : track->trail;
			/* Prefer a chase already underway to a slightly closer trail.
			 * A human one floor up can be a much longer run away. */
			float climb = Q_max(0, point[2] - bot->s.origin[2]);
			float cost = Distance(bot->s.origin, point) + climb;
			/* Prefer stragglers and reinforce a chase in twos or threes
			 * before starting a second one. */
			if (coordinated)
			{
				cost += 180 * Q_min(2, support[n]);
				if (hunters[n]) cost += 420 * Q_max(0, hunters[n] - 2) - 330;
			}
			else cost += 460 * hunters[n];
			if (sighted) cost -= 320;
			/* Keep following the pack's trail if every survivor is
			 * protected, but prefer a nearby vulnerable alternative. */
			if (DM_SpawnProtected(&g_edicts[n])) cost += 900;
			if (previous[i].focus == n) cost -= 160;
			if (!enemy || cost < best)
			{
				enemy = n;
				goal = point;
				best = cost;
			}
		}
		int pack = hunters[enemy]++;
		float distance = Distance(bot->s.origin, goal);
		/* First hunter closes directly. Others approach from different sides.
		 * Once on a cold trail, search nearby corners and then check back. */
		if (!senses && distance < 100 && tracks[enemy].seen_until <= level.framenum)
		{
			int sweep = level.framenum / 25;
			Assign(i, BOT_SWEEP, Nearby(goal, (sweep + i) * 2.4f, 145), 48, enemy);
		}
		/* A flank on a different shelf can have no connection to the
		 * survivor. Keep the actual landing as the goal during an ascent. */
		else if (!coordinated && pack && distance > 310 && goal[2] < bot->s.origin[2] + 64)
			Assign(i, BOT_FLANK, Nearby(goal, pack * 2.4f, 175), 72, enemy);
		else
			Assign(i, BOT_HUNT, goal, 56, enemy);
	}
	for (int i = 1; i <= game.maxclients; ++i)
		PackApproach(i, &previous[i]);
}

typedef struct
{
	int slots[MAX_CLIENTS], count;
} squad_t;

/* Assign the nearest available bot, retaining a small preference for the
 * current assignment so teammates passing each other don't swap jobs. */
static int
Nearest(squad_t *squad, const vec3_t point, bot_role_t role, const bot_order_t *previous)
{
	int at = 0;
	float best = 0;
	for (int i = 0; i < squad->count; ++i)
	{
		int n = squad->slots[i];
		float d = Distance(g_edicts[n].s.origin, point) - (previous[n].role == role ? 160 : 0);
		if (!i || d < best)
		{
			best = d;
			at = i;
		}
	}
	int slot = squad->slots[at];
	squad->slots[at] = squad->slots[--squad->count];
	return slot;
}

static void
Flags(squad_t squad, int team, const bot_match_t *state, const bot_order_t *previous)
{
	int enemy = team == PP_TEAM_GREEN ? PP_TEAM_RED : PP_TEAM_GREEN;
	const float *home = state->base[team], *ours = state->flag[team], *theirs = state->flag[enemy];
	edict_t *runner = state->carrier[enemy];
	int thief = state->carrier[team] ? (int)(state->carrier[team] - g_edicts) : 0;
	/* The carrier should never get assigned to escort itself. */
	for (int j = 0; j < squad.count; ++j)
	{
		int n = squad.slots[j];
		if (runner == &g_edicts[n])
		{
			squad.slots[j] = squad.slots[--squad.count];
			const float *goal = !DM_ModeValue(MR_CTF_AWAY) && !squad.count &&
				(thief || state->dropped[team]) ? ours : home;
			Assign(n, BOT_RETURN, goal, 32, thief);
			break;
		}
	}
	if (squad.count && (thief || state->dropped[team]))
	{
		bot_role_t role = thief ? BOT_INTERCEPT : BOT_RECOVER;
		int n = Nearest(&squad, ours, role, previous);
		Assign(n, role, ours, thief ? 68 : 32, thief);
	}
	if (!squad.count) return;
	if (runner)
	{
		int n = Nearest(&squad, theirs, BOT_ESCORT, previous);
		float toward_home = atan2f(home[1] - theirs[1], home[0] - theirs[0]);
		Assign(n, BOT_ESCORT, Nearby(theirs, toward_home, 110), 112, thief);
	}
	else
	{
		int n = Nearest(&squad, theirs, BOT_STEAL, previous);
		Assign(n, BOT_STEAL, theirs, 32, thief);
	}
	if (squad.count && !thief && !state->dropped[team])
	{
		int n = Nearest(&squad, home, BOT_DEFEND, previous);
		float angle = atan2f(theirs[1] - home[1], theirs[0] - home[0]);
		Assign(n, BOT_DEFEND, Nearby(home, angle, 160), 80, 0);
	}
	for (int j = 0; j < squad.count; j++)
	{
		int n = squad.slots[j];
		if (thief) Assign(n, BOT_INTERCEPT, ours, 68, thief);
		else if (runner) Assign(n, BOT_ESCORT, Nearby(theirs, n * 2.4f, 140), 108, 0);
		else Assign(n, BOT_STEAL, theirs, 32, 0);
	}
}

static int
HillArrivalRadius(void)
{
	return Q_min(78, DM_ModeValue(MR_HILL_RADIUS) - 24);
}

static void
Hill(squad_t squad, int team, const bot_match_t *state, const bot_order_t *previous)
{
	if (!squad.count) return;
	int n = Nearest(&squad, state->hill, BOT_TAKE_HILL, previous);
	int radius = DM_ModeValue(MR_HILL_RADIUS);
	Assign(n, BOT_TAKE_HILL, state->hill, HillArrivalRadius(), 0);
	for (int j = 0; j < squad.count; ++j)
	{
		n = squad.slots[j];
		/* Keep a holder on the hill. Spread out in support once secure,
		 * and converge from different sides as soon as it is contested. */
		qboolean guard = state->controller == team;
		const float *point = Nearby(state->hill, j * 2.4f + team * M_PI, guard ? radius + 61 : Q_min(68, radius / 2));
		if (!guard && Distance(point, state->hill) > Q_min(92, radius - 32)) point = state->hill;
		Assign(n, guard ? BOT_GUARD_HILL : BOT_TAKE_HILL, point, guard ? 75 : Q_min(36, radius / 2), 0);
	}
}

static qboolean
OnPatrol(const edict_t *player)
{
	return Active(player) && (dm_match_mode != MATCH_SURVIVAL ||
		player->client->deathmatch_round.in_round);
}

/* Sweep different parts of the map between supply runs. Use standing
 * positions from the level survey or the mapper's starts on a sparse map.
 * No opponent positions are consulted, even in a last-player duel. */
static void
Sweep(int slot)
{
	const float *from = g_edicts[slot].s.origin;
	if (level.framenum < forage_until) return;
	if (level.framenum >= patrols[slot].next)
	{
		int count = 0;
		const float *choice = NULL;
		unsigned seed = slot * 2654435761u + (unsigned)level.framenum;
		for (int i = 0; i < GRAPH_MAX_NODES; ++i)
		{
			const float *point = BotGraph_Node(i);
			if (!point) break;
			if (Distance(point, from) < 380 || point[2] - from[2] > 280) continue;
			seed = seed * 1664525u + 1013904223u;
			if ((seed >> 8) % ++count == 0) choice = point;
		}
		if (!choice)
		{
			edict_t *spot = NULL;
			while ((spot = G_Find(spot, FOFS(classname), "info_player_deathmatch")))
			{
				if (Distance(spot->s.origin, from) < 200) continue;
				seed = seed * 1664525u + 1013904223u;
				if ((seed >> 8) % ++count == 0) choice = spot->s.origin;
			}
		}
		patrols[slot].next = level.framenum + 30;
		if (!choice) return;
		VectorCopy(choice, patrols[slot].point);
		patrols[slot].until = level.framenum + 90;
		patrols[slot].next = patrols[slot].until + (dm_match_mode == MATCH_SURVIVAL ? 35 : 65);
	}
	if (level.framenum >= patrols[slot].until) return;
	if (Distance(from, patrols[slot].point) <= 110)
	{
		/* Look around for one second, then head out for supplies. */
		patrols[slot].until = Q_min(patrols[slot].until, level.framenum + 10);
		patrols[slot].next = Q_min(patrols[slot].next, level.framenum + 45);
	}
	Assign(slot, BOT_SWEEP, patrols[slot].point, 96, 0);
}

/* Form disjoint pairs, giving people first choice of a nearby wingman.
 * Keep existing pairs together as they cross other groups. Calls for help
 * are resolved first and may temporarily split up a pair. */
static void
Patrol(const bot_order_t *previous)
{
	qboolean paired[MAX_CLIENTS + 1] = {0};
	qboolean teams = DM_IsTeamMatch();
	for (int pass = 0; pass < 2; ++pass)
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *leader = &g_edicts[i];
		if (paired[i] || !OnPatrol(leader) || orders[i].role != BOT_FREE ||
			!!(leader->svflags & SVF_BOT) != pass) continue;
		if (pass) Sweep(i);
		if (!teams) continue;
		int follower = 0;
		float best = FLT_MAX;
		for (int j = 1; j <= game.maxclients; ++j)
		{
			edict_t *bot = &g_edicts[j];
			if (j == i || paired[j] || !(bot->svflags & SVF_BOT) ||
				!OnPatrol(bot) || orders[j].role != BOT_FREE || !OnSameTeam(leader, bot)) continue;
			float d = Distance(leader->s.origin, bot->s.origin);
			if (previous[j].ally == i) d -= 320;
			if (d < best)
			{
				best = d;
				follower = j;
			}
		}
		if (!follower) continue;
		paired[i] = paired[follower] = true;
		orders[follower].ally = i;
		float leash = previous[follower].role == BOT_REGROUP ? 150 : 260;
		if (Distance(leader->s.origin, g_edicts[follower].s.origin) > leash)
			Assign(follower, BOT_REGROUP, leader->s.origin, 120, 0);
		else if (orders[i].role == BOT_SWEEP)
			Assign(follower, BOT_SWEEP, orders[i].point, 150, 0);
	}
}

static void
Survival(void)
{
	int living[PP_TEAM_COUNT] = {0};
	qboolean teams = DM_IsTeamMatch();
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (OnPatrol(p)) living[teams ? DM_PlayerTeam(p) : PP_TEAM_AUTO]++;
	}
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *bot = &g_edicts[i];
		if (!(bot->svflags & SVF_BOT) || !OnPatrol(bot)) continue;
		int side = teams ? DM_PlayerTeam(bot) : PP_TEAM_AUTO;
		int other = side == PP_TEAM_GREEN ? PP_TEAM_RED : PP_TEAM_GREEN;
		qboolean behind = teams && living[side] < living[other];
		orders[i].cautious = behind || bot->health * 2 < bot->max_health || (!teams && living[side] <= 2);
	}
}

/* Nearby teammates can cover a player under fire. Commit at most one free
 * bot to moving over. Flag and hill jobs always keep their destinations. */
static void
Support(void)
{
	for (int n = 1; n <= game.maxclients; ++n)
	{
		edict_t *ally = &g_edicts[n];
		if (calls[n].until <= level.framenum || !Active(ally)) continue;
		int enemy = calls[n].attacker;
		if (!Active(&g_edicts[enemy]) || OnSameTeam(ally, &g_edicts[enemy])) continue;
		float nearest = 700;
		int helper = 0;
		for (int i = 1; i <= game.maxclients; ++i)
		{
			edict_t *bot = &g_edicts[i];
			if (i == n || !(bot->svflags & SVF_BOT) || !Active(bot) || !OnSameTeam(ally, bot)) continue;
			float d = Distance(bot->s.origin, ally->s.origin);
			if (d > 700) continue;
			bot_order_t *o = &orders[i];
			if (o->role == BOT_ASSIST) continue;
			if (!o->ally || d < Distance(bot->s.origin, g_edicts[o->ally].s.origin))
			{
				o->ally = n;
				o->threat = enemy;
			}
			if (d < nearest && o->role == BOT_FREE && !o->cautious &&
				calls[i].until <= level.framenum)
			{
				nearest = d;
				helper = i;
			}
		}
		if (helper && nearest > 150)
		{
			orders[helper].ally = n;
			orders[helper].threat = enemy;
			Assign(helper, BOT_ASSIST, ally->s.origin, 120, 0);
		}
	}
}

void
BotOrders_Frame(void)
{
	if (level.framenum < next_update ||
		(dm_match_mode == MATCH_DEATHMATCH && !DM_IsTeamMatch())) return;
	next_update = level.framenum + 5;
	bot_order_t previous[MAX_CLIENTS + 1];
	memcpy(previous, orders, sizeof(previous));
	memset(orders, 0, sizeof(orders));
	bot_match_t state = {0};
	if (dm_match_mode != MATCH_DEATHMATCH && !DM_BotMatch(&state)) return;
	if (dm_match_mode == MATCH_ZOMBIES)
		Hunt(previous);
	else if (dm_match_mode == MATCH_SURVIVAL)
		Survival();
	else if (dm_match_mode != MATCH_DEATHMATCH)
	{
		squad_t teams[PP_TEAM_COUNT] = {0};
		for (int i = 1; i <= game.maxclients; i++)
		{
			edict_t *p = &g_edicts[i];
			if (!Active(p) || !(p->svflags & SVF_BOT)) continue;
			if (dm_match_mode == MATCH_HILL && !DM_IsTeamMatch())
				Assign(i, BOT_TAKE_HILL, state.hill, HillArrivalRadius(), 0);
			else
			{
				squad_t *team = &teams[DM_PlayerTeam(p)];
				team->slots[team->count++] = i;
			}
		}
		for (int t = PP_TEAM_GREEN; t <= PP_TEAM_RED; ++t)
		{
			if (dm_match_mode == MATCH_CTF) Flags(teams[t], t, &state, previous);
			else Hill(teams[t], t, &state, previous);
		}
	}
	if (DM_IsTeamMatch() && dm_match_mode != MATCH_ZOMBIES) Support();
	if (dm_match_mode == MATCH_SURVIVAL || dm_match_mode == MATCH_DEATHMATCH) Patrol(previous);
	if (gi.cvar("bot_combat_debug", "0", 0)->value)
	{
		static const char *roles[] = {"free", "hunt", "sweep", "flank", "steal", "return",
			"recover", "intercept", "escort", "defend", "take_hill", "guard_hill", "regroup", "cover", "assist"};
		for (int i = 1; i <= game.maxclients; ++i)
		{
			const bot_order_t *o = &orders[i];
			if (o->role && (o->role != previous[i].role || o->focus != previous[i].focus))
				gi.dprintf("bot_order t=%.1f slot=%d role=%s focus=%d goal=%.0f %.0f %.0f\n",
					level.time, i-1, roles[o->role], o->focus-1, o->point[0], o->point[1], o->point[2]);
		}
	}
}
