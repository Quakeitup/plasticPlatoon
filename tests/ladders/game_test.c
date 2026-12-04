/* Ladders: Use grabs and lets go, Pmove climbs, the ends let go by themselves.
 * The world is a few boxes traced like Quake II brushes. */
#include "../../src/game/header/local.h"
#include <assert.h>

extern void Pmove(pmove_t *pm);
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
};

static cvar_t vars[128];
static int var_count;
static edict_t *player;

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
static void Broadcast(int priority, const char *format, ...) {}
static void Link(edict_t *ent)
{
	VectorAdd(ent->s.origin, ent->mins, ent->absmin);
	VectorAdd(ent->s.origin, ent->maxs, ent->absmax);
}
static void Unlink(edict_t *ent) {}
static int Index(char *name) { return name != NULL; }
static void Config(int index, char *value) {}
static void WriteInt(int value) {}
static void WriteString(char *value) {}
static void WriteVector(vec3_t value) {}
static void Multicast(vec3_t origin, multicast_t type) {}
static void Unicast(edict_t *ent, qboolean reliable) {}
static void Sound(edict_t *ent, int channel, int index, float volume, float attenuation, float offset) {}
static char *Arg(int index) { return ""; }
static void QueueCommand(char *text) {}
static int BoxEdicts(vec3_t mins, vec3_t maxs, edict_t **list, int count, int type) { return 0; }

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
	static csurface_t surface; /* the engine never returns a null surface */
	vec3_t zero = {0, 0, 0};
	trace_t trace = {.fraction = 1, .surface = &surface};

	for (size_t i = 0; i < ARRLEN(boxes); ++i)
		if (boxes[i].contents & mask)
			Clip(&boxes[i], start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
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

int
main(void)
{
	game_import_t imports = {
		.bprintf = Broadcast, .dprintf = Print, .sound = Sound, .argv = Arg,
		.configstring = Config, .modelindex = Index, .soundindex = Index, .imageindex = Index,
		.WriteByte = WriteInt, .WriteShort = WriteInt, .WriteString = WriteString,
		.WritePosition = WriteVector, .WriteDir = WriteVector,
		.unicast = Unicast, .multicast = Multicast, .linkentity = Link, .unlinkentity = Unlink,
		.trace = Trace, .pointcontents = Contents, .BoxEdicts = BoxEdicts, .Pmove = Pmove,
		.cvar = Cvar, .AddCommandString = QueueCommand
	};
	GetGameAPI(&imports);
	maxclients = Cvar("maxclients", "1", 0);
	deathmatch = Cvar("deathmatch", "0", 0);
	coop = Cvar("coop", "0", 0);
	dmflags = Cvar("dmflags", "0", 0);
	skill = Cvar("skill", "1", 0);
	sv_gravity = Cvar("sv_gravity", "800", 0);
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
	puts("Ladder grab, climb, turn limit, top, bottom, jump, let go, step-off and release passed");
	free(game.clients);
	free(g_edicts);
	return 0;
}
