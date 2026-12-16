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
typedef struct { const char *key, *name, *classname; int category, ammo; } pp_item_def_t;
typedef struct { const char *key, *name; int cost; } pp_offer_def_t;
typedef struct { int allowed, start, map, drop, replace; } pp_item_rule_t; /* replace -1 = none */
typedef struct { int state, cost; } pp_offer_t;
typedef struct { int max_tier, costs[QM_DM_TIERS]; } pp_upgrade_t;
typedef struct {
	pp_item_rule_t items[RI_COUNT];
	int starting_weapon, map_vehicles;
	int perks_enabled, ultimates_enabled, upgrades_enabled, perk_slots, forced_consumes_slot;
	pp_offer_t perks[PERK_COUNT], ultimates[ULT_COUNT];
	pp_upgrade_t upgrades[QM_UPGRADE_COUNT];
	int spawn_charge, recharge_seconds, earning_percent, starting_sprues;
	int persistence, retention_days; /* 0 days = forever */
	char group[32];
} pp_rules_t;

extern const pp_item_def_t pp_items[RI_COUNT]; /* ammo index -1 if none */
extern const pp_offer_def_t pp_perks[PERK_COUNT], pp_ultimates[ULT_COUNT], pp_upgrades[QM_UPGRADE_COUNT];
extern const char *const pp_states[5];
extern const char *const pp_presets[]; /* NULL terminated, "standard" first */
extern pp_rules_t pp_rules; /* active game profile */
#define PP_RULE_ERROR 160
void PP_RulesDefault(pp_rules_t *r);
qboolean PP_RulesPreset(pp_rules_t *r, const char *name);
qboolean PP_RulesName(const char *name); /* 1-31 letters, digits, underscore or hyphen */
qboolean PP_RulesValidate(const pp_rules_t *r, char *error);
qboolean PP_RulesLoad(pp_rules_t *r, const char *dir, const char *name, char *error);
qboolean PP_RulesSave(const pp_rules_t *r, const char *dir, const char *name, char *error);
#endif
