/*
 * Plastic Platoon campaign progression and Mission Complete shop.
 * Distributed under the GNU General Public License, version 2 or later.
 */

#include <limits.h>
#include "../../common/header/blind_bags.h"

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
	[ULT_AIR_SUPPORT] = "Sweep left to right across your aim.",
	[ULT_HELICOPTER] = "Deploy a flyable helicopter."
};

static const char *const mutation_description[MUT_COUNT] = {
	[MUT_LUNGE] = "Hold Attack 0.3s. Dash into a human.",
	[MUT_LEAP] = "Jump 3x as high. Hit on contact.",
	[MUT_TOXIC_FUMES] = "Poison nearby survivors over time.",
	[MUT_FEAST] = "Heal up to 50 HP per kill.",
	[MUT_BLOAT] = "Explode on death.",
	[MUT_CLAWED_FEET] = "Climb and wall-run without a limit.",
	[MUT_VOLATILE_SPORES] = "Spawn with 2 splatter grenades.",
	[MUT_CARAPACE] = "Spawn with 50 armor.",
	[MUT_TENTACLES] = "Grapple, pull foes or ride vehicles.",
	[MUT_UNNATURAL_SENSES] = "See survivors through walls."
};

static const char *const zombie_ultimate_description[ZULT_COUNT] = {
	[ZULT_VOMIT] = "Spew green fire for 5 seconds.",
	[ZULT_RAGE] = "Faster run, 175% attack speed for 30s.",
	[ZULT_INVISIBILITY] = "Fade from sight for 30 seconds.",
	[ZULT_WINGS] = "Fly for 30 seconds.",
	[ZULT_QUANTUM_TUNNELING] = "Fire a spore. Teleport on impact.",
	[ZULT_MONSTROSITY] = "600 HP, leap, punch, throw rocks. 60s"
};

const char *
QM_UltimateName(int id, qboolean infected)
{
	if (infected)
		return id > ZULT_NONE && id < ZULT_COUNT ? pp_zombie_ultimates[id].name : "None";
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
		if ((!pp_rules.ultimates_enabled || i == ULT_COUNT) &&
			!(dm_match_mode == MATCH_ZOMBIES && DM_ZombieGear(NULL, false)))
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

static int
QM_ZombieState(qboolean mutation, int id)
{
	if (mutation)
		return pp_rules.mutations_enabled && pp_rules.mutation_slots ?
			pp_rules.mutations[id].state : RULE_DISABLED;
	if (!pp_rules.zombie_ultimates_enabled)
		return RULE_DISABLED;
	for (int i = 1; i < ZULT_COUNT; ++i)
		if (i != id && pp_rules.zombie_ultimates[i].state == RULE_FORCED)
			return RULE_DISABLED;
	return pp_rules.zombie_ultimates[id].state;
}

/* One character per non-cosmetic tile. Disabled entries are excluded from
 * the goal. Free server grants count, but never modify the saved loadout. */
void
QM_CollectionStatus(const gclient_t *client, char *status)
{
	const dm_loadout_t *kit = &client->loadout;
	const unsigned owned[] = {kit->owned_perks, kit->owned_ultimates,
		kit->owned_mutations, kit->owned_zombie_ultimates};
	const unsigned active[] = {kit->perks, 1u << kit->ultimate,
		kit->mutations, 1u << kit->zombie_ultimate};
	for (int i = 0; i < BAG_OFFERS; ++i)
	{
		int page = Bag_GroupPage(BAG_SLOTS + i);
		for (int j = 0; j < QM_UnlockRows(page); ++j)
		{
			int id = Bag_OfferId(page, j);
			int state = QM_ZombiePage(page) ? QM_ZombieState(page == QM_PAGE_MUTATIONS, id) :
				QM_OfferState(page == QM_PAGE_PERKS, id);
			unsigned bit = 1u << id;
			*status++ = !state ? '0' : active[i] & bit ? '3' :
				(state >= RULE_UNLOCKED || (owned[i] & bit)) ? '2' : '1';
		}
	}
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i)
	{
		int max = QM_MaxTier(i);
		for (int tier = 1; tier <= QM_DM_TIERS; ++tier)
			*status++ = tier > max ? '0' : tier <= client->quartermaster.progress.tier[i] ? '2' : '1';
	}
	*status = 0;
}

static unsigned
QM_ForcedMutations(void)
{
	unsigned forced = 0;
	for (int i = 0; i < MUT_COUNT; ++i)
		if (QM_ZombieState(true, i) == RULE_FORCED)
			forced |= 1u << i;
	return forced;
}

/* Build the active kit just once per join. Persist purchases and player
 * choices separately so a server's grants never replace them. */
void
QM_ApplyLoadout(gclient_t *client)
{
	dm_loadout_t *kit = &client->loadout;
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
	kit->mutations = QM_ForcedMutations();
	for (int i = 0; i < MUT_COUNT; ++i)
		if (QM_ZombieState(true, i) == RULE_EQUIPPED)
			kit->mutations |= 1u << i;
	for (int i = 0; i < MUT_COUNT && QM_CountBits(kit->mutations) < pp_rules.mutation_slots; ++i)
		if (QM_ZombieState(true, i) && (kit->preferred_mutations & kit->owned_mutations & (1u << i)))
			kit->mutations |= 1u << i;
	kit->zombie_ultimate = ZULT_NONE;
	for (int i = 1; i < ZULT_COUNT; ++i)
	{
		int state = QM_ZombieState(false, i);
		if (state == RULE_FORCED || state == RULE_EQUIPPED)
		{
			kit->zombie_ultimate = i;
			break;
		}
		if (state && i == kit->preferred_zombie_ultimate && (kit->owned_zombie_ultimates & (1u << i)))
			kit->zombie_ultimate = i;
	}
}

/* Preserve the stable row numbers used by the client for icons and receipts.
 * Disabled rows are absent from the layout and skipped during navigation. */
static qboolean
QM_RowEnabled(int page, int row)
{
	if (!deathmatch->value || page == QM_PAGE_BAGS)
		return true;
	if (QM_ZombiePage(page))
	{
		qboolean mutation = page == QM_PAGE_MUTATIONS;
		int id = mutation ? row : QM_ZombieUltimateForRow(row);
		return QM_ZombieState(mutation, id) != RULE_DISABLED;
	}
	if (page == QM_PAGE_UPGRADES)
		return QM_MaxTier(row) > 0;
	if (page == QM_PAGE_PERKS)
		return QM_OfferState(true, QM_PerkForRow(row)) != RULE_DISABLED;
	return QM_OfferState(false, QM_UltimateForRow(row)) != RULE_DISABLED;
}

static qboolean
QM_PageEnabled(int page)
{
	if (page == QM_PAGE_BAGS) return false; /* Cosmetic access alone never adds an intermission. */
	if (QM_ZombiePage(page))
	{
		qboolean mutation = page == QM_PAGE_MUTATIONS;
		if (dm_match_mode != MATCH_ZOMBIES || !DM_ZombieGear(NULL, mutation) ||
			(mutation && QM_CountBits(QM_ForcedMutations()) >= pp_rules.mutation_slots))
			return false;
		for (int i = mutation ? 0 : 1; i < (mutation ? MUT_COUNT : ZULT_COUNT); ++i)
		{
			int state = QM_ZombieState(mutation, i);
			if (state && state != RULE_FORCED) return true;
		}
		return false;
	}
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

/* Both sides prepare both kits. Shortcuts follow the visible tab order. */
static qboolean
QM_TabAvailable(const edict_t *player, int page)
{
	if (page == QM_PAGE_BAGS) return Progress_BagPlayer(player);
	/* A live collection must not grant access to a mode's next-life shop. */
	if (player->client->respawn_shop && !player->deadflag && dm_match_mode != MATCH_ZOMBIES)
		return false;
	if (QM_ZombiePage(page) && !DM_ZombieGear(player, page == QM_PAGE_MUTATIONS))
		return false;
	return QM_PageEnabled(page);
}

qboolean
QM_ShopEnabled(void)
{
	if (!deathmatch->value)
		return true;
	for (int i = 0; i < QM_DM_TABS; ++i)
		if (QM_PageEnabled(QM_DMPage(i)))
			return true;
	return false;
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

static qboolean
QM_InMatchPlayer(const edict_t *ent)
{
	return deathmatch->value && !level.intermissiontime && level.intermission_state == INTERMISSION_WAITING &&
		!(ent->svflags & SVF_BOT) && QM_IsPlayer(ent) && !ent->client->pers.spectator;
}

static qboolean
QM_InMatchShop(const edict_t *ent)
{
	return QM_InMatchPlayer(ent) && dm_match_mode != MATCH_SURVIVAL && QM_ShopEnabled();
}

qboolean
QM_CanShopDead(const edict_t *ent)
{
	return ent->deadflag && QM_InMatchShop(ent) && !((int)dmflags->value & DF_FORCE_RESPAWN);
}

qboolean
QM_CanShopLive(const edict_t *ent)
{
	return dm_match_mode == MATCH_ZOMBIES && !ent->deadflag && ent->health > 0 && QM_InMatchShop(ent);
}

qboolean
QM_CanCollect(const edict_t *ent)
{
	if (!Progress_BagPlayer(ent)) return false;
	/* Never hold up forced respawns or a Survival wave. */
	return ent->deadflag ? QM_CanShopDead(ent) : ent->health > 0 && QM_InMatchPlayer(ent);
}

static qboolean
QM_CanBrowse(const edict_t *ent)
{
	return QM_CanShopDead(ent) || QM_CanShopLive(ent) ||
		(ent->client->quartermaster.page == QM_PAGE_BAGS && QM_CanCollect(ent));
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

static int
QM_LifeTier(const gclient_t *client, int upgrade)
{
	return client->gear_deferred ? client->life_tier[upgrade] : QM_Tier(client, upgrade);
}

int
QM_ApplyBonus(const gclient_t *client, int upgrade, int amount, byte *remainder)
{
	if (!deathmatch->value || amount <= 0)
	{
		return amount;
	}

	/* A single grenade or charge tick must benefit even at tier I. */
	int64_t bonus = (int64_t)amount * QM_DMUpgradeBonus(upgrade, QM_LifeTier(client, upgrade)) + *remainder;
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
				int tier = QM_LifeTier(client, QM_BANDOLIER);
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
	return deathmatch->value ? QM_DMUpgradeBonus(QM_ARMOR, QM_LifeTier(client, QM_ARMOR)) : 0;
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
	qboolean infected = DM_IsZombie(ent);
	int count = infected ? ZULT_COUNT : ULT_COUNT;
	if (!QM_TestLoadoutEnabled(ent) || id < ULT_NONE || id >= count)
	{
		return;
	}
	if (id == ULT_NONE)
	{
		char list[512] = "Select and recharge, then press Q\n";
		for (int i = 1; i < count; i++)
		{
			Q_strlcat(list, va("\nF%d  %s", i,
				QM_UltimateName(i, infected)), sizeof(list));
		}
		gi.centerprintf(ent, "%s", list);
		return;
	}
	gclient_t *client = ent->client;
	if (infected)
	{
		Z_EndUltimate(ent);
		client->loadout.zombie_ultimate = id;
		if (client->gear_deferred) client->life_loadout.zombie_ultimate = id;
	}
	else
	{
		client->loadout.ultimate = id;
		if (client->gear_deferred) client->life_loadout.ultimate = id;
	}
	client->deathmatch_round.ultimate_end = 0;
	client->deathmatch_round.ultimate_charge = DM_CHARGE_FULL;
	gi.centerprintf(ent, "%s ready", QM_UltimateName(id, infected));
}

static void QM_BotHumanShop(edict_t *bot);

void
QM_ApplyDeathmatchUpgrades(edict_t *ent)
{
	gclient_t *client = ent->client;
	/* A retained bot has just shopped at intermission. In Zombies keep
	 * the opening balance intact until the first infection is decided. */
	qboolean opening = client->resp.enterframe == level.framenum && client->loadout.initialized;
	QM_ApplyLoadout(client);
	if ((ent->svflags & SVF_BOT) && !opening && !level.intermissiontime &&
		!client->deathmatch_round.verifying_navigation && !client->pers.spectator &&
		!client->resp.spectator && (dm_match_mode != MATCH_ZOMBIES || client->deathmatch_round.in_round))
		QM_BotHumanShop(ent);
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
			if (!DM_IsZombie(ent) && !ent->client->gear_deferred)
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
		if (!DM_IsZombie(ent) && !ent->client->gear_deferred)
			ent->client->deathmatch_round.ultimate_end = 0;
		loadout->ultimate = id;
		if (*owned & bit)
			loadout->preferred_ultimate = id;
	}
	return buying ? "Unlocked and equipped" : "Equipped";
}

static const char *
QM_SelectZombie(edict_t *player, int page, int id)
{
	if (!deathmatch->value || !QM_TabAvailable(player, page))
		return "Unavailable on this server";

	gclient_t *client = player->client;
	dm_loadout_t *kit = &client->loadout;
	qboolean mutation = page == QM_PAGE_MUTATIONS;
	unsigned bit = 1u << id;
	unsigned *owned = mutation ? &kit->owned_mutations : &kit->owned_zombie_ultimates;
	int state = QM_ZombieState(mutation, id);
	if (!state) return "Unavailable on this server";
	if (state == RULE_FORCED) return "Required on this server";
	int price = PP_OfferRules(&pp_rules, page)[id].cost;
	qboolean buying = state == RULE_PURCHASABLE && !(*owned & bit);
	if (mutation)
	{
		if (kit->mutations & bit)
		{
			kit->mutations &= ~bit;
			kit->preferred_mutations &= ~bit;
			return "Unequipped";
		}
		if (QM_CountBits(kit->mutations) >= pp_rules.mutation_slots)
			return "Unequip a mutation first";
	}
	if (buying)
	{
		int *balance = &client->quartermaster.progress.sprues;
		if (*balance < price)
			return "You need more Sprues";
		*balance -= price;
		*owned |= bit;
		G_PlayerSound(player, QM_UPGRADE_SOUND);
	}
	if (mutation)
	{
		kit->mutations |= bit;
		if (*owned & bit)
		{
			/* A smaller server limit can leave a paid choice inactive.
			 * Only displace it if the permanent loadout is already full. */
			if (QM_CountBits(kit->preferred_mutations | bit) > QM_MUTATION_SLOTS)
				kit->preferred_mutations &= kit->mutations;
			kit->preferred_mutations |= bit;
		}
	}
	else
	{
		if (DM_IsZombie(player) && !client->gear_deferred)
			client->deathmatch_round.ultimate_end = 0;
		if (kit->zombie_ultimate == id)
		{
			kit->zombie_ultimate = ZULT_NONE;
			if (kit->preferred_zombie_ultimate == id) kit->preferred_zombie_ultimate = ZULT_NONE;
			return "Unequipped";
		}
		kit->zombie_ultimate = id;
		if (*owned & bit) kit->preferred_zombie_ultimate = id;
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

static int
QM_WeakestPerk(unsigned choices)
{
	int weakest = -1;
	for (int i = 0; i < PERK_COUNT; ++i)
		if ((choices & (1u << i)) && (weakest < 0 || pp_perks[i].cost < pp_perks[weakest].cost))
			weakest = i;
	return weakest;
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
		int replace = QM_WeakestPerk(kit->perks & ~keep & ~QM_ForcedPerks());
		if (replace < 0 || pp_perks[replace].cost >= pp_perks[id].cost)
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
QM_BotStartKit(edict_t *bot)
{
	quartermaster_progress_t *progress = &bot->client->quartermaster.progress;
	dm_loadout_t *kit = &bot->client->loadout;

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
		QM_BotUnlock(bot, true, budget);
	}
	if (ultimates && !kit->ultimate && !QM_BotUnlock(bot, false, progress->sprues))
	{
		return false;
	}

	if (perks && !(kit->perks & ~QM_ForcedPerks())) return false;
	if (perks && QM_CountBits(kit->perks) < QM_PerkLimit())
		QM_BotUnlock(bot, true, progress->sprues);
	return true;
}

/* Use the standard catalog tiers to compare equipment. Discounts, grants
 * and existing ownership change affordability, not the item's rank. */
static int
QM_BotBetter(int page, unsigned choices, int current, unsigned owned, int budget, qboolean *saving)
{
	const pp_offer_def_t *catalog = PP_OfferCatalog(page);
	const pp_offer_t *offers = PP_OfferRules(&pp_rules, page);
	int best = current, top = current;
	for (int id = 0; choices; ++id, choices >>= 1)
	{
		if (!(choices & 1) || (best >= 0 && catalog[id].cost <= catalog[best].cost)) continue;
		if (top < 0 || catalog[id].cost > catalog[top].cost) top = id;
		if (offers[id].state == RULE_PURCHASABLE && !(owned & (1u << id)) && offers[id].cost > budget)
			continue;
		best = id;
	}
	if (saving && best != top) *saving = true;
	return best;
}

static void
QM_BotHumanShop(edict_t *bot)
{
	gclient_t *client = bot->client;
	dm_loadout_t *kit = &client->loadout;
	const bot_personality_t *style = BotCombat_Personality(bot);
	unsigned forced = QM_ForcedPerks();
	qboolean starter = (QM_PageEnabled(QM_PAGE_PERKS) && !(kit->perks & ~forced)) ||
		(QM_PageEnabled(QM_PAGE_ULTIMATES) && !kit->ultimate);
	/* A specialist with an open slot can still finish its initial pair.
	 * Never reapply that plan over a full, upgraded kit. */
	if (style->shop.ultimate && QM_CountBits(kit->perks) < QM_PerkLimit() &&
		kit->ultimate == style->shop.ultimate)
		for (int i = 0; i < 2; ++i)
			if (!(kit->perks & (1u << style->shop.perks[i])) && QM_OfferState(true, style->shop.perks[i]))
				starter = true;
	if (starter)
	{
		qboolean ready = style->shop.ultimate ? QM_BotBuildKit(bot, style) : QM_BotStartKit(bot);
		if (!ready) return;
	}
	else
	{
		qboolean saving = false;
		int *balance = &client->quartermaster.progress.sprues;
		unsigned choices = 0;
		for (int i = 1; i < ULT_COUNT; ++i)
		{
			int state = QM_OfferState(false, i);
			if (state && state != RULE_FORCED) choices |= 1u << i;
		}
		int ult = QM_BotBetter(QM_PAGE_ULTIMATES, choices, kit->ultimate, kit->owned_ultimates, *balance, &saving);
		if (ult != kit->ultimate)
			QM_BotEquip(bot, false, ult, 0);

		/* Fill open slots first, then replace only the weakest optional perk. */
		choices = 0;
		for (int i = 0; i < PERK_COUNT; ++i)
			if (QM_OfferState(true, i) && !((forced | kit->perks) & (1u << i)))
				choices |= 1u << i;
		while (choices)
		{
			int weakest = -1;
			if (QM_CountBits(kit->perks) >= QM_PerkLimit())
			{
				weakest = QM_WeakestPerk(kit->perks & ~forced);
				if (weakest < 0) break;
			}
			int perk = QM_BotBetter(QM_PAGE_PERKS, choices, weakest, kit->owned_perks, *balance, &saving);
			if (perk == weakest || !QM_BotEquip(bot, true, perk, 0)) break;
			choices &= ~(1u << perk);
		}
		if (saving) return;
	}
	while (QM_BotUpgrade(bot, style))
	{
		/* One tier per track per round, including previous lives. */
	}
}

/* Pick from the actual server catalog. Skip disabled and required offers,
 * and keep the cheapest permitted alternative for a bot's first purchase. */
typedef struct
{
	unsigned choices;
	int target, target_price, cheapest, price;
} zombie_plan_t;

static int
QM_BotZombiePrice(const pp_offer_t *offers, unsigned owned, int id)
{
	return offers[id].state == RULE_PURCHASABLE && !(owned & (1u << id)) ? offers[id].cost : 0;
}

/* Preserve the mobility slot while improving the other mutation. Compare
 * only offers in this part of the kit, using the balance left after any
 * reservation for the ultimate. */
static void
QM_BotImproveZombie(const dm_loadout_t *kit, int page, zombie_plan_t *pick, int budget)
{
	qboolean mutation = page == QM_PAGE_MUTATIONS;
	unsigned active = mutation ? kit->mutations : 1u << kit->zombie_ultimate;
	unsigned owned = mutation ? kit->owned_mutations : kit->owned_zombie_ultimates;
	for (int i = 0; i < (mutation ? MUT_COUNT : ZULT_COUNT); ++i)
	{
		if (!(active & pick->choices & (1u << i))) continue;
		pick->target = QM_BotBetter(page, pick->choices, i, owned, budget, NULL);
		pick->target_price = QM_BotZombiePrice(PP_OfferRules(&pp_rules, page), owned, pick->target);
		return;
	}
}

static zombie_plan_t
QM_BotZombiePlan(edict_t *bot, int page, unsigned mask, unsigned plan)
{
	zombie_plan_t pick = {.target = -1, .cheapest = -1, .price = INT_MAX};
	if (!QM_TabAvailable(bot, page)) return pick;
	qboolean mutation = page == QM_PAGE_MUTATIONS;
	dm_loadout_t *kit = &bot->client->loadout;
	unsigned owned = mutation ? kit->owned_mutations : kit->owned_zombie_ultimates;
	const pp_offer_t *offers = PP_OfferRules(&pp_rules, page);
	int ids[MUT_COUNT + ZULT_COUNT], count = 0;
	for (int i = mutation ? 0 : 1; i < (mutation ? MUT_COUNT : ZULT_COUNT); ++i)
	{
		int state = QM_ZombieState(mutation, i);
		if (!state || state == RULE_FORCED || !(mask & (1u << i))) continue;
		ids[count++] = i;
		pick.choices |= 1u << i;
		int cost = QM_BotZombiePrice(offers, owned, i);
		if (cost < pick.price)
		{
			pick.price = cost;
			pick.cheapest = i;
		}
	}
	if (count)
	{
		pick.target = ids[plan % count];
		pick.target_price = QM_BotZombiePrice(offers, owned, pick.target);
	}
	return pick;
}

static void
QM_BotZombieEquip(edict_t *bot, int page, zombie_plan_t pick, int budget, unsigned required)
{
	int id = pick.target;
	if (id < 0) return;
	dm_loadout_t *kit = &bot->client->loadout;
	qboolean mutation = page == QM_PAGE_MUTATIONS;
	unsigned active = mutation ? kit->mutations : 1u << kit->zombie_ultimate;
	if (active & (1u << id)) return;
	unsigned owned = mutation ? kit->owned_mutations : kit->owned_zombie_ultimates;
	const pp_offer_t *offers = PP_OfferRules(&pp_rules, page);
	if (budget < pick.target_price)
	{
		if ((active & pick.choices) || budget < pick.price) return;
		id = pick.cheapest;
	}

	/* Only release an existing choice after the replacement is affordable. */
	if (mutation)
	{
		unsigned replace = active & pick.choices;
		if (!replace && QM_CountBits(active) == pp_rules.mutation_slots)
			replace = active & ~required;
		for (int i = 0; i < MUT_COUNT; ++i)
			if (replace & (1u << i))
			{
				QM_SelectZombie(bot, page, i);
				break;
			}
	}
	QM_SelectZombie(bot, page, id);
	if (mutation ? !(kit->mutations & (1u << id)) : kit->zombie_ultimate != id)
		return;
	if (!(owned & (1u << id)) && offers[id].state == RULE_PURCHASABLE)
		QM_LogBotPurchase(bot, PP_OfferCatalog(page)[id].name, offers[id].cost);
}

void
QM_BotZombieShop(edict_t *bot, qboolean spawning)
{
	const unsigned mobility = (1u << MUT_LEAP) | (1u << MUT_CLAWED_FEET) | (1u << MUT_TENTACLES);
	dm_loadout_t *kit = &bot->client->loadout;
	unsigned plan = bot - g_edicts - 1;
	unsigned required = QM_ForcedMutations();
	unsigned ultimates = ~0u;
	/* Respect opening grants on the first eligible life. On later lives
	 * only forced items are permanent, just as in the player shop. */
	if (spawning && !kit->bot_mutations_started && DM_ZombieGear(bot, true))
	{
		kit->bot_mutations_started = true;
		for (int i = 0; i < MUT_COUNT; ++i)
			if ((kit->mutations & (1u << i)) && QM_ZombieState(true, i) == RULE_EQUIPPED)
				required |= 1u << i;
	}
	if (spawning && !kit->bot_zombie_ultimates_started && DM_ZombieGear(bot, false))
	{
		kit->bot_zombie_ultimates_started = true;
		if (kit->zombie_ultimate && QM_ZombieState(false, kit->zombie_ultimate) == RULE_EQUIPPED)
			ultimates = 0;
	}
	int slots = pp_rules.mutation_slots - QM_CountBits(required);
	zombie_plan_t ult = QM_BotZombiePlan(bot, QM_PAGE_ZOMBIE_ULTIMATES, ultimates, plan);
	zombie_plan_t first = QM_BotZombiePlan(bot, QM_PAGE_MUTATIONS, mobility & ~required, plan);
	zombie_plan_t second = QM_BotZombiePlan(bot, QM_PAGE_MUTATIONS, ~mobility & ~required, plan);
	if (!ult.choices && !first.choices && !second.choices) return;
	/* A fixed mutation occupies its own slot. If all permitted choices
	 * belong to one category, split it so bots can still fill both slots. */
	if (slots == 1)
	{
		if (!required)
			first = QM_BotZombiePlan(bot, QM_PAGE_MUTATIONS, ~0u, plan);
		else if (!first.choices || ((required & mobility) && second.choices))
			first = second;
	}
	else if (slots == 2 && (!first.choices || !second.choices))
	{
		unsigned choices = first.choices | second.choices;
		unsigned single = choices & -choices;
		first = QM_BotZombiePlan(bot, QM_PAGE_MUTATIONS, single, plan);
		second = QM_BotZombiePlan(bot, QM_PAGE_MUTATIONS, choices & ~single, plan);
	}

	int *balance = &bot->client->quartermaster.progress.sprues;
	int budget = *balance;
	QM_BotImproveZombie(kit, QM_PAGE_ZOMBIE_ULTIMATES, &ult, budget);
	/* Reserve flight for the hunters assigned to it. A grappler can
	 * reach a shelf with Tentacles alone even before it can afford both. */
	if ((kit->zombie_ultimate || ult.target == ZULT_WINGS) && budget >= ult.target_price)
		budget -= ult.target_price;
	else if (!kit->zombie_ultimate && ult.choices && budget >= ult.price &&
		!(first.target == MUT_TENTACLES && budget >= first.target_price))
		budget -= ult.price;
	QM_BotImproveZombie(kit, QM_PAGE_MUTATIONS, &first, budget);
	if (slots > 0)
		QM_BotZombieEquip(bot, QM_PAGE_MUTATIONS, first, budget, required);
	QM_BotZombieEquip(bot, QM_PAGE_ZOMBIE_ULTIMATES, ult, *balance, 0);
	if (slots > 1)
	{
		QM_BotImproveZombie(kit, QM_PAGE_MUTATIONS, &second, *balance);
		QM_BotZombieEquip(bot, QM_PAGE_MUTATIONS, second, *balance, required);
	}
}

static void
QM_BotShop(edict_t *bot)
{
	if (dm_match_mode == MATCH_ZOMBIES)
	{
		/* Survivors can prepare for infection too. Once equipped, they
		 * prioritize their human kit until they finish as a zombie. */
		dm_loadout_t *kit = &bot->client->loadout;
		if (DM_IsZombie(bot) || (!kit->zombie_ultimate && QM_TabAvailable(bot, QM_PAGE_ZOMBIE_ULTIMATES)) ||
			(QM_CountBits(kit->mutations) < pp_rules.mutation_slots && QM_TabAvailable(bot, QM_PAGE_MUTATIONS)))
			QM_BotZombieShop(bot, false);
		if (DM_IsZombie(bot))
			return;
	}
	QM_BotHumanShop(bot);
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
	qm_page_t page = ent->client->quartermaster.page;
	int unlocks = QM_UnlockRows(page);
	if (unlocks)
		return unlocks;
	switch (page)
	{
		case QM_PAGE_BAGS:
			return BAG_DONE;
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
		int base = upgrade == QM_HEALTH ? DM_StartingHealth() : 0;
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

enum { QM_SCORE_ROWS = 12 };

static void
QM_SendScores(edict_t *ent)
{
	quartermaster_t *shop = &ent->client->quartermaster;
	edict_t *sorted[MAX_CLIENTS];
	int count = 0;
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *p = &g_edicts[i];
		if (!QM_IsPlayer(p)) continue;
		int j = count++;
		while (j && sorted[j-1]->client->resp.score < p->client->resp.score)
		{
			sorted[j] = sorted[j-1];
			--j;
		}
		sorted[j] = p;
	}
	int pages = Q_max(1, (count + QM_SCORE_ROWS - 1) / QM_SCORE_ROWS);
	shop->score_page %= pages;
	int first = shop->score_page * QM_SCORE_ROWS;
	char layout[1024];
	Q_strlcpy(layout, "quartermaster qmscores xv 16 ", sizeof(layout));
	QM_LayoutLine(layout, 15, va("SCORES   %d/%d READY   %d Sprues",
		shop->ready_count, count, shop->progress.sprues), true);
	QM_LayoutLine(layout, 34, " #  PLAYER             SCORE  STATUS", false);
	for (int i = first; i < count && i < first + QM_SCORE_ROWS; ++i)
	{
		edict_t *p = sorted[i];
		char name[16];
		Q_strlcpy(name, p->client->pers.netname, sizeof(name));
		for (char *c = name; *c; ++c)
			if (*c < ' ' || *c > '~' || *c == '"') *c = '?';
		qboolean ready = (p->svflags & SVF_BOT) || p->client->quartermaster.ready;
		QM_LayoutLine(layout, 49 + 12 * (i - first), va("%3d %-15s %7d   %s",
			i + 1, name, p->client->resp.score, ready ? "READY" : "SHOP"), p == ent);
	}
	if (pages > 1)
		QM_LayoutLine(layout, 197, va("UP/DOWN   PAGE %d OF %d", shop->score_page + 1, pages), false);
	else if (deathmatch->value)
	{
		float end = level.intermissiontime + DM_AWARDS_DURATION + DM_SHOP_DURATION;
		if (level.dm_ready_until) end = Q_min(end, level.dm_ready_until);
		QM_LayoutLine(layout, 197, va("Next match in %ds", (int)ceilf(end - level.time)), false);
	}
	QM_LayoutLine(layout, 216, "A/RT SELECT   UNREADY", true);
	if (deathmatch->value) Q_strlcat(layout, "qmdm ", sizeof(layout));
	gi.WriteByte(svc_layout);
	gi.WriteString(layout);
	gi.unicast(ent, true);
}

static void
QM_SendLayout(edict_t *ent, int upgrade_cost)
{
	const quartermaster_t *shop = &ent->client->quartermaster;
	if (shop->ready && QM_IsOpen() && !ent->client->respawn_shop)
	{
		QM_SendScores(ent);
		return;
	}
	if (shop->page == QM_PAGE_BAGS)
	{
		Progress_BagLayout(ent, (int)ceilf(level.intermissiontime + DM_AWARDS_DURATION +
			DM_SHOP_DURATION - level.time));
		return;
	}
	const quartermaster_progress_t *progress = &shop->progress;
	char layout[1024];
	gitem_t *offers[MAX_ITEMS];
	int refills[QM_RESUPPLY_COUNT];
	int rows = QM_ShopRows(ent, offers, refills);
	qboolean locker = ent->client->base.mode == BASE_LOCKER;
	qboolean respawning = ent->client->respawn_shop;
	qboolean live = respawning && !ent->deadflag;
	qboolean weapons = shop->page == QM_PAGE_WEAPONS;
	qboolean resupply = shop->page == QM_PAGE_RESUPPLY;
	qboolean perk = shop->page == QM_PAGE_PERKS;
	qboolean zombie = QM_ZombiePage(shop->page);
	qboolean mutation = shop->page == QM_PAGE_MUTATIONS;
	qboolean unlocks = QM_UnlockRows(shop->page) != 0;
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
			zombie ? (mutation ? "qmmuts" : "qmzults") : perk ? "qmperks" : "qmults");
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

	QM_LayoutLine(layout, 16, locker ? "BARRACKS / QUARTERMASTER" :
		live ? (dm_match_mode == MATCH_ZOMBIES ? "ZOMBIES / QUARTERMASTER" : "FIELD / QUARTERMASTER") :
		respawning ? "RESPAWN / QUARTERMASTER" :
		deathmatch->value ? "MATCH COMPLETE / QUARTERMASTER" :
		"MISSION COMPLETE / QUARTERMASTER", true);
	QM_LayoutLine(layout, 32, va("%d Sprues", progress->sprues), true);
	if (deathmatch->value)
	{
		int seconds = (int)ceilf(level.intermissiontime + DM_AWARDS_DURATION +
			DM_SHOP_DURATION - level.time);
		static const char *const labels[] = {"PERKS", "ULTIMATES", "UPGRADES", "MUTATIONS", "Z-ULTS", "BAGS"};
		static const char *const short_labels[] = {"PERKS", "ULTS", "GEAR", "MUTATE", "Z-ULTS", "BAGS"};
		char tabs[48] = "";
		for (i = 0; i < QM_DM_TABS; ++i)
		{
			if (!QM_TabAvailable(ent, QM_DMPage(i)))
				continue;
			page_mask |= 1 << i;
			if (*tabs)
				Q_strlcat(tabs, " ", sizeof(tabs));
			const char *label = dm_match_mode == MATCH_ZOMBIES ? short_labels[i] : labels[i];
			Q_strlcat(tabs, shop->page == QM_DMPage(i) ? va("[%s]", label) : label, sizeof(tabs));
		}

		const char *notice = "Changes apply on your next spawn";
		if (dm_match_mode == MATCH_ZOMBIES && unlocks)
			notice = zombie ? "Applies on your next zombie spawn" : "Applies on your next human spawn";
		QM_LayoutLine(layout, 44, respawning ? notice : va("Next round in %ds", seconds), false);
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

		if (zombie)
		{
			int id = mutation ? i : QM_ZombieUltimateForRow(i);
			const char *name = PP_OfferCatalog(shop->page)[id].name;
			int state = QM_ZombieState(mutation, id);
			int cost = state == RULE_PURCHASABLE ? PP_OfferRules(&pp_rules, shop->page)[id].cost : 0;
			unsigned bit = 1u << id;
			qboolean owned = ((mutation ? loadout->owned_mutations : loadout->owned_zombie_ultimates) & bit) != 0;
			qboolean equipped = mutation ? (loadout->mutations & bit) != 0 : loadout->zombie_ultimate == id;
			price = owned ? 0 : cost;
			Com_sprintf(line, sizeof(line), "%c %-17s %8s %4d", marker, name,
				state == RULE_FORCED ? "FORCED" : equipped ? "EQUIPPED" : owned ? "OWNED" :
				state >= RULE_UNLOCKED ? "FREE" : "", cost);
		}
		else if (unlocks)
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

	if (zombie)
	{
		if (focus < rows)
			QM_LayoutLine(layout, 169, mutation ? mutation_description[focus] :
				zombie_ultimate_description[QM_ZombieUltimateForRow(focus)], false);
		QM_LayoutLine(layout, 180, mutation ?
			va("Mutations %d/%d", QM_CountBits(loadout->mutations), pp_rules.mutation_slots) :
			va("Ultimate %d/1", loadout->zombie_ultimate != ZULT_NONE), false);
	}
	else if (unlocks)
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

	QM_LayoutLine(layout, 192, locker || live ? (focus == rows ? "> Close" : "  Close") :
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
		const char *tabs = (page_mask & (page_mask - 1)) ? "LB/RB TABS  " : "";
		QM_LayoutLine(layout, 220, va("%sA/RT SELECT  START %s", tabs,
			live ? "CLOSE" : respawning ? "RESPAWN" : "READY"), false);
	}
	else if (locker)
		QM_LayoutLine(layout, 220, "LB/RB TABS  A/RT SELECT  B BACK", false);
	else
		QM_LayoutLine(layout, 220, "LB/LT RB TABS  A/RT SELECT  START READY", false);
	Q_strlcat(layout, live ? "qmdm qmlive " : respawning ? "qmdm qmspawn " :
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

static void QM_Move(quartermaster_t *shop, int rows, int direction, int page);
static void QM_Tab(edict_t *ent, int index, int direction);

static void
QM_ResetShop(edict_t *ent)
{
	quartermaster_t *shop = &ent->client->quartermaster;
	quartermaster_progress_t progress = shop->progress;

	memset(shop, 0, sizeof(*shop));
	shop->progress = progress;
	if (deathmatch->value)
		QM_ApplyLoadout(ent->client);
	QM_Tab(ent, 0, 0);
	/* Start on the current side without changing the numbered shortcuts. */
	if (DM_IsZombie(ent))
	{
		if (QM_TabAvailable(ent, QM_PAGE_MUTATIONS))
			QM_Move(shop, 0, 0, QM_PAGE_MUTATIONS);
		else if (QM_TabAvailable(ent, QM_PAGE_ZOMBIE_ULTIMATES))
			QM_Move(shop, 0, 0, QM_PAGE_ZOMBIE_ULTIMATES);
	}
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
	ent->client->respawn_shop = false;
	QM_ResetShop(ent);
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
	if (!ent->deadflag)
	{
		client->latched_buttons = 0;
		return;
	}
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

	if (!QM_CanBrowse(ent))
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
		int pages = (shop->squad_size + QM_SCORE_ROWS - 1) / QM_SCORE_ROWS;
		if (direction && pages > 1)
		{
			shop->score_page = (shop->score_page + pages + direction) % pages;
			shop->redraw = true;
		}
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
	else if (shop->page == QM_PAGE_BAGS)
		shop->row = Bag_Move(shop->row, 0, direction);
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
QM_Tab(edict_t *ent, int index, int direction)
{
	quartermaster_t *shop = &ent->client->quartermaster;
	int pages[QM_PAGE_COUNT] = {QM_PAGE_UPGRADES, QM_PAGE_RESUPPLY, QM_PAGE_WEAPONS};
	int count = 3;
	if (deathmatch->value)
	{
		count = 0;
		for (int i = 0; i < QM_DM_TABS; ++i)
			if (QM_TabAvailable(ent, QM_DMPage(i)))
				pages[count++] = QM_DMPage(i);
	}
	if (index >= count)
		return;
	if (count == 1 && direction && pages[0] == QM_PAGE_BAGS && !shop->ready)
	{
		const int screens[] = {0, 1, BAG_WALL};
		int current = !shop->row ? 0 : shop->row < BAG_WALL ? 1 : 2;
		QM_Move(shop, 0, 0, QM_PAGE_BAGS);
		shop->row = screens[(current + direction + 3) % 3];
		return;
	}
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
		shop->score_page = 0;
		Q_strlcpy(shop->feedback, shop->ready ?
			(deathmatch->value ? "Waiting for players" : "Waiting for the squad") : "",
			sizeof(shop->feedback));
	}
	else if (!shop->ready)
	{
		const char *result;
		gclient_t *client = ent->client;
		/* A shop can stay open through the opening infection. Snapshot
		 * the life being edited on the first selection after each spawn. */
		if (shop->page != QM_PAGE_BAGS && client->respawn_shop && !ent->deadflag && !client->gear_deferred)
		{
			client->life_loadout = client->loadout;
			for (int i = 0; i < QM_UPGRADE_COUNT; ++i)
				client->life_tier[i] = QM_Tier(client, i);
			client->gear_deferred = true;
		}

		switch (shop->page)
		{
			case QM_PAGE_BAGS:
				if (shop->row >= BAG_WALL)
				{
					/* Inspect a tile without spending currency on this press. */
					int col, group = Bag_Group(shop->row, &col);
					int page = Bag_GroupPage(group);
					int target = page == QM_PAGE_UPGRADES ? group - BAG_GEAR :
						page == QM_PAGE_BAGS ? group * BAG_COUNT + col + 1 : col;
					if (!QM_TabAvailable(ent, page) || !QM_RowEnabled(page, target))
						result = QM_ZombiePage(page) ? "Visit the Zombies shop" :
							client->respawn_shop && !ent->deadflag ? "Visit the Quartermaster" : "Unavailable";
					else
					{
						QM_Move(shop, 0, 0, page);
						shop->row = target;
						result = "";
					}
					break;
				}
				result = Progress_BagSelect(ent);
				if (!strcmp(result, "New finish") || !strcmp(result, "Crafted") ||
					!strncmp(result, "Duplicate", 9))
					G_PlayerSound(ent, QM_UPGRADE_SOUND);
				break;
			case QM_PAGE_MUTATIONS:
			case QM_PAGE_ZOMBIE_ULTIMATES:
				result = QM_SelectZombie(ent, shop->page, shop->page == QM_PAGE_MUTATIONS ?
					shop->row : QM_ZombieUltimateForRow(shop->row));
				break;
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
		return QM_CanBrowse(ent);
	}
	return QM_IsOpen() && QM_IsPlayer(ent) && !(ent->svflags & SVF_BOT);
}

void
QM_Shortcut(edict_t *ent, const char *action)
{
	gclient_t *client = ent->client;
	quartermaster_t *shop = &client->quartermaster;

	qboolean collection = !strcmp(action, "collection") || !strcmp(action, "unlocks") ||
		!strcmp(action, "bags") || !strcmp(action, "browse");
	if (collection && !Progress_BagPlayer(ent)) return;
	if (!client->respawn_shop && (collection ? QM_CanCollect(ent) :
		!strcmp(action, "open") && (QM_CanShopDead(ent) || QM_CanShopLive(ent))))
	{
		QM_ResetShop(ent);
		client->buttons = 0;
		client->latched_buttons = 0;
		client->respawn_shop = true;
		if (collection) QM_Move(shop, 0, 0, QM_PAGE_BAGS);
	}
	if (!strcmp(action, "open")) return;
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
	else if (collection && !shop->ready)
	{
		qboolean wall = !strcmp(action, "unlocks") || (!strcmp(action, "browse") &&
			shop->page == QM_PAGE_BAGS && shop->row > 0 && shop->row < BAG_WALL);
		QM_Move(shop, 0, 0, QM_PAGE_BAGS);
		shop->row = wall ? BAG_WALL : !strcmp(action, "bags") ? 0 : 1;
	}
	else if (!strcmp(action, "left") || !strcmp(action, "right"))
	{
		int dx = !strcmp(action, "left") ? -1 : 1;
		if (shop->page == QM_PAGE_BAGS && !shop->ready)
		{
			shop->row = Bag_Move(shop->row, dx, 0);
			shop->feedback[0] = 0;
			shop->redraw = true;
		}
		else QM_Tab(ent, 0, dx);
	}
	else if (!strcmp(action, "prev") || !strcmp(action, "next"))
	{
		QM_Tab(ent, 0, !strcmp(action, "prev") ? -1 : 1);
	}
	else if (action[0] >= '1' && action[0] < '1' + QM_DM_TABS && !action[1])
	{
		QM_Tab(ent, action[0] - '1', 0);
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
		QM_Tab(ent, 0, 1);
	}
	else
	{
		QM_Move(shop, rows, (pressed & QM_INPUT_UP) ? -1 : 1, -1);
	}
}

qboolean
QM_Frame(void)
{
	int i, ready = 0, players = 0, humans = 0;
	qboolean shop_timeout = deathmatch->value && level.time >=
		level.intermissiontime + DM_AWARDS_DURATION + DM_SHOP_DURATION;

	for (i = 1; i <= game.maxclients; ++i)
	{
		edict_t *player = &g_edicts[i];

		if (QM_IsPlayer(player))
		{
			++players;
			if (!(player->svflags & SVF_BOT)) ++humans;
			ready += (player->svflags & SVF_BOT) || player->client->quartermaster.ready;
		}
	}

	if (!QM_ShopEnabled() || shop_timeout)
	{
		return true;
	}
	if (players > 0 && ready == players)
	{
		/* Let the last human see the standings too, even in a bot match. */
		if (!deathmatch->value || !humans) return true;
		if (!level.dm_ready_until) level.dm_ready_until = level.time + 3;
		if (level.time >= level.dm_ready_until) return true;
	}
	else
		level.dm_ready_until = 0;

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
