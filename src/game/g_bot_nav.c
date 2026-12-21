/*
 * The directed graph is generated on demand from the current player state.
 * Its edges are short sequences of player input evaluated with server Pmove.
 * Every returned route can therefore be executed as ordinary user commands.
 */
#include "header/local.h"
#include "header/bot_nav.h"
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#define NAV_LIMIT 65536
#define NAV_BUCKETS (2 * NAV_LIMIT)
#define NAV_HEADINGS 8
#define NAV_ACTIONS (4 * (NAV_HEADINGS + 1) + 12)
#define NAV_TRACE_SLOTS 4096
/* Air in Pmove steps: a player drowns after 12 s with the head under water.
 * A route keeps 2 s of it in hand when it comes up. */
#define NAV_AIR_STEPS (12000 / BOT_MOVE_MSEC)
#define NAV_AIR_RESERVE (2000 / BOT_MOVE_MSEC)
#define NAV_LADDER_CACHE_SIZE 2048

typedef struct
{
	short yaw, pitch;
	short forward, up;
	byte length;
	byte jump_at;
	bot_move_kind_t kind;
	byte use_at; /* One-based step for a single press of Use. */
	byte coast; /* Wait for the hook or the descent before driving forward. */
} nav_action_t;

typedef struct
{
	pmove_state_t state;
	nav_action_t action;
	int parent, ticks;
	int cell;
	float priority;
	byte water, launched;
	short air;
} nav_node_t;

typedef struct
{
	nav_node_t nodes[NAV_LIMIT];
	int heap[NAV_LIMIT];
	int visited[NAV_BUCKETS];
	uint16_t generation[NAV_BUCKETS], current;
} nav_workspace_t;

typedef struct
{
	vec3_t start, end, mins, maxs;
	trace_t result;
	unsigned slice;
} nav_trace_entry_t;

typedef struct
{
	nav_workspace_t *workspace;
	edict_t *owner;
	bot_nav_goal_t goal;
	int node_count, heap_count;
	qboolean initial_snap, fine_search;
	struct
	{
		nav_action_t actions[NAV_ACTIONS];
		int parent, count, cursor;
	} expansion;
	int rebuild_node, route_length, advance_node;
	bot_nav_start_t route_end;
	float root_distance, advance_distance;
	vec3_t pad;
	float pad_cost;
	qboolean rebuild_partial;
} nav_search_t;

/* Two resumable searches share the same server-frame budget. A long climb
 * can stay in progress while a second bot plans and executes shorter routes. */
/* Searches that may be in progress at once; the frame's time is shared between them. */
static nav_search_t searches[3];
/* Reserve both arenas in BSS. Only the pages explored by bots need backing. */
static nav_workspace_t workspaces[ARRLEN(searches)];
static nav_search_t *search;
static edict_t *trace_passent;
static bot_nav_metrics_t *profile;
typedef struct
{
	unsigned slice;
	short origin[3];
	byte ducked;
	qboolean found;
	float facing;
} nav_ladder_cell_t;

static nav_trace_entry_t trace_cache[NAV_TRACE_SLOTS];
static nav_ladder_cell_t ladder_cache[NAV_LADDER_CACHE_SIZE];
static unsigned trace_slice;
static edict_t *pads[MAX_EDICTS];
static int pad_count;

void
BotNav_AddPad(edict_t *pad)
{
	if (pad_count < ARRLEN(pads))
		pads[pad_count++] = pad;
}

/* Pmove stops before the server touches triggers. Model repeatable
 * vertical pushes using the same expanded player bounds as SV_LinkEdict.
 * Never invoke a touch callback, play sounds or change the real bot here. */
static void
Nav_Pmove(pmove_t *pm)
{
	gi.Pmove(pm);
	pm->snapinitial = false;
	for (int i = 0; i < pad_count; ++i)
	{
		const edict_t *pad = pads[i];
		if (!pad->inuse || pad->solid != SOLID_TRIGGER || pad->movedir[2] != 1) continue;
		int axis;
		for (axis = 0; axis < 3; ++axis)
		{
			float pos = pm->s.origin[axis] * 0.125f;
			if (pos + pm->maxs[axis] + 1 < pad->absmin[axis] ||
				pos + pm->mins[axis] - 1 > pad->absmax[axis]) break;
		}
		if (axis < 3) continue;
		pm->s.velocity[0] = pm->s.velocity[1] = 0;
		pm->s.velocity[2] = (short)(int)(pad->speed * 80);
		pm->snapinitial = true;
		pm->groundentity = NULL;
		pm->s.pm_flags &= ~PMF_ON_GROUND;
		break;
	}
}

/* A detour away from a high goal may be the fastest ascent. Use a
 * ballistic estimate only to order the search. Pmove still has to prove
 * the whole route, including air steering and a usable landing. */
qboolean
BotNav_PadApproach(const vec3_t from, const vec3_t goal, vec3_t point)
{
	if (!pad_count || goal[2] < from[2] + 96 || sv_gravity->value <= 0) return false;
	float gravity = sv_gravity->value;
	float best = -1;
	for (int i = 0; i < pad_count; ++i)
	{
		const edict_t *pad = pads[i];
		if (!pad->inuse || pad->solid != SOLID_TRIGGER || pad->movedir[2] != 1) continue;
		vec3_t center;
		VectorAdd(pad->absmin, pad->absmax, center);
		VectorScale(center, 0.5f, center);
		center[2] = pad->absmax[2] + 24;
		float rise = goal[2] - center[2], speed = pad->speed * 10;
		float remaining = speed * speed - 2 * gravity * rise;
		if (rise <= 0 || remaining < 0) continue;
		float run = hypotf(goal[0] - center[0], goal[1] - center[1]);
		float flight = (speed + sqrtf(remaining)) / gravity;
		if (run > 120 + 300 * flight)
		{
			/* A long platform may start within jumping distance. Look for
			 * a landing with a short, clear walk to the far end. */
			float reach = 300 * (flight - .5f);
			if (reach <= 0 || run - reach > 400) continue;
			vec3_t landing, below, end;
			VectorCopy(goal, end);
			VectorSubtract(goal, center, landing);
			VectorMA(center, reach / run, landing, landing);
			landing[2] = goal[2];
			VectorCopy(landing, below);
			below[2] -= 40;
			trace_t floor = gi.trace(landing, NULL, NULL, below, NULL, MASK_SOLID);
			if (floor.startsolid || floor.fraction == 1 || floor.plane.normal[2] < .7f ||
				gi.trace(landing, NULL, NULL, end, NULL, MASK_SOLID).fraction < 1)
				continue;
		}
		float distance = run + hypotf(center[0] - from[0], center[1] - from[1]);
		if (best < 0 || distance < best)
		{
			best = distance;
			VectorCopy(center, point);
		}
	}
	return best >= 0;
}

long long
BotNav_TimeUS(void)
{
#ifdef _WIN32
	static LARGE_INTEGER frequency;
	LARGE_INTEGER ticks;
	if (!frequency.QuadPart)
		QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&ticks);
	return ticks.QuadPart / frequency.QuadPart * 1000000 +
		(ticks.QuadPart % frequency.QuadPart) * 1000000 / frequency.QuadPart;
#else
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000000 + now.tv_nsec / 1000;
#endif
}

static float
Nav_Distance(const short *pos)
{
	float dx = pos[0] * 0.125f - search->goal.origin[0];
	float dy = pos[1] * 0.125f - search->goal.origin[1];
	/* Item origins sit closer to the floor than the player origin. */
	float dz = pos[2] * 0.125f - search->goal.origin[2] - (search->goal.kind == BOT_NAV_PICKUP ? 9 : 0);
	return sqrtf(dx * dx + dy * dy + 2.25f * dz * dz);
}

static trace_t
Nav_Trace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end)
{
	/* The solid entities can move between slices. Reuse only the exact traces
	 * made within this slice, when every candidate sees the same world. */
	uint32_t bits[6];
	unsigned hash = 2166136261u;
	nav_trace_entry_t *entry;
	int i;

	memcpy(bits, start, sizeof(vec3_t));
	memcpy(bits + 3, end, sizeof(vec3_t));
	for (i = 0; i < 6; i++)
		hash = (hash ^ (bits[i] ^ (bits[i] >> 16))) * 16777619u;
	entry = &trace_cache[(hash ^ (hash >> 16)) & (NAV_TRACE_SLOTS - 1)];
	if (entry->slice == trace_slice && VectorCompare(start, entry->start) &&
		VectorCompare(end, entry->end) && VectorCompare(mins, entry->mins) && VectorCompare(maxs, entry->maxs))
	{
		if (profile)
			profile->trace_hits++;
		return entry->result;
	}
	if (profile)
		profile->traces++;
	entry->slice = trace_slice;
	VectorCopy(start, entry->start);
	VectorCopy(end, entry->end);
	VectorCopy(mins, entry->mins);
	VectorCopy(maxs, entry->maxs);
	entry->result = gi.trace(start, mins, maxs, end, trace_passent, MASK_PLAYERSOLID);
	return entry->result;
}

static void
Nav_BeginTraces(edict_t *ent)
{
	if (++trace_slice == 0)
	{
		memset(trace_cache, 0, sizeof(trace_cache));
		memset(ladder_cache, 0, sizeof(ladder_cache));
		trace_slice = 1;
	}
	trace_passent = ent;
}

/* Let normal jumps finish. On a longer drop, tap jump before landing
 * could do damage. Release an earlier jump first if it is still held. */
static void
Nav_CushionFall(const pmove_state_t *state, float velocity, usercmd_t *cmd)
{
	if (velocity <= -420 && !(state->pm_flags & (PMF_ON_GROUND | PMF_ON_LADDER |
		PMF_CHUTE_OPEN | PMF_GRAPPLING | PMF_TIME_WATERJUMP | PMF_TIME_TELEPORT)))
		cmd->upmove = state->pm_flags & PMF_JUMP_HELD ? 0 : 300;
}

void
BotNav_CushionFall(const edict_t *ent, usercmd_t *cmd)
{
	if (!ent->groundentity && ent->waterlevel < 2 && DM_HasPerk(ent, PERK_PARACHUTE))
		Nav_CushionFall(&ent->client->ps.pmove, ent->velocity[2], cmd);
}

static usercmd_t
Nav_Command(const pmove_state_t *state, const nav_action_t *action, int step)
{
	usercmd_t cmd = {0};
	cmd.msec = BOT_MOVE_MSEC;
	cmd.angles[YAW] = (short)(action->yaw - state->delta_angles[YAW]);
	cmd.angles[PITCH] = (short)(action->pitch - state->delta_angles[PITCH]);
	cmd.angles[ROLL] = (short)-state->delta_angles[ROLL];
	cmd.forwardmove = step < action->coast ? 0 : action->forward;
	cmd.upmove = action->up;
	if (step + 1 == action->use_at)
		cmd.buttons |= BUTTON_USE;
	if (action->kind == BOT_MOVE_JUMP)
		cmd.upmove = step == action->jump_at ? 300 : 0;
	if ((state->pm_flags & PMF_PARACHUTE) && action->kind != BOT_MOVE_SWIM)
		Nav_CushionFall(state, state->velocity[2] * 0.125f, &cmd);
	return cmd;
}

static qboolean
Nav_Move(pmove_t *pm, const nav_action_t *action, int step)
{
	if (profile)
		profile->pmoves++;
	pm->cmd = Nav_Command(&pm->s, action, step);
	if ((pm->cmd.buttons & BUTTON_USE) && !PP_Ladder_NavUse(trace_passent, pm))
		return false;
	Nav_Pmove(pm);
	return true;
}

static qboolean
Nav_AtGoal(const pmove_t *pm, const bot_nav_goal_t *destination)
{
	vec3_t position;
	int i;

	for (i = 0; i < 3; i++)
		position[i] = pm->s.origin[i] * 0.125f;
	if (destination->kind != BOT_NAV_PICKUP)
	{
		vec3_t delta;
		if (pm->s.pm_flags & PMF_ON_LADDER)
			return false;
		VectorSubtract(position, destination->origin, delta);
		if (destination->kind == BOT_NAV_PURSUIT)
		{
			float radius = destination->radius > 0 ? destination->radius : 96;
			return (pm->groundentity || (destination->radius > 0 && pm->waterlevel >= 2)) &&
				fabsf(delta[2]) <= 40 && delta[0] * delta[0] + delta[1] * delta[1] <= radius * radius;
		}
		if (destination->kind == BOT_NAV_WAYPOINT)
			return pm->groundentity && pm->waterlevel < 2 && fabsf(delta[2]) <= 20 &&
				delta[0] * delta[0] + delta[1] * delta[1] <= 40 * 40;
		return pm->groundentity && pm->waterlevel == 0 &&
			abs(pm->s.velocity[0]) <= 640 && abs(pm->s.velocity[1]) <= 640 &&
			fabsf(delta[2]) <= 6 && delta[0] * delta[0] + delta[1] * delta[1] <= 18 * 18;
	}

	for (i = 0; i < 3; i++)
	{
		/* Bmodels and player edicts are linked with one unit of padding. */
		if (position[i] + pm->maxs[i] + 1 < destination->mins[i] ||
			position[i] + pm->mins[i] - 1 > destination->maxs[i])
			return false;
	}
	return true;
}

static unsigned
Nav_CellKey(const pmove_state_t *state, int water)
{
	int size = search->fine_search ? 16 : 28;
	unsigned x = (state->origin[0] + 32768) / (size * 8);
	unsigned y = (state->origin[1] + 32768) / (size * 8);
	unsigned z = (state->origin[2] + 32768) / (16 * 8);
	unsigned mode = (state->pm_flags & PMF_ON_GROUND) ? 0 : state->velocity[2] > 0 ? 1 : 2;

	/* Bit 9 is spare even at the finest grid size. Keep suspended states
	 * separate from falls and distinguish the side of the ladder we hold. */
	if (state->pm_flags & PMF_ON_LADDER)
		return x | (1u << 9) | (y << 10) | (z << 20) | ((unsigned)(state->pm_time >> 5) << 29);

	if (water >= 2)
		mode = 3;
	if (state->pm_flags & PMF_DUCKED)
		mode += 4;
	return x | (y << 10) | (z << 20) | (mode << 29);
}

static int
Nav_FindCell(const pmove_state_t *state, int water)
{
	unsigned key = Nav_CellKey(state, water);
	unsigned cell = ((key ^ (key >> 16)) * 2654435761u) >> 15;

	nav_workspace_t *workspace = search->workspace;
	while (workspace->generation[cell] == workspace->current && workspace->visited[cell])
	{
		const nav_node_t *old = &search->workspace->nodes[search->workspace->visited[cell] - 1];
		if (Nav_CellKey(&old->state, old->water) == key)
			break;
		cell = (cell + 1) & (NAV_BUCKETS - 1);
	}
	if (workspace->generation[cell] != workspace->current)
	{
		workspace->generation[cell] = workspace->current;
		workspace->visited[cell] = 0;
	}
	return cell;
}

static void
Nav_Push(int index)
{
	int at = search->heap_count++;
	int *heap = search->workspace->heap;

	while (at > 0)
	{
		int parent = (at - 1) / 2;
		if (search->workspace->nodes[heap[parent]].priority <= search->workspace->nodes[index].priority)
			break;
		heap[at] = heap[parent];
		at = parent;
	}
	heap[at] = index;
}

static int
Nav_Pop(void)
{
	int *heap = search->workspace->heap;
	int first = heap[0];
	int tail = heap[--search->heap_count];
	int at = 0;

	while (at * 2 + 1 < search->heap_count)
	{
		int child = at * 2 + 1;
		if (child + 1 < search->heap_count &&
			search->workspace->nodes[heap[child + 1]].priority < search->workspace->nodes[heap[child]].priority)
			child++;
		if (search->workspace->nodes[tail].priority <= search->workspace->nodes[heap[child]].priority)
			break;
		heap[at] = heap[child];
		at = child;
	}
	heap[at] = tail;
	return first;
}

static int
Nav_Add(const pmove_state_t *state, int water, int parent, const nav_action_t *action,
		qboolean reached, int air, qboolean launched)
{
	int cell, ticks, index;
	float distance;
	nav_node_t *node;

	if (search->node_count >= NAV_LIMIT)
		return -1;

	ticks = parent < 0 ? 0 : search->workspace->nodes[parent].ticks + action->length;
	if (ticks > BOT_ROUTE_LIMIT)
		return -1;
	cell = Nav_FindCell(state, water);
	distance = Nav_Distance(state->origin);
	if (!reached && search->workspace->visited[cell])
	{
		const nav_node_t *old = &search->workspace->nodes[search->workspace->visited[cell] - 1];
		if (ticks + 10 >= old->ticks)
			return -1;
	}
	index = search->node_count++;
	node = &search->workspace->nodes[index];
	node->state = *state;
	if (action)
		node->action = *action;
	node->ticks = ticks;
	node->water = water;
	node->launched = launched;
	node->air = air;
	node->parent = parent;
	node->cell = cell;
	float estimate = distance;
	if (search->pad_cost)
	{
		float z = state->origin[2] * 0.125f;
		float speed = state->velocity[2] * 0.125f;
		if (launched)
			estimate = 0; /* Try the flight before exploring more approaches. */
		else if (speed > 300)
		{
			/* Credit height the launch will supply without more input. */
			short peak[3] = {state->origin[0], state->origin[1], state->origin[2]};
			peak[2] = (short)(int)(8 * Q_min(search->goal.origin[2], z + speed * speed / (2 * state->gravity)));
			estimate = Q_min(distance, Nav_Distance(peak));
		}
		else if (z < search->pad[2] + 16)
		{
			float run = hypotf(search->pad[0] - state->origin[0] * 0.125f,
				search->pad[1] - state->origin[1] * 0.125f);
			float approach = hypotf(run, Q_max(0, search->pad[2] - z)) + search->pad_cost;
			estimate = search->goal.origin[2] - z > 96 ? approach : Q_min(distance, approach);
		}
	}
	node->priority = (float)ticks + estimate * (search->fine_search ? 0.33f : 0.46f);
	if (parent < 0)
		search->root_distance = estimate;
	if (!reached)
	{
		search->workspace->visited[cell] = index + 1;
		Nav_Push(index);
		/* A useful partial route can take us farther from the survivor
		 * while getting closer to the pad. Score it like the full search. */
		if (ticks >= 12 && ((state->pm_flags & PMF_ON_GROUND) || water >= 2) &&
			!(state->pm_flags & PMF_ON_LADDER) &&
			estimate + 72 < search->root_distance && (!search->advance_node || estimate < search->advance_distance))
		{
			search->advance_node = index;
			search->advance_distance = estimate;
		}
	}
	return index;
}

static int
Nav_Try(int parent, nav_action_t action)
{
	const nav_node_t *node = &search->workspace->nodes[parent];
	pmove_t pm = {0};
	int i, air = node->air;
	qboolean launched = false;

	pm.s = node->state;
	DM_MobilityTraits(search->owner, &pm);
	pm.trace = Nav_Trace;
	pm.pointcontents = gi.pointcontents;
	pm.snapinitial = parent == 0 && search->initial_snap;

	for (i = 0; i < action.length; i++)
	{
		pmove_state_t before = pm.s;
		qboolean snapping = pm.snapinitial;
		if (!Nav_Move(&pm, &action, i))
			return -1;
		if (pm.watertype & (CONTENTS_LAVA | CONTENTS_SLIME))
			return -1;
		/* A route that keeps the head under too long would drown the bot. */
		air = pm.waterlevel >= 3 ? air - 1 : NAV_AIR_STEPS;
		if (air < NAV_AIR_RESERVE)
			return -1;
		if (Nav_AtGoal(&pm, &search->goal))
		{
			action.length = i + 1;
			return Nav_Add(&pm.s, pm.waterlevel, parent, &action, true, air, false);
		}
		/* Nav_Pmove requests a fresh snap after each trigger touch.
		 * Split the edge as soon as we leave the trigger, when steering
		 * can actually affect the launch. Keep the exact approach inputs. */
		if (pm.snapinitial)
		{
			if (i + 2 > UINT8_MAX) return -1;
			launched = true;
			action.length = i + 2;
		}
		else if (launched || (action.kind == BOT_MOVE_PAD && pm.groundentity))
		{
			action.length = i + 1;
			break;
		}
		/* Repeating the same input from an identical state cannot unblock it. */
		if (!snapping && (action.kind != BOT_MOVE_JUMP || i > action.jump_at) &&
			i + 1 >= action.use_at &&
			memcmp(&before, &pm.s, sizeof(before)) == 0)
			break;
	}
	Nav_Add(&pm.s, pm.waterlevel, parent, &action, false, air, launched);
	return -1;
}

static void
Nav_QueueAction(nav_action_t action)
{
	search->expansion.actions[search->expansion.count++] = action;
}

static void
Nav_LandAt(float dx, float dy, float flight, float speed)
{
	float dt = BOT_MOVE_MSEC * .001f;
	/* Normal air acceleration reaches full speed in one second. */
	float distance = hypotf(dx, dy) / speed;
	float drive = distance < .5f ? sqrtf(2 * distance) : distance + .5f;
	Nav_QueueAction((nav_action_t){.kind = BOT_MOVE_PAD,
		.yaw = ANGLE2SHORT(atan2f(dy, dx) * 180 / M_PI), .forward = 300,
		.length = (byte)Q_clamp(ceilf(flight / dt) + 5, 1, 255),
		.coast = (byte)Q_clamp(roundf((flight - drive) / dt), 0, 254)});
}

/* Reaching the right XY early can leave us stuck under the next shelf.
 * Work backwards from the descending crossing to find when to start
 * accelerating. Try landing beside an occupied spot as well as on it.
 * Pmove still checks each of these inputs all the way to the landing. */
static void
Nav_PadFlights(const pmove_state_t *state, float dx, float dy)
{
	float gravity = state->gravity, dt = BOT_MOVE_MSEC * .001f;
	float rise = search->goal.origin[2] - state->origin[2] * .125f;
	if (search->goal.kind == BOT_NAV_PICKUP) rise += 9;
	float vz = state->velocity[2] * .125f - gravity * dt * .5f;
	if (vz <= 0 || gravity <= 0) return;
	float flight = (vz + sqrtf(Q_max(0, vz * vz - 2 * gravity * rise))) / gravity;
	float speed = 300;
	if (DM_IsZombie(search->owner))
		speed *= (DM_ModeValue(MR_ZOMBIE_SPEED) + ((state->pm_flags & PMF_ULTRASPEED) ? 50 : 0)) * .01f;
	else if (state->pm_flags & PMF_ULTRASPEED)
		speed *= 1.5f;
	if (speed <= 0) return;

	Nav_LandAt(dx, dy, flight, speed);
	/* A player deep inside a bookcase may have another floor above.
	 * Project their position onto the near edge of their own floor.
	 * Sample alternate entrances along the edge around people and props. */
	vec3_t inside, start;
	VectorCopy(search->goal.origin, inside);
	inside[2] -= search->goal.kind == BOT_NAV_PICKUP ? 18 : 27;
	VectorSet(start, inside[0] - dx, inside[1] - dy, inside[2]);
	trace_t edge = gi.trace(start, NULL, NULL, inside, search->owner, MASK_SOLID);
	if (!edge.startsolid && edge.fraction < 1 && fabsf(edge.plane.normal[2]) < .1f)
	{
		const float *normal = edge.plane.normal;
		float depth = -(dx * normal[0] + dy * normal[1]) * (1 - edge.fraction);
		static const float offsets[] = {0, 44, -44, 92, -92};
		for (int i = 0; i < ARRLEN(offsets); ++i)
			Nav_LandAt(dx + depth * normal[0] + offsets[i] * normal[1],
				dy + depth * normal[1] - offsets[i] * normal[0], flight, speed);
	}
	float scale = 44 / Q_max(1, hypotf(dx, dy));
	Nav_LandAt(dx + dy * scale, dy - dx * scale, flight, speed);
	Nav_LandAt(dx - dy * scale, dy + dx * scale, flight, speed);
}

static void
Nav_Expand(int parent)
{
	const nav_node_t *node = &search->workspace->nodes[parent];
	qboolean ground = (node->state.pm_flags & PMF_ON_GROUND) != 0;
	qboolean swimming = node->water >= 2;
	float dx = search->goal.origin[0] - node->state.origin[0] * 0.125f;
	float dy = search->goal.origin[1] - node->state.origin[1] * 0.125f;
	float goal_yaw = atan2f(dy, dx) * 180 / M_PI;
	short direct = ANGLE2SHORT(goal_yaw);
	float facing;
	byte use_at = parent == 0 && (search->owner->client->buttons & BUTTON_USE) ? 2 : 1;
	int dir;
	bot_move_kind_t move = swimming ? BOT_MOVE_SWIM : BOT_MOVE_WALK;

	search->expansion.parent = parent;
	search->expansion.count = search->expansion.cursor = 0;
	if (node->launched)
		Nav_PadFlights(&node->state, dx, dy);
	if (node->state.pm_flags & PMF_ON_LADDER)
	{
		facing = PM_LadderTimeToYaw(node->state.pm_time);
		short ladder = ANGLE2SHORT(facing);
		Nav_QueueAction((nav_action_t){ladder, 0, 200, 0, 12, 0, BOT_MOVE_LADDER});
		Nav_QueueAction((nav_action_t){ladder, 0, -200, 0, 12, 0, BOT_MOVE_LADDER});
		if (ladder != direct)
			Nav_QueueAction((nav_action_t){direct, 0, 200, 0, 12, 0, BOT_MOVE_LADDER});
		Nav_QueueAction((nav_action_t){direct, 0, 200, 0, 12, 0, BOT_MOVE_LADDER, use_at});
		return;
	}
	if (ground && search->pad_cost)
	{
		float x = search->pad[0] - node->state.origin[0] * 0.125f;
		float y = search->pad[1] - node->state.origin[1] * 0.125f;
		short yaw = ANGLE2SHORT(atan2f(y, x) * 180 / M_PI);
		Nav_QueueAction((nav_action_t){yaw, 0, 300, 0, 8, 0, BOT_MOVE_WALK});
		Nav_QueueAction((nav_action_t){yaw, 0, 300, 0, 20, 3, BOT_MOVE_JUMP});
		Nav_QueueAction((nav_action_t){yaw, 0, 300, 0, 20, 0, BOT_MOVE_JUMP});
	}
	if (search->goal.kind == BOT_NAV_VANTAGE && ground && Nav_Distance(node->state.origin) < 64)
	{
		Nav_QueueAction((nav_action_t){direct, 0, 0, 0, 16, 0, BOT_MOVE_WALK});
		Nav_QueueAction((nav_action_t){direct, 0, 65, 0, 12, 0, BOT_MOVE_WALK});
	}

	if (!swimming)
	{
		/* The grab boundary can run through a 16-unit cell. Only reuse a
		 * probe at the same position in this bot's current search slice.
		 * The goal, and thus the search yaw, is fixed during the slice. */
		const short *origin = node->state.origin;
		byte ducked = (node->state.pm_flags & PMF_DUCKED) != 0;
		unsigned slot = ((unsigned)origin[0] * 73856093u ^ (unsigned)origin[1] * 19349663u ^
			(unsigned)origin[2] * 83492791u ^ ducked) & (NAV_LADDER_CACHE_SIZE - 1);
		nav_ladder_cell_t *cell = &ladder_cache[slot];

		if (cell->slice != trace_slice || cell->ducked != ducked ||
			memcmp(cell->origin, origin, sizeof(cell->origin)) != 0)
		{
			cell->slice = trace_slice;
			VectorCopy(origin, cell->origin);
			cell->ducked = ducked;
			cell->found = PP_Ladder_NavFacing(search->owner, &node->state, goal_yaw, &cell->facing);
		}
		if (cell->found)
		{
			short ladder = ANGLE2SHORT(cell->facing);
			Nav_QueueAction((nav_action_t){ladder, 0, 200, 0, 12, 0, BOT_MOVE_LADDER, use_at});
			Nav_QueueAction((nav_action_t){ladder, 0, -200, 0, 12, 0, BOT_MOVE_LADDER, use_at});
		}
	}

	/* Keep holding Jump across search edges on tall zombie climbs. */
	qboolean zombie = DM_IsZombie(search->owner);
	qboolean climbing = zombie && (node->state.pm_flags & PMF_WALL_RUN);
	qboolean can_start = ground && (node->state.pm_flags & PMF_STICKY_BOOTS) &&
		search->goal.origin[2] - node->state.origin[2] * 0.125f > 32;
	if (!swimming && (climbing || can_start))
		Nav_QueueAction((nav_action_t){direct, 0, 300, 300, 32, 0, BOT_MOVE_CLIMB});

	for (dir = -1; dir < NAV_HEADINGS; dir++)
	{
		short yaw = dir < 0 ? direct : (short)(dir * (65536 / NAV_HEADINGS));
		Nav_QueueAction((nav_action_t){yaw, 0, 300, 0, 8, 0, move});
		if (swimming)
		{
			Nav_QueueAction((nav_action_t){yaw, 0, 240, 250, 12, 0, move});
			Nav_QueueAction((nav_action_t){yaw, ANGLE2SHORT(30), 240, -200, 12, 0, move});
		}
		else if ((ground || parent == 0) &&
			(dir < 0 || parent == 0 || search->fine_search || (dir & 1) == 0))
			Nav_QueueAction((nav_action_t){yaw, 0, 300, 0, 20, 3, BOT_MOVE_JUMP});

		if (dir < 0 || (search->fine_search && ground))
		{
			Nav_QueueAction((nav_action_t){yaw, 0, 180, 0, 5, 0, move});
			if (!swimming && ground)
				Nav_QueueAction((nav_action_t){yaw, 0, 220, 0, 18, 0, BOT_MOVE_JUMP});
		}
	}

	if (swimming)
	{
		Nav_QueueAction((nav_action_t){direct, 0, 0, 300, 12, 0, move});
		Nav_QueueAction((nav_action_t){direct, 0, 0, -300, 12, 0, move});
	}
	else
		Nav_QueueAction((nav_action_t){direct, 0, 0, 0, 8, 0, move});
}

static qboolean
Nav_BuildEdge(bot_route_step_t *route)
{
	const nav_node_t *node = &search->workspace->nodes[search->rebuild_node];
	const nav_node_t *parent = &search->workspace->nodes[node->parent];
	pmove_t pm = {0};
	int i;

	pm.s = parent->state;
	DM_MobilityTraits(search->owner, &pm);
	pm.trace = Nav_Trace;
	pm.pointcontents = gi.pointcontents;
	pm.snapinitial = node->parent == 0 && search->initial_snap;
	for (i = 0; i < node->action.length; i++)
	{
		bot_route_step_t *step = &route[parent->ticks + i];
		step->cmd = Nav_Command(&pm.s, &node->action, i);
		step->kind = node->action.kind;
		if (!Nav_Move(&pm, &node->action, i))
			return false;
		memcpy(step->end, pm.s.origin, sizeof(step->end));
	}
	if (parent->ticks + node->action.length == search->route_length)
		search->route_end = (bot_nav_start_t){pm.s, pm.waterlevel};
	search->rebuild_node = node->parent;
	return true;
}

static nav_search_t *
Nav_FindSearch(const edict_t *owner)
{
	int i;
	for (i = 0; i < (int)(sizeof(searches) / sizeof(searches[0])); i++)
	{
		if (searches[i].owner == owner)
			return &searches[i];
	}
	return NULL;
}

void
BotNav_Reset(void)
{
	pad_count = 0;
	memset(searches, 0, sizeof(searches));
	memset(ladder_cache, 0, sizeof(ladder_cache));
	search = NULL;
}

qboolean
BotNav_Searching(const edict_t *ent)
{
	return Nav_FindSearch(ent) != NULL;
}

int
BotNav_Active(void)
{
	int count = 0;
	for (int i = 0; i < (int)ARRLEN(searches); i++)
		count += searches[i].owner != NULL;
	return count;
}

qboolean
BotNav_CanSearch(const edict_t *ent)
{
	return BotNav_Searching(ent) || Nav_FindSearch(NULL) != NULL;
}

void
BotNav_Stop(edict_t *ent)
{
	nav_search_t *found = Nav_FindSearch(ent);
	if (found)
		found->owner = NULL;
}

static pmove_t
Nav_PlayerMove(edict_t *ent)
{
	pmove_t pm = {0};
	int i;

	pm.s = ent->client->ps.pmove;
	pm.s.pm_type = PM_NORMAL;
	pm.s.gravity = sv_gravity->value;
	for (i = 0; i < 3; i++)
	{
		pm.s.origin[i] = (short)(ent->s.origin[i] * 8);
		pm.s.velocity[i] = (short)(int)(ent->velocity[i] * 8);
	}
	pm.trace = Nav_Trace;
	pm.pointcontents = gi.pointcontents;
	pm.snapinitial = memcmp(&pm.s, &ent->client->old_pmove, sizeof(pm.s)) != 0;
	/* A bot may equip a perk or activate Ultraspeed before its first move.
	 * An empty command refreshes flags without pressing Use. */
	if (deathmatch->value)
		DM_MobilityInput(ent, &pm);
	return pm;
}

static qboolean
Nav_MatchesStart(const pmove_state_t *state, int water, const bot_nav_start_t *start)
{
	const pmove_state_t *expected = &start->state;
	if (water != start->water || state->pm_flags != expected->pm_flags ||
		state->pm_time != expected->pm_time)
		return false;
	for (int i = 0; i < 3; i++)
	{
		if (abs(state->origin[i] - expected->origin[i]) > 16 ||
			abs(state->velocity[i] - expected->velocity[i]) > 256 ||
			state->delta_angles[i] != expected->delta_angles[i])
			return false;
	}
	return true;
}

qboolean
BotNav_MatchesStart(edict_t *ent, const bot_nav_start_t *start)
{
	pmove_t pm = Nav_PlayerMove(ent);
	return Nav_MatchesStart(&pm.s, ent->waterlevel, start);
}

void
BotNav_Begin(edict_t *ent, const bot_nav_goal_t *destination, qboolean fine, const bot_nav_start_t *start)
{
	pmove_t pm = Nav_PlayerMove(ent);
	if (start)
	{
		pm.s = start->state;
		pm.snapinitial = false;
	}
	search = Nav_FindSearch(NULL);

	search->workspace = &workspaces[search - searches];
	if (++search->workspace->current == 0)
	{
		memset(search->workspace->generation, 0, sizeof(search->workspace->generation));
		search->workspace->current = 1;
	}
	search->node_count = search->heap_count = 0;
	search->expansion.count = search->expansion.cursor = 0;
	search->rebuild_node = search->route_length = 0;
	search->advance_node = 0;
	search->rebuild_partial = false;
	search->owner = ent;
	search->goal = *destination;
	search->fine_search = fine;
	search->initial_snap = pm.snapinitial;
	vec3_t from;
	for (int i = 0; i < 3; ++i)
		from[i] = pm.s.origin[i] * .125f;
	search->pad_cost = 0;
	if (BotNav_PadApproach(from, destination->origin, search->pad))
		search->pad_cost = 75 + .25f * hypotf(destination->origin[0] - search->pad[0],
			destination->origin[1] - search->pad[1]);
	/* Air left at the root. A queued lead can still spend some of it. */
	int water = start ? start->water : ent->waterlevel;
	int air = NAV_AIR_STEPS;
	if (water >= 3)
	{
		if (ent->waterlevel >= 3)
			air = (int)((ent->air_finished - level.time) * 1000 / BOT_MOVE_MSEC);
		if (start)
			air -= BOT_APPROACH_STEPS;
		air = Q_clamp(air, 0, NAV_AIR_STEPS);
	}
	Nav_Add(&pm.s, water, -1, NULL, false, air, false);
}

int
BotNav_Search(edict_t *ent, int budget, long long deadline, float age, float retry_time, bot_route_step_t *route,
		qboolean *partial, bot_nav_start_t *end, bot_nav_metrics_t *metrics)
{
	long long started = metrics ? BotNav_TimeUS() : 0;
	long long rebuilt_before = metrics ? metrics->rebuild_us : 0;
	int result = 0;
	search = Nav_FindSearch(ent);
	Nav_BeginTraces(ent);
	profile = metrics;
	*partial = false;
	if (!search->rebuild_node && age >= (retry_time ? 1.4f : 0.55f) && search->advance_node)
	{
		/* Release the planner while following a useful prefix of a hard route. */
		search->rebuild_node = search->advance_node;
		search->route_length = search->workspace->nodes[search->advance_node].ticks;
		search->rebuild_partial = true;
	}
	if (!search->rebuild_node && retry_time >= 0 && age >= (retry_time ? retry_time : (search->goal.kind == BOT_NAV_VANTAGE ? 4.0f : 1.8f)))
		result = BOT_NAV_DEFERRED;

	while (!result && BotNav_TimeUS() < deadline)
	{
		if (search->rebuild_node)
		{
			long long rebuilding = metrics ? BotNav_TimeUS() : 0;
			if (!Nav_BuildEdge(route))
			{
				result = -1;
				break;
			}
			if (metrics)
				metrics->rebuild_us += BotNav_TimeUS() - rebuilding;
			if (!search->rebuild_node)
			{
				result = search->route_length;
				*partial = search->rebuild_partial;
				*end = search->route_end;
				break;
			}
		}
		else if (search->expansion.cursor < search->expansion.count)
		{
			int found = Nav_Try(search->expansion.parent, search->expansion.actions[search->expansion.cursor++]);
			if (found >= 0)
			{
				search->rebuild_node = found;
				search->route_length = search->workspace->nodes[found].ticks;
			}
		}
		else
		{
			int current;
			if (!search->heap_count || search->node_count >= NAV_LIMIT)
			{
				result = -1;
				break;
			}
			if (budget-- <= 0)
				break;
			current = Nav_Pop();
			if (search->workspace->visited[search->workspace->nodes[current].cell] != current + 1)
				continue;
			if (metrics)
				metrics->expanded++;
			Nav_Expand(current);
		}
	}
	if (metrics)
		/* several searches can run in one frame: add this one's time */
		metrics->search_us += BotNav_TimeUS() - started - (metrics->rebuild_us - rebuilt_before);
	profile = NULL;
	trace_passent = NULL;
	return result;
}

int
BotNav_DirectPickup(edict_t *ent, const edict_t *pickup, int *budget, bot_route_step_t *route)
{
	bot_nav_goal_t destination = {0};
	pmove_t pm;
	nav_action_t action = {0};
	vec3_t delta;
	int i, result = 0;

	VectorSubtract(pickup->s.origin, ent->s.origin, delta);
	if (!ent->groundentity || ent->waterlevel >= 2 || fabsf(delta[2] + 9) > 18 ||
		delta[0] * delta[0] + delta[1] * delta[1] > 150 * 150)
		return 0;
	VectorCopy(pickup->absmin, destination.mins);
	VectorCopy(pickup->absmax, destination.maxs);
	pm = Nav_PlayerMove(ent);
	action.yaw = ANGLE2SHORT(atan2f(delta[1], delta[0]) * 180 / M_PI);
	action.forward = 260;
	Nav_BeginTraces(ent);
	for (i = 0; i < BOT_APPROACH_STEPS && *budget > 0; i++)
	{
		bot_route_step_t *step = &route[i];
		--*budget;
		step->cmd = Nav_Command(&pm.s, &action, i);
		step->kind = BOT_MOVE_WALK;
		Nav_Move(&pm, &action, i);
		if (!pm.groundentity || pm.waterlevel >= 2 || (pm.watertype & (CONTENTS_LAVA | CONTENTS_SLIME)))
			break;
		memcpy(step->end, pm.s.origin, sizeof(step->end));
		if (Nav_AtGoal(&pm, &destination))
		{
			result = i + 1;
			break;
		}
	}
	trace_passent = NULL;
	return result;
}

/* Limit turns on local walks at the same 25 ms cadence used to execute them.
 * The simulated and played back commands therefore follow the same curve. */
static short
Nav_SteerYaw(short current, short target)
{
	short delta = (short)(target - current);
	int max_turn = ANGLE2SHORT(480.0f * BOT_MOVE_MSEC / 1000);
	return (short)(current + Q_clamp(delta, -max_turn, max_turn));
}

/* Sidestep or backpedal during the turn. This lets a bot leave a wall
 * immediately while its view catches up with its next travel heading. */
static void
Nav_WalkFacing(pmove_t *pm, const nav_action_t *action, short travel_yaw, bot_route_step_t *step)
{
	usercmd_t cmd = Nav_Command(&pm->s, action, 0);
	short offset = (short)(travel_yaw - action->yaw);
	if (offset)
	{
		float radians = offset * (2 * M_PI / 65536);
		cmd.forwardmove = (short)lrintf(action->forward * cosf(radians));
		cmd.sidemove = (short)lrintf(-action->forward * sinf(radians));
	}
	step->kind = action->kind;
	step->cmd = pm->cmd = cmd;
	Nav_Pmove(pm);
}

/* Test the whole ascent, including clearing the lip and landing, against
 * the normal player hull before sending any input or spending a cooldown. */
static int
Nav_TryClimb(edict_t *ent, const vec3_t goal, const vec3_t lip, qboolean hook,
		int *budget, bot_route_step_t *route, bot_nav_start_t *end)
{
	pmove_t pm = Nav_PlayerMove(ent);
	vec3_t delta;
	short stats[MAX_STATS] = {0};
	int flight = 0;
	qboolean airborne = false;
	nav_action_t action = {.forward = 300, .kind = BOT_MOVE_CLIMB};

	VectorSubtract(lip, ent->s.origin, delta);
	action.yaw = ANGLE2SHORT(atan2f(delta[1], delta[0]) * 180 / M_PI);
	if (hook)
	{
		/* Aim just below the edge. Check the quantized command angle,
		 * and respect every interaction that has priority over the hook. */
		float pitch = -atan2f(delta[2] - ent->viewheight - 2, hypotf(delta[0], delta[1])) * 180 / M_PI;
		action.pitch = ANGLE2SHORT(Q_clamp(pitch, -89, 89));
		action.use_at = 1;
		vec3_t angles = {SHORT2ANGLE(action.pitch), SHORT2ANGLE(action.yaw), 0};
		pm.cmd = Nav_Command(&pm.s, &action, 0);
		if ((ent->client->buttons & BUTTON_USE) ||
			(!pm.zombie && (DM_NearbyMount(ent) || PP_HelicopterBoardingTarget(ent) ||
				PP_GroundVehicleBoardingHint(ent))) ||
			PP_Ladder_NavUse(ent, &pm))
			return 0;
		flight = DM_PreviewGrapple(ent, angles, stats);
		if (!flight)
			return 0;
		/* Don't spend the long cooldown on an intervening wall or a
		 * small step when the intended ledge is still far overhead. */
		if (pm.climbing_claw && (stats[STAT_GRAPPLE_Z] * 0.125f < lip[2] - 24 ||
			lip[2] - ent->s.origin[2] < (goal[2] - ent->s.origin[2]) * 0.33f))
			return 0;
		/* A long cast gives a running hunter time to get under the
		 * overhang, where the pull would catch on the underside. */
		if (pm.zombie)
			action.coast = (flight + BOT_MOVE_MSEC - 1) / BOT_MOVE_MSEC;
	}
	VectorSubtract(goal, ent->s.origin, delta);
	float initial = VectorLength(delta);
	for (int i = 0; i < BOT_CLIMB_STEPS && *budget > 0; i++)
	{
		bot_route_step_t *step = &route[i];
		if (!hook && !airborne)
		{
			/* Hit the wall near the apex of the approach jump. */
			float distance = hypotf(lip[0] - pm.s.origin[0] * 0.125f, lip[1] - pm.s.origin[1] * 0.125f);
			float speed = hypotf(pm.s.velocity[0], pm.s.velocity[1]) * 0.125f;
			action.up = distance < 32 + speed * 0.28f && !(pm.s.pm_flags & PMF_JUMP_HELD) ? 300 : 0;
		}
		step->cmd = pm.cmd = Nav_Command(&pm.s, &action, i);
		step->kind = BOT_MOVE_CLIMB;
		if (hook && flight <= 0)
			PM_GrapplePull(&pm, stats);
		--*budget;
		Nav_Pmove(&pm);
		if (hook && pm.climbing_claw && i * BOT_MOVE_MSEC < PP_CLAW_WINDUP_MSEC)
		{
			if (!pm.groundentity || (pm.s.pm_flags & (PMF_ON_LADDER | PMF_TIME_TELEPORT | PMF_TIME_WATERJUMP)))
				break;
			if ((i + 1) * BOT_MOVE_MSEC == PP_CLAW_WINDUP_MSEC)
			{
				flight = DM_PreviewClawRelease(ent, &pm, stats);
				if (!flight)
					break;
				action.coast = i + 1 + (flight + BOT_MOVE_MSEC - 1) / BOT_MOVE_MSEC;
			}
		}
		else if (flight > 0 && (flight -= pm.cmd.msec) <= 0)
			pm.s.pm_flags |= PMF_GRAPPLING;
		memcpy(step->end, pm.s.origin, sizeof(step->end));
		if (pm.waterlevel >= 2 || (pm.watertype & (CONTENTS_LAVA | CONTENTS_SLIME)) ||
			pm.s.origin[2] * 0.125f < ent->s.origin[2] - 20)
			break;
		if (!pm.groundentity)
			airborne = true;
		else if (airborne)
		{
			if (hook && pm.climbing_claw && pm.s.origin[2] * 0.125f < lip[2])
				break; /* A missed rim can still land on a low obstacle. */
			for (int axis = 0; axis < 3; axis++)
				delta[axis] = goal[axis] - pm.s.origin[axis] * 0.125f;
			if (!(pm.s.pm_flags & PMF_GRAPPLING) && pm.s.origin[2] * 0.125f > ent->s.origin[2] + 32 &&
				VectorLength(delta) < initial - 24)
			{
				*end = (bot_nav_start_t){pm.s, pm.waterlevel};
				return i + 1;
			}
			break;
		}
	}
	return 0;
}

/* Probe just inside the supporting plane. A horizontal trace through a
 * sloping platform would hit the top instead of its exposed edge. */
qboolean
BotNav_Ledge(edict_t *ent, const vec3_t from, const vec3_t goal, vec3_t lip)
{
	vec3_t start, inside, delta;
	VectorCopy(goal, start);
	VectorCopy(goal, inside);
	inside[2] -= 72;
	trace_t floor = gi.trace(start, NULL, NULL, inside, ent, MASK_SOLID);
	if (floor.startsolid || floor.fraction == 1 || floor.plane.normal[2] < 0.7f)
		return false;
	VectorSubtract(from, goal, delta);
	delta[2] = 0;
	inside[2] = floor.endpos[2] - 2;
	VectorCopy(from, start);
	start[2] = inside[2] - DotProduct(delta, floor.plane.normal) / floor.plane.normal[2];
	trace_t edge = gi.trace(start, NULL, NULL, inside, ent, MASK_SOLID);
	if (edge.startsolid || edge.fraction == 1 || fabsf(edge.plane.normal[2]) >= 0.7f)
		return false;
	VectorCopy(edge.endpos, lip);
	lip[2] += 2;
	return true;
}

int
BotNav_Climb(edict_t *ent, const vec3_t goal, int *budget, bot_route_step_t *route,
		bot_nav_start_t *end)
{
	if (!ent->groundentity || ent->waterlevel >= 2 || goal[2] < ent->s.origin[2] + 32 ||
		(ent->client->ps.pmove.pm_flags & (PMF_ON_LADDER | PMF_GRAPPLING | PMF_TIME_TELEPORT)))
		return 0;
	qboolean zombie = DM_IsZombie(ent);
	qboolean boots = Z_HasMutation(ent, MUT_CLAWED_FEET) || DM_HasPerk(ent, PERK_STICKY_BOOTS);
	qboolean hook = (Z_CanGrapple(ent) || DM_HasPerk(ent, PERK_GRAPPLING_HOOK)) &&
		ent->client->grapple_ready <= level.time;
	if ((!boots && !hook) || *budget < 12)
		return 0;

	/* A shelf or suspended platform has no wall at the bot's feet.
	 * Find the floor under the goal, then trace into its near edge.
	 * A blocked cable or a missed landing costs no live Use press. */
	vec3_t above, inside;
	VectorSet(inside, goal[0], goal[1], ent->s.origin[2]);
	trace_t wall = gi.trace(ent->s.origin, NULL, NULL, inside, ent, MASK_SOLID);
	vec3_t lip;
	if (hook && (wall.fraction == 1 || zombie) && goal[2] > ent->s.origin[2] + 75 &&
		BotNav_Ledge(ent, ent->s.origin, goal, lip))
	{
		Nav_BeginTraces(ent);
		int length = Nav_TryClimb(ent, goal, lip, true, budget, route, end);
		trace_passent = NULL;
		if (length || wall.fraction == 1) return length;
	}

	/* Locate the first vertical face on the path to a higher goal, then
	 * probe down just inside it to find the actual top of this ledge. */
	if (wall.startsolid || wall.fraction == 1 || wall.ent != world || fabsf(wall.plane.normal[2]) > 0.1f)
		return 0;
	VectorMA(wall.endpos, -2, wall.plane.normal, inside);
	VectorCopy(inside, above);
	above[2] = goal[2] + 8;
	trace_t top = gi.trace(above, NULL, NULL, inside, ent, MASK_SOLID);
	if (top.startsolid || top.fraction == 1 || top.ent != world || top.plane.normal[2] < 0.7f)
		return 0;
	float rise = top.endpos[2] - ent->s.origin[2] + 24;
	if (rise < 44)
		return 0;
	wall.endpos[2] = top.endpos[2];
	float run = hypotf(inside[0] - ent->s.origin[0], inside[1] - ent->s.origin[1]);
	int length = 0;
	Nav_BeginTraces(ent);
	/* A well-timed jump adds about 40 units before the boots take hold. */
	if (boots && (zombie || rise <= 260) && run <= 180)
		length = Nav_TryClimb(ent, goal, wall.endpos, false, budget, route, end);
	if (!length && hook && *budget >= 12)
		length = Nav_TryClimb(ent, goal, wall.endpos, true, budget, route, end);
	trace_passent = NULL;
	return length;
}

int
BotNav_Approach(edict_t *ent, const vec3_t goal, int *budget,
		bot_route_step_t *route, bot_nav_start_t *end)
{
	static const float turns[] = {0, 30, -30};
	qboolean swimming = ent->waterlevel >= 2;
	pmove_t start;
	vec3_t delta;
	float start_distance, yaw, pitch = 0, drop_limit;
	int direction, useful = 0;

	VectorSubtract(goal, ent->s.origin, delta);
	start_distance = hypotf(delta[0], delta[1]);
	if (!swimming && (!ent->groundentity || fabsf(delta[2]) > 96 ||
		start_distance < (fabsf(delta[2]) > 48 ? 96 : 48)))
		return 0;
	if (swimming)
	{
		pitch = -atan2f(delta[2], start_distance) * 180 / M_PI;
		start_distance = VectorLength(delta);
	}
	drop_limit = delta[2] > 40 ? 20 : 48;

	start = Nav_PlayerMove(ent);
	yaw = atan2f(delta[1], delta[0]) * 180 / M_PI;
	float side = remainderf(ent->client->v_angle[YAW] - yaw, 360) < 0 ? -1 : 1;
	Nav_BeginTraces(ent);
	for (direction = 0; direction < ARRLEN(turns) && !useful && *budget > 0; direction++)
	{
		pmove_t pm = start;
		nav_action_t action = {ANGLE2SHORT(yaw + side * turns[direction]), ANGLE2SHORT(pitch), 240, 0, BOT_APPROACH_STEPS, 0,
			swimming ? BOT_MOVE_SWIM : BOT_MOVE_WALK};
		short desired_yaw = action.yaw;
		if (!swimming)
			action.yaw = ANGLE2SHORT(ent->client->v_angle[YAW]);
		float best_distance = start_distance - 32;

		for (int i = 0; i < BOT_APPROACH_STEPS && *budget > 0; i++)
		{
			bot_route_step_t *step = &route[i];
			short before[3];
			--*budget;
			memcpy(before, pm.s.origin, sizeof(before));
			action.yaw = Nav_SteerYaw(action.yaw, desired_yaw);
			Nav_WalkFacing(&pm, &action, desired_yaw, step);
			if ((pm.watertype & (CONTENTS_LAVA | CONTENTS_SLIME)) ||
				(!swimming && ent->s.origin[2] - pm.s.origin[2] * 0.125f > drop_limit) ||
				!memcmp(before, pm.s.origin, sizeof(before)))
				break;
			memcpy(step->end, pm.s.origin, sizeof(step->end));
			if (!pm.groundentity && pm.waterlevel < 2)
				continue;
			float x = pm.s.origin[0] * 0.125f;
			float y = pm.s.origin[1] * 0.125f;
			float remaining = hypotf(goal[0] - x, goal[1] - y);
			if (swimming)
				remaining = hypotf(remaining, goal[2] - pm.s.origin[2] * 0.125f);
			if (remaining <= best_distance)
			{
				useful = i + 1;
				*end = (bot_nav_start_t){pm.s, pm.waterlevel};
				best_distance = remaining;
			}
			if (remaining < 28)
				break;
		}
	}
	trace_passent = NULL;
	return useful;
}

/* A short lip or the edge of a platform can leave every walking exit
 * blocked. Commit a jump only after finding a safe, displaced landing. */
int
BotNav_JumpClear(edict_t *ent, float yaw, int *budget, bot_route_step_t *route, bot_nav_start_t *end)
{
	static const float turns[] = {0, 90, -90, 180};
	pmove_t start = Nav_PlayerMove(ent);
	int length = 0;

	Nav_BeginTraces(ent);
	for (int dir = 0; dir < ARRLEN(turns) && !length && *budget >= BOT_JUMP_PROBE_STEPS; dir++)
	{
		pmove_t pm = start;
		nav_action_t action = {ANGLE2SHORT(yaw + turns[dir]), 0, 230, 0, 0, 2, BOT_MOVE_JUMP};
		qboolean airborne = false;
		for (int i = 0; i < BOT_JUMP_PROBE_STEPS; i++)
		{
			route[i].kind = BOT_MOVE_JUMP;
			route[i].cmd = Nav_Command(&pm.s, &action, i);
			--*budget;
			Nav_Move(&pm, &action, i);
			memcpy(route[i].end, pm.s.origin, sizeof(route[i].end));
			if ((pm.watertype & (CONTENTS_SLIME | CONTENTS_LAVA)) ||
				start.s.origin[2] - pm.s.origin[2] > 48 * 8)
				break;
			if (!pm.groundentity && pm.waterlevel < 2)
				airborne = true;
			else if (airborne)
			{
				if (hypotf(pm.s.origin[0] - start.s.origin[0], pm.s.origin[1] - start.s.origin[1]) >= 32 * 8)
				{
					length = i + 1;
					*end = (bot_nav_start_t){pm.s, pm.waterlevel};
				}
				break;
			}
			else if (i > action.jump_at)
				break;
		}
	}
	trace_passent = NULL;
	return length;
}

/* A reversal followed by the original input can return a walking player to
 * the search root with the same momentum. Only commit a loop after Pmove
 * confirms both its footing and its join to the still-running search. */
int
BotNav_WaitLoop(edict_t *ent, const bot_route_step_t *incoming, const bot_nav_start_t *anchor,
		int *budget, bot_route_step_t *route)
{
	if (!ent->groundentity || ent->waterlevel >= 2 || incoming->kind != BOT_MOVE_WALK ||
		(!incoming->cmd.forwardmove && !incoming->cmd.sidemove) || *budget < BOT_WAIT_LOOP_STEPS)
		return 0;
	pmove_t pm = Nav_PlayerMove(ent);
	usercmd_t cmd = incoming->cmd;
	cmd.forwardmove = -cmd.forwardmove;
	cmd.sidemove = -cmd.sidemove;
	const int turn_step = BOT_WAIT_LOOP_STEPS / 2 - 2;
	int length = 0;
	Nav_BeginTraces(ent);
	for (int i = 0; i < BOT_WAIT_LOOP_STEPS; i++)
	{
		if (i == turn_step)
		{
			float dx = (pm.s.origin[0] - anchor->state.origin[0]) * 0.125f;
			float dy = (pm.s.origin[1] - anchor->state.origin[1]) * 0.125f;
			if (dx * dx + dy * dy < 24 * 24)
				break;
			cmd.forwardmove = incoming->cmd.forwardmove;
			cmd.sidemove = incoming->cmd.sidemove;
		}
		route[i].kind = BOT_MOVE_WALK;
		route[i].cmd = pm.cmd = cmd;
		--*budget;
		Nav_Pmove(&pm);
		if (!pm.groundentity || pm.waterlevel >= 2 || (pm.watertype & (CONTENTS_SLIME | CONTENTS_LAVA)))
			break;
		memcpy(route[i].end, pm.s.origin, sizeof(route[i].end));
		if (i > turn_step && Nav_MatchesStart(&pm.s, pm.waterlevel, anchor))
		{
			length = i + 1;
			break;
		}
	}
	trace_passent = NULL;
	return length;
}

/* Follow a flank around an obstructed approach. Keep the previously crossed
 * ground as a fallback for dead ends and goals directly overhead. */
int
BotNav_Patrol(edict_t *ent, const vec3_t goal, const vec3_t previous, int *budget,
		bot_route_step_t *route, bot_nav_start_t *end)
{
	static const float turns[] = {0, 75, -75, 150, -150};
	if (!ent->groundentity || ent->waterlevel >= 2)
		return 0;
	pmove_t start = Nav_PlayerMove(ent);
	vec3_t delta;
	VectorSubtract(goal, ent->s.origin, delta);
	float goal_distance = hypotf(delta[0], delta[1]);
	float goal_yaw = atan2f(delta[1], delta[0]) * 180 / M_PI;
	float heading = ent->client->v_angle[YAW];
	if (hypotf(ent->velocity[0], ent->velocity[1]) > 32)
		heading = atan2f(ent->velocity[1], ent->velocity[0]) * 180 / M_PI;
	float offset = remainderf(heading - goal_yaw, 360);
	/* Try the flank nearest our current direction first. */
	float side = offset < 0 ? -1 : 1;
	int length = 0;
	Nav_BeginTraces(ent);
	for (int dir = goal_distance >= 80 ? -3 : -1; dir < (int)ARRLEN(turns) && !length && *budget >= 6; dir++)
	{
		float yaw, limit = 148;
		qboolean flank = dir < -1;
		if (flank)
			yaw = goal_yaw + (dir == -3 ? side : -side) * 60;
		else if (dir == -1)
		{
			if (!previous)
				continue;
			VectorSubtract(previous, ent->s.origin, delta);
			yaw = atan2f(delta[1], delta[0]) * 180 / M_PI;
			limit = Q_min(limit, hypotf(delta[0], delta[1]));
		}
		else
			yaw = heading + turns[dir];
		pmove_t pm = start;
		nav_action_t action = {ANGLE2SHORT(ent->client->v_angle[YAW]), 0, 180, 0, 0, 0, BOT_MOVE_WALK};
		short desired_yaw = ANGLE2SHORT(yaw);
		qboolean returning = false;
		for (int i = 0; i < BOT_PATROL_STEPS && *budget > 0; i++)
		{
			bot_route_step_t *step = &route[i];
			short before[3];
			memcpy(before, pm.s.origin, sizeof(before));
			action.yaw = Nav_SteerYaw(action.yaw, desired_yaw);
			--*budget;
			Nav_WalkFacing(&pm, &action, desired_yaw, step);
			float drop = (start.s.origin[2] - pm.s.origin[2]) * 0.125f;
			if (pm.waterlevel >= 2 || (pm.watertype & (CONTENTS_SLIME | CONTENTS_LAVA)) ||
				drop > (flank && goal[2] > ent->s.origin[2] + 40 ? 20 : 48))
				break;
			memcpy(step->end, pm.s.origin, sizeof(step->end));
			if (!pm.groundentity)
				continue;
			float progress = hypotf(pm.s.origin[0] - before[0], pm.s.origin[1] - before[1]) * 0.125f;
			if (progress < 0.25f && i >= 4)
				break;
			float dx = (pm.s.origin[0] - start.s.origin[0]) * 0.125f;
			float dy = (pm.s.origin[1] - start.s.origin[1]) * 0.125f;
			float travelled = hypotf(dx, dy);
			float remaining = hypotf(goal[0] - pm.s.origin[0] * 0.125f, goal[1] - pm.s.origin[1] * 0.125f);
			if (flank && remaining > goal_distance - 8)
			{
				if (length || travelled > 64)
					break;
				continue;
			}
			if (travelled >= 24 || returning)
			{
				length = i + 1;
				*end = (bot_nav_start_t){pm.s, pm.waterlevel};
			}
			if (!returning && travelled >= limit)
			{
				if (remaining < goal_distance - 24)
					break;
				desired_yaw = ANGLE2SHORT(atan2f(-dy, -dx) * 180 / M_PI);
				returning = true;
			}
			else if (returning && travelled < 14)
				break;
		}
	}
	trace_passent = NULL;
	return length;
}

int
BotNav_Escape(edict_t *ent, const bot_route_step_t *blocked, bot_route_step_t *route)
{
	static const float turns[] = {180, 90, -90, 135, -135};
	pmove_t start = Nav_PlayerMove(ent);
	short yaw = (short)(blocked->cmd.angles[YAW] + start.s.delta_angles[YAW]);
	qboolean swimming = ent->waterlevel >= 2;
	/* A bot already falling can back away and land on a lower surface. */
	float drop_limit = ent->groundentity ? 24 : 64;
	qboolean on_ladder = (start.s.pm_flags & PMF_ON_LADDER) != 0;
	int direction, result = 0;

	Nav_BeginTraces(ent);
	for (direction = on_ladder ? -1 : 0; direction < (int)(sizeof(turns) / sizeof(turns[0])); direction++)
	{
		qboolean ladder = direction < 0;
		nav_action_t action = {yaw, 0, 170, swimming ? 150 : 0, BOT_ESCAPE_STEPS, 0,
			swimming ? BOT_MOVE_SWIM : BOT_MOVE_WALK};
		pmove_t pm = start;
		vec3_t movement;
		int i;

		if (ladder)
		{
			action.yaw = ANGLE2SHORT(PM_LadderTimeToYaw(start.s.pm_time));
			action.forward = blocked->cmd.forwardmove > 0 ? -200 : 200;
			action.up = 0;
			action.kind = BOT_MOVE_LADDER;
		}
		else
		{
			action.yaw = (short)(yaw + ANGLE2SHORT(turns[direction]));
			if (on_ladder)
				action.use_at = ent->client->buttons & BUTTON_USE ? 2 : 1;
		}
		for (i = 0; i < BOT_ESCAPE_STEPS; i++)
		{
			bot_route_step_t *step = &route[i];
			step->cmd = Nav_Command(&pm.s, &action, i);
			step->kind = action.kind;
			if (!Nav_Move(&pm, &action, i) || (pm.watertype & (CONTENTS_LAVA | CONTENTS_SLIME)))
				break;
			memcpy(step->end, pm.s.origin, sizeof(step->end));
		}
		if (i != BOT_ESCAPE_STEPS)
			continue;
		if (!pm.groundentity && pm.waterlevel < 2 && !(ladder && (pm.s.pm_flags & PMF_ON_LADDER)))
			continue;
		for (i = 0; i < 3; i++)
			movement[i] = (pm.s.origin[i] - start.s.origin[i]) * 0.125f;
		if (DotProduct(movement, movement) < 14 * 14 ||
			(!ladder && !swimming && (movement[2] < -drop_limit ||
			movement[0] * movement[0] + movement[1] * movement[1] < 14 * 14)))
			continue;
		result = BOT_ESCAPE_STEPS;
		break;
	}
	trace_passent = NULL;
	return result;
}
