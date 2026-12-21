/* Match rules on the real game code (deathmatch.c, quartermaster.c, g_combat.c,
 * mission_log.c), one test function per rule. */
#include "../../src/game/header/local.h"
#include "../../src/game/header/bot_combat.h"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>

static cvar_t zero, one = {.value = 1}, empty = {.string = ""};
static cvar_t *Cvar(const char *name, const char *value, int flags)
{
	static cvar_t vars[16 + MR_COUNT];
	static char names[16 + MR_COUNT][32];
	(void)flags;
	for (int i = 0; i < ARRLEN(vars); i++)
	{
		if (!names[i][0])
		{
			Q_strlcpy(names[i], name, sizeof(names[i]));
			vars[i].name = names[i];
			vars[i].string = (char *)value;
			vars[i].value = (float)atof(value);
			return &vars[i];
		}
		if (!strcmp(names[i], name)) return &vars[i];
	}
	return &zero;
}
static int image_index(char *name) { (void)name; return 1; }
static int sound_index(char *name) { (void)name; return 1; }
static void config_string(int index, char *value) { (void)index; (void)value; }
static void write_byte(int value) { (void)value; }
static void write_short(int value) { (void)value; }
static char last_layout[1024];
static void write_string(char *value) { Q_strlcpy(last_layout, value, sizeof(last_layout)); }
static void write_position(vec3_t value) { (void)value; }
static void write_dir(vec3_t value) { (void)value; }
static void multicast(vec3_t origin, multicast_t to) { (void)origin; (void)to; }
static void unicast(edict_t *ent, qboolean reliable) { (void)ent; (void)reliable; }
static void sound(edict_t *ent, int channel, int index, float volume, float attenuation, float offset)
{
	(void)ent; (void)channel; (void)index; (void)volume; (void)attenuation; (void)offset;
}
static void cprintf(edict_t *ent, int level, const char *fmt, ...) { (void)ent; (void)level; (void)fmt; }
static void centerprintf(edict_t *ent, const char *fmt, ...) { (void)ent; (void)fmt; }
static int dprintf_calls;
static void dprintf_stub(const char *fmt, ...) { (void)fmt; dprintf_calls++; }
static void pain(edict_t *self, edict_t *other, float kick, int damage)
{
	(void)self; (void)other; (void)kick; (void)damage;
}

static void
Player(edict_t *ent, gclient_t *client)
{
	memset(ent, 0, sizeof(*ent));
	memset(client, 0, sizeof(*client));
	ent->client = client;
	ent->inuse = true;
	ent->takedamage = DAMAGE_AIM;
	ent->health = ent->max_health = 100;
	ent->pain = pain;
	client->pers.connected = true;
}

static void
Shoot(edict_t *attacker, edict_t *target, int damage)
{
	vec3_t dir = {1, 0, 0}, normal = {-1, 0, 0};

	T_Damage(target, attacker, attacker, dir, target->s.origin, normal, damage, 0,
		DAMAGE_NO_KNOCKBACK | DAMAGE_BULLET, MOD_MACHINEGUN);
}

static void
TestLocalPlaytest(edict_t *player)
{
	gclient_t *client = player->client;
	dm_loadout_t *kit = &client->loadout;
	cvar_t *enabled = Cvar("sv_test_loadout", "0", 0);
	Admin_ClientConnect(player, "\\ip\\[loopback-client1]:1");
	QM_ApplyDeathmatchUpgrades(player);
	QM_TestUltimate(player, ULT_MEDIC);
	assert(!kit->perks && !kit->ultimate);

	enabled->value = 1;
	Admin_ClientConnect(player, "\\ip\\[192.0.2.1]:26000");
	QM_ApplyDeathmatchUpgrades(player);
	QM_TestUltimate(player, ULT_MEDIC);
	assert(!kit->perks && !kit->ultimate);
	Admin_ClientConnect(player, "\\ip\\[loopback-client1]:1");
	player->svflags |= SVF_BOT;
	QM_ApplyDeathmatchUpgrades(player);
	assert(!kit->perks && !kit->ultimate);
	player->svflags &= ~SVF_BOT;

	client->pers.health = client->pers.max_health = 100;
	QM_ApplyDeathmatchUpgrades(player);
	DM_LoadoutSpawn(player);
	assert(player->health == 175 && QM_ArmorPoints(player) == 75);
	for (int i = 0; i < QM_UPGRADE_COUNT; i++)
		assert(client->quartermaster.progress.tier[i] == 5);
	assert(kit->perks == kit->owned_perks && kit->perks == (1u << PERK_COUNT) - 1);
	assert(client->pers.inventory[ITEM_INDEX(FindItem("Grappling Hook"))] == 1);
	assert(client->pers.inventory[ITEM_INDEX(FindItem("Pistol"))] == 2);
	assert(client->pers.inventory[ITEM_INDEX(FindItem("Grenades"))] == 2);
	assert(kit->ultimate == ULT_RESUPPLY && DM_UltimateReady(player));
	for (int id = 1; id < ULT_COUNT; id++)
	{
		assert(kit->owned_ultimates & (1u << id));
		client->deathmatch_round.ultimate_charge = 0;
		client->deathmatch_round.ultimate_end = level.framenum + 100;
		QM_TestUltimate(player, id);
		assert(kit->ultimate == id && DM_UltimateReady(player));
	}
	QM_TestUltimate(player, ULT_MEDIC);
	DM_UseUltimate(player);
	assert(DM_UltimateActive(player, ULT_MEDIC));
	DM_RecordDeath(player);
	client->pers.health = client->pers.max_health = 100;
	QM_ApplyDeathmatchUpgrades(player);
	assert(kit->ultimate == ULT_MEDIC && DM_UltimateReady(player));
	dm_match_mode = MATCH_ZOMBIES;
	client->deathmatch_round.infected = true;
	for (int id = 1; id < ZULT_COUNT; ++id)
	{
		QM_TestUltimate(player, id);
		assert(kit->ultimate == ULT_MEDIC && kit->zombie_ultimate == id && DM_UltimateReady(player));
	}
	QM_TestUltimate(player, ZULT_COUNT);
	assert(kit->zombie_ultimate == ZULT_MONSTROSITY);
	client->deathmatch_round.infected = false;
	dm_match_mode = MATCH_DEATHMATCH;
	enabled->value = 0;
	Admin_ClientDisconnect(player);
	puts("Local playtest unlocks, switches, respawn and isolation passed");
}

static void
TestQuartermasterRules(edict_t *player)
{
	gclient_t *client = player->client;
	dm_loadout_t *kit = &client->loadout;
	quartermaster_t *shop = &client->quartermaster;
	unsigned parachute = 1u << PERK_PARACHUTE, magnet = 1u << PERK_ITEM_MAGNET;
	unsigned forced = (1u << PERK_GRAPPLING_HOOK) | (1u << PERK_SPRUE_SPREE);
	int max_clients = game.maxclients;
	game.maxclients = 1;

	/* Purchased perks and ultimate remain saved when the server supplies
	 * another loadout. Unlock/equip/force grants do not become purchases. */
	kit->preferred_perks = kit->owned_perks = magnet;
	kit->preferred_ultimate = ULT_MEDIC;
	kit->owned_ultimates = 1u << ULT_MEDIC;
	client->pers.health = client->pers.max_health = 100;
	shop->progress.tier[QM_HEALTH] = 5;
	assert(PP_RulesPreset(&pp_rules, "air"));
	QM_ApplyDeathmatchUpgrades(player);
	DM_LoadoutSpawn(player);
	assert(kit->ultimate == ULT_HELICOPTER && !kit->perks && DM_UltimateReady(player));
	assert(kit->preferred_perks == magnet && kit->preferred_ultimate == ULT_MEDIC);
	assert(kit->owned_ultimates == (1u << ULT_MEDIC) && !QM_ShopEnabled() && QM_Frame());
	assert(player->max_health == 100 && shop->progress.tier[QM_HEALTH] == 5);
	client->deathmatch_round.ultimate_charge = 0;
	for (int i = 0; i < 149; ++i)
		DM_LoadoutFrame(player);
	assert(!DM_UltimateReady(player));
	DM_LoadoutFrame(player);
	assert(DM_UltimateReady(player));

	assert(PP_RulesPreset(&pp_rules, "hooked"));
	pp_rules.items[RI_PISTOL].allowed = false;
	pp_rules.items[RI_GRENADES].allowed = false;
	pp_rules.perks[PERK_ITEM_MAGNET].state = RULE_DISABLED;
	pp_rules.perks[PERK_PARACHUTE].state = RULE_EQUIPPED;
	pp_rules.perks[PERK_SALVAGE].state = RULE_UNLOCKED;
	pp_rules.ultimates_enabled = false;
	pp_rules.upgrades[QM_HEALTH].max_tier = 2;
	kit->initialized = false;
	QM_ApplyDeathmatchUpgrades(player);
	assert(player->max_health == 115 && shop->progress.tier[QM_HEALTH] == 5);
	assert(kit->perks == (forced | parachute) && !kit->ultimate && QM_ShopEnabled());
	QM_CreditSprues(player, 10, false);
	assert(shop->progress.sprues == 20);
	level.intermission_state = INTERMISSION_QUARTERMASTER;
	QM_Enter(player);
	assert(shop->page == QM_PAGE_PERKS && shop->row == 1 && !QM_Frame());
	assert(!strstr(last_layout, "Dual Pistols") && !strstr(last_layout, "Grenadier"));
	assert(strstr(last_layout, "FORCED") && strstr(last_layout, "qmrules 5 25505"));
	assert(strstr(last_layout, "Perks 1/2 +2"));
	QM_Shortcut(player, "select");
	assert(kit->perks == forced);
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert(kit->perks == (forced | (1u << PERK_SALVAGE)) && kit->owned_perks == magnet);
	assert(shop->progress.sprues == 20);
	QM_Shortcut(player, "down");
	assert(shop->row == 3);
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert((kit->perks & forced) == forced && strstr(shop->feedback, "Required"));
	QM_Shortcut(player, "next");
	assert(shop->page == QM_PAGE_UPGRADES);
	pp_rules.upgrades[QM_ARMOR].costs[0] = 9;
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert(shop->progress.tier[QM_ARMOR] == 1 && shop->progress.sprues == 11);
	QM_Shortcut(player, "next");
	pp_rules.perks[PERK_STICKY_BOOTS].cost = 11;
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert(!shop->progress.sprues && kit->owned_perks == (magnet | (1u << PERK_STICKY_BOOTS)));

	PP_RulesDefault(&pp_rules);
	kit->initialized = false;
	QM_Enter(player);
	assert(kit->perks == kit->owned_perks && kit->ultimate == ULT_MEDIC);
	for (int i = 1; i < ULT_COUNT; ++i)
		pp_rules.ultimates[i].cost = 99999;
	QM_Shortcut(player, "2");
	assert(!QM_Frame() && strstr(last_layout, "99999*") && strstr(last_layout, "qmrules 7 55555 "));
	pp_rules.earning_percent = 25;
	for (int i = 0; i < 8; ++i)
		QM_CreditSprues(player, 1, false);
	assert(shop->progress.sprues == 2);
	pp_rules.ultimates[ULT_RESUPPLY].cost = 2;
	QM_Shortcut(player, "select");
	assert(kit->preferred_ultimate == ULT_RESUPPLY && !shop->progress.sprues);
	QM_Shortcut(player, "3");
	QM_Shortcut(player, "down");
	pp_rules.upgrades[QM_ARMOR].costs[1] = 99999;
	assert(!QM_Frame() && strstr(last_layout, "99999*"));

	/* Specialist bots must still spend on upgrades when every equipment
	 * slot is forced and their usual favorites are unavailable. */
	Player(player, client);
	player->svflags |= SVF_BOT;
	Info_SetValueForKey(client->pers.userinfo, "personality", "sniper");
	assert(PP_RulesPreset(&pp_rules, "hooked"));
	pp_rules.forced_consumes_slot = true;
	pp_rules.ultimates[ULT_HELICOPTER].state = RULE_FORCED;
	pp_rules.upgrades[QM_BANDOLIER].costs[0] = 0;
	QM_Enter(player);
	assert(kit->perks == forced && kit->ultimate == ULT_HELICOPTER);
	assert(shop->progress.tier[QM_BANDOLIER] == 1 && !shop->progress.sprues);
	assert(!kit->owned_perks && !kit->owned_ultimates);
	PP_RulesDefault(&pp_rules);
	level.intermission_state = 0;
	game.maxclients = max_clients;
	puts("Shared purchases, server grants, filtered shop, tier caps, economy and recharge passed");
}

static void
TestZombieShopping(edict_t *player)
{
	int max_clients = game.maxclients;
	gclient_t *client = player->client;
	dm_loadout_t *kit = &client->loadout;
	quartermaster_t *shop = &client->quartermaster;
	game.maxclients = 1;
	player->svflags = 0;
	dm_match_mode = MATCH_ZOMBIES;
	level.intermission_state = INTERMISSION_QUARTERMASTER;
	PP_RulesDefault(&pp_rules);
	kit->preferred_perks = kit->owned_perks = 1u << PERK_PARACHUTE;
	kit->preferred_ultimate = ULT_HELICOPTER;
	kit->owned_ultimates = 1u << ULT_HELICOPTER;
	QM_Enter(player);
	assert(shop->page == QM_PAGE_PERKS && !QM_Frame() && strstr(last_layout, "qmrules 95 55555 "));
	QM_Shortcut(player, "2");
	assert(!QM_Frame() && strstr(last_layout, "Helicopter"));
	QM_Shortcut(player, "4");
	assert(shop->page == QM_PAGE_MUTATIONS && !QM_Frame());
	assert(strstr(last_layout, "qmmuts") && strstr(last_layout, "Unnatural Senses"));
	assert(strstr(last_layout, "qmrules 95 55555 "));
	shop->progress.sprues = 74;
	QM_Shortcut(player, "select");
	assert(shop->progress.sprues == 74 && !kit->mutations && !kit->owned_mutations);
	shop->progress.sprues = 250;
	QM_Shortcut(player, "select");
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	unsigned pair = (1u << MUT_LUNGE) | (1u << MUT_LEAP);
	assert(kit->mutations == pair && kit->owned_mutations == pair && shop->progress.sprues == 125);
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert(strstr(shop->feedback, "Unequip") && kit->mutations == pair && shop->progress.sprues == 125);
	QM_Shortcut(player, "4");
	QM_Shortcut(player, "select");
	assert(kit->mutations == (1u << MUT_LEAP));
	QM_Shortcut(player, "select");
	assert(kit->mutations == pair && shop->progress.sprues == 125);
	QM_Shortcut(player, "5");
	assert(shop->page == QM_PAGE_ZOMBIE_ULTIMATES && !QM_Frame());
	assert(strstr(last_layout, "qmzults") && strstr(last_layout, "Quantum Tunneling"));
	QM_Shortcut(player, "select");
	assert(kit->zombie_ultimate == ZULT_RAGE && shop->progress.sprues == 50);
	QM_Shortcut(player, "down");
	QM_Shortcut(player, "select");
	assert(kit->zombie_ultimate == ZULT_RAGE && shop->progress.sprues == 50);
	shop->progress.sprues += 75;
	QM_Shortcut(player, "select");
	assert(kit->zombie_ultimate == ZULT_VOMIT && !shop->progress.sprues);
	assert(kit->owned_zombie_ultimates == ((1u << ZULT_VOMIT) | (1u << ZULT_RAGE)));
	assert(kit->ultimate == ULT_HELICOPTER && kit->perks == (1u << PERK_PARACHUTE));
	client->deathmatch_round.infected = true;
	QM_Enter(player);
	assert(shop->page == QM_PAGE_MUTATIONS && !QM_Frame());
	assert(strstr(last_layout, "qmrules 95 55555 ") && strstr(last_layout, "PERKS"));
	QM_Shortcut(player, "3");
	assert(shop->page == QM_PAGE_UPGRADES);
	QM_Shortcut(player, "5");
	assert(shop->page == QM_PAGE_ZOMBIE_ULTIMATES);
	QM_Shortcut(player, "select");
	assert(kit->zombie_ultimate == ZULT_RAGE && kit->ultimate == ULT_HELICOPTER);
	QM_Shortcut(player, "next");
	assert(shop->page == QM_PAGE_ZOMBIE_UPGRADES && !QM_Frame());
	assert(strstr(last_layout, "qmzup 00000") && strstr(last_layout, "Thick Skin"));
	shop->progress.sprues = 350;
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i)
	{
		QM_Shortcut(player, "select");
		QM_Shortcut(player, "select");
		assert(kit->zombie_tier[i] == 1 && !shop->progress.tier[i]);
		assert(strstr(shop->feedback, "One tier"));
		QM_Shortcut(player, "down");
	}
	assert(shop->progress.sprues == 100);
	DM_ZombieSpawn(player);
	assert(player->max_health == DM_ModeValue(MR_ZOMBIE_HEALTH) + 5);
	byte remainder = 0;
	assert(QM_ApplyBonus(client, QM_FIELD_TRAINING, 100, &remainder) == 102);
	QM_CreditSprues(player, 100, false);
	assert(shop->progress.sprues == 202);
	memset(kit->zombie_tier, 5, sizeof(kit->zombie_tier));
	assert(QM_ZombieBonus(client, QM_SHARP_CLAWS) == 5 && QM_ZombieBonus(client, QM_REANIMATION) == 20);
	pp_rules.upgrades[QM_SHARP_CLAWS].max_tier = 2;
	assert(QM_ZombieBonus(client, QM_SHARP_CLAWS) == 2);
	client->deathmatch_round.infected = false;
	assert(!QM_ZombieBonus(client, QM_SHARP_CLAWS));
	assert(QM_ApplyBonus(client, QM_FIELD_TRAINING, 100, &remainder) == 100);
	QM_CreditSprues(player, 100, false);
	assert(shop->progress.sprues == 302);
	QM_Shortcut(player, "next");
	assert(shop->page == QM_PAGE_PERKS);
	QM_Shortcut(player, "prev");
	assert(shop->page == QM_PAGE_ZOMBIE_UPGRADES);
	QM_Shortcut(player, "prev");
	assert(shop->page == QM_PAGE_ZOMBIE_ULTIMATES);

	dm_match_mode = MATCH_DEATHMATCH;
	level.intermission_state = INTERMISSION_WAITING;
	game.maxclients = max_clients;
	puts("Zombie shopping, separate survivor gear, slot limits and tabs passed");
}

static void
TestZombieServerRules(edict_t *player)
{
	gclient_t *client = player->client;
	dm_loadout_t *kit = &client->loadout;
	quartermaster_t *shop = &client->quartermaster;
	int max_clients = game.maxclients;
	game.maxclients = 1;
	dm_match_mode = MATCH_ZOMBIES;
	level.intermission_state = INTERMISSION_QUARTERMASTER;
	PP_RulesDefault(&pp_rules);
	pp_rules.mutations[MUT_LUNGE].state = RULE_DISABLED;
	pp_rules.mutations[MUT_LEAP].cost = 13;
	pp_rules.mutations[MUT_FEAST].state = RULE_UNLOCKED;
	pp_rules.mutations[MUT_CARAPACE].state = RULE_FORCED;
	pp_rules.zombie_ultimates[ZULT_WINGS].state = RULE_FORCED;
	pp_rules.zombie_spawn_charge = 50;
	pp_rules.zombie_recharge_seconds = 2;
	client->deathmatch_round.infected = true;
	DM_ZombieSpawn(player);
	assert(Z_HasMutation(player, MUT_CARAPACE) && !kit->owned_mutations);
	assert(kit->zombie_ultimate == ZULT_WINGS && !kit->owned_zombie_ultimates);
	assert(client->deathmatch_round.ultimate_charge == DM_CHARGE_FULL / 2);
	for (int frame = 0; frame < 10; ++frame) DM_LoadoutFrame(player);
	assert(DM_UltimateReady(player));
	shop->progress.sprues = 13;
	QM_Enter(player);
	assert(shop->page == QM_PAGE_MUTATIONS && shop->row == MUT_LEAP && !QM_Frame());
	assert(!strstr(last_layout, "Lunge") && strstr(last_layout, "FORCED") && strstr(last_layout, "FREE"));
	assert(strstr(last_layout, "qmrules 79 55555 ") && strstr(last_layout, "Mutations 1/2"));
	QM_Shortcut(player, "select");
	assert(!shop->progress.sprues && kit->preferred_mutations == (1u << MUT_LEAP));
	assert(kit->owned_mutations == kit->preferred_mutations);
	QM_Shortcut(player, "select");
	shop->row = MUT_FEAST;
	QM_Shortcut(player, "select");
	assert(Z_HasMutation(player, MUT_FEAST) && !kit->preferred_mutations);
	shop->row = MUT_CARAPACE;
	QM_Shortcut(player, "select");
	assert(strstr(shop->feedback, "Required") && Z_HasMutation(player, MUT_CARAPACE));

	/* Even with both zombie tabs forced, the human kit stays editable. */
	pp_rules.mutation_slots = 1;
	kit->initialized = false;
	QM_Enter(player);
	assert(!shop->ready && kit->mutations == (1u << MUT_CARAPACE));
	assert(shop->page == QM_PAGE_PERKS && !QM_Frame() && strstr(last_layout, "qmrules 71 "));
	QM_Shortcut(player, "next");
	assert(shop->page == QM_PAGE_ULTIMATES);

	/* Bot restrictions cover granted abilities, HUD and purchases. */
	Player(player, client);
	player->svflags |= SVF_BOT;
	client->deathmatch_round.infected = true;
	pp_rules.bot_mutations = pp_rules.bot_zombie_ultimates = false;
	pp_rules.mutation_slots = 2;
	shop->progress.sprues = 100;
	DM_ZombieSpawn(player);
	client->deathmatch_round.ultimate_charge = DM_CHARGE_FULL;
	DM_LoadoutStats(player);
	assert(!Z_HasMutation(player, MUT_CARAPACE) && !DM_UltimateReady(player));
	assert(!client->ps.stats[STAT_DM_PERKS] && !client->ps.stats[STAT_DM_ULTIMATE]);
	assert(!client->pers.inventory[ITEM_INDEX(FindItem("Jacket Armor"))]);
	QM_Enter(player);
	assert(shop->ready && shop->progress.sprues == 100);
	pp_rules.bot_mutations = true;
	QM_Enter(player);
	assert(kit->mutations == ((1u << MUT_CARAPACE) | (1u << MUT_LEAP)));
	assert(shop->progress.sprues == 87 && !DM_UltimateReady(player));

	/* One allowed mutation and one ultimate at custom prices. */
	Player(player, client);
	player->svflags |= SVF_BOT;
	client->deathmatch_round.infected = true;
	PP_RulesDefault(&pp_rules);
	pp_rules.mutation_slots = 1;
	for (int i = 0; i < MUT_COUNT; ++i)
		pp_rules.mutations[i].state = i == MUT_BLOAT ? RULE_PURCHASABLE : RULE_DISABLED;
	for (int i = 1; i < ZULT_COUNT; ++i)
		pp_rules.zombie_ultimates[i].state = i == ZULT_MONSTROSITY ? RULE_PURCHASABLE : RULE_DISABLED;
	pp_rules.mutations[MUT_BLOAT].cost = 11;
	pp_rules.zombie_ultimates[ZULT_MONSTROSITY].cost = 9;
	shop->progress.sprues = 20;
	QM_Enter(player);
	assert(!shop->progress.sprues && kit->mutations == (1u << MUT_BLOAT));
	assert(kit->zombie_ultimate == ZULT_MONSTROSITY);
	PP_RulesDefault(&pp_rules);
	dm_match_mode = MATCH_DEATHMATCH;
	level.intermission_state = INTERMISSION_WAITING;
	game.maxclients = max_clients;
	puts("Zombie server grants, filtered tabs, charge settings, bot restrictions and custom costs passed");
}

static void
TestBotProgression(edict_t *bot)
{
	gclient_t *client = bot->client;
	dm_loadout_t *kit = &client->loadout;
	int *balance = &client->quartermaster.progress.sprues;
	const int modes[] = {MATCH_DEATHMATCH, MATCH_CTF, MATCH_HILL, MATCH_SURVIVAL, MATCH_ZOMBIES};
	for (int i = 0; i < ARRLEN(modes); ++i)
	{
		Player(bot, client);
		PP_RulesDefault(&pp_rules);
		dm_match_mode = modes[i];
		bot->svflags |= SVF_BOT;
		client->deathmatch_round.in_round = true;
		client->resp.enterframe = level.framenum - 1;
		*balance = 75;
		QM_ApplyDeathmatchUpgrades(bot);
		assert(!*balance && kit->ultimate == ULT_RESUPPLY && kit->perks == (1u << PERK_ITEM_MAGNET));
		QM_CreditSprues(bot, 50, false);
		QM_ApplyDeathmatchUpgrades(bot);
		assert(client->deathmatch_round.upgrades_bought == (1u << QM_HEALTH));
		assert(!*balance && kit->ultimate == ULT_RESUPPLY);

		/* A new personality can replace an existing kit. The Grenadier
		 * saves for discounted Air Support even with other offers in reach. */
		Info_SetValueForKey(client->pers.userinfo, "personality", "grenadier");
		pp_rules.ultimates[ULT_AIR_SUPPORT].cost = 420;
		pp_rules.ultimates[ULT_HELICOPTER].cost = 20;
		QM_CreditSprues(bot, 400, false);
		QM_ApplyDeathmatchUpgrades(bot);
		DM_LoadoutSpawn(bot);
		assert(!*balance && kit->ultimate == ULT_RESUPPLY);
		assert(kit->perks == ((1u << PERK_GRENADIER) | (1u << PERK_ITEM_MAGNET)));
		assert(client->pers.inventory[ITEM_INDEX(FindItem("Grenades"))] == 2);
		QM_CreditSprues(bot, 419, false);
		QM_ApplyDeathmatchUpgrades(bot);
		assert(*balance == 419 && kit->ultimate == ULT_RESUPPLY);
		QM_CreditSprues(bot, 1, false);
		QM_ApplyDeathmatchUpgrades(bot);
		assert(!*balance && kit->ultimate == ULT_AIR_SUPPORT);
		QM_CreditSprues(bot, 175, false);
		QM_ApplyDeathmatchUpgrades(bot);
		assert(!*balance && kit->perks == ((1u << PERK_GRENADIER) | (1u << PERK_STRAPPED)));
		assert(kit->owned_perks == (kit->perks | (1u << PERK_ITEM_MAGNET)));
		assert(kit->owned_ultimates == ((1u << ULT_RESUPPLY) | (1u << ULT_AIR_SUPPORT)));
	}
	dm_match_mode = MATCH_DEATHMATCH;
	PP_RulesDefault(&pp_rules);
	puts("Bots upgrade at spawn across all competitive modes, honoring discounts and personality changes");
}

static void
TestZombieBotShopping(edict_t *bot)
{
	int max_clients = game.maxclients;
	gclient_t *client = bot->client;
	dm_loadout_t *kit = &client->loadout;
	quartermaster_t *shop = &client->quartermaster;
	int *wallet = &shop->progress.sprues;
	game.maxclients = 2;
	dm_match_mode = MATCH_ZOMBIES;
	level.intermission_state = INTERMISSION_QUARTERMASTER;
	bot->svflags |= SVF_BOT;

	/* Regular slot 1 saves for Rage, Clawed Feet and Toxic Fumes. */
	QM_Enter(bot);
	assert(shop->ready && !kit->mutations && !kit->zombie_ultimate);
	*wallet = 100;
	QM_Enter(bot);
	assert(*wallet == 25 && !kit->mutations && kit->zombie_ultimate == ZULT_RAGE);
	*wallet += 75;
	QM_Enter(bot);
	assert(!*wallet && kit->mutations == (1u << MUT_TOXIC_FUMES));
	*wallet = 175;
	QM_Enter(bot);
	unsigned pair = (1u << MUT_CLAWED_FEET) | (1u << MUT_TOXIC_FUMES);
	assert(!*wallet && kit->mutations == pair);
	*wallet = 450;
	QM_Enter(bot);
	assert(kit->perks == (1u << PERK_GRAPPLING_HOOK) && kit->ultimate == ULT_MOUNTED);
	assert(!*wallet && kit->mutations == pair && kit->zombie_ultimate == ZULT_RAGE);

	/* A large wallet must not trigger a tour through every higher tier. */
	client->deathmatch_round.infected = client->deathmatch_round.in_round = true;
	*wallet = 3000;
	QM_Enter(bot);
	DM_ZombieSpawn(bot);
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i) assert(kit->zombie_tier[i] == 1);
	assert(*wallet == 2750 && kit->owned_mutations == pair);
	assert(kit->owned_zombie_ultimates == (1u << ZULT_RAGE));

	/* An actual change of personality does replace the old kit. */
	Info_SetValueForKey(client->pers.userinfo, "personality", "grenadier");
	DM_ZombieSpawn(bot);
	assert(*wallet == 1725 && kit->zombie_ultimate == ZULT_MONSTROSITY);
	assert(kit->mutations == ((1u << MUT_LEAP) | (1u << MUT_VOLATILE_SPORES)));
	assert(client->deathmatch_round.spores == 1);
	DM_ZombieSpawn(bot);
	assert(*wallet == 1725 && client->deathmatch_round.spores == 1);
	dm_match_mode = MATCH_DEATHMATCH;
	level.intermission_state = INTERMISSION_WAITING;
	game.maxclients = max_clients;
	puts("Survivor shopping, stable zombie targets and personality changes passed");
}

static void
TestZombieBotSpawnShopping(edict_t *bot)
{
	gclient_t *client = bot->client;
	dm_loadout_t *kit = &client->loadout;
	int *wallet = &client->quartermaster.progress.sprues;
	dm_match_mode = MATCH_ZOMBIES;
	PP_RulesDefault(&pp_rules);
	pp_rules.zombie_spawn_charge = 100;
	bot->svflags |= SVF_BOT;
	client->deathmatch_round.in_round = client->deathmatch_round.infected = true;

	/* Slot 2 saves for Invisibility across lives and survivor spawns. */
	*wallet = 299;
	DM_ZombieSpawn(bot);
	assert(*wallet == 299 && !kit->zombie_ultimate && !kit->mutations);
	client->deathmatch_round.infected = false;
	client->resp.enterframe = level.framenum - 1;
	QM_ApplyDeathmatchUpgrades(bot);
	assert(*wallet == 299 && !kit->perks && !kit->ultimate);
	client->deathmatch_round.infected = true;
	QM_CreditSprues(bot, 1, true);
	assert(*wallet == 300 && !DM_UltimateReady(bot));
	DM_ZombieSpawn(bot);
	assert(!*wallet && kit->zombie_ultimate == ZULT_INVISIBILITY && DM_UltimateReady(bot));
	DM_UseUltimate(bot);
	assert(Z_Active(bot, ZULT_INVISIBILITY));
	QM_CreditSprues(bot, 525, false);
	DM_ZombieSpawn(bot);
	assert(!*wallet && Z_HasMutation(bot, MUT_FEAST) && Z_HasMutation(bot, MUT_TENTACLES));
	assert(kit->owned_zombie_ultimates == (1u << ZULT_INVISIBILITY));
	QM_CreditSprues(bot, 500, false);
	DM_ZombieSpawn(bot);
	assert(*wallet == 250 && kit->zombie_ultimate == ZULT_INVISIBILITY && DM_UltimateReady(bot));

	/* The next kit specializes in flight. Keep enough for Wings even on a
	 * tight budget, and apply the spawn charge to the new purchase. */
	Player(bot, client);
	bot->svflags |= SVF_BOT;
	client->deathmatch_round.in_round = client->deathmatch_round.infected = true;
	pp_rules.zombie_ultimates[ZULT_VOMIT].state = RULE_DISABLED;
	*wallet = 350;
	DM_ZombieSpawn(bot);
	assert(!*wallet && kit->zombie_ultimate == ZULT_WINGS && DM_UltimateReady(bot));
	DM_UseUltimate(bot);
	assert(Z_Active(bot, ZULT_WINGS));
	pp_rules.zombie_ultimates[ZULT_VOMIT].state = RULE_PURCHASABLE;

	/* Honor the host's opening equipment and access switches even if a
	 * different plan is affordable. A free unlock can fill the last slot. */
	Player(bot, client);
	bot->svflags |= SVF_BOT;
	client->deathmatch_round.in_round = client->deathmatch_round.infected = true;
	pp_rules.mutations[MUT_CLAWED_FEET].state = RULE_EQUIPPED;
	pp_rules.mutations[MUT_FEAST].state = RULE_UNLOCKED;
	pp_rules.zombie_ultimates[ZULT_WINGS].state = RULE_EQUIPPED;
	pp_rules.bot_mutations = pp_rules.bot_zombie_ultimates = false;
	*wallet = 700;
	DM_ZombieSpawn(bot);
	assert(*wallet == 700 && !Z_HasMutation(bot, MUT_CLAWED_FEET) && !DM_UltimateReady(bot));
	pp_rules.bot_mutations = pp_rules.bot_zombie_ultimates = true;
	DM_ZombieSpawn(bot);
	assert(*wallet == 700 && !kit->owned_mutations && !kit->owned_zombie_ultimates);
	assert(Z_HasMutation(bot, MUT_CLAWED_FEET) && Z_HasMutation(bot, MUT_FEAST));
	assert(kit->zombie_ultimate == ZULT_WINGS && DM_UltimateReady(bot));
	DM_ZombieSpawn(bot);
	assert(!*wallet && kit->zombie_ultimate == ZULT_INVISIBILITY);
	assert(Z_HasMutation(bot, MUT_TENTACLES) && Z_HasMutation(bot, MUT_FEAST));
	PP_RulesDefault(&pp_rules);
	dm_match_mode = MATCH_DEATHMATCH;
	puts("Infected bot spawn purchases, live earnings, flight, grants and bot restrictions passed");
}

static void
TestBounty(edict_t *killer, edict_t *victim)
{
	quartermaster_progress_t *wallet = &killer->client->quartermaster.progress;

	victim->client->deathmatch_round.streak = 3;
	DM_RecordDeath(victim);
	assert(victim->client->deathmatch_round.streak == 0);
	assert(victim->client->deathmatch_round.ended_streak == 3);

	/* First frag of the killer's life: 5, plus 3 kills x 2 for the bounty. */
	wallet->sprues = 0;
	DM_RewardFrag(killer, victim);
	assert(wallet->sprues == 11);

	/* No streak, no bounty; the killer's own streak still grows the base. */
	DM_RecordDeath(victim);
	DM_RewardFrag(killer, victim);
	assert(wallet->sprues == 11 + 6);

	Cvar("sv_streak_bounty", "", 0)->value = 0;
	victim->client->deathmatch_round.streak = 4;
	DM_RecordDeath(victim);
	DM_RewardFrag(killer, victim);
	assert(wallet->sprues == 17 + 7);
	Cvar("sv_streak_bounty", "", 0)->value = 2;
	puts("Streak bounty passed");
}

static void
TestOneTierPerRound(edict_t *player)
{
	quartermaster_t *shop = &player->client->quartermaster;
	const usercmd_t release = {0}, buy = {.buttons = BUTTON_ATTACK};

	level.intermission_state = INTERMISSION_QUARTERMASTER;
	shop->progress.sprues = 5000;
	QM_Enter(player);
	QM_Shortcut(player, "3"); /* Upgrades, first row */
	QM_Input(player, &release);
	QM_Input(player, &buy);
	assert(shop->progress.tier[0] == 1);
	QM_Input(player, &release);
	QM_Input(player, &buy);
	assert(shop->progress.tier[0] == 1); /* refused: one tier per round */
	QM_Shortcut(player, "down");
	QM_Input(player, &release);
	QM_Input(player, &buy);
	assert(shop->progress.tier[1] == 1); /* another track is fine */

	InitClientResp(player->client); /* next round */
	QM_Enter(player);
	QM_Shortcut(player, "3");
	QM_Input(player, &release);
	QM_Input(player, &buy);
	assert(shop->progress.tier[0] == 2);
	level.intermission_state = 0;
	puts("One upgrade tier per track per deathmatch round passed");
}

static void
TestBotShopping(edict_t *bot)
{
	/* Keep the slot fixed so only the personality can change these purchases.
	 * Each budget covers one preferred perk, one ultimate and one tier. */
	static const struct
	{
		const char *style;
		int budget, first, second, ultimate, upgrade;
	} choices[] = {
		{"rusher",     500, PERK_STICKY_BOOTS, PERK_STRAPPED,       ULT_ULTRASPEED,  QM_HEALTH},
		{"sniper",     550, PERK_CRACKSHOT,    PERK_GRAPPLING_HOOK, ULT_MOUNTED,     QM_BANDOLIER},
		{"grenadier", 1200, PERK_GRENADIER,    PERK_STRAPPED,       ULT_AIR_SUPPORT, QM_BANDOLIER},
		{"cautious",   325, PERK_SALVAGE,      PERK_ITEM_MAGNET,    ULT_MEDIC,       QM_ARMOR},
		{"hunter",    1050, PERK_DUAL_PISTOLS, PERK_GRAPPLING_HOOK, ULT_POWER_SURGE, QM_BANDOLIER},
		{"recruit",    300, PERK_ITEM_MAGNET,  PERK_PARACHUTE,      ULT_HARD_SHELL,  QM_HEALTH}
	};
	gclient_t *client = bot->client;
	quartermaster_progress_t *wallet = &client->quartermaster.progress;
	dm_loadout_t *kit = &client->loadout;

	for (size_t i = 0; i < ARRLEN(choices); ++i)
	{
		unsigned first = 1u << choices[i].first;
		unsigned pair = first | (1u << choices[i].second);
		Player(bot, client);
		bot->svflags |= SVF_BOT;
		Info_SetValueForKey(client->pers.userinfo, "personality", choices[i].style);
		wallet->sprues = choices[i].budget;
		QM_Enter(bot);
		assert(client->quartermaster.ready && wallet->sprues == 0);
		assert(kit->perks == first && kit->owned_perks == first);
		assert(kit->ultimate == choices[i].ultimate && kit->owned_ultimates == (1u << kit->ultimate));
		assert(wallet->tier[choices[i].upgrade] == 1);

		/* Large windfalls must never displace a favorite or bypass tier caps. */
		for (int visit = 1; visit <= 30; ++visit)
		{
			wallet->sprues += visit <= 25 ? 50 : 5000;
			quartermaster_progress_t before = *wallet;
			InitClientResp(client);
			QM_Enter(bot);
			assert(client->quartermaster.ready && wallet->sprues >= 0 && wallet->sprues <= before.sprues);
			assert(kit->ultimate == choices[i].ultimate);
			assert(kit->owned_ultimates == (1u << kit->ultimate));
			assert(kit->perks == kit->owned_perks && !(kit->perks & ~pair));
			if (visit >= 25)
				assert(kit->perks == pair);
			for (int track = 0; track < QM_UPGRADE_COUNT; ++track)
				assert(wallet->tier[track] <= 5 && wallet->tier[track] <= before.tier[track] + 1);
		}
		assert(wallet->tier[choices[i].upgrade] == 5);
		assert(wallet->tier[QM_FIELD_TRAINING] == 5);
	}

	/* Starting broke, a sniper can bank small payouts for the whole kit
	 * (300 + 250 + 200) and a Bandolier tier (50). */
	Player(bot, client);
	bot->svflags |= SVF_BOT;
	Info_SetValueForKey(client->pers.userinfo, "personality", "sniper");
	for (int visit = 0; visit < 32; ++visit)
	{
		wallet->sprues += 25;
		InitClientResp(client);
		QM_Enter(bot);
	}
	assert(!wallet->sprues && wallet->tier[QM_BANDOLIER] == 1);
	assert(kit->perks == ((1u << PERK_CRACKSHOT) | (1u << PERK_GRAPPLING_HOOK)));
	assert(kit->ultimate == ULT_MOUNTED);
	wallet->sprues += 150;
	InitClientResp(client);
	QM_Enter(bot);
	assert(!wallet->sprues && wallet->tier[QM_ARMOR] == 1 && kit->ultimate == ULT_MOUNTED);
	assert(kit->owned_ultimates == (1u << ULT_MOUNTED));

	/* A cheaper second choice can go first. Replace the expensive
	 * nonfavorite only when both preferred perks can be equipped. */
	Player(bot, client);
	bot->svflags |= SVF_BOT;
	Info_SetValueForKey(client->pers.userinfo, "personality", "Cautious");
	wallet->sprues = 50;
	QM_Enter(bot);
	assert(!wallet->sprues && kit->perks == (1u << PERK_ITEM_MAGNET));
	kit->perks |= 1u << PERK_CRACKSHOT;
	kit->owned_perks = kit->perks;
	kit->owned_ultimates = 1u << ULT_MEDIC;
	wallet->sprues = 24;
	QM_Enter(bot);
	assert(kit->perks == kit->owned_perks && kit->ultimate == ULT_MEDIC && wallet->sprues == 24);
	wallet->sprues += 26;
	QM_Enter(bot);
	assert(!wallet->sprues && wallet->tier[QM_ARMOR] == 1);
	wallet->sprues += 125;
	QM_Enter(bot);
	assert(!wallet->sprues && kit->perks == ((1u << PERK_ITEM_MAGNET) | (1u << PERK_SALVAGE)));
	assert(kit->owned_perks == (kit->perks | (1u << PERK_CRACKSHOT)));

	/* Small payouts on separate lives used to fund every equipment
	 * replacement before a regular bot bought its first upgrade. */
	Player(bot, client);
	bot->svflags |= SVF_BOT;
	for (int visit = 0; visit < 5; ++visit)
	{
		wallet->sprues += 25;
		QM_Enter(bot);
	}
	assert(kit->perks == (1u << PERK_ITEM_MAGNET) && kit->ultimate == ULT_RESUPPLY);
	assert(!wallet->sprues && wallet->tier[QM_HEALTH] == 1);
	wallet->sprues += 50;
	QM_Enter(bot);
	assert(wallet->sprues == 50 && kit->ultimate == ULT_RESUPPLY);
	assert(client->deathmatch_round.upgrades_bought == (1u << QM_HEALTH));
	InitClientResp(client);
	wallet->sprues += 249;
	QM_Enter(bot);
	assert(wallet->sprues == 299 && !client->deathmatch_round.upgrades_bought);
	wallet->sprues += 1;
	QM_Enter(bot);
	assert(!wallet->sprues && kit->perks == ((1u << PERK_ITEM_MAGNET) | (1u << PERK_CRACKSHOT)));
	wallet->sprues += 50;
	QM_Enter(bot);
	assert(!wallet->sprues && wallet->tier[QM_ARMOR] == 1);

	/* A single slot keeps the first allowed favorite, and disabled
	 * targets fall back to a stable choice even when upgrades are free. */
	Player(bot, client);
	bot->svflags |= SVF_BOT;
	Info_SetValueForKey(client->pers.userinfo, "personality", "sniper");
	pp_rules.perk_slots = 1;
	pp_rules.perks[PERK_CRACKSHOT].state = RULE_DISABLED;
	pp_rules.ultimates[ULT_MOUNTED].state = RULE_DISABLED;
	pp_rules.upgrades[QM_BANDOLIER].max_tier = 0;
	pp_rules.upgrades[QM_ARMOR].costs[0] = 0;
	wallet->sprues = 25;
	QM_Enter(bot);
	assert(kit->ultimate == ULT_RESUPPLY && !kit->perks && wallet->tier[QM_ARMOR] == 1);
	for (int i = 0; i < 5; ++i)
	{
		InitClientResp(client);
		wallet->sprues += 50;
		QM_Enter(bot);
	}
	assert(!wallet->sprues && kit->perks == (1u << PERK_GRAPPLING_HOOK));
	assert(kit->ultimate == ULT_RESUPPLY && !wallet->tier[QM_BANDOLIER]);
	PP_RulesDefault(&pp_rules);

	/* Server requirements consume the first slot. A free favorite in
	 * the remaining slot must stay equipped even on a large payout. */
	Player(bot, client);
	bot->svflags |= SVF_BOT;
	Info_SetValueForKey(client->pers.userinfo, "personality", "rusher");
	pp_rules.perks[PERK_PARACHUTE].state = RULE_FORCED;
	pp_rules.perks[PERK_STICKY_BOOTS].state = RULE_UNLOCKED;
	pp_rules.ultimates[ULT_MEDIC].state = RULE_FORCED;
	wallet->sprues = 5000;
	for (int visit = 0; visit < 2; ++visit)
	{
		InitClientResp(client);
		QM_Enter(bot);
		assert(kit->perks == ((1u << PERK_PARACHUTE) | (1u << PERK_STICKY_BOOTS)));
		assert(kit->ultimate == ULT_MEDIC && !kit->owned_perks && !kit->owned_ultimates);
		assert(wallet->tier[QM_HEALTH] == visit + 1);
	}
	PP_RulesDefault(&pp_rules);

	const char *defaults[] = {"", "regular", "unknown"};
	for (size_t i = 0; i < ARRLEN(defaults); ++i)
	{
		Player(bot, client);
		bot->svflags |= SVF_BOT;
		Info_SetValueForKey(client->pers.userinfo, "personality", defaults[i]);
		wallet->sprues = 125;
		QM_Enter(bot);
		assert(kit->perks == (1u << PERK_ITEM_MAGNET) && kit->ultimate == ULT_RESUPPLY);
		assert(wallet->tier[QM_HEALTH] == 1 && !wallet->sprues);
	}
	puts("Bot personality purchases, saving, equipment limits and regular fallback passed");
}

/* A small target on a plane in front of a player looking along +X. */
static vec3_t knife_target;
static qboolean knife_blocked;
static trace_t
KnifeTrace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end, edict_t *pass, int mask)
{
	trace_t tr = {.fraction = 1};
	assert(mask == MASK_SHOT && pass == &g_edicts[1]);
	if (knife_blocked)
		return (trace_t){.fraction = .25f, .ent = world};
	if (end[0] <= knife_target[0]) return tr;
	float fraction = knife_target[0] / end[0];
	VectorScale(end, fraction, tr.endpos);
	if (fabsf(tr.endpos[1] - knife_target[1]) < 10 && fabsf(tr.endpos[2] - knife_target[2]) < 10)
	{
		tr.fraction = fraction;
		tr.ent = &g_edicts[2];
	}
	return tr;
}

static void
TestKnifeSwings(edict_t *player, edict_t *target)
{
	const vec3_t points[] = {{72,0,0}, {63,24,0}, {63,0,-20}, {82,0,0}, {60,0,0}};
	gi.trace = KnifeTrace;
	player->s.modelindex = 255;
	gitem_t *knife = player->client->pers.weapon = FindItem("Knife");
	for (int swing = 0; swing < 3; ++swing)
	{
		for (int i = 0; i < ARRLEN(points); ++i)
		{
			knife_blocked = i == 4;
			VectorCopy(points[i], knife_target);
			target->health = 100;
			player->client->weaponstate = WEAPON_FIRING;
			player->client->ps.gunframe = 2 + 6 * swing;
			knife->weaponthink(player);
			assert(target->health == (i < 3 ? 60 : 100));
		}
	}
	gi.trace = NULL;
	puts("All knife animations have extended reach, horizontal and vertical tolerance, and respect cover");
}

static void
KnifeDeath(edict_t *self, edict_t *inflictor, edict_t *attacker, int damage, vec3_t point)
{
	self->deadflag = DEAD_DEAD;
}

static void
TestZombieClaws(edict_t *zombie, edict_t *human)
{
	vec3_t dir = {1, 0, 0}, normal = {-1, 0, 0};

	dm_match_mode = MATCH_ZOMBIES;
	zombie->client->deathmatch_round.infected = true;
	zombie->client->deathmatch_round.in_round = human->client->deathmatch_round.in_round = true;
	human->die = KnifeDeath;
	human->health = 200;
	human->client->pers.inventory[ITEM_INDEX(FindItem("Body Armor"))] = 150;
	human->client->spawn_protect_framenum = level.framenum + 1;
	T_Damage(human, zombie, zombie, dir, human->s.origin, normal, 10, 0,
		DAMAGE_NO_KNOCKBACK, MOD_CLAWS);
	assert(human->health == 200);
	human->client->spawn_protect_framenum = 0;
	T_Damage(human, zombie, zombie, dir, human->s.origin, normal, 10, 0,
		DAMAGE_NO_KNOCKBACK, MOD_CLAWS);
	assert(human->health > 190 && human->health < 200 && !human->deadflag);
	int saved = level.framenum;
	gi.trace = KnifeTrace;
	knife_blocked = false;
	VectorSet(knife_target, 64, 0, 0);
	memset(human->client->pers.inventory, 0, sizeof(human->client->pers.inventory));
	human->health = 1000;
	zombie->client->loadout.mutations = 1 << MUT_LUNGE;
	zombie->client->buttons = BUTTON_ATTACK;
	zombie->client->pers.weapon = FindItem("Claws");
	deathmatch_round_t *r = &zombie->client->deathmatch_round;
	Weapon_Claws(zombie);
	assert(human->health == 955 && meansOfDeath == MOD_CLAWS);
	level.framenum += 3;
	Weapon_Claws(zombie);
	assert(human->health == 865 && meansOfDeath == MOD_LUNGE);
	/* The same victim cannot take a second hit during the dash. */
	++level.framenum;
	Weapon_Claws(zombie);
	assert(human->health == 865);
	level.framenum += 20;
	r->zombie_active = ZULT_MONSTROSITY;
	r->ultimate_end = level.framenum + 600;
	zombie->client->loadout.mutations = 0;
	VectorSet(knife_target, 100, 0, 0);
	Weapon_Claws(zombie);
	assert(human->health == 735 && meansOfDeath == MOD_PUNCH);
	knife_blocked = true;
	level.framenum += 6;
	Weapon_Claws(zombie);
	assert(human->health == 735);
	r->zombie_active = ZULT_RAGE;
	level.framenum += 10;
	knife_blocked = false;
	VectorSet(knife_target, 64, 0, 0);
	for (int i = 0; i < 20; ++i, ++level.framenum) Weapon_Claws(zombie);
	assert(human->health == 735 - 7 * 45);
	level.framenum = saved;
	gi.trace = NULL;
	dm_match_mode = MATCH_DEATHMATCH;
	puts("Claws, lunge damage, punch reach, cover, Rage timing and armor passed");
}

static void
TestSpawnProtection(edict_t *shooter, edict_t *target)
{
	level.framenum = 100;
	target->health = 100;
	target->client->spawn_protect_framenum = 115;
	assert(DM_SpawnProtected(target));
	Shoot(shooter, target, 30);
	assert(target->health == 100);
	Shoot(target, target, 10); /* own splash still hurts */
	assert(target->health == 90);
	level.framenum = 115;
	Shoot(shooter, target, 30);
	assert(target->health == 60);
	puts("Spawn protection passed");
}

static qboolean cover;
static trace_t
Sight(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end, edict_t *pass, int mask)
{
	return (trace_t){.fraction = cover ? .5f : 1.f};
}

static void
Charge(edict_t *ent, int ultimate)
{
	ent->client->loadout.ultimate = ultimate;
	ent->client->deathmatch_round.ultimate_end = 0;
	ent->client->deathmatch_round.ultimate_charge = 1200;
	assert(DM_UltimateReady(ent));
}

static void
TestLoadout(edict_t *bot, edict_t *foe, edict_t *ally)
{
	static cvar_t teams = {.value = DF_SKINTEAMS};
	gclient_t *client = bot->client;
	int *stock = client->pers.inventory;
	bot_combat_t fight = {.visible = true, .enemy = 2, .distance = 112,
		.react_frame = level.framenum + 1};
	game.maxclients = 3;
	gi.trace = Sight;
	dmflags = &teams;
	sv_team_deathmatch = &one;
	bot->svflags |= SVF_BOT;
	Info_SetValueForKey(client->pers.userinfo, "skin", "soldier/green");
	Info_SetValueForKey(foe->client->pers.userinfo, "skin", "soldier/red");
	Info_SetValueForKey(ally->client->pers.userinfo, "skin", "soldier/green");
	foe->s.origin[0] = ally->s.origin[1] = 112;
	foe->mass = 200;
	foe->movetype = MOVETYPE_WALK;
	client->loadout.perks = 1 << PERK_SALVAGE;
	DM_RewardFrag(bot, foe);
	assert(QM_ArmorPoints(bot) == 15);
	int armor = ArmorIndex(bot);
	int cap = ((gitem_armor_t *)itemlist[armor].info)->max_count;
	stock[armor] = cap - 5;
	DM_RewardFrag(bot, foe);
	assert(stock[armor] == cap);
	stock[armor] = cap + 2;
	DM_RewardFrag(bot, foe);
	assert(stock[armor] == cap + 2);
	stock[armor] = 0;
	bot->health = 0;
	DM_RewardFrag(bot, foe);
	assert(!QM_ArmorPoints(bot));
	bot->health = 100;

	Charge(bot, ULT_HARD_SHELL);
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateReady(bot)); /* Normal reaction delay still applies. */
	level.framenum++;
	BotCombat_UseUltimate(bot, &fight);
	DM_LoadoutStats(bot);
	assert(client->ps.stats[STAT_DM_CHARGE] == -15);
	Shoot(foe, bot, 20);
	assert(bot->health == 88);
	Charge(foe, ULT_POWER_SURGE);
	DM_UseUltimate(foe);
	Shoot(foe, bot, 20);
	assert(bot->health == 70); /* Both modifiers before armor. */
	level.framenum += 150;
	Shoot(foe, bot, 20);
	assert(bot->health == 50 && !DM_UltimateActive(bot, ULT_HARD_SHELL));

	gitem_t *pistol = FindItem("Pistol");
	client->pers.weapon = pistol;
	stock[ITEM_INDEX(pistol)] = 1;
	int ammo = ITEM_INDEX(FindItem(pistol->ammo));
	stock[ammo] = 50;
	Charge(bot, ULT_POWER_SURGE);
	fight.visible = false;
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateReady(bot));
	fight.visible = true;
	BotCombat_UseUltimate(bot, &fight);
	Shoot(bot, foe, 20);
	Shoot(bot, ally, 20);
	Shoot(bot, bot, 10);
	assert(foe->health == 70 && ally->health == 80 && bot->health == 40);

	Charge(bot, ULT_SHOCKWAVE);
	cover = true;
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateReady(bot));
	cover = false;
	foe->client->spawn_protect_framenum = level.framenum + 1;
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateReady(bot));
	level.framenum++;
	foe->s.origin[0] = 260;
	assert(!DM_ShockwaveTarget(bot, foe));
	foe->s.origin[0] = 112;
	foe->health = 100;
	BotCombat_UseUltimate(bot, &fight);
	assert(foe->health == 15 && foe->velocity[0] > 0 && foe->velocity[2] > 0);
	assert(ally->health == 80 && !VectorLength(ally->velocity) && bot->health == 40);
	assert(!client->deathmatch_round.ultimate_charge && !DM_UltimateActive(bot, ULT_SHOCKWAVE));

	/* Measure raw damage with enough health to survive even a contact hit. */
	static const struct { int distance, damage; } hits[] = {
		{0, 200}, {32, 200}, {64, 147}, {96, 103}, {128, 69}, {160, 44}, {224, 25}, {225, 0}
	};
	for (int i = 0; i < ARRLEN(hits); ++i)
	{
		foe->health = 250;
		foe->s.origin[0] = hits[i].distance;
		VectorClear(foe->velocity);
		Charge(bot, ULT_SHOCKWAVE);
		DM_UseUltimate(bot);
		assert(foe->health == 250 - hits[i].damage);
		assert((foe->velocity[2] > 0) == (hits[i].damage > 0));
		assert(ally->health == 80 && bot->health == 40);
	}
	foe->s.origin[0] = 32;
	Charge(foe, ULT_HARD_SHELL);
	DM_UseUltimate(foe);
	Charge(bot, ULT_SHOCKWAVE);
	DM_UseUltimate(bot);
	assert(foe->health == 130); /* Hard Shell reduces the 200 hit to 120. */

	Charge(bot, ULT_MEDIC);
	bot->health = 100;
	ally->health = 55;
	cover = true;
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateReady(bot));
	cover = false;
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateActive(bot, ULT_MEDIC));
	Charge(bot, ULT_RESUPPLY);
	stock[ammo] = Ammo_Cap(client, FindItem(pistol->ammo));
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateReady(bot));
	stock[ammo] = 0;
	BotCombat_UseUltimate(bot, &fight);
	assert(DM_UltimateActive(bot, ULT_RESUPPLY));
	dmflags = &zero;
	sv_team_deathmatch = NULL;
	game.maxclients = 0;
	puts("Salvage, timed damage modifiers, Shockwave and bot ultimate decisions passed");
}

/* Deathmatch kills and final scores go to match-events.log with the time
 * to kill and the damage the killer did in that fight. */
static void
TestMatchLog(edict_t *killer, edict_t *victim)
{
	char line[512], kill[512] = "", score[512] = "", team[512] = "";
	FILE *f;

	deathmatch = &one;
	Cvar("fs_writedir", "", 0)->string = ""; /* the game directory */
	Q_strlcpy(level.mapname, "pp_test", sizeof(level.mapname));
	Q_strlcpy(killer->client->pers.netname, "Ace", sizeof(killer->client->pers.netname));
	Q_strlcpy(victim->client->pers.netname, "Bo\"b", sizeof(victim->client->pers.netname));
	killer->client->resp.score = 7;
	level.time = 20.0f;
	MatchLog_Damage(victim, killer, 40);
	level.time = 20.5f;
	MatchLog_Damage(victim, killer, 60);
	MatchLog_Kill(victim, killer, MOD_MACHINEGUN);
	/* a stale fight from an earlier map (a later level.time) is not this one */
	level.time = 30.0f;
	MatchLog_Damage(killer, victim, 10);
	level.time = 2.0f;
	MatchLog_Damage(killer, victim, 25);
	MatchLog_Kill(killer, victim, MOD_MACHINEGUN);
	game.maxclients = 2;
	MatchLog_MatchEnd();
	/* a team match also logs both team totals */
	sv_team_deathmatch = &one;
	Q_strlcpy(killer->client->pers.userinfo, "\\skin\\soldier/red", sizeof(killer->client->pers.userinfo));
	DM_ResetTeamScores();
	DM_ChangeScore(killer, 3);
	MatchLog_MatchEnd();
	sv_team_deathmatch = NULL;
	DM_ResetTeamScores();
	game.maxclients = 0;

	f = fopen("baseq2/match-events.log", "rb");
	assert(f);
	while (fgets(line, sizeof(line), f))
	{
		if (strstr(line, " event=kill ") && strstr(line, "killer=\"Ace\""))
			Q_strlcpy(kill, line, sizeof(kill));
		if (strstr(line, " event=score ") && strstr(line, "player=\"Ace\""))
			Q_strlcpy(score, line, sizeof(score));
		if (strstr(line, " event=team_score "))
			Q_strlcpy(team, line, sizeof(team));
		if (strstr(line, " event=kill ") && strstr(line, "killer=\"Bo?b\""))
			assert(strstr(line, " ttk=0.00 dmg=25 "));
	}
	fclose(f);
	assert(strstr(kill, " map=pp_test ") && strstr(kill, " victim=\"Bo?b\" ") &&
		strstr(kill, " ttk=0.50 dmg=100 "));
	assert(strstr(score, " score=7 ") || strstr(score, " score=10 "));
	assert(strstr(team, " green=0 red=3"));
	/* Start with the cached game directory, then force both fallback directions. */
	assert(unlink("baseq2/match-events.log") == 0);
	assert(mkdir("baseq2/match-events.log", 0700) == 0);
	assert(mkdir("baseq2/logs", 0700) == 0);
	MatchLog_Kill(victim, killer, MOD_MACHINEGUN);
	assert(unlink("baseq2/logs/match-events.log") == 0);
	assert(rmdir("baseq2/logs") == 0);
	dprintf_calls = 0;
	MatchLog_Kill(victim, killer, MOD_MACHINEGUN);
	MatchLog_Kill(victim, killer, MOD_MACHINEGUN);
	assert(dprintf_calls == 1);
	assert(rmdir("baseq2/match-events.log") == 0);
	MatchLog_Kill(victim, killer, MOD_MACHINEGUN);
	f = fopen("baseq2/match-events.log", "rb");
	assert(f && fgets(line, sizeof(line), f) && strstr(line, " event=kill "));
	fclose(f);
	assert(dprintf_calls == 1);
	puts("Match event log and fallback passed");
}

static void
TestMissionLog(edict_t *player)
{
	char line[512];
	FILE *f;

	deathmatch = &zero;
	Q_strlcpy(level.mapname, "pp_test", sizeof(level.mapname));
	Q_strlcpy(player->client->pers.netname, "Sarge", sizeof(player->client->pers.netname));
	MissionLog_Event("checkpoint", player, "checkpoint=gate");
	MissionLog_Death(player, NULL, MOD_FALLING);
	f = fopen("baseq2/mission-events.log", "rb");
	assert(f);
	assert(fgets(line, sizeof(line), f));
	assert(strstr(line, " map=pp_test ") && strstr(line, " event=checkpoint ") &&
		strstr(line, " player=\"Sarge\" ") && strstr(line, " checkpoint=gate\n"));
	assert(fgets(line, sizeof(line), f) && strstr(line, " event=death ") && strstr(line, " by=self"));
	fclose(f);

	deathmatch = &one; /* deathmatch is not logged */
	MissionLog_Event("checkpoint", player, NULL);
	f = fopen("baseq2/mission-events.log", "rb");
	assert(f && fgets(line, sizeof(line), f) && fgets(line, sizeof(line), f) &&
		!fgets(line, sizeof(line), f));
	fclose(f);
	deathmatch = &zero;
	puts("Mission event log passed");
}

/* With the engine's fs_writedir the log lands there, wherever the game was
 * launched from; an unwritable directory warns once instead of failing silently. */
static void
TestMissionLogWriteDir(edict_t *player)
{
	char cwd[MAX_OSPATH], writedir[MAX_OSPATH], path[MAX_OSPATH], line[512];
	cvar_t *var;
	FILE *f;

	assert(getcwd(cwd, sizeof(cwd)));
	snprintf(writedir, sizeof(writedir), "%s/home", cwd);
	snprintf(path, sizeof(path), "%s/mission-events.log", writedir);
	assert(mkdir(writedir, 0700) == 0 && mkdir("elsewhere", 0700) == 0);
	var = Cvar("fs_writedir", "", 0);
	var->string = writedir;

	assert(chdir("elsewhere") == 0); /* launched from outside the game directory */
	MissionLog_Event("checkpoint", player, "checkpoint=bridge");
	assert(chdir(cwd) == 0);
	f = fopen(path, "rb");
	assert(f && fgets(line, sizeof(line), f) && strstr(line, " checkpoint=bridge\n") &&
		!fgets(line, sizeof(line), f));
	fclose(f);
	f = fopen("elsewhere/baseq2/mission-events.log", "rb");
	assert(!f);

	var->string = "/nonexistent/mission-log-test";
	dprintf_calls = 0;
	MissionLog_Event("checkpoint", player, NULL);
	MissionLog_Event("checkpoint", player, NULL);
	assert(dprintf_calls == 1);
	var->string = writedir;
	MissionLog_Event("checkpoint", player, NULL);
	var->string = "/nonexistent/mission-log-test";
	MissionLog_Event("checkpoint", player, NULL); /* warns again after a success */
	assert(dprintf_calls == 2);
	puts("Mission event log in fs_writedir passed");
}

static void
TestCoopFriendlyVehicleOnly(edict_t *shooter, edict_t *driver, edict_t *other)
{
	cvar_t noff = {.value = DF_NO_FRIENDLY_FIRE};
	cvar_t *saved_deathmatch = deathmatch;
	cvar_t *saved_coop = coop;
	cvar_t *saved_dmflags = dmflags;

	deathmatch = &zero;
	coop = &one;
	dmflags = &noff;

	/* Triggered non-vehicle entity with another player as activator still takes damage. */
	memset(other, 0, sizeof(*other));
	other->inuse = true;
	other->takedamage = DAMAGE_YES;
	other->health = other->max_health = 100;
	other->classname = "func_explosive";
	other->activator = driver;
	Shoot(shooter, other, 25);
	assert(other->health == 75);

	/* A player's driven vehicle IS treated as friendly. */
	driver->client->tank = other;
	Shoot(shooter, other, 25);
	assert(other->health == 75);
	driver->client->tank = NULL;

	driver->client->jeep = other;
	Shoot(shooter, other, 25);
	assert(other->health == 75);
	driver->client->jeep = NULL;

	other->classname = "vehicle_plastic_helicopter";
	driver->target_ent = other;
	Shoot(shooter, other, 25);
	assert(other->health == 75);
	driver->target_ent = NULL;

	deathmatch = saved_deathmatch;
	coop = saved_coop;
	dmflags = saved_dmflags;
	puts("Co-op friendly vehicle check passed");
}

static void
TestSMGSpread(void)
{
	gclient_t client = {0}, rifle_client = {0};
	edict_t player = {.client = &client}, rifle = {.client = &rifle_client};

	PP_Weapon_Init();
	assert(fabsf(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SMG) - 0.95f) < .001f);
	client.weapon_state.ads_active = rifle_client.weapon_state.ads_active = true;
	assert(fabsf(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SMG) - 0.475f) < .001f);

	/* At 10 Hz the SMG alternates one and two rounds, with no recovery
	 * between rounds in the same tick. Compare every shot for three seconds. */
	for (int tick = 0; tick < 30; tick++)
	{
		PP_Weapon_UpdateBloom(&player, WEAP_PP_SMG, FRAMETIME);
		PP_Weapon_UpdateBloom(&rifle, WEAP_PP_M16, FRAMETIME);
		float m16 = PP_Weapon_GetSpreadMultiplier(&rifle, WEAP_PP_M16);
		for (int shot = 0; shot < 1 + tick % 2; shot++)
		{
			float smg = PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SMG);
			assert(smg > m16 && smg < 1.35f * m16);
			PP_Weapon_AddBloom(&player, WEAP_PP_SMG);
		}
		PP_Weapon_AddBloom(&rifle, WEAP_PP_M16);
	}

	assert(fabsf(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SMG) - 1.425f) < .001f);
	client.ps.pmove.pm_flags = PMF_DUCKED;
	assert(fabsf(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SMG) - 1.425f * .67f) < .001f);
	client.ps.pmove.pm_flags = 0;
	client.weapon_state.ads_active = false;
	assert(fabsf(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SMG) - 2.85f) < .001f);
	for (int tick = 0; tick < 9; tick++)
		PP_Weapon_UpdateBloom(&player, WEAP_PP_SMG, FRAMETIME);
	assert(fabsf(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SMG) - 0.95f) < .001f);
	puts("SMG spread, sustained fire relative to the M16, and recovery passed");
}

static void
TestThunderheadSpread(void)
{
	const pp_hitscan_params_t *shotgun = &PP_Weapon_GetParams(WEAP_PP_SHOTGUN)->hitscan;
	const pp_hitscan_params_t *thunder = &PP_Weapon_GetParams(WEAP_PP_THUNDERHEAD)->hitscan;
	assert(thunder->hspread == shotgun->hspread && thunder->vspread == shotgun->vspread);
	assert(thunder->rate_rps == 5);

	for (int ads = 0; ads <= 1; ads++)
	{
		gclient_t client = {0};
		edict_t player = {.client = &client};
		client.weapon_state.ads_active = ads;
		float opening = PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_SHOTGUN);
		for (int shot = 0; shot < 16; shot++)
		{
			float spread = PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_THUNDERHEAD);
			float growth = fminf(.48f, shot * (ads ? .04f : .08f));
			assert(fabsf(spread - opening * (1 + growth)) < .001f);
			PP_Weapon_AddBloom(&player, WEAP_PP_THUNDERHEAD);
			PP_Weapon_UpdateBloom(&player, WEAP_PP_THUNDERHEAD, FRAMETIME);
			PP_Weapon_UpdateBloom(&player, WEAP_PP_THUNDERHEAD, FRAMETIME);
		}
		if (ads)
		{
			client.ps.pmove.pm_flags = PMF_DUCKED;
			assert(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_THUNDERHEAD) == opening);
			client.ps.pmove.pm_flags = 0;
		}
		PP_Weapon_UpdateBloom(&player, WEAP_PP_THUNDERHEAD, 1.0f);
		assert(PP_Weapon_GetSpreadMultiplier(&player, WEAP_PP_THUNDERHEAD) == opening);
	}
	puts("Thunderhead shotgun opening, gradual hip and ADS bloom, bracing and recovery passed");
}

int
main(void)
{
	static edict_t edicts[4];
	static gclient_t clients[3];

	g_edicts = edicts;
	deathmatch = &one;
	coop = dmflags = skill = &zero;
	maxclients = &zero;
	(void)empty;
	gi.cvar = Cvar;
	gi.imageindex = image_index;
	gi.soundindex = sound_index;
	gi.configstring = config_string;
	gi.WriteByte = write_byte;
	gi.WriteShort = write_short;
	gi.WriteString = write_string;
	gi.WritePosition = write_position;
	gi.WriteDir = write_dir;
	gi.multicast = multicast;
	gi.unicast = unicast;
	gi.sound = sound;
	gi.cprintf = cprintf;
	gi.centerprintf = centerprintf;
	gi.dprintf = dprintf_stub;
	InitItems();
	SetItemNames();
	Cvar("sv_streak_bounty", "2", 0);

	Player(&edicts[1], &clients[1]);
	TestLocalPlaytest(&edicts[1]);
	Player(&edicts[1], &clients[1]);
	TestQuartermasterRules(&edicts[1]);
	Player(&edicts[1], &clients[1]);
	TestZombieShopping(&edicts[1]);
	Player(&edicts[1], &clients[1]);
	TestZombieServerRules(&edicts[1]);
	TestBotProgression(&edicts[1]);
	Player(&edicts[2], &clients[2]);
	TestZombieBotShopping(&edicts[2]);
	Player(&edicts[3], &clients[0]);
	TestZombieBotSpawnShopping(&edicts[3]);
	Player(&edicts[1], &clients[1]);
	Player(&edicts[2], &clients[2]);
	TestKnifeSwings(&edicts[1], &edicts[2]);
	Player(&edicts[1], &clients[1]);
	Player(&edicts[2], &clients[2]);
	TestZombieClaws(&edicts[1], &edicts[2]);
	Player(&edicts[1], &clients[1]);
	Player(&edicts[2], &clients[2]);
	TestBounty(&edicts[1], &edicts[2]);
	TestOneTierPerRound(&edicts[1]);
	TestSpawnProtection(&edicts[1], &edicts[2]);
	TestCoopFriendlyVehicleOnly(&edicts[1], &edicts[2], &edicts[3]);
	TestMatchLog(&edicts[1], &edicts[2]);
	TestBotShopping(&edicts[1]);
	Player(&edicts[1], &clients[0]);
	Player(&edicts[2], &clients[1]);
	Player(&edicts[3], &clients[2]);
	TestLoadout(&edicts[1], &edicts[2], &edicts[3]);
	TestSMGSpread();
	TestThunderheadSpread();
	assert(PP_Weapon_LoadProfile("release"));
	TestThunderheadSpread();
	TestMissionLog(&edicts[1]);
	TestMissionLogWriteDir(&edicts[1]);
	return 0;
}
