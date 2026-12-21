/* Server-side deathmatch goals and execution through the normal player code. */
#include "header/local.h"
#include "header/bot_nav.h"
#include "header/bot_combat.h"
#include "header/bot_graph.h"
#include "header/bot_modes.h"
#include <float.h>

#define BOT_RETRY_SECONDS 8
#define BOT_VANTAGE_DWELL 2
#define BOT_PERCH_DEFENSE_RANGE 180
#define BOT_STALL_MSEC 400
/* Simulated steps per 100 ms for short local moves (approach, patrol, wait loops).
 * Cheap next to route searches; enough that a queued bot always gets a move. */
#define BOT_LOCAL_MOVE_BUDGET 432
/* Breadcrumbs back to air: one every 48 units while the head is under water. */
#define BOT_DIVE_POINTS 32
#define BOT_DIVE_SPACING 48
/* Full swimming speed is 150 units/s. Turns and walls make the way back slower. */
#define BOT_SWIM_SPEED 120
#define BOT_AIR_MARGIN 2.0f

/* Up to two useful stops, followed by the destination. */
typedef struct
{
	int stops[3], count;
	float committed_until;
	vec3_t planned_from;
} bot_plan_t;

typedef struct
{
	bot_plan_t plan;
	bot_route_step_t route[BOT_ROUTE_LIMIT + Q_max(BOT_CLIMB_STEPS, BOT_PATROL_STEPS)];
	bot_route_step_t wait_loop[BOT_WAIT_LOOP_STEPS];
	int loop_cursor, loop_length;
	qboolean loop_tried;
	bot_nav_start_t lead_end, route_end;
	bot_combat_t combat;
	bot_role_t role;
	int life_id, focus;
	int ascent_turn;
	float ascent_best, ascent_progress, ascent_retry;
	float order_radius, next_cover, cover_until;
	float next_climb, pad_until, rail_wait_until;
	int climb_probe;
	vec3_t cover;
	float retry[MAX_EDICTS], next_jump_clear;
	float steer_until, launch_yaw;
	short launch_move;
	byte deferred[MAX_EDICTS];
	int cursor, length, lead_steps, target, hold_target;
	int stall_msec, still_frames, tracked_goal;
	float goal_best_distance, goal_progress_time, next_decision;
	float hold_until, pursue_after, disengage_until, next_direct, next_approach, search_started;
	vec3_t trail[8];
	int trail_count, trail_next;
	vec3_t dive[BOT_DIVE_POINTS], air_origin;
	int dive_count;
	qboolean surfacing;
	vec3_t pursuit_origin, progress_origin, frame_origin;
	qboolean fine, ordered_vantage, pursuing, sniper_hold, perch_logged, recovering, partial, fighting;
	qboolean extendable, ultraspeed;
	/* holding high ground: since when, last contact, health on arrival */
	qboolean zone_hold, was_dead;
	float hold_contact;
	int hold_health;
	/* looking around while waiting for a route */
	float scan_base;
	int scan_frame;
	/* small moves while holding a spot: where it looks, where it shuffles */
	float hold_look[3], next_look, look_yaw;
	int hold_looks, look_index;
	vec3_t shuffle_to;
	float next_shuffle, shuffle_until;
	qboolean crouching;
	/* a route through the learned graph: nodes, the next one to reach, and
	   the hop the current search is for */
	int path[GRAPH_MAX_PATH];
	int path_count, path_cursor, path_target;
	vec3_t path_goal;
	int hop_node, hop_edge_from, hop_edge_to;
	qboolean hop_search;
	int graph_miss_target;
	float graph_miss_until;
} bot_actor_t;

typedef struct
{
	edict_t *bot;
	unsigned char pickup[MAX_EDICTS]; /* 1 pending, 2 reached, 3 acquired */
	unsigned char attempts[MAX_EDICTS];
	int total, reached, acquired, started, vantage;
	int ladder, swim, water_exit, jump, step_up, deaths;
	float jump_origin;
	qboolean finished, airborne_jump, submerged;
} bot_verification_t;

typedef struct
{
	bot_nav_metrics_t nav;
	int active, alive, waiting, planner_slot, goal, direct, partial, deferred, approach, stationary;
	int patrols, wait_loops, jump_exits, prolonged, lookahead_slices, joined_routes, stationary_combat, stationary_hold;
	int scanning, walled, searchers;
} bot_frame_profile_t;

typedef struct
{
	int search;
	int local_moves;
	int climb_moves;
	long long deadline; /* end of this frame's search time, set by the first search */
	int searchers;
} bot_frame_budget_t;

static bot_actor_t *actors[MAX_CLIENTS];
static bot_verification_t verification;
static int next_slot;
static const edict_t *railcars[MAX_EDICTS];
static int rail_count = -1;
static int escapes_started, escapes_completed, escapes_failed;
static int graph_routes, graph_hops, graph_hop_fails;

static qboolean
Bot_CombatLog(void)
{
	static cvar_t *setting;
	if (!setting)
		setting = gi.cvar("bot_combat_debug", "0", 0);
	return setting->value != 0;
}

static bot_actor_t *
Bot_Actor(edict_t *ent)
{
	int slot = ent - g_edicts - 1;
	if (!actors[slot])
	{
		actors[slot] = gi.TagMalloc(sizeof(*actors[slot]), TAG_LEVEL);
		BotCombat_CheckPersonality(ent);
	}
	return actors[slot];
}

int
Bot_MovesPerFrame(void)
{
	int moves = (int)(g_frametime * 1000.0f + 0.5f) / BOT_MOVE_MSEC;

	return moves < 1 ? 1 : moves;
}

float
Bot_MovementSpeed(const edict_t *ent)
{
	const bot_actor_t *actor = actors[ent - g_edicts - 1];
	float speed;
	if (!actor)
		return 0;
	speed = hypotf(ent->s.origin[0] - actor->frame_origin[0],
		ent->s.origin[1] - actor->frame_origin[1]) / g_frametime;
	return speed >= 5 ? speed : 0;
}

qboolean
Bot_CanFire(edict_t *ent)
{
	const bot_actor_t *actor = actors[ent - g_edicts - 1];
	return actor && BotCombat_CanFire(ent, &actor->combat);
}

static qboolean
Bot_IsVantage(const edict_t *ent)
{
	return ent->inuse && ent->classname && !strcmp(ent->classname, "info_bot_vantage");
}

/* A mapper's perch or a spot the high-ground survey found. */
static qboolean
Bot_IsHighGround(const edict_t *ent)
{
	return Bot_IsVantage(ent) || Brain_IsZone(ent);
}

static qboolean
Bot_IsPickup(const edict_t *ent)
{
	if (!ent->inuse || !ent->item || !ent->item->pickup || ent->solid != SOLID_TRIGGER)
		return false;
	/* Spree drops are open to everyone. Wait for them to settle so the
	 * planned route still ends at the pickup when the bot gets there. */
	return !(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)) ||
		(ent->groundentity && !strcmp(ent->classname, "item_sprue"));
}

void
SP_info_bot_vantage(edict_t *ent)
{
	if (!deathmatch->value)
	{
		G_FreeEdict(ent);
		return;
	}
	ent->svflags |= SVF_NOCLIENT;
	ent->solid = SOLID_NOT;
}

void
Bot_ResetLevel(void)
{
	memset(actors, 0, sizeof(actors));
	memset(&verification, 0, sizeof(verification));
	next_slot = 0;
	rail_count = -1;
	escapes_started = escapes_completed = escapes_failed = 0;
	BotNav_Reset();
	BotCombat_ResetSounds();
	Brain_LevelReset();
	Roster_FillSoon();
	graph_routes = graph_hops = graph_hop_fails = 0;
}

void
Bot_ClientRemoved(edict_t *ent)
{
	int slot = ent - g_edicts - 1;

	BotNav_Stop(ent);
	if (actors[slot])
	{
		gi.TagFree(actors[slot]);
		actors[slot] = NULL;
	}
	if (verification.bot == ent)
		memset(&verification, 0, sizeof(verification));
}

void
Bot_PickupTouch(edict_t *item, edict_t *bot, qboolean taken)
{
	bot_actor_t *actor = actors[bot - g_edicts - 1];
	int number = item - g_edicts;
	unsigned char previous = verification.pickup[number];

	if (actor)
	{
		actor->retry[number] = level.time + (taken ? 4 : BOT_RETRY_SECONDS);
		actor->deferred[number] = 0;
		if (actor->target == number || (actor->plan.count && actor->plan.stops[actor->plan.count - 1] == number))
			actor->next_decision = 0;
	}
	if (taken && verification.bot != bot && Bot_CombatLog())
		gi.dprintf("bot_item slot=%d item=%s health=%d\n", (int)(bot - g_edicts - 1), item->classname, bot->health);
	if (taken && item->item->weapmodel == WEAP_RAILGUN && verification.bot != bot && Bot_CombatLog())
		gi.dprintf("bot_combat pickup slot=%d weapon=%s\n", (int)(bot - g_edicts - 1), item->classname);
	if (verification.bot != bot || verification.finished || !previous)
		return;
	if (previous == 1 || (taken && previous == 2))
	{
		if (previous == 1)
			verification.reached++;
		if (taken)
			verification.acquired++;
		verification.pickup[number] = taken ? 3 : 2;
		gi.dprintf("bot_verify pickup %d %s %s %.1f %.1f %.1f\n", number,
			taken ? "acquired" : "reached", item->classname,
			item->s.origin[0], item->s.origin[1], item->s.origin[2]);
	}
}

static void
Bot_FinishVerification(qboolean passed)
{
	int i;

	for (i = 1; i < globals.num_edicts; i++)
	{
		if (verification.pickup[i] == 1)
		{
			const edict_t *item = &g_edicts[i];
			gi.dprintf("bot_verify missing %d %s %.1f %.1f %.1f\n", i,
				item->classname, item->s.origin[0], item->s.origin[1], item->s.origin[2]);
		}
	}
	gi.dprintf("bot_verify %s total=%d reached=%d acquired=%d perch=%d "
		"ladder=%d swim=%d water_exit=%d jump=%d step_up=%d deaths=%d frames=%d\n",
		passed ? "PASS" : "FAIL", verification.total, verification.reached,
		verification.acquired, verification.vantage, verification.ladder, verification.swim,
		verification.water_exit, verification.jump, verification.step_up, verification.deaths,
		level.framenum - verification.started);
	verification.bot->client->deathmatch_round.verifying_navigation = false;
	verification.finished = true;
}

typedef struct
{
	byte uses_ammo[MAX_ITEMS];
	float best_gun;
	qboolean close_gun;
} bot_loadout_t;

static qboolean
Bot_CloseDefenseGun(const gitem_t *weapon)
{
	switch (weapon->weapmodel)
	{
		case WEAP_SHOTGUN:
		case WEAP_SUPERSHOTGUN:
		case WEAP_MACHINEGUN:
		case WEAP_CHAINGUN:
		case WEAP_HYPERBLASTER:
		case WEAP_SMG:
		case WEAP_THUNDERHEAD:
			return true;
		default:
			return false;
	}
}

static void
Bot_ReadLoadout(edict_t *ent, bot_loadout_t *loadout)
{
	for (int i = 1; i < game.num_items; i++)
	{
		gitem_t *weapon = GetItemByIndex(i);
		if (!weapon || !(weapon->flags & IT_WEAPON) || (weapon->flags & IT_AMMO) ||
			!ent->client->pers.inventory[i] || !weapon->ammo)
			continue;
		gitem_t *ammo = weapon->ammo_item;
		if (!ammo)
			continue;
		loadout->uses_ammo[ITEM_INDEX(ammo)] = true;
		if (ent->client->pers.inventory[ITEM_INDEX(ammo)] >= weapon->quantity)
		{
			float preference = BotCombat_WeaponPreference(ent, weapon);
			loadout->best_gun = Q_max(loadout->best_gun, preference);
			if (Bot_CloseDefenseGun(weapon))
				loadout->close_gun = true;
		}
	}
}

/* Low enough on health to break off for it. The default is a third. */
static qboolean
Bot_Hurt(const edict_t *ent)
{
	return ent->health <= ent->max_health * (BotCombat_Personality(ent)->hurt + Brain_RetreatShift(ent));
}

static float
Bot_AmmoValue(edict_t *ent, const gitem_t *ammo, const bot_loadout_t *loadout)
{
	int index = ITEM_INDEX(ammo);
	int have = ent->client->pers.inventory[index];
	int cap = Ammo_Cap(ent->client, ammo);
	if (have >= cap || (((int)dmflags->value & DF_INFINITE_AMMO) && have > 0))
		return 0;
	float missing = (float)(cap - have) / cap;
	if (ammo->tag == AMMO_GRENADES || ammo->tag == AMMO_PROX_MINES)
		return missing * (have ? 1.2f : 3.0f);
	if (!loadout->uses_ammo[index])
		return 0;
	return missing * (have < ammo->quantity ? 7.0f : 2.0f);
}

static float
Bot_BaseItemValue(edict_t *ent, const edict_t *item, const bot_loadout_t *loadout)
{
	const gitem_t *type = item->item;
	if (!DM_CanPickup(ent, type))
		return 0;
	if (!strcmp(item->classname, "item_sprue_pack"))
		return 5;
	if (!strcmp(item->classname, "item_sprue"))
		return (item->spawnflags & DROPPED_ITEM) ? 1.8f : 1;
	if (!strcmp(item->classname, "item_pack"))
		return AmmoPackHasRoom(ent, true) ? 2 : 0;
	if (!strcmp(item->classname, "item_bandolier"))
		return AmmoPackHasRoom(ent, false) ? 1.5f : 0;
	if (type->flags & IT_AMMO)
		return Bot_AmmoValue(ent, type, loadout);
	if (type->flags & IT_WEAPON)
	{
		if (type->ammo_item && !DM_ItemAllowed(type->ammo_item))
			return 0;
		if (ent->client->pers.inventory[ITEM_INDEX(type)])
		{
			if ((int)dmflags->value & DF_WEAPONS_STAY)
				return 0;
			gitem_t *ammo = type->ammo_item;
			return ammo ? Bot_AmmoValue(ent, ammo, loadout) : 0;
		}
		float quality = BotCombat_WeaponPreference(ent, type);
		if (quality <= 0)
			return 0;
		float value = loadout->best_gun <= 1.2f ? 7 + 2 * quality :
			2 + 5 * Q_max(0, quality - loadout->best_gun);
		switch (type->weapmodel)
		{
			case WEAP_BFG: return value + 15;
			case WEAP_RAILGUN: return value + 14;
			case WEAP_ROCKETLAUNCHER: return value + 8;
			default: return value;
		}
	}
	if (!strcmp(item->classname, "item_health_mega"))
	{
		/* Overhealth is valuable even with only a scratch. Diminishing
		 * returns keep a well-stocked bot interested in its next weapon. */
		float value = Q_clamp(25.0f + 0.12f * (ent->max_health - ent->health), 4.0f, 35.0f);
		return Bot_Hurt(ent) ? value + 18 : value;
	}
	if (!strncmp(item->classname, "item_health", 11))
	{
		int missing = ent->max_health - ent->health;
		if (missing <= 0)
			return (item->style & HEALTH_IGNORE_MAX) ? Q_min(item->count, 100) * 0.05f : 0;
		return (Bot_Hurt(ent) ? 10.0f : 0.6f) + Q_min(item->count, missing) * (Bot_Hurt(ent) ? 1.0f : 0.2f);
	}
	if (type->flags & IT_ARMOR)
	{
		const gitem_armor_t *info = type->info;
		int current = ArmorIndex(ent);
		if (type->tag == ARMOR_SHARD && !current && !pp_rules.items[RI_JACKET].allowed)
			return 0;
		if (type->tag == ARMOR_SHARD || !info)
			return 0.8f;
		const gitem_armor_t *worn = current ? GetItemByIndex(current)->info : NULL;
		if (worn && worn->normal_protection >= info->normal_protection &&
			ent->client->pers.inventory[current] >= worn->max_count + QM_DeathmatchArmorBonus(ent->client))
			return 0;
		return 2 + info->base_count * info->normal_protection * (current ? 0.07f : 0.12f);
	}
	return 0.8f;
}

/* The pickup's worth, scaled by how much this bot's personality wants that kind. */
static float
Bot_ItemValue(edict_t *ent, const edict_t *item, const bot_loadout_t *loadout)
{
	const bot_personality_t *style = BotCombat_Personality(ent);
	const gitem_t *type = item->item;
	float value = Bot_BaseItemValue(ent, item, loadout);

	if (!strncmp(item->classname, "item_health", 11))
		return value * style->health;
	if (type->flags & IT_ARMOR)
		return value * style->armor;
	if ((type->flags & IT_WEAPON) && !ent->client->pers.inventory[ITEM_INDEX(type)])
		return value > 0 ? (value + Brain_ZoneWeaponBonus(ent, item)) * style->weapons : value;
	if ((type->flags & (IT_AMMO | IT_WEAPON)) || !strcmp(item->classname, "item_pack") ||
		!strcmp(item->classname, "item_bandolier"))
		return value * style->ammo;
	return value;
}

static int
Bot_VerificationGoal(edict_t *ent, bot_actor_t *actor)
{
	int best = 0;
	float best_cost = 0;
	for (int i = game.maxclients + 1; i < globals.num_edicts; i++)
	{
		edict_t *candidate = &g_edicts[i];
		if (actor->retry[i] > level.time || verification.attempts[i] >= 3)
			continue;
		qboolean vantage = Bot_IsVantage(candidate);
		if (vantage ? verification.reached != verification.total :
			(!Bot_IsPickup(candidate) || verification.pickup[i] != 1))
			continue;
		vec3_t delta;
		VectorSubtract(candidate->s.origin, ent->s.origin, delta);
		delta[2] *= 1.6f;
		float cost = (48 + VectorLength(delta)) / (vantage ? 1000 : 1);
		if (!best || cost < best_cost)
		{
			best = i;
			best_cost = cost;
		}
	}
	return best;
}

/* Climbing costs more than walking; going down is cheap. */
static float
Bot_TravelDistance(const vec3_t from, const vec3_t to)
{
	vec3_t delta;
	VectorSubtract(to, from, delta);
	delta[2] *= delta[2] > 0 ? 1.6f : 0.7f;
	return VectorLength(delta);
}

/* Whether another bot, nearer to it, is already on its way to this pickup.
 * Without this every bot that respawns with a pistol makes for the same prize. */
static qboolean
Bot_Claimed(const edict_t *ent, int number, float distance)
{
	for (int i = 0; i < game.maxclients; i++)
	{
		const edict_t *other = &g_edicts[i + 1];
		const bot_actor_t *actor = actors[i];
		if (other == ent || !actor || !other->inuse || other->deadflag || !(other->svflags & SVF_BOT))
			continue;
		int destination = actor->plan.count ? actor->plan.stops[actor->plan.count - 1] : 0;
		if ((actor->target == number || destination == number) &&
			Bot_TravelDistance(other->s.origin, g_edicts[number].s.origin) < distance)
			return true;
	}
	return false;
}

/* Estimate travel here. Only the selected leg gets a Pmove search. */
static int
Bot_Destination(edict_t *ent, bot_actor_t *actor, const bot_loadout_t *loadout, int incumbent)
{
	int best = 0;
	float best_score = 0;
	qboolean sniper = BotCombat_Sniper(ent) != NULL && BotCombat_Personality(ent)->perches;
	qboolean hurt = Bot_Hurt(ent);
	qboolean survivor = Bot_IsSurvivor(ent);
	for (int i = game.maxclients + 1; i < globals.num_edicts; i++)
	{
		edict_t *item = &g_edicts[i];
		if (actor->retry[i] > level.time)
			continue;
		float value;
		if (Bot_IsPickup(item))
			value = Bot_ItemValue(ent, item, loadout);
		else if ((sniper || survivor) && Bot_IsVantage(item))
			value = hurt ? 8 : 110;
		else if (Bot_IsHighGround(item))
		{
			value = Brain_ZoneValue(ent, item, loadout->best_gun, hurt);
			if (survivor) value *= 2.5f;
		}
		else
			continue;
		if (value <= 0)
			continue;
		float distance = Bot_TravelDistance(ent->s.origin, item->s.origin);
		if (survivor && BotOrders_Get(ent)->ally && distance > 245)
			continue;
		/* Urgent errands favor the nearest effective aid. A longer trip
		 * is worthwhile for a first mortar or a reserve of overhealth. */
		float score = value / ((hurt ? 80 : 320) + distance) * Brain_AreaFactor(ent, item->s.origin);
		if (incumbent == i)
			score *= 1.45f;
		if (score <= best_score)
			continue;
		if (Bot_Claimed(ent, i, distance))
			score *= 0.35f;
		if (distance < 400)
		{
			trace_t tr = gi.trace(ent->s.origin, NULL, NULL, item->s.origin, ent, MASK_SOLID);
			if (tr.fraction < 1)
				score *= 0.65f;
		}
		if (score > best_score)
		{
			best = i;
			best_score = score;
		}
	}
	return best;
}

typedef enum { BOT_STOP_NONE, BOT_STOP_GUN, BOT_STOP_ARMOR, BOT_STOP_SUPPLY } bot_stop_kind_t;

static bot_stop_kind_t
Bot_StopKind(edict_t *ent, const edict_t *item, const bot_loadout_t *loadout)
{
	const gitem_t *type = item->item;
	if (type->flags & IT_AMMO)
		return BOT_STOP_SUPPLY;
	if (type->flags & IT_WEAPON)
	{
		/* A rocket launcher or mortar alone cannot cover a close fight. */
		if (!loadout->close_gun && !ent->client->pers.inventory[ITEM_INDEX(type)] &&
			Bot_CloseDefenseGun(type))
			return BOT_STOP_GUN;
		return BOT_STOP_NONE;
	}
	if (type->flags & IT_ARMOR)
		return type->tag == ARMOR_SHARD ? BOT_STOP_NONE : BOT_STOP_ARMOR;
	if (ent->health < ent->max_health && !strncmp(item->classname, "item_health", 11))
		return BOT_STOP_SUPPLY;
	return BOT_STOP_NONE;
}

static void
Bot_BuildPlan(edict_t *ent, bot_actor_t *actor, const bot_loadout_t *loadout, int destination)
{
	bot_plan_t *plan = &actor->plan;
	plan->count = 0;
	if (!destination)
		return;

	const float *end = g_edicts[destination].s.origin;
	float *from = ent->s.origin;
	int used = 0;
	float allowance = Q_min(128, Bot_TravelDistance(from, end) * 0.25f);
	while (plan->count < ARRLEN(plan->stops) - 1 && !Bot_Hurt(ent))
	{
		float remaining = Bot_TravelDistance(from, end);
		if (remaining < 140)
			break;
		int best = 0;
		float best_score = 0, best_extra = 0;
		bot_stop_kind_t best_kind = BOT_STOP_NONE;
		for (int i = game.maxclients + 1; i < globals.num_edicts; i++)
		{
			edict_t *item = &g_edicts[i];
			if (i == destination || actor->retry[i] > level.time || !Bot_IsPickup(item))
				continue;
			bot_stop_kind_t kind = Bot_StopKind(ent, item, loadout);
			if (!kind || (used & (1 << kind)))
				continue;
			float leg = Bot_TravelDistance(from, item->s.origin);
			float onward = Bot_TravelDistance(item->s.origin, end);
			float extra = Q_max(0, leg + onward - remaining);
			if (leg > 300 || onward > remaining - 24 || extra > allowance ||
				fabsf(item->s.origin[2] - from[2]) > 60)
				continue;
			float value = Bot_ItemValue(ent, item, loadout);
			if (value < 2)
				continue;
			float score = (value + (kind == BOT_STOP_GUN ? 12 : 0)) / (100 + leg + 3 * extra);
			if (score <= best_score)
				continue;
			trace_t tr = gi.trace(from, NULL, NULL, item->s.origin, ent, MASK_SOLID);
			if (tr.fraction < 1)
				continue;
			best = i;
			best_score = score;
			best_extra = extra;
			best_kind = kind;
		}
		if (!best)
			break;
		plan->stops[plan->count++] = best;
		used |= 1 << best_kind;
		from = g_edicts[best].s.origin;
		allowance -= best_extra;
	}
	plan->stops[plan->count++] = destination;
	plan->committed_until = level.time + 4;
	VectorCopy(ent->s.origin, plan->planned_from);
}

static int
Bot_FindVantage(const edict_t *ent, const bot_actor_t *actor)
{
	int i, best = 0;
	float best_distance = 0;

	for (i = game.maxclients + 1; i < globals.num_edicts; i++)
	{
		const edict_t *target = &g_edicts[i];
		vec3_t delta;
		float distance;

		if (!Bot_IsVantage(target) || actor->retry[i] > level.time)
			continue;
		VectorSubtract(target->s.origin, ent->s.origin, delta);
		delta[2] *= 1.6f;
		distance = DotProduct(delta, delta);
		if (!best || distance < best_distance)
		{
			best = i;
			best_distance = distance;
		}
	}
	return best;
}

/* Where the bot is headed now: the graph node of its current hop, or its goal. */
static const float *
Bot_GoalPoint(const bot_actor_t *actor)
{
	if (actor->path_count && BotGraph_Node(actor->hop_node))
		return BotGraph_Node(actor->hop_node);
	return actor->pursuing ? actor->pursuit_origin : g_edicts[actor->target].s.origin;
}

static qboolean
Bot_AtNode(const vec3_t from, int node)
{
	const float *o = BotGraph_Node(node);
	return o && fabsf(o[2] - from[2]) <= 24 && hypotf(o[0] - from[0], o[1] - from[1]) <= 48;
}

/* Nobody else close by: a failure there is the route's fault, not a crowd's. */
static qboolean
Bot_Unhindered(const edict_t *ent)
{
	for (int i = 1; i <= game.maxclients; i++)
	{
		const edict_t *other = &g_edicts[i];
		vec3_t delta;
		if (other == ent || !other->inuse || !other->client || other->deadflag)
			continue;
		VectorSubtract(other->s.origin, ent->s.origin, delta);
		if (VectorLength(delta) < 72)
			return false;
	}
	return true;
}

static void
Bot_GraphFailed(edict_t *ent, bot_actor_t *actor)
{
	if (!actor->path_count)
		return;
	graph_hop_fails++;
	if (actor->hop_edge_from >= 0)
		BotGraph_HopFailed(actor->hop_edge_from, actor->hop_edge_to, Bot_Unhindered(ent));
	/* the full search gets the next try at this goal */
	actor->graph_miss_target = actor->pursuing ? -1 : actor->target;
	actor->graph_miss_until = level.time + 4;
	actor->path_count = actor->path_cursor = 0;
	actor->hop_search = false;
}

/* Far goals go through the learned graph when it knows the way. Each search
 * then aims at a node two hops ahead at most (about 320 units), so the
 * simulated search stays short; the last stretch is a normal search. */
static void
Bot_UseGraph(edict_t *ent, bot_actor_t *actor, const vec3_t from)
{
	edict_t *target = &g_edicts[actor->target];
	vec3_t goal, moved;
	if ((!actor->pursuing && !actor->target) || verification.bot == ent || actor->fine)
	{
		actor->path_count = 0;
		return;
	}
	if (actor->pursuing)
		VectorCopy(actor->pursuit_origin, goal);
	else
	{
		VectorCopy(target->s.origin, goal);
		if (!Bot_IsHighGround(target))
			goal[2] = target->absmin[2] + 24; /* a stand at the item, at player height */
	}
	/* a chase follows a moving point: a route to where it was is stale */
	VectorSubtract(goal, actor->path_goal, moved);
	int identity = actor->pursuing ? -1 : actor->target;
	if (actor->path_count && (actor->path_target != identity || VectorLength(moved) > 128))
		actor->path_count = 0;
	if (!actor->path_count)
	{
		/* A nearby objective on another floor may require a long detour. */
		if ((hypotf(goal[0] - from[0], goal[1] - from[1]) < 384 &&
			(!actor->role || fabsf(goal[2] - from[2]) < 96)) ||
			(actor->graph_miss_target == identity && level.time < actor->graph_miss_until))
			return;
		int count = BotGraph_Route(from, goal, actor->path, GRAPH_MAX_PATH, actor->role != BOT_FREE);
		if (count < 2)
		{
			actor->graph_miss_target = identity;
			actor->graph_miss_until = level.time + (actor->pursuing ? 1.5f : 3);
			return;
		}
		actor->path_count = count;
		actor->path_cursor = 0;
		actor->path_target = identity;
		VectorCopy(goal, actor->path_goal);
		graph_routes++;
	}
	if (actor->path_count > GRAPH_MAX_PATH || actor->path_cursor < 0)
	{
		actor->path_count = actor->path_cursor = 0;
		return;
	}
	/* skip the nodes already reached */
	for (int k = actor->path_count - 1; k >= actor->path_cursor; k--)
	{
		if (Bot_AtNode(from, actor->path[k]))
		{
			actor->path_cursor = k + 1;
			break;
		}
	}
	const int cursor = actor->path_cursor;
	if (cursor >= actor->path_count || cursor >= GRAPH_MAX_PATH)
	{
		actor->path_count = 0;
		return;
	}
	int aim = cursor;
	const float *o = BotGraph_Node(actor->path[aim]);
	float run = hypotf(o[0] - from[0], o[1] - from[1]);
	for (int k = aim + 1; k < actor->path_count && k <= actor->path_cursor + 2; k++)
	{
		const float *a = BotGraph_Node(actor->path[k - 1]), *b = BotGraph_Node(actor->path[k]);
		run += hypotf(b[0] - a[0], b[1] - a[1]);
		if (run > 320)
			break;
		aim = k;
	}
	actor->hop_node = actor->path[aim];
	actor->hop_edge_from = cursor > 0 ? actor->path[cursor - 1] : -1;
	actor->hop_edge_to = actor->path[cursor];
	actor->hop_search = true;
	graph_hops++;
}

static void
Bot_SetGoal(edict_t *ent, bot_actor_t *actor)
{
	bot_nav_goal_t goal = {0};
	edict_t *target = &g_edicts[actor->target];
	vec3_t from;

	if (actor->lead_steps)
	{
		for (int i = 0; i < 3; i++)
			from[i] = actor->lead_end.state.origin[i] * 0.125f;
	}
	else
		VectorCopy(ent->s.origin, from);
	actor->hop_search = false;
	Bot_UseGraph(ent, actor, from);
	if (actor->hop_search)
	{
		goal.kind = BOT_NAV_WAYPOINT;
		VectorCopy(BotGraph_Node(actor->hop_node), goal.origin);
	}
	else if (actor->pursuing)
	{
		goal.kind = BOT_NAV_PURSUIT;
		goal.radius = actor->role ? actor->order_radius : 0;
		VectorCopy(actor->pursuit_origin, goal.origin);
	}
	else
	{
		goal.kind = Bot_IsHighGround(target) ? BOT_NAV_VANTAGE : BOT_NAV_PICKUP;
		VectorCopy(target->s.origin, goal.origin);
		VectorCopy(target->absmin, goal.mins);
		VectorCopy(target->absmax, goal.maxs);
		if (goal.kind == BOT_NAV_VANTAGE && !actor->fine && !actor->ordered_vantage &&
			verification.bot != ent && Bot_CombatLog())
		{
			gitem_t *sniper = BotCombat_Sniper(ent);
			if (sniper)
				gi.dprintf("bot_combat choose_perch slot=%d id=%d weapon=%s\n",
					(int)(ent - g_edicts - 1), actor->target, sniper->classname);
		}
	}
	BotNav_Begin(ent, &goal, actor->fine, actor->lead_steps ? &actor->lead_end : NULL);
	actor->search_started = level.time;
}

static void
Bot_ClearRoute(edict_t *ent, bot_actor_t *actor)
{
	BotNav_Stop(ent);
	actor->ascent_turn = 0;
	actor->target = actor->cursor = actor->length = actor->lead_steps = 0;
	actor->loop_length = 0;
	actor->loop_tried = false;
	actor->stall_msec = 0;
	actor->fine = actor->pursuing = actor->partial = actor->extendable = false;
	actor->tracked_goal = 0;
	actor->path_count = actor->path_cursor = 0;
	actor->hop_search = false;
}

static void
Bot_EndGoal(edict_t *ent, bot_actor_t *actor, qboolean arrived)
{
	int number = actor->target;
	const edict_t *target = &g_edicts[number];
	qboolean verify = verification.bot == ent && !verification.finished;

	actor->next_decision = 0;
	if (actor->pursuing)
	{
		float delay = arrived ? 1 : 3;
		if (actor->role) delay = arrived || DM_IsZombie(ent) ? 0 : 1;
		actor->pursue_after = level.time + delay;
	}
	if (number)
		actor->retry[number] = level.time + (Bot_IsHighGround(target) ? 25 + (number % 7) * 3 : BOT_RETRY_SECONDS);
	if (arrived)
		actor->deferred[number] = 0;
	if (number && !arrived && !verify && Bot_IsHighGround(target))
		Brain_ZoneFailed(target);
	if (arrived && Bot_IsHighGround(target))
	{
		const bot_personality_t *style = BotCombat_Personality(ent);
		Brain_ZoneReached(target);
		actor->sniper_hold = !verify && Bot_IsVantage(target) && BotCombat_Sniper(ent) && style->perches;
		actor->zone_hold = !verify && !actor->sniper_hold && !actor->ordered_vantage && Brain_ZoneUsable(ent);
		actor->perch_logged = false;
		actor->hold_until = level.time + (actor->sniper_hold ? style->dwell :
			actor->zone_hold ? style->dwell * Brain_AreaFactor(ent, target->s.origin) : BOT_VANTAGE_DWELL);
		actor->hold_contact = level.time;
		actor->hold_health = ent->health;
		actor->hold_target = number;
		actor->hold_looks = 0;
		actor->next_shuffle = level.time + 1 + crandom() * 0.5f;
		actor->shuffle_until = 0;
	}
	if (!arrived && verify && number &&
		(verification.pickup[number] == 1 || Bot_IsVantage(target)))
	{
		verification.attempts[number]++;
		gi.dprintf("bot_verify retry %d %s attempt=%d from=%.1f %.1f %.1f\n",
			number, target->classname, verification.attempts[number],
			ent->s.origin[0], ent->s.origin[1], ent->s.origin[2]);
	}
	Bot_ClearRoute(ent, actor);
}

static void
Bot_Steer(edict_t *ent, float yaw, short forward, byte buttons)
{
	usercmd_t cmd = {0};
	short *delta = ent->client->ps.pmove.delta_angles;
	cmd.msec = BOT_MOVE_MSEC;
	cmd.angles[YAW] = (short)(ANGLE2SHORT(yaw) - delta[YAW]);
	cmd.angles[PITCH] = (short)-delta[PITCH];
	cmd.angles[ROLL] = (short)-delta[ROLL];
	cmd.forwardmove = forward;
	cmd.buttons = buttons;
	if (verification.bot != ent)
		BotNav_CushionFall(ent, &cmd);
	ClientThink(ent, &cmd);
}

/* Check the exit before committing to it. A full hull trace avoids
 * steering into another bot, a wall or a drop on the edge of the track. */
static qboolean
Bot_RailExit(edict_t *ent, const vec3_t side, float distance)
{
	vec3_t end, below;
	VectorMA(ent->s.origin, distance, side, end);
	trace_t walk = gi.trace(ent->s.origin, ent->mins, ent->maxs, end, ent, MASK_PLAYERSOLID);
	if (walk.startsolid || walk.fraction < 1)
	{
		/* Low track edges are walkable steps. */
		vec3_t raised;
		VectorCopy(ent->s.origin, raised);
		raised[2] += 18;
		end[2] += 18;
		walk = gi.trace(raised, ent->mins, ent->maxs, end, ent, MASK_PLAYERSOLID);
		if (walk.startsolid || walk.fraction < 1)
			return false;
	}
	VectorCopy(end, below);
	below[2] = ent->s.origin[2] - 48;
	trace_t floor = gi.trace(end, ent->mins, ent->maxs, below, ent, MASK_SOLID);
	if (floor.startsolid || floor.fraction == 1 || floor.plane.normal[2] < 0.7f)
		return false;
	floor.endpos[2] += ent->mins[2] + 1;
	return !(gi.pointcontents(floor.endpos) & (CONTENTS_LAVA | CONTENTS_SLIME));
}

/* Train spacing is measured along the loop from the starting X pivots.
 * A short gap between cars is not a safe time to resume a crossing. */
static float
Bot_RailWait(const edict_t *car, float ahead)
{
	const edict_t *leader = car->teammaster ? car->teammaster : car;
	float tail = car->moveinfo.start_origin[0] + car->mins[0];
	for (const edict_t *part = leader; part; part = part->teamchain)
		tail = Q_min(tail, part->moveinfo.start_origin[0] + part->mins[0]);
	float distance = car->moveinfo.start_origin[0] + ahead - tail + 24;
	return Q_clamp(distance / leader->speed, 0.12f, 3.0f);
}

static qboolean
Bot_RailThreat(edict_t *ent, bot_actor_t *actor, float *heading)
{
	/* Find map railcars once, after entities have spawned. Freight cars
	 * can pin a runner against a wall even after the engine has passed. */
	if (rail_count < 0)
	{
		edict_t *car = NULL;
		rail_count = 0;
		while (rail_count < ARRLEN(railcars) &&
			(car = G_Find(car, FOFS(classname), "func_railcar")) != NULL)
			railcars[rail_count++] = car;
	}

	gclient_t *cl = ent->client;
	if (!rail_count || (!ent->groundentity && !(cl->ps.pmove.pm_flags & PMF_ON_GROUND)) ||
		G_IsRailcar(ent->groundentity) ||
		cl->tank || cl->jeep || cl->dm_mount || (cl->ps.pmove.pm_flags & (PMF_GRAPPLING | PMF_ON_LADDER)) ||
		PP_HelicopterForPilot(ent))
		return false;

	/* A new opponent can interrupt a planned wait. An imminent collision
	 * still takes priority over combat. */
	if (actor->combat.visible)
		actor->rail_wait_until = 0;
	for (int i = 0; i < rail_count; ++i)
	{
		const edict_t *car = railcars[i];
		if (!G_IsRailcar(car) || level.time < car->timestamp ||
			ent->s.origin[2] + ent->mins[2] >= car->s.origin[2] + car->maxs[2] ||
			ent->s.origin[2] + ent->maxs[2] <= car->s.origin[2] + car->mins[2])
			continue;

		/* Allow for the hull and for the corners swinging out on bends. */
		float width = Q_max(car->maxs[1], -car->mins[1]) + ent->maxs[0] + 10;
		vec3_t offset;
		VectorSubtract(ent->s.origin, car->s.origin, offset);
		float length = Q_max(car->maxs[0], -car->mins[0]);
		float range = length + width + car->speed * 0.6f + VectorLength(ent->velocity) * 0.4f;
		if (DotProduct(offset, offset) > range * range)
			continue;

		/* Look 600 ms ahead for the train. Trust the runner's current
		 * velocity only for the first 400 ms, since combat or a new route
		 * can stop a bot in the middle of a crossing. */
		for (int n = 0; n <= 8; ++n)
		{
			float t = n * 0.075f;
			vec3_t pivot;
			float yaw = G_RailcarAhead(car, t, pivot);
			float a = yaw * (float)M_PI / 180;
			vec3_t forward = {cosf(a), sinf(a), 0};
			vec3_t side = {-forward[1], forward[0], 0};
			VectorSubtract(ent->s.origin, pivot, offset);
			float ahead = DotProduct(offset, forward);
			float across = DotProduct(offset, side);
			float lateral = DotProduct(ent->velocity, side);
			qboolean in_path = fabsf(across) < width && fabsf(ahead) < length + 32;
			qboolean crossing = t <= 0.4f && fabsf(across + t * lateral) < width &&
				fabsf(ahead + t * DotProduct(ent->velocity, forward)) < length + 32;
			if (!in_path && !crossing)
				continue;

			/* Brake short of a crossing. Once committed, finish crossing
			 * instead of reversing through the path of the engine. */
			if (fabsf(across) > width + 22)
			{
				float wait = t + Bot_RailWait(car, ahead);
				actor->rail_wait_until = Q_max(actor->rail_wait_until, level.time + wait);
				break;
			}
			/* Include momentum when choosing which side is closer. */
			float sign = across + 0.08f * lateral >= 0 ? 1 : -1;
			if (!Bot_RailExit(ent, side, sign * (width + 24) - across))
			{
				sign = -sign;
				if (!Bot_RailExit(ent, side, sign * (width + 24) - across))
				{
					if (!in_path)
						actor->rail_wait_until = level.time + t;
					break;
				}
			}
			actor->rail_wait_until = 0;
			actor->hold_target = 0;
			*heading = yaw + sign * 90;
			return true;
		}
	}
	return level.time < actor->rail_wait_until;
}

static qboolean
Bot_AvoidTrain(edict_t *ent, bot_actor_t *actor)
{
	float heading = ent->client->v_angle[YAW];
	if (!Bot_RailThreat(ent, actor, &heading))
		return false;
	/* Predicted positions are stale. Keep the itinerary and reconsider
	 * it immediately after the train clears instead of wandering. */
	Bot_ClearRoute(ent, actor);
	actor->next_decision = 0;
	actor->still_frames = 0;
	actor->recovering = false;
	short speed = level.time < actor->rail_wait_until ? 0 : 400;
	for (int step = 0; step < BOT_MOVES_PER_FRAME && !ent->deadflag; ++step)
		Bot_Steer(ent, heading, speed, 0);
	return true;
}

/* A shove, a dropped route or a spawn above a pad can leave a bot
 * in an unplanned vertical bounce. Keep a fallback heading so that it
 * doesn't land on the same pad indefinitely. */
void
Bot_Launched(edict_t *ent)
{
	bot_actor_t *actor = actors[ent - g_edicts - 1];
	if (!actor) return;
	if (actor->steer_until > level.time)
	{
		/* A wide trigger can be touched on several successive inputs. */
		actor->steer_until += BOT_MOVE_MSEC * 0.001f;
		return;
	}
	const float *goal = NULL;
	if (actor->target || actor->pursuing)
		goal = Bot_GoalPoint(actor);
	else if (actor->combat.enemy)
		goal = actor->combat.last_seen;
	else if (BotOrders_Get(ent)->role)
		goal = BotOrders_Get(ent)->point;
	else
	{
		bot_loadout_t loadout = {0};
		Bot_ReadLoadout(ent, &loadout);
		int target = verification.bot == ent ? Bot_VerificationGoal(ent, actor) :
			Bot_Destination(ent, actor, &loadout, 0);
		if (target) goal = g_edicts[target].s.origin;
	}
	actor->launch_yaw = ent->client->v_angle[YAW];
	actor->launch_move = 300;
	actor->steer_until = level.time + 1;
	if (goal)
	{
		vec3_t d;
		VectorSubtract(goal, ent->s.origin, d);
		float run = hypotf(d[0], d[1]);
		/* Normal air acceleration reaches the requested speed in one
		 * second. Aim for the destination on the descending half. */
		float v = ent->velocity[2], g = Q_max(1, sv_gravity->value);
		float flight = (v + sqrtf(Q_max(0, v * v - 2 * g * d[2]))) / g;
		if (run > 100 && flight > .5f)
		{
			actor->launch_yaw = atan2f(d[1], d[0]) * 180 / M_PI;
			float travel = flight < 1 ? .5f * flight * flight : flight - .5f;
			actor->launch_move = Q_clamp(run / travel, 100, 300);
		}
	}
	if (Bot_CombatLog())
		gi.dprintf("bot_launch slot=%d speed=%.0f\n", (int)(ent - g_edicts - 1), ent->velocity[2]);
}

static void
Bot_Fall(edict_t *ent, bot_actor_t *actor)
{
	float yaw = ent->client->v_angle[YAW];
	if (ent->client->ps.pmove.pm_flags & PMF_ON_LADDER)
		yaw = PM_LadderTimeToYaw(ent->client->ps.pmove.pm_time) + 180;

	/* A search rooted in the old position is stale once gravity moves us. */
	BotNav_Stop(ent);
	for (int i = 0; i < BOT_MOVES_PER_FRAME && !ent->deadflag; i++)
	{
		qboolean ladder = ent->client->ps.pmove.pm_flags & PMF_ON_LADDER;
		if (!ladder && level.time < actor->steer_until)
			Bot_Steer(ent, actor->launch_yaw, actor->launch_move, 0);
		else
			Bot_Steer(ent, yaw, 0, ladder && !(ent->client->buttons & BUTTON_USE) ? BUTTON_USE : 0);
	}
}

static void
Bot_TrackTraversal(edict_t *ent, const bot_route_step_t *step, int old_water,
		qboolean was_grounded, float old_z)
{
	if (verification.bot != ent || verification.finished)
		return;
	if (ent->waterlevel >= 2 && old_water < 2)
		verification.swim++;
	if (ent->waterlevel >= 2)
		verification.submerged = true;
	if (ent->waterlevel == 0 && ent->groundentity && verification.submerged)
	{
		verification.water_exit++;
		verification.submerged = false;
	}
	if (step->kind == BOT_MOVE_LADDER && ent->waterlevel < 2
		&& (ent->client->ps.pmove.pm_flags & PMF_ON_LADDER) && ent->s.origin[2] - old_z > 3)
		verification.ladder++;
	if (step->kind == BOT_MOVE_JUMP && step->cmd.upmove && was_grounded
		&& !ent->groundentity && ent->waterlevel == 0 && ent->s.origin[2] - old_z > 3)
	{
		verification.jump++;
		verification.airborne_jump = true;
		verification.jump_origin = old_z;
	}
	if (verification.airborne_jump && (ent->groundentity || ent->waterlevel))
	{
		if (ent->groundentity && ent->s.origin[2] - verification.jump_origin > 18)
			verification.step_up++;
		verification.airborne_jump = false;
	}
}

static qboolean
Bot_AtVantage(const edict_t *ent, const edict_t *target)
{
	vec3_t delta;
	VectorSubtract(ent->s.origin, target->s.origin, delta);
	return ent->groundentity && fabsf(delta[2]) <= 7 &&
		delta[0] * delta[0] + delta[1] * delta[1] <= 24 * 24;
}

void
Bot_CombatDamage(edict_t *bot, edict_t *victim, int mod, int damage)
{
	bot_actor_t *actor;
	vec3_t delta;
	int perch = 0;

	if (bot == victim || !Bot_CombatLog())
		return;
	actor = actors[bot - g_edicts - 1];
	if ((mod & ~MOD_FRIENDLY_FIRE) == MOD_RAILGUN && actor && actor->sniper_hold &&
		actor->hold_target && Bot_AtVantage(bot, &g_edicts[actor->hold_target]))
		perch = actor->hold_target;
	VectorSubtract(victim->s.origin, bot->s.origin, delta);
	gi.dprintf("bot_combat hit slot=%d enemy=%d mod=%d damage=%d kill=%d perch=%d range=%.0f\n",
		(int)(bot - g_edicts - 1), (int)(victim - g_edicts - 1), mod, damage,
		victim->health <= 0, perch, VectorLength(delta));
}

/* Waiting for a route, a person looks around instead of freezing. Only the view
 * turns: no movement command runs, because even an empty one lets friction move
 * the bot off the exact state its pending search started from. */
static void
Bot_Scan(edict_t *ent, bot_actor_t *actor, bot_frame_profile_t *profile)
{
	if (actor->scan_frame < level.framenum - 1)
	{
		actor->scan_base = ent->client->v_angle[YAW];
		if (actor->target || actor->pursuing)
		{
			const float *goal = Bot_GoalPoint(actor);
			actor->scan_base = atan2f(goal[1] - ent->s.origin[1], goal[0] - ent->s.origin[0]) * 180 / M_PI;
		}
	}
	actor->scan_frame = level.framenum;
	float yaw = anglemod(actor->scan_base + 55 * sinf(level.time * 1.3f + (ent - g_edicts) * 1.7f));
	ent->client->v_angle[YAW] = ent->client->ps.viewangles[YAW] = yaw;
	ent->client->v_angle[PITCH] = ent->client->ps.viewangles[PITCH] = 0;
	if (profile)
		profile->scanning++;
}

/* Up to three directions with a long view from a held spot, best first. */
static void
Bot_HoldLooks(edict_t *ent, bot_actor_t *actor, const edict_t *spot)
{
	float best[3] = {0}, yaw[3] = {0};
	vec3_t eye, end, angles = {0};
	VectorCopy(ent->s.origin, eye);
	eye[2] += ent->viewheight;
	for (int i = 0; i < 12; i++)
	{
		angles[YAW] = i * 30;
		vec3_t forward;
		AngleVectors(angles, forward, NULL, NULL);
		VectorMA(eye, 1536, forward, end);
		float open = gi.trace(eye, NULL, NULL, end, ent, MASK_SOLID).fraction * 1536;
		for (int k = 0; k < 3; k++)
		{
			if (open > best[k])
			{
				for (int m = 2; m > k; m--)
				{
					best[m] = best[m - 1];
					yaw[m] = yaw[m - 1];
				}
				best[k] = open;
				yaw[k] = angles[YAW];
				break;
			}
		}
	}
	actor->hold_looks = 0;
	for (int k = 0; k < 3; k++)
	{
		if (best[k] >= 256)
			actor->hold_look[actor->hold_looks++] = yaw[k];
	}
	if (!actor->hold_looks)
		actor->hold_look[actor->hold_looks++] = spot->s.angles[YAW];
	actor->look_index = 0;
	actor->look_yaw = ent->client->v_angle[YAW];
	actor->next_look = level.time;
}

/* A spot within reach of the anchor, on the same floor, with a clear walk to it. */
static qboolean
Bot_ShuffleSpot(edict_t *ent, const edict_t *spot, vec3_t out)
{
	for (int tries = 0; tries < 4; tries++)
	{
		float angle = random() * 2 * M_PI, radius = 6 + random() * 10;
		vec3_t point, below;
		VectorSet(point, spot->s.origin[0] + cosf(angle) * radius, spot->s.origin[1] + sinf(angle) * radius,
			ent->s.origin[2]);
		trace_t walk = gi.trace(ent->s.origin, ent->mins, ent->maxs, point, ent, MASK_PLAYERSOLID);
		if (walk.startsolid || walk.fraction < 1)
			continue;
		/* the floor must be right under it: no stepping off a ledge */
		VectorCopy(point, below);
		below[2] -= 24;
		trace_t floor = gi.trace(point, ent->mins, ent->maxs, below, ent, MASK_PLAYERSOLID);
		if (floor.fraction == 1 || floor.plane.normal[2] < 0.7f || floor.endpos[2] < ent->s.origin[2] - 6)
			continue;
		VectorCopy(point, out);
		return true;
	}
	return false;
}

/* Holding a spot with nobody in sight: look over the open directions, shift a
 * little now and then, sometimes crouch. Never further than 16 units from the anchor. */
static void
Bot_HoldIdle(edict_t *ent, bot_actor_t *actor, const edict_t *spot, qboolean verify)
{
	if (!actor->hold_looks)
		Bot_HoldLooks(ent, actor, spot);
	if (level.time >= actor->next_look)
	{
		actor->look_index = (actor->look_index + 1 + (random() < 0.3f)) % actor->hold_looks;
		actor->next_look = level.time + 1.2f + random() * 1.6f;
	}
	if (!verify && level.time >= actor->next_shuffle)
	{
		actor->next_shuffle = level.time + 2 + random() * 2.5f;
		actor->crouching = random() < 0.2f;
		if (actor->crouching)
			actor->shuffle_until = level.time + 0.5f + random() * 0.6f;
		else if (Bot_ShuffleSpot(ent, spot, actor->shuffle_to))
			actor->shuffle_until = level.time + 0.4f;
		else
			actor->shuffle_until = 0;
	}
	float target = actor->hold_look[actor->look_index] + 12 * sinf(level.time * 0.9f + (ent - g_edicts));
	for (int i = 0; i < BOT_MOVES_PER_FRAME; i++)
	{
		usercmd_t cmd = {0};
		short *delta = ent->client->ps.pmove.delta_angles;
		/* turn like a person, not a snap: at most 150 degrees a second */
		float turn = remainderf(target - actor->look_yaw, 360);
		float step = 150.0f * BOT_MOVE_MSEC / 1000;
		actor->look_yaw += Q_clamp(turn, -step, step);
		cmd.msec = BOT_MOVE_MSEC;
		cmd.angles[YAW] = (short)(ANGLE2SHORT(actor->look_yaw) - delta[YAW]);
		cmd.angles[PITCH] = (short)(ANGLE2SHORT(6) - delta[PITCH]);
		cmd.angles[ROLL] = (short)-delta[ROLL];
		if (level.time < actor->shuffle_until)
		{
			if (actor->crouching)
				cmd.upmove = -200;
			else
			{
				float dx = actor->shuffle_to[0] - ent->s.origin[0], dy = actor->shuffle_to[1] - ent->s.origin[1];
				if (dx * dx + dy * dy > 3 * 3)
				{
					float d = (atan2f(dy, dx) * 180 / M_PI - actor->look_yaw) * M_PI / 180;
					cmd.forwardmove = (short)(110 * cosf(d));
					cmd.sidemove = (short)(-110 * sinf(d));
				}
			}
		}
		ClientThink(ent, &cmd);
	}
}

static void
Bot_HoldVantage(edict_t *ent, bot_actor_t *actor)
{
	int number = actor->hold_target;
	edict_t *target = &g_edicts[number];
	gitem_t *sniper;

	if (!Bot_IsHighGround(target) || !Bot_AtVantage(ent, target))
	{
		actor->hold_target = 0;
		actor->target = number;
		Bot_EndGoal(ent, actor, false);
		return;
	}
	sniper = actor->sniper_hold ? BotCombat_Sniper(ent) : NULL;
	if (actor->zone_hold)
	{
		/* Hold it the way people do: with a gun that reaches, and leave when
		   it goes quiet, the ammo runs out, or someone it cannot see is
		   hitting it from the side. */
		const bot_personality_t *style = BotCombat_Personality(ent);
		bot_combat_t *combat = &actor->combat;
		if (combat->visible)
			actor->hold_contact = level.time;
		sniper = combat->visible ? BotCombat_Select(ent, combat) : NULL;
		if (!sniper)
			sniper = BotCombat_LongGun(ent);
		if (!sniper || level.time - actor->hold_contact > style->patience ||
			(combat->heard_kind == BOT_HEARD_HIT && level.time - combat->heard_at < 0.3f) ||
			actor->hold_health - ent->health >= 40)
			actor->hold_until = 0;
	}
	if (level.time < actor->hold_until && (!(actor->sniper_hold || actor->zone_hold) || sniper))
	{
		if (sniper)
		{
			BotCombat_Equip(ent, &actor->combat, sniper);
			if (!actor->perch_logged && ent->client->pers.weapon == sniper)
			{
				actor->perch_logged = true;
				if (Bot_CombatLog())
					gi.dprintf("bot_combat perch slot=%d id=%d name=%s weapon=%s %.1f %.1f %.1f\n",
						(int)(ent - g_edicts - 1), number, target->targetname ? target->targetname : "unnamed",
						sniper->classname, ent->s.origin[0], ent->s.origin[1], ent->s.origin[2]);
			}
			if (actor->combat.visible)
				BotCombat_Run(ent, &actor->combat, target);
			else
				Bot_HoldIdle(ent, actor, target, verification.bot == ent);
		}
		else
			Bot_HoldIdle(ent, actor, target, verification.bot == ent);
		return;
	}
	actor->hold_target = 0;
	actor->zone_hold = false;
	actor->ordered_vantage = false;
	if (verification.bot == ent && !verification.finished)
	{
		verification.vantage = number;
		gi.dprintf("bot_verify vantage %s %.1f %.1f %.1f\n",
			target->targetname ? target->targetname : "unnamed",
			ent->s.origin[0], ent->s.origin[1], ent->s.origin[2]);
		Bot_FinishVerification(verification.reached == verification.total);
	}
}

static qboolean
Bot_Diverged(const edict_t *ent, const bot_route_step_t *step)
{
	int axis;
	for (axis = 0; axis < 3; axis++)
	{
		if (fabsf(ent->s.origin[axis] - step->end[axis] * 0.125f) > 8)
			return true;
	}
	return false;
}

static void
Bot_StartEscape(edict_t *ent, bot_actor_t *actor, const bot_route_step_t *step)
{
	bot_route_step_t blocked = *step;
	Bot_GraphFailed(ent, actor);
	Bot_EndGoal(ent, actor, false);
	escapes_started++;
	actor->length = BotNav_Escape(ent, &blocked, actor->route);
	actor->recovering = actor->length > 0;
	VectorCopy(ent->s.origin, actor->progress_origin);
	if (!actor->recovering)
		escapes_failed++;
}

static void
Bot_RunEscape(edict_t *ent, bot_actor_t *actor)
{
	int i;
	for (i = 0; i < BOT_MOVES_PER_FRAME && !ent->deadflag; i++)
	{
		bot_route_step_t *step = &actor->route[actor->cursor++];
		ClientThink(ent, &step->cmd);
		if (ent->deadflag || Bot_Diverged(ent, step))
		{
			escapes_failed++;
			break;
		}
		if (actor->cursor == actor->length)
		{
			vec3_t movement;
			VectorSubtract(ent->s.origin, actor->progress_origin, movement);
			if (DotProduct(movement, movement) >= 10 * 10)
				escapes_completed++;
			else
				escapes_failed++;
			break;
		}
	}
	if (ent->deadflag || i < BOT_MOVES_PER_FRAME)
	{
		actor->recovering = false;
		Bot_ClearRoute(ent, actor);
	}
}

static void
Bot_DropLead(edict_t *ent, bot_actor_t *actor)
{
	BotNav_Stop(ent);
	actor->lead_steps = actor->loop_length = 0;
	actor->loop_tried = false;
	actor->partial = true;
	actor->extendable = false;
	/* Allow the current short move to finish if it is still usable. */
	if (actor->cursor == actor->length)
		actor->cursor = actor->length = 0;
}

static void
Bot_Move(edict_t *ent, bot_actor_t *actor)
{
	const edict_t *target = &g_edicts[actor->target];
	qboolean vantage = !actor->pursuing && Bot_IsHighGround(target);
	int i;

	for (i = 0; i < BOT_MOVES_PER_FRAME; i++)
	{
		if (ent->deadflag)
			return;
		if (actor->cursor < actor->length)
		{
			bot_route_step_t *step = &actor->route[actor->cursor++];
			int old_water = ent->waterlevel;
			qboolean grounded = ent->groundentity != NULL;
			qboolean wants_move = step->cmd.forwardmove || step->cmd.sidemove || step->cmd.upmove;
			float old_z = ent->s.origin[2];
			vec3_t before, movement;
			VectorCopy(ent->s.origin, before);
			ClientThink(ent, &step->cmd);
			Bot_TrackTraversal(ent, step, old_water, grounded, old_z);
			if (ent->deadflag)
				return;
			if (Bot_Diverged(ent, step))
			{
				vec3_t expected;
				int axis;

				VectorSubtract(ent->s.origin, before, movement);
				for (axis = 0; axis < 3; axis++)
					expected[axis] = step->end[axis] * 0.125f - before[axis];
				if (actor->target && !vantage && actor->retry[actor->target] > level.time)
					Bot_EndGoal(ent, actor, true);
				else if (wants_move && (DotProduct(movement, movement) < 4 * 4 ||
					DotProduct(movement, expected) < 0.5f * DotProduct(expected, expected)))
					Bot_StartEscape(ent, actor, step);
				else if (!actor->fine)
				{
					/* We moved, but a collision or landing changed where we ended up. */
					BotNav_Stop(ent);
					actor->cursor = actor->length = actor->lead_steps = 0;
					actor->partial = actor->extendable = false;
					actor->fine = true;
				}
				else
					Bot_EndGoal(ent, actor, false);
				return;
			}
			VectorSubtract(ent->s.origin, actor->progress_origin, movement);
			if (DotProduct(movement, movement) >= 10 * 10)
			{
				VectorCopy(ent->s.origin, actor->progress_origin);
				actor->stall_msec = 0;
			}
			else if (wants_move)
			{
				actor->stall_msec += step->cmd.msec;
				if (actor->stall_msec >= BOT_STALL_MSEC)
				{
					Bot_StartEscape(ent, actor, step);
					return;
				}
			}
			if (actor->lead_steps && actor->cursor == actor->lead_steps)
			{
				if ((vantage && Bot_AtVantage(ent, target)) ||
					(actor->target && !vantage && actor->retry[actor->target] > level.time))
				{
					Bot_EndGoal(ent, actor, true);
					return;
				}
				if (!BotNav_MatchesStart(ent, &actor->lead_end))
				{
					actor->length = actor->cursor;
					Bot_DropLead(ent, actor);
					return;
				}
				if (actor->length == actor->lead_steps)
					return;
				actor->lead_steps = 0;
			}
		}
		else if (vantage)
			Bot_Steer(ent, target->s.angles[YAW], 0, 0);
	}
	if (actor->cursor == actor->length)
	{
		qboolean arrived = actor->retry[actor->target] > level.time;
		if (vantage)
			arrived = Bot_AtVantage(ent, target);
		else if (actor->pursuing)
			arrived = !actor->partial;
		if (actor->partial && !arrived)
		{
			actor->cursor = actor->length = 0;
			actor->partial = actor->fine = actor->extendable = false;
			return;
		}
		Bot_EndGoal(ent, actor, arrived);
	}
}

static qboolean
Bot_FightOrChoosePerch(edict_t *ent, bot_actor_t *actor, qboolean was_fighting)
{
	gitem_t *weapon, *sniper = BotCombat_Sniper(ent);
	qboolean going_to_perch = actor->target && Bot_IsHighGround(&g_edicts[actor->target]);
	if (going_to_perch && Brain_IsZone(&g_edicts[actor->target]))
		sniper = BotCombat_LongGun(ent);

	/* Preserve movement inputs until we can leave a special traversal link. */
	if (!ent->groundentity || ent->waterlevel >= 2 || (actor->cursor < actor->length &&
		actor->route[actor->cursor].kind != BOT_MOVE_WALK))
		return false;

	qboolean healing = Bot_IsPickup(&g_edicts[actor->target]) && Bot_Hurt(ent) &&
		!strncmp(g_edicts[actor->target].classname, "item_health", 11);
	qboolean escaping = Bot_IsSurvivor(ent) && actor->combat.visible && actor->combat.dangers;
	if (!escaping && healing && (!actor->combat.visible || actor->combat.distance > BOT_PERCH_DEFENSE_RANGE))
		return false;
	if (!going_to_perch && actor->ordered_vantage)
	{
		int perch = Bot_FindVantage(ent, actor);
		if (perch)
		{
			Bot_ClearRoute(ent, actor);
			actor->target = perch;
			going_to_perch = true;
		}
	}
	else if (going_to_perch && !sniper && !actor->ordered_vantage)
	{
		Bot_ClearRoute(ent, actor);
		going_to_perch = false;
	}

	/* A runner cannot stop for every distant fight. Close threats and
	 * the opposing carrier can still interrupt the trip. */
	if (actor->combat.visible && actor->combat.enemy != actor->focus &&
		((actor->role == BOT_RETURN && actor->combat.distance > 240) ||
		 ((actor->role == BOT_STEAL || actor->role == BOT_RECOVER ||
		   actor->role == BOT_ESCORT || actor->role == BOT_INTERCEPT || actor->role == BOT_ASSIST ||
		   (actor->role == BOT_REGROUP && !Bot_IsSurvivor(ent))) &&
		  actor->combat.distance > 370 && actor->combat.enemy != BotOrders_Get(ent)->threat)))
		return false;
	if (actor->role == BOT_COVER && actor->pursuing && actor->combat.distance > 160)
		return false;
	if (!escaping && level.time < actor->disengage_until)
		return false;
	if (actor->role != BOT_RETURN && !DM_IsZombie(ent) && BotCombat_FaceHit(ent, &actor->combat))
	{
		int resume = actor->target;
		Bot_ClearRoute(ent, actor);
		actor->target = resume;
		return true;
	}
	weapon = BotCombat_Select(ent, &actor->combat);
	/* On the way to a perch it ignores far fights; on the way to other high
	   ground it answers anyone near enough to matter. */
	float defense = going_to_perch && Brain_IsZone(&g_edicts[actor->target]) ? 400 : BOT_PERCH_DEFENSE_RANGE;
	/* Even with no usable gun, keep a way out while facing the threat. */
	if ((escaping || !going_to_perch || actor->combat.distance < defense) &&
		(BotCombat_PrepareThrow(ent, &actor->combat) || weapon ||
			(escaping && level.framenum >= actor->combat.react_frame)))
	{
		int resume = actor->target;
		if (!escaping && !going_to_perch && was_fighting && actor->still_frames >= 12 &&
			actor->combat.distance > KNIFE_REACH)
		{
			actor->disengage_until = level.time + 1.5f;
			actor->pursue_after = actor->disengage_until;
			return false;
		}
		Bot_ClearRoute(ent, actor);
		actor->target = resume;
		BotCombat_Equip(ent, &actor->combat, weapon);
		BotCombat_Run(ent, &actor->combat, NULL);
		return true;
	}
	if (going_to_perch)
		BotCombat_Equip(ent, &actor->combat, sniper);
	return false;
}

static void
Bot_StartPursuit(edict_t *ent, bot_actor_t *actor)
{
	if (Bot_IsSurvivor(ent))
		return;
	const bot_combat_t *combat = &actor->combat;
	const float *where = NULL;
	vec3_t delta;

	vec3_t rival;

	/* An opponent it lost sight of, or else what it last heard or was hit
	   from, or else where a rival it holds a grudge against was last seen. */
	if (combat->enemy && level.framenum >= combat->react_frame)
	{
		if (Brain_WantsChase(ent, &g_edicts[combat->enemy]))
			where = combat->last_seen;
	}
	else if (!combat->enemy && combat->heard_kind != BOT_HEARD_NONE && level.time < combat->heard_until)
	{
		if (BotCombat_Personality(ent)->investigates)
			where = combat->heard;
	}
	else if (!combat->enemy && Brain_HuntTarget(ent, rival))
		where = rival;
	if (!where || actor->pursue_after > level.time)
		return;
	VectorSubtract(where, ent->s.origin, delta);
	if (DotProduct(delta, delta) <= 72 * 72)
		return;
	VectorCopy(where, actor->pursuit_origin);
	actor->pursuing = true;
}

static void
Bot_StartRoute(edict_t *ent, bot_actor_t *actor, int length)
{
	actor->length = length;
	actor->stall_msec = 0;
	VectorCopy(ent->s.origin, actor->progress_origin);
	Bot_Move(ent, actor);
}

static qboolean
Bot_FinishNearbyPickup(edict_t *ent, bot_actor_t *actor, bot_frame_budget_t *budget, bot_frame_profile_t *profile)
{
	if (!actor->target || actor->pursuing || !Bot_IsPickup(&g_edicts[actor->target]) ||
		!ent->groundentity || ent->waterlevel >= 2 || level.time < actor->next_direct || !budget->local_moves)
		return false;
	if (actor->cursor < actor->length && ((!actor->partial && !actor->lead_steps) ||
		actor->route[actor->cursor].kind != BOT_MOVE_WALK))
		return false;

	/* A patrol may cross the approach to its own pickup. Keep the pending
	 * route until normal player movement proves we can actually touch it. */
	bot_route_step_t direct[BOT_APPROACH_STEPS];
	actor->next_direct = level.time + 0.4f;
	int length = BotNav_DirectPickup(ent, &g_edicts[actor->target], &budget->local_moves, direct);
	if (!length)
		return false;
	int target = actor->target;
	Bot_ClearRoute(ent, actor);
	actor->target = target;
	memcpy(actor->route, direct, length * sizeof(*direct));
	if (profile)
		profile->direct++;
	Bot_StartRoute(ent, actor, length);
	return true;
}

static int
Bot_PlanRoute(edict_t *ent, bot_actor_t *actor, bot_frame_budget_t *budget,
		bot_frame_profile_t *profile, qboolean verify, qboolean *partial)
{
	static cvar_t *nav_msec;
	if (!nav_msec)
		nav_msec = gi.cvar("bot_nav_msec", "8", 0);
	float msec = isfinite(nav_msec->value) ? nav_msec->value : 8;
	long long now = BotNav_TimeUS();
	if (!budget->deadline)
		budget->deadline = now + (long long)(1000 * Q_clamp(msec, 1, 20) / G_FramesPerStep());
	if (now >= budget->deadline)
	{
		budget->search = 0;
		return 0;
	}
	/* The frame's search time is shared: while another search is in progress, the first
	 * searcher takes at most half, so one long search never holds every frame. */
	long long deadline = budget->deadline;
	int share = budget->search;
	if (!budget->searchers && BotNav_Active() + !BotNav_Searching(ent) > 1)
	{
		deadline = now + (budget->deadline - now) / 2;
		share = Q_max(1, share / 2);
	}
	if (!BotNav_Searching(ent))
		Bot_SetGoal(ent, actor);
	if (profile)
	{
		profile->planner_slot = ent - g_edicts - 1;
		profile->goal = actor->target;
		if (actor->lead_steps && actor->cursor < actor->lead_steps)
			profile->lookahead_slices++;
	}

	/* Important retries can explore farther from the goal before giving up. */
	int deferrals = actor->deferred[actor->target];
	float retry_time = 0;
	if (deferrals)
	{
		qboolean important = Bot_IsHighGround(&g_edicts[actor->target]) ||
			(g_edicts[actor->target].item && (g_edicts[actor->target].item->flags & IT_WEAPON));
		retry_time = important ? (deferrals >= 2 ? -1 : 6) : 3;
	}
	int result = BotNav_Search(ent, share, deadline, verify ? 0 : level.time - actor->search_started,
		retry_time, actor->route + actor->lead_steps, partial, &actor->route_end, profile ? &profile->nav : NULL);
	budget->search -= share;
	budget->searchers++;
	if (profile)
		profile->searchers++;
	return result;
}

static void
Bot_PlanFailed(edict_t *ent, bot_actor_t *actor, bot_frame_profile_t *profile, int result)
{
	if (actor->hop_search)
	{
		/* the graph said this way worked: mark the edge, keep the goal */
		BotNav_Stop(ent);
		Bot_GraphFailed(ent, actor);
		return;
	}
	if (result == BOT_NAV_DEFERRED)
	{
		if (actor->target && actor->deferred[actor->target] < 4)
			actor->deferred[actor->target]++;
		if (profile)
			profile->deferred++;
		Bot_EndGoal(ent, actor, false);
	}
	else if (!actor->fine)
	{
		actor->fine = true;
		BotNav_Stop(ent);
	}
	else
		Bot_EndGoal(ent, actor, false);
}

static void
Bot_RunLead(edict_t *ent, bot_actor_t *actor, bot_frame_budget_t *budget, bot_frame_profile_t *profile)
{
	if (!actor->loop_length && actor->cursor == actor->lead_steps && !BotNav_MatchesStart(ent, &actor->lead_end))
	{
		actor->length = actor->cursor;
		Bot_DropLead(ent, actor);
		return;
	}

	if (actor->length == actor->lead_steps && budget->search && BotNav_CanSearch(ent))
	{
		qboolean partial;
		int result = Bot_PlanRoute(ent, actor, budget, profile, false, &partial);
		if (result > 0)
		{
			BotNav_Stop(ent);
			actor->length += result;
			actor->partial = partial || actor->hop_search;
			actor->extendable = actor->partial;
			if (profile)
			{
				profile->joined_routes++;
				if (partial)
					profile->partial++;
			}
		}
		else if (result < 0)
		{
			Bot_DropLead(ent, actor);
			actor->next_approach = level.time + 0.6f;
			if (!actor->length || result == BOT_NAV_DEFERRED)
			{
				Bot_PlanFailed(ent, actor, profile, result);
				return;
			}
		}
	}
	if (actor->cursor == actor->length && actor->lead_steps && !actor->loop_length &&
		!actor->loop_tried && budget->local_moves >= BOT_WAIT_LOOP_STEPS)
	{
		actor->loop_length = BotNav_WaitLoop(ent, &actor->route[actor->cursor - 1],
			&actor->lead_end, &budget->local_moves, actor->wait_loop);
		actor->loop_cursor = 0;
		actor->loop_tried = !actor->loop_length;
		if (actor->loop_length && profile)
			profile->wait_loops++;
	}
	if (actor->loop_length)
	{
		for (int i = 0; i < BOT_MOVES_PER_FRAME; i++)
		{
			bot_route_step_t *step = &actor->wait_loop[actor->loop_cursor++];
			ClientThink(ent, &step->cmd);
			if (ent->deadflag || Bot_Diverged(ent, step))
			{
				actor->length = actor->cursor;
				Bot_DropLead(ent, actor);
				return;
			}
			if (actor->loop_cursor == actor->loop_length)
			{
				actor->loop_length = 0;
				break;
			}
		}
		return;
	}
	if (actor->cursor < actor->length)
	{
		if (actor->cursor == actor->lead_steps)
			actor->lead_steps = 0;
		Bot_Move(ent, actor);
	}
	else
	{
		if (profile)
			profile->waiting++;
		Bot_Scan(ent, actor, profile);
	}
}

static void
Bot_StartLocalRoute(edict_t *ent, bot_actor_t *actor, int length,
		bot_frame_budget_t *budget, bot_frame_profile_t *profile, qboolean clear_walk)
{
	actor->partial = true;
	actor->cursor = 0;
	actor->loop_tried = false;
	if (clear_walk || (!actor->target && !actor->pursuing))
	{
		actor->lead_steps = 0;
		actor->extendable = false;
		Bot_StartRoute(ent, actor, length);
		return;
	}
	actor->lead_steps = actor->length = length;
	actor->stall_msec = 0;
	VectorCopy(ent->s.origin, actor->progress_origin);
	Bot_RunLead(ent, actor, budget, profile);
}

/* Remember grounded positions for short detours. A teleport or respawn
 * invalidates the trail, and every retrace is checked against current solids. */
static void
Bot_RecordTrail(edict_t *ent, bot_actor_t *actor)
{
	if (!ent->groundentity || ent->waterlevel >= 2)
		return;
	if (actor->trail_count)
	{
		int last = (actor->trail_next + ARRLEN(actor->trail) - 1) % ARRLEN(actor->trail);
		vec3_t delta;
		VectorSubtract(ent->s.origin, actor->trail[last], delta);
		float distance = VectorLength(delta);
		if (distance < 64)
			return;
		if (distance > 320)
			actor->trail_count = 0;
	}
	VectorCopy(ent->s.origin, actor->trail[actor->trail_next]);
	actor->trail_next = (actor->trail_next + 1) % ARRLEN(actor->trail);
	if (actor->trail_count < ARRLEN(actor->trail))
		actor->trail_count++;
}

static int
Bot_Patrol(edict_t *ent, bot_actor_t *actor, const vec3_t goal, bot_frame_budget_t *budget, bot_frame_profile_t *profile)
{
	const float *previous = NULL;
	for (int i = 1; i <= actor->trail_count; i++)
	{
		int index = (actor->trail_next + ARRLEN(actor->trail) - i) % ARRLEN(actor->trail);
		const float *point = actor->trail[index];
		float distance = hypotf(point[0] - ent->s.origin[0], point[1] - ent->s.origin[1]);
		if (distance >= 72 && distance <= 192 && fabsf(point[2] - ent->s.origin[2]) <= 20)
		{
			previous = point;
			break;
		}
	}
	int length = BotNav_Patrol(ent, goal, previous, &budget->local_moves, actor->route, &actor->lead_end);
	if (length && profile)
		profile->patrols++;
	return length;
}

/* A straight walk toward a goal behind a wall only presses the bot into the
 * wall. Take it when the goal is close, or the way on from its end is open
 * (a step up or a ramp counts as open). */
static qboolean
Bot_ApproachOpen(edict_t *ent, const vec3_t goal, const bot_nav_start_t *end)
{
	vec3_t from, to, direction;
	for (int i = 0; i < 3; i++)
		from[i] = end->state.origin[i] * 0.125f;
	VectorSubtract(goal, from, direction);
	direction[2] = 0;
	float distance = VectorNormalize(direction);
	if (distance <= 48)
		return true;
	for (int raise = 18; raise >= 0; raise -= 18)
	{
		vec3_t start;
		VectorCopy(from, start);
		start[2] += raise;
		VectorMA(start, Q_min(distance, 96), direction, to);
		trace_t tr = gi.trace(start, ent->mins, ent->maxs, to, ent, MASK_PLAYERSOLID);
		if (tr.startsolid)
			continue;
		return tr.fraction == 1 || tr.plane.normal[2] >= 0.7f;
	}
	return false;
}

/* Leave a quick launch to the hunters closest to the pad. Others
 * can attack the ledge directly instead of queuing at one takeoff. */
static qboolean
Bot_PreferPad(edict_t *ent, bot_actor_t *actor, int skill)
{
	vec3_t pad;
	if ((Z_CanGrapple(ent) && Z_HasMutation(ent, MUT_TENTACLES)) ||
		!BotNav_PadApproach(ent->s.origin, actor->pursuit_origin, pad))
		return false;

	static const float patience[] = {3.0f, 2.0f, 1.2f, 0.8f};
	if (!actor->pad_until)
		actor->pad_until = level.time + patience[skill];
	if (level.time >= actor->pad_until)
		return false; /* The ballistic estimate doesn't prove a route. */

	float run = hypotf(ent->s.origin[0] - pad[0], ent->s.origin[1] - pad[1]);
	if (run > 700 - skill * 140)
		return false;
	int places = skill >= 2 ? 1 : 3 - skill;
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *other = &g_edicts[i];
		if (other == ent || !other->inuse || !other->client || !(other->svflags & SVF_BOT) ||
			other->deadflag || !DM_IsZombie(other) || BotOrders_Get(other)->focus != actor->focus ||
			other->client->claw_windup || (other->client->ps.pmove.pm_flags & PMF_GRAPPLING))
			continue;
		float d = hypotf(other->s.origin[0] - pad[0], other->s.origin[1] - pad[1]);
		if ((d < run || (d == run && other < ent)) && !--places)
			return false;
	}
	return true;
}

/* Avoid sending two hunters through the same player-sized opening at
 * the rim. Only look at committed climbs, never the target's future path. */
static qboolean
Bot_CrowdedLedge(edict_t *ent, const bot_actor_t *actor)
{
	vec3_t lip;
	if (!BotNav_Ledge(ent, ent->s.origin, actor->pursuit_origin, lip))
		return false;
	for (int i = 0; i < game.maxclients; ++i)
	{
		const bot_actor_t *other = actors[i];
		if (!other || other == actor || other->focus != actor->focus ||
			other->cursor >= other->length || other->route[other->cursor].kind != BOT_MOVE_CLIMB)
			continue;
		const short *landing = other->route[other->length - 1].end;
		if (fabsf(landing[2] * 0.125f - lip[2] - 24) < 40 &&
			hypotf(landing[0] * 0.125f - lip[0], landing[1] * 0.125f - lip[1]) < 52)
			return true;
	}
	return false;
}

/* A blocked or occupied edge may still have a clear landing a few
 * steps to either side. Stay on a surface connected to the target. */
static qboolean
Bot_SideLanding(edict_t *ent, const vec3_t goal, float offset, vec3_t landing)
{
	vec3_t start, end, along = {ent->s.origin[1] - goal[1], goal[0] - ent->s.origin[0], 0};
	if (VectorNormalize(along) < 1)
		return false;
	VectorMA(goal, offset, along, start);
	VectorCopy(start, end);
	start[2] += 24;
	end[2] -= 48;
	trace_t floor = gi.trace(start, NULL, NULL, end, ent, MASK_SOLID);
	if (floor.startsolid || floor.fraction == 1 || floor.plane.normal[2] < 0.7f)
		return false;
	VectorCopy(floor.endpos, landing);
	landing[2] += 24;
	VectorCopy(goal, end);
	return fabsf(landing[2] - goal[2]) <= 24 &&
		gi.trace(landing, NULL, NULL, end, ent, MASK_SOLID).fraction == 1;
}

/* Reconsider the actual perch even during a walk or a graph search.
 * Only replace the current plan after proving a landing with Pmove. */
static qboolean
Bot_HuntClimb(edict_t *ent, bot_actor_t *actor, bot_frame_budget_t *budget)
{
	const float *goal = actor->pursuit_origin;
	if (!actor->pursuing || actor->role != BOT_HUNT || !ent->groundentity ||
		goal[2] < ent->s.origin[2] + 76 || level.time < actor->next_climb ||
		ent->client->grapple_ready > level.time || ent->client->claw_windup ||
		ent->client->ps.stats[STAT_GRAPPLE_FLIGHT] || ent->waterlevel >= 2 ||
		(actor->cursor < actor->length && actor->route[actor->cursor].kind != BOT_MOVE_WALK))
		return false;

	int skill = actor->combat.difficulty;
	if (Bot_PreferPad(ent, actor, skill))
		return false;
	if (budget->climb_moves < BOT_CLIMB_STEPS)
	{
		if (actor->length || BotNav_Searching(ent))
			return false;
		Bot_Scan(ent, actor, NULL);
		return true;
	}
	static const float retry[] = {0.9f, 0.55f, 0.3f, 0.2f};
	actor->next_climb = level.time + retry[skill];
	bot_route_step_t route[BOT_CLIMB_STEPS];
	bot_nav_start_t end;
	int length = 0;
	qboolean flank = skill >= 2 && (actor->climb_probe || Bot_CrowdedLedge(ent, actor));
	/* Alternate shoulders after a miss. Experienced hunters can probe
	 * both sides before moving, within the shared simulation budget. */
	int tries = skill >= 2 ? skill : 1;
	for (int i = 0; i < tries && budget->climb_moves > 0; ++i)
	{
		vec3_t side;
		const float *aim = goal;
		int probe = flank ? (i + 1) % tries : i;
		if (probe)
		{
			int sign = ((ent - g_edicts) + actor->climb_probe + probe) & 1 ? 1 : -1;
			if (!Bot_SideLanding(ent, goal, sign * 56, side))
				continue;
			aim = side;
		}
		length = BotNav_Climb(ent, aim, &budget->climb_moves, route, &end);
		if (length)
			break;
	}
	if (!length)
	{
		actor->climb_probe++;
		return false;
	}
	actor->climb_probe = 0;
	Bot_ClearRoute(ent, actor);
	actor->pursuing = actor->partial = true;
	memcpy(actor->route, route, length * sizeof(*route));
	Bot_StartRoute(ent, actor, length);
	return true;
}

/* Walking toward a survivor on a suspended platform can put the whole
 * pack under its overhang. Fan out until the near rim is visible and
 * there's room to pull a player-sized hull past the underside. */
static qboolean
Bot_GrappleApproach(edict_t *ent, const vec3_t goal, vec3_t point)
{
	vec3_t delta, lip;
	VectorSubtract(ent->s.origin, goal, delta);
	float rise = -delta[2];
	if (rise > PP_GRAPPLE_RANGE)
		return false;
	float run = hypotf(delta[0], delta[1]);
	float clearance = Q_max(128, rise * 0.35f);
	if (VectorLength(delta) > PP_GRAPPLE_RANGE || run > clearance + 160)
	{
		VectorSet(point, goal[0], goal[1], ent->s.origin[2]);
		return true;
	}
	float yaw = run > 32 ? atan2f(delta[1], delta[0]) : (ent - g_edicts) * (M_PI / 4);
	static const int turns[] = {0, 1, -1, 2, -2, 3, -3, 4};
	for (int i = 0; i < ARRLEN(turns); ++i)
	{
		float angle = yaw + turns[i] * (M_PI / 4);
		vec3_t direction = {cosf(angle), sinf(angle), 0}, start;
		VectorMA(ent->s.origin, clearance, direction, point);
		/* Don't retreat into a wall. Check beyond the next few walking
		 * commands, allowing for a normal step up. */
		vec3_t step;
		VectorCopy(ent->s.origin, start);
		start[2] += 18;
		VectorMA(start, Q_min(clearance, 256), direction, step);
		trace_t walk = gi.trace(start, ent->mins, ent->maxs, step, ent, MASK_PLAYERSOLID);
		if (walk.startsolid || walk.fraction < 1)
			continue;
		if (!BotNav_Ledge(ent, point, goal, lip))
			continue;
		VectorCopy(point, start);
		start[2] += ent->viewheight;
		lip[2] -= 2;
		trace_t shot = gi.trace(start, NULL, NULL, lip, ent, MASK_SOLID);
		if (!shot.startsolid && shot.fraction >= 0.999f)
			return true;
	}
	return false;
}

static int
Bot_LocalMove(edict_t *ent, bot_actor_t *actor, const vec3_t goal,
		bot_frame_budget_t *budget, bot_frame_profile_t *profile, qboolean *clear_walk)
{
	int length = 0;
	vec3_t pad, approach;
	qboolean via_pad = clear_walk && !actor->path_count &&
		BotNav_PadApproach(ent->s.origin, goal, pad);
	if (budget->local_moves > 0 && level.time >= actor->next_approach)
	{
		actor->next_approach = level.time + 0.4f;
		qboolean hunt = clear_walk && actor->pursuing && actor->role == BOT_HUNT &&
			Z_CanGrapple(ent) && actor->pursuit_origin[2] >= ent->s.origin[2] + 76 &&
			ent->client->grapple_ready <= level.time;
		if (clear_walk && !hunt)
			length = BotNav_Climb(ent, goal, &budget->local_moves, actor->route, &actor->lead_end);
		if (hunt && !via_pad && !actor->path_count && ent->groundentity &&
			Bot_GrappleApproach(ent, goal, approach))
		{
			length = BotNav_Approach(ent, approach, &budget->local_moves, actor->route, &actor->lead_end);
			if (length)
			{
				*clear_walk = true;
				actor->next_approach = level.time;
				return length;
			}
		}
		if (!length)
		{
			/* The approach may lead away from the target. Leave the last
			 * few strides to the jump search, including the takeoff. */
			if (via_pad)
			{
				if (hypotf(pad[0] - ent->s.origin[0], pad[1] - ent->s.origin[1]) < 230)
					return 0;
				pad[2] = ent->s.origin[2];
				goal = pad;
			}
			length = BotNav_Approach(ent, goal, &budget->local_moves, actor->route, &actor->lead_end);
			if (length && !Bot_ApproachOpen(ent, goal, &actor->lead_end))
			{
				length = 0;
				if (profile)
					profile->walled++;
			}
		}
		/* A long, verified walk on the goal's floor can continue
		 * without reserving a search slot at the end of this segment. */
		if (clear_walk && length >= 16 && ent->groundentity && ent->waterlevel < 2 &&
			actor->lead_end.water < 2 && (actor->lead_end.state.pm_flags & PMF_ON_GROUND) &&
			fabsf(goal[2] - ent->s.origin[2]) <= 24)
		{
			const short *end = actor->lead_end.state.origin;
			float before = hypotf(goal[0] - ent->s.origin[0], goal[1] - ent->s.origin[1]);
			float after = hypotf(goal[0] - end[0] * 0.125f, goal[1] - end[1] * 0.125f);
			if (before - after >= 64 && fabsf(goal[2] - end[2] * 0.125f) <= 24)
			{
				vec3_t target;
				VectorCopy(goal, target);
				trace_t tr = gi.trace(ent->s.origin, NULL, NULL, target, ent, MASK_SOLID);
				*clear_walk = !tr.startsolid && tr.fraction == 1;
			}
		}
	}
	if (!length && !via_pad && budget->local_moves > 0)
		length = Bot_Patrol(ent, actor, goal, budget, profile);
	return length;
}

static void
Bot_LogGoal(const edict_t *ent, int target)
{
	if (target && Bot_CombatLog())
		gi.dprintf("bot_goal slot=%d target=%s id=%d health=%d\n",
			(int)(ent - g_edicts - 1), g_edicts[target].classname, target, ent->health);
}

/* Availability can change between decisions: another player may take an
 * objective, or an incidental pickup may fill this bot's inventory. */
static qboolean
Bot_PlanStopAvailable(edict_t *ent, bot_actor_t *actor, int number, const bot_loadout_t *loadout)
{
	edict_t *item = &g_edicts[number];
	if (actor->retry[number] > level.time)
		return false;
	if (Bot_IsVantage(item) && BotCombat_Sniper(ent) && BotCombat_Personality(ent)->perches)
		return true;
	if (Bot_IsHighGround(item))
		return !Bot_Hurt(ent) && Brain_ZoneUsable(ent);
	return Bot_IsPickup(item) && Bot_ItemValue(ent, item, loadout) > 0;
}

static void
Bot_ReviewGoal(edict_t *ent, bot_actor_t *actor)
{
	bot_plan_t *plan = &actor->plan;
	qboolean hurt = Bot_Hurt(ent);
	if (actor->ordered_vantage || (actor->hold_target && !hurt) || level.time < actor->next_decision)
		return;
	actor->next_decision = level.time + 0.8f;
	if (actor->target)
	{
		float timeout = Bot_IsHighGround(&g_edicts[actor->target]) ? 12 : 4;
		float distance = Bot_TravelDistance(ent->s.origin, g_edicts[actor->target].s.origin);
		if (actor->tracked_goal != actor->target || distance < actor->goal_best_distance - 24)
		{
			actor->tracked_goal = actor->target;
			actor->goal_best_distance = distance;
			actor->goal_progress_time = level.time;
		}
		else if (level.time - actor->goal_progress_time > timeout &&
			(actor->partial || actor->cursor == actor->length) && !actor->extendable)
		{
			int blocked = actor->target;
			Bot_EndGoal(ent, actor, false);
			actor->retry[blocked] = level.time + 16;
		}
	}

	bot_loadout_t loadout = {0};
	Bot_ReadLoadout(ent, &loadout);
	int old_destination = plan->count ? plan->stops[plan->count - 1] : 0;
	int destination = old_destination;
	if (destination && !Bot_PlanStopAvailable(ent, actor, destination, &loadout))
	{
		plan->count = 0;
		destination = 0;
	}
	if (!destination || hurt || level.time >= plan->committed_until)
	{
		int best = Bot_Destination(ent, actor, &loadout, hurt ? 0 : destination);
		if (actor->hold_target && (!best || strncmp(g_edicts[best].classname, "item_health", 11)))
			return;
		qboolean advanced = plan->count == 1 && !hurt &&
			Bot_TravelDistance(plan->planned_from, ent->s.origin) >= 180;
		if (best != destination || advanced)
		{
			destination = best;
			Bot_BuildPlan(ent, actor, &loadout, destination);
		}
	}

	int keep = 0;
	for (int i = 0; i < plan->count; i++)
	{
		int number = plan->stops[i];
		if (number != destination && (hurt || !Bot_PlanStopAvailable(ent, actor, number, &loadout) ||
			!Bot_StopKind(ent, &g_edicts[number], &loadout)))
			continue;
		plan->stops[keep++] = number;
	}
	plan->count = keep;
	int next = keep ? plan->stops[0] : 0;
	if (next && (destination != old_destination || next != actor->target) && Bot_CombatLog())
	{
		gi.dprintf("bot_plan slot=%d destination=%s next=%s objectives=%d\n", (int)(ent - g_edicts - 1),
			g_edicts[destination].classname, g_edicts[next].classname, keep);
		for (int i = 0; i < keep; i++)
		{
			edict_t *item = &g_edicts[plan->stops[i]];
			gi.dprintf("bot_objective slot=%d order=%d item=%s id=%d\n",
				(int)(ent - g_edicts - 1), i + 1, item->classname, plan->stops[i]);
		}
	}
	if (next != actor->target)
	{
		Bot_ClearRoute(ent, actor);
		actor->target = next;
		actor->hold_target = 0;
		Bot_LogGoal(ent, next);
	}
}

/* Remember the way back to air while the head is under water. */
static void
Bot_TrackDive(edict_t *ent, bot_actor_t *actor)
{
	if (ent->waterlevel < 3)
	{
		if (actor->surfacing && Bot_CombatLog())
			gi.dprintf("bot_air breathe slot=%d air=%.1f\n", (int)(ent - g_edicts - 1),
				ent->air_finished - level.time);
		VectorCopy(ent->s.origin, actor->air_origin);
		actor->dive_count = 0;
		actor->surfacing = false;
		return;
	}
	/* Retrace the outbound path without adding the return trip to it. */
	if (actor->surfacing)
		return;
	if (actor->dive_count)
	{
		vec3_t delta;
		VectorSubtract(ent->s.origin, actor->dive[actor->dive_count - 1], delta);
		if (VectorLength(delta) < BOT_DIVE_SPACING)
			return;
	}
	if (actor->dive_count == BOT_DIVE_POINTS)
	{
		/* Planned routes surface well within this distance. */
		memmove(actor->dive, actor->dive + 1, (BOT_DIVE_POINTS - 1) * sizeof(*actor->dive));
		actor->dive_count--;
	}
	VectorCopy(ent->s.origin, actor->dive[actor->dive_count]);
	actor->dive_count++;
}

/* Seconds needed to swim back along the breadcrumbs to the last breath. */
static float
Bot_DiveSeconds(const edict_t *ent, const bot_actor_t *actor)
{
	const float *from = ent->s.origin;
	float distance = 0;
	vec3_t delta;
	for (int i = actor->dive_count - 1; i >= 0; i--)
	{
		VectorSubtract(actor->dive[i], from, delta);
		distance += VectorLength(delta);
		from = actor->dive[i];
	}
	VectorSubtract(actor->air_origin, from, delta);
	distance += VectorLength(delta);
	return distance / BOT_SWIM_SPEED;
}

/* Whether the route being followed brings the head out of the water in time. */
static qboolean
Bot_RouteBreathes(const edict_t *ent, const bot_actor_t *actor, float seconds)
{
	int last = actor->cursor + (int)(seconds * 1000 / BOT_MOVE_MSEC);
	if (last > actor->length)
		last = actor->length;
	for (int i = actor->cursor; i < last; i++)
	{
		vec3_t head;
		for (int axis = 0; axis < 3; axis++)
			head[axis] = actor->route[i].end[axis] * 0.125f;
		head[2] += ent->viewheight;
		if (!(gi.pointcontents(head) & MASK_WATER))
			return true;
	}
	return false;
}

static qboolean
Bot_NeedsAir(edict_t *ent, const bot_actor_t *actor)
{
	if (ent->waterlevel < 3)
		return false;
	if (actor->surfacing)
		return true;
	float air = ent->air_finished - level.time;
	return air <= Bot_DiveSeconds(ent, actor) + BOT_AIR_MARGIN &&
		!Bot_RouteBreathes(ent, actor, air - 1);
}

/* Swim back toward the last breath: straight to the earliest point in clear
 * view, otherwise to the breadcrumb we passed last. Waiting for the planner
 * with the head under water would drown the bot. */
static void
Bot_Surface(edict_t *ent, bot_actor_t *actor)
{
	if (!actor->surfacing)
	{
		if (Bot_CombatLog())
			gi.dprintf("bot_air surface slot=%d air=%.1f back=%.1f crumbs=%d at %.0f %.0f %.0f breath %.0f %.0f %.0f\n",
				(int)(ent - g_edicts - 1), ent->air_finished - level.time, Bot_DiveSeconds(ent, actor),
				actor->dive_count, ent->s.origin[0], ent->s.origin[1], ent->s.origin[2],
				actor->air_origin[0], actor->air_origin[1], actor->air_origin[2]);
		actor->recovering = false;
		actor->hold_target = 0;
		if (actor->target || actor->pursuing || actor->length)
			Bot_EndGoal(ent, actor, false);
		else
			BotNav_Stop(ent);
		actor->surfacing = true;
	}

	for (int i = 0; i < BOT_MOVES_PER_FRAME && !ent->deadflag && ent->waterlevel >= 3; i++)
	{
		const float *goal = actor->dive_count ? actor->dive[actor->dive_count - 1] : actor->air_origin;
		for (int j = -1; j < actor->dive_count - 1; j++)
		{
			const float *point = j < 0 ? actor->air_origin : actor->dive[j];
			vec3_t end;
			VectorCopy(point, end);
			trace_t tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, end, ent, MASK_PLAYERSOLID);
			if (!tr.startsolid && tr.fraction == 1)
			{
				actor->dive_count = j + 1;
				goal = point;
				break;
			}
		}

		vec3_t delta, angles;
		usercmd_t cmd = {0};
		short *base = ent->client->ps.pmove.delta_angles;
		VectorSubtract(goal, ent->s.origin, delta);
		if (VectorLength(delta) < 24)
		{
			/* At the breadcrumb, or where we last breathed: go straight up. */
			if (actor->dive_count)
				actor->dive_count--;
			else
				cmd.upmove = 300;
		}
		vectoangles(delta, angles);
		cmd.msec = BOT_MOVE_MSEC;
		cmd.angles[YAW] = (short)(ANGLE2SHORT(angles[YAW]) - base[YAW]);
		cmd.angles[PITCH] = (short)(ANGLE2SHORT(angles[PITCH]) - base[PITCH]);
		cmd.angles[ROLL] = (short)-base[ROLL];
		if (!cmd.upmove)
			cmd.forwardmove = 300;
		ClientThink(ent, &cmd);
	}
}

/* When outnumbered or hurt, break contact at a nearby known stand that
 * hides us from the last sighting. Limit traces and don't camp indefinitely. */
static void
Bot_FindCover(edict_t *ent, bot_actor_t *actor)
{
	actor->next_cover = level.time + 6;
	vec3_t threat;
	VectorCopy(actor->combat.last_seen, threat);
	threat[2] += 20;
	int probes = 0;
	for (int i = 0; i < GRAPH_MAX_NODES && probes < 8; ++i)
	{
		const float *point = BotGraph_Node(i);
		if (!point) break;
		float distance = Bot_TravelDistance(ent->s.origin, point);
		if (distance < 64 || distance > 260 || fabsf(point[2] - ent->s.origin[2]) > 30) continue;
		vec3_t eye;
		VectorCopy(point, eye);
		eye[2] += 20;
		probes++;
		if (gi.trace(threat, NULL, NULL, eye, ent, MASK_SOLID).fraction == 1) continue;
		if (gi.trace(ent->s.origin, NULL, NULL, eye, ent, MASK_SOLID).fraction != 1) continue;
		VectorCopy(point, actor->cover);
		actor->cover_until = level.time + 2.5f;
		return;
	}
}

/* Tile Tide's return route from the tub rim to the high shelf. The narrow
 * ramps overlap in XY and double back several times. Keep their turns in
 * order even when a later one is closer to the flag. Coordinates are
 * standing player origins. Use normal navigation outside this corridor. */
static const vec3_t tide_ascent[] = {
	{-400, -780, 344}, {-400, 470, 344},
	{88, 470, 540}, {88, 526, 540}, {-192, 526, 664}, {-192, 470, 664},
	{-576, 470, 860}, {-576, 526, 860}, {-100, 526, 860}, {-100, 470, 860},
	{-400, 470, 1000}, {-400, 632, 1000}, {-340, 700, 1016},
	{-210, 740, 1032}, {-195, 810, 1064}, {42, 807, 1064},
	{96, 802, 1100}, {166, 801, 1112}, {330, 802, 1112}, {330, 730, 1112},
	{454, 730, 1112}, {454, 804, 1112}, {1104, 804, 1112}
};

/* Join the nearest unobstructed segment, including after a fight or a fall. */
static int
Bot_AscentEntry(edict_t *ent)
{
	int turn = 0;
	float best = 54;
	for (int i = 1; i < ARRLEN(tide_ascent); i++)
	{
		vec3_t leg, offset, point;
		const float *start = tide_ascent[i - 1];
		VectorSubtract(tide_ascent[i], start, leg);
		VectorSubtract(ent->s.origin, start, offset);
		float t = Q_clamp(DotProduct(offset, leg) / DotProduct(leg, leg), 0, 1);
		VectorMA(start, t, leg, point);
		VectorSubtract(point, ent->s.origin, offset);
		float distance = VectorLength(offset);
		if (distance <= best && gi.trace(ent->s.origin, NULL, NULL, point, ent, MASK_SOLID).fraction == 1)
		{
			best = distance;
			turn = i;
		}
	}
	return turn;
}

static qboolean
Bot_TileTideAscent(edict_t *ent, bot_actor_t *actor, const bot_order_t *order, qboolean was_fighting)
{
	const float *exit = tide_ascent[ARRLEN(tide_ascent) - 1];
	if (Q_stricmp(level.mapname, "pp_tile_tide") || ent->waterlevel >= 2 ||
		Bot_TravelDistance(exit, order->point) > 64)
	{
		actor->ascent_turn = 0;
		return false;
	}
	if (!actor->ascent_turn)
	{
		if (!ent->groundentity || level.time < actor->ascent_retry ||
			ent->s.origin[0] > exit[0] - 24)
			return false;
		int turn = Bot_AscentEntry(ent);
		if (!turn)
			return false;
		Bot_ClearRoute(ent, actor);
		actor->ascent_turn = turn;
		actor->hold_target = actor->plan.count = 0;
		actor->ascent_best = FLT_MAX;
	}
	if (Bot_FightOrChoosePerch(ent, actor, was_fighting))
	{
		actor->fighting = true;
		return true;
	}
	for (int i = 0; i < BOT_MOVES_PER_FRAME && !ent->deadflag; i++)
	{
		vec3_t delta;
		VectorSubtract(tide_ascent[actor->ascent_turn], ent->s.origin, delta);
		float distance = VectorLength(delta);
		if (distance < 11)
		{
			if (++actor->ascent_turn == ARRLEN(tide_ascent))
			{
				actor->ascent_turn = 0;
				return i > 0;
			}
			VectorSubtract(tide_ascent[actor->ascent_turn], ent->s.origin, delta);
			distance = VectorLength(delta);
			actor->ascent_best = FLT_MAX;
		}
		/* Release a blocked turn to normal navigation instead of pushing
		 * into an obstacle. Give jumps time to land. */
		if (distance < actor->ascent_best - 8)
		{
			actor->ascent_best = distance;
			actor->ascent_progress = level.time;
		}
		else if (level.time - actor->ascent_progress > 1.5f)
		{
			actor->ascent_turn = 0;
			actor->ascent_retry = level.time + 2;
			return i > 0;
		}

		/* Brake before each turn and correct sideways drift on long runs.
		 * Recompute from the actual player state after every 25 ms input. */
		float x = Q_clamp(delta[0], -128, 128) * 12 - ent->velocity[0] * 0.55f;
		float y = Q_clamp(delta[1], -128, 128) * 12 - ent->velocity[1] * 0.55f;
		float yaw = atan2f(y, x) * 180 / M_PI;
		usercmd_t cmd = {0};
		cmd.msec = BOT_MOVE_MSEC;
		cmd.angles[YAW] = (short)(ANGLE2SHORT(yaw) - ent->client->ps.pmove.delta_angles[YAW]);
		cmd.angles[PITCH] = -ent->client->ps.pmove.delta_angles[PITCH];
		cmd.angles[ROLL] = -ent->client->ps.pmove.delta_angles[ROLL];
		cmd.forwardmove = Q_min(300, hypotf(x, y));
		if (ent->groundentity && delta[2] > 18 && hypotf(delta[0], delta[1]) < 58)
			cmd.upmove = 300;
		ClientThink(ent, &cmd);
	}
	return true;
}

/* Update a moving assignment only on a safe walking step, keeping ongoing
 * jumps, climbs, and searches for an unchanged destination intact. */
static qboolean
Bot_FollowOrder(edict_t *ent, bot_actor_t *actor, qboolean was_fighting, qboolean *handled)
{
	bot_order_t order = *BotOrders_Get(ent);
	if (dm_match_mode == MATCH_SURVIVAL && order.cautious)
	{
		if (actor->combat.visible && level.time >= actor->next_cover)
			Bot_FindCover(ent, actor);
		if (level.time < actor->cover_until)
		{
			order.role = BOT_COVER;
			order.radius = 36;
			VectorCopy(actor->cover, order.point);
		}
	}
	if (DM_IsZombie(ent))
	{
		/* Keep a flanking route around obstacles. On open ground the
		 * combat movement handles the split and the final turn in. */
		if (actor->combat.visible)
		{
			if (!order.flank || order.role != BOT_FLANK || order.focus != actor->combat.enemy ||
				actor->combat.distance <= 310 || fabsf(actor->combat.last_seen[2] - ent->s.origin[2]) > 44)
			{
				VectorCopy(actor->combat.last_seen, order.point);
				order.focus = actor->combat.enemy;
				order.radius = 56;
				order.role = BOT_HUNT;
			}
		}
		else if (!order.flank && actor->combat.heard_until > level.time &&
			actor->combat.heard_kind != BOT_HEARD_NONE)
		{
			VectorCopy(actor->combat.heard, order.point);
			order.role = BOT_HUNT;
		}
	}
	else if ((order.role == BOT_FREE || order.role == BOT_SWEEP) &&
		(dm_match_mode == MATCH_SURVIVAL || dm_match_mode == MATCH_DEATHMATCH))
	{
		/* Fresh clues outrank a supply run. Cautious duelists still
		 * seek out the last contact once they have left cover. */
		const bot_combat_t *combat = &actor->combat;
		qboolean survival = dm_match_mode == MATCH_SURVIVAL;
		qboolean on_perch = actor->hold_target ||
			(actor->target && Bot_IsHighGround(&g_edicts[actor->target]));
		if (combat->enemy && level.framenum >= combat->react_frame &&
			(survival || (!on_perch && combat->last_seen[2] > ent->s.origin[2] + 96)))
		{
			VectorCopy(combat->last_seen, order.point);
			order.role = BOT_HUNT;
			order.radius = 64;
		}
		else if (survival && !combat->visible && combat->heard_kind != BOT_HEARD_NONE &&
			combat->heard_until > level.time)
		{
			VectorCopy(combat->heard, order.point);
			order.role = BOT_HUNT;
			order.radius = 80;
		}
	}
	if ((!ent->groundentity && ent->waterlevel < 2 && !actor->ascent_turn) ||
		(ent->client->ps.pmove.pm_flags & PMF_ON_LADDER) ||
		(actor->cursor < actor->length && actor->route[actor->cursor].kind != BOT_MOVE_WALK))
		return actor->role != BOT_FREE;

	if (order.role != actor->role || actor->focus != order.focus)
	{
		Bot_ClearRoute(ent, actor);
		actor->graph_miss_until = 0;
		actor->pad_until = actor->next_climb = 0;
		actor->climb_probe = 0;
		actor->role = order.role;
		actor->focus = order.focus;
		actor->plan.count = actor->hold_target = 0;
		actor->pursue_after = actor->next_decision = 0;
	}
	if (!order.role || level.time < actor->pursue_after) return false;
	if (order.rally_until > level.framenum && !actor->combat.visible &&
		!ent->waterlevel && !ent->client->claw_windup &&
		(!actor->combat.attacker || level.time - actor->combat.attacked_at > 1))
	{
		Bot_ClearRoute(ent, actor);
		float yaw = atan2f(order.point[1] - ent->s.origin[1], order.point[0] - ent->s.origin[0]) * 180 / M_PI;
		for (int i = 0; i < BOT_MOVES_PER_FRAME && !ent->deadflag; ++i)
			Bot_Steer(ent, yaw, 0, 0);
		*handled = true;
		return true;
	}
	if (dm_match_mode == MATCH_CTF && Bot_TileTideAscent(ent, actor, &order, was_fighting))
	{
		*handled = true;
		return true;
	}
	float distance = Bot_TravelDistance(ent->s.origin, order.point);
	if ((ent->groundentity || ent->waterlevel >= 2) && distance <= order.radius &&
		gi.trace(ent->s.origin, NULL, NULL, order.point, ent, MASK_SOLID).fraction == 1)
	{
		Bot_ClearRoute(ent, actor);
		actor->hold_target = 0;
		actor->fighting = Bot_FightOrChoosePerch(ent, actor, was_fighting);
		if (!actor->fighting)
		{
			/* Check the whole hiding spot or perimeter, including behind us. */
			float yaw = anglemod(ent->client->v_angle[YAW] + g_frametime * 120);
			for (int i = 0; i < BOT_MOVES_PER_FRAME && !ent->deadflag; ++i)
				Bot_Steer(ent, yaw, 0, 0);
		}
		*handled = true;
		return true;
	}
	if (!actor->pursuing || actor->order_radius != order.radius ||
		Bot_TravelDistance(actor->pursuit_origin, order.point) > Q_min(112, Q_max(order.radius, distance * 0.3f)))
	{
		Bot_ClearRoute(ent, actor);
		actor->hold_target = actor->plan.count = 0;
		VectorCopy(order.point, actor->pursuit_origin);
		actor->order_radius = order.radius;
		actor->pursuing = true;
	}
	return true;
}

static void
Bot_Think(edict_t *ent, bot_frame_budget_t *budget, bot_frame_profile_t *profile)
{
	bot_actor_t *actor = Bot_Actor(ent);
	qboolean verify = verification.bot == ent && !verification.finished;
	int result, i;

	VectorCopy(ent->s.origin, actor->frame_origin);
	if (ent->groundentity && ent->velocity[2] <= 0)
		actor->steer_until = 0;
	actor->combat.fire_frame = 0;
	qboolean was_fighting = actor->fighting;
	actor->fighting = false;

	if (ent->deadflag)
	{
		actor->was_dead = true;
		actor->zone_hold = false;
		if (actor->recovering)
		{
			actor->recovering = false;
			escapes_failed++;
			Bot_ClearRoute(ent, actor);
		}
		actor->plan.count = 0;
		actor->next_decision = 0;
		actor->hold_target = actor->trail_count = 0;
		actor->dive_count = 0;
		actor->surfacing = false;
		memset(&actor->combat, 0, sizeof(actor->combat));
		if (actor->target || actor->pursuing || actor->length)
		{
			if (verify)
			{
				verification.deaths++;
				verification.airborne_jump = verification.submerged = false;
			}
			Bot_EndGoal(ent, actor, false);
		}
		/* Death still uses player movement until the body queue takes over.
		 * One 25 ms command per 100 ms frame leaves airborne bots hanging. */
		for (int step = 0; step < BOT_MOVES_PER_FRAME; ++step)
			Bot_Steer(ent, ent->s.angles[YAW], 0, level.time > ent->client->respawn_time ? BUTTON_ATTACK : 0);
		return;
	}
	if (verification.bot == ent && verification.finished)
		return;
	/* A surviving bot also respawns at a round boundary. Discard old
	 * paths, contacts and searches even if it never saw a dead frame. */
	if (!verify && dm_match_mode != MATCH_DEATHMATCH && actor->life_id != ent->client->life_id)
	{
		BotNav_Stop(ent);
		memset(actor, 0, sizeof(*actor));
		actor->life_id = ent->client->life_id;
		VectorCopy(ent->s.origin, actor->frame_origin);
		was_fighting = false;
	}
	if (actor->was_dead || !actor->hold_health)
	{
		actor->was_dead = false;
		actor->hold_health = ent->health;
		Brain_Spawned(ent);
	}
	if (!verify)
	{
		/* Perception and ability decisions run once per 100 ms step even
		 * while holding a vantage point or operating a vehicle. */
		if (g_step_frame)
		{
			BotCombat_Observe(ent, &actor->combat);
			if (actor->combat.visible) BotOrders_Sighting(ent, actor->combat.enemy);
			BotCombat_UseUltimate(ent, &actor->combat);
		}
		if (Bot_AvoidTrain(ent, actor))
			return;
		/* Finish a planned jump or grapple through its landing. Turning
		 * toward an enemy mid-cast would discard the simulated route. */
		qboolean maneuver = actor->cursor < actor->length &&
			actor->route[actor->cursor].kind != BOT_MOVE_WALK;
		if (DM_IsZombie(ent) ?
			((!maneuver || Z_Active(ent, ZULT_WINGS) ||
				ent->client->ps.stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_VEHICLE) &&
				BotCombat_InfectedMove(ent, &actor->combat)) :
			Bot_DeployThink(ent, &actor->combat))
		{
			actor->recovering = false;
			actor->hold_target = 0;
			Bot_ClearRoute(ent, actor);
			return;
		}
		qboolean speed = DM_UltimateActive(ent, ULT_ULTRASPEED) || Z_Active(ent, ZULT_RAGE);
		if (actor->ultraspeed != speed)
		{
			/* Routes contain predicted positions at the previous speed. */
			actor->ultraspeed = speed;
			actor->recovering = false;
			Bot_ClearRoute(ent, actor);
			actor->next_decision = 0;
		}
		Bot_RecordTrail(ent, actor);
		if (g_step_frame)
			Brain_Alive(ent);
	}
	Bot_TrackDive(ent, actor);
	if (Bot_NeedsAir(ent, actor))
	{
		Bot_Surface(ent, actor);
		return;
	}
	if (actor->recovering)
	{
		Bot_RunEscape(ent, actor);
		return;
	}

	qboolean handled = false;
	qboolean play_objective = !verify && !actor->ordered_vantage &&
		(dm_match_mode != MATCH_DEATHMATCH || DM_IsTeamMatch() ||
			actor->role || (actor->combat.enemy && actor->combat.last_seen[2] > ent->s.origin[2] + 96)) &&
		Bot_FollowOrder(ent, actor, was_fighting, &handled);
	if (handled) return;

	if (!verify && Bot_IsSurvivor(ent) && actor->combat.visible && actor->combat.dangers)
		actor->hold_target = 0;
	if (!verify && actor->hold_target && Bot_Hurt(ent))
		Bot_ReviewGoal(ent, actor);
	if (actor->hold_target)
	{
		Bot_HoldVantage(ent, actor);
		return;
	}
	if (actor->cursor == actor->length && ((ent->client->ps.pmove.pm_flags & PMF_ON_LADDER) ||
		(!actor->length && !ent->groundentity && ent->waterlevel < 2)))
	{
		Bot_Fall(ent, actor);
		return;
	}
	/* Between the infection and the next team update there may be several
	 * movement frames. Don't spend a grapple on loot during that gap. */
	if (!verify && !actor->ordered_vantage && DM_IsZombie(ent) && !play_objective)
	{
		Bot_Scan(ent, actor, profile);
		return;
	}
	if (!verify && !play_objective && ent->groundentity && (actor->cursor == actor->length ||
		actor->route[actor->cursor].kind == BOT_MOVE_WALK))
		Bot_ReviewGoal(ent, actor);
	if (!verify && Bot_FightOrChoosePerch(ent, actor, was_fighting))
	{
		actor->fighting = true;
		return;
	}

	if (!verify && DM_IsZombie(ent) && Bot_HuntClimb(ent, actor, budget))
		return;
	if (actor->target && !Bot_IsHighGround(&g_edicts[actor->target])
		&& !Bot_IsPickup(&g_edicts[actor->target]))
	{
		Bot_EndGoal(ent, actor, actor->retry[actor->target] > level.time);
	}
	if (!verify && Bot_FinishNearbyPickup(ent, actor, budget, profile))
		return;
	if (!verify && actor->still_frames >= 12 && actor->cursor == actor->length &&
		!actor->loop_length && ent->groundentity && ent->waterlevel < 2 &&
		level.time >= actor->next_jump_clear && budget->local_moves >= BOT_JUMP_PROBE_STEPS)
	{
		/* Probe separately so a failed exit never invalidates a pending route. */
		bot_route_step_t jump[BOT_JUMP_PROBE_STEPS];
		bot_nav_start_t landing;
		const float *goal = Bot_GoalPoint(actor);
		float yaw = actor->target || actor->pursuing ?
			atan2f(goal[1] - ent->s.origin[1], goal[0] - ent->s.origin[0]) * 180 / M_PI :
			ent->client->v_angle[YAW];
		result = BotNav_JumpClear(ent, yaw, &budget->local_moves, jump, &landing);
		actor->next_jump_clear = level.time + (result ? 4.0f : 0.7f);
		if (result)
		{
			Bot_DropLead(ent, actor);
			memcpy(actor->route, jump, result * sizeof(*jump));
			actor->lead_end = landing;
			if (profile)
				profile->jump_exits++;
			Bot_StartLocalRoute(ent, actor, result, budget, profile, false);
			return;
		}
	}
	if (!verify && actor->extendable && !actor->lead_steps &&
		actor->length - actor->cursor <= BOT_APPROACH_STEPS)
	{
		/* Keep walking the known tail while finding the next leg. */
		int remaining = actor->length - actor->cursor;
		memmove(actor->route, actor->route + actor->cursor, remaining * sizeof(*actor->route));
		actor->cursor = 0;
		actor->lead_steps = actor->length = remaining;
		actor->loop_tried = false;
		actor->lead_end = actor->route_end;
		actor->extendable = false;
	}
	if (actor->lead_steps)
	{
		if (actor->loop_length || actor->cursor < actor->length || BotNav_Searching(ent))
		{
			Bot_RunLead(ent, actor, budget, profile);
			return;
		}
		/* No search started on this leg. Take another safe step while queued. */
		Bot_DropLead(ent, actor);
	}
	if (actor->length)
	{
		Bot_Move(ent, actor);
		return;
	}
	if (!actor->target && !actor->pursuing && !verify)
	{
		if (actor->ordered_vantage)
			actor->target = Bot_FindVantage(ent, actor);
		else
			Bot_ReviewGoal(ent, actor);
		if (!actor->target && !actor->ordered_vantage)
			Bot_StartPursuit(ent, actor);
	}
	if (verify && !actor->target)
		actor->target = Bot_VerificationGoal(ent, actor);
	if (!verify && !actor->target && !actor->pursuing)
	{
		/* Sweep the nearby floor until a pickup or opponent gives us a goal. */
		float yaw = ent->client->v_angle[YAW] * (M_PI / 180);
		vec3_t goal;
		VectorSet(goal, ent->s.origin[0] + 160 * cosf(yaw),
			ent->s.origin[1] + 160 * sinf(yaw), ent->s.origin[2]);
		result = Bot_LocalMove(ent, actor, goal, budget, profile, NULL);
		if (result > 0)
		{
			if (profile)
				profile->approach++;
			Bot_StartLocalRoute(ent, actor, result, budget, profile, false);
		}
		else
			Bot_Scan(ent, actor, profile);
		return;
	}
	if (!verify && !BotNav_Searching(ent))
	{
		const float *goal = Bot_GoalPoint(actor);
		qboolean clear_walk = false;
		result = Bot_LocalMove(ent, actor, goal, budget, profile, &clear_walk);
		if (result > 0)
		{
			if (profile)
				profile->approach++;
			Bot_StartLocalRoute(ent, actor, result, budget, profile, clear_walk);
			return;
		}
	}
	if (!budget->search || !BotNav_CanSearch(ent))
	{
		if (profile && (actor->target || actor->pursuing))
			profile->waiting++;
		Bot_Scan(ent, actor, profile);
		return;
	}
	if (!actor->target && !actor->pursuing)
	{
		for (i = game.maxclients + 1; i < globals.num_edicts; i++)
		{
			if ((verification.pickup[i] == 1 || Bot_IsVantage(&g_edicts[i])) &&
				verification.attempts[i] < 3 && actor->retry[i] > level.time)
				return;
		}
		Bot_FinishVerification(false);
		return;
	}

	result = Bot_PlanRoute(ent, actor, budget, profile, verify, &actor->partial);
	if (result > 0)
	{
		BotNav_Stop(ent);
		if (actor->hop_search)
			actor->partial = true; /* a hop: the goal is further on */
		actor->extendable = !verify && actor->partial;
		if (profile && actor->partial)
			profile->partial++;
		Bot_StartRoute(ent, actor, result);
	}
	else if (result < 0)
		Bot_PlanFailed(ent, actor, profile, result);
	else
		Bot_Scan(ent, actor, profile);
}

void
Bot_RunFrame(void)
{
	int i;
	int steps = Q_max(1, G_FramesPerStep());
	/* Spread long previews over successive frames. The rotating first
	 * slot shares this allowance even when the pack is all in sight. */
	bot_frame_budget_t budget = {.search = -1, .local_moves = Q_max(1, BOT_LOCAL_MOVE_BUDGET / steps),
		.climb_moves = BOT_CLIMB_STEPS + BOT_CLIMB_STEPS / steps};
	static cvar_t *profile_cvar;
	bot_frame_profile_t stats = {.planner_slot = -1};
	long long started;

	Brain_Frame();
	BotGraph_Frame();
	/* The opening spawn stays in place. Start perception and planning
	 * with the live loadouts, once the initial zombie has been selected. */
	if (!deathmatch->value || level.intermissiontime || DM_OpeningCountdown())
		return;
	if (g_step_frame) BotOrders_Frame();
	if (!profile_cvar)
		profile_cvar = gi.cvar("bot_profile", "0", 0);
	started = profile_cvar->value ? BotNav_TimeUS() : 0;
	/* Share one frame budget even when two bots have searches in progress. */
	for (i = 0; i < game.maxclients; i++)
	{
		edict_t *ent = &g_edicts[1 + (next_slot + i) % game.maxclients];
		if (!ent->inuse || !(ent->svflags & SVF_BOT))
			continue;
		stats.active++;
		if (budget.search < 0)
		{
			/* the budget is per 100 ms, shared by that step's frames */
			float setting = gi.cvar("bot_nav_budget", "96", 0)->value / G_FramesPerStep();
			budget.search = (int)Q_min(2048, Q_max(1, setting));
		}
		Bot_Think(ent, &budget, started ? &stats : NULL);
		stats.alive += !ent->deadflag;
		if (!ent->deadflag && actors[ent - g_edicts - 1]->combat.fire_frame != level.framenum)
		{
			/* A search can wait without sending movement commands. Release the last trigger. */
			ent->client->latched_buttons &= ~BUTTON_ATTACK;
			if (ent->client->buttons & (BUTTON_ATTACK | BUTTON_ADS))
			{
				ent->client->buttons &= ~(BUTTON_ATTACK | BUTTON_ADS);
				ClientUpdateWeaponFov(ent->client);
			}
		}
		bot_actor_t *actor = actors[ent - g_edicts - 1];
		if (!g_step_frame)
			continue; /* still_frames counts 100 ms steps */
		if (!ent->deadflag && Bot_MovementSpeed(ent) < 5 &&
			fabsf(ent->s.origin[2] - actor->frame_origin[2]) < 0.5f)
		{
			actor->still_frames = actor->hold_target ? 0 : actor->still_frames + 1;
			if (started)
			{
				stats.stationary++;
				stats.stationary_combat += actor->fighting;
				stats.stationary_hold += actor->hold_target != 0;
				stats.prolonged += actor->still_frames >= 10;
			}
		}
		else
			actor->still_frames = 0;
	}
	next_slot = (next_slot + 1) % game.maxclients;
	if (started)
		gi.dprintf("bot_profile bots frame=%d active=%d alive=%d work_us=%lld search_us=%lld rebuild_us=%lld "
			"expanded=%d pmoves=%d traces=%d trace_hits=%d waiting=%d planner=%d goal=%d direct=%d partial=%d deferred=%d "
			"approach=%d patrols=%d wait_loops=%d jump_exits=%d lookahead=%d joined=%d stationary=%d station_combat=%d station_hold=%d prolonged=%d "
			"escapes=%d escaped=%d escape_failed=%d scanning=%d walled=%d searchers=%d graph_routes=%d hops=%d hop_fails=%d\n",
			level.framenum, stats.active, stats.alive, BotNav_TimeUS() - started, stats.nav.search_us,
			stats.nav.rebuild_us, stats.nav.expanded, stats.nav.pmoves, stats.nav.traces, stats.nav.trace_hits,
			stats.waiting, stats.planner_slot, stats.goal, stats.direct, stats.partial, stats.deferred,
			stats.approach, stats.patrols, stats.wait_loops, stats.jump_exits, stats.lookahead_slices, stats.joined_routes, stats.stationary,
			stats.stationary_combat, stats.stationary_hold, stats.prolonged, escapes_started, escapes_completed, escapes_failed,
			stats.scanning, stats.walled, stats.searchers, graph_routes, graph_hops, graph_hop_fails);
}

void
Bot_ServerCommand(const char *command)
{
	edict_t *ent = NULL;
	bot_actor_t *actor;
	qboolean verify = !Q_stricmp(command, "bot_verify");
	int i, bots = 0, slot = -1;

	if (!deathmatch->value || level.intermissiontime)
	{
		gi.dprintf("Bot commands require an active deathmatch round.\n");
		return;
	}
	if (gi.argc() > 2)
	{
		const char *arg = gi.argv(2);
		char *end;
		long value = strtol(arg, &end, 10);
		if (verify || gi.argc() != 3 || end == arg || *end || value < 0 || value >= game.maxclients)
		{
			gi.dprintf("Usage: sv bot_verify or sv bot_vantage [slot]\n");
			return;
		}
		slot = (int)value;
	}
	for (i = 1; i <= game.maxclients; i++)
	{
		if (g_edicts[i].inuse && (g_edicts[i].svflags & SVF_BOT))
		{
			bots++;
			if (!ent && (slot < 0 || i - 1 == slot))
				ent = &g_edicts[i];
		}
	}
	if (!ent || (verify && bots != 1))
	{
		gi.dprintf("Add %sbot before using %s.\n", verify ? "exactly one " : "a ", command);
		return;
	}
	if (!verify && verification.bot == ent)
	{
		if (!verification.finished)
		{
			gi.dprintf("That bot is running coverage verification.\n");
			return;
		}
		memset(&verification, 0, sizeof(verification));
	}
	actor = Bot_Actor(ent);
	Bot_EndGoal(ent, actor, false);
	actor->recovering = false;
	memset(actor->retry, 0, sizeof(actor->retry));
	actor->hold_target = 0;
	actor->plan.count = 0;
	actor->life_id = ent->client->life_id;
	actor->role = BOT_FREE;
	actor->focus = 0;
	actor->ordered_vantage = !verify;
	if (!verify)
	{
		actor->target = Bot_FindVantage(ent, actor);
		if (!actor->target)
		{
			actor->ordered_vantage = false;
			gi.dprintf("This map has no bot vantage points.\n");
		}
		return;
	}

	/* Never alter purchases or selections, even if a map change interrupts verification. */
	memset(&verification, 0, sizeof(verification));
	verification.bot = ent;
	ent->client->deathmatch_round.verifying_navigation = true;
	ent->client->ps.pmove.pm_flags &= ~(PMF_GRAPPLING | PMF_CHUTE_OPEN | PMF_WALL_RUN | PMF_BOOTS_SPENT);
	verification.started = level.framenum;
	for (i = game.maxclients + 1; i < globals.num_edicts; i++)
	{
		if (Bot_IsPickup(&g_edicts[i]))
		{
			verification.pickup[i] = 1;
			verification.total++;
		}
	}
	gi.dprintf("bot_verify start %s total=%d spawn=%.1f %.1f %.1f\n",
		level.mapname, verification.total, ent->s.origin[0], ent->s.origin[1], ent->s.origin[2]);
}

void
Bot_OnDamage(edict_t *self, edict_t *attacker)
{
	int slot;

	if (!self || !(self->svflags & SVF_BOT) || !attacker)
		return;
	slot = (int)(self - g_edicts) - 1;
	if (slot < 0 || slot >= game.maxclients || !actors[slot])
		return;
	BotCombat_OnDamage(self, &actors[slot]->combat, attacker);
}
