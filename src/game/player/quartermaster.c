/*
 * Plastic Platoon campaign progression and Mission Complete shop.
 * Distributed under the GNU General Public License, version 2 or later.
 */

#include <limits.h>

#include "../header/local.h"
#include "../header/bot_combat.h"

#define QM_STAT_STEP 25
#define QM_STAT_BASE 100
#define QM_UPGRADE_SOUND "misc/purchase_upgrade.wav"

static const int upgrade_prices[QM_CAMPAIGN_TIERS] = {100, 175, 250, 325};
static const int dm_capacity_percent[QM_DM_TIERS + 1] = {0, 10, 25, 50, 100, 150};
static const int dm_throwable_cap[QM_DM_TIERS + 1] = {4, 5, 6, 8, 10, 14};

static const char *const tier_names[] = {"0", "I", "II", "III", "IV", "V"};
static const char *const upgrade_names[QM_UPGRADE_COUNT] = {
	"Reinforced Body", "Reinforced Vest", "Bandolier",
	"Demolition Pouch", "Heavy Ordnance Pack"
};

static const struct
{
	const char *label;
	const char *detail;
} dm_upgrades[QM_UPGRADE_COUNT] = {
	[QM_HEALTH] = {"Spawn HP", NULL},
	[QM_ARMOR] = {"Spawn armor", NULL},
	[QM_BANDOLIER] = {"Ammo pickups", NULL},
	[QM_FIELD_TRAINING] = {"Ultimate charge", "Faster over time and from frags"},
	[QM_LUCKY_SOLDIER] = {"Sprue earnings", "Frags, pickups and match awards"}
};

static const char *
QM_UpgradeName(int upgrade)
{
	return deathmatch->value ? pp_upgrades[upgrade].name : upgrade_names[upgrade];
}

static const char *const perk_description[PERK_COUNT] = {
	[PERK_ITEM_MAGNET] = "Pull nearby pickups within sight.",
	[PERK_PARACHUTE] = "Jump while falling to open or close.",
	[PERK_SALVAGE] = "Gain 15 armor per frag while alive.",
	[PERK_DUAL_PISTOLS] = "Two pistols. Twice the fire rate.",
	[PERK_GRENADIER] = "Spawn with 4 grenades.",
	[PERK_STICKY_BOOTS] = "Hold Jump to wall-run, let go to leap",
	[PERK_STRAPPED] = "Drop a lit M60 firecracker on death.",
	[PERK_SPRUE_SPREE] = "Kills drop 3 loose Sprues.",
	[PERK_GRAPPLING_HOOK] = "Tap Use to fire or release the hook.",
	[PERK_CRACKSHOT] = "33% less spread, including vehicles."
};

static const char *const ultimate_description[ULT_COUNT] = {
	[ULT_RESUPPLY] = "Regenerate ammo for 30 seconds.",
	[ULT_SHOCKWAVE] = "Blast foes back. 200 damage up close.",
	[ULT_MOUNTED] = "Deploy M60 for 30s. Use to operate.",
	[ULT_MEDIC] = "Heal self and nearby allies for 30s.",
	[ULT_HARD_SHELL] = "Take 40% less enemy damage for 15s.",
	[ULT_ULTRASPEED] = "+50% run/fire rate, steady aim (30s)",
	[ULT_BATTLE_TANK] = "Deploy a drivable tank.",
	[ULT_POWER_SURGE] = "Deal 50% more damage to foes for 15s.",
	[ULT_AIR_SUPPORT] = "Call a strike where you aim.",
	[ULT_HELICOPTER] = "Deploy a flyable helicopter."
};

const char *
QM_UltimateName(int id)
{
	return id > ULT_NONE && id < ULT_COUNT ? pp_ultimates[id].name : "None";
}

static int
QM_CountBits(unsigned int mask)
{
	int count = 0;
	for (; mask; mask &= mask - 1)
	{
		count++;
	}
	return count;
}

static int
QM_MaxTier(int upgrade)
{
	if (!deathmatch->value)
		return QM_CAMPAIGN_TIERS;
	if (!pp_rules.upgrades_enabled ||
		(upgrade == QM_ARMOR && !pp_rules.items[RI_JACKET].allowed) ||
		(upgrade == QM_LUCKY_SOLDIER && !pp_rules.earning_percent))
		return 0;
	if (upgrade == QM_FIELD_TRAINING)
	{
		int i = 1;
		while (i < ULT_COUNT && !pp_rules.ultimates[i].state)
			i++;
		if (!pp_rules.ultimates_enabled || i == ULT_COUNT)
			return 0;
	}
	return pp_rules.upgrades[upgrade].max_tier;
}

static int
QM_UpgradePrice(int upgrade, int tier)
{
	return deathmatch->value ? pp_rules.upgrades[upgrade].costs[tier] : upgrade_prices[tier];
}

static int
QM_OfferState(qboolean perk, int id)
{
	if (perk)
	{
		if (!pp_rules.perks_enabled ||
			(id == PERK_DUAL_PISTOLS && !pp_rules.items[RI_PISTOL].allowed) ||
			(id == PERK_GRENADIER && !pp_rules.items[RI_GRENADES].allowed) ||
			(id == PERK_SALVAGE && !pp_rules.items[RI_JACKET].allowed) ||
			(id == PERK_SPRUE_SPREE && (!pp_rules.items[RI_SPRUE].allowed || !pp_rules.items[RI_SPRUE].drop)))
			return RULE_DISABLED;
		return pp_rules.perks[id].state;
	}
	if (!pp_rules.ultimates_enabled || id <= ULT_NONE || id >= ULT_COUNT)
		return RULE_DISABLED;
	for (int i = 1; i < ULT_COUNT; ++i)
		if (i != id && pp_rules.ultimates[i].state == RULE_FORCED)
			return RULE_DISABLED;
	return pp_rules.ultimates[id].state;
}

static int
QM_Price(qboolean perk, int id)
{
	return perk ? pp_rules.perks[id].cost : pp_rules.ultimates[id].cost;
}

static unsigned int
QM_ForcedPerks(void)
{
	unsigned int forced = 0;
	for (int i = 0; i < PERK_COUNT; ++i)
		if (QM_OfferState(true, i) == RULE_FORCED)
			forced |= 1u << i;
	return forced;
}

static int
QM_PerkLimit(void)
{
	int extra = pp_rules.forced_consumes_slot ? 0 : QM_CountBits(QM_ForcedPerks());
	return Q_min(pp_rules.perk_slots + extra, PERK_COUNT);
}

/* Build the active kit just once per join. Persist purchases and player
 * choices separately so a server's grants never replace them. */
static void
QM_ApplyLoadout(dm_loadout_t *kit)
{
	if (kit->initialized)
		return;
	kit->initialized = true;
	kit->perks = QM_ForcedPerks();
	int limit = QM_PerkLimit();
	/* Required perks and server defaults have priority over saved choices. */
	for (int id = 0; id < PERK_COUNT; ++id)
		if (QM_OfferState(true, id) == RULE_EQUIPPED)
			kit->perks |= 1u << id;
	for (int row = 0; row < PERK_COUNT && QM_CountBits(kit->perks) < limit; ++row)
	{
		int id = QM_PerkForRow(row);
		unsigned int bit = 1u << id;
		if ((kit->preferred_perks & kit->owned_perks & bit) && QM_OfferState(true, id))
			kit->perks |= bit;
	}
	kit->ultimate = ULT_NONE;
	for (int id = 1; id < ULT_COUNT; ++id)
	{
		int state = QM_OfferState(false, id);
		if (state == RULE_FORCED || state == RULE_EQUIPPED)
		{
			kit->ultimate = id;
			break;
		}
		if (state && id == kit->preferred_ultimate && (kit->owned_ultimates & (1u << id)))
			kit->ultimate = id;
	}
}

/* Preserve the stable row numbers used by the client for icons and receipts.
 * Disabled rows are absent from the layout and skipped during navigation. */
static qboolean
QM_RowEnabled(int page, int row)
{
	if (!deathmatch->value)
		return true;
	if (page == QM_PAGE_UPGRADES)
		return QM_MaxTier(row) > 0;
	if (page == QM_PAGE_PERKS)
		return QM_OfferState(true, QM_PerkForRow(row)) != RULE_DISABLED;
	return QM_OfferState(false, QM_UltimateForRow(row)) != RULE_DISABLED;
}

static const int dm_pages[] = {QM_PAGE_PERKS, QM_PAGE_ULTIMATES, QM_PAGE_UPGRADES};

static qboolean
QM_PageEnabled(int page)
{
	if (page == QM_PAGE_UPGRADES)
	{
		for (int i = 0; i < QM_UPGRADE_COUNT; ++i)
			if (QM_MaxTier(i))
				return true;
		return false;
	}
	qboolean perk = page == QM_PAGE_PERKS;
	if (perk && QM_CountBits(QM_ForcedPerks()) >= QM_PerkLimit())
		return false;
	for (int i = perk ? 0 : 1; i < (perk ? PERK_COUNT : ULT_COUNT); ++i)
	{
		int state = QM_OfferState(perk, i);
		if (state != RULE_DISABLED && state != RULE_FORCED)
			return true;
	}
	return false;
}

qboolean
QM_ShopEnabled(void)
{
	return !deathmatch->value || QM_PageEnabled(QM_PAGE_PERKS) ||
		QM_PageEnabled(QM_PAGE_ULTIMATES) || QM_PageEnabled(QM_PAGE_UPGRADES);
}

typedef struct
{
	const char *name;
	const char *label;
	const char *portrait;
	int tag;
	int upgrade;
	int base;
	int step;
	int price;
} quartermaster_ammo_t;

/* Ammo sizes come from the same items that are picked up in the field. */
static const quartermaster_ammo_t ammo_stock[] = {
	{"Light Bullets", "Light", "light", AMMO_LIGHT_BULLETS, QM_BANDOLIER, 150, 50, 10},
	{"Heavy Bullets", "Heavy", "heavy", AMMO_BULLETS, QM_BANDOLIER, 200, 50, 25},
	{"Shells", "Shells", "shells", AMMO_SHELLS, QM_BANDOLIER, 50, 10, 40},
	{"Sniper Rounds", "Sniper", "sniper", AMMO_SLUGS, QM_BANDOLIER, 15, 5, 65},
	{"GL Ammo", "40mm", "gl", AMMO_GL_ROUNDS, QM_ORDNANCE, 30, 5, 90},
	{"Grenades", "Grenades", "grenades", AMMO_GRENADES, QM_DEMOLITION, 4, 2, 110},
	{"Proximity Mines", "Mines", "mines", AMMO_PROX_MINES, QM_DEMOLITION, 4, 2, 125},
	{"Rockets", "Rockets", "rockets", AMMO_ROCKETS, QM_ORDNANCE, 30, 3, 180},
	{"Napalm", "Napalm", "napalm", AMMO_CELLS, QM_ORDNANCE, 100, 0, 225},
	{"Mortar Rounds", "Mortar", "mortar", AMMO_MORTAR, QM_ORDNANCE, 6, 1, 300}
};

enum
{
	QM_RESUPPLY_COUNT = 2 + ARRLEN(ammo_stock),
	QM_INPUT_UP = 1,
	QM_INPUT_DOWN = 2,
	QM_INPUT_TAB = 4,
	QM_INPUT_SELECT = 8
};

typedef struct
{
	const char *name;
	gitem_t *ammo;
	int current;
	int cap;
	int amount;
	int price;
} quartermaster_refill_t;

qboolean
QM_Campaign(void)
{
	return !deathmatch->value && !Q_strncasecmp(level.mapname, "pp_", 3);
}

qboolean
QM_IsOpen(void)
{
	return level.intermission_state == INTERMISSION_QUARTERMASTER &&
		level.time >= level.intermissiontime;
}

static qboolean
QM_IsPlayer(const edict_t *ent)
{
	if (deathmatch->value)
	{
		return ent->inuse && ent->client && ent->client->pers.connected &&
			!ent->client->resp.spectator;
	}
	return ent->inuse && ent->client && ent->client->pers.connected &&
		(!ent->client->resp.spectator || ent->client->coop_rescue.awaiting_redeploy);
}

qboolean
QM_CanShopDead(const edict_t *ent)
{
	return deathmatch->value && ent->deadflag && !level.intermissiontime &&
		dm_match_mode != MATCH_SURVIVAL && dm_match_mode != MATCH_ZOMBIES &&
		level.intermission_state == INTERMISSION_WAITING && !(ent->svflags & SVF_BOT) &&
		QM_IsPlayer(ent) && !ent->client->pers.spectator && !((int)dmflags->value & DF_FORCE_RESPAWN) &&
		QM_ShopEnabled();
}

int
QM_SprueReward(gclient_t *client, int amount)
{
	if (!deathmatch->value || amount <= 0)
		return amount;

	deathmatch_round_t *round = &client->deathmatch_round;
	int64_t scaled = (int64_t)amount * pp_rules.earning_percent + round->economy_remainder;
	round->economy_remainder = scaled % 100;
	return QM_ApplyBonus(client, QM_LUCKY_SOLDIER, (int)Q_min(scaled / 100, INT_MAX),
		&round->sprue_remainder);
}

void
QM_CreditSprues(edict_t *player, int amount, qboolean discovery)
{
	quartermaster_progress_t *progress = &player->client->quartermaster.progress;
	int *earned = discovery ? &progress->discoveries_earned : &progress->kills_earned;

	amount = QM_SprueReward(player->client, amount);
	if (amount <= 0)
		return;
	amount = Q_min(amount, INT_MAX - progress->sprues);
	progress->sprues += amount;
	*earned += Q_min(amount, INT_MAX - *earned);
	if (player->client->respawn_shop)
	{
		player->client->quartermaster.redraw = true; /* Posthumous frag. */
	}
	PP_Feedback_Sprues(player, amount);
}

qboolean
QM_CollectSprue(edict_t *player, qboolean discovery)
{
	if (!QM_Campaign() || level.intermissiontime || !Coop_IsStanding(player))
	{
		return false;
	}

	QM_CreditSprues(player, 1, discovery);
	return true;
}

void
QM_AwardSprues(int amount, qboolean discovery)
{
	int i;

	if (!QM_Campaign() || level.intermissiontime || amount <= 0)
	{
		return;
	}

	for (i = 1; i <= game.maxclients; ++i)
	{
		edict_t *player = &g_edicts[i];

		if (!QM_IsPlayer(player))
		{
			continue;
		}

		QM_CreditSprues(player, amount, discovery);
		if (discovery)
		{
			gi.cprintf(player, PRINT_HIGH, "Squad found %d Sprues.\n", amount);
		}
	}
}

static int
QM_Tier(const gclient_t *client, int upgrade)
{
	return Q_min(client->quartermaster.progress.tier[upgrade], QM_MaxTier(upgrade));
}

int
QM_ApplyBonus(const gclient_t *client, int upgrade, int amount, byte *remainder)
{
	if (!deathmatch->value || amount <= 0)
	{
		return amount;
	}

	/* A single grenade or charge tick must benefit even at tier I. */
	int64_t bonus = (int64_t)amount * QM_DMUpgradeBonus(upgrade, QM_Tier(client, upgrade)) + *remainder;
	*remainder = bonus % 100;
	return (int)Q_min(amount + bonus / 100, INT_MAX);
}

static int
QM_StockCap(const quartermaster_ammo_t *stock, int tier)
{
	return stock->base + tier * stock->step;
}

int
QM_AmmoCap(const gclient_t *client, int ammo_tag)
{
	int i;

	for (i = 0; i < ARRLEN(ammo_stock); ++i)
	{
		const quartermaster_ammo_t *stock = &ammo_stock[i];
		if (stock->tag == ammo_tag)
		{
			if (deathmatch->value)
			{
				int tier = QM_Tier(client, QM_BANDOLIER);
				if (ammo_tag == AMMO_GRENADES || ammo_tag == AMMO_PROX_MINES)
				{
					return dm_throwable_cap[tier];
				}
				/* Round to the nearest whole round, including small ammo pools. */
				return stock->base + (stock->base * dm_capacity_percent[tier] + 50) / 100;
			}
			return QM_StockCap(stock, QM_Tier(client, stock->upgrade));
		}
	}

	return 0;
}

int
QM_ArmorCap(const gclient_t *client)
{
	if (!QM_Campaign())
	{
		return 0;
	}

	return QM_STAT_BASE + QM_Tier(client, QM_ARMOR) * QM_STAT_STEP;
}

int
QM_DeathmatchArmorBonus(const gclient_t *client)
{
	return deathmatch->value ? QM_DMUpgradeBonus(QM_ARMOR, QM_Tier(client, QM_ARMOR)) : 0;
}

static qboolean
QM_TestLoadoutEnabled(const edict_t *ent)
{
	return deathmatch->value && !(ent->svflags & SVF_BOT) && !ent->client->pers.spectator &&
		Admin_IsLocal(ent) && gi.cvar("sv_test_loadout", "0", CVAR_LATCH)->value &&
		!gi.cvar("sv_dm_profiles", "0", CVAR_NOSET)->value &&
		!strcmp(gi.cvar("sv_ruleset", "standard", 0)->string, "standard");
}

/* Selecting an ultimate cancels the current timed effect and refills the meter.
 * Deployed entities retain their normal lifetime and placement rules. */
void
QM_TestUltimate(edict_t *ent, int id)
{
	if (!QM_TestLoadoutEnabled(ent) || id < ULT_NONE || id >= ULT_COUNT)
	{
		return;
	}
	if (id == ULT_NONE)
	{
		char list[512] = "Select and recharge, then press Q\n";
		for (int i = 1; i < ULT_COUNT; i++)
		{
			Q_strlcat(list, va("\nF%d  %s", i, QM_UltimateName(i)), sizeof(list));
		}
		gi.centerprintf(ent, "%s", list);
		return;
	}
	gclient_t *client = ent->client;
	client->loadout.ultimate = id;
	client->deathmatch_round.ultimate_end = 0;
	client->deathmatch_round.ultimate_charge = DM_CHARGE_FULL;
	gi.centerprintf(ent, "%s ready", QM_UltimateName(id));
}

void
QM_ApplyDeathmatchUpgrades(edict_t *ent)
{
	gclient_t *client = ent->client;
	QM_ApplyLoadout(&client->loadout);
	if (QM_TestLoadoutEnabled(ent))
	{
		dm_loadout_t *kit = &client->loadout;
		kit->owned_perks = kit->perks = (1u << PERK_COUNT) - 1;
		kit->owned_ultimates = (1u << ULT_COUNT) - 2; /* Exclude ULT_NONE. */
		for (int i = 0; i < QM_UPGRADE_COUNT; i++)
		{
			client->quartermaster.progress.tier[i] = QM_DM_TIERS;
		}
		if (kit->ultimate == ULT_NONE)
		{
			kit->ultimate = ULT_RESUPPLY;
			gi.cprintf(ent, PRINT_HIGH, "All perks and upgrades active. "
				"F1-F10 select and recharge. Q activates. F11 lists ultimates.\n");
		}
		client->deathmatch_round.ultimate_charge = DM_CHARGE_FULL;
	}

	int health_bonus = QM_DMUpgradeBonus(QM_HEALTH, QM_Tier(client, QM_HEALTH));
	int armor_bonus = QM_DeathmatchArmorBonus(client);

	ent->max_health = client->pers.max_health += health_bonus;
	ent->health = client->pers.health += health_bonus;
	if (armor_bonus)
		client->pers.inventory[ITEM_INDEX(FindItem("Jacket Armor"))] = armor_bonus;
}

void
QM_SyncCampaignMaxHealth(edict_t *ent, qboolean respawned)
{
	gclient_t *client = ent->client;
	int expected;

	if (!client || deathmatch->value)
	{
		return;
	}

	expected = QM_STAT_BASE + QM_Tier(client, QM_HEALTH) * QM_STAT_STEP;
	if (client->pers.max_health < expected)
	{
		client->pers.max_health = expected;
	}
	if (ent->max_health < expected)
	{
		ent->max_health = expected;
	}
	if (respawned && ent->health < expected)
	{
		ent->health = client->pers.health = expected;
	}
}

void
QM_ClampStock(edict_t *ent)
{
	int i;
	int *inventory = ent->client->pers.inventory;
	int armor;

	if (!QM_Campaign())
	{
		return;
	}

	for (i = 0; i < ARRLEN(ammo_stock); ++i)
	{
		const quartermaster_ammo_t *stock = &ammo_stock[i];
		gitem_t *item = FindItem(stock->name);
		int index = ITEM_INDEX(item);

		inventory[index] = Q_min(inventory[index],
			QM_StockCap(stock, QM_Tier(ent->client, stock->upgrade)));
	}

	armor = ArmorIndex(ent);
	if (armor)
	{
		inventory[armor] = Q_min(inventory[armor], QM_ArmorCap(ent->client));
	}
}

static quartermaster_refill_t
QM_Refill(edict_t *ent, int row)
{
	quartermaster_refill_t refill = {0};
	int bundle = QM_STAT_STEP;
	int price = 15;

	if (row == QM_HEALTH)
	{
		refill.name = "Health";
		refill.current = ent->health;
		refill.cap = ent->max_health;
	}
	else if (row == QM_ARMOR)
	{
		refill.name = "Armor";
		refill.current = QM_ArmorPoints(ent);
		refill.cap = QM_ArmorCap(ent->client);
	}
	else
	{
		const quartermaster_ammo_t *stock = &ammo_stock[row - 2];
		refill.name = stock->name;
		refill.ammo = FindItem(stock->name);
		refill.current = ent->client->pers.inventory[ITEM_INDEX(refill.ammo)];
		refill.cap = QM_AmmoCap(ent->client, stock->tag);
		bundle = refill.ammo->quantity;
		price = stock->price;
	}

	refill.amount = Q_max(0, Q_min(bundle, refill.cap - refill.current));
	refill.price = (price * refill.amount + bundle - 1) / bundle;
	return refill;
}

void
QM_Precache(void)
{
	if (deathmatch->value)
	{
		gi.soundindex(DM_ULT_READY_SOUND);
		gi.soundindex(DM_SHOCKWAVE_SOUND);
		PrecacheItem(FindItem("Grenades"));
		PrecacheItem(FindItem("Grappling Hook"));
		gi.modelindex(PP_FIRECRACKER_MODEL);
		gi.modelindex(PP_PARACHUTE_MODEL);
		DM_DeployPrecache();
	}
	if (deathmatch->value || QM_Campaign())
	{
		gi.soundindex(QM_UPGRADE_SOUND);
	}
}

void
G_PlayerSound(edict_t *player, char *sound)
{
	if (!sound || (player->svflags & SVF_BOT))
	{
		return;
	}

	int index = gi.soundindex(sound);

	/* Deliver the cue only to this player, even in split-screen. */
	gi.WriteByte(svc_sound);
	gi.WriteByte(SND_ATTENUATION);
	gi.WriteByte(index);
	gi.WriteByte(ATTN_NONE);
	gi.unicast(player, true);
}

static const char *
QM_SelectUnlock(edict_t *ent, qboolean perk, int id)
{
	quartermaster_t *shop = &ent->client->quartermaster;
	dm_loadout_t *loadout = &ent->client->loadout;
	int state = QM_OfferState(perk, id);
	int cost = QM_Price(perk, id);
	unsigned int *owned = perk ? &loadout->owned_perks : &loadout->owned_ultimates;
	unsigned int bit = 1u << id;

	if (!deathmatch->value || !state)
		return "Unavailable on this server";
	if (state == RULE_FORCED)
		return "Required on this server";
	if (perk ? (loadout->perks & bit) != 0 : loadout->ultimate == id)
	{
		if (perk)
		{
			loadout->perks &= ~bit;
			loadout->preferred_perks &= ~bit;
		}
		else
		{
			loadout->ultimate = ULT_NONE;
			if (loadout->preferred_ultimate == id)
				loadout->preferred_ultimate = ULT_NONE;
			ent->client->deathmatch_round.ultimate_end = 0;
		}
		return "Unequipped";
	}
	if (perk && QM_CountBits(loadout->perks) >= QM_PerkLimit())
	{
		return "Unequip a perk first";
	}
	qboolean buying = state == RULE_PURCHASABLE && !(*owned & bit);
	if (buying)
	{
		if (shop->progress.sprues < cost)
		{
			return "You need more Sprues";
		}
		shop->progress.sprues -= cost;
		*owned |= bit;
		G_PlayerSound(ent, QM_UPGRADE_SOUND);
	}
	if (perk)
	{
		loadout->perks |= bit;
		if (*owned & bit)
			loadout->preferred_perks |= bit;
	}
	else
	{
		/* A deployed Mounted timer can outlive the player. Do not transfer it. */
		ent->client->deathmatch_round.ultimate_end = 0;
		loadout->ultimate = id;
		if (*owned & bit)
			loadout->preferred_ultimate = id;
	}
	return buying ? "Unlocked and equipped" : "Equipped";
}

static const char *
QM_BuyUpgrade(edict_t *ent, int upgrade, int *spent)
{
	quartermaster_progress_t *progress = &ent->client->quartermaster.progress;
	int tier = QM_Tier(ent->client, upgrade);

	if (!QM_MaxTier(upgrade))
		return "Unavailable on this server";
	if (tier == QM_MaxTier(upgrade))
	{
		return va("Already at Tier %s", tier_names[tier]);
	}
	if (deathmatch->value && (ent->client->deathmatch_round.upgrades_bought & (1u << upgrade)))
	{
		return "One tier per round";
	}
	if (progress->sprues < QM_UpgradePrice(upgrade, tier))
	{
		return "You need more Sprues";
	}

	*spent = QM_UpgradePrice(upgrade, tier);
	progress->sprues -= *spent;
	progress->tier[upgrade]++;
	if (deathmatch->value)
	{
		ent->client->deathmatch_round.upgrades_bought |= 1u << upgrade;
		return ent->client->respawn_shop ? "Equipped next spawn" : "Equipped next round";
	}
	if (upgrade == QM_HEALTH)
	{
		ent->max_health += QM_STAT_STEP;
		ent->health += QM_STAT_STEP;
	}
	else if (upgrade == QM_ARMOR)
	{
		QM_AddArmor(ent, QM_STAT_STEP);
	}
	return "Upgrade equipped";
}

static void
QM_LogBotPurchase(edict_t *bot, const char *name, int cost)
{
	if (gi.cvar("bot_combat_debug", "0", 0)->value)
	{
		gi.dprintf("bot_shop slot=%d purchase=\"%s\" cost=%d balance=%d\n",
			(int)(bot - g_edicts - 1), name, cost, bot->client->quartermaster.progress.sprues);
	}
}

/* The interactive shop toggles equipped items. Keep an existing choice
 * and only free a slot once the replacement is within budget. */
static qboolean
QM_BotEquip(edict_t *bot, qboolean perk, int id, unsigned int keep)
{
	dm_loadout_t *kit = &bot->client->loadout;
	int state = QM_OfferState(perk, id);
	if (!state)
		return false;
	unsigned int bit = 1u << id;
	qboolean buying = state == RULE_PURCHASABLE && !((perk ? kit->owned_perks : kit->owned_ultimates) & bit);

	if (perk ? (kit->perks & bit) != 0 : kit->ultimate == id)
	{
		return true;
	}
	if (buying && bot->client->quartermaster.progress.sprues < QM_Price(perk, id))
	{
		return false;
	}
	if (perk && QM_CountBits(kit->perks) >= QM_PerkLimit())
	{
		/* Keep the other favorite and replace the cheapest remaining perk. */
		unsigned int replaceable = kit->perks & ~keep & ~QM_ForcedPerks();
		int replace = -1;
		for (int i = 0; i < PERK_COUNT; ++i)
		{
			if ((replaceable & (1u << i)) && (replace < 0 || QM_Price(true, i) < QM_Price(true, replace)))
			{
				replace = i;
			}
		}
		if (replace < 0)
		{
			return false;
		}
		QM_SelectUnlock(bot, true, replace);
	}
	QM_SelectUnlock(bot, perk, id);
	if (buying)
	{
		QM_LogBotPurchase(bot, perk ? pp_perks[id].name : pp_ultimates[id].name, QM_Price(perk, id));
	}
	return true;
}

/* Regular bots have a stable preference per slot. Only the first
 * purchase in each category falls back to a cheaper alternative. */
static qboolean
QM_BotUnlock(edict_t *bot, qboolean perk, int budget)
{
	dm_loadout_t *kit = &bot->client->loadout;
	unsigned int owned = perk ? kit->owned_perks : kit->owned_ultimates;
	int count = perk ? PERK_COUNT : ULT_COUNT - 1;
	int slot = bot - g_edicts - 1;
	int start = slot * (perk ? 7 : 3) % count;

	for (int i = 0; i < count; ++i)
	{
		int id = (start + count - i) % count + (perk ? 0 : 1);
		int state = QM_OfferState(perk, id);
		if (!state || (owned & (1u << id)) || (perk ? (kit->perks & (1u << id)) != 0 : kit->ultimate == id))
		{
			continue;
		}
		if (state == RULE_PURCHASABLE && QM_Price(perk, id) > budget)
		{
			if (owned)
			{
				return false;
			}
			continue;
		}
		return QM_BotEquip(bot, perk, id, 0);
	}
	return false;
}

static qboolean
QM_BotUpgrade(edict_t *bot, const bot_personality_t *style)
{
	gclient_t *client = bot->client;
	qboolean regular = style->shop.ultimate == ULT_NONE;
	int slot = bot - g_edicts - 1;
	int best = -1, best_rank = INT_MAX, spent = 0;

	/* Regulars level evenly, breaking ties by slot. Specialists favor
	 * their earlier tracks, with each tier costing two priority positions. */
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i)
	{
		int track = regular ? (slot + i) % QM_UPGRADE_COUNT : style->shop.upgrades[i];
		int tier = QM_Tier(client, track);
		if (tier == QM_MaxTier(track) || (client->deathmatch_round.upgrades_bought & (1u << track)))
		{
			continue;
		}
		int rank = regular ? tier : 2 * tier + i;
		if (rank < best_rank)
		{
			best = track;
			best_rank = rank;
		}
	}
	if (best >= 0)
	{
		int before = QM_Tier(client, best);
		QM_BuyUpgrade(bot, best, &spent);
		if (QM_Tier(client, best) > before)
		{
			QM_LogBotPurchase(bot, QM_UpgradeName(best), spent);
			return true;
		}
	}
	return false;
}

/* Buy one useful tier early. Bank the remaining balance until both
 * favorite perks and the ultimate are equipped. */
static qboolean
QM_BotBuildKit(edict_t *bot, const bot_personality_t *style)
{
	const bot_shop_t *plan = &style->shop;
	unsigned int keep = (1u << plan->perks[0]) | (1u << plan->perks[1]);
	qboolean primary = !QM_OfferState(true, plan->perks[0]) ||
		QM_BotEquip(bot, true, plan->perks[0], keep);

	if (!primary && !bot->client->loadout.perks)
	{
		/* The other perk may already be affordable. */
		QM_BotEquip(bot, true, plan->perks[1], keep);
	}
	qboolean ultimate = QM_OfferState(false, plan->ultimate) ?
		QM_BotEquip(bot, false, plan->ultimate, 0) : bot->client->loadout.ultimate ||
		!QM_PageEnabled(QM_PAGE_ULTIMATES) || QM_BotUnlock(bot, false, bot->client->quartermaster.progress.sprues);
	if (!bot->client->quartermaster.progress.tier[plan->upgrades[0]])
	{
		QM_BotUpgrade(bot, style);
	}
	if (QM_CountBits(bot->client->loadout.perks) >= QM_PerkLimit() &&
		!(bot->client->loadout.perks & ~(keep | QM_ForcedPerks())))
		return ultimate;
	if (!primary || !ultimate)
		return false;
	if (QM_OfferState(true, plan->perks[1]))
		return QM_BotEquip(bot, true, plan->perks[1], keep);
	if (!bot->client->loadout.perks && QM_PageEnabled(QM_PAGE_PERKS))
		QM_BotUnlock(bot, true, bot->client->quartermaster.progress.sprues);
	return true;
}

static qboolean
QM_BotRotateKit(edict_t *bot, const bot_personality_t *style)
{
	quartermaster_progress_t *progress = &bot->client->quartermaster.progress;
	dm_loadout_t *kit = &bot->client->loadout;
	int tiers = 0, available = 0;

	qboolean perks = QM_PageEnabled(QM_PAGE_PERKS);
	qboolean ultimates = QM_PageEnabled(QM_PAGE_ULTIMATES);
	if (perks && !(kit->perks & ~QM_ForcedPerks()))
	{
		int budget = progress->sprues;
		/* Reserve enough for a starter ultimate if we can afford both.
		 * The catalog order follows the HUD artwork, not the prices. */
		if (!kit->ultimate && ultimates)
		{
			int cheapest_perk = INT_MAX, cheapest_ultimate = INT_MAX;
			for (int i = 0; i < PERK_COUNT; ++i)
			{
				int state = QM_OfferState(true, i);
				if (state && state != RULE_FORCED)
					cheapest_perk = Q_min(cheapest_perk, state == RULE_PURCHASABLE ? QM_Price(true, i) : 0);
			}
			for (int i = 1; i < ULT_COUNT; ++i)
			{
				int state = QM_OfferState(false, i);
				if (state && state != RULE_FORCED)
					cheapest_ultimate = Q_min(cheapest_ultimate, state == RULE_PURCHASABLE ? QM_Price(false, i) : 0);
			}
			if (budget >= cheapest_perk + cheapest_ultimate)
			{
				budget -= cheapest_ultimate;
			}
		}
		if (!QM_BotUnlock(bot, true, budget))
		{
			return false;
		}
	}
	if (ultimates && !kit->ultimate && !QM_BotUnlock(bot, false, progress->sprues))
	{
		return false;
	}

	/* Alternate basic upgrades with new equipment. Bank the balance for
	 * the next choice if necessary, so a steady trickle can buy a vehicle. */
	int np = QM_CountBits(kit->owned_perks);
	int nu = QM_CountBits(kit->owned_ultimates);
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i)
	{
		tiers += QM_Tier(bot->client, i);
		available += QM_MaxTier(i);
	}
	if (tiers < available && tiers < np + nu - 1 && !QM_BotUpgrade(bot, style))
	{
		return false;
	}
	if (perks && (np <= nu || !ultimates) && QM_BotUnlock(bot, true, progress->sprues))
		return true;
	if (ultimates && QM_BotUnlock(bot, false, progress->sprues))
		return true;
	if (perks && np > nu && ultimates)
		QM_BotUnlock(bot, true, progress->sprues);
	return true;
}

static void
QM_BotShop(edict_t *bot)
{
	const bot_personality_t *style = BotCombat_Personality(bot);
	qboolean surplus = style->shop.ultimate == ULT_NONE ?
		QM_BotRotateKit(bot, style) : QM_BotBuildKit(bot, style);

	if (!surplus)
	{
		return;
	}
	while (QM_BotUpgrade(bot, style))
	{
		/* Spend surplus on remaining tracks. */
	}
}

static const char *
QM_BuyRefill(edict_t *ent, int row)
{
	quartermaster_progress_t *progress = &ent->client->quartermaster.progress;
	quartermaster_refill_t refill = QM_Refill(ent, row);

	if (!refill.amount)
	{
		return "Already full";
	}
	if (progress->sprues < refill.price)
	{
		return "You need more Sprues";
	}

	if (refill.ammo)
	{
		if (!Add_Ammo(ent, refill.ammo, refill.amount))
		{
			return "Already full";
		}
	}
	else if (row == QM_HEALTH)
	{
		ent->health += refill.amount;
	}
	else
	{
		QM_AddArmor(ent, refill.amount);
	}

	progress->sprues -= refill.price;
	if (refill.ammo)
	{
		G_PlayerSound(ent, refill.ammo->pickup_sound);
	}
	return "Resupply received";
}

/* SpawnEntities rebuilds this catalog from the mission even on a save load. */
static byte mission_weapons[MAX_ITEMS];

void
QM_ClearMapWeapons(void)
{
	memset(mission_weapons, 0, sizeof(mission_weapons));
}

void
QM_RecordMapWeapon(const gitem_t *item)
{
	if (QM_Campaign() && (item->flags & IT_WEAPON) && item->pickup)
	{
		mission_weapons[ITEM_INDEX(item)] = true;
	}
}

static int
QM_WeaponOffers(const edict_t *ent, gitem_t **offers)
{
	int count = 0;

	for (int i = 1; i < game.num_items; i++)
	{
		if (mission_weapons[i] && ent->client->pers.inventory[i] <= 0)
		{
			offers[count++] = GetItemByIndex(i);
		}
	}
	return count;
}

static int
QM_WeaponPrice(const gitem_t *weapon)
{
	switch (weapon->weapmodel)
	{
		case WEAP_SHOTGUN:
		case WEAP_SMG:
		case WEAP_KNIFE:
			return 175;
		case WEAP_SUPERSHOTGUN:
		case WEAP_MACHINEGUN:
			return 200;
		case WEAP_GRENADELAUNCHER:
		case WEAP_ROCKETLAUNCHER:
		case WEAP_HYPERBLASTER:
		case WEAP_BFG:
			return 250;
		default:
			return 225;
	}
}

static int
QM_WeaponAmmo(const edict_t *ent, const gitem_t *ammo)
{
	if (!ammo)
	{
		return 0;
	}
	return Q_clamp(QM_AmmoCap(ent->client, ammo->tag) -
		ent->client->pers.inventory[ITEM_INDEX(ammo)], 0, ammo->quantity);
}

static const char *
QM_BuyWeapon(edict_t *ent, gitem_t *weapon)
{
	quartermaster_progress_t *progress = &ent->client->quartermaster.progress;
	int price = QM_WeaponPrice(weapon);
	gitem_t *ammo = FindItem(weapon->ammo);
	int amount = QM_WeaponAmmo(ent, ammo);

	if (progress->sprues < price)
	{
		return "Need more Sprues";
	}

	ent->client->pers.inventory[ITEM_INDEX(weapon)] = 1;
	progress->sprues -= price;
	if (amount)
	{
		Add_Ammo(ent, ammo, amount);
	}
	G_PlayerSound(ent, weapon->pickup_sound);
	return va("%s acquired", weapon->pickup_name);
}

static int
QM_ResupplyRows(const edict_t *ent, int *refills)
{
	qboolean available[ARRLEN(ammo_stock)] = {0};
	int rows = 2;

	refills[0] = QM_HEALTH;
	refills[1] = QM_ARMOR;

	for (int i = 1; i < game.num_items; i++)
	{
		if (ent->client->pers.inventory[i] > 0)
		{
			const gitem_t *weapon = GetItemByIndex(i);

			if ((weapon->flags & IT_WEAPON) && weapon->ammo)
			{
				for (int n = 0; n < ARRLEN(ammo_stock); n++)
				{
					if (!Q_stricmp(weapon->ammo, ammo_stock[n].name))
					{
						available[n] = true;
						break;
					}
				}
			}
		}
	}

	for (int i = 0; i < ARRLEN(ammo_stock); i++)
	{
		/* Throwables can be used with any loadout. */
		if (available[i] || ammo_stock[i].upgrade == QM_DEMOLITION)
		{
			refills[rows++] = i + 2;
		}
	}
	return rows;
}

static int
QM_ShopRows(const edict_t *ent, gitem_t **offers, int *refills)
{
	switch (ent->client->quartermaster.page)
	{
		case QM_PAGE_PERKS:
			return PERK_COUNT;
		case QM_PAGE_ULTIMATES:
			return ULT_COUNT - 1;
		case QM_PAGE_WEAPONS:
			return QM_WeaponOffers(ent, offers);
		case QM_PAGE_RESUPPLY:
			return QM_ResupplyRows(ent, refills);
		default:
			return QM_UPGRADE_COUNT;
	}
}

static void
QM_LayoutLine(char *layout, int y, const char *line, qboolean highlight)
{
	char command[96];

	Com_sprintf(command, sizeof(command), "yv %d %s \"%s\" ",
		y, highlight ? "string2" : "string", line);
	Q_strlcat(layout, command, 1024);
}

static void
QM_UpgradePreview(edict_t *ent, char *layout, int upgrade)
{
	int tier = QM_Tier(ent->client, upgrade);
	qboolean maxed = tier == QM_MaxTier(upgrade);
	int i, shown = 0;
	char line[40] = "";

	if (deathmatch->value)
	{
		const char *label = dm_upgrades[upgrade].label;
		const char *detail = dm_upgrades[upgrade].detail;
		int base = upgrade == QM_HEALTH ? QM_STAT_BASE : 0;
		int next_tier = maxed ? tier : tier + 1;
		int value = base + QM_DMUpgradeBonus(upgrade, tier);
		int next = base + QM_DMUpgradeBonus(upgrade, next_tier);

		if (upgrade == QM_BANDOLIER)
		{
			Com_sprintf(line, sizeof(line), "Ammo cap +%d%%  Grenades/mines %d", dm_capacity_percent[next_tier],
				dm_throwable_cap[next_tier]);
			detail = line;
		}
		if (detail)
		{
			QM_LayoutLine(layout, 155, maxed ? va("%s   +%d%%", label, value) :
				va("%s   +%d%% -> +%d%%", label, value, next), false);
			QM_LayoutLine(layout, 167, detail, false);
		}
		else
		{
			QM_LayoutLine(layout, 155, maxed ? va("%s   %d", label, value) :
				va("%s   %d -> %d", label, value, next), false);
		}
		return;
	}

	if (upgrade == QM_HEALTH || upgrade == QM_ARMOR)
	{
		int cap = upgrade == QM_HEALTH ? ent->max_health : QM_ArmorCap(ent->client);
		if (maxed)
		{
			QM_LayoutLine(layout, 155, va("Capacity   %d", cap), false);
		}
		else
		{
			QM_LayoutLine(layout, 155, va("Capacity   %d -> %d", cap, cap + QM_STAT_STEP),
				false);
			QM_LayoutLine(layout, 167, va("+%d %s on purchase", QM_STAT_STEP,
				upgrade == QM_HEALTH ? "health" : "armor"), false);
		}
		return;
	}

	for (i = 0; i < ARRLEN(ammo_stock); ++i)
	{
		const quartermaster_ammo_t *stock = &ammo_stock[i];
		char change[24];

		if (stock->upgrade != upgrade || !stock->step)
		{
			continue;
		}

		if (maxed)
		{
			Com_sprintf(change, sizeof(change), "%s %d", stock->label, QM_StockCap(stock, tier));
		}
		else
		{
			Com_sprintf(change, sizeof(change), "%s %d>%d", stock->label,
				QM_StockCap(stock, tier), QM_StockCap(stock, tier + 1));
		}
		if (shown % 2)
		{
			Q_strlcat(line, "   ", sizeof(line));
		}
		Q_strlcat(line, change, sizeof(line));
		if (shown++ % 2)
		{
			QM_LayoutLine(layout, 155 + (shown - 2) / 2 * 12, line, false);
			line[0] = '\0';
		}
	}

	if (line[0])
	{
		QM_LayoutLine(layout, 155 + shown / 2 * 12, line, false);
	}
}

static void
QM_SendLayout(edict_t *ent, int upgrade_cost)
{
	const quartermaster_t *shop = &ent->client->quartermaster;
	const quartermaster_progress_t *progress = &shop->progress;
	char layout[1024];
	gitem_t *offers[MAX_ITEMS];
	int refills[QM_RESUPPLY_COUNT];
	int rows = QM_ShopRows(ent, offers, refills);
	qboolean locker = ent->client->base.mode == BASE_LOCKER;
	qboolean respawning = ent->client->respawn_shop;
	qboolean weapons = shop->page == QM_PAGE_WEAPONS;
	qboolean resupply = shop->page == QM_PAGE_RESUPPLY;
	qboolean perk = shop->page == QM_PAGE_PERKS;
	qboolean unlocks = perk || shop->page == QM_PAGE_ULTIMATES;
	const dm_loadout_t *loadout = &ent->client->loadout;
	int focus = Q_clamp(shop->row, 0, rows);
	int first = weapons ? Q_clamp(focus - QM_WEAPON_VISIBLE_ROWS + 1, 0,
		Q_max(0, rows - QM_WEAPON_VISIBLE_ROWS)) : 0;
	int last = weapons ? Q_min(rows, first + QM_WEAPON_VISIBLE_ROWS) : rows;
	qboolean has_unaffordable = false;
	int page_mask = 0;
	int i;

	/* The themed client uses the page and equipped tiers to decorate the
	 * standard layout. Older clients skip these tokens and draw the strings. */
	if (unlocks)
	{
		Com_sprintf(layout, sizeof(layout), "quartermaster %s xv 16 ",
			perk ? "qmperks" : "qmults");
	}
	else if (weapons)
	{
		Com_sprintf(layout, sizeof(layout), "quartermaster qmweap %s xv 16 ",
			focus < rows ? offers[focus]->classname : "-");
	}
	else if (resupply)
	{
		Q_strlcpy(layout, "quartermaster qmres xv 16 ", sizeof(layout));
	}
	else
	{
		char tiers[QM_UPGRADE_COUNT + 1];

		for (i = 0; i < QM_UPGRADE_COUNT; i++)
		{
			tiers[i] = '0' + QM_Tier(ent->client, i);
		}
		tiers[i] = '\0';
		Com_sprintf(layout, sizeof(layout), "quartermaster qmup %s xv 16 ", tiers);
	}

	QM_LayoutLine(layout, 16, locker ? "BARRACKS / QUARTERMASTER" : respawning ? "RESPAWN / QUARTERMASTER" :
		deathmatch->value ? "MATCH COMPLETE / QUARTERMASTER" :
		"MISSION COMPLETE / QUARTERMASTER", true);
	QM_LayoutLine(layout, 32, va("%d Sprues", progress->sprues), true);
	if (deathmatch->value)
	{
		int seconds = (int)ceilf(level.intermissiontime + DM_AWARDS_DURATION +
			DM_SHOP_DURATION - level.time);
		static const char *const labels[] = {"PERKS", "ULTIMATES", "UPGRADES"};
		char tabs[36] = "";
		for (i = 0; i < ARRLEN(dm_pages); ++i)
		{
			if (!QM_PageEnabled(dm_pages[i]))
				continue;
			page_mask |= 1 << i;
			if (*tabs)
				Q_strlcat(tabs, " ", sizeof(tabs));
			Q_strlcat(tabs, shop->page == dm_pages[i] ? va("[%s]", labels[i]) : labels[i], sizeof(tabs));
		}

		QM_LayoutLine(layout, 44, respawning ? "Changes apply on your next spawn" :
			va("Next round in %ds", seconds), false);
		QM_LayoutLine(layout, 61, tabs, true);
	}
	else if (weapons)
	{
		QM_LayoutLine(layout, 61, rows > QM_WEAPON_VISIBLE_ROWS ?
			va("WEAPONS %d-%d/%d", first + 1, last, rows) : "WEAPONS", true);
	}
	else
	{
		QM_LayoutLine(layout, 61, resupply ? "Upgrades [RESUPPLY] Weapons" :
			"[UPGRADES] Resupply Weapons", true);
	}
	if (!deathmatch->value)
	{
		QM_LayoutLine(layout, 44, va("Earned %d combat + %d found",
			progress->kills_earned, progress->discoveries_earned), false);
	}

	for (i = first; i < last; ++i)
	{
		char line[42];
		char marker = focus == i ? '>' : ' ';
		int price = 0;
		if (!QM_RowEnabled(shop->page, i))
			continue;

		if (unlocks)
		{
			int id = perk ? QM_PerkForRow(i) : QM_UltimateForRow(i);
			int state = QM_OfferState(perk, id);
			int cost = state == RULE_PURCHASABLE ? QM_Price(perk, id) : 0;
			const char *name = perk ? pp_perks[id].name : pp_ultimates[id].name;
			unsigned int bit = 1u << id;
			qboolean owned = ((perk ? loadout->owned_perks : loadout->owned_ultimates) & bit) != 0;
			qboolean equipped = perk ? (loadout->perks & bit) != 0 : loadout->ultimate == id;

			price = owned ? 0 : cost;
			Com_sprintf(line, sizeof(line), "%c %-16s %8s %4d", marker, name,
				state == RULE_FORCED ? "FORCED" : equipped ? "EQUIPPED" : owned ? "OWNED" :
				state >= RULE_UNLOCKED ? "FREE" : "", cost);
		}
		else if (weapons)
		{
			price = QM_WeaponPrice(offers[i]);
			Com_sprintf(line, sizeof(line), "%c %-26.26s %4d", marker,
				offers[i]->pickup_name, price);
		}
		else if (resupply)
		{
			quartermaster_refill_t refill = QM_Refill(ent, refills[i]);

			if (refill.amount)
			{
				price = refill.price;
				Com_sprintf(line, sizeof(line), "%c %-13s %4d/%-3d +%3d %4d",
					marker, refill.name, refill.current, refill.cap, refill.amount,
					price);
			}
			else
			{
				Com_sprintf(line, sizeof(line), "%c %-13s %4d/%-3d   FULL",
					marker, refill.name, refill.current, refill.cap);
			}
		}
		else
		{
			int tier = QM_Tier(ent->client, i);

			if (tier == QM_MaxTier(i))
			{
				Com_sprintf(line, sizeof(line), "%c %-20s    %2s   MAX", marker,
					QM_UpgradeName(i), tier_names[tier]);
			}
			else
			{
				price = QM_UpgradePrice(i, tier);
				Com_sprintf(line, sizeof(line), "%c %-20s %3s>%-3s %4d", marker,
					QM_UpgradeName(i), tier_names[tier], tier_names[tier + 1],
					price);
			}
		}

		if (price > progress->sprues)
		{
			/* The HUD price column is six characters wide. */
			Q_strlcat(line, price >= 10000 ? "*" : " *", sizeof(line));
			has_unaffordable = true;
		}

		QM_LayoutLine(layout, 78 + (i - first) * (unlocks ? 9 : resupply || weapons ? 10 : 13), line,
			focus == i);
	}

	if (unlocks)
	{
		if (focus < rows)
		{
			QM_LayoutLine(layout, 169, perk ? perk_description[QM_PerkForRow(focus)] :
				ultimate_description[QM_UltimateForRow(focus)], false);
		}
		int extras = pp_rules.forced_consumes_slot ? 0 : QM_CountBits(QM_ForcedPerks());
		QM_LayoutLine(layout, 180, perk ? va(extras ? "Perks %d/%d +%d" : "Perks %d/%d",
			QM_CountBits(loadout->perks) - extras, QM_PerkLimit() - extras, extras) :
			va("Ultimate %d/1", loadout->ultimate != ULT_NONE), false);
	}
	else if (weapons)
	{
		if (!rows)
		{
			QM_LayoutLine(layout, 155, "No missed weapons this mission", false);
		}
		else if (focus < rows)
		{
			gitem_t *ammo = FindItem(offers[focus]->ammo);
			int amount = QM_WeaponAmmo(ent, ammo);

			if (amount)
			{
				QM_LayoutLine(layout, 155, va("Includes %d %s", amount, ammo->pickup_name), false);
			}
			else if (ammo)
			{
				QM_LayoutLine(layout, 155, va("%s stock full", ammo->pickup_name), false);
			}
		}
	}
	else if (!resupply && focus < rows)
	{
		QM_UpgradePreview(ent, layout, focus);
	}

	QM_LayoutLine(layout, 192, locker ? (focus == rows ? "> Close" : "  Close") :
		respawning ? (focus == rows ? "> Respawn" : "  Respawn") :
		va("%c %-15s %s %d/%d",
		focus == rows ? '>' : ' ', shop->ready ? "Unready" : "Ready",
		deathmatch->value ? "Players ready" : "Squad ready",
		shop->ready_count, shop->squad_size), focus == rows);
	if (shop->feedback[0] || has_unaffordable)
	{
		QM_LayoutLine(layout, 206, shop->feedback[0] ? shop->feedback :
			"* Need more Sprues", false);
	}
	if (deathmatch->value)
	{
		const char *tabs = (page_mask & (page_mask - 1)) ? "L/R TABS  " : "";
		QM_LayoutLine(layout, 220, va("%sA/RT SELECT  START %s", tabs, respawning ? "RESPAWN" : "READY"), false);
	}
	else if (locker)
		QM_LayoutLine(layout, 220, "LB/RB TABS  A/RT SELECT  B BACK", false);
	else
		QM_LayoutLine(layout, 220, "LB/LT RB TABS  A/RT SELECT  START READY", false);
	Q_strlcat(layout, respawning ? "qmdm qmspawn " :
		deathmatch->value ? "qmdm " : locker ? "qmweapons qmlocker " : "qmweapons ", sizeof(layout));
	if (deathmatch->value)
	{
		char caps[QM_UPGRADE_COUNT + 1] = {0};
		for (i = 0; i < QM_UPGRADE_COUNT; ++i)
			caps[i] = '0' + QM_MaxTier(i);
		Q_strlcat(layout, va("qmrules %d %s ", page_mask, caps), sizeof(layout));
	}
	if (resupply && focus < rows)
	{
		int supply = refills[focus];
		const char *portrait = supply == QM_HEALTH ? "health" :
			supply == QM_ARMOR ? "armor" : ammo_stock[supply - 2].portrait;

		Q_strlcat(layout, va("qmsupply %s ", portrait), sizeof(layout));
	}
	if (upgrade_cost)
	{
		Q_strlcat(layout, va("qmbuy %d %d %d %d ", focus, QM_Tier(ent->client, focus),
			progress->sprues + upgrade_cost, progress->sprues), sizeof(layout));
	}

	gi.WriteByte(svc_layout);
	gi.WriteString(layout);
	gi.unicast(ent, true);
}

static void QM_Tab(quartermaster_t *shop, int index, int direction);

static void
QM_ResetShop(edict_t *ent)
{
	quartermaster_t *shop = &ent->client->quartermaster;
	quartermaster_progress_t progress = shop->progress;

	memset(shop, 0, sizeof(*shop));
	shop->progress = progress;
	if (deathmatch->value)
		QM_ApplyLoadout(&ent->client->loadout);
	QM_Tab(shop, 0, 0);
	shop->input = ~0u;
	shop->redraw = true;
	ent->client->showscores = false;
	ent->client->showinventory = false;
	ent->client->showhelp = false;
}

void
QM_LockerFrame(edict_t *ent)
{
	if (ent->client->quartermaster.redraw)
	{
		ent->client->quartermaster.redraw = false;
		QM_SendLayout(ent, 0);
	}
}

void
QM_OpenLocker(edict_t *ent)
{
	QM_ResetShop(ent);
	ent->client->base.mode = BASE_LOCKER;
	QM_LockerFrame(ent);
}

void
QM_Enter(edict_t *ent)
{
	QM_ResetShop(ent);
	ent->client->respawn_shop = false;
	ent->takedamage = DAMAGE_NO;
	if (deathmatch->value && (ent->svflags & SVF_BOT) && QM_IsPlayer(ent) && QM_ShopEnabled())
	{
		QM_BotShop(ent);
		ent->client->quartermaster.ready = true;
	}
}

static void
QM_LeaveRespawnShop(edict_t *ent, qboolean spawn)
{
	gclient_t *client = ent->client;

	client->respawn_shop = false;
	client->showscores = true;
	DeathmatchScoreboardMessage(ent, ent->enemy);
	gi.unicast(ent, true);
	/* The normal respawn path still enforces the delay after death. */
	client->latched_buttons = spawn ? BUTTON_ATTACK : 0;
}

void
QM_RespawnShopFrame(edict_t *ent)
{
	quartermaster_t *shop = &ent->client->quartermaster;

	if (!QM_CanShopDead(ent))
	{
		QM_LeaveRespawnShop(ent, false);
	}
	else if (shop->redraw)
	{
		shop->redraw = false;
		QM_SendLayout(ent, 0);
	}
}

static void
QM_Move(quartermaster_t *shop, int rows, int direction, int page)
{
	if (shop->ready)
	{
		return;
	}

	shop->feedback[0] = '\0';
	if (page >= 0)
	{
		shop->page = page;
		shop->row = 0;
		/* Only enabled tabs with at least one selectable row reach here. */
		while (!QM_RowEnabled(page, shop->row))
			shop->row++;
	}
	else
	{
		do
		{
			shop->row = (Q_clamp(shop->row, 0, rows) + direction + rows + 1) % (rows + 1);
		}
		while (shop->row != rows && !QM_RowEnabled(shop->page, shop->row));
	}
	shop->redraw = true;
}

static void
QM_Tab(quartermaster_t *shop, int index, int direction)
{
	int pages[] = {QM_PAGE_UPGRADES, QM_PAGE_RESUPPLY, QM_PAGE_WEAPONS};
	int count = ARRLEN(pages);
	if (deathmatch->value)
	{
		count = 0;
		for (int i = 0; i < ARRLEN(dm_pages); ++i)
			if (QM_PageEnabled(dm_pages[i]))
				pages[count++] = dm_pages[i];
	}
	if (index >= count)
		return;
	if (direction)
	{
		while (index < count && shop->page != pages[index])
			index++;
		index = (index + count + direction) % count;
	}
	QM_Move(shop, 0, 0, pages[index]);
}

static void
QM_Select(edict_t *ent, gitem_t *offers[], int refills[], int rows)
{
	quartermaster_t *shop = &ent->client->quartermaster;
	int upgrade_cost = 0;

	shop->row = Q_clamp(shop->row, 0, rows);
	if (shop->row == rows)
	{
		if (ent->client->base.mode == BASE_LOCKER)
		{
			Base_Close(ent);
			return;
		}
		if (ent->client->respawn_shop)
		{
			QM_LeaveRespawnShop(ent, true);
			return;
		}
		shop->ready = !shop->ready;
		Q_strlcpy(shop->feedback, shop->ready ?
			(deathmatch->value ? "Waiting for players" : "Waiting for the squad") : "",
			sizeof(shop->feedback));
	}
	else if (!shop->ready)
	{
		const char *result;

		switch (shop->page)
		{
			case QM_PAGE_PERKS:
				result = QM_SelectUnlock(ent, true, QM_PerkForRow(shop->row));
				break;
			case QM_PAGE_ULTIMATES:
				result = QM_SelectUnlock(ent, false, QM_UltimateForRow(shop->row));
				break;
			case QM_PAGE_WEAPONS:
			{
				gitem_t *weapon = offers[shop->row];

				result = QM_BuyWeapon(ent, weapon);
				if (ent->client->pers.inventory[ITEM_INDEX(weapon)])
				{
					shop->row = Q_min(shop->row, Q_max(0, rows - 2));
				}
				break;
			}
			case QM_PAGE_RESUPPLY:
				result = QM_BuyRefill(ent, refills[shop->row]);
				break;
			default:
				result = QM_BuyUpgrade(ent, shop->row, &upgrade_cost);
				break;
		}
		Q_strlcpy(shop->feedback, result, sizeof(shop->feedback));
	}
	shop->redraw = !upgrade_cost;
	if (upgrade_cost)
	{
		/* Keep the purchase receipt and its cue together in the reliable stream. */
		QM_SendLayout(ent, upgrade_cost);
		G_PlayerSound(ent, QM_UPGRADE_SOUND);
	}
}

static qboolean
QM_CanNavigate(const edict_t *ent)
{
	if (ent->client->base.mode == BASE_LOCKER)
		return true;
	if (ent->client->respawn_shop)
	{
		return QM_CanShopDead(ent);
	}
	return QM_IsOpen() && QM_IsPlayer(ent) && !(ent->svflags & SVF_BOT);
}

void
QM_Shortcut(edict_t *ent, const char *action)
{
	gclient_t *client = ent->client;
	quartermaster_t *shop = &client->quartermaster;

	if (!strcmp(action, "open"))
	{
		if (!client->respawn_shop && QM_CanShopDead(ent))
		{
			QM_ResetShop(ent);
			client->latched_buttons = 0;
			client->respawn_shop = true;
		}
		return;
	}
	if (!QM_CanNavigate(ent))
	{
		return;
	}
	if (client->base.mode == BASE_LOCKER && (!strcmp(action, "close") ||
		!strcmp(action, "spawn") || !strcmp(action, "ready")))
	{
		Base_Close(ent);
		return;
	}
	if (client->respawn_shop && (!strcmp(action, "close") || !strcmp(action, "spawn")))
	{
		QM_LeaveRespawnShop(ent, !strcmp(action, "spawn"));
		return;
	}

	qboolean ready = !client->respawn_shop && !strcmp(action, "ready");
	if (!strcmp(action, "select") || ready)
	{
		if (ready && shop->ready)
		{
			return;
		}
		gitem_t *offers[MAX_ITEMS];
		int refills[QM_RESUPPLY_COUNT];
		int rows = QM_ShopRows(ent, offers, refills);

		if (ready)
		{
			shop->row = rows;
		}
		QM_Select(ent, offers, refills, rows);
	}
	else if (!strcmp(action, "prev") || !strcmp(action, "next"))
	{
		QM_Tab(shop, 0, !strcmp(action, "prev") ? -1 : 1);
	}
	else if (action[0] >= '1' && action[0] <= '3' && !action[1])
	{
		QM_Tab(shop, action[0] - '1', 0);
	}
	else if (!strcmp(action, "up") || !strcmp(action, "down"))
	{
		gitem_t *offers[MAX_ITEMS];
		int refills[QM_RESUPPLY_COUNT];
		int rows = QM_ShopRows(ent, offers, refills);

		QM_Move(shop, rows, !strcmp(action, "up") ? -1 : 1, -1);
	}
}

void
QM_Input(edict_t *ent, const usercmd_t *cmd)
{
	quartermaster_t *shop = &ent->client->quartermaster;
	gitem_t *offers[MAX_ITEMS];
	int refills[QM_RESUPPLY_COUNT];
	int rows;
	unsigned int input = 0;
	unsigned int pressed;

	if (!QM_CanNavigate(ent))
	{
		return;
	}

	if (cmd->forwardmove > 80)
	{
		input |= QM_INPUT_UP;
	}
	else if (cmd->forwardmove < -80)
	{
		input |= QM_INPUT_DOWN;
	}
	if (cmd->upmove > 80)
	{
		input |= QM_INPUT_TAB;
	}
	if (cmd->buttons & BUTTON_ATTACK)
	{
		input |= QM_INPUT_SELECT;
	}

	pressed = input & ~shop->input;
	shop->input = input;
	if (!pressed)
	{
		return;
	}

	rows = QM_ShopRows(ent, offers, refills);
	if (pressed & QM_INPUT_SELECT)
	{
		QM_Select(ent, offers, refills, rows);
	}
	else if (pressed & QM_INPUT_TAB)
	{
		QM_Tab(shop, 0, 1);
	}
	else
	{
		QM_Move(shop, rows, (pressed & QM_INPUT_UP) ? -1 : 1, -1);
	}
}

qboolean
QM_Frame(void)
{
	int i, ready = 0, players = 0;
	qboolean shop_timeout = deathmatch->value && level.time >=
		level.intermissiontime + DM_AWARDS_DURATION + DM_SHOP_DURATION;

	for (i = 1; i <= game.maxclients; ++i)
	{
		edict_t *player = &g_edicts[i];

		if (QM_IsPlayer(player))
		{
			++players;
			ready += (player->svflags & SVF_BOT) || player->client->quartermaster.ready;
		}
	}

	if (!QM_ShopEnabled() || shop_timeout || (players > 0 && ready == players))
	{
		return true;
	}

	for (i = 1; i <= game.maxclients; ++i)
	{
		edict_t *player = &g_edicts[i];
		quartermaster_t *shop;

		if (!QM_IsPlayer(player) || (player->svflags & SVF_BOT))
		{
			continue;
		}

		shop = &player->client->quartermaster;
		if (shop->redraw || shop->ready_count != ready || shop->squad_size != players ||
			(deathmatch->value && level.framenum % 10 == 0))
		{
			shop->redraw = false;
			shop->ready_count = ready;
			shop->squad_size = players;
			QM_SendLayout(player, 0);
		}
	}

	return false;
}
