#ifndef PP_RULES_H
#define PP_RULES_H
#include "shared.h"

enum { RULE_DISABLED, RULE_PURCHASABLE, RULE_UNLOCKED, RULE_EQUIPPED, RULE_FORCED };
enum { RI_WEAPON, RI_AMMO, RI_PICKUP };
enum {
	RI_KNIFE, RI_PISTOL, RI_SMG, RI_RIFLE, RI_SHOTGUN, RI_DOUBLE_BARREL,
	RI_THUNDERHEAD, RI_HEAVY_MACHINEGUN, RI_SNIPER_RIFLE, RI_GRENADE_LAUNCHER,
	RI_ROCKET_LAUNCHER, RI_FLAMETHROWER, RI_MORTAR,
	RI_GRENADES, RI_MINES, RI_LIGHT_BULLETS, RI_HEAVY_BULLETS, RI_SHELLS,
	RI_SNIPER_ROUNDS, RI_GL_AMMO, RI_ROCKETS, RI_NAPALM, RI_MORTAR_ROUNDS,
	RI_HEALTH, RI_JACKET, RI_COMBAT, RI_BODY, RI_SHARD, RI_POWER_SCREEN, RI_POWER_SHIELD,
	RI_QUAD, RI_INVULNERABILITY, RI_SILENCER, RI_BREATHER, RI_ENVIRO, RI_ANCIENT_HEAD,
	RI_ADRENALINE, RI_BANDOLIER, RI_PACK, RI_SPRUE, RI_SPRUE_PACK, RI_COUNT
};
/* Keep the old keys readable in existing host profiles. None of these
 * legacy pickups is used by the shipped arenas. Bandolier the upgrade
 * is separate from the retired map item. */
#define PP_RETIRED_PICKUP(id) (((id) >= RI_POWER_SCREEN && (id) <= RI_ANCIENT_HEAD) || \
	(id) == RI_BANDOLIER || (id) == RI_PACK)
typedef struct { const char *key, *name, *classname; int category, ammo; } pp_item_def_t;
typedef struct { const char *key, *name; int cost; } pp_offer_def_t;
typedef struct { int allowed, start, map, drop, replace; } pp_item_rule_t; /* replace -1 = none */
typedef struct { int state, cost; } pp_offer_t;
typedef enum {
	MR_DM_HEALTH, MR_DM_RESPAWN, MR_DM_FRAG, MR_DM_PENALTY, MR_DM_HEAL,
	MR_HILL_RADIUS, MR_HILL_INTERVAL,
	MR_HILL_POINTS, MR_HILL_FRAG, MR_HILL_STARTS, MR_HILL_RESPAWN,
	MR_SURVIVAL_SECONDS, MR_SURVIVAL_BREAK, MR_SURVIVAL_HEALTH,
	MR_SURVIVAL_SWAP, MR_SURVIVAL_TIEBREAK,
	MR_ZOMBIE_HEALTH, MR_ZOMBIE_SPEED, MR_ZOMBIE_JUMP, MR_ZOMBIE_FALL_DAMAGE,
	MR_ZOMBIE_CLAWS, MR_ZOMBIE_COUNT, MR_ZOMBIE_RESPAWN, MR_ZOMBIE_SECONDS, MR_ZOMBIE_BREAK,
	MR_ZOMBIE_SURVIVAL_POINTS, MR_ZOMBIE_SURVIVAL_SPRUES,
	MR_CTF_RETURN, MR_CTF_RADIUS, MR_CTF_AWAY, MR_CTF_RESPAWN,
	MR_ZOMBIE_INFECTION_SPRUES, MR_ZOMBIE_FIRST_BONUS,
	MR_COUNT
} pp_mode_id_t;

typedef struct {
	pp_match_t mode;
	const char *key, *cvar, *label, *help, *suffix;
	int min, max, step, standard;
} pp_mode_rule_t;
extern const pp_mode_rule_t pp_mode_rules[MR_COUNT];

typedef struct { int max_tier, costs[QM_DM_TIERS]; } pp_upgrade_t;
typedef struct {
	int mode_values[MR_COUNT];
	pp_item_rule_t items[RI_COUNT];
	int starting_weapon, map_vehicles;
	int perks_enabled, ultimates_enabled, upgrades_enabled, perk_slots, forced_consumes_slot;
	pp_offer_t perks[PERK_COUNT], ultimates[ULT_COUNT];
	int mutations_enabled, zombie_ultimates_enabled, mutation_slots;
	int bot_mutations, bot_zombie_ultimates;
	int zombie_spawn_charge, zombie_recharge_seconds; /* -1 and 0 inherit survivor settings */
	pp_offer_t mutations[MUT_COUNT], zombie_ultimates[ZULT_COUNT];
	pp_upgrade_t upgrades[QM_TRACK_COUNT];
	int spawn_charge, recharge_seconds, earning_percent, starting_sprues;
	int persistence, retention_days; /* 0 days = forever */
	char group[32];
} pp_rules_t;

extern const pp_item_def_t pp_items[RI_COUNT]; /* ammo index -1 if none */
extern const pp_offer_def_t pp_perks[PERK_COUNT], pp_ultimates[ULT_COUNT], pp_upgrades[QM_TRACK_COUNT];
extern const pp_offer_def_t pp_mutations[MUT_COUNT], pp_zombie_ultimates[ZULT_COUNT];
extern const char *const pp_states[5];
extern const char *const pp_presets[]; /* NULL terminated, "standard" first */
extern pp_rules_t pp_rules; /* active game profile */
/* The rules editor and JSON reader use the same offer IDs as the shop. */
static inline const pp_offer_def_t *PP_OfferCatalog(qm_page_t page)
{
	switch (page) {
	case QM_PAGE_PERKS: return pp_perks;
	case QM_PAGE_ULTIMATES: return pp_ultimates;
	case QM_PAGE_MUTATIONS: return pp_mutations;
	case QM_PAGE_ZOMBIE_ULTIMATES: return pp_zombie_ultimates;
	default: return NULL;
	}
}
static inline pp_offer_t *PP_OfferRules(pp_rules_t *r, qm_page_t page)
{
	switch (page) {
	case QM_PAGE_PERKS: return r->perks;
	case QM_PAGE_ULTIMATES: return r->ultimates;
	case QM_PAGE_MUTATIONS: return r->mutations;
	case QM_PAGE_ZOMBIE_ULTIMATES: return r->zombie_ultimates;
	default: return NULL;
	}
}
#define PP_RULE_ERROR 160
void PP_RulesDefault(pp_rules_t *r);
qboolean PP_RulesPreset(pp_rules_t *r, const char *name);
qboolean PP_RulesName(const char *name); /* 1-31 letters, digits, underscore or hyphen */
qboolean PP_RulesValidate(const pp_rules_t *r, char *error);
qboolean PP_RulesLoad(pp_rules_t *r, const char *dir, const char *name, char *error);
qboolean PP_RulesSave(const pp_rules_t *r, const char *dir, const char *name, char *error);
#endif
