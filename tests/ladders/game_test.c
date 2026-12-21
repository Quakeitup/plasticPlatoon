/* Ladders: Use grabs and lets go, Pmove climbs, the ends let go by themselves.
 * The world is a few boxes traced like Quake II brushes. */
#include "../../src/game/header/local.h"
#include "../../src/game/header/bot_nav.h"
#include <assert.h>

extern void Pmove(pmove_t *pm);
extern void P_FallingDamage(edict_t *ent);
extern void trigger_push_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);
extern game_export_t *GetGameAPI(game_import_t *import);

void Com_DPrintf(const char *format, ...) {}

typedef struct
{
	vec3_t mins, maxs;
	int contents;
} box_t;

#define LADDER_SOLID (CONTENTS_SOLID | CONTENTS_LADDER | CONTENTS_DETAIL)
#define LADDER_VOLUME (CONTENTS_LADDER | CONTENTS_MIST | CONTENTS_DETAIL)

static const box_t boxes[] = {
	{{-1024, -1024, -64}, {1024, 1024, 0}, CONTENTS_SOLID}, /* ground */
	/* A: a Quake II ladder, a solid brush against the side of a platform */
	{{64, -256, 0}, {512, -128, 192}, CONTENTS_SOLID},
	{{56, -216, 0}, {64, -168, 192}, LADDER_SOLID},
	/* B: a ladder volume up a tall wall, through a hatch in an upper floor */
	{{64, 128, 0}, {96, 256, 512}, CONTENTS_SOLID},
	{{-512, 128, 176}, {24, 256, 192}, CONTENTS_SOLID},
	{{-512, 128, 384}, {24, 256, 400}, CONTENTS_SOLID},
	{{16, 168, 0}, {64, 216, 400}, LADDER_VOLUME},
	/* A short wall with no ladder, too tall for a normal jump. */
	{{64, 320, 0}, {512, 448, 96}, CONTENTS_SOLID},
	/* Facing walls for chaining jumps. The gap between hull contacts is 128. */
	{{-800, -640, 0}, {800, -600, 640}, CONTENTS_SOLID},
	{{-800, -440, 0}, {800, -400, 640}, CONTENTS_SOLID},
	/* A tall wall alongside two platforms separated by a 280-unit gap. */
	{{-800, 600, 0}, {800, 640, 512}, CONTENTS_SOLID},
	{{-400, 512, 0}, {-140, 600, 96}, CONTENTS_SOLID},
	{{140, 512, 0}, {400, 600, 96}, CONTENTS_SOLID},
	/* Wall trim: a vertical rib, a horizontal band and a deeper overhang. */
	{{900, -300, 0}, {1100, 300, 512}, CONTENTS_SOLID},
	{{882, -8, 0}, {900, 8, 512}, CONTENTS_SOLID},
	{{888, -240, 140}, {900, -120, 152}, CONTENTS_SOLID},
	{{876, 120, 140}, {900, 240, 152}, CONTENTS_SOLID},
	/* A narrow perch near the limit of a grappling hook's reach. */
	{{-1000, 304, 0}, {-940, 496, 1280}, CONTENTS_SOLID},
	/* A floating shelf has no vertical wall to climb from the floor. */
	{{140, 720, 288}, {512, 880, 304}, CONTENTS_SOLID},
};

static cvar_t vars[128];
static int var_count;
static edict_t *player;
static csurface_t surface;

static cvar_t *
Cvar(const char *name, const char *value, int flags)
{
	for (int i = 0; i < var_count; ++i)
		if (!strcmp(vars[i].name, name))
			return &vars[i];
	assert(var_count < ARRLEN(vars));
	cvar_t *var = &vars[var_count++];
	var->name = (char *)name;
	var->string = (char *)value;
	var->value = atof(value);
	var->flags = flags;
	return var;
}

static void Print(const char *format, ...) {}
static int center_messages;
static void Center(edict_t *player, const char *format, ...) { ++center_messages; }
static void Broadcast(int priority, const char *format, ...) {}
static void Link(edict_t *ent)
{
	VectorAdd(ent->s.origin, ent->mins, ent->absmin);
	VectorAdd(ent->s.origin, ent->maxs, ent->absmax);
}
static void Unlink(edict_t *ent) {}
static int Index(char *name) { return name && !strcmp(name, PP_PARACHUTE_MODEL) ? 2 : name != NULL; }
static void SetModel(edict_t *ent, char *name) { ent->s.modelindex = Index(name); }
static void Config(int index, char *value) {}
static void WriteInt(int value) {}
static void WriteString(char *value) {}
static void WriteVector(vec3_t value) {}
static void Multicast(vec3_t origin, multicast_t type) {}
static void Unicast(edict_t *ent, qboolean reliable) {}
static void Sound(edict_t *ent, int channel, int index, float volume, float attenuation, float offset) {}
static int ArgCount(void) { return 2; }
static char *Arg(int index) { return ""; }
static void QueueCommand(char *text) {}
static edict_t *jump_pad;
static edict_t *tentacle_target;
static int
BoxEdicts(vec3_t mins, vec3_t maxs, edict_t **list, int count, int type)
{
	if (!jump_pad || type != AREA_TRIGGERS || !count) return 0;
	for (int i = 0; i < 3; ++i)
		if (mins[i] - 1 > jump_pad->absmax[i] || maxs[i] + 1 < jump_pad->absmin[i]) return 0;
	list[0] = jump_pad;
	return 1;
}
static void *TagMalloc(int size, int tag) { return calloc(1, size); }

static int
Contents(vec3_t point)
{
	int contents = 0;

	for (size_t i = 0; i < ARRLEN(boxes); ++i)
	{
		const box_t *box = &boxes[i];

		if (point[0] >= box->mins[0] && point[0] < box->maxs[0] &&
			point[1] >= box->mins[1] && point[1] < box->maxs[1] &&
			point[2] >= box->mins[2] && point[2] < box->maxs[2])
		{
			contents |= box->contents;
		}
	}

	return contents;
}

/* CM_ClipBoxToBrush for an axial box brush. */
static void
Clip(const box_t *box, const vec3_t start, const vec3_t mins, const vec3_t maxs,
	const vec3_t end, trace_t *trace)
{
	float enter = -1, leave = 1;
	qboolean startout = false, getout = false;
	cplane_t plane = {0};

	for (int side = 0; side < 6; ++side)
	{
		int axis = side >> 1;
		float sign = (side & 1) ? -1.0f : 1.0f;
		float dist = (side & 1) ? maxs[axis] - box->mins[axis] : box->maxs[axis] - mins[axis];
		float d1 = sign * start[axis] - dist;
		float d2 = sign * end[axis] - dist;

		if (d2 > 0)
			getout = true;
		if (d1 > 0)
			startout = true;
		if (d1 > 0 && d2 >= d1)
			return;
		if (d1 <= 0 && d2 <= 0)
			continue;

		if (d1 > d2)
		{
			float f = (d1 - 0.03125f) / (d1 - d2);
			if (f > enter)
			{
				enter = f;
				memset(&plane, 0, sizeof(plane));
				plane.normal[axis] = sign;
				plane.type = sign > 0 ? axis : axis + 3;
				plane.dist = dist;
			}
		}
		else
		{
			float f = (d1 + 0.03125f) / (d1 - d2);
			if (f < leave)
				leave = f;
		}
	}

	if (!startout)
	{
		trace->startsolid = true;
		trace->contents |= box->contents;
		trace->ent = world;
		if (!getout)
		{
			trace->allsolid = true;
			trace->fraction = 0;
		}
		return;
	}

	if (enter < leave && enter > -1 && enter < trace->fraction)
	{
		trace->fraction = enter < 0 ? 0 : enter;
		trace->plane = plane;
		trace->contents = box->contents;
		trace->ent = world;
	}
}

static trace_t
Trace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end, edict_t *pass, int mask)
{
	vec3_t zero = {0, 0, 0};
	trace_t trace = {.fraction = 1, .surface = &surface};
	qboolean position = VectorCompare(start, end);

	for (size_t i = 0; i < ARRLEN(boxes); ++i)
		/* qbsp marks the leaves a solid brush fills CONTENTS_SOLID alone, and
		 * CM_TestInLeaf skips a leaf whose contents miss the mask. A position
		 * test without CONTENTS_SOLID therefore never sees a solid ladder. */
		if ((boxes[i].contents & mask) && !(position &&
				(boxes[i].contents & CONTENTS_SOLID) && !(mask & CONTENTS_SOLID)))
			Clip(&boxes[i], start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
	if (tentacle_target && pass != tentacle_target && (mask & CONTENTS_MONSTER))
	{
		box_t target = {.contents = CONTENTS_MONSTER};
		VectorAdd(tentacle_target->s.origin, tentacle_target->mins, target.mins);
		VectorAdd(tentacle_target->s.origin, tentacle_target->maxs, target.maxs);
		float fraction = trace.fraction;
		Clip(&target, start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
		if (trace.fraction < fraction) trace.ent = tentacle_target;
	}
	for (int i = 0; i < 3; ++i)
		trace.endpos[i] = start[i] + trace.fraction * (end[i] - start[i]);
	return trace;
}

static trace_t
PMTrace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end)
{
	return Trace(start, mins, maxs, end, NULL, MASK_PLAYERSOLID);
}

static void
Start(void)
{
	memset(&level, 0, sizeof(level));
	memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
	memset(game.clients, 0, game.maxclients * sizeof(*game.clients));
	globals.num_edicts = game.maxclients + 1;
	strcpy(level.mapname, "pp_ladder_test");
	level.framenum = 80;
	level.time = 8;
	world->inuse = true;
	world->classname = "worldspawn";
	edict_t *start = G_Spawn();
	start->classname = "info_player_start";
	VectorSet(start->s.origin, -300, 0, 24.125f);
	player = &g_edicts[1];
	G_InitEdict(player);
	player->client = &game.clients[0];
	InitClientPersistant(player->client);
	InitClientResp(player->client);
	PutClientInServer(player);
}

/* Stands the player at a spot, clear of every timer and ladder. */
static void
Place(float x, float y, float z)
{
	pmove_state_t *pmove = &player->client->ps.pmove;

	VectorSet(player->s.origin, x, y, z);
	for (int i = 0; i < 3; ++i)
	{
		pmove->origin[i] = (short)(player->s.origin[i] * 8);
		pmove->velocity[i] = 0;
	}
	pmove->pm_flags = 0;
	pmove->pm_time = 0;
	VectorClear(player->velocity);
	player->client->buttons = 0;
	player->groundentity = world;
}

static void
Think(float yaw, int forward, int up, int buttons, int msec)
{
	usercmd_t cmd = {.forwardmove = forward, .upmove = up, .buttons = buttons, .msec = msec};

	cmd.angles[YAW] = ANGLE2SHORT(yaw);
	ClientThink(player, &cmd);
	++level.framenum;
	level.time = level.framenum * FRAMETIME;
}

static qboolean
OnLadder(void)
{
	return (player->client->ps.pmove.pm_flags & PMF_ON_LADDER) != 0;
}

static float
Facing(void)
{
	return PM_LadderTimeToYaw(player->client->ps.pmove.pm_time);
}

static void
Grab(float yaw)
{
	Think(yaw, 0, 0, BUTTON_USE, 50);
	assert(OnLadder());
	Think(yaw, 0, 0, 0, 50);
}

static void
CheckFacingEncoding(void)
{
	assert(PM_LadderYawToTime(0) == 0 && PM_LadderYawToTime(360) == 0);
	assert(PM_LadderYawToTime(-90) == 192 && PM_LadderTimeToYaw(192) == 270);
	assert(fabsf(PM_LadderClampYaw(180, 0) - 120) < 0.001f);
	assert(fabsf(PM_LadderClampYaw(-170, 0) + 120) < 0.001f);
	assert(fabsf(PM_LadderClampYaw(30, 0) - 30) < 0.001f);
	assert(fabsf(PM_LadderAngleDelta(PM_LadderClampYaw(10, 270), 270) - 100) < 0.001f);
}

static void
CheckSolidLadder(void)
{
	/* walking into a ladder no longer climbs it */
	Start();
	Place(24, -192, 24.125f);
	for (int i = 0; i < 10; ++i)
		Think(0, 400, 0, 0, 100);
	assert(!OnLadder() && player->s.origin[2] < 25 && player->s.origin[0] < 41);

	/* Use grabs it from a step away, facing it, and pulls in */
	Place(20, -192, 24.125f);
	assert(PP_Ladder_CanGrab(player));
	Think(20, 0, 0, BUTTON_USE, 50);
	assert(OnLadder() && fabsf(PM_LadderAngleDelta(Facing(), 0)) < 1.5f);
	assert(!PP_Ladder_CanGrab(player));
	Think(20, 0, 0, BUTTON_USE, 50); /* held, not a new press */
	assert(OnLadder());
	Think(20, 0, 0, 0, 100);
	assert(player->s.origin[0] > 39 && player->s.origin[2] < 25);

	/* forward climbs at 200 units per second whichever way the climber looks */
	float z = player->s.origin[2];
	Think(0, 400, 0, 0, 50);
	assert(fabsf(player->s.origin[2] - z - 10) < 0.2f);
	Think(-60, 400, 0, 0, 50);
	assert(fabsf(player->s.origin[2] - z - 20) < 0.2f);
	/* half a stick climbs at half speed */
	Think(-60, 100, 0, 0, 100);
	assert(fabsf(player->s.origin[2] - z - 30) < 0.2f);
	/* no input holds on; no gravity */
	Think(0, 0, 0, 0, 100);
	assert(OnLadder() && fabsf(player->s.origin[2] - z - 30) < 0.2f);

	/* turning stops 120 degrees from the ladder */
	Think(170, 0, 0, 0, 50);
	assert(fabsf(PM_LadderAngleDelta(player->client->v_angle[YAW], 120)) < 0.5f);
	Think(-150, 0, 0, 0, 50);
	assert(fabsf(PM_LadderAngleDelta(player->client->v_angle[YAW], -120)) < 0.5f);

	/* over the top onto the platform */
	for (int i = 0; i < 40 && OnLadder(); ++i)
		Think(0, 400, 0, 0, 50);
	assert(!OnLadder());
	for (int i = 0; i < 20; ++i)
		Think(0, 0, 0, 0, 50);
	assert(player->s.origin[2] > 215.5f && player->s.origin[2] < 217);
	assert(player->s.origin[0] > 48 && player->groundentity);

	/* down to the floor steps off */
	Place(20, -192, 24.125f);
	Grab(0);
	for (int i = 0; i < 6; ++i)
		Think(0, 400, 0, 0, 50);
	assert(OnLadder() && player->s.origin[2] > 70);
	for (int i = 0; i < 20 && OnLadder(); ++i)
		Think(0, -400, 0, 0, 50);
	assert(!OnLadder() && player->s.origin[2] < 25);

	/* jump leaps away from the ladder */
	Place(20, -192, 24.125f);
	Grab(0);
	for (int i = 0; i < 6; ++i)
		Think(0, 400, 0, 0, 50);
	Think(0, 0, 400, 0, 50);
	assert(!OnLadder() && player->velocity[0] < -150 && player->velocity[2] > 0);

	/* or toward where the climber looks when that is away from it */
	Place(20, -192, 24.125f);
	Grab(0);
	for (int i = 0; i < 6; ++i)
		Think(0, 400, 0, 0, 50);
	Think(110, 0, 400, 0, 50);
	assert(!OnLadder() && player->velocity[1] > 100 && player->velocity[0] < 0);

	/* holding jump onto a ladder does not leap straight off it */
	Place(20, -192, 24.125f);
	Think(0, 0, 400, BUTTON_USE, 50);
	Think(0, 0, 400, 0, 50);
	assert(OnLadder());

	/* Use lets go in mid air: a plain drop */
	Place(20, -192, 24.125f);
	Grab(0);
	for (int i = 0; i < 6; ++i)
		Think(0, 400, 0, 0, 50);
	z = player->s.origin[2];
	Think(0, 0, 0, BUTTON_USE, 50);
	assert(!OnLadder());
	Think(0, 0, 0, 0, 100);
	assert(player->s.origin[2] < z);
}

static void
CheckLadderVolume(void)
{
	/* standing in a volume, Use faces the wall behind it and pulls in */
	Start();
	Place(40, 192, 24.125f);
	assert(PP_Ladder_CanGrab(player));
	Think(30, 0, 0, BUTTON_USE, 50);
	assert(OnLadder() && fabsf(PM_LadderAngleDelta(Facing(), 0)) < 1.5f);
	Think(30, 0, 0, 0, 100);
	assert(player->s.origin[0] > 47 && player->s.origin[0] < 48.1f);

	/* up past the hatch; Use while looking at the floor steps onto it */
	for (int i = 0; i < 19; ++i)
		Think(0, 400, 0, 0, 50);
	assert(OnLadder() && player->s.origin[2] > 210 && player->s.origin[2] < 220);
	Think(180, 0, 0, BUTTON_USE, 50);
	assert(!OnLadder() && player->velocity[0] < 0 && player->velocity[2] > 0);
	for (int i = 0; i < 20; ++i)
		Think(180, 0, 0, 0, 50);
	assert(player->s.origin[2] > 215.5f && player->s.origin[2] < 217);
	assert(player->s.origin[0] < 40 && player->groundentity);

	/* where the volume ends below a wall, the climber stays at the top */
	Place(40, 192, 24.125f);
	Grab(0);
	for (int i = 0; i < 60; ++i)
		Think(0, 400, 0, 0, 50);
	assert(OnLadder() && player->s.origin[2] > 410 && player->s.origin[2] < 423.5f);

	/* and climbs back down */
	for (int i = 0; i < 5; ++i)
		Think(0, -400, 0, 0, 50);
	assert(OnLadder() && player->s.origin[2] < 380);

	/* out of a hatch at the top, forward climbs onto the floor the climber looks at */
	for (int i = 0; i < 10 && OnLadder(); ++i)
		Think(150, 400, 0, 0, 50);
	assert(!OnLadder());
	for (int i = 0; i < 20; ++i)
		Think(150, 0, 0, 0, 50);
	assert(player->s.origin[2] > 423.5f && player->s.origin[2] < 425);
	assert(player->s.origin[0] < 40 && player->groundentity);
}

static void
CheckNothingToGrab(void)
{
	Start();
	Place(-300, 0, 24.125f);
	assert(!PP_Ladder_CanGrab(player));
	Think(0, 0, 0, BUTTON_USE, 50);
	assert(!OnLadder());

	/* a solid ladder behind the player is out of reach of a grab */
	Place(20, -192, 24.125f);
	Think(180, 0, 0, 0, 50);
	assert(!PP_Ladder_CanGrab(player));
	Think(180, 0, 0, BUTTON_USE, 50);
	assert(!OnLadder());
}

static void
CheckReleases(void)
{
	pmove_t pm = {.trace = PMTrace, .pointcontents = Contents};

	pm.s.pm_type = PM_DEAD;
	pm.s.pm_flags = PMF_ON_LADDER;
	pm.s.pm_time = 64;
	pm.s.gravity = 800;
	pm.s.origin[0] = 40 * 8;
	pm.s.origin[1] = -192 * 8;
	pm.s.origin[2] = 100 * 8;
	pm.cmd.msec = 50;
	Pmove(&pm);
	assert(!(pm.s.pm_flags & PMF_ON_LADDER) && !pm.s.pm_time);

	memset(&pm.s, 0, sizeof(pm.s));
	pm.s.gravity = 800;
	pm.s.pm_flags = PMF_ON_LADDER | PMF_TIME_TELEPORT;
	pm.s.pm_time = 20;
	pm.s.origin[0] = 40 * 8;
	pm.s.origin[1] = -192 * 8;
	pm.s.origin[2] = 100 * 8;
	Pmove(&pm);
	assert(!(pm.s.pm_flags & PMF_ON_LADDER) && (pm.s.pm_flags & PMF_TIME_TELEPORT));

	memset(&pm.s, 0, sizeof(pm.s));
	pm.s.gravity = 800;
	pm.s.pm_flags = PMF_ON_LADDER | PMF_COOP_DOWNED;
	pm.s.pm_time = 20;
	pm.s.origin[0] = 40 * 8;
	pm.s.origin[1] = -192 * 8;
	pm.s.origin[2] = 100 * 8;
	Pmove(&pm);
	assert(!(pm.s.pm_flags & PMF_ON_LADDER) && !pm.s.pm_time);

	/* a climber who stays on keeps the facing in pm_time */
	memset(&pm.s, 0, sizeof(pm.s));
	pm.s.gravity = 800;
	pm.s.pm_flags = PMF_ON_LADDER;
	pm.s.pm_time = 64;
	pm.s.origin[0] = 40 * 8;
	pm.s.origin[1] = 192 * 8;
	pm.s.origin[2] = 100 * 8;
	Pmove(&pm);
	assert((pm.s.pm_flags & PMF_ON_LADDER) && pm.s.pm_time == 64);
}

static void
CheckBotLadderRoute(void)
{
	bot_nav_goal_t goal = {.origin = {-70, 192, 216}, .kind = BOT_NAV_VANTAGE};
	bot_route_step_t route[BOT_ROUTE_LIMIT];
	bot_nav_start_t end;
	qboolean partial, climbed = false, released = false;

	Start();
	Place(40, 192, 24.125f);
	BotNav_Begin(player, &goal, false, NULL);
	int length = BotNav_Search(player, 4096, BotNav_TimeUS() + 1000000,
		0, 0, route, &partial, &end, NULL);
	BotNav_Stop(player);
	assert(length > 0 && !partial);
	for (int i = 0; i < length; i++)
	{
		qboolean held = OnLadder();
		float old_z = player->s.origin[2];
		ClientThink(player, &route[i].cmd);
		climbed |= OnLadder() && player->s.origin[2] > old_z;
		released |= held && !OnLadder() && (route[i].cmd.buttons & BUTTON_USE);
		for (int axis = 0; axis < 3; axis++)
			assert(fabsf(player->s.origin[axis] - route[i].end[axis] * 0.125f) <= 0.125f);
	}
	assert(climbed && released && !OnLadder() && player->groundentity);
	assert(BotNav_MatchesStart(player, &end));
}

static void
CheckBotInterruptedClimb(void)
{
	Start();
	Place(20, -192, 84.125f);
	Think(0, 200, 0, BUTTON_USE, BOT_MOVE_MSEC);
	assert(OnLadder() && !player->groundentity && (player->client->buttons & BUTTON_USE));
	float z = player->s.origin[2];

	player->svflags |= SVF_BOT;
	deathmatch->value = 1;
	Bot_RunFrame();
	assert(!OnLadder() && player->s.origin[2] < z);
	assert(!BotNav_Searching(player));
	Bot_ClientRemoved(player);
	deathmatch->value = 0;
}

/* The ramp intersects the floor at x=0, directly under the dropped gib. */
static trace_t
RampImpact(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end, edict_t *pass, int mask)
{
	trace_t trace = Trace(start, mins, maxs, end, pass, mask);
	if (trace.fraction < 1)
	{
		trace.plane.type = 3;
		VectorSet(trace.plane.normal, 0.6f, 0, 0.8f);
	}
	return trace;
}

static void
CheckCorpseFalls(void)
{
	/* The standing hull still reaches the top of the 96-unit platform,
	 * but a dead player's center is already past the lip. */
	for (int steps = 1; steps <= 4; steps *= 2)
	{
		Start();
		Place(522, 384, 120.125f);
		player->health = 0;
		player->deadflag = DEAD_DEAD;
		player->svflags |= SVF_BOT | SVF_DEADMONSTER;
		player->movetype = MOVETYPE_TOSS;
		player->client->respawn_time = level.time + 3;
		deathmatch->value = 1;
		g_frametime = FRAMETIME / steps;
		for (int i = 0; i < steps; ++i) Bot_RunFrame();
		assert(!player->groundentity && player->velocity[2] <= -79 && player->s.origin[2] < 116);
		for (int i = 0; i < 6 * steps; ++i) Bot_RunFrame();
		assert(player->groundentity && player->s.origin[2] >= 24 && player->s.origin[2] < 25);
		Bot_ClientRemoved(player);
		deathmatch->value = 0;
	}
	g_frametime = FRAMETIME;

	/* A crouching player gibs underneath the lower hatch floor. */
	Start();
	Place(-300, 192, 147);
	player->maxs[2] = 4;
	player->health = -60;
	player->deadflag = DEAD_DEAD;
	ThrowClientHead(player, 60);
	assert(player->s.origin[2] + player->maxs[2] < 176);
	VectorSet(player->velocity, 0, 0, 210);
	for (int i = 0; i < 60; ++i) Think(0, 0, 0, 0, 25);
	assert(player->groundentity && player->s.origin[2] >= 4 && player->s.origin[2] < 5);

	/* The player has just reached the wall and the linked bounds still
	 * reflect the previous position. Spawn the limb inside the current
	 * hull, then throw it into the wall and let it fall to the floor. */
	Start();
	Link(player);
	VectorSubtract(player->maxs, player->mins, player->size);
	for (int i = 0; i < 3; ++i) player->absmin[i] -= 1;
	Place(528.125f, 384, 24.125f);
	gibsthisframe = 0;
	ThrowGib(player, "models/objects/gibs/sm_meat/tris.md2", 20, GIB_ORGANIC);
	edict_t *gib = &g_edicts[globals.num_edicts - 1];
	assert(gib->s.origin[0] > 512 && gib->s.origin[2] > 0);
	VectorSet(gib->velocity, -250, 0, 40);
	for (int i = 0; i < 10 && !gib->groundentity; ++i) G_RunEntity(gib);
	assert(gib->groundentity == world && gib->s.origin[0] > 512 && gib->s.origin[2] < 0.1f);

	/* A walkable incline must not push a resting gib up off the ramp. */
	gi.trace = RampImpact;
	gib->groundentity = NULL;
	VectorSet(gib->s.origin, 0, 0, 3);
	G_RunEntity(gib);
	gi.trace = Trace;
	assert(gib->groundentity == world && gib->s.origin[2] < 0.1f);
}

static void
CheckBootLandings(void)
{
	Start();
	deathmatch->value = 1;
	Place(0, 0, 24.125f);
	int health = player->health;

	/* Impact speed squared is proportional to the height of a free fall.
	 * The normal and doubled limits are just under 548 and 775 units/s. */
	player->client->oldvelocity[2] = -547;
	P_FallingDamage(player);
	assert(player->health == health);
	player->client->oldvelocity[2] = -548;
	P_FallingDamage(player);
	assert(player->health == health - 1);

	player->client->loadout.perks = 1 << PERK_STICKY_BOOTS;
	player->client->oldvelocity[2] = -774;
	P_FallingDamage(player);
	assert(player->health == health - 1 && player->s.event == EV_FALLSHORT);
	player->client->oldvelocity[2] = -775;
	P_FallingDamage(player);
	assert(player->health == health - 2);
	deathmatch->value = 0;
}

static void
CheckSoftLandings(void)
{
	Start();
	deathmatch->value = 1;
	int health = player->health;
	surface.flags = SURF_NOFALL;
	Place(0, 0, 24.125f);
	player->client->oldvelocity[2] = -800;
	P_FallingDamage(player);
	assert(player->health == health);

	/* Strike the 96-unit platform, then slide past its edge in one command. */
	Place(522, 384, 130);
	player->groundentity = NULL;
	VectorSet(player->velocity, 240, 0, -800);
	Think(0, 0, 0, 0, 50);
	assert(!player->groundentity && player->velocity[2] > -800);
	surface.flags = 0;
	P_FallingDamage(player);
	assert(player->health == health);

	/* The next landing on the hard floor must still hurt. */
	Place(0, 0, 24.125f);
	player->client->oldvelocity[2] = -800;
	P_FallingDamage(player);
	assert(player->health < health);
	deathmatch->value = 0;
}

static void
CheckWallSteps(void)
{
	Start();
	deathmatch->value = 1;
	gclient_t *client = player->client;
	client->loadout.perks = 1 << PERK_STICKY_BOOTS;
	const int intervals[] = {8, 16, 50, 100};

	for (int i = 0; i < ARRLEN(intervals); ++i)
	{
		int dt = intervals[i];
		/* Run onto and back off a full stair-height rib on either shoulder. */
		for (int sign = -1; sign <= 1; sign += 2)
		{
			Place(883.875f, -80 * sign, 240);
			Think(90 * sign, 400, 400, 0, dt);
			pmove_t replay = {.s = client->ps.pmove, .trace = PMTrace, .pointcontents = Contents};
			usercmd_t cmd = {.forwardmove = 400, .upmove = 400, .msec = dt};
			cmd.angles[YAW] = ANGLE2SHORT(90 * sign);
			for (int ms = dt; ms < 500; ms += dt)
			{
				replay.cmd = cmd;
				Pmove(&replay);
				ClientThink(player, &cmd);
				assert(!memcmp(&replay.s, &client->ps.pmove, sizeof(replay.s)));
				assert(client->ps.pmove.pm_flags & PMF_WALL_RUN);
				assert(sign * player->velocity[1] > 299);
				if (fabsf(player->s.origin[1]) < 20)
					assert(player->s.origin[0] < 866);
			}
			assert(sign * player->s.origin[1] > 65 && player->s.origin[0] > 883);
		}

		/* Climb past a band without losing upward speed or restarting the run. */
		Place(883.875f, -180, 64);
		for (int ms = 0; ms < 500; ms += dt)
		{
			Think(0, 400, 400, 0, dt);
			assert(client->ps.pmove.pm_flags & PMF_WALL_RUN);
			assert(fabsf(player->velocity[2] - (420 - 0.4f * (ms + dt))) < 8);
		}
		assert(player->s.origin[2] > 200 && player->s.origin[0] > 883);

		/* A 24-unit overhang still blocks a climb. */
		Place(883.875f, 180, 64);
		for (int ms = 0; ms < 500; ms += dt)
			Think(0, 400, 400, 0, dt);
		assert(player->s.origin[2] < 108 && player->s.origin[0] > 883);
	}
	deathmatch->value = 0;
}

static void
CheckWallRuns(void)
{
	Start();
	deathmatch->value = 1;
	gclient_t *client = player->client;
	client->loadout.perks = 1 << PERK_STICKY_BOOTS;

	/* Clear the 192-unit ledge from a standing start at a range of frame rates. */
	const int intervals[] = {8, 16, 50, 100};
	for (int i = 0; i < ARRLEN(intervals); ++i)
	{
		Place(47, -145, 24.125f);
		for (int ms = 0; ms < 1400; ms += intervals[i])
			Think(0, 400, 400, 0, intervals[i]);
		assert(player->groundentity && player->s.origin[2] > 215 && player->s.origin[0] > 64);
	}

	/* Cross the gap in both directions, with the wall on either shoulder.
	 * Replay every command from the last server snapshot. */
	for (int sign = -1; sign <= 1; sign += 2)
	{
		Place(-180 * sign, 583, 120.125f);
		Think(0, 0, 0, 0, 25);
		pmove_t replay = {.s = client->ps.pmove, .trace = PMTrace, .pointcontents = Contents};
		usercmd_t cmd = {.forwardmove = 400, .upmove = 400, .msec = 25};
		cmd.angles[YAW] = ANGLE2SHORT(sign > 0 ? 0 : 180);
		for (int i = 0; i < 48; ++i)
		{
			replay.cmd = cmd;
			Pmove(&replay);
			ClientThink(player, &cmd);
			assert(!memcmp(&replay.s, &client->ps.pmove, sizeof(replay.s)));
			if (i == 23)
			{
				assert(replay.s.pm_flags & PMF_WALL_RUN);
				assert(fabsf(player->s.origin[0]) < 1 && player->s.origin[2] > 155);
			}
		}
		assert(player->groundentity && sign * player->s.origin[0] > 160);
		assert(!(replay.s.pm_flags & (PMF_WALL_RUN | PMF_BOOTS_SPENT)));
	}

	/* Start above the platforms so the run has to time out in midair. */
	Place(-200, 583, 240);
	for (int i = 0; i < 24; ++i)
	{
		Think(45, 400, 400, 0, 50);
		assert(client->ps.pmove.pm_flags & PMF_WALL_RUN);
		assert(player->velocity[0] > 299 && fabsf(player->velocity[1]) < 1);
	}
	Think(0, 400, 400, 0, 50);
	assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[2] < -180);

	/* Turn a climb into a strafe, then spring away with sideways momentum. */
	Place(0, 583, 24.125f);
	for (int i = 0; i < 6; ++i)
		Think(90, 400, 400, 0, 50);
	usercmd_t strafe = {.sidemove = 400, .upmove = 400, .msec = 50};
	strafe.angles[YAW] = ANGLE2SHORT(90);
	ClientThink(player, &strafe);
	assert((client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[0] > 299);
	assert(player->velocity[2] > 0 && player->velocity[2] < 150);
	Think(0, 400, 0, 0, 50);
	assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN));
	assert(player->velocity[0] > 299 && player->velocity[1] < -270 && player->velocity[2] >= 350);
	Think(90, 400, 400, 0, 50);
	assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[2] > 300);

	/* Release near the end of a climb to clear a ledge above normal reach.
	 * Keep pressing forward to land on top after the vertical launch. */
	for (int rate = 0; rate < ARRLEN(intervals); ++rate)
	{
		int dt = intervals[rate];
		Place(883, -60, 300);
		for (int ms = 0; ms < 850; ms += dt)
			Think(0, 400, 400, 0, dt);
		assert(client->ps.pmove.pm_flags & PMF_WALL_RUN);
		float x = player->s.origin[0];
		pmove_t replay = {.s = client->ps.pmove, .trace = PMTrace, .pointcontents = Contents};
		replay.cmd = (usercmd_t){.forwardmove = 400, .msec = dt};
		Pmove(&replay);
		Think(0, 400, 0, 0, dt);
		assert(!memcmp(&replay.s, &client->ps.pmove, sizeof(replay.s)));
		assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN));
		assert(player->s.origin[0] == x && player->velocity[0] == 0 &&
			player->velocity[1] == 0 && player->velocity[2] == 360);
		for (int ms = dt; ms < 1100 && !player->groundentity; ms += dt)
			Think(0, 400, 0, 0, dt);
		assert(player->groundentity && player->s.origin[2] >= 536 && player->s.origin[0] > 884);
	}

	/* Release near the top, looking back. Hold again to run up the
	 * opposite face. A second kick can return to the first wall. */
	for (int rate = 0; rate < ARRLEN(intervals); ++rate)
	{
		int dt = intervals[rate];
		Place(0, -457, 24.125f);
		for (int ms = 0; ms < 850; ms += dt)
			Think(90, 400, 400, 0, dt);
		for (int sign = -1; sign <= 1; sign += 2)
		{
			float z = player->s.origin[2];
			pmove_t replay = {.s = client->ps.pmove, .trace = PMTrace, .pointcontents = Contents};
			usercmd_t cmd = {.msec = dt};
			cmd.angles[YAW] = ANGLE2SHORT(sign * 90);
			for (int ms = 0; ms < 700; ms += dt)
			{
				replay.cmd = cmd;
				Pmove(&replay);
				ClientThink(player, &cmd);
				assert(!memcmp(&replay.s, &client->ps.pmove, sizeof(replay.s)));
				if (!ms)
					assert(sign * player->velocity[1] > 270 && player->velocity[2] >= 350);
				if (replay.s.pm_flags & PMF_WALL_RUN)
					break;
				cmd.upmove = cmd.forwardmove = 400;
			}
			assert(replay.s.pm_flags & PMF_WALL_RUN);
			assert(player->velocity[2] >= 375 && player->s.origin[2] > z + 60);
			/* Approach the end of this run before kicking back. */
			if (sign < 0)
				for (int ms = dt; ms < 850; ms += dt)
					Think(-90, 400, 400, 0, dt);
		}
	}

	/* Re-pressing immediately while still in probe range cannot reset the run. */
	Place(0, 583, 160);
	Think(90, 400, 400, 0, 8);
	Think(90, 0, 0, 0, 8);
	assert(player->velocity[1] == 0 && player->velocity[2] > 500);
	Think(90, 400, 400, 0, 8);
	assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[2] > 500);

	/* Losing the wall leaves forward momentum intact. */
	Place(800, 583, 160);
	Think(0, 400, 400, 0, 50);
	Think(0, 400, 400, 0, 50);
	assert(client->ps.pmove.pm_flags & PMF_WALL_RUN);
	Think(0, 400, 400, 0, 50);
	assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[0] == 300);

	/* Ultraspeed applies along the wall. Steering away releases it. */
	client->loadout.ultimate = ULT_ULTRASPEED;
	client->deathmatch_round.ultimate_end = level.framenum + 3;
	Place(0, 583, 160);
	Think(0, 400, 400, 0, 50);
	assert((client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[0] == 450);
	Think(-45, 400, 400, 0, 50);
	assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[1] < 0);
	deathmatch->value = 0;
}

/* Reuse the ladder test world for the multiplayer movement perks. */
static void
CheckMobility(void)
{
	Start();
	gclient_t *client = player->client;
	deathmatch->value = 1;
	client->loadout.perks = (1 << PERK_STICKY_BOOTS) | (1 << PERK_PARACHUTE);

	/* A late sideways kick still gains height. Re-holding Jump before the
	 * apex reserves it for the next wall when both perks are equipped. */
	Place(-200, -457, 180);
	for (int i = 0; i < 21; ++i)
		Think(0, 400, 400, 0, 50);
	assert((client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[2] < -100);
	Think(0, 400, 0, 0, 50);
	assert(player->velocity[2] > 300 && player->velocity[0] == 300);
	for (int i = 0; i < 12; ++i)
		Think(0, 400, 400, 0, 50);
	assert((client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[2] > 80);
	assert(!(client->ps.pmove.pm_flags & PMF_CHUTE_OPEN));

	/* Holding jump against the tall wall can't chain a second run. */
	Place(0, 583, 24.125f);
	float peak = 0;
	for (int i = 0; i < 26; ++i)
	{
		Think(90, 400, 400, 0, 50);
		peak = Q_max(peak, player->s.origin[2]);
	}
	assert(peak > 230 && peak < 236 && player->velocity[2] < -150);
	assert(!(client->ps.pmove.pm_flags & PMF_CHUTE_OPEN));
	Think(0, 0, 0, 0, 50);
	client->oldvelocity[2] = player->velocity[2] = -700;
	Think(0, 0, 400, 0, 50);
	assert(player->velocity[2] == -85 && client->oldvelocity[2] == -85);
	assert((client->ps.pmove.pm_flags & PMF_CHUTE_OPEN) && player->s.modelindex3 == 2);
	Think(0, 0, 400, 0, 50); /* Holding Jump keeps it open. */
	assert(player->velocity[2] == -85 && player->s.modelindex3 == 2);
	Think(0, 0, 0, 0, 50);
	Think(0, 0, 400, 0, 50);
	assert(!(client->ps.pmove.pm_flags & PMF_CHUTE_OPEN) && !player->s.modelindex3);
	Think(0, 0, 400, 0, 50);
	assert(!player->s.modelindex3 && player->velocity[2] < -150);
	Think(0, 0, 0, 0, 50);
	Think(0, 0, 400, 0, 50);
	assert(player->velocity[2] == -85 && player->s.modelindex3 == 2);
	for (int i = 0; i < 48; ++i)
		Think(0, 0, 0, 0, 50);
	assert(!player->s.modelindex3 && player->groundentity);
	assert(!(client->ps.pmove.pm_flags & (PMF_BOOTS_SPENT | PMF_CHUTE_OPEN)));

	client->loadout.ultimate = ULT_ULTRASPEED;
	client->deathmatch_round.ultimate_end = level.framenum + 3;
	Place(-500, 0, 24.125f);
	Think(0, 400, 0, 0, 100);
	assert(player->velocity[0] == 450);
	Think(0, 100, 0, 0, 100);
	Think(0, 100, 0, 0, 100);
	assert(player->velocity[0] == 150);
	Think(0, 400, 0, 0, 100);
	assert(player->velocity[0] == 300);

	/* Use still prefers ladders. Aim at the bare wall to pull up to it. */
	client->loadout.perks = 1 << PERK_GRAPPLING_HOOK;
	DM_LoadoutSpawn(player);
	assert(client->pers.inventory[ITEM_INDEX(FindItem("Grappling Hook"))] == 1);
	/* The same wall is reachable at 1,064 units, but not at 1,564.
	 * A miss must not spend the hook or latch to empty space. */
	short preview[MAX_STATS] = {0};
	Place(-1500, -145, 24.125f);
	assert(!DM_PreviewGrapple(player, vec3_origin, preview));
	Place(-1000, -145, 24.125f);
	assert(DM_PreviewGrapple(player, vec3_origin, preview));
	assert(preview[STAT_GRAPPLE_X] > 63 * 8 && !client->grapple_ready);
	Place(20, -192, 24.125f);
	Grab(0);
	assert(!(client->ps.pmove.pm_flags & PMF_GRAPPLING) && !client->ps.stats[STAT_GRAPPLE_FLIGHT]);

	/* A miss flies all the way out, even after turning. Canceling another
	 * shot mid-flight lets us immediately shoot again. */
	Place(-500, 0, 24.125f);
	int messages = center_messages;
	Think(180, 0, 0, BUTTON_USE, 50);
	assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] && client->ps.stats[STAT_GRAPPLE_X] == -580 * 8);
	for (int i = 0; i < 16; ++i)
		Think(0, 0, 0, 0, 50);
	assert(!client->ps.stats[STAT_GRAPPLE_FLIGHT] && !client->grapple_ready);
	assert(client->ps.stats[STAT_GRAPPLE_X] == -1844 * 8 && center_messages == messages);
	Place(-1000, -145, 24.125f);
	Think(0, 0, 0, BUTTON_USE, 50);
	Think(0, 400, 0, 0, 50);
	assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] && player->s.origin[0] > -1000);
	Think(0, 0, 0, BUTTON_USE, 50);
	assert(!client->ps.stats[STAT_GRAPPLE_FLIGHT] && !client->grapple_ready);
	Place(-100, -145, 24.125f);
	usercmd_t cmd = {.buttons = BUTTON_USE, .msec = 50};
	cmd.angles[PITCH] = ANGLE2SHORT(-35);
	ClientThink(player, &cmd);
	assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] && !(client->ps.pmove.pm_flags & PMF_GRAPPLING));
	assert(!client->grapple_ready && player->s.origin[0] == -100);
	cmd.buttons = 0;
	ClientThink(player, &cmd);
	assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] && !client->grapple_ready);
	ClientThink(player, &cmd);
	assert(!client->ps.stats[STAT_GRAPPLE_FLIGHT] && client->grapple_ready > level.time);
	assert(client->ps.pmove.pm_flags & PMF_GRAPPLING);
	assert(client->ps.stats[STAT_GRAPPLE_X] > 63 * 8 && client->ps.stats[STAT_GRAPPLE_Z] > 140 * 8);

	/* Replay the next command on the client and compare to ClientThink. */
	pmove_t replay = {.s = client->ps.pmove, .trace = PMTrace, .pointcontents = Contents};
	replay.cmd = cmd;
	PM_GrapplePull(&replay, client->ps.stats);
	Pmove(&replay);
	ClientThink(player, &cmd);
	assert(!memcmp(&replay.s, &client->ps.pmove, sizeof(replay.s)));
	for (int i = 0; i < 16; ++i)
		ClientThink(player, &cmd);
	assert(player->s.origin[2] > 130 && player->s.origin[0] > 44 && player->s.origin[0] < 48.1f);
	assert(!(client->ps.pmove.pm_flags & PMF_GRAPPLING));
	Think(0, 0, 0, BUTTON_USE, 50);
	assert(!(client->ps.pmove.pm_flags & PMF_GRAPPLING) && !client->ps.stats[STAT_GRAPPLE_FLIGHT]);
	assert(center_messages == messages + 1); /* cooldown */

	/* Aim at the upper lip via inventory Use and run onto the platform. */
	level.framenum += 50;
	level.time = level.framenum * FRAMETIME;
	Place(-100, -145, 24.125f);
	VectorSet(client->v_angle, -41, 0, 0);
	gitem_t *hook = FindItem("Grappling Hook");
	hook->use(player, hook);
	assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] && !(client->ps.pmove.pm_flags & PMF_GRAPPLING));
	for (int i = 0; i < 22; ++i)
		Think(0, 400, 0, 0, 50);
	assert(player->groundentity && player->s.origin[2] > 215.5f && player->s.origin[0] > 64);
	deathmatch->value = 0;
}

/* The simulated special route has to replay as ordinary player commands. */
static void
ReplayMobility(bot_route_step_t *route, int length, const bot_nav_start_t *end, int flag)
{
	qboolean seen = false;
	for (int i = 0; i < length; i++)
	{
		ClientThink(player, &route[i].cmd);
		seen |= (player->client->ps.pmove.pm_flags & flag) != 0;
		for (int axis = 0; axis < 3; axis++)
			assert(fabsf(player->s.origin[axis] - route[i].end[axis] * 0.125f) <= 0.125f);
	}
	assert(seen && player->groundentity && BotNav_MatchesStart(player, end));
}

static void
CheckTentacles(void)
{
	Start();
	deathmatch->value = 1;
	dm_match_mode = MATCH_ZOMBIES;
	gclient_t *client = player->client;
	client->deathmatch_round.infected = true;
	Place(0, 0, 24.125f);
	/* The Climbing Claw can be cancelled during windup. It cannot
	 * start in midair, even when the player has no other mutations. */
	player->groundentity = NULL;
	Think(0, 0, 0, BUTTON_USE, 25);
	assert(!client->claw_windup && !client->ps.stats[STAT_GRAPPLE_FLIGHT]);
	Think(0, 0, 0, 0, 25);
	Think(0, 0, 0, BUTTON_USE, 25);
	assert(client->claw_windup == 975 && !client->ps.stats[STAT_GRAPPLE_FLIGHT]);
	client->latched_buttons |= BUTTON_ATTACK;
	Weapon_Claws(player);
	assert(!client->deathmatch_round.claw_frame && !(client->latched_buttons & BUTTON_ATTACK));
	Think(0, 0, 0, 0, 25);
	Think(0, 0, 0, BUTTON_USE, 25);
	assert(!client->claw_windup && !client->grapple_ready);
	Place(0, -342, 24.125f); /* A clear line, with no wall behind either target. */
	edict_t *target = tentacle_target = G_Spawn();
	gclient_t survivor = {0};
	target->client = &survivor;
	target->health = 100;
	target->groundentity = world;
	target->solid = SOLID_BBOX;
	VectorSet(target->s.origin, 140, -342, 24);
	VectorSet(target->mins, -16, -16, -24);
	VectorSet(target->maxs, 16, 16, 32);
	Think(0, 0, 0, 0, 25);
	/* Same shots as the paid mutation below. The free claw passes both
	 * targets without tugging, boarding or spending a scenery cooldown. */
	for (int vehicle = 0; vehicle < 2; ++vehicle)
	{
		target->client = vehicle ? NULL : &survivor;
		target->classname = vehicle ? "vehicle_plastic_helicopter" : "player";
		for (int i = 0; i < 20; ++i)
		{
			Think(i ? 90 : 0, 0, 0, i ? 0 : BUTTON_USE, 100);
			assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] <= GRAPPLE_OUTBOUND);
			assert(!(client->ps.pmove.pm_flags & PMF_GRAPPLING) && !client->grapple_ready);
			if (i == 10)
				assert(client->ps.stats[STAT_GRAPPLE_X] == 160 * 8);
		}
		assert(!client->ps.stats[STAT_GRAPPLE_FLIGHT] && !VectorLength(target->velocity));
	}
	target->client = &survivor;
	target->classname = "player";
	client->loadout.mutations = 1u << MUT_TENTACLES;
	for (int i = 0; i < 6; ++i)
		Think(0, 0, 0, i ? 0 : BUTTON_USE, 25);
	assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_SURVIVOR);
	assert(target->velocity[0] < -400 && !(client->ps.pmove.pm_flags & PMF_GRAPPLING));
	/* Even a 100 ms command running straight away from the grabber
	 * should move toward them, with the victim's own hull still active. */
	pmove_t victim = {.trace = PMTrace, .pointcontents = Contents, .s.gravity = 800,
		.cmd = {.forwardmove = 300, .msec = 100}};
	for (int i = 0; i < 3; i++)
	{
		victim.s.origin[i] = target->s.origin[i] * 8;
		victim.s.velocity[i] = target->velocity[i] * 8;
	}
	tentacle_target = NULL;
	Pmove(&victim);
	tentacle_target = target;
	assert(victim.s.origin[0] < 100 * 8 && victim.s.origin[2] > 24 * 8);
	++survivor.life_id;
	Think(0, 0, 0, 0, 25);
	assert(!client->ps.stats[STAT_GRAPPLE_FLIGHT]);
	target->client = NULL;
	target->classname = "vehicle_plastic_helicopter";
	client->grapple_ready = 0;
	for (int i = 0; i < 35; ++i)
		Think(0, 0, 0, i == 0 || i == 15 ? BUTTON_USE : 0, 25);
	assert(level.time > client->grapple_end && (client->ps.pmove.pm_flags & PMF_GRAPPLING));
	assert(client->ps.stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_VEHICLE);
	assert(player->s.origin[0] > 107 && player->s.origin[0] < 109);
	for (int i = 0; i < 20; ++i)
	{
		target->s.origin[0] += 5;
		target->s.origin[2] += 3;
		Think(0, 0, 0, 0, 25);
	}
	assert(player->s.origin[0] > 207 && player->s.origin[2] > 80);
	Think(0, 0, 300, 0, 25);
	assert(!client->ps.stats[STAT_GRAPPLE_FLIGHT] && !(client->ps.pmove.pm_flags & PMF_GRAPPLING));
	assert(player->velocity[2] > 300);
	tentacle_target = NULL;
	dm_match_mode = MATCH_DEATHMATCH;
	deathmatch->value = 0;
}

static void
CheckMonsterGrapple(void)
{
	for (int tentacles = 0; tentacles <= 1; ++tentacles)
	{
		Start();
		deathmatch->value = 1;
		dm_match_mode = MATCH_ZOMBIES;
		gclient_t *cl = player->client;
		cl->deathmatch_round.infected = true;
		cl->loadout.mutations = tentacles ? 1u << MUT_TENTACLES : 0;
		cl->loadout.zombie_ultimate = ZULT_MONSTROSITY;
		cl->deathmatch_round.ultimate_charge = DM_CHARGE_FULL;
		Place(0, 0, 24.125f);
		Think(0, 0, 0, 0, 25);
		assert(player->groundentity && Z_CanGrapple(player));
		if (tentacles)
		{
			cl->ps.stats[STAT_GRAPPLE_FLIGHT] = GRAPPLE_VEHICLE;
			cl->ps.pmove.pm_flags |= PMF_GRAPPLING;
		}
		DM_UseUltimate(player);
		assert(Z_Active(player, ZULT_MONSTROSITY) && !Z_CanGrapple(player));
		assert(!cl->ps.stats[STAT_GRAPPLE_FLIGHT] && !(cl->ps.pmove.pm_flags & PMF_GRAPPLING));
		DM_UseGrapple(player, NULL);
		assert(!cl->claw_windup && !cl->ps.stats[STAT_GRAPPLE_FLIGHT]);
		Think(0, 0, 0, BUTTON_USE, 25);
		assert(!cl->claw_windup && !cl->ps.stats[STAT_GRAPPLE_FLIGHT] && !cl->grapple_ready);
		assert(!(cl->ps.pmove.pm_flags & PMF_GRAPPLING));
		level.framenum = cl->deathmatch_round.ultimate_end;
		DM_LoadoutFrame(player);
		assert(Z_CanGrapple(player));
		Think(0, 0, 0, 0, 25);
		Think(0, 0, 0, BUTTON_USE, 25);
		if (tentacles)
			assert(cl->ps.stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_OUTBOUND);
		else
			assert(cl->claw_windup == 975);
		dm_match_mode = MATCH_DEATHMATCH;
		deathmatch->value = 0;
	}
	puts("Monstrosity releases and blocks grapples until expiration");
}

static float
JumpHeight(int msec)
{
	Place(0, 0, 24.125f);
	float peak = player->s.origin[2];
	for (int ms = 0; ms < 2000; ms += msec)
	{
		Think(0, 0, ms ? 0 : 300, 0, msec);
		assert(player->client->leaping == (Z_HasMutation(player, MUT_LEAP) && !player->groundentity));
		peak = Q_max(peak, player->s.origin[2]);
		if (player->groundentity) break;
	}
	assert(player->groundentity);
	return peak - 24.125f;
}

static void
CheckZombieClimb(void)
{
	Start();
	deathmatch->value = 1;
	dm_match_mode = MATCH_ZOMBIES;
	gclient_t *client = player->client;
	client->deathmatch_round.infected = true;
	const int intervals[] = {8, 25, 50, 100};
	for (int i = 0; i < ARRLEN(intervals); ++i)
	{
		client->deathmatch_round.infected = false;
		float base = JumpHeight(intervals[i]);
		client->deathmatch_round.infected = true;
		client->loadout.mutations = 0;
		assert(fabsf(JumpHeight(intervals[i]) / base - 1.5f) < .08f);
		pp_rules.mode_values[MR_ZOMBIE_JUMP] = 225;
		assert(fabsf(JumpHeight(intervals[i]) / base - 2.25f) < .12f);
		pp_rules.mode_values[MR_ZOMBIE_JUMP] = 150;
		client->loadout.mutations = 1 << MUT_LEAP;
		assert(fabsf(JumpHeight(intervals[i]) / base - 3) < .14f);
		Place(-923, 400, 24.125f);
		for (int m = 0; m < 2000; m += intervals[i])
			Think(180, 400, 400, 0, intervals[i]);
		assert(player->groundentity && player->s.origin[2] < 25);
		client->loadout.mutations = 1 << MUT_CLAWED_FEET;
		Place(-923, 400, 24.125f);
		Think(180, 0, 0, 0, intervals[i]);
		pmove_t replay = {.s = client->ps.pmove, .zombie = true, .trace = PMTrace, .pointcontents = Contents};
		usercmd_t cmd = {.forwardmove = 400, .upmove = 400, .msec = intervals[i]};
		cmd.angles[YAW] = ANGLE2SHORT(180);
		for (int ms = 0; ms < 4500; ms += intervals[i])
		{
			replay.cmd = cmd;
			Pmove(&replay);
			ClientThink(player, &cmd);
			assert(!memcmp(&replay.s, &client->ps.pmove, sizeof(replay.s)));
			if (player->groundentity)
				break;
		}
		assert(player->groundentity && player->s.origin[2] >= 1304);
	}
	Place(-400, -583.875f, 180);
	for (int i = 0; i < 80; ++i)
		Think(0, 400, 400, 0, 25);
	assert((client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->s.origin[2] >= 180);

	client->loadout.mutations = 0;
	client->deathmatch_round.ultimate_end = level.framenum + 500;
	client->deathmatch_round.zombie_active = client->loadout.zombie_ultimate = ZULT_RAGE;
	Place(0, 0, 24.125f);
	Think(0, 400, 0, 0, 100);
	assert(player->velocity[0] == 525);
	pp_rules.mode_values[MR_ZOMBIE_SPEED] = 150;
	Place(0, 0, 24.125f);
	Think(0, 400, 0, 0, 100);
	assert(player->velocity[0] == 600);
	pp_rules.mode_values[MR_ZOMBIE_SPEED] = 125;
	Place(0, 0, 24.125f);
	int health = player->health;
	player->client->oldvelocity[2] = -1000;
	P_FallingDamage(player);
	assert(player->health == health);
	pp_rules.mode_values[MR_ZOMBIE_FALL_DAMAGE] = 50;
	P_FallingDamage(player);
	assert(player->health == health - 18);
	pp_rules.mode_values[MR_ZOMBIE_FALL_DAMAGE] = 0;
	client->deathmatch_round.zombie_active = client->loadout.zombie_ultimate = ZULT_MONSTROSITY;
	Place(-600, 0, 24.125f);
	Think(0, 300, 300, 0, 25);
	assert(player->velocity[0] > 650 && player->velocity[2] > 415);
	assert(player->maxs[0] == 24 && player->maxs[2] == 48 && player->viewheight == 30);
	client->deathmatch_round.zombie_active = client->loadout.zombie_ultimate = ZULT_WINGS;
	Place(0, 65, 24.125f);
	for (int i = 0; i < 20; ++i) Think(0, 0, 300, 0, 25);
	assert(player->maxs[0] == 16 && player->maxs[2] == 32);
	assert(player->s.origin[2] > 250);
	for (int i = 0; i < 70; ++i) Think(0, 300, 0, 0, 25);
	assert(player->s.origin[0] > 880 && player->s.origin[0] <= 884);
	assert(player->s.origin[2] > 250);
	client->deathmatch_round.ultimate_end = 0;
	Think(0, 0, 0, 0, 25);
	assert(player->velocity[2] < 0);
	client->loadout.mutations = 1 << MUT_CLAWED_FEET;

	/* Release still leaps, and sustained climbing cannot bypass a ceiling. */
	Place(-923, 400, 24.125f);
	for (int i = 0; i < 60; ++i)
		Think(180, 400, 400, 0, 25);
	Think(180, 400, 0, 0, 25);
	assert(!(client->ps.pmove.pm_flags & PMF_WALL_RUN) && player->velocity[2] > 420);
	Place(883.875f, 180, 24.125f);
	for (int i = 0; i < 60; ++i)
		Think(0, 400, 400, 0, 25);
	assert(player->s.origin[2] < 108);

	/* A human's purchased boots still run out of lift on this wall. */
	client->deathmatch_round.infected = false;
	client->loadout.perks = 1 << PERK_STICKY_BOOTS;
	Place(-923, 400, 24.125f);
	for (int i = 0; i < 80; ++i)
		Think(180, 400, 400, 0, 25);
	assert(player->groundentity && player->s.origin[2] < 25);
	dm_match_mode = MATCH_DEATHMATCH;
	deathmatch->value = 0;
}

static void
CheckBotMobility(void)
{
	vec3_t low = {200, 380, 120.125f}, high = {200, -145, 216.125f};
	bot_route_step_t route[BOT_ROUTE_LIMIT];
	bot_nav_start_t end;
	int budget = 144, length;

	Start();
	deathmatch->value = 1;
	player->svflags |= SVF_BOT;
	gclient_t *client = player->client;
	Place(0, 380, 24.125f);
	assert(!BotNav_Climb(player, low, &budget, route, &end) && budget == 144);
	client->loadout.perks = (1 << PERK_STICKY_BOOTS) | (1 << PERK_GRAPPLING_HOOK);
	DM_LoadoutSpawn(player);
	length = BotNav_Climb(player, low, &budget, route, &end);
	assert(length > 0 && length <= BOT_CLIMB_STEPS && budget == 144 - length);
	ReplayMobility(route, length, &end, PMF_WALL_RUN);
	assert(player->s.origin[2] > 119 && !client->grapple_ready);

	/* The taller platform used to require the hook. Save it for later. */
	Place(-100, -145, 24.125f);
	budget = 144;
	length = BotNav_Climb(player, high, &budget, route, &end);
	assert(length > 0 && !(route[0].cmd.buttons & BUTTON_USE));
	ReplayMobility(route, length, &end, PMF_WALL_RUN);
	assert(player->s.origin[2] > 215 && !client->grapple_ready);

	/* A ladder would take this Use, so don't commit to a hook route. */
	client->loadout.perks = 1 << PERK_GRAPPLING_HOOK;
	Place(20, -192, 24.125f);
	vec3_t ladder = {200, -192, 216.125f};
	assert(!BotNav_Climb(player, ladder, &budget, route, &end));
	Place(-100, -145, 24.125f);
	budget = 12;
	assert(!BotNav_Climb(player, high, &budget, route, &end));
	assert(!budget && !client->grapple_ready && !client->ps.stats[STAT_GRAPPLE_X]);
	budget = 144;
	length = BotNav_Climb(player, high, &budget, route, &end);
	assert(length > 0 && length <= BOT_CLIMB_STEPS && budget == 144 - length);
	assert((route[0].cmd.buttons & BUTTON_USE) && !client->grapple_ready);
	ReplayMobility(route, length, &end, PMF_GRAPPLING);
	assert(player->s.origin[2] > 215 && client->grapple_ready > level.time);
	Place(-100, -145, 24.125f);
	assert(!BotNav_Climb(player, high, &budget, route, &end));

	/* An activation just before planning and an expiration just before
	 * replanning must both override the previous command's speed flag. */
	vec3_t across = {0, 0, 24.125f};
	VectorClear(client->v_angle);
	client->loadout.ultimate = ULT_ULTRASPEED;
	for (int active = 1; active >= 0; --active)
	{
		Place(-500, 0, 24.125f);
		if (!active)
			client->ps.pmove.pm_flags |= PMF_ULTRASPEED;
		client->deathmatch_round.ultimate_end = level.framenum + active * 300;
		budget = 144;
		length = BotNav_Approach(player, across, &budget, route, &end);
		assert(length == BOT_APPROACH_STEPS);
		ReplayMobility(route, length, &end, active ? PMF_ULTRASPEED : PMF_ON_GROUND);
		assert(player->velocity[0] == (active ? 360 : 240));
	}

	/* Infected route predictions must agree with the faster server movement. */
	dm_match_mode = MATCH_ZOMBIES;
	client->deathmatch_round.infected = true;
	client->grapple_ready = 0;
	Place(-500, 0, 24.125f);
	budget = 144;
	length = BotNav_Approach(player, across, &budget, route, &end);
	assert(length == BOT_APPROACH_STEPS);
	ReplayMobility(route, length, &end, PMF_ON_GROUND);
	assert(player->velocity[0] == 300);
	Place(-500, 0, 24.125f);
	Think(0, 400, 0, 0, 100);
	assert(player->velocity[0] == 375);

	/* Infected bots can plan both a local climb and a multi-step pursuit. */
	vec3_t wall = {980, -60, 536.125f};
	Place(840, -60, 24.125f);
	budget = BOT_CLIMB_STEPS;
	length = BotNav_Climb(player, wall, &budget, route, &end);
	assert(length > 0 && (route[0].cmd.buttons & BUTTON_USE));
	assert(!client->claw_windup && !client->grapple_ready);
	ReplayMobility(route, length, &end, PMF_GRAPPLING);
	assert(player->s.origin[2] >= 536 && client->grapple_ready == level.time + 10);
	Place(840, -60, 24.125f);
	Think(0, 0, 0, BUTTON_USE, 25);
	assert(!client->claw_windup && !client->ps.stats[STAT_GRAPPLE_FLIGHT]);
	Place(840, -60, 24.125f);
	budget = 144;
	client->loadout.mutations = 1 << MUT_CLAWED_FEET;
	length = BotNav_Climb(player, wall, &budget, route, &end);
	assert(length > 0);
	ReplayMobility(route, length, &end, PMF_WALL_RUN);
	assert(player->s.origin[2] >= 536);
	Place(-900, 400, 24.125f);
	bot_nav_goal_t perch = {.origin = {-970, 400, 1304.125f}, .kind = BOT_NAV_PURSUIT, .radius = 28};
	qboolean partial;
	BotNav_Begin(player, &perch, false, NULL);
	length = BotNav_Search(player, 256, BotNav_TimeUS() + 1000000, 0, 0, route, &partial, &end, NULL);
	BotNav_Stop(player);
	assert(length > 0 && !partial);
	ReplayMobility(route, length, &end, PMF_WALL_RUN);
	assert(player->s.origin[2] >= 1304);
	client->deathmatch_round.infected = false;
	dm_match_mode = MATCH_DEATHMATCH;

	/* A planned long drop and an unexpected fall both open the chute. */
	client->loadout.perks = 1 << PERK_PARACHUTE;
	Place(-500, 0, 128);
	player->groundentity = NULL;
	player->velocity[2] = -460;
	bot_nav_goal_t drop = {.origin = {-500, 0, 24.125f}, .kind = BOT_NAV_PURSUIT};
	BotNav_Begin(player, &drop, false, NULL);
	length = BotNav_Search(player, 4096, BotNav_TimeUS() + 1000000, 0, 0, route, &partial, &end, NULL);
	BotNav_Stop(player);
	assert(length > 0 && !partial && route[0].cmd.upmove > 0);
	ReplayMobility(route, length, &end, PMF_CHUTE_OPEN);
	Place(-500, 0, 160);
	player->groundentity = NULL;
	player->velocity[2] = -500;
	Bot_RunFrame();
	assert(client->ps.pmove.pm_flags & PMF_CHUTE_OPEN);
	Bot_ClientRemoved(player);
	deathmatch->value = 0;
}

static void
CheckBotClimbDecision(void)
{
	Start();
	deathmatch->value = 1;
	player->svflags |= SVF_BOT;
	Place(-100, -145, 24.125f);
	player->client->loadout.perks = 1 << PERK_GRAPPLING_HOOK;
	DM_LoadoutSpawn(player);
	/* An empty verification pass temporarily suspends the perk. */
	Bot_ServerCommand("bot_verify");
	assert(!DM_HasPerk(player, PERK_GRAPPLING_HOOK));
	Bot_RunFrame();
	assert(DM_HasPerk(player, PERK_GRAPPLING_HOOK));

	/* Give the same bot a destination that requires gaining height. */
	edict_t *perch = G_Spawn();
	perch->classname = "info_bot_vantage";
	VectorSet(perch->s.origin, 200, -145, 216.125f);
	Bot_ServerCommand("bot_vantage");
	Bot_RunFrame();
	assert(player->client->ps.stats[STAT_GRAPPLE_FLIGHT]);
	for (int i = 0; i < 30 && (player->client->ps.stats[STAT_GRAPPLE_FLIGHT] ||
		!player->groundentity || (player->client->ps.pmove.pm_flags & PMF_GRAPPLING)); i++)
	{
		level.time = ++level.framenum * FRAMETIME;
		Bot_RunFrame();
	}
	assert(player->groundentity && player->s.origin[2] > 215);
	Bot_ClientRemoved(player);
	deathmatch->value = 0;
}

static void
CheckBotVerticalRoutes(void)
{
	Start();
	deathmatch->value = 1;
	dm_match_mode = MATCH_ZOMBIES;
	player->svflags |= SVF_BOT;
	player->client->deathmatch_round.infected = true;
	DM_ZombieSpawn(player);
	player->client->loadout.mutations = 1 << MUT_TENTACLES;
	Place(-140, 800, 24.125f);
	vec3_t shelf = {240, 800, 328.125f};
	bot_route_step_t route[BOT_ROUTE_LIMIT];
	bot_nav_start_t end;
	int budget = 144;
	int length = BotNav_Climb(player, shelf, &budget, route, &end);
	assert(length > 0 && (route[0].cmd.buttons & BUTTON_USE));
	ReplayMobility(route, length, &end, PMF_GRAPPLING);
	assert(player->s.origin[2] >= 328 && player->client->grapple_ready > level.time);
	Place(-140, 800, 24.125f);
	assert(!BotNav_Climb(player, shelf, &budget, route, &end));

	/* The windup lets a running zombie coast closer to the shelf.
	 * Its cast and landing still have to match the simulated commands. */
	player->client->loadout.mutations = 0;
	player->client->grapple_ready = 0;
	player->velocity[0] = 300;
	budget = BOT_CLIMB_STEPS;
	length = BotNav_Climb(player, shelf, &budget, route, &end);
	assert(length && (route[0].cmd.buttons & BUTTON_USE));
	ReplayMobility(route, length, &end, PMF_GRAPPLING);
	assert(player->s.origin[2] >= 328);

	/* Replay a detour onto a pad behind the bot, using the actual touch
	 * callback. The high shelf cannot be reached by an ordinary jump. */
	Place(-140, 800, 24.125f);
	player->client->deathmatch_round.infected = false;
	dm_match_mode = MATCH_DEATHMATCH;
	jump_pad = G_Spawn();
	jump_pad->classname = "trigger_push";
	jump_pad->solid = SOLID_TRIGGER;
	jump_pad->touch = trigger_push_touch;
	jump_pad->speed = 85;
	jump_pad->movedir[2] = 1;
	VectorSet(jump_pad->absmin, -240, 740, 0);
	VectorSet(jump_pad->absmax, -180, 860, 32);
	BotNav_AddPad(jump_pad);
	bot_nav_goal_t goal = {.origin = {210, 800, 328.125f}, .kind = BOT_NAV_PURSUIT, .radius = 64};
	qboolean partial;
	BotNav_Begin(player, &goal, false, NULL);
	length = BotNav_Search(player, 1024, BotNav_TimeUS() + 2000000, 0, 0, route, &partial, &end, NULL);
	BotNav_Stop(player);
	assert(length > 0 && !partial);
	ReplayMobility(route, length, &end, PMF_ON_GROUND);
	assert(player->s.origin[2] >= 328 && player->fly_sound_debounce_time > 0);
	jump_pad = NULL;
	BotNav_Reset();
	deathmatch->value = 0;
}

int
main(void)
{
	game_import_t imports = {
		.bprintf = Broadcast, .dprintf = Print, .centerprintf = Center, .sound = Sound, .argc = ArgCount, .argv = Arg,
		.configstring = Config, .modelindex = Index, .setmodel = SetModel, .soundindex = Index, .imageindex = Index,
		.WriteByte = WriteInt, .WriteShort = WriteInt, .WriteString = WriteString,
		.WritePosition = WriteVector, .WriteDir = WriteVector,
		.unicast = Unicast, .multicast = Multicast, .linkentity = Link, .unlinkentity = Unlink,
		.trace = Trace, .pointcontents = Contents, .BoxEdicts = BoxEdicts, .Pmove = Pmove,
		.cvar = Cvar, .AddCommandString = QueueCommand, .TagMalloc = TagMalloc, .TagFree = free
	};
	GetGameAPI(&imports);
	maxclients = Cvar("maxclients", "1", 0);
	deathmatch = Cvar("deathmatch", "0", 0);
	coop = Cvar("coop", "0", 0);
	dmflags = Cvar("dmflags", "0", 0);
	skill = Cvar("skill", "1", 0);
	sv_gravity = Cvar("sv_gravity", "800", 0);
	sv_maxvelocity = Cvar("sv_maxvelocity", "2000", 0);
	g_jump_volume = Cvar("g_jump_volume", "0.15", 0);
	g_jump_interval = Cvar("g_jump_interval", "1.5", 0);
	game.maxentities = 64;
	game.maxclients = 1;
	game.clients = calloc(game.maxclients, sizeof(*game.clients));
	g_edicts = calloc(game.maxentities, sizeof(*g_edicts));
	InitItems();
	Coop_RescueInit();
	CheckFacingEncoding();
	CheckSolidLadder();
	CheckLadderVolume();
	CheckNothingToGrab();
	CheckReleases();
	CheckBotLadderRoute();
	CheckBotInterruptedClimb();
	CheckCorpseFalls();
	CheckBootLandings();
	CheckSoftLandings();
	CheckWallSteps();
	CheckWallRuns();
	CheckMobility();
	CheckTentacles();
	CheckMonsterGrapple();
	CheckZombieClimb();
	CheckBotMobility();
	CheckBotClimbDecision();
	CheckBotVerticalRoutes();
	puts("Ladder grab, climb, turn limit, top, bottom, jump, let go, step-off and release passed");
	puts("Bot ladder route replay and interrupted climb passed");
	puts("Corpse ledge falls at 10/20/40 Hz, low-ceiling heads and wall and ramp gib contacts passed");
	puts("Sticky Boots fall damage thresholds and wall steps passed");
	puts("Wall run, parachute, Ultraspeed and grappling hook prediction passed");
	puts("Zombie wall climbing, prediction and bot pursuit passed");
	puts("Bot wall climb, hook, Ultraspeed route replay and parachute landings passed");
	puts("Infected grapple to a floating shelf and jump pad detour replay passed");
	free(game.clients);
	free(g_edicts);
	return 0;
}
