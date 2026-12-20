/* Test-only adapter for the dedicated server. Place both teams once when
 * the round starts. A survivor stands still or pilots a helicopter, using
 * ClientThink so a tentacle can pull them or a claw can break their hull.
 * The game controls the hunters except in the scripted player-input test. */
#include "../../src/game/header/local.h"
#include <dlfcn.h>

static game_import_t engine;
static game_export_t *api;
static void (*run_frame)(void);
static edict_t *players[MAX_CLIENTS], *helicopter;
static int humans, total, elapsed, duration;
static float climb_pitch;

static void
Start(void)
{
	engine.dprintf("scenario fps=%d\n", 1000 / engine.GetFrameMsec());
	FILE *f = fopen("scenario.txt", "r");
	if (!f || fscanf(f, "%d%d%d", &humans, &total, &duration) != 3 ||
		humans < 1 || total <= humans || total > MAX_CLIENTS)
		engine.error("Invalid zombie scenario");
	int h = 0, z = humans;
	for (int i = 1; i < api->num_edicts; ++i)
	{
		edict_t *p = api->edicts + i;
		if (!p->inuse) continue;
		if (!p->client)
		{
			if (p->classname && !strcmp(p->classname, "vehicle_plastic_helicopter"))
				helicopter = p;
			continue;
		}
		int slot = p->client->deathmatch_round.infected ? z++ : h++;
		if (slot >= total) engine.error("Unexpected player in zombie scenario");
		players[slot] = p;
		engine.unlinkentity(p);
	}
	if (h != humans || z != total) engine.error("Wrong zombie team sizes");
	for (int i = 0; i < total; ++i)
	{
		edict_t *p = players[i];
		float *pos = p->s.origin;
		if (fscanf(f, "%f%f%f", &pos[0], &pos[1], &pos[2]) != 3)
			engine.error("Missing test origin");
		if (i < humans) p->svflags &= ~SVF_BOT;
		VectorClear(p->velocity);
		VectorClear(p->client->ps.pmove.delta_angles);
		VectorClear(p->client->v_angle);
		if (i >= humans)
		{
			const float *target = players[0]->s.origin;
			p->client->v_angle[YAW] = atan2f(target[1] - pos[1], target[0] - pos[0]) * 180 / M_PI;
		}
		p->groundentity = NULL;
		p->client->ps.pmove.pm_flags = 0;
		p->client->ps.pmove.pm_time = 0;
		engine.linkentity(p);
		if (engine.trace(pos, p->mins, p->maxs, pos, p, MASK_PLAYERSOLID).startsolid)
			engine.error("Blocked test origin for player %d", i);
	}
	/* Optionally drive one hunter with player commands to check aim assist. */
	if (fscanf(f, "%f", &climb_pitch) == 1)
		players[humans]->svflags &= ~SVF_BOT;
	fclose(f);
	if (helicopter)
	{
		usercmd_t board = {.msec = engine.GetFrameMsec(), .buttons = BUTTON_USE};
		api->ClientThink(players[0], &board);
		if (helicopter->activator != players[0]) engine.error("Survivor failed to board %.1f %.1f %.1f",
			helicopter->s.origin[0], helicopter->s.origin[1], helicopter->s.origin[2]);
	}
}

static void
Frame(void)
{
	int msec = engine.GetFrameMsec();
	/* SpawnEntities assigns successive client structs to the player slots.
	 * Catch a stale release before reading fields private to the game. */
	if (!total && api->edicts[2].client != api->edicts[1].client + 1)
		engine.error("Mismatched game client layout, rebuild the game module");
	if (total && elapsed < duration)
	{
		for (int i = 0; i < humans; ++i)
		{
			usercmd_t cmd = {.msec = msec};
			if (!i && helicopter)
			{
				if (helicopter->s.origin[2] < 460) cmd.upmove = 300;
				cmd.sidemove = (elapsed / 1600) % 2 ? -50 : 50;
			}
			api->ClientThink(players[i], &cmd);
		}
		if (climb_pitch)
		{
			edict_t *p = players[humans];
			usercmd_t cmd = {.msec = msec};
			cmd.angles[YAW] = ANGLE2SHORT(180);
			cmd.angles[PITCH] = ANGLE2SHORT(climb_pitch);
			if (elapsed == 200) cmd.buttons = BUTTON_USE;
			if (p->s.origin[2] > 900 && p->s.origin[0] > 132)
				cmd.forwardmove = 240;
			api->ClientThink(p, &cmd);
		}
		elapsed += msec;
	}
	run_frame();
	if (!total)
	{
		for (int i = 1; i < api->num_edicts; ++i)
		{
			edict_t *p = api->edicts + i;
			if (p->inuse && p->client && p->client->deathmatch_round.infected)
			{
				Start();
				break;
			}
		}
	}
	if (!total || elapsed % 100 || elapsed > duration) return;
	for (int i = 0; i < total; ++i)
	{
		edict_t *p = players[i];
		gclient_t *c = p->client;
		engine.dprintf("sample %d %d %d %.2f %.2f %.2f %d %.2f %d %d %d %d %u %d %d\n",
			elapsed, i, (int)(p - api->edicts) - 1, p->s.origin[0], p->s.origin[1],
			p->s.origin[2], p->health, p->velocity[2], !!p->groundentity,
			c->ps.stats[STAT_GRAPPLE_FLIGHT], !!(c->ps.pmove.pm_flags & PMF_GRAPPLING),
			c->deathmatch_round.zombie_active, Z_LifeMutations(c), !!(c->buttons & BUTTON_ATTACK),
			c->ps.stats[STAT_CLIMBING_CLAW]);
	}
	if (helicopter)
		engine.dprintf("aircraft %d %.2f %.2f %.2f %d\n", helicopter->health,
			helicopter->s.origin[0], helicopter->s.origin[1], helicopter->s.origin[2],
			helicopter->activator == players[0]);
	if (elapsed >= duration || players[0]->client->deathmatch_round.infected ||
		(helicopter && helicopter->health <= 0))
	{
		engine.dprintf("scenario done\n");
		elapsed = duration + 1;
	}
}

Q2_DLL_EXPORTED game_export_t *
GetGameAPI(game_import_t *imports)
{
	void *game = dlopen("./baseq2/game-real.so", RTLD_NOW);
	if (!game) imports->error("%s", dlerror());
	game_export_t *(*load)(game_import_t *) = dlsym(game, "GetGameAPI");
	if (!load) imports->error("%s", dlerror());
	api = load(imports);
	if (api->edict_size != sizeof(edict_t)) imports->error("Mismatched game build");
	engine = *imports;
	run_frame = api->RunFrame;
	api->RunFrame = Frame;
	return api;
}
