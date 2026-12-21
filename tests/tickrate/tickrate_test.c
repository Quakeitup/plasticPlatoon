/* Server frame rate: at sv_fps 10, 20 and 40 a weapon fires as often, and a
 * rocket and a grenade fly the same path. The game keeps
 * its 100 ms steps; only the frames in between are new. */
#include "../../src/game/header/local.h"
#include "../../src/game/header/bot_nav.h"
#include <assert.h>

extern void Pmove(pmove_t *pm);
extern game_export_t *GetGameAPI(game_import_t *import);
extern void body_die(edict_t *self, edict_t *inflictor, edict_t *attacker,
		int damage, vec3_t point);

void Com_DPrintf(const char *format, ...) {}

typedef struct
{
	vec3_t mins, maxs;
	int contents;
} box_t;

static const box_t boxes[] = {
	{{-8192, -8192, -64}, {8192, 8192, 0}, CONTENTS_SOLID}, /* ground */
};

static int frame_msec = 100;
static int GetFrameMsec(void) { return frame_msec; }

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
	ent->linkcount++;
	if (ent->solid == SOLID_BSP)
		ent->s.solid = 31;
	ent->area.prev = &ent->area; /* SV_Push only moves linked entities */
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
static int sound_count, last_sound;
static edict_t *sound_source;
static vec3_t sound_origin;
static int
SoundIndex(char *name)
{
	static const char *sounds[] = {"toyroom/bounce.wav", "toyroom/drum.wav", "toyroom/munch.wav",
		"toyroom/train_drone.wav", "toyroom/train_whistle1.wav", "toyroom/train_whistle2.wav",
		"toyroom/train_whistle3.wav"};
	for (int i = 0; name && i < ARRLEN(sounds); ++i)
		if (!strcmp(name, sounds[i]))
			return i + 2;
	return Index(name);
}
static void Sound(edict_t *ent, int channel, int index, float volume, float attenuation, float offset)
{
	++sound_count;
	last_sound = index;
	sound_source = ent;
}
static void PositionedSound(vec3_t origin, edict_t *ent, int channel, int index,
		float volume, float attenuation, float offset)
{
	if (origin)
		VectorCopy(origin, sound_origin);
	Sound(ent, channel, index, volume, attenuation, offset);
}
static char *Arg(int index) { return ""; }
static void QueueCommand(char *text) {}
static int BoxEdicts(vec3_t mins, vec3_t maxs, edict_t **list, int count, int type) { return 0; }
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

static edict_t *crusher; /* a solid mover the traces see, or NULL */
static edict_t *pedestrian;
static const box_t *wall;

static trace_t
Trace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end, edict_t *pass, int mask)
{
	static csurface_t surface; /* the engine never returns a null surface */
	vec3_t zero = {0, 0, 0};
	trace_t trace = {.fraction = 1, .surface = &surface};

	for (size_t i = 0; i < ARRLEN(boxes); ++i)
		if (boxes[i].contents & mask)
			Clip(&boxes[i], start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
	if (wall && (wall->contents & mask))
		Clip(wall, start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
	if (pedestrian && pedestrian != pass && (mask & CONTENTS_MONSTER) &&
		!(pedestrian->svflags & SVF_DEADMONSTER) && pedestrian->solid == SOLID_BBOX)
	{
		box_t box = {{0}, {0}, CONTENTS_MONSTER};
		VectorCopy(pedestrian->absmin, box.mins);
		VectorCopy(pedestrian->absmax, box.maxs);
		float old_fraction = trace.fraction;
		Clip(&box, start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
		if (trace.fraction < old_fraction)
			trace.ent = pedestrian;
	}
	if (crusher && crusher->inuse && pass != crusher && (mask & CONTENTS_SOLID))
	{
		box_t box = {{0}, {0}, CONTENTS_SOLID};

		VectorCopy(crusher->absmin, box.mins);
		VectorCopy(crusher->absmax, box.maxs);
		float old_fraction = trace.fraction;
		if (G_IsRailcar(crusher) && !strcmp(crusher->model, "*2"))
		{
			/* Raised cab on the rear half of the locomotive deck. */
			box_t cab = box;
			cab.maxs[0] = crusher->s.origin[0];
			box.maxs[2] = crusher->s.origin[2] + 14;
			Clip(&cab, start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
		}
		Clip(&box, start, mins ? mins : zero, maxs ? maxs : zero, end, &trace);
		if (trace.fraction < old_fraction)
			trace.ent = crusher;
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


static game_export_t *ge;
static edict_t *player;

static void
Start(void)
{
	memset(&level, 0, sizeof(level));
	memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
	memset(game.clients, 0, game.maxclients * sizeof(*game.clients));
	globals.num_edicts = game.maxclients + 1;
	strcpy(level.mapname, "pp_tickrate_test");
	world->inuse = true;
	world->classname = "worldspawn";
	world->solid = SOLID_BSP;
	InitBodyQue();
	edict_t *start = G_Spawn();
	start->classname = "info_player_start";
	VectorSet(start->s.origin, 0, 0, 24.125f);
	player = &g_edicts[1];
	G_InitEdict(player);
	player->client = &game.clients[0];
	InitClientPersistant(player->client);
	InitClientResp(player->client);
	PutClientInServer(player);
	player->client->ps.pmove.pm_flags &= ~PMF_NO_PREDICTION;
}

/* One server frame: the client's command for it, then the frame. */
static void
Frame(float pitch, int buttons)
{
	usercmd_t cmd = {.buttons = buttons, .msec = frame_msec};

	cmd.angles[PITCH] = ANGLE2SHORT(pitch) - player->client->ps.pmove.delta_angles[PITCH];
	cmd.angles[YAW] = -player->client->ps.pmove.delta_angles[YAW];
	ClientThink(player, &cmd);
	ge->RunFrame();
}

static void
Frames(float seconds, float pitch, int buttons)
{
	int n = (int)(seconds * 1000 / frame_msec + 0.5f);

	for (int i = 0; i < n; i++)
	{
		Frame(pitch, buttons);
	}
}

static gitem_t *
Equip(const char *classname)
{
	gitem_t *weapon = FindItemByClassname((char *)classname);
	gitem_t *ammo;

	assert(weapon);
	Start();
	player->client->pers.inventory[ITEM_INDEX(weapon)] = 1;
	if (weapon->ammo && (ammo = FindItem(weapon->ammo)))
	{
		player->client->pers.max_bullets = player->client->pers.max_shells =
			player->client->pers.max_rockets = player->client->pers.max_grenades =
			player->client->pers.max_cells = player->client->pers.max_slugs = 999;
		player->client->pers.inventory[ITEM_INDEX(ammo)] = 900;
	}
	player->client->newweapon = weapon;
	Frames(2.0f, 0, 0); /* lower the old one, raise this one */
	assert(player->client->pers.weapon == weapon);
	return weapon;
}

static int
Ammo(const gitem_t *weapon)
{
	return weapon->ammo ? player->client->pers.inventory[ITEM_INDEX(FindItem(weapon->ammo))] : 0;
}

/* Compare equal amounts of firing progress at normal and boosted speed. */
static int
RoundsFired(const char *classname, float seconds, qboolean boosted)
{
	gitem_t *weapon = Equip(classname);
	int before = Ammo(weapon);

	if (boosted)
	{
		player->client->loadout.ultimate = ULT_ULTRASPEED;
		player->client->deathmatch_round.ultimate_charge = DM_CHARGE_FULL;
		DM_UseUltimate(player);
		assert(DM_UltimateActive(player, ULT_ULTRASPEED));
	}
	Frames(seconds, 0, BUTTON_ATTACK);
	return before - Ammo(weapon);
}

static void
CheckSubframePress(void)
{
	frame_msec = 25;
	Equip("weapon_shotgun");
	while (!g_step_frame)
		Frame(0, 0);
	assert(player->client->ps.stats[STAT_WEAPON_READY]);
	Frame(0, BUTTON_ATTACK);
	assert(!g_step_frame && player->client->weaponstate == WEAPON_FIRING);
	assert(!player->client->ps.stats[STAT_WEAPON_READY]);
	Frames(2.0f, 0, 0);
	assert(player->client->ps.stats[STAT_WEAPON_READY]);
	frame_msec = 100;
}

static edict_t *
Find(const char *classname)
{
	for (int i = 1; i < globals.num_edicts; i++)
	{
		if (g_edicts[i].inuse && g_edicts[i].classname &&
			!strcmp(g_edicts[i].classname, classname))
		{
			return &g_edicts[i];
		}
	}

	return NULL;
}

/* Where a projectile is `seconds` after it appeared, relative to where it
 * appeared, and where the 10 Hz arc puts it from its launch velocity (the
 * launcher's random spread makes each shot a little different). */
static void
Flight(const char *weapon, const char *projectile, float seconds, vec3_t moved,
	vec3_t arc)
{
	edict_t *shot = NULL;
	vec3_t from, launch;
	float g;

	Equip(weapon);
	for (int i = 0; i < 40 && !shot; i++)
	{
		Frame(-30, BUTTON_ATTACK);
		shot = Find(projectile);
	}
	assert(shot);
	/* it appeared in that frame's command and has moved one frame since */
	VectorCopy(shot->s.old_origin, from);
	g = shot->movetype == MOVETYPE_FLYMISSILE ? 0 : shot->gravity * sv_gravity->value;
	VectorCopy(shot->velocity, launch);
	launch[2] += g * g_frametime;
	VectorScale(launch, seconds, arc);
	arc[2] -= g * seconds * (seconds + FRAMETIME) * 0.5f;
	Frames(seconds - frame_msec * 0.001f, -30, 0);
	assert(shot->inuse && !strcmp(shot->classname, projectile));
	VectorSubtract(shot->s.origin, from, moved);
}

static void
CheckWeaponCadence(void)
{
	static const char *weapons[] = {
		"weapon_blaster", "weapon_machinegun", "weapon_smg", "weapon_chaingun",
		"weapon_shotgun", "weapon_supershotgun", "weapon_railgun",
		"weapon_rocketlauncher", "weapon_grenadelauncher", "weapon_hyperblaster",
		"weapon_thunderhead", "weapon_bfg",
	};

	for (size_t w = 0; w < ARRLEN(weapons); w++)
	{
		int rounds[3];
		static const int rates[] = {100, 50, 25};

		for (int r = 0; r < 3; r++)
		{
			frame_msec = rates[r];
			rounds[r] = RoundsFired(weapons[w], 3, false);
			int boosted = RoundsFired(weapons[w], 2, true);
			assert(boosted == rounds[r]);
			/* Three seconds also fit three shots at the old 1.2 s cadence. */
			if (!strcmp(weapons[w], "weapon_grenadelauncher"))
				assert(RoundsFired(weapons[w], 6, false) == 6);
		}
		frame_msec = 100;
		printf("  %-24s rounds in 3 s at 10/20/40 Hz: %d %d %d\n", weapons[w],
			rounds[0], rounds[1], rounds[2]);
		assert(rounds[0] > 0);
		/* one 100 ms step of phase is all a faster server may differ by */
		assert(abs(rounds[1] - rounds[0]) <= Q_max(1, rounds[0] / 30));
		assert(abs(rounds[2] - rounds[0]) <= Q_max(1, rounds[0] / 30));
	}
}

static void
CheckUltraspeedExpiry(void)
{
	gitem_t *weapon = Equip("weapon_blaster");
	gclient_t *client = player->client;
	client->loadout.ultimate = ULT_ULTRASPEED;
	client->loadout.perks = 1 << PERK_DUAL_PISTOLS;
	client->deathmatch_round.ultimate_end = level.framenum + 12;
	int before = Ammo(weapon);
	Frames(1.2f, 0, BUTTON_ATTACK);
	assert(before - Ammo(weapon) == 12);
	assert(!DM_UltimateActive(player, ULT_ULTRASPEED));
	before = Ammo(weapon);
	Frames(1.2f, 0, BUTTON_ATTACK);
	assert(before - Ammo(weapon) == 8);
}

static void
CheckProjectilePaths(void)
{
	static const char *shots[][2] = {
		{"weapon_rocketlauncher", "rocket"},
		{"weapon_grenadelauncher", "grenade"},
	};

	for (size_t s = 0; s < ARRLEN(shots); s++)
	{
		static const int rates[] = {100, 50, 25};

		for (int r = 0; r < 3; r++)
		{
			vec3_t moved, arc;

			frame_msec = rates[r];
			Flight(shots[s][0], shots[s][1], 0.5f, moved, arc);
			printf("  %-8s 0.5 s at %2d Hz: %.1f %.1f %.1f (10 Hz arc %.1f %.1f %.1f)\n",
				shots[s][1], 1000 / rates[r], moved[0], moved[1], moved[2], arc[0], arc[1], arc[2]);
			for (int i = 0; i < 3; i++)
			{
				assert(fabsf(moved[i] - arc[i]) < 0.5f);
			}
		}
		frame_msec = 100;
	}
}

static void
CheckFrameSteps(void)
{
	Start();
	frame_msec = 25;
	Frames(0.1f, 0, 0); /* reach a step */
	while (!g_step_frame)
	{
		Frame(0, 0);
	}
	int framenum = level.framenum;
	float time = level.time;
	for (int i = 1; i <= 40; i++)
	{
		Frame(0, 0);
		assert(g_step_frame == !(i % 4));
		assert(fabsf(level.time - (time + i * 0.025f)) < 0.001f);
	}
	assert(level.framenum == framenum + 10);
	frame_msec = 100;
	printf("  40 Hz: 40 frames are 10 game steps, 25 ms apart\n");
}

/* Each physics frame should carry new flight, rotor and pilot positions,
 * even between the 100 ms game steps. */
static void
CheckHelicopterFlight(void)
{
	for (int hz = 10; hz <= 40; hz *= 2)
	{
		frame_msec = 1000 / hz;
		Start();
		Frame(0, 0);
		edict_t *heli = G_Spawn();
		heli->classname = "vehicle_plastic_helicopter";
		VectorSet(heli->s.origin, player->s.origin[0] + 96, player->s.origin[1], 31);
		SP_vehicle_plastic_helicopter(heli);
		player->client->pers.connected = true;
		assert(PP_HelicopterTryBoard(player));

		player_state_t *ps = &player->client->ps;
		usercmd_t cmd = {.forwardmove = 200, .upmove = 200, .msec = frame_msec};
		cmd.angles[PITCH] = -ps->pmove.delta_angles[PITCH];
		cmd.angles[YAW] = -ps->pmove.delta_angles[YAW];
		for (int i = 0; i < hz * 2; ++i)
		{
			vec3_t camera;
			float x = heli->s.origin[0], z = heli->s.origin[2];
			int phase = heli->chain->s.frame;
			ClientThink(player, &cmd);
			ge->RunFrame();
			assert(heli->s.origin[0] > x && heli->s.origin[2] > z);
			if (i >= hz)
			{
				int spin = (heli->chain->s.frame - phase + 360) % 360;
				assert(fabsf(spin - 660.0f / hz) <= 1.0f);
			}
			assert(ps->stats[STAT_LAYOUTS] & LAYOUT_HELICOPTER_PILOT);
			assert(VectorCompare(heli->s.origin, player->s.origin));
			VectorCopy(heli->s.origin, camera);
			camera[2] += PP_HELICOPTER_SEAT_HEIGHT;
			for (int axis = 0; axis < 3; ++axis)
				assert(ps->pmove.origin[axis] == (short)(camera[axis] * 8));
			if (i + 1 == hz)
				assert(fabsf(heli->velocity[0] - 290) < .01f);
		}
		assert(fabsf(heli->velocity[0] - 380) < .01f);
		cmd.angles[YAW] = ANGLE2SHORT(90) - ps->pmove.delta_angles[YAW];
		for (int i = 0; i < hz / 2; ++i)
		{
			ClientThink(player, &cmd);
			ge->RunFrame();
		}
		assert(fabsf(heli->s.angles[YAW] - 55) < .25f);
	}
	frame_msec = 100;
}

static int crush_calls;

static void
CountCrush(edict_t *self, edict_t *other)
{
	assert(other == player);
	crush_calls++;
}

/* How often in one second a mover pressing down on the player calls its
 * blocked function, which is where doors, platforms and rotating brushes
 * deal their crush damage. */
static int
CrushesIn1s(int msec)
{
	frame_msec = msec;
	Start();
	Frames(0.5f, 0, 0); /* stand on the ground */
	crusher = G_Spawn();
	crusher->classname = "func_door";
	crusher->movetype = MOVETYPE_PUSH;
	crusher->solid = SOLID_BSP;
	VectorSet(crusher->mins, -64, -64, 0);
	VectorSet(crusher->maxs, 64, 64, 16);
	VectorCopy(player->s.origin, crusher->s.origin);
	crusher->s.origin[2] += player->maxs[2] - 4; /* already on the player's head */
	crusher->velocity[2] = -100;
	crusher->blocked = CountCrush;
	Link(crusher);
	crush_calls = 0;
	Frames(1.0f, 0, 0);
	crusher->inuse = false;
	crusher = NULL;
	frame_msec = 100;
	return crush_calls;
}

static void
CheckCrushRate(void)
{
	int calls[3];
	static const int rates[] = {100, 50, 25};

	for (int r = 0; r < 3; r++)
	{
		calls[r] = CrushesIn1s(rates[r]);
	}
	printf("  crush calls in 1 s at 10/20/40 Hz: %d %d %d\n", calls[0], calls[1], calls[2]);
	assert(calls[0] >= 9 && calls[0] <= 11);
	assert(abs(calls[1] - calls[0]) <= 1);
	assert(abs(calls[2] - calls[0]) <= 1);
}

static void
RailModel(edict_t *car, char *name)
{
	if (name[0] != '*')
		return;
	VectorSet(car->mins, -64, -40, -18);
	VectorSet(car->maxs, 64, 40, !strcmp(name, "*2") ? 68 : 14);
}

static edict_t *
RailCar(float x, char *model)
{
	edict_t *car = G_Spawn();
	car->model = model;
	car->classname = "func_railcar";
	VectorSet(car->s.origin, x, -640, 32);
	VectorSet(car->pos1, -648, -640, 0);
	VectorSet(car->pos2, 504, 640, 0);
	car->moveinfo.distance = 224;
	ED_CallSpawn(car);
	assert(car->inuse && car->solid == SOLID_BSP);
	return car;
}

static void
RailDeath(edict_t *victim, edict_t *inflictor, edict_t *attacker, int damage, vec3_t point)
{
	assert(victim == player && inflictor == crusher && meansOfDeath == MOD_CRUSH);
	victim->deadflag = DEAD_DEAD;
}

static void
CheckRailContact(qboolean freight, float x, float z, qboolean lethal)
{
	Start();
	/* Deliberately give the rear car control of the team. */
	edict_t *rear = RailCar(-32, "*1");
	edict_t *engine = RailCar(128, "*2");
	rear->teamchain = engine;
	rear->teammaster = engine->teammaster = rear;
	engine->flags |= FL_TEAMSLAVE;
	crusher = freight ? rear : engine;
	Frames(0.4f, 0, 0);
	VectorSet(player->s.origin, x, -640, z);
	player->groundentity = NULL;
	VectorClear(player->velocity);
	player->die = RailDeath;
	player->client->spawn_protect_framenum = 0;
	player->takedamage = DAMAGE_YES;
	Link(player);
	int health = player->health;
	Frame(0, 0);
	if (lethal)
	{
		assert(player->deadflag == DEAD_DEAD);
	}
	else
	{
		assert(player->health == health && !player->deadflag);
		assert(fabsf(player->s.origin[0] - x - (rear->s.origin[0] + 32)) < 0.01f);
	}
	assert(rear->s.origin[0] > -32 && engine->s.origin[0] > 128);
	crusher = NULL;
}

static void
CheckRailCorpse(qboolean riding)
{
	const box_t barrier = {{162, -680, 46}, {182, -600, 120}, CONTENTS_SOLID};
	Start();
	crusher = RailCar(128, "*2");
	Frames(0.4f, 0, 0);
	edict_t *body = G_Spawn();
	body->classname = "bodyque";
	body->die = body_die;
	body->movetype = MOVETYPE_TOSS;
	body->solid = SOLID_BBOX;
	body->svflags = SVF_DEADMONSTER;
	body->takedamage = DAMAGE_YES;
	VectorSet(body->mins, -16, -16, -24);
	VectorSet(body->maxs, 16, 16, -8);
	if (riding)
	{
		VectorSet(body->s.origin, 145, -640, 70.125f);
		body->groundentity = crusher;
		wall = &barrier;
	}
	else
	{
		VectorSet(body->s.origin, 209, -640, 24.125f);
	}
	Link(body);
	level.time = crusher->timestamp;
	G_RunEntity(crusher);
	assert(crusher->s.origin[0] > 128 && (crusher->s.skinnum & PP_RAIL_MOTION));
	assert((body->s.effects & EF_GIB) && !body->takedamage);
	wall = NULL;
	crusher = NULL;
}

static void
CheckPinnedRider(void)
{
	const box_t barrier = {{162, -680, 46}, {182, -600, 120}, CONTENTS_SOLID};
	Start();
	crusher = RailCar(128, "*2");
	VectorSet(player->s.origin, 145, -640, 70.125f);
	player->die = RailDeath;
	player->client->spawn_protect_framenum = 0;
	player->takedamage = DAMAGE_YES;
	player->flags |= FL_GODMODE;
	Link(player);
	wall = &barrier;
	Frames(0.7f, 0, 0);
	assert(player->deadflag == DEAD_DEAD);
	assert(crusher->s.origin[0] > 128 && (crusher->s.skinnum & PP_RAIL_MOTION));
	wall = NULL;
	crusher = NULL;
}

static void
CheckRailJump(void)
{
	Start();
	crusher = RailCar(-320, "*1");
	VectorSet(player->s.origin, -320, -640, 70.125f);
	Link(player);
	Frames(0.7f, 0, 0);
	usercmd_t jump = {.msec = frame_msec, .upmove = 300};
	for (int i = 0; i < 2; ++i)
	{
		assert(player->groundentity == crusher);
		float offset = player->s.origin[0] - crusher->s.origin[0];
		ClientThink(player, &jump);
		assert(!player->groundentity && player->velocity[2] > 0);
		assert(player->velocity[0] == 160 && player->velocity[1] == 0);
		ge->RunFrame();
		Frames(1, 0, 0);
		assert(player->groundentity == crusher && player->velocity[0] == 0);
		assert(fabsf(player->s.origin[0] - crusher->s.origin[0] - offset) < 0.25f);
	}
	crusher = NULL;

	/* At the outside front of a turning deck, the launch also has a
	 * sideways component. Keep the player's own running speed. */
	Start();
	crusher = RailCar(280, "*1");
	VectorSet(player->s.origin, 300, -650, 70.125f);
	Link(player);
	Frames(1.2f, 0, 0);
	assert(player->groundentity == crusher && crusher->s.angles[YAW] > 20);
	vec3_t forward, offset;
	AngleVectors(crusher->s.angles, forward, NULL, NULL);
	VectorSubtract(player->s.origin, crusher->s.origin, offset);
	player->velocity[0] = 50;
	ClientThink(player, &jump);
	assert(!player->groundentity && player->velocity[2] > 0);
	assert(fabsf(player->velocity[0] - (50 + 160 * forward[0] - 160 * offset[1] / 224)) < 0.3f);
	assert(fabsf(player->velocity[1] - (160 * forward[1] + 160 * offset[0] / 224)) < 0.3f);
	crusher = NULL;

	/* Boarding a passing car from above must not give a backward kick. */
	Start();
	crusher = RailCar(-320, "*1");
	Frames(0.7f, 0, 0);
	VectorSet(player->s.origin, crusher->s.origin[0], -640, 70.125f);
	player->groundentity = NULL;
	player->client->ps.pmove.pm_flags &= ~PMF_ON_GROUND;
	Link(player);
	Frame(0, 0);
	assert(player->groundentity == crusher && player->velocity[0] == 0);
	crusher = NULL;
}

static void
CheckRunOver(qboolean helicopter, int direction, qboolean friendly)
{
	qboolean descend = direction == 0;
	float saved_flags = dmflags->value;
	Start();
	Frame(0, 0);
	player->client->pers.connected = true;
	edict_t *vehicle = G_Spawn();
	VectorSet(vehicle->s.origin, 96, 0, 31);
	usercmd_t cmd = {.buttons = BUTTON_USE, .msec = frame_msec};
	if (helicopter)
	{
		vehicle->classname = "vehicle_plastic_helicopter";
		SP_vehicle_plastic_helicopter(vehicle);
		assert(PP_HelicopterTryBoard(player));
		vehicle->s.origin[2] = 48;
	}
	else
	{
		vehicle->classname = "pp_vehicle_tank";
		SP_pp_vehicle_tank(vehicle);
		assert(PP_Tank_ClientThink(player, &cmd));
	}
	assert(vehicle->activator == player);

	edict_t *victim = &g_edicts[2];
	G_InitEdict(victim);
	victim->client = &game.clients[1];
	InitClientPersistant(victim->client);
	InitClientResp(victim->client);
	PutClientInServer(victim);
	victim->health = 250;
	victim->flags |= FL_GODMODE;
	victim->client->invincible_framenum = level.framenum + 100;
	if (friendly)
	{
		dmflags->value = DF_SKINTEAMS | DF_NO_FRIENDLY_FIRE;
		strcpy(player->client->pers.userinfo, "\\skin\\soldier/green");
		strcpy(victim->client->pers.userinfo, "\\skin\\soldier/green");
		assert(OnSameTeam(player, victim));
	}
	/* Start one unit away, inside the helicopter's landing probe. */
	float gap = vehicle->maxs[0] + victim->maxs[0] + 1;
	VectorSet(victim->s.origin, 96 + direction * gap, 0, 24.125f);
	if (descend)
		vehicle->s.origin[2] = victim->s.origin[2] + victim->maxs[2] - vehicle->mins[2] + 1;
	Link(vehicle);
	Link(victim);
	pedestrian = victim;
	float start_z = vehicle->s.origin[2];
	if (helicopter)
		assert(!PP_HelicopterLanded(vehicle));
	else
		assert(PP_Tank_ClientThink(player, &cmd));
	assert(victim->health == 250);

	cmd.buttons = 0;
	cmd.forwardmove = 200 * direction;
	cmd.upmove = descend ? -200 : 0;
	for (int i = 0; i < 8 && victim->health > 0; ++i)
	{
		if (helicopter)
		{
			PP_HelicopterPilotCommand(vehicle, &cmd, vec3_origin);
			PP_HelicopterThink(vehicle);
		}
		else
			assert(PP_Tank_ClientThink(player, &cmd));
	}
	assert(victim->deadflag == DEAD_DEAD && victim->health <= 0);
	assert(meansOfDeath == (MOD_RUN_OVER | (friendly ? MOD_FRIENDLY_FIRE : 0)));
	assert(victim->enemy == player && player->client->resp.score == (friendly ? -1 : 1));
	assert(descend ? start_z - vehicle->s.origin[2] > 1 : direction * (vehicle->s.origin[0] - 96) > 1);
	pedestrian = NULL;
	dmflags->value = saved_flags;
}

typedef enum { PARKED, OCCUPIED, RAMMING } rail_vehicle_test_t;

static void
CheckRailVehicle(qboolean helicopter, rail_vehicle_test_t scenario)
{
	Start();
	Frame(0, 0);
	crusher = RailCar(128, scenario == PARKED ? "*1" : "*2");
	edict_t *vehicle = G_Spawn();
	vehicle->health = 5000; /* More than the nose damage for players. */
	VectorSet(vehicle->s.origin, 193 + (helicopter ? 66 : 56), -640, 31);
	vehicle->classname = helicopter ? "vehicle_plastic_helicopter" : "pp_vehicle_tank";
	if (helicopter)
		SP_vehicle_plastic_helicopter(vehicle);
	else
		SP_pp_vehicle_tank(vehicle);
	if (scenario != PARKED)
	{
		VectorSet(player->s.origin, vehicle->s.origin[0] + 96, -640, 24.125f);
		Link(player);
		usercmd_t cmd = {.buttons = BUTTON_USE, .msec = frame_msec};
		assert(helicopter ? PP_HelicopterTryBoard(player) : PP_Tank_ClientThink(player, &cmd));
		assert(vehicle->activator == player);
	}
	if (scenario == RAMMING)
	{
		/* The vehicle reaches the car before the train's next move. */
		vehicle->velocity[0] = -100;
		if (helicopter)
			SV_FlyMove(vehicle, g_frametime, MASK_PLAYERSOLID);
		else
			SV_VehicleMove(vehicle, g_frametime, 24);
	}
	else
	{
		level.time = crusher->timestamp;
		G_RunEntity(crusher);
		assert(crusher->s.origin[0] > 128);
	}
	if (helicopter)
	{
		assert(vehicle->deadflag == DEAD_DEAD && !vehicle->takedamage);
		assert(!vehicle->activator && !PP_HelicopterForPilot(player));
		assert(player->solid == SOLID_BBOX && player->health > 0);
	}
	else
	{
		assert(!vehicle->inuse && !player->client->tank);
		assert((player->health <= 0) == (scenario != PARKED));
	}
	crusher = NULL;
}

static void
CheckRailBotRider(void)
{
	Start();
	Bot_ResetLevel();
	crusher = RailCar(-320, "*2");
	/* Ride the low deck ahead of the raised cab. The bot overlaps the
	 * locomotive's bounds, but it is already safely aboard. */
	VectorSet(player->s.origin, -288, -640, 70.125f);
	Link(player);
	Frames(0.7f, 0, 0);
	assert(player->groundentity == crusher);
	player->svflags |= SVF_BOT;
	ge->RunFrame();
	assert(player->groundentity == crusher && fabsf(player->velocity[1]) < 5);
	player->svflags &= ~SVF_BOT;
	Bot_ClientRemoved(player);
	crusher = NULL;
}

static void
CheckRailDodge(qboolean blocked, qboolean crossing)
{
	Start();
	Bot_ResetLevel();
	edict_t *rear = RailCar(-32, "*1");
	crusher = RailCar(128, "*2");
	rear->teamchain = crusher;
	rear->teammaster = crusher->teammaster = rear;
	crusher->flags |= FL_TEAMSLAVE;
	Frames(0.5f, 0, 0);
	player->svflags |= SVF_BOT;
	player->client->spawn_protect_framenum = 0;
	player->die = RailDeath;
	player->takedamage = DAMAGE_YES;
	player->groundentity = world;
	player->groundentity_linkcount = world->linkcount;
	if (crossing)
	{
		/* A pickup beyond the tracks gives the bot a reason to resume. */
		player->client->v_angle[YAW] = 90;
		edict_t *item = G_Spawn();
		item->classname = "weapon_rocketlauncher";
		VectorSet(item->s.origin, crusher->s.origin[0] + 144, -420, 32);
		SpawnItem(item, FindItemByClassname(item->classname));
	}
	/* Start in the lane or approach a crossing at full speed. */
	VectorSet(player->s.origin, crusher->s.origin[0] + 144, crossing ? -760 : -632, 24.125f);
	VectorSet(player->velocity, 0, crossing ? 300 : 0, 0);
	Link(player);
	const box_t fence = {{180, -590, 0}, {400, -560, 96}, CONTENTS_SOLID};
	wall = blocked ? &fence : NULL;
	for (int ms = 0; ms < 400; ms += frame_msec)
		ge->RunFrame();
	assert(!player->deadflag);
	if (crossing)
		assert(player->s.origin[1] < -704);
	else if (blocked)
		assert(player->s.origin[1] < -696);
	else
		assert(player->s.origin[1] > -584);
	if (crossing)
	{
		/* The trace fixture models one solid car at a time. */
		crusher = rear;
		for (int ms = 0; ms < 5000 && player->s.origin[1] < -540; ms += frame_msec)
			ge->RunFrame();
		assert(player->s.origin[1] >= -540 && !player->deadflag);
	}
	/* Let the nose pass the position the bot reached. */
	player->svflags &= ~SVF_BOT;
	Bot_ClientRemoved(player);
	Frames(0.4f, 0, 0);
	assert(!player->deadflag);
	wall = NULL;
	crusher = NULL;
}

static void
CheckRailCars(void)
{
	for (int ms = 100; ms >= 25; ms /= 2)
	{
		frame_msec = ms;
		Start();
		edict_t *leader = RailCar(128, "*2");
		edict_t *car = crusher = RailCar(-32, "*1");
		leader->teamchain = car;
		leader->teammaster = car->teammaster = leader;
		car->flags |= FL_TEAMSLAVE;

		/* Use the normal map item drop, not an explicit attachment. */
		edict_t *item = G_Spawn();
		item->classname = "ammo_rockets";
		VectorSet(item->s.origin, -8, -640, 66);
		SpawnItem(item, FindItemByClassname(item->classname));
		edict_t *health = G_Spawn();
		health->classname = "item_health_large";
		VectorSet(health->s.origin, -32, -640, 66);
		ED_CallSpawn(health);
		VectorSet(player->s.origin, -52, -640, 70.125f);
		Link(player);
		Frames(0.3f, 0, 0);
		assert(item->movetarget == car && item->solid == SOLID_TRIGGER);
		assert(health->movetarget == car && health->solid == SOLID_TRIGGER);
		assert((car->s.renderfx & RF_PP_RAIL) && (item->s.renderfx & RF_PP_RAIL));
		assert(player->groundentity == car);
		assert(car->s.origin[0] == -32);
		player->client->pers.inventory[ITEM_INDEX(item->item)] = 0;
		Touch_Item(item, player, NULL, NULL);
		assert(item->inuse && item->solid == SOLID_NOT);
		assert(player->client->pers.inventory[ITEM_INDEX(item->item)] > 0);
		float respawn_time = item->nextthink;
		player->health = 50;
		Touch_Item(health, player, NULL, NULL);
		assert(player->health == 75 && health->solid == SOLID_NOT);
		float health_respawn = health->nextthink;
		int turns = 0;
		float previous = 0;
		for (int i = 0; i < 31000 / ms; i++)
		{
			vec3_t forward, delta, predicted;
			float heading = G_RailcarAhead(car, g_frametime, predicted);
			Frame(0, 0);
			/* The predictor must follow all four bends and wrap at the seam. */
			if (level.time >= leader->timestamp)
			{
				VectorSubtract(predicted, car->s.origin, delta);
				assert(VectorLength(delta) < 0.25f);
				assert(fabsf(remainderf(heading - car->s.angles[YAW], 360)) < 0.1f);
			}
			assert(player->groundentity == car && player->health > 0);
			assert(player->groundentity_linkcount == car->linkcount);
			AngleVectors(car->s.angles, forward, NULL, NULL);
			VectorMA(car->s.origin, -20, forward, delta);
			assert(fabsf(player->s.origin[0] - delta[0]) < 0.25f);
			assert(fabsf(player->s.origin[1] - delta[1]) < 0.25f);
			assert(item->solid == (level.time + 0.001f < respawn_time ? SOLID_NOT : SOLID_TRIGGER));
			assert(health->solid == (level.time + 0.001f < health_respawn ? SOLID_NOT : SOLID_TRIGGER));
			assert(health->s.origin[0] == car->s.origin[0] && health->s.origin[1] == car->s.origin[1]);
			assert(fabsf(health->s.origin[2] - 61) < 0.1f);
			VectorSubtract(item->s.origin, car->s.origin, delta);
			assert(fabsf(DotProduct(delta, forward) - 24) < 0.01f);
			assert(fabsf(item->s.origin[2] - 61) < 0.1f);
			VectorSubtract(leader->s.origin, car->s.origin, delta);
			assert(VectorLength(delta) > 155 && VectorLength(delta) < 161);
			float yaw = car->s.angles[YAW];
			assert(fabsf(remainderf(yaw - previous, 360)) < 5);
			if ((int)(yaw / 90) != (int)(previous / 90))
				turns++;
			previous = yaw;
		}
		assert(turns == 4);
		crusher = NULL;

		CheckRailBotRider();
		CheckRailDodge(false, false);
		CheckRailDodge(true, false);
		CheckRailDodge(false, true);
		CheckRailContact(true, 49, 24.125f, false);   /* freight front */
		CheckRailContact(false, 145, 70.125f, false); /* riding against cab */
		CheckRailContact(false, 145, 110, false);     /* falling past cab */
		CheckRailContact(false, 209, 24.125f, true);  /* locomotive nose */
		CheckRailCorpse(false);
		CheckRailCorpse(true);
		CheckPinnedRider();
		CheckRailJump();
		CheckRunOver(false, 1, false);
		CheckRunOver(false, -1, false);
		CheckRunOver(false, 1, true);
		CheckRunOver(true, 1, false);
		CheckRunOver(true, 0, false);
		CheckRailVehicle(false, PARKED);
		CheckRailVehicle(false, OCCUPIED);
		CheckRailVehicle(false, RAMMING);
		CheckRailVehicle(true, PARKED);
		CheckRailVehicle(true, OCCUPIED);
		CheckRailVehicle(true, RAMMING);
	}
	frame_msec = 100;
}

static void
CheckPlayroomSounds(void)
{
	Start();
	edict_t *rear = RailCar(-32, "*1");
	st.noise = "toyroom/train_drone.wav";
	st.rail_whistle = "toyroom/train_whistle";
	edict_t *engine = RailCar(128, "*2");
	memset(&st, 0, sizeof(st));
	rear->teamchain = engine;
	engine->random = 5;
	assert(!rear->s.sound && engine->s.sound == SoundIndex("toyroom/train_drone.wav"));
	level.time = engine->timestamp;
	sound_count = last_sound = 0;
	for (int i = 0; i < 16; ++i)
	{
		float delay = engine->last_sound_time - level.time;
		assert(delay >= 15 && delay <= 25);
		level.time = engine->last_sound_time;
		int previous = last_sound;
		G_PlanRailcars(rear);
		G_PlanRailcars(rear);
		assert(sound_source == engine && sound_count == i + 1 && last_sound != previous);
		assert(last_sound >= SoundIndex("toyroom/train_whistle1.wav") &&
				last_sound <= SoundIndex("toyroom/train_whistle3.wav"));
	}

	Start();
	char *launch[] = {"toyroom/bounce.wav", "toyroom/drum.wav"};
	for (int i = 0; i < ARRLEN(launch); ++i)
	{
		edict_t *pad = G_Spawn();
		pad->classname = "trigger_push";
		pad->model = "*1";
		pad->s.angles[YAW] = -1;
		st.noise = launch[i];
		ED_CallSpawn(pad);
		memset(&st, 0, sizeof(st));
		sound_count = 0;
		level.time += 1;
		pad->touch(pad, player, NULL, NULL);
		pad->touch(pad, player, NULL, NULL);
		assert(sound_count == 1 && last_sound == SoundIndex(launch[i]));
		assert(sound_source == pad && VectorCompare(sound_origin, player->s.origin));
		level.time += 1;
		pad->touch(pad, player, NULL, NULL);
		assert(sound_count == 2);
	}

	Start();
	sound_count = 0;
	player->health = player->max_health;
	edict_t *pizza[2];
	for (int i = 0; i < ARRLEN(pizza); ++i)
	{
		pizza[i] = G_Spawn();
		pizza[i]->classname = "item_health";
		pizza[i]->style = 4;
		st.noise = "toyroom/munch.wav";
		ED_CallSpawn(pizza[i]);
		memset(&st, 0, sizeof(st));
		assert(pizza[i]->svflags & SVF_NOCLIENT);
		Touch_Item(pizza[i], player, NULL, NULL);
	}
	assert(!sound_count);
	player->health = 50;
	Touch_Item(pizza[0], player, NULL, NULL);
	Touch_Item(pizza[1], player, NULL, NULL);
	assert(player->health == 70 && sound_count == 1 && last_sound == SoundIndex("toyroom/munch.wav"));
	level.time = pizza[0]->nextthink;
	pizza[0]->think(pizza[0]);
	assert(pizza[0]->solid == SOLID_TRIGGER && (pizza[0]->svflags & SVF_NOCLIENT));
	Touch_Item(pizza[0], player, NULL, NULL);
	assert(player->health == 80 && sound_count == 2);
}

int
main(void)
{
	game_import_t imports = {
		.bprintf = Broadcast, .dprintf = Print, .sound = Sound, .argv = Arg,
		.positioned_sound = PositionedSound,
		.configstring = Config, .setmodel = RailModel, .modelindex = Index, .soundindex = SoundIndex, .imageindex = Index,
		.WriteByte = WriteInt, .WriteShort = WriteInt, .WriteString = WriteString,
		.WritePosition = WriteVector, .WriteDir = WriteVector,
		.unicast = Unicast, .multicast = Multicast, .linkentity = Link, .unlinkentity = Unlink,
		.trace = Trace, .pointcontents = Contents, .BoxEdicts = BoxEdicts, .Pmove = Pmove,
		.cvar = Cvar, .AddCommandString = QueueCommand, .TagMalloc = TagMalloc, .TagFree = free,
		.GetFrameMsec = GetFrameMsec
	};
	setvbuf(stdout, NULL, _IONBF, 0);
	ge = GetGameAPI(&imports);
	/* the server's settings, before InitGame reads them */
	Cvar("maxclients", "2", 0);
	Cvar("deathmatch", "1", 0);
	Cvar("dmflags", "16", 0);
	Cvar("maxentities", "256", 0);
	Cvar("sv_match_log", "0", 0);
	ge->Init();
	CheckFrameSteps();
	puts("Game steps stay 100 ms at 40 Hz");
	CheckWeaponCadence();
	puts("Two seconds of Ultraspeed match three seconds of normal fire at 10, 20 and 40 Hz");
	CheckUltraspeedExpiry();
	puts("Dual Pistols return to normal fire rate when Ultraspeed expires");
	CheckSubframePress();
	puts("A 40 Hz attack updates prediction readiness in the first snapshot");
	CheckProjectilePaths();
	puts("Rockets and grenades fly the 10 Hz path at 10, 20 and 40 Hz");
	CheckCrushRate();
	puts("A blocked mover crushes as often at 10, 20 and 40 Hz");
	CheckRailCars();
	puts("Tank and helicopter run-overs and railcar destruction passed at 10/20/40 Hz");
	puts("Bots dodge around a fence, wait, cross and ride at 10/20/40 Hz");
	puts("Railcars carry riders and pickups, preserve jump momentum and advance through collisions at 10/20/40 Hz");
	CheckPlayroomSounds();
	puts("Playroom launch sounds, hidden health respawn and locomotive audio passed");
	CheckHelicopterFlight();
	puts("Helicopter movement, rotors and pilot view update every frame at 10/20/40 Hz");
	return 0;
}
