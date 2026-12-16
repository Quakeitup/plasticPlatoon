/* Bot perception: what a bot notices of an opponent, checked against the real
 * game code with a flat world, two players and a wall that comes and goes. */
#include "../../src/game/header/local.h"
#include "../../src/game/header/bot_combat.h"
#include "../../src/game/header/bot_modes.h"
#include <assert.h>

extern void Pmove(pmove_t *pm);
extern game_export_t *GetGameAPI(game_import_t *import);

void Com_DPrintf(const char *format, ...) {}

typedef struct
{
	vec3_t mins, maxs;
} box_t;

static const box_t ground = {{-8192, -8192, -64}, {8192, 8192, 0}};
static const box_t wall = {{150, -512, 0}, {166, 512, 512}};
static qboolean wall_up;

static cvar_t vars[128];
static int var_count;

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
static void Centerprint(edict_t *ent, const char *format, ...) {}
static void Cprint(edict_t *ent, int priority, const char *format, ...) {}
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
static void PositionedSound(vec3_t origin, edict_t *ent, int channel, int index, float volume,
	float attenuation, float offset) {}
static char *args[6];
static char *Arg(int index) { return index < ARRLEN(args) && args[index] ? args[index] : ""; }
static int Argc(void) { return 0; }
static char queued[64];
static void QueueCommand(char *text) { Q_strlcpy(queued, text, sizeof(queued)); }
static int BoxEdicts(vec3_t mins, vec3_t maxs, edict_t **list, int count, int type) { return 0; }
static void *TagMalloc(int size, int tag) { return calloc(1, size); }
static int Contents(vec3_t point) { return 0; }
static qboolean InSet(vec3_t a, vec3_t b) { return true; }
static int GetFrameMsec(void) { return 100; }

/* Where a segment first enters a box, as a fraction, or 2 if it misses. */
static float
Enter(const vec3_t mins, const vec3_t maxs, const vec3_t start, const vec3_t end)
{
	float enter = 0, leave = 1;

	for (int axis = 0; axis < 3; axis++)
	{
		float d = end[axis] - start[axis];
		if (fabsf(d) < 1e-6f)
		{
			if (start[axis] < mins[axis] || start[axis] > maxs[axis])
				return 2;
			continue;
		}
		float t1 = (mins[axis] - start[axis]) / d, t2 = (maxs[axis] - start[axis]) / d;
		if (t1 > t2)
		{
			float t = t1;
			t1 = t2;
			t2 = t;
		}
		enter = Q_max(enter, t1);
		leave = Q_min(leave, t2);
		if (enter > leave)
			return 2;
	}
	return enter;
}

static trace_t
Trace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end, edict_t *pass, int mask)
{
	static csurface_t surface;
	trace_t trace = {.fraction = 1, .surface = &surface};
	float f;

	if ((f = Enter(ground.mins, ground.maxs, start, end)) < trace.fraction && f > 0)
	{
		trace.plane.normal[2] = 1;
		trace.fraction = f;
		trace.ent = world;
	}
	if (wall_up && (f = Enter(wall.mins, wall.maxs, start, end)) < trace.fraction)
	{
		trace.fraction = f;
		trace.ent = world;
	}
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *other = &g_edicts[i];
		if (mask == MASK_SOLID || !other->inuse || other == pass || other->solid == SOLID_NOT)
			continue;
		if ((f = Enter(other->absmin, other->absmax, start, end)) < trace.fraction)
		{
			trace.fraction = f;
			trace.ent = other;
		}
	}
	for (int i = 0; i < 3; ++i)
		trace.endpos[i] = start[i] + trace.fraction * (end[i] - start[i]);
	return trace;
}

static game_export_t *ge;
static edict_t *bot, *target;
static bot_combat_t combat;

static edict_t *
Spawn(int slot, float x)
{
	edict_t *ent = &g_edicts[slot];

	G_InitEdict(ent);
	ent->client = &game.clients[slot - 1];
	InitClientPersistant(ent->client);
	InitClientResp(ent->client);
	PutClientInServer(ent);
	VectorSet(ent->s.origin, x, 0, 24);
	VectorClear(ent->velocity);
	gi.linkentity(ent);
	return ent;
}

static void
Start(void)
{
	memset(&level, 0, sizeof(level));
	memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
	memset(game.clients, 0, game.maxclients * sizeof(*game.clients));
	memset(&combat, 0, sizeof(combat));
	globals.num_edicts = game.maxclients + 1;
	strcpy(level.mapname, "pp_bot_combat_test");
	world->inuse = true;
	world->classname = "worldspawn";
	edict_t *start = G_Spawn();
	start->classname = "info_player_deathmatch";
	VectorSet(start->s.origin, -1000, 0, 24); /* each player is moved off it */
	bot = Spawn(1, 0);
	target = Spawn(2, 400);
	VectorClear(bot->client->v_angle); /* facing the target, along +x */
	wall_up = false;
	level.framenum = 10;
	level.time = 1.0f;
}

/* One 100 ms step of looking. */
static void
Look(void)
{
	level.framenum++;
	level.time = level.framenum * FRAMETIME;
	BotCombat_Observe(bot, &combat);
}

static void
Looks(float seconds)
{
	for (int i = 0; i < (int)(seconds * 10 + 0.5f); i++)
		Look();
}

/* A target lost behind cover for a moment is the same fight: the bot does
 * not start its reaction over. A long break is a new contact. */
static void
CheckReacquire(void)
{
	Start();
	Look();
	assert(combat.visible && combat.enemy == target - g_edicts);
	int reaction = combat.react_frame;
	assert(reaction > level.framenum);
	Looks(1.0f);
	assert(combat.visible && combat.react_frame == reaction);

	for (int gap = 1; gap <= 4; gap++)
	{
		wall_up = true;
		Looks(gap * 0.1f);
		assert(!combat.visible && combat.enemy == target - g_edicts);
		wall_up = false;
		Look();
		assert(combat.visible && combat.react_frame == reaction);
	}

	wall_up = true;
	Looks(1.5f);
	wall_up = false;
	Look();
	assert(combat.visible && combat.react_frame > level.framenum);
}

/* Strafing has no beat: runs last 0.35-1.1 s and vary, most end in a
 * reversal but not all, and a hit reverses at once, never twice in 0.25 s. */
static void
CheckStrafe(void)
{
	float last_change = 0, shortest = 99, longest = 0;
	int dir, changes = 0, repeats = 0, runs[12] = {0};

	Start();
	level.framenum = 0;
	dir = BotCombat_Strafe(bot, &combat);
	assert(dir == 1 || dir == -1);
	last_change = combat.strafe_since;
	for (int step = 1; step <= 1200; step++)
	{
		level.framenum++;
		level.time = level.framenum * FRAMETIME;
		BotCombat_Strafe(bot, &combat);
		if (combat.strafe_since != last_change)
		{
			float run = combat.strafe_since - last_change;
			shortest = Q_min(shortest, run);
			longest = Q_max(longest, run);
			runs[Q_min((int)(run * 10 + 0.5f), 11)]++;
			repeats += combat.strafe_dir == dir;
			dir = combat.strafe_dir;
			last_change = combat.strafe_since;
			changes++;
		}
	}
	assert(shortest >= 0.35f && longest <= 1.21f);
	assert(changes > 80 && changes < 300);
	assert(repeats > 0 && repeats < changes / 2);
	int lengths = 0;
	for (int i = 0; i < 12; i++)
		lengths += runs[i] > 0;
	assert(lengths >= 6);

	/* hit just after a change: no flip; a little later: flip at once */
	level.framenum++;
	level.time = level.framenum * FRAMETIME;
	combat.strafe_until = level.time + 5;
	combat.strafe_since = level.time;
	dir = combat.strafe_dir;
	bot->health -= 10;
	level.framenum++;
	level.time = level.framenum * FRAMETIME;
	assert(BotCombat_Strafe(bot, &combat) == dir);
	level.framenum += 2;
	level.time = level.framenum * FRAMETIME;
	bot->health -= 10;
	assert(BotCombat_Strafe(bot, &combat) == -dir);
	assert(combat.strafe_since == level.time);
	/* healing is not a hit */
	dir = combat.strafe_dir;
	level.framenum += 3;
	level.time = level.framenum * FRAMETIME;
	bot->health += 25;
	if (level.time < combat.strafe_until)
		assert(BotCombat_Strafe(bot, &combat) == dir);
}

static void
Place(edict_t *ent, float x, float y)
{
	VectorSet(ent->s.origin, x, y, 24);
	gi.linkentity(ent);
}

static float
Miss(const vec3_t guess, const edict_t *ent)
{
	return hypotf(guess[0] - ent->s.origin[0], guess[1] - ent->s.origin[1]);
}

static void
Forget(void)
{
	combat.heard_kind = BOT_HEARD_NONE;
	combat.heard_until = 0;
}

/* Shot from behind: the bot is told roughly where from, never who, turns
 * after its reaction time and finds the shooter by looking. */
static void
CheckHitFromBehind(void)
{
	Start();
	Place(target, -400, 0);
	Look();
	assert(!combat.visible && !combat.enemy);
	BotCombat_OnDamage(bot, &combat, target);
	assert(combat.heard_kind == BOT_HEARD_HIT && !combat.enemy && !combat.visible);
	assert(Miss(combat.heard, target) < 200);
	assert(!BotCombat_FaceHit(bot, &combat)); /* still reacting */
	int seen_after = 0;
	for (int step = 1; step <= 20 && !combat.visible; step++)
	{
		Look();
		BotCombat_FaceHit(bot, &combat);
		seen_after = step;
	}
	assert(combat.visible && combat.enemy == target - g_edicts);
	assert(seen_after >= 4); /* 400 ms reaction plus the turn at normal */
	/* it expected someone there: half the normal 400-600 ms reaction */
	assert(combat.react_frame - combat.contact_frame == 2);
	assert(!BotCombat_FaceHit(bot, &combat));
}

/* A hit from one side does not prime the bot for someone on the other. */
static void
CheckUnexpectedContact(void)
{
	Start();
	edict_t *third = Spawn(3, -1000);
	Place(third, -400, 0);
	Place(target, 400, 0);
	wall_up = true;
	Look();
	BotCombat_OnDamage(bot, &combat, third); /* from behind */
	assert(combat.heard_kind == BOT_HEARD_HIT);
	wall_up = false;
	Look(); /* the target ahead comes into view instead */
	assert(combat.visible && combat.enemy == target - g_edicts);
	assert(combat.react_frame - combat.contact_frame >= 4);
}

/* Gunfire behind a wall: heard, placed roughly, no enemy and no shooting. */
static void
CheckHearing(void)
{
	Start();
	wall_up = true;
	Look();
	assert(!combat.visible);
	/* fired after the bot looked this frame: heard on its next look */
	PlayerNoise(target, target->s.origin, PNOISE_WEAPON);
	assert(combat.heard_kind == BOT_HEARD_NONE);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NOISE && !combat.enemy && !combat.visible);
	assert(Miss(combat.heard, target) < 150);
	vec3_t first;
	VectorCopy(combat.heard, first);
	Look(); /* the same shot is not placed twice */
	assert(VectorCompare(first, combat.heard));

	/* a jump right after a shot does not erase it for a bot out of jump range */
	Forget();
	Place(target, 800, 0);
	PlayerNoise(target, target->s.origin, PNOISE_WEAPON);
	PlayerNoise(target, target->s.origin, PNOISE_SELF);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NOISE && Miss(combat.heard, target) < 300);

	/* a jump alone at 800 is too far; a sound older than 0.5 s is gone */
	Forget();
	PlayerNoise(target, target->s.origin, PNOISE_SELF);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NONE);
	PlayerNoise(target, target->s.origin, PNOISE_WEAPON);
	combat.heard_seq = 0;
	Looks(0.6f);
	Forget();
	combat.heard_seq = 0;
	Look();
	assert(combat.heard_kind == BOT_HEARD_NONE);

	/* silenced shots, notarget and impacts are not heard */
	Place(target, 400, 0);
	target->client->silencer_shots = 1;
	PlayerNoise(target, target->s.origin, PNOISE_WEAPON);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NONE && !target->client->silencer_shots);
	target->flags |= FL_NOTARGET;
	PlayerNoise(target, target->s.origin, PNOISE_WEAPON);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NONE);
	target->flags &= ~FL_NOTARGET;
	vec3_t wall_point = {150, 0, 40};
	PlayerNoise(target, wall_point, PNOISE_IMPACT);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NONE);

	/* seeing someone replaces what was heard */
	PlayerNoise(target, target->s.origin, PNOISE_WEAPON);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NOISE);
	wall_up = false;
	Look();
	assert(combat.visible && combat.heard_kind == BOT_HEARD_NONE);
}

/* A hit outranks a sound for a second; a new map forgets every sound. */
static void
CheckHitOutranksNoise(void)
{
	Start();
	edict_t *third = Spawn(3, -1000);
	Place(third, 0, 600);
	Place(target, -400, 0);
	Look();
	BotCombat_OnDamage(bot, &combat, target);
	vec3_t hit;
	VectorCopy(combat.heard, hit);
	PlayerNoise(third, third->s.origin, PNOISE_WEAPON);
	Look();
	assert(combat.heard_kind == BOT_HEARD_HIT && VectorCompare(hit, combat.heard));
	Looks(1.0f);
	PlayerNoise(third, third->s.origin, PNOISE_WEAPON);
	Look();
	assert(combat.heard_kind == BOT_HEARD_NOISE && Miss(combat.heard, third) < 200);

	PlayerNoise(third, third->s.origin, PNOISE_WEAPON);
	Bot_ResetLevel();
	memset(&combat, 0, sizeof(combat));
	level.framenum = 10;
	Look();
	assert(combat.heard_kind == BOT_HEARD_NONE);
}

typedef struct
{
	int lines, threats, omitted, weapons;
} report_t;

static void
ReportLine(void *context, const char *text)
{
	report_t *r = context;
	r->lines++;
	if (strstr(text, "  threat "))
		r->threats++;
	if (strstr(text, "more threats omitted"))
		r->omitted = atoi(text);
	if (!strncmp(text, "  #", 3))
		r->weapons++;
}

static void
CheckMemoryReport(void)
{
	report_t menu = {0}, console = {0};
	Start();
	Brain_LevelReset();
	Brain_Forget("");
	Brain_Frame();
	bot->svflags |= SVF_BOT;
	strcpy(bot->client->pers.netname, "Tester");
	strcpy(target->client->pers.netname, "Opponent");
	bot->client->pers.weapon = FindItem("Rifle");
	assert(bot->client->pers.weapon->ammo_item == FindItem(bot->client->pers.weapon->ammo));
	Brain_Damage(target, bot, 10);
	/* A new death must invalidate the cached threats even in this frame. */
	VectorSet(target->s.origin, -40 * 256, 1024, 24);
	float safe = Brain_AreaFactor(bot, target->s.origin);
	for (int i = 0; i < 80; i++)
	{
		VectorSet(target->s.origin, (i - 40) * 256, 1024, 24);
		Brain_Death(bot, target, MOD_MACHINEGUN);
		if (!i)
			assert(Brain_AreaFactor(bot, target->s.origin) > safe);
	}
	Brain_Report("Tester", ReportLine, &menu, true);
	Brain_Report("Tester", ReportLine, &console, false);
	assert(console.threats > PP_MENU_TEXT_LINES && !console.omitted);
	assert(menu.lines == PP_MENU_TEXT_LINES && menu.threats > 0 && menu.omitted > 0);
	assert(menu.threats + menu.omitted == console.threats);
	assert(menu.weapons == 1 && console.weapons == 1);
	Brain_LevelReset();
	VectorSet(target->s.origin, -40 * 256, 1024, 24);
	assert(Brain_AreaFactor(bot, target->s.origin) == safe);

	/* A new name in the same client slot gets a different memory. */
	strcpy(bot->client->pers.netname, "NewBot");
	Brain_Spawned(bot);
	report_t fresh = {0};
	Brain_Report("NewBot", ReportLine, &fresh, true);
	assert(!fresh.threats && !fresh.weapons);
	Brain_Forget("");
}

static void
CheckServerMenu(void)
{
	Start();
	Admin_LevelReset();
	Admin_ClientConnect(bot, "\\ip\\[loopback-client1]:1");
	Admin_ClientConnect(target, "\\ip\\[192.0.2.1]:26000");
	edict_t *third = Spawn(3, 800);
	third->svflags |= SVF_BOT;
	args[1] = "do";
	args[2] = "restart";
	queued[0] = 0;
	assert(Admin_ClientCommand(target, "ppmenu") && !queued[0]);
	assert(Admin_ClientCommand(bot, "ppmenu") && strstr(queued, "gamemap "));
	queued[0] = 0;
	assert(!Admin_ClientCommand(third, "callvote"));

	/* A departed kick target's slot must be safe for the next connection. */
	args[1] = "kick";
	args[2] = "1";
	Admin_ClientCommand(bot, "callvote");
	Admin_ClientDisconnect(target);
	Admin_ClientConnect(target, "\\ip\\[192.0.2.2]:26001");
	args[1] = "yes";
	Admin_ClientCommand(target, "vote");
	assert(!queued[0]);

	/* Two human votes pass. A pending vote cannot restart the next map. */
	args[1] = "restart";
	Admin_ClientCommand(bot, "callvote");
	assert(!queued[0]);
	Admin_LevelReset();
	args[1] = "yes";
	Admin_ClientCommand(target, "vote");
	assert(!queued[0]);
	args[1] = "restart";
	Admin_ClientCommand(bot, "callvote");
	assert(!queued[0]);
	args[1] = "yes";
	Admin_ClientCommand(target, "vote");
	assert(strstr(queued, "gamemap "));
	Admin_ClientDisconnect(bot);
	Admin_ClientDisconnect(target);
}

/* Capture the movement and attack submitted together to ClientThink. */
static usercmd_t movement;
static void
RecordMove(pmove_t *pm)
{
	movement = pm->cmd;
	pm->groundentity = world;
	pm->viewheight = 22;
	VectorCopy(bot->mins, pm->mins);
	VectorCopy(bot->maxs, pm->maxs);
}

static void
CheckSurvivors(void)
{
	Start();
	dm_match_mode = MATCH_ZOMBIES;
	bot->client->deathmatch_round.in_round = target->client->deathmatch_round.in_round = true;
	target->client->deathmatch_round.infected = true;
	edict_t *other = Spawn(3, 300);
	other->client->deathmatch_round.in_round = other->client->deathmatch_round.infected = true;
	other->s.origin[1] = 95;
	gi.linkentity(other);
	Look();
	assert(combat.dangers == 2 && combat.enemy == 3 && combat.danger[0][0] == 300);
	edict_t *friend = Spawn(4, 450);
	friend->client->deathmatch_round.in_round = true;
	friend->s.origin[1] = -80;
	gi.linkentity(friend);
	Look();
	assert(combat.enemy == 2); /* cover a survivor at risk */
	other->s.origin[0] = 110;
	gi.linkentity(other);
	Look();
	assert(combat.enemy == 3); /* immediate danger to self wins */
	other->inuse = friend->inuse = false;
	Looks(1.0f);
	assert(combat.enemy == 2 && combat.dangers == 1);
	bot->groundentity = world;
	gi.Pmove = RecordMove;
	g_step_frame = true;
	combat.aim_bias[0] = combat.aim_bias[1] = 0;
	combat.aim_sample[0] = combat.aim_sample[1] = 0;
	VectorCopy(combat.aim, combat.tracked_aim);
	BotCombat_Run(bot, &combat, NULL);
	assert(movement.forwardmove <= -295 && (movement.buttons & BUTTON_ATTACK));
	assert(!(movement.buttons & BUTTON_ADS));
	/* Attackers at opposite ends of a clear lane force a lateral escape. */
	target->s.origin[0] = 120;
	gi.linkentity(target);
	other->inuse = true;
	VectorSet(other->s.origin, -135, 0, 24);
	gi.linkentity(other);
	Look();
	assert(combat.dangers == 2 && combat.enemy == 2);
	BotCombat_Run(bot, &combat, NULL);
	assert(abs(movement.sidemove) > 290);
	other->inuse = false;
	target->s.origin[0] = 400;
	gi.linkentity(target);
	/* A wall at x=166 blocks the direct retreat at x=190. */
	wall_up = true;
	bot->s.origin[0] = 190;
	gi.linkentity(bot);
	Look();
	memset(bot->client->pers.inventory, 0, sizeof(bot->client->pers.inventory));
	assert(!BotCombat_Select(bot, &combat));
	BotCombat_Run(bot, &combat, NULL);
	assert(abs(movement.sidemove) > 290 && !(movement.buttons & BUTTON_ATTACK));
	gi.Pmove = Pmove;
	dm_match_mode = MATCH_DEATHMATCH;
	wall_up = false;
}

static void
CheckTeamSupport(void)
{
	Start();
	BotOrders_Reset();
	sv_team_deathmatch->value = 1;
	bot->svflags |= SVF_BOT;
	edict_t *rival = Spawn(3, 345);
	edict_t *ally = Spawn(4, 295);
	rival->s.origin[1] = 110;
	ally->s.origin[1] = -125;
	gi.linkentity(rival);
	gi.linkentity(ally);
	for (int i = 1; i <= 4; ++i)
		Info_SetValueForKey(g_edicts[i].client->pers.userinfo, "skin",
			i == 1 || i == 4 ? "soldier/green" : "soldier/red");
	Look();
	assert(combat.enemy == 3);
	BotOrders_Hit(ally, target);
	BotOrders_Frame();
	assert(BotOrders_Get(bot)->role == BOT_ASSIST);
	Look();
	assert(combat.visible && combat.enemy == 2);
	wall_up = true;
	Look();
	assert(!combat.visible && !BotCombat_Select(bot, &combat));
	sv_team_deathmatch->value = 0;
	BotOrders_Reset();
}

int
main(void)
{
	game_import_t imports = {
		.bprintf = Broadcast, .dprintf = Print, .cprintf = Cprint, .centerprintf = Centerprint,
		.sound = Sound, .positioned_sound = PositionedSound, .argv = Arg, .argc = Argc,
		.configstring = Config, .modelindex = Index, .soundindex = Index, .imageindex = Index,
		.WriteByte = WriteInt, .WriteShort = WriteInt, .WriteString = WriteString,
		.WritePosition = WriteVector, .WriteDir = WriteVector,
		.unicast = Unicast, .multicast = Multicast, .linkentity = Link, .unlinkentity = Unlink,
		.trace = Trace, .pointcontents = Contents, .BoxEdicts = BoxEdicts, .Pmove = Pmove,
		.inPVS = InSet, .inPHS = InSet,
		.cvar = Cvar, .AddCommandString = QueueCommand, .TagMalloc = TagMalloc, .TagFree = free,
		.GetFrameMsec = GetFrameMsec
	};
	setvbuf(stdout, NULL, _IONBF, 0);
	ge = GetGameAPI(&imports);
	Cvar("maxclients", "4", 0);
	Cvar("deathmatch", "1", 0);
	Cvar("maxentities", "256", 0);
	Cvar("sv_match_log", "0", 0);
	ge->Init();
	CheckReacquire();
	puts("A bot keeps its reaction through a short break in sight");
	CheckStrafe();
	puts("Bots strafe for random lengths and reverse when hit");
	CheckHitFromBehind();
	puts("A bot shot from behind turns toward the shot and finds the shooter by sight");
	CheckUnexpectedContact();
	puts("Only an opponent where the hit came from gets the shorter reaction");
	CheckHearing();
	puts("Bots hear gunfire once, roughly placed, never silenced shots, notarget or impacts");
	CheckHitOutranksNoise();
	puts("A hit outranks other gunfire for a second; a new map forgets all sounds");
	CheckSurvivors();
	puts("Survivors cover allies, shoot while retreating and escape sideways without ammo");
	CheckTeamSupport();
	puts("Team bots prioritize visible attackers and respect cover");
	CheckMemoryReport();
	puts("Bot memory preserves weapon results and reports omitted threats");
	CheckServerMenu();
	puts("Menu permissions, human votes, slot reuse and map changes passed");
	return 0;
}
