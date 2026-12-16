/* Server-owned objectives and rounds. Time is in 10 Hz game steps, never
 * network subframes. None of this state survives a change of map. */
#include "../header/local.h"
#include "../header/bot_modes.h"

pp_match_t dm_match_mode;

enum { HILL_TICKS = 600, FLAG_RETURN = 200, ROUND_BREAK = 40, ROUND_TICKS = 1800 };

typedef struct
{
	vec3_t position;
	edict_t *carrier;
	int return_at;
} flag_t;

static struct
{
	edict_t *base[PP_TEAM_COUNT];
	flag_t flags[PP_TEAM_COUNT];
	vec3_t sites[MAX_EDICTS];
	int site_items[MAX_EDICTS];
	int site_count, site, hill_color, control_ticks, controller;
	int phase, deadline, remaining;
	int win_sound, draw_sound, capture_sound;
	int winner; /* side or one-based client number, zero for a draw */
	edict_t *survivor, *last_infected;
	edict_t *first_zombie;
} match;

qboolean
DM_IsZombie(const edict_t *player)
{
	return dm_match_mode == MATCH_ZOMBIES && player && player->client &&
		player->client->deathmatch_round.infected;
}

/* Apply on every infected life. The player's saved human loadout stays intact. */
void
DM_ZombieSpawn(edict_t *player)
{
	gclient_t *client = player->client;
	int health = player == match.first_zombie ? 250 : 150;
	player->health = player->max_health = health;
	client->pers.health = client->pers.max_health = health;
	memset(client->pers.inventory, 0, sizeof(client->pers.inventory));
	client->pers.weapon = FindItem("Knife");
	client->pers.selected_item = ITEM_INDEX(client->pers.weapon);
	client->pers.inventory[client->pers.selected_item] = 1;
	client->deathmatch_round.ultimate_end = 0;
}

static qboolean
Playing(const edict_t *p)
{
	return p->inuse && p->client && p->client->pers.connected && !p->client->resp.spectator;
}

static qboolean
Alive(const edict_t *p)
{
	return Playing(p) && !p->deadflag && p->health > 0;
}

static float
DistanceSquared(const vec3_t a, const vec3_t b)
{
	vec3_t d;
	VectorSubtract(a, b, d);
	return DotProduct(d, d);
}

static qboolean
Touches(edict_t *p, vec3_t point, int radius, int height)
{
	vec3_t d;
	VectorSubtract(p->s.origin, point, d);
	return fabsf(d[2]) <= height && d[0]*d[0] + d[1]*d[1] <= radius*radius &&
		gi.trace(p->s.origin, vec3_origin, vec3_origin, point, p, MASK_SOLID).fraction == 1;
}

void
DM_ResetMode(void)
{
	memset(&match, 0, sizeof(match));
	BotOrders_Reset();
	int mode = deathmatch->value ? gi.cvar("sv_matchmode", "0", CVAR_SERVERINFO | CVAR_LATCH)->value : 0;
	dm_match_mode = mode >= 0 && mode < MATCH_COUNT ? mode : MATCH_DEATHMATCH;
	if (dm_match_mode == MATCH_CTF)
		match.capture_sound = gi.soundindex(PP_FLAG_CAPTURE_SOUND);
	else if (dm_match_mode == MATCH_SURVIVAL || dm_match_mode == MATCH_ZOMBIES)
	{
		match.win_sound = gi.soundindex(dm_match_mode == MATCH_ZOMBIES
				? PP_ZOMBIE_WIN_SOUND : PP_ROUND_WIN_SOUND);
		match.draw_sound = gi.soundindex(PP_ROUND_DRAW_SOUND);
	}
}

static void
ReturnFlag(pp_team_t team)
{
	flag_t *flag = &match.flags[team];
	flag->return_at = 0;
	flag->carrier = NULL;
	VectorCopy(match.base[team]->s.origin, flag->position);
}

/* Use the most widely separated starts. Rotate sides between Survival
 * rounds so that the same team doesn't always get the stronger position. */
static void
ChooseBases(void)
{
	float best = 0;
	edict_t *a = NULL, *b;
	while ((a = G_Find(a, FOFS(classname), "info_player_deathmatch")))
	{
		b = a;
		while ((b = G_Find(b, FOFS(classname), "info_player_deathmatch")))
		{
			float distance = DistanceSquared(a->s.origin, b->s.origin);
			if (distance > best)
			{
				best = distance;
				match.base[PP_TEAM_GREEN] = a;
				match.base[PP_TEAM_RED] = b;
			}
		}
	}
	if (best)
	{
		ReturnFlag(PP_TEAM_GREEN);
		ReturnFlag(PP_TEAM_RED);
	}
}

edict_t *
DM_TeamSpawn(edict_t *ent)
{
	if (dm_match_mode == MATCH_CTF || (dm_match_mode == MATCH_SURVIVAL && DM_IsTeamMatch()))
		return match.base[DM_PlayerTeam(ent)];
	return NULL;
}

static void
HillSites(void)
{
	/* Snapshot placed pickups after droptofloor. Ignore death drops, and keep
	 * the position even while the original item is waiting to respawn. */
	for (int i = game.maxclients + 1; i < globals.num_edicts && match.site_count < MAX_EDICTS; ++i)
	{
		edict_t *item = &g_edicts[i];
		if (!item->inuse || !item->item || !(item->item->flags & IT_WEAPON) ||
			(item->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)) ||
			!item->classname || strncmp(item->classname, "weapon_", 7))
			continue;
		match.site_items[match.site_count] = ITEM_INDEX(item->item);
		VectorCopy(item->s.origin, match.sites[match.site_count]);
		match.site_count++;
	}
	if (match.site_count < 2)
	{
		edict_t *spot = NULL;
		while (match.site_count < MAX_EDICTS && (spot = G_Find(spot, FOFS(classname), "info_player_deathmatch")))
		{
			VectorCopy(spot->s.origin, match.sites[match.site_count]);
			match.site_count++;
		}
	}
	match.site = -1;
}

static void
HillFrame(void)
{
	if (!match.site_count)
		return;
	if (level.framenum >= match.deadline)
	{
		int count = match.site_count;
		int next = (unsigned)randk() % (count > 1 && match.site >= 0 ? count - 1 : count);
		if (match.site >= 0 && count > 1 && next >= match.site) ++next;
		match.site = next;
		match.deadline = level.framenum + HILL_TICKS;
		match.control_ticks = match.controller = 0;
		int index = match.site_items[next];
		gi.bprintf(PRINT_HIGH, "New hill at %s. Hold it for points.\n",
			index ? itemlist[index].pickup_name : "a player start");
	}
	qboolean teams = DM_IsTeamMatch();
	int owner = 0;
	edict_t *holder = NULL;
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!Alive(p) || !Touches(p, match.sites[match.site], HILL_RADIUS, 80))
			continue;
		int side = teams ? (int)DM_PlayerTeam(p) : i;
		if (!side) continue;
		if (owner && side != owner)
		{
			owner = -1;
			break;
		}
		owner = side;
		holder = p;
	}
	match.hill_color = owner < 0 ? HILL_CONTESTED : !owner ? HILL_OPEN :
		teams && owner == PP_TEAM_RED ? HILL_RED : HILL_GREEN;
	if (match.controller != owner)
		match.control_ticks = 0;
	match.controller = owner;
	if (owner > 0 && ++match.control_ticks == 10)
	{
		match.control_ticks = 0;
		if (!teams)
			DM_AddPoints(holder, 1);
		else
		{
			DM_AddTeamPoint(owner);
			for (int i = 1; i <= game.maxclients; ++i)
			{
				edict_t *p = &g_edicts[i];
				if (Alive(p) && (int)DM_PlayerTeam(p) == owner &&
					Touches(p, match.sites[match.site], HILL_RADIUS, 80))
					p->client->resp.score++;
			}
		}
	}
}

static void
DropFlag(edict_t *ent)
{
	for (int team = PP_TEAM_GREEN; team <= PP_TEAM_RED; ++team)
	{
		flag_t *flag = &match.flags[team];
		if (flag->carrier != ent) continue;
		flag->carrier = NULL;
		VectorCopy(ent->s.origin, flag->position);
		flag->return_at = level.framenum + FLAG_RETURN;
		gi.bprintf(PRINT_HIGH, "%s dropped the %s flag.\n", ent->client->pers.netname, PP_TeamColor(team));
	}
}

/* CheckDMRules starts awards music on this same frame in solo and team games. */
static void
PlayResultSound(int sound)
{
	if (DM_TimeLimitHit() || DM_ScoreLimitHit())
		return;
	gi.sound(world, CHAN_VOICE | CHAN_RELIABLE, sound, 0.9f, ATTN_NONE, 0);
}

static void
FlagFrame(void)
{
	for (int team = PP_TEAM_GREEN; team <= PP_TEAM_RED; ++team)
	{
		flag_t *flag = &match.flags[team];
		if (flag->carrier)
		{
			if (!Alive(flag->carrier) || (int)DM_PlayerTeam(flag->carrier) == team)
				DropFlag(flag->carrier);
			else
				VectorCopy(flag->carrier->s.origin, flag->position);
		}
		if (flag->return_at && level.framenum >= flag->return_at)
		{
			ReturnFlag(team);
			gi.bprintf(PRINT_HIGH, "The %s flag returned.\n", PP_TeamColor(team));
		}
	}
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!Alive(p)) continue;
		pp_team_t team = DM_PlayerTeam(p);
		if (!team) continue;
		pp_team_t enemy = team == PP_TEAM_GREEN ? PP_TEAM_RED : PP_TEAM_GREEN;
		flag_t *ours = &match.flags[team], *theirs = &match.flags[enemy];
		if (!theirs->carrier && Touches(p, theirs->position, 48, 64))
		{
			theirs->carrier = p;
			theirs->return_at = 0;
			VectorCopy(p->s.origin, theirs->position);
			p->client->spawn_protect_framenum = 0;
			gi.bprintf(PRINT_HIGH, "%s took the %s flag!\n", p->client->pers.netname, PP_TeamColor(enemy));
		}
		if (ours->carrier || !Touches(p, ours->position, 48, 64)) continue;
		if (ours->return_at)
		{
			ReturnFlag(team);
			gi.bprintf(PRINT_HIGH, "%s returned the %s flag.\n", p->client->pers.netname, PP_TeamColor(team));
		}
		if (theirs->carrier == p && Touches(p, ours->position, 48, 64))
		{
			ReturnFlag(enemy);
			DM_AddPoints(p, 1);
			PlayResultSound(match.capture_sound);
			gi.bprintf(PRINT_HIGH, "%s captured for %s!\n", p->client->pers.netname, PP_TeamColor(team));
		}
	}
}

void
DM_ModeLeave(edict_t *ent)
{
	BotOrders_Forget(ent);
	if (dm_match_mode == MATCH_CTF) DropFlag(ent);
	ent->client->deathmatch_round.in_round = false;
	ent->client->deathmatch_round.infected = false;
	if (match.survivor == ent) match.survivor = NULL;
	if (match.last_infected == ent) match.last_infected = NULL;
	if (match.first_zombie == ent) match.first_zombie = NULL;
}

void
DM_ModeDeath(edict_t *ent, edict_t *attacker)
{
	BotOrders_Forget(ent);
	if (dm_match_mode == MATCH_CTF) DropFlag(ent);
	if (dm_match_mode != MATCH_ZOMBIES || match.phase != ROUND_LIVE) return;
	deathmatch_round_t *r = &ent->client->deathmatch_round;
	if (r->in_round && !r->infected)
	{
		match.last_infected = ent;
		r->infected = true;
		if (attacker && attacker != ent && Playing(attacker) && attacker->client->deathmatch_round.infected)
		{
			attacker->client->deathmatch_round.infections++;
			gi.bprintf(PRINT_HIGH, "%s infected %s!\n", attacker->client->pers.netname, ent->client->pers.netname);
		}
		else
			gi.bprintf(PRINT_HIGH, "%s turned into a zombie.\n", ent->client->pers.netname);
	}
}

qboolean
DM_WaitForRound(edict_t *ent)
{
	if (match.phase != ROUND_LIVE || ent->client->deathmatch_round.in_round ||
		ent->client->pers.spectator) return false;
	if (dm_match_mode == MATCH_ZOMBIES)
	{
		/* Joining mid-round must never create extra survivors. */
		ent->client->deathmatch_round.infected = true;
		ent->client->deathmatch_round.in_round = true;
	}
	return dm_match_mode == MATCH_SURVIVAL;
}

static void
StartRound(int count)
{
	BotOrders_Reset();
	qboolean zombies = dm_match_mode == MATCH_ZOMBIES;
	int first = zombies ? (int)((unsigned)randk() % count) : -1;
	match.phase = ROUND_LIVE;
	match.first_zombie = NULL;
	match.survivor = match.last_infected = NULL;
	match.winner = 0;
	match.deadline = level.framenum + ROUND_TICKS;
	match.remaining = count - zombies;
	if (DM_IsTeamMatch())
	{
		if (!match.base[PP_TEAM_GREEN]) ChooseBases();
		else
		{
			edict_t *tmp = match.base[PP_TEAM_GREEN];
			match.base[PP_TEAM_GREEN] = match.base[PP_TEAM_RED];
			match.base[PP_TEAM_RED] = tmp;
		}
	}
	/* Vacate the old positions together before placing either side. */
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!Playing(p)) continue;
		PP_RemoveOwnedMines(p);
		PP_ClearOwnedMortars(p);
		gi.unlinkentity(p);
		p->health = 0;
		p->client->deathmatch_round.streak = 0;
		p->client->deathmatch_round.ultimate_end = 0;
		p->client->deathmatch_round.in_round = true;
		p->client->deathmatch_round.infected = first == 0;
		if (first == 0) match.first_zombie = p;
		else if (zombies && match.remaining == 1) match.survivor = p;
		--first;
	}
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!Playing(p)) continue;
		PutClientInServer(p);
		p->s.event = EV_PLAYER_TELEPORT;
		if (p->client->deathmatch_round.infected)
			gi.bprintf(PRINT_HIGH, "%s is the first zombie!\n", p->client->pers.netname);
	}
	gi.bprintf(PRINT_HIGH, "%s round started.\n", PP_MatchName(dm_match_mode));
}

static void
EndRound(int result)
{
	match.phase = ROUND_OVER;
	match.winner = result;
	match.deadline = level.framenum + ROUND_BREAK;
	match.survivor = NULL;
	PlayResultSound(result ? match.win_sound : match.draw_sound);
}

static void
FinishZombieRound(int side)
{
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!Playing(p) || !p->client->deathmatch_round.in_round) continue;
		/* The last conversion ends the round before the victim can join
		 * the winning side. Zombies waiting to respawn still get credit. */
		if (side == ZOMBIE_WIN_INFECTED ? DM_IsZombie(p) && p != match.last_infected :
			!DM_IsZombie(p) && Alive(p))
			DM_AddPoints(p, 1);
	}
	gi.bprintf(PRINT_HIGH, "%s win the round!\n",
		side == ZOMBIE_WIN_INFECTED ? "Zombies" : "Survivors");
	EndRound(side);
}

static void
FinishRound(edict_t *winner)
{
	if (!winner)
		gi.bprintf(PRINT_HIGH, "Round drawn.\n");
	else if (DM_IsTeamMatch())
	{
		pp_team_t side = DM_PlayerTeam(winner);
		DM_AddTeamPoint(side);
		for (int i = 1; i <= game.maxclients; ++i)
		{
			edict_t *p = &g_edicts[i];
			if (Playing(p) && p->client->deathmatch_round.in_round && DM_PlayerTeam(p) == side)
				p->client->resp.score++;
		}
		gi.bprintf(PRINT_HIGH, "The %s team wins the round!\n", PP_TeamColor(side));
	}
	else
	{
		DM_AddPoints(winner, 1);
		gi.bprintf(PRINT_HIGH, "%s wins the round!\n", winner->client->pers.netname);
	}
	EndRound(!winner ? 0 : DM_IsTeamMatch() ? (int)DM_PlayerTeam(winner) : (int)(winner - g_edicts));
}

static void
RoundFrame(void)
{
	qboolean zombies = dm_match_mode == MATCH_ZOMBIES;
	int count = 0, sides = 0, alive = 0, living_sides = 0, infected = 0;
	edict_t *last = NULL;
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!Playing(p)) continue;
		count++;
		int side = DM_PlayerTeam(p);
		sides |= 1 << side;
		if (!p->client->deathmatch_round.in_round) continue;
		if (p->client->deathmatch_round.infected)
			infected++;
		else if (Alive(p))
		{
			alive++;
			living_sides |= 1 << side;
			last = p;
		}
	}
	const int both = (1 << PP_TEAM_GREEN) | (1 << PP_TEAM_RED);
	if (match.phase == ROUND_LIVE)
	{
		match.remaining = alive;
		if (zombies)
		{
			match.survivor = alive == 1 ? last : NULL;
			if (count < 2 || !infected || (!alive && !match.last_infected))
				FinishRound(NULL); /* a side left the game */
			else if (!alive)
				FinishZombieRound(ZOMBIE_WIN_INFECTED);
			else if (level.framenum >= match.deadline)
				FinishZombieRound(ZOMBIE_WIN_SURVIVORS);
			match.last_infected = NULL;
			return;
		}
		else if (DM_IsTeamMatch() ? (living_sides & both) != both : alive <= 1)
			FinishRound(last);
		if (match.phase == ROUND_LIVE && level.framenum >= match.deadline)
			FinishRound(NULL);
		return;
	}
	if (count < 2 || (DM_IsTeamMatch() && (sides & both) != both))
	{
		match.phase = ROUND_WAITING;
		match.deadline = 0;
	}
	else if (match.phase == ROUND_WAITING)
	{
		match.phase = ROUND_COUNTDOWN;
		match.deadline = level.framenum + 30;
	}
	else if (level.framenum >= match.deadline)
		StartRound(count);
}

void
DM_ModeFrame(void)
{
	if (dm_match_mode == MATCH_DEATHMATCH) return;
	/* Set bases during map setup, before the first player spawns. Wait
	 * for pickup floor traces before collecting hill sites. */
	if (dm_match_mode != MATCH_CTF && level.framenum < 3) return;
	if (dm_match_mode == MATCH_HILL)
	{
		if (!match.site_count) HillSites();
		if (match.site_count) { HillFrame(); return; }
	}
	else if (dm_match_mode == MATCH_CTF)
	{
		if (!match.base[PP_TEAM_GREEN]) ChooseBases();
		if (match.base[PP_TEAM_GREEN]) { FlagFrame(); return; }
	}
	else
	{
		RoundFrame();
		return;
	}
	gi.bprintf(PRINT_HIGH, "Map lacks objective starts. Playing Deathmatch.\n");
	dm_match_mode = MATCH_DEATHMATCH;
}

static void
WritePoint(short *dest, const vec3_t point)
{
	for (int i = 0; i < 3; ++i) dest[i] = (short)lroundf(point[i]);
}

void
DM_ModeStats(edict_t *ent)
{
	short *stats = ent->client->ps.stats;
	stats[STAT_MATCH_MODE] = dm_match_mode;
	if (dm_match_mode == MATCH_DEATHMATCH || level.intermissiontime) return;
	stats[STAT_OBJECTIVE_TIME] = Q_max(0, (match.deadline - level.framenum + 9) / 10);
	if (dm_match_mode == MATCH_HILL && match.site_count)
	{
		stats[STAT_OBJECTIVE] = match.hill_color;
		stats[STAT_OBJECTIVE_B] = match.site_items[match.site];
		stats[STAT_OBJECTIVE_B+1] = Alive(ent) &&
			Touches(ent, match.sites[match.site], HILL_RADIUS, 80);
		WritePoint(stats + STAT_OBJECTIVE_A, match.sites[match.site]);
	}
	else if (dm_match_mode == MATCH_CTF)
	{
		int state = DM_PlayerTeam(ent) << 4;
		for (int i = 0; i < 2; ++i)
		{
			flag_t *flag = &match.flags[PP_TEAM_GREEN + i];
			int status = flag->carrier ? FLAG_TAKEN : flag->return_at ? FLAG_DROPPED : FLAG_HOME;
			state |= status << (2*i);
			if (flag->carrier == ent) state |= 64;
			WritePoint(stats + STAT_OBJECTIVE_A + 3*i, flag->position);
		}
		stats[STAT_OBJECTIVE] = state;
	}
	else
	{
		stats[STAT_OBJECTIVE] = match.phase;
		stats[STAT_OBJECTIVE_A] = match.remaining;
		stats[STAT_OBJECTIVE_A+1] = ent->client->deathmatch_round.infected;
		stats[STAT_OBJECTIVE_A+2] = match.phase == ROUND_OVER ? match.winner : 0;
		memset(stats + STAT_OBJECTIVE_B, 0, 3 * sizeof(*stats));
		if (dm_match_mode == MATCH_ZOMBIES && match.phase == ROUND_LIVE)
		{
			stats[STAT_INFECTIONS] = ent->client->deathmatch_round.infections;
			/* Publish independently of entity visibility, including across
			 * closed doors and separate map areas. */
			if (match.survivor && DM_IsZombie(ent))
				WritePoint(stats + STAT_OBJECTIVE_B, match.survivor->s.origin);
		}
	}
}

qboolean
DM_BotMatch(bot_match_t *state)
{
	if (dm_match_mode == MATCH_HILL && match.site_count)
	{
		state->hill = match.sites[match.site];
		state->controller = match.controller;
		return true;
	}
	if (dm_match_mode == MATCH_CTF && match.base[PP_TEAM_GREEN])
	{
		for (int i = PP_TEAM_GREEN; i <= PP_TEAM_RED; i++)
		{
			state->base[i] = match.base[i]->s.origin;
			state->flag[i] = match.flags[i].position;
			state->carrier[i] = match.flags[i].carrier;
			state->dropped[i] = match.flags[i].return_at != 0;
		}
		return true;
	}
	return (dm_match_mode == MATCH_SURVIVAL || dm_match_mode == MATCH_ZOMBIES) &&
		match.phase == ROUND_LIVE;
}
