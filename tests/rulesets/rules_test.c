/* Host -> JSON -> game and guest progress regression. Run in a temporary cwd. */
#include "../../src/game/header/local.h"
#include "../../src/common/header/pp_json.h"
#include <unistd.h>
#include <sys/stat.h>

static const char *profile_name = "league";
static cvar_t on = {.value = 1};
static edict_t players[4];
static gclient_t clients[3];
static char error[PP_RULE_ERROR], message[512];
static const char id[] = "0123456789abcdef0123456789abcdef";
static const char record[] = "progression/main/0123456789abcdef0123456789abcdef.json";

static cvar_t *
Var(const char *key, const char *def, int flags)
{
	static cvar_t vars[4];
	int i = !strcmp(key, "fs_writedir") ? 0 : !strcmp(key, "sv_ruleset") ? 1 : 2;
	vars[i].string = (char *)(i == 0 ? "." : i == 1 ? profile_name : def);
	return &vars[i];
}

static cvar_t *Force(const char *key, char *value) { return Var(key, value, 0); }
static void Print(const char *fmt, ...) {}

static void
Tell(edict_t *ent, int level, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(message, sizeof(message), fmt, ap);
	va_end(ap);
}

static void
Write(const char *path, const char *text)
{
	FILE *fp = fopen(path, "wb");
	assert(fp && fputs(text, fp) >= 0 && !fclose(fp));
}

static void
TestRules(void)
{
	pp_rules_t r, loaded;
	assert(PP_RulesLoad(&loaded, ".", "infantry", error) && !loaded.ultimates_enabled);
	assert(PP_RulesLoad(&loaded, ".", "skyhook", error) && loaded.spawn_charge == 100);
	assert(PP_RulesLoad(&loaded, ".", "sharpshooters", error) && loaded.items[RI_SNIPER_ROUNDS].start == 20);
	for (int i = 0; pp_presets[i]; ++i)
	{
		assert(PP_RulesPreset(&r, pp_presets[i]));
		assert(PP_RulesSave(&r, ".", "copy", error));
		assert(PP_RulesLoad(&loaded, ".", "copy", error));
		assert(!memcmp(&loaded, &r, sizeof(r)));
		assert(!PP_RulesSave(&r, ".", pp_presets[i], error));
	}
	assert(!PP_RulesLoad(&loaded, ".", "../secret", error));
	const char *bad[] = {
		"[]", "{} garbage", "{\"unknown\": 0}", "{\"map_vehicles\": 3}",
		"{\"progression\":{\"group\":\"../other\"}}",
		"{\"perks\":{\"slots\":1,\"slots\":2}}",
		"{\"items\":{\"pistol\":{\"start\":0}}}",
		"{\"starting_weapon\":\"none\"}", "{\"starting_weapon\":\"not_a_weapon\"}",
		"{\"items\":{\"light_bullets\":{\"start\":0}}}",
		"{\"items\":{\"knife\":{\"replace\":\"knife\"}}}",
		"{\"items\":{\"knife\":{\"allowed\":false},\"rifle\":{\"replace\":\"knife\"}}}",
		"{\"upgrades\":{\"bandolier\":{\"costs\":[30]}}}",
		"{\"ultimates\":{\"recharge_seconds\":0}}",
		"{\"ultimates\":{\"helicopter\":{\"state\":\"forced\"},\"medic\":{\"state\":\"equipped\"}}}",
		"{\"economy\":{\"earning_percent\":1001}}", "{\"economy\":{\"starting_sprues\":0.5}}"
	};
	for (int i = 0; i < ARRLEN(bad); ++i)
	{
		Write("rulesets/invalid.json", bad[i]);
		assert(!PP_RulesLoad(&loaded, ".", "invalid", error) && error[0]);
		assert(!memcmp(&r, &loaded, sizeof(r)));
	}
	Write("rulesets/league.json", "{\"progression\":{\"enabled\":true,\"retention_days\":1},"
		"\"economy\":{\"starting_sprues\":234},\"perks\":{\"parachute\":{\"cost\":17}},"
		"\"ultimates\":{\"enabled\":false},\"upgrades\":{\"bandolier\":{\"costs\":[1,2,3,4,5]}}}");
	assert(PP_RulesLoad(&loaded, ".", "league", error));
	assert(loaded.perks[PERK_PARACHUTE].cost == 17 && loaded.upgrades[QM_BANDOLIER].costs[4] == 5);
	assert(!loaded.ultimates_enabled && loaded.items[RI_PISTOL].start && loaded.items[RI_KNIFE].start);
	assert(loaded.items[RI_LIGHT_BULLETS].start == 50);
	puts("Presets, menu serialization, sparse overrides and invalid inputs passed");
}

static gclient_t *
Join(int slot, const char *player_id)
{
	gclient_t *cl = &clients[slot - 1];
	memset(cl, 0, sizeof(*cl));
	players[slot].client = cl;
	Progress_Connect(&players[slot], player_id);
	Progress_Begin(&players[slot]);
	return cl;
}

static void
TestProgress(void)
{
	g_edicts = players;
	game.clients = clients;
	game.maxclients = 3;
	gi.cvar = Var;
	gi.cvar_forceset = Force;
	gi.dprintf = Print;
	gi.cprintf = Tell;
	deathmatch = &on;
	Progress_Init();
	gclient_t *cl = Join(1, id);
	assert(cl->quartermaster.progress.sprues == 234);
	cl->quartermaster.progress.sprues = 101;
	cl->quartermaster.progress.tier[QM_HEALTH] = 5;
	cl->loadout.owned_perks = cl->loadout.preferred_perks = 1 << PERK_PARACHUTE;
	cl->loadout.owned_ultimates = 1 << ULT_MEDIC;
	cl->loadout.preferred_ultimate = ULT_MEDIC;
	cl->loadout.perks = 1 << PERK_GRAPPLING_HOOK;
	cl->deathmatch_round.upgrades_bought = 1 << QM_HEALTH;
	cl->deathmatch_round.stats[DM_FRAGS] = 8;
	cl->deathmatch_round.stats[DM_STREAK] = 7;
	level.framenum = 100;
	Progress_Frame();
	Progress_Frame();
	Join(2, id);
	assert(strstr(message, "busy"));
	Progress_Disconnect(&players[2]);
	Progress_Disconnect(&players[1]);
	cl = Join(3, id);
	assert(cl->quartermaster.progress.sprues == 101);
	assert(cl->quartermaster.progress.tier[QM_HEALTH] == 5);
	assert(cl->loadout.owned_perks == (1 << PERK_PARACHUTE) && !cl->loadout.perks);
	assert(cl->loadout.preferred_ultimate == ULT_MEDIC && !cl->loadout.ultimate);
	assert(cl->deathmatch_round.upgrades_bought == (1 << QM_HEALTH));
	cl->deathmatch_round.stats[DM_FRAGS] = 3;
	cl->deathmatch_round.stats[DM_STREAK] = 2;
	Progress_NewRound();
	memset(&cl->deathmatch_round, 0, sizeof(cl->deathmatch_round));
	Progress_Begin(&players[3]);
	assert(!cl->deathmatch_round.upgrades_bought);
	cl->deathmatch_round.stats[DM_DEATHS] = 4;
	Progress_Shutdown();

	Progress_Init();
	cl = Join(2, id);
	Progress_Stats(&players[2]);
	assert(strstr(message, "11 frags, 4 deaths, best streak 7"));
	assert(cl->quartermaster.progress.sprues == 101);
	Progress_Disconnect(&players[2]);

	cl = Join(1, "local1");
	cl->quartermaster.progress.sprues = 55;
	cl = Join(2, "local2");
	assert(cl->quartermaster.progress.sprues == 234);
	Progress_Shutdown();
	Write("rulesets/isolated.json", "{\"progression\":{\"enabled\":true,\"group\":\"other\"}}");
	profile_name = "isolated";
	Progress_Init();
	cl = Join(1, id);
	assert(!cl->quartermaster.progress.sprues);
	Progress_Shutdown();

	profile_name = "league";
	char text[4096] = {0};
	FILE *fp = fopen(record, "rb");
	assert(fp && fread(text, 1, sizeof(text) - 1, fp) > 0);
	fclose(fp);
	char *stamp = strstr(text, "\"last_seen\": ");
	assert(stamp);
	stamp += strlen("\"last_seen\": ");
	char *comma = strchr(stamp, ',');
	assert(comma);
	*stamp = '1';
	memmove(stamp + 1, comma, strlen(comma) + 1);
	Write(record, text);
	Progress_Init();
	assert(access(record, F_OK) != 0);
	Write(record, "{malformed");
	Join(1, id);
	assert(strstr(message, "unreadable"));
	Progress_Shutdown();
	struct stat info;
	assert(!stat(record, &info) && info.st_size == 10);
	puts("Progress, concurrent access, slot changes, session grants, round limits, stats, restart, split seats, groups, expiry and damaged records passed");
}

int
main(void)
{
	TestRules();
	TestProgress();
	return 0;
}
