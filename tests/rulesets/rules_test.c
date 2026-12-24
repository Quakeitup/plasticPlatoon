/* Host -> JSON -> game and guest progress regression. Run in a temporary cwd. */
#include "../../src/game/header/local.h"
#include "../../src/common/header/pp_json.h"
#include "../../src/common/header/blind_bags.h"
#include <unistd.h>
#include <sys/stat.h>

static const char *profile_name = "league";
static cvar_t on = {.value = 1}, collection_enabled = {.value = 1};
static edict_t players[4];
static gclient_t clients[3];
static char error[PP_RULE_ERROR], message[512];
static const char id[] = "0123456789abcdef0123456789abcdef";
static const char record[] = "progression/main/0123456789abcdef0123456789abcdef.json";

static cvar_t *
Var(const char *key, const char *def, int flags)
{
	static cvar_t vars[4];
	if (!strcmp(key, "sv_blind_bags"))
	{
		assert(!strcmp(def, "1") && flags == CVAR_LATCH);
		return &collection_enabled;
	}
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
	assert(PP_RulesPreset(&r, "standard"));
	assert(r.perks[PERK_DUAL_PISTOLS].cost == 500 && r.perks[PERK_GRENADIER].cost == 400);
	assert(r.perks[PERK_CRACKSHOT].cost == 300);
	assert(r.ultimates[ULT_MOUNTED].cost == 200 && r.ultimates[ULT_BATTLE_TANK].cost == 600);
	assert(r.ultimates[ULT_HELICOPTER].cost == 1000);
	Write("rulesets/discounts.json", "{\"ultimates\":{\"mounted\":{\"cost\":100},\"battle_tank\":{\"cost\":400}}}");
	assert(PP_RulesLoad(&loaded, ".", "discounts", error));
	assert(loaded.ultimates[ULT_MOUNTED].cost == 100 && loaded.ultimates[ULT_BATTLE_TANK].cost == 400);
	assert(loaded.ultimates[ULT_HELICOPTER].cost == 1000);
	assert(PP_RulesLoad(&loaded, ".", "infantry", error) && !loaded.ultimates_enabled);
	assert(PP_RulesLoad(&loaded, ".", "skyhook", error) && loaded.spawn_charge == 100);
	assert(loaded.zombie_spawn_charge == -1 && !loaded.zombie_recharge_seconds);
	assert(loaded.mutations_enabled && loaded.bot_mutations && loaded.mutation_slots == 2);
	assert(loaded.zombie_ultimates_enabled && loaded.bot_zombie_ultimates);
	assert(loaded.mutations[MUT_VOLATILE_SPORES].cost == 225 && loaded.zombie_ultimates[ZULT_INVISIBILITY].cost == 300);
	assert(loaded.mutations[MUT_TENTACLES].cost == 400 && loaded.zombie_ultimates[ZULT_MONSTROSITY].cost == 750);
	assert(loaded.mode_values[MR_ZOMBIE_INFECTION_SPRUES] == 10 && loaded.mode_values[MR_ZOMBIE_FIRST_BONUS] == 10);
	assert(loaded.upgrades[QM_SCAVENGER].max_tier == 5 && loaded.upgrades[QM_THICK_SKIN].costs[0] == 50);
	Write("rulesets/infected.json", "{\"mutations\":{\"bots\":false,\"slots\":1,\"leap\":{\"cost\":31}},"
		"\"zombie_ultimates\":{\"spawn_charge\":0,\"recharge_seconds\":24,\"wings\":{\"state\":\"forced\"}}}");
	assert(PP_RulesLoad(&r, ".", "infected", error));
	r.upgrades[QM_THICK_SKIN].max_tier = 2;
	r.upgrades[QM_REANIMATION].costs[1] = 123;
	r.mode_values[MR_ZOMBIE_FIRST_BONUS] = 35;
	assert(!r.bot_mutations && r.mutation_slots == 1 && r.mutations[MUT_LEAP].cost == 31);
	assert(r.zombie_spawn_charge == 0 && r.zombie_recharge_seconds == 24 && r.recharge_seconds == 200);
	assert(r.zombie_ultimates[ZULT_WINGS].state == RULE_FORCED && r.bot_zombie_ultimates);
	assert(PP_RulesSave(&r, ".", "copy", error) && PP_RulesLoad(&loaded, ".", "copy", error));
	assert(!memcmp(&loaded, &r, sizeof(r)));
	assert(PP_RulesLoad(&loaded, ".", "sharpshooters", error) && loaded.items[RI_SNIPER_ROUNDS].start == 20);
	Write("rulesets/old.json", "{\"items\":{\"quad\":{\"allowed\":true},\"shotgun\":{\"replace\":\"pack\"}}}");
	assert(PP_RulesLoad(&loaded, ".", "old", error));
	for (int i = 0; i < MR_COUNT; ++i)
		assert(loaded.mode_values[i] == pp_mode_rules[i].standard);
	Write("rulesets/modes.json", "{\"modes\":{\"zombie_health\":222,\"zombie_speed\":80,"
		"\"zombie_survival_points\":10,\"zombie_survival_sprues\":40,"
		"\"zombie_jump\":275,\"zombie_fall_damage\":40,\"ctf_away\":true,\"hill_points\":2}}");
	assert(PP_RulesLoad(&loaded, ".", "modes", error));
	assert(loaded.mode_values[MR_ZOMBIE_HEALTH] == 222 && loaded.mode_values[MR_ZOMBIE_SPEED] == 80);
	assert(loaded.mode_values[MR_ZOMBIE_SURVIVAL_POINTS] == 10 && loaded.mode_values[MR_ZOMBIE_SURVIVAL_SPRUES] == 40);
	assert(loaded.mode_values[MR_ZOMBIE_JUMP] == 275 && loaded.mode_values[MR_ZOMBIE_FALL_DAMAGE] == 40);
	assert(loaded.mode_values[MR_CTF_AWAY] && loaded.mode_values[MR_HILL_POINTS] == 2);
	assert(PP_RulesSave(&loaded, ".", "copy", error) && PP_RulesLoad(&r, ".", "copy", error));
	assert(!memcmp(&loaded, &r, sizeof(r)));
	assert(PP_RulesLoad(&loaded, ".", "old", error));
	assert(!loaded.items[RI_QUAD].allowed && !loaded.items[RI_PACK].map);
	assert(loaded.items[RI_SHOTGUN].replace == -1 && loaded.items[RI_ADRENALINE].allowed);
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
		"{\"modes\":{\"zombie_speed\":0}}", "{\"modes\":{\"zombie_jump\":501}}",
		"{\"modes\":{\"zombie_health\":1.5}}", "{\"modes\":{\"zombie_fall_damage\":-1}}",
		"{\"modes\":{\"ctf_away\":1}}", "{\"modes\":{\"unknown\":1}}",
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
		"{\"mutations\":{\"slots\":3}}", "{\"mutations\":{\"bots\":1}}",
		"{\"mutations\":{\"slots\":1,\"leap\":{\"state\":\"forced\"},\"feast\":{\"state\":\"equipped\"}}}",
		"{\"zombie_ultimates\":{\"wings\":{\"state\":\"forced\"},\"rage\":{\"state\":\"equipped\"}}}",
		"{\"zombie_ultimates\":{\"spawn_charge\":101}}", "{\"zombie_ultimates\":{\"recharge_seconds\":0}}",
		"{\"mutations\":{\"tentacles\":{\"cost\":-1}}}", "{\"zombie_ultimates\":{\"wings\":{\"state\":\"bad\"}}}",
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
	cl->loadout.owned_mutations = (1 << MUT_LEAP) | (1 << MUT_BLOAT) | (1 << MUT_TENTACLES);
	cl->loadout.preferred_mutations = (1 << MUT_LEAP) | (1 << MUT_TENTACLES);
	cl->loadout.owned_zombie_ultimates = (1 << ZULT_MONSTROSITY) | (1 << ZULT_RAGE);
	cl->loadout.preferred_zombie_ultimate = ZULT_MONSTROSITY;
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i) cl->loadout.zombie_tier[i] = i + 1;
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
	assert(cl->loadout.owned_mutations == ((1 << MUT_LEAP) | (1 << MUT_BLOAT) | (1 << MUT_TENTACLES)));
	assert(cl->loadout.preferred_mutations == ((1 << MUT_LEAP) | (1 << MUT_TENTACLES)));
	assert(cl->loadout.owned_zombie_ultimates == ((1 << ZULT_MONSTROSITY) | (1 << ZULT_RAGE)));
	assert(cl->loadout.preferred_zombie_ultimate == ZULT_MONSTROSITY);
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i) assert(cl->loadout.zombie_tier[i] == i + 1);
	/* A temporary server loadout must not be saved to the player profile. */
	pp_rules.mutations[MUT_LEAP].state = RULE_DISABLED;
	pp_rules.mutations[MUT_CARAPACE].state = RULE_EQUIPPED;
	pp_rules.zombie_ultimates[ZULT_WINGS].state = RULE_FORCED;
	QM_ApplyLoadout(cl);
	assert(cl->loadout.mutations == ((1 << MUT_CARAPACE) | (1 << MUT_TENTACLES)));
	assert(cl->loadout.zombie_ultimate == ZULT_WINGS);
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
	QM_ApplyLoadout(cl);
	assert(cl->loadout.mutations == ((1 << MUT_LEAP) | (1 << MUT_TENTACLES)));
	assert(cl->loadout.zombie_ultimate == ZULT_MONSTROSITY);
	Progress_Disconnect(&players[2]);

	/* An invalid zombie selection must not grant equipment or overwrite
	 * the saved profile with defaults. */
	char legacy[4096] = {0};
	FILE *old = fopen(record, "rb");
	assert(old && fread(legacy, 1, sizeof(legacy) - 1, old) > 0);
	fclose(old);
	char *zombie = strstr(legacy, "  \"zombie\": {");
	assert(zombie);
	char *next = strchr(zombie, '\n');
	assert(next);
	const int invalid[][4] = {
		{7, 0, 7, 0}, /* Too many equipped mutations. */
		{1, 0, 2, 0}, /* Unowned mutation. */
		{1, 0, 1, ZULT_MONSTROSITY} /* Unowned ultimate. */
	};
	for (int i = 0; i < ARRLEN(invalid); ++i)
	{
		char bad[8192];
		snprintf(bad, sizeof(bad), "%.*s  \"zombie\": {\"owned_mutations\": %d, "
			"\"owned_ultimates\": %d, \"mutations\": %d, \"ultimate\": %d},%s",
			(int)(zombie - legacy), legacy, invalid[i][0], invalid[i][1],
			invalid[i][2], invalid[i][3], next);
		Write(record, bad);
		cl = Join(2, id);
		assert(strstr(message, "unreadable"));
		assert(!cl->loadout.mutations && !cl->loadout.zombie_ultimate);
		Progress_Disconnect(&players[2]);
		struct stat state;
		assert(!stat(record, &state) && state.st_size == strlen(bad));
	}
	/* The first zombie profiles had abilities but no upgrade tracks. */
	char *tiers = strstr(zombie, ", \"thick_skin\": ");
	assert(tiers && tiers < next);
	char prior[8192];
	snprintf(prior, sizeof(prior), "%.*s},%s", (int)(tiers - legacy), legacy, next);
	Write(record, prior);
	cl = Join(2, id);
	assert(cl->loadout.preferred_zombie_ultimate == ZULT_MONSTROSITY);
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i) assert(!cl->loadout.zombie_tier[i]);
	Progress_Disconnect(&players[2]);
	snprintf(prior, sizeof(prior), "%.*s, \"reanimation\": 6},%s", (int)(tiers - legacy), legacy, next);
	Write(record, prior);
	cl = Join(2, id);
	assert(strstr(message, "unreadable"));
	Progress_Disconnect(&players[2]);
	/* Older v1 profiles lack the zombie block. Keep the human gear and
	 * wallet on their first visit to the new shop. */
	memmove(zombie, next + 1, strlen(next + 1) + 1);
	Write(record, legacy);
	cl = Join(2, id);
	assert(cl->quartermaster.progress.sprues == 101 && cl->loadout.preferred_ultimate == ULT_MEDIC);
	assert(!cl->loadout.owned_mutations && !cl->loadout.owned_zombie_ultimates);
	assert(!cl->loadout.mutations && !cl->loadout.zombie_ultimate);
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

static void
PlayerSkin(int num, char *text)
{
	Q_strlcpy(message, text, sizeof(message));
}

static void
TestBags(void)
{
	assert(Bag_Move(0, 0, 1) == 1 && Bag_Move(1, -1, 0) == BAG_COUNT);
	assert(Bag_Move(BAG_COUNT, 1, 0) == 1 && Bag_Move(BAG_COUNT, 0, 1) == 16);
	assert(Bag_Move(BAG_TOTAL + 16, 0, 1) == 16 && Bag_Move(BAG_TOTAL, 0, 1) == BAG_DONE);
	assert(Bag_Move(0, 0, -1) == BAG_WALL);
	int tiles = 0;
	for (int group = 0; group < BAG_GROUPS; ++group)
	{
		for (int col = 0; col < Bag_GroupSize(group); ++col, ++tiles)
		{
			int x, row = BAG_WALL + tiles;
			assert(Bag_Group(row, &x) == group && x == col);
			assert(Bag_Move(Bag_Move(row, -1, 0), 1, 0) == row);
			assert(Bag_Move(row, 0, -1) < row && Bag_Move(row, 0, 1) > row);
		}
	}
	assert(tiles == BAG_DROPS * BAG_SLOTS + BAG_OTHER && BAG_WALL + tiles == BAG_ARMORY);
	assert(BAG_TOTAL == 64 && BAG_TOTAL + BAG_OTHER == 125 && tiles == 173);
	for (int row = BAG_ARMORY; row < BAG_DONE; ++row)
	{
		assert(Bag_Move(Bag_Move(row, 1, 0), -1, 0) == row);
		assert(Bag_Move(Bag_Move(row, 0, -1), 0, 1) == row);
	}
	assert(Bag_Move(BAG_ARMORY, -1, 0) == BAG_ARMORY + BAG_GUN_COLS - 1);
	assert(Bag_Move(BAG_ARMORY, 0, -1) == BAG_STYLE - BAG_GUN_COLS);
	int counts[BAG_COUNT + 1] = {0};
	for (int roll = 0; roll < 100; ++roll) counts[Bag_Finish(roll)]++;
	assert(counts[1] == 25 && counts[2] == 25 && counts[3] == 15 && counts[4] == 15);
	assert(counts[5] == 7 && counts[6] == 7 && counts[7] == 5 && counts[8] == 1);
	memset(counts, 0, sizeof(counts));
	for (int roll = 0; roll < 100; ++roll) counts[Bag_SecondFinish(roll)]++;
	assert(counts[1] == 25 && counts[2] == 25 && counts[3] == 15 && counts[4] == 15);
	assert(counts[5] == 15 && counts[6] == 5 && !counts[7] && !counts[8]);
	for (int i = 0; i <= BAG_ORIGINAL; ++i) assert(Bag_Decode(Bag_Encode(i)) == i);
	assert(Bag_Decode('9') == BAG_ORIGINAL && Bag_Decode('i') == -1);
	assert(Bag_Move(BAG_STYLE, 1, 0) == BAG_STYLE+4);
	int drops[BAG_SLOTS] = {0};
	for (int i = 0; i < BAG_SLOTS; ++i) drops[i] = BAG_MASK;
	assert(Bag_RewardBits(drops, false) == BAG_HOLO_BIT);
	assert(Bag_StyleUnlocks(drops, Bag_RewardBits(drops, true)) == BAG_STYLE_MASK);
	drops[BAG_MOUNT] = BAG_ALL_DROPS ^ 1;
	assert(!Bag_RewardBits(drops, true));

	Write("rulesets/bags.json", "{\"progression\":{\"enabled\":true,\"group\":\"series\"},"
		"\"economy\":{\"starting_sprues\":250},\"items\":{\"jacket\":{\"allowed\":false}}}");
	profile_name = "bags";
	gi.configstring = PlayerSkin;
	Progress_Init();
	edict_t *player = players + 1;
	gclient_t *cl = Join(1, "local1");
	assert(Progress_BagPlayer(player));
	char status[BAG_OTHER+1];
	cl->loadout.owned_perks = 1 << PERK_PARACHUTE;
	cl->loadout.perks = cl->loadout.owned_perks;
	QM_CollectionStatus(cl, status);
	assert(strlen(status) == BAG_OTHER && status[1] == '3');
	assert(status[2] == '0'); /* Salvage needs the disabled jacket. */
	assert(status[BAG_OTHER - QM_UPGRADE_COUNT*QM_DM_TIERS + QM_ARMOR*QM_DM_TIERS] == '0');
	Join(2, "local1");
	assert(!Progress_BagPlayer(players + 2));
	dm_match_mode = MATCH_ZOMBIES;
	assert(Progress_BagPlayer(player));
	dm_match_mode = MATCH_DEATHMATCH;
	sv_team_deathmatch = &on;
	assert(Progress_BagPlayer(player));
	sv_team_deathmatch = NULL;
	quartermaster_t *shop = &cl->quartermaster;
	/* The pause action opens only the local player's collection in live play.
	 * It must not bypass gear timing, spend Sprues or hold a forced respawn. */
	cvar_t flags = {0};
	dmflags = &flags;
	player->health = 100;
	player->inuse = cl->pers.connected = true;
	assert(QM_CanCollect(player) && QM_CanShopLive(player));
	QM_Shortcut(player, "collection");
	assert(cl->respawn_shop && shop->page == QM_PAGE_BAGS && shop->row == 1);
	QM_Shortcut(player, "browse");
	assert(shop->row == BAG_WALL);
	for (int i = 0; i < BAG_SLOTS; ++i) QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert(shop->page == QM_PAGE_BAGS && !cl->gear_deferred);
	QM_Shortcut(player, "next");
	assert(shop->page == QM_PAGE_BAGS && shop->row == BAG_ARMORY);
	QM_Shortcut(player, "armory");
	assert(shop->row == BAG_WEAPON * BAG_COUNT + 1);
	QM_Shortcut(player, "armory");
	assert(shop->row == BAG_ARMORY);
	QM_Shortcut(player, "next");
	assert(shop->page == QM_PAGE_BAGS && shop->row == BAG_STYLE);
	assert(!strcmp(Progress_BagSelect(player), "Milestone locked"));
	QM_Shortcut(player, "style");
	assert(shop->row == 1);
	QM_Shortcut(player, "series");
	assert(shop->bag_series && shop->row == 1);
	QM_Shortcut(player, "unlocks");
	QM_Shortcut(player, "left");
	QM_Shortcut(player, "select");
	assert(shop->bag_series && shop->row == BAG_SECOND);
	QM_Shortcut(player, "series");
	assert(!shop->bag_series);
	QM_Shortcut(player, "style");
	QM_Shortcut(player, "next");
	assert(shop->page == QM_PAGE_BAGS && shop->row == 0);
	QM_Shortcut(player, "back");
	assert(!cl->respawn_shop && shop->progress.sprues == 250);

	/* Passing through Bags keeps the arrows on the tab strip. Entering
	 * focuses the counter without buying, including via the fire button. */
	level.intermission_state = INTERMISSION_QUARTERMASTER;
	QM_Enter(player);
	assert(shop->page == QM_PAGE_PERKS);
	QM_Shortcut(player, "left");
	assert(shop->page == QM_PAGE_BAGS);
	QM_Shortcut(player, "right");
	assert(shop->page == QM_PAGE_PERKS);
	QM_Shortcut(player, "left");
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert(shop->page == QM_PAGE_BAGS && !shop->row && shop->progress.sprues == 250);
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "right");
	assert(shop->row == 2);
	QM_Shortcut(player, "back");
	QM_Shortcut(player, "left");
	assert(shop->page == QM_PAGE_UPGRADES);
	QM_Shortcut(player, "right");
	usercmd_t input = {0};
	QM_Input(player, &input);
	input.buttons = BUTTON_ATTACK;
	QM_Input(player, &input);
	QM_Input(player, &input);
	assert(shop->page == QM_PAGE_BAGS && !shop->row && shop->progress.sprues == 250);
	const char *screens[] = {"bags", "collection", "unlocks", "armory", "style"};
	for (int i = 0; i < ARRLEN(screens); ++i)
	{
		QM_Shortcut(player, screens[i]);
		QM_Shortcut(player, "back");
		QM_Shortcut(player, "right");
		assert(shop->page == QM_PAGE_PERKS);
	}
	level.intermission_state = INTERMISSION_WAITING;
	dm_match_mode = MATCH_SURVIVAL;
	assert(QM_CanCollect(player) && QM_CanShopLive(player));
	QM_Shortcut(player, "open");
	assert(cl->respawn_shop && shop->page == QM_PAGE_PERKS);
	QM_Shortcut(player, "left");
	QM_Shortcut(player, "select");
	assert(shop->page == QM_PAGE_BAGS && !shop->row);
	QM_Shortcut(player, "back");
	QM_Shortcut(player, "right");
	assert(shop->page == QM_PAGE_PERKS && shop->progress.sprues == 250);
	QM_Shortcut(player, "close");
	player->deadflag = DEAD_DEAD;
	assert(QM_CanCollect(player) && !QM_ShopOffersRespawn(player));
	dm_match_mode = MATCH_DEATHMATCH;
	assert(QM_CanCollect(player));
	flags.value = DF_FORCE_RESPAWN;
	assert(!QM_CanCollect(player));
	player->deadflag = DEAD_NO;
	cl->resp.spectator = true;
	QM_Shortcut(player, "collection");
	assert(!QM_CanCollect(player) && !cl->respawn_shop);
	cl->resp.spectator = false;
	dmflags = NULL;
	shop->row = BAG_COUNT;
	assert(!strcmp(Progress_BagSelect(player), "Need 5 pellets"));
	shop->row = 0;
	shop->progress.sprues = 24;
	assert(!strcmp(Progress_BagSelect(player), "Need 25 Sprues"));
	shop->progress.sprues = 250;
	/* Simulate a failed commit in this private fixture. */
	const char *tmp = "progression/series/local1.json.tmp";
	assert(!mkdir(tmp, 0700));
	assert(!strcmp(Progress_BagSelect(player), "Save failed - no charge"));
	assert(!shop->row && shop->progress.sprues == 250);
	assert(!rmdir(tmp));

	assert(!strcmp(Progress_BagSelect(player), "New finish"));
	int first = shop->row - BAG_TOTAL;
	assert(first > 0 && first <= BAG_TOTAL && shop->progress.sprues == 225);
	assert(!strcmp(Progress_BagSelect(player), "Equipped") && shop->row == first);
	int paint[BAG_SLOTS] = {0};
	paint[(first-1)/BAG_COUNT] = (first-1)%BAG_COUNT + 1;
	char skin[MAX_QPATH];
	if (paint[BAG_ZOMBIE]) strcpy(skin, "soldier/red");
	else if (first > BAG_HELI * BAG_COUNT)
		Com_sprintf(skin, sizeof(skin), "soldier/bb0000%d%d%d%d0000000000000000_red",
			paint[4], paint[5], paint[6], paint[7]);
	else Com_sprintf(skin, sizeof(skin), "soldier/bb%d%d%d0_red", paint[0], paint[1], paint[2]);
	assert(!strcmp(Progress_BagSkin(player, "soldier/red"), skin));
	cl->pers.health = 100;
	Progress_BagSpawn(player);
	assert(cl->pers.health == 110);
	Progress_BagSpawn(player);
	assert(cl->pers.health == 110);
	Progress_Disconnect(player);

	player = players + 3;
	cl = Join(3, "local1");
	shop = &cl->quartermaster;
	assert(!strcmp(Progress_BagSkin(player, "soldier/red"), skin));
	assert(shop->progress.sprues == 225);
	Progress_BagSelect(player);
	cl->pers.health = 100;
	Progress_BagSpawn(player);
	assert(cl->pers.health == 100);
	level.intermissiontime = 1;
	shop->row = 0;
	Progress_BagSelect(player);
	level.intermissiontime = 0;
	Progress_NewRound();
	Progress_Begin(player);
	Progress_BagSpawn(player);
	assert(cl->pers.health == 110);
	Progress_BagSpawn(player);
	assert(cl->pers.health == 110);
	Progress_Shutdown();
	Progress_Init();
	cl = Join(1, "local1");
	assert(cl->quartermaster.progress.sprues == 175);
	assert(!strcmp(Progress_BagSkin(players + 1, "soldier/red"), skin));
	Progress_Shutdown();
	assert(!Progress_BagsEnabled());
	/* Rewrite the fixture as a pre-split paired profile, then reconnect. */
	const char *file = "progression/series/local1.json";
	FILE *fp = fopen(file, "rb");
	char text[4096] = {0};
	assert(fp && fread(text, 1, sizeof(text)-1, fp) && !fclose(fp));
	char *bags = strstr(text, "\"blind_bags\":");
	assert(bags);
	strcpy(bags, "\"blind_bags\":{\"owned\":132,\"equipped\":8,\"pellets\":10}}\n");
	Write(file, text);
	Progress_Init();
	player = players + 1;
	cl = Join(1, "local1");
	shop = &cl->quartermaster;
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/bb8800_green"));
	assert(shop->progress.sprues == 175);
	shop->row = 8;
	assert(!strcmp(Progress_BagSelect(player), "Original restored"));
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/bb0800_green"));
	shop->row = 3;
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	shop->row = 2*BAG_COUNT + 2;
	assert(!strcmp(Progress_BagSelect(player), "Crafted"));
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	shop->row = 3*BAG_COUNT + 5;
	assert(!strcmp(Progress_BagSelect(player), "Crafted"));
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	shop->row = 1;
	assert(!strcmp(Progress_BagSelect(player), "Need 5 pellets"));
	Progress_Shutdown();
	Progress_Init();
	cl = Join(1, "local1");
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/bb3820_green"));
	dm_match_mode = MATCH_ZOMBIES;
	cl->deathmatch_round.infected = true;
	assert(!strcmp(Progress_BagSkin(player, "soldier/gray"), "soldier/bb0005_gray"));
	assert(Progress_BagPlayer(player));
	shop = &cl->quartermaster;
	shop->row = 3*BAG_COUNT + 5;
	assert(!strcmp(Progress_BagSelect(player), "Original restored"));
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/gray"));
	cl->deathmatch_round.infected = false;
	sv_team_deathmatch = &on;
	assert(!strcmp(Progress_BagSkin(player, "soldier/red"), "soldier/bb0800_red"));
	int before = shop->progress.sprues;
	shop->row = 0;
	Progress_BagSelect(player);
	assert(shop->progress.sprues == before - BAG_PRICE);
	sv_team_deathmatch = NULL;
	dm_match_mode = MATCH_DEATHMATCH;
	cl->pers.health = 100;
	Progress_BagSpawn(player);
	assert(cl->pers.health == 100);
	Progress_Shutdown();

	/* Opting out never erases items or accepts user-supplied paint IDs. */
	collection_enabled.value = 0;
	Progress_Init();
	cl = Join(1, "local1");
	assert(!Progress_BagPlayer(player) && !QM_CanCollect(player));
	assert(!strcmp(Progress_BagSkin(player, "soldier/bb8800_green"), "soldier/green"));
	assert(!strcmp(Progress_BagSelect(player), "No saved profile"));
	Progress_Shutdown();
	collection_enabled.value = 1;
	Progress_Init();
	Join(1, "local1");
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/bb3820_green"));
	Progress_Shutdown();
	/* A four-slot save keeps its weapon paints and needs no second unlock on each gun. */
	strcpy(bags, "\"blind_bags\":{\"pellets\":20,\"soldier\":{\"owned\":4,\"equipped\":3},"
		"\"weapon\":{\"owned\":132,\"equipped\":8},\"tank\":{\"owned\":2,\"equipped\":2},"
		"\"zombie\":{\"owned\":16,\"equipped\":5}}}\n");
	Write(file, text);
	Progress_Init();
	cl = Join(1, "local1");
	shop = &cl->quartermaster;
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/bb3820_green"));
	before = shop->progress.sprues;
	shop->bag_series = 1;
	shop->row = 7;
	assert(!strcmp(Progress_BagSelect(player), "Finish Series 01"));
	shop->row = 8;
	assert(!strcmp(Progress_BagSelect(player), "Finish original wall"));
	shop->bag_series = 0;
	shop->row = BAG_ARMORY + 1;
	assert(!strcmp(Progress_BagSelect(player), "Unlock the weapon skin"));
	shop->row = BAG_ARMORY + 3;
	assert(!mkdir(tmp, 0700));
	assert(!strcmp(Progress_BagSelect(player), "Save failed"));
	assert(!rmdir(tmp));
	assert(Progress_ProjectilePaint(player, BAG_GUN_M9) == 8);
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	shop->row = BAG_ARMORY + 2*BAG_GUN_COLS - 1;
	assert(!strcmp(Progress_BagSelect(player), "Original restored"));
	for (int i = BAG_HELI; i < BAG_SLOTS; ++i)
	{
		shop->row = i * BAG_COUNT + 8 - (i-BAG_HELI);
		assert(!strcmp(Progress_BagSelect(player), "Crafted"));
		assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	}
	assert(shop->progress.sprues == before);
	Progress_Shutdown();
	Progress_Init();
	cl = Join(1, "local1");
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/bb382087653900000000000000_green"));
	assert(Progress_ProjectilePaint(player, BAG_GUN_M9) == 3);
	assert(Progress_ProjectilePaint(player, BAG_GUN_M16) == 0);
	assert(Progress_ProjectilePaint(player, BAG_GUN_MINE) == 8);
	cl->quartermaster.row = BAG_ARMORY + 3;
	assert(!strcmp(Progress_BagSelect(player), "Using weapon default"));
	assert(Progress_ProjectilePaint(player, BAG_GUN_M9) == 8);
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	sv_team_deathmatch = &on;
	assert(!strcmp(Progress_BagSkin(player, "soldier/red"), "soldier/bb080000653900000000000000_red"));
	sv_team_deathmatch = NULL;
	shop = &cl->quartermaster;
	shop->row = BAG_STYLE;
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	assert(Progress_BagStyle(player) == BAG_HELMET);
	shop->row = BAG_STYLE + 2;
	assert(!strcmp(Progress_BagSelect(player), "Milestone locked"));
	shop->row = 0;
	shop->bag_series = 1;
	assert(!strcmp(Progress_BagSelect(player), "New finish"));
	assert(shop->progress.sprues == before - BAG_PRICE);
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	Progress_Shutdown();
	Progress_Init();
	cl = Join(1, "local1");
	assert(Progress_BagStyle(player) == BAG_HELMET);
	assert(cl->quartermaster.progress.sprues == before - BAG_PRICE);
	Progress_Shutdown();
	/* The last classic square unlocks Holographic without any new drops.
	 * Completing the remaining offers then awards permanent Prestige. */
	strcpy(bags, "\"blind_bags\":{\"pellets\":5,\"soldier\":{\"owned\":127,\"equipped\":1},"
		"\"weapon\":{\"owned\":255,\"equipped\":2},\"tank\":{\"owned\":255,\"equipped\":0},"
		"\"zombie\":{\"owned\":255,\"equipped\":0},\"helicopter\":{\"owned\":255,\"equipped\":0},"
		"\"jeep\":{\"owned\":255,\"equipped\":0},\"parachute\":{\"owned\":255,\"equipped\":0},"
		"\"mounted\":{\"owned\":255,\"equipped\":0}}}\n");
	Write(file, text);
	Progress_Init();
	cl = Join(1, "local1");
	shop = &cl->quartermaster;
	before = shop->progress.sprues;
	shop->row = BAG_COUNT;
	assert(!strcmp(Progress_BagSelect(player), "Holographic unlocked!"));
	shop->bag_series = 1;
	shop->row = 7;
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	shop->row = 8;
	assert(!strcmp(Progress_BagSelect(player), "Finish original wall"));
	shop->row = BAG_STYLE + 6;
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	assert(Progress_BagStyle(player) == BAG_COLLECTOR);
	shop->row = BAG_STYLE + 7;
	assert(!strcmp(Progress_BagSelect(player), "Milestone locked"));
	cl->loadout.owned_perks = (1u << PERK_COUNT)-1;
	cl->loadout.owned_ultimates = (1u << ULT_COUNT)-2;
	cl->loadout.owned_mutations = (1u << MUT_COUNT)-1;
	cl->loadout.owned_zombie_ultimates = (1u << ZULT_COUNT)-2;
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i) shop->progress.tier[i] = QM_DM_TIERS;
	shop->row = BAG_ARMORY + 7;
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	shop->row = BAG_ARMORY + 8;
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	shop->row = BAG_STYLE + 7;
	assert(!strcmp(Progress_BagSelect(player), "Equipped"));
	assert(Progress_BagStyle(player) == BAG_MARSHAL);
	assert(shop->progress.sprues == before);
	Progress_Shutdown();
	Progress_Init();
	cl = Join(1, "local1");
	assert(Progress_BagStyle(player) == BAG_MARSHAL);
	assert(Progress_ProjectilePaint(player, BAG_GUN_M9) == BAG_PRESTIGE);
	assert(!strcmp(Progress_BagSkin(player, "soldier/green"), "soldier/bbg2000000h00000000000000080_green"));
	Progress_Shutdown();
	puts("Both collections, milestones, migration, crafting, odds, rollback and spawn limits passed");
}

int
main(void)
{
	TestRules();
	TestProgress();
	TestBags();
	return 0;
}
