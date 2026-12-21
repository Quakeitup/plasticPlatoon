/* The host editor and the server share the same catalog, defaults and validation.
 * Configs reference stable keys, never item numbers or translated labels. */
#include "header/pp_rules.h"
#include "header/pp_json.h"
#include "header/pp_localfile.h"

const char *const pp_states[] = {"disabled", "purchasable", "unlocked", "equipped", "forced"};
const char *const pp_presets[] = {"standard", "snipers", "hooked", "air", "classic", NULL};

/* ID, key, display name, entity, category, ammo, starting count, map, drop */
#define ITEMS(X) \
	X(RI_KNIFE, "knife", "Knife", "weapon_knife", RI_WEAPON, -1, 1, 0, 0) \
	X(RI_PISTOL, "pistol", "Pistol", "weapon_blaster", RI_WEAPON, RI_LIGHT_BULLETS, 1, 0, 0) \
	X(RI_SMG, "smg", "SMG", "weapon_smg", RI_WEAPON, RI_LIGHT_BULLETS, 0, 1, 1) \
	X(RI_RIFLE, "rifle", "Rifle", "weapon_machinegun", RI_WEAPON, RI_HEAVY_BULLETS, 0, 1, 1) \
	X(RI_SHOTGUN, "shotgun", "Shotgun", "weapon_shotgun", RI_WEAPON, RI_SHELLS, 0, 1, 1) \
	X(RI_DOUBLE_BARREL, "double_barrel", "Double Barrel", "weapon_supershotgun", RI_WEAPON, RI_SHELLS, 0, 1, 1) \
	X(RI_THUNDERHEAD, "thunderhead", "Thunderhead", "weapon_thunderhead", RI_WEAPON, RI_SHELLS, 0, 1, 1) \
	X(RI_HEAVY_MACHINEGUN, "heavy_machinegun", "Heavy Machinegun", "weapon_chaingun", RI_WEAPON, RI_HEAVY_BULLETS, 0, 1, 1) \
	X(RI_SNIPER_RIFLE, "sniper_rifle", "Sniper Rifle", "weapon_railgun", RI_WEAPON, RI_SNIPER_ROUNDS, 0, 1, 1) \
	X(RI_GRENADE_LAUNCHER, "grenade_launcher", "Grenade Launcher", "weapon_grenadelauncher", RI_WEAPON, RI_GL_AMMO, 0, 1, 1) \
	X(RI_ROCKET_LAUNCHER, "rocket_launcher", "Rocket Launcher", "weapon_rocketlauncher", RI_WEAPON, RI_ROCKETS, 0, 1, 1) \
	X(RI_FLAMETHROWER, "flamethrower", "M1 Flamethrower", "weapon_hyperblaster", RI_WEAPON, RI_NAPALM, 0, 1, 1) \
	X(RI_MORTAR, "mortar", "Mortar Cannon", "weapon_bfg", RI_WEAPON, RI_MORTAR_ROUNDS, 0, 1, 1) \
	X(RI_GRENADES, "grenades", "Grenades", "ammo_grenades", RI_AMMO, -1, 0, 1, 1) \
	X(RI_MINES, "mines", "Proximity Mines", "ammo_prox_mines", RI_AMMO, -1, 0, 1, 1) \
	X(RI_LIGHT_BULLETS, "light_bullets", "Light Bullets", "ammo_light_bullets", RI_AMMO, -1, 50, 1, 1) \
	X(RI_HEAVY_BULLETS, "heavy_bullets", "Heavy Bullets", "ammo_bullets", RI_AMMO, -1, 0, 1, 1) \
	X(RI_SHELLS, "shells", "Shells", "ammo_shells", RI_AMMO, -1, 0, 1, 1) \
	X(RI_SNIPER_ROUNDS, "sniper_rounds", "Sniper Rounds", "ammo_slugs", RI_AMMO, -1, 0, 1, 1) \
	X(RI_GL_AMMO, "gl_ammo", "GL Ammo", "ammo_gl_rounds", RI_AMMO, -1, 0, 1, 1) \
	X(RI_ROCKETS, "rockets", "Rockets", "ammo_rockets", RI_AMMO, -1, 0, 1, 1) \
	X(RI_NAPALM, "napalm", "Napalm", "ammo_cells", RI_AMMO, -1, 0, 1, 1) \
	X(RI_MORTAR_ROUNDS, "mortar_rounds", "Mortar Rounds", "ammo_mortar_rounds", RI_AMMO, -1, 0, 1, 1) \
	X(RI_HEALTH, "health", "Health", "item_health", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_JACKET, "jacket", "Jacket Armor", "item_armor_jacket", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_COMBAT, "combat", "Combat Armor", "item_armor_combat", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_BODY, "body", "Body Armor", "item_armor_body", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_SHARD, "shard", "Armor Shard", "item_armor_shard", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_POWER_SCREEN, "power_screen", "Power Screen", "item_power_screen", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_POWER_SHIELD, "power_shield", "Power Shield", "item_power_shield", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_QUAD, "quad", "Quad Damage", "item_quad", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_INVULNERABILITY, "invulnerability", "Invulnerability", "item_invulnerability", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_SILENCER, "silencer", "Silencer", "item_silencer", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_BREATHER, "breather", "Rebreather", "item_breather", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_ENVIRO, "enviro", "Environment Suit", "item_enviro", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_ANCIENT_HEAD, "ancient_head", "Ancient Head", "item_ancient_head", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_ADRENALINE, "adrenaline", "Adrenaline", "item_adrenaline", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_BANDOLIER, "bandolier", "Bandolier", "item_bandolier", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_PACK, "pack", "Ammo Pack", "item_pack", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_SPRUE, "sprue", "Sprue", "item_sprue", RI_PICKUP, -1, 0, 1, 1) \
	X(RI_SPRUE_PACK, "sprue_pack", "Sprue Pack", "item_sprue_pack", RI_PICKUP, -1, 0, 1, 1)
#define ITEM_DEF(id, key, label, entity, category, ammo, start, map, drop) [id] = {key, label, entity, category, ammo},
const pp_item_def_t pp_items[RI_COUNT] = { ITEMS(ITEM_DEF) };

#define PERKS(X) \
	X(PERK_ITEM_MAGNET, item_magnet, "Item Magnet", 50) \
	X(PERK_PARACHUTE, parachute, "Parachute", 75) \
	X(PERK_SALVAGE, salvage, "Salvage", 125) \
	X(PERK_STICKY_BOOTS, sticky_boots, "Sticky Boots", 150) \
	X(PERK_STRAPPED, strapped, "Strapped", 175) \
	X(PERK_SPRUE_SPREE, sprue_spree, "Sprue Spree", 200) \
	X(PERK_GRAPPLING_HOOK, grappling_hook, "Grappling Hook", 250) \
	X(PERK_CRACKSHOT, crackshot, "Crackshot", 300) \
	X(PERK_GRENADIER, grenadier, "Grenadier", 400) \
	X(PERK_DUAL_PISTOLS, dual_pistols, "Dual Pistols", 500)
#define ULTIMATES(X) \
	X(ULT_RESUPPLY, resupply, "Resupply", 25) \
	X(ULT_SHOCKWAVE, shockwave, "Shockwave", 50) \
	X(ULT_MEDIC, medic, "Medic", 150) \
	X(ULT_MOUNTED, mounted, "Mounted", 200) \
	X(ULT_HARD_SHELL, hard_shell, "Hard Shell", 200) \
	X(ULT_ULTRASPEED, ultraspeed, "Ultraspeed", 300) \
	X(ULT_POWER_SURGE, power_surge, "Power Surge", 500) \
	X(ULT_BATTLE_TANK, battle_tank, "Battle Tank", 600) \
	X(ULT_AIR_SUPPORT, air_support, "Air Support", 750) \
	X(ULT_HELICOPTER, helicopter, "Helicopter", 1000)

#define MUTATIONS(X) \
	X(MUT_LUNGE, lunge, "Lunge", 75) \
	X(MUT_LEAP, leap, "Leap", 50) \
	X(MUT_TOXIC_FUMES, toxic_fumes, "Toxic Fumes", 100) \
	X(MUT_FEAST, feast, "Feast", 125) \
	X(MUT_BLOAT, bloat, "Bloat", 150) \
	X(MUT_CLAWED_FEET, clawed_feet, "Clawed Feet", 175) \
	X(MUT_VOLATILE_SPORES, volatile_spores, "Volatile Spores", 225) \
	X(MUT_CARAPACE, carapace, "Carapace", 200) \
	X(MUT_TENTACLES, tentacles, "Tentacles", 400) \
	X(MUT_UNNATURAL_SENSES, unnatural_senses, "Unnatural Senses", 300)
#define ZOMBIE_ULTIMATES(X) \
	X(ZULT_RAGE, rage, "Rage", 75) \
	X(ZULT_VOMIT, vomit, "Vomit", 125) \
	X(ZULT_INVISIBILITY, invisibility, "Invisibility", 300) \
	X(ZULT_WINGS, wings, "Wings", 350) \
	X(ZULT_QUANTUM_TUNNELING, quantum_tunneling, "Quantum Tunneling", 250) \
	X(ZULT_MONSTROSITY, monstrosity, "Monstrosity", 750)

#define OFFER(id, key, label, cost) [id] = {#key, label, cost},
const pp_offer_def_t pp_perks[PERK_COUNT] = { PERKS(OFFER) };
const pp_offer_def_t pp_ultimates[ULT_COUNT] = { ULTIMATES(OFFER) };
const pp_offer_def_t pp_mutations[MUT_COUNT] = { MUTATIONS(OFFER) };
const pp_offer_def_t pp_zombie_ultimates[ZULT_COUNT] = { ZOMBIE_ULTIMATES(OFFER) };
const pp_offer_def_t pp_upgrades[QM_TRACK_COUNT] = {
	[QM_HEALTH] = {"reinforced_body", "Reinforced Body", 0},
	[QM_ARMOR] = {"reinforced_vest", "Reinforced Vest", 0},
	[QM_BANDOLIER] = {"bandolier", "Bandolier", 0},
	[QM_FIELD_TRAINING] = {"field_training", "Field Training", 0},
	[QM_LUCKY_SOLDIER] = {"lucky_soldier", "Lucky Soldier", 0},
	[QM_THICK_SKIN] = {"thick_skin", "Thick Skin", 0},
	[QM_SHARP_CLAWS] = {"sharp_claws", "Sharp Claws", 0},
	[QM_PUTREFACTION] = {"putrefaction", "Putrefaction", 0},
	[QM_REANIMATION] = {"reanimation", "Reanimation", 0},
	[QM_SCAVENGER] = {"scavenger", "Scavenger", 0}
};

#define INITIAL_OFFER(id, key, label, cost) [id] = {RULE_PURCHASABLE, cost},
#define TRACK {5, {50, 100, 250, 500, 1000}}
#define INITIAL_ITEM(id, key, label, entity, category, ammo, start, map, drop) \
	[id] = {!PP_RETIRED_PICKUP(id), start, map && !PP_RETIRED_PICKUP(id), drop && !PP_RETIRED_PICKUP(id), -1},
/* Shared by the host editor, server menu, config overrides and JSON schema. */
#define MODE_RULES(X) \
	X(MR_DM_HEALTH, MATCH_DEATHMATCH, dm_health, "Starting health", 100, 1, 500, 5, "", "Before health upgrades") \
	X(MR_DM_RESPAWN, MATCH_DEATHMATCH, dm_respawn, "Respawn delay", 1, 0, 30, 1, "s", "Wait after a death") \
	X(MR_DM_FRAG, MATCH_DEATHMATCH, dm_frag, "Points per frag", 1, 1, 10, 1, "", "For each enemy kill") \
	X(MR_DM_PENALTY, MATCH_DEATHMATCH, dm_penalty, "Point penalty", 1, 0, 10, 1, "", "Suicides and team kills") \
	X(MR_DM_HEAL, MATCH_DEATHMATCH, dm_heal, "Heal per frag", 0, 0, 200, 5, "", "Capped at max health") \
	X(MR_HILL_RADIUS, MATCH_HILL, hill_radius, "Hill radius", HILL_RADIUS, 64, 384, 8, "", "Distance from the center") \
	X(MR_HILL_INTERVAL, MATCH_HILL, hill_interval, "Hold time", 1, 1, 30, 1, "s", "Time between awards") \
	X(MR_HILL_POINTS, MATCH_HILL, hill_points, "Hold points", 1, 1, 10, 1, "", "Points per hold interval") \
	X(MR_HILL_FRAG, MATCH_HILL, hill_frag, "Points per frag", 1, 0, 10, 1, "", "0 for hill points only") \
	X(MR_HILL_STARTS, MATCH_HILL, hill_starts, "Use player starts", 0, 0, 1, 1, "", "Off favors weapon sites") \
	X(MR_HILL_RESPAWN, MATCH_HILL, hill_respawn, "Respawn delay", 1, 0, 30, 1, "s", "Wait after a death") \
	X(MR_SURVIVAL_SECONDS, MATCH_SURVIVAL, survival_seconds, "Round length", 180, 15, 1800, 15, "s", "Time until timeout") \
	X(MR_SURVIVAL_BREAK, MATCH_SURVIVAL, survival_break, "Round break", 4, 1, 30, 1, "s", "Pause after each round") \
	X(MR_SURVIVAL_HEALTH, MATCH_SURVIVAL, survival_health, "Starting health", 100, 1, 500, 5, "", "Before health upgrades") \
	X(MR_SURVIVAL_SWAP, MATCH_SURVIVAL, survival_swap, "Swap bases", 1, 0, 1, 1, "", "Alternate sides in teams") \
	X(MR_SURVIVAL_TIEBREAK, MATCH_SURVIVAL, survival_tiebreak, "Health tie-break", 0, 0, 1, 1, "", "Most HP at timeout wins") \
	X(MR_ZOMBIE_HEALTH, MATCH_ZOMBIES, zombie_health, "Starting health", 125, 1, 500, 5, "", "HP on each zombie life") \
	X(MR_ZOMBIE_SPEED, MATCH_ZOMBIES, zombie_speed, "Run speed", 125, 25, 300, 5, "%", "Relative to survivors") \
	X(MR_ZOMBIE_JUMP, MATCH_ZOMBIES, zombie_jump, "Jump height", 150, 25, 500, 5, "%", "Relative to survivors") \
	X(MR_ZOMBIE_FALL_DAMAGE, MATCH_ZOMBIES, zombie_fall_damage, "Fall damage", 0, 0, 300, 5, "%", "0% grants fall immunity") \
	X(MR_ZOMBIE_CLAWS, MATCH_ZOMBIES, zombie_claws, "Claw damage", 45, 1, 200, 5, "", "Lunge adds 45 damage") \
	X(MR_ZOMBIE_COUNT, MATCH_ZOMBIES, zombie_count, "Initial zombies", 1, 1, 32, 1, "", "Always keeps 1 survivor") \
	X(MR_ZOMBIE_RESPAWN, MATCH_ZOMBIES, zombie_respawn, "Respawn delay", 1, 0, 30, 1, "s", "Also after conversion") \
	X(MR_ZOMBIE_SECONDS, MATCH_ZOMBIES, zombie_seconds, "Round length", 180, 15, 1800, 15, "s", "Survive the timer") \
	X(MR_ZOMBIE_BREAK, MATCH_ZOMBIES, zombie_break, "Round break", 4, 1, 30, 1, "s", "Pause after each round") \
	X(MR_ZOMBIE_INFECTION_SPRUES, MATCH_ZOMBIES, zombie_infection_sprues, "Infection Sprues", 10, 0, 500, 5, "", "Base Sprues per infected survivor") \
	X(MR_ZOMBIE_FIRST_BONUS, MATCH_ZOMBIES, zombie_first_bonus, "First infection", 10, 0, 500, 5, "", "Extra Sprues for an opening zombie") \
	X(MR_ZOMBIE_SURVIVAL_POINTS, MATCH_ZOMBIES, zombie_survival_points, "Survival points", 5, 0, 50, 1, "", "Points per surviving human") \
	X(MR_ZOMBIE_SURVIVAL_SPRUES, MATCH_ZOMBIES, zombie_survival_sprues, "Survival Sprues", 25, 0, 500, 5, "", "Base Sprues per surviving human") \
	X(MR_CTF_RETURN, MATCH_CTF, ctf_return, "Flag return", 20, 1, 180, 1, "s", "Auto-return delay") \
	X(MR_CTF_RADIUS, MATCH_CTF, ctf_radius, "Touch radius", 48, 32, 144, 4, "", "Steal, return or score") \
	X(MR_CTF_AWAY, MATCH_CTF, ctf_away, "Capture while away", 0, 0, 1, 1, "", "Score with flag missing") \
	X(MR_CTF_RESPAWN, MATCH_CTF, ctf_respawn, "Respawn delay", 1, 0, 30, 1, "s", "Wait after a death")
#define MODE_DEF(id, mode, key, label, start, min, max, step, suffix, help) \
	[id] = {mode, #key, "sv_" #key, label, help, suffix, min, max, step, start},
const pp_mode_rule_t pp_mode_rules[MR_COUNT] = { MODE_RULES(MODE_DEF) };
#define INITIAL_MODE(id, mode, key, label, start, min, max, step, suffix, help) [id] = start,
#define STANDARD { \
	.mode_values = { MODE_RULES(INITIAL_MODE) }, \
	.items = { ITEMS(INITIAL_ITEM) }, \
	.starting_weapon = RI_PISTOL, .map_vehicles = 1, .perks_enabled = 1, .ultimates_enabled = 1, .upgrades_enabled = 1, \
	.perk_slots = 2, .forced_consumes_slot = 1, .perks = { PERKS(INITIAL_OFFER) }, \
	.ultimates = { ULTIMATES(INITIAL_OFFER) }, .upgrades = { TRACK, TRACK, TRACK, TRACK, TRACK, TRACK, TRACK, TRACK, TRACK, TRACK }, \
	.mutations_enabled = 1, .zombie_ultimates_enabled = 1, .mutation_slots = QM_MUTATION_SLOTS, \
	.bot_mutations = 1, .bot_zombie_ultimates = 1, .zombie_spawn_charge = -1, \
	.mutations = { MUTATIONS(INITIAL_OFFER) }, .zombie_ultimates = { ZOMBIE_ULTIMATES(INITIAL_OFFER) }, \
	.recharge_seconds = 200, .earning_percent = 100, .persistence = true, .group = "main" \
}
pp_rules_t pp_rules = STANDARD;

void
PP_RulesDefault(pp_rules_t *r)
{
	static const pp_rules_t standard = STANDARD;
	*r = standard;
}

qboolean
PP_RulesPreset(pp_rules_t *r, const char *name)
{
	int i;
	for (i = 0; pp_presets[i]; i++)
		if (!strcmp(name, pp_presets[i]))
			break;
	if (!pp_presets[i])
		return false;

	PP_RulesDefault(r);
	r->persistence = !strcmp(name, "standard");
	if (!strcmp(name, "hooked"))
	{
		r->perks[PERK_GRAPPLING_HOOK].state = RULE_FORCED;
		r->perks[PERK_SPRUE_SPREE].state = RULE_FORCED;
		r->forced_consumes_slot = false;
		r->earning_percent = 200;
	}
	else if (!strcmp(name, "air"))
	{
		r->perks_enabled = r->upgrades_enabled = false;
		for (i = 1; i < ULT_COUNT; i++)
			r->ultimates[i].state = i == ULT_HELICOPTER ? RULE_FORCED : RULE_DISABLED;
		r->spawn_charge = 100;
		r->recharge_seconds = 15;
	}
	else if (!strcmp(name, "classic") || !strcmp(name, "snipers"))
	{
		r->perks_enabled = r->ultimates_enabled = r->upgrades_enabled = false;
		r->items[RI_SPRUE].allowed = r->items[RI_SPRUE_PACK].allowed = false;
		r->earning_percent = 0;
		if (!strcmp(name, "snipers"))
		{
			for (i = 0; i < RI_COUNT; i++)
			{
				if (pp_items[i].category == RI_PICKUP)
					continue;
				r->items[i] = (pp_item_rule_t){0, 0, 0, 0, RI_SNIPER_ROUNDS};
			}
			r->map_vehicles = false;
			r->starting_weapon = RI_SNIPER_RIFLE;
			r->items[RI_SNIPER_RIFLE] = (pp_item_rule_t){1, 1, 0, 0, RI_SNIPER_ROUNDS};
			r->items[RI_SNIPER_ROUNDS] = (pp_item_rule_t){1, 15, 1, 0, -1};
		}
	}
	return true;
}

qboolean
PP_RulesName(const char *name)
{
	const char *chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
	return name && *name && strlen(name) < 32 && !name[strspn(name, chars)];
}

static qboolean
Fail(char *error, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	vsnprintf(error, PP_RULE_ERROR, format, args);
	va_end(args);
	return false;
}

/* Walk the same schema when reading, checking menu edits and writing a profile.
 * Absent properties inherit from the chosen preset. */
typedef struct
{
	json_value_t *object;
	FILE *out;
	char *error;
	int count, depth;
} fields_t;

static json_value_t *
Field(fields_t *f, const char *key)
{
	json_value_t *v = JSON_GetMember(f->object, key);
	if (f->out)
		fprintf(f->out, "%s\n%*s\"%s\": ", f->count ? "," : "", 2 * f->depth, "", key);
	if (v || f->out)
		f->count++;
	return v;
}

static qboolean
Section(fields_t *parent, fields_t *child, const char *name)
{
	*child = (fields_t){Field(parent, name), parent->out, parent->error, 0, parent->depth + 1};
	if (child->object && !JSON_IsObject(child->object))
		return Fail(parent->error, "Expected an object for %s", name);
	if (child->out)
		fputc('{', child->out);
	return true;
}

static qboolean
End(fields_t *f, const char *key)
{
	if (f->object && f->count != f->object->child_count)
		return Fail(f->error, "Unknown or duplicate setting in %s", key);
	if (f->out)
		fprintf(f->out, "\n%*s}", 2 * (f->depth - 1), "");
	return true;
}

static qboolean
Number(json_value_t *v, int *value, int min, int max)
{
	if (v)
	{
		double n = JSON_GetNumber(v, -1);
		if (!(n >= min && n <= max) || n != (int)n)
			return false;
		*value = (int)n;
	}
	return *value >= min && *value <= max;
}

static qboolean
Integer(fields_t *f, const char *key, int *value, int min, int max)
{
	if (!Number(Field(f, key), value, min, max))
		return Fail(f->error, "%s must be %d to %d", key, min, max);
	if (f->out)
		fprintf(f->out, "%d", *value);
	return true;
}

static qboolean
Toggle(fields_t *f, const char *key, int *value)
{
	json_value_t *v = Field(f, key);
	if (v && !JSON_IsBool(v))
		return Fail(f->error, "%s must be true or false", key);
	if (v)
		*value = v->bool_val;
	if (f->out)
		fputs(*value ? "true" : "false", f->out);
	return true;
}

static qboolean
ItemKey(fields_t *f, const char *key, int *id)
{
	json_value_t *v = Field(f, key);
	if (v)
	{
		const char *s = JSON_GetString(v, "");
		*id = -1;
		if (strcmp(s, "none"))
		{
			for (*id = 0; *id < RI_COUNT; (*id)++)
				if (!strcmp(s, pp_items[*id].key))
					break;
		}
	}
	if (*id < -1 || *id >= RI_COUNT)
		return Fail(f->error, "Invalid item for %s", key);
	if (f->out)
		fprintf(f->out, "\"%s\"", *id < 0 ? "none" : pp_items[*id].key);
	return true;
}

static qboolean
Items(fields_t *root, pp_rules_t *r)
{
	fields_t items, it;
	if (!ItemKey(root, "starting_weapon", &r->starting_weapon) ||
		!Toggle(root, "map_vehicles", &r->map_vehicles) || !Section(root, &items, "items"))
		return false;
	for (int i = 0; i < RI_COUNT; i++)
	{
		pp_item_rule_t *a = &r->items[i];
		const pp_item_def_t *d = &pp_items[i];
		if (items.out && PP_RETIRED_PICKUP(i))
			continue;
		if (!Section(&items, &it, d->key) ||
			!Toggle(&it, "allowed", &a->allowed) ||
			(d->category != RI_PICKUP && !Integer(&it, "start", &a->start, 0, d->category == RI_WEAPON ? 1 : 999)) ||
			!Toggle(&it, "map", &a->map) ||
			!Toggle(&it, "drop", &a->drop) ||
			!ItemKey(&it, "replace", &a->replace) || !End(&it, d->key))
			return false;
		if (PP_RETIRED_PICKUP(i))
			*a = (pp_item_rule_t){.replace = -1};
		else if (PP_RETIRED_PICKUP(a->replace))
			a->replace = -1;
	}
	if (!End(&items, "items"))
		return false;
	for (int i = 0; i < RI_COUNT; i++)
	{
		int target = r->items[i].replace;
		if (target >= 0 && (target == i || !r->items[target].allowed))
			return Fail(root->error, "Invalid replacement for %s", pp_items[i].name);
	}
	int id = r->starting_weapon;
	if (id < 0 || pp_items[id].category != RI_WEAPON || !r->items[id].allowed || !r->items[id].start)
		return Fail(root->error, "Choose an allowed starting weapon");
	int ammo = pp_items[id].ammo;
	if (ammo >= 0 && (!r->items[ammo].allowed || r->items[ammo].start < (id == RI_DOUBLE_BARREL ? 2 : 1)))
		return Fail(root->error, "Give starting %s", pp_items[ammo].name);
	return true;
}

static qboolean
Offers(fields_t *root, pp_rules_t *r, qm_page_t page)
{
	fields_t section, offer;
	qboolean zombie = QM_ZombiePage(page);
	qboolean perk = page == QM_PAGE_PERKS || page == QM_PAGE_MUTATIONS;
	const char *key = zombie ? (perk ? "mutations" : "zombie_ultimates") : (perk ? "perks" : "ultimates");
	int *enabled = zombie ? (perk ? &r->mutations_enabled : &r->zombie_ultimates_enabled) :
		(perk ? &r->perks_enabled : &r->ultimates_enabled);
	const pp_offer_def_t *catalog = PP_OfferCatalog(page);
	pp_offer_t *offers = PP_OfferRules(r, page);
	if (!Section(root, &section, key) || !Toggle(&section, "enabled", enabled))
		return false;
	if (zombie && !Toggle(&section, "bots", perk ? &r->bot_mutations : &r->bot_zombie_ultimates))
		return false;
	int *slots = zombie ? &r->mutation_slots : &r->perk_slots;
	if (perk)
	{
		if (!Integer(&section, "slots", slots, 0, zombie ? QM_MUTATION_SLOTS : PERK_COUNT) ||
			(!zombie && !Toggle(&section, "forced_consumes_slot", &r->forced_consumes_slot)))
			return false;
	}
	else if (zombie)
	{
		/* Omitted settings keep tracking the shared meter, including after edits. */
		if ((r->zombie_spawn_charge != -1 || JSON_GetMember(section.object, "spawn_charge")) &&
			!Integer(&section, "spawn_charge", &r->zombie_spawn_charge, 0, 100))
			return false;
		if ((r->zombie_recharge_seconds || JSON_GetMember(section.object, "recharge_seconds")) &&
			!Integer(&section, "recharge_seconds", &r->zombie_recharge_seconds, 1, 600))
			return false;
	}
	else if (!Integer(&section, "spawn_charge", &r->spawn_charge, 0, 100) ||
		!Integer(&section, "recharge_seconds", &r->recharge_seconds, 1, 600))
		return false;
	int used = 0;
	for (int row = 0; row < QM_UnlockRows(page); row++)
	{
		int i = perk ? row : row + 1;
		const char *name = catalog[i].key;
		pp_offer_t *o = &offers[i];
		if (!Section(&section, &offer, name))
			return false;
		json_value_t *v = Field(&offer, "state");
		if (v)
		{
			for (o->state = 0; o->state <= RULE_FORCED; o->state++)
				if (!strcmp(JSON_GetString(v, ""), pp_states[o->state]))
					break;
		}
		if (o->state < 0 || o->state > RULE_FORCED)
			return Fail(root->error, "Unknown state for %s", name);
		if (offer.out)
			fprintf(offer.out, "\"%s\"", pp_states[o->state]);
		if (!Integer(&offer, "cost", &o->cost, 0, 99999) || !End(&offer, name))
			return false;
		if (o->state == RULE_EQUIPPED || (o->state == RULE_FORCED && (!perk || zombie || r->forced_consumes_slot)))
			used++;
	}
	if (*enabled && used > (perk ? *slots : 1))
		return Fail(root->error, "Too many forced or equipped %s", key);
	return End(&section, key);
}

static qboolean
Schema(fields_t *root, pp_rules_t *r)
{
	fields_t section, track;
	json_value_t *v;
	if (!Section(root, &section, "modes"))
		return false;
	for (int i = 0; i < MR_COUNT; ++i)
	{
		const pp_mode_rule_t *rule = &pp_mode_rules[i];
		if (rule->max == 1 ? !Toggle(&section, rule->key, &r->mode_values[i]) :
			!Integer(&section, rule->key, &r->mode_values[i], rule->min, rule->max))
			return false;
	}
	if (!End(&section, "modes") || !Items(root, r) || !Offers(root, r, QM_PAGE_PERKS) || !Offers(root, r, QM_PAGE_ULTIMATES) ||
		!Offers(root, r, QM_PAGE_MUTATIONS) || !Offers(root, r, QM_PAGE_ZOMBIE_ULTIMATES) ||
		!Section(root, &section, "upgrades") || !Toggle(&section, "enabled", &r->upgrades_enabled))
		return false;
	for (int i = 0; i < QM_TRACK_COUNT; i++)
	{
		pp_upgrade_t *u = &r->upgrades[i];
		const char *key = pp_upgrades[i].key;
		if (!Section(&section, &track, key) ||
			!Integer(&track, "max_tier", &u->max_tier, 0, QM_DM_TIERS))
			return false;
		v = Field(&track, "costs");
		if (v && (!JSON_IsArray(v) || v->child_count != QM_DM_TIERS))
			return Fail(root->error, "Supply five prices for %s", key);
		for (int j = 0; j < QM_DM_TIERS; j++)
		{
			if (!Number(JSON_GetIndex(v, j), &u->costs[j], 0, 99999))
				return Fail(root->error, "Invalid price for %s", key);
			if (root->out)
				fprintf(root->out, "%s%d%s", j ? ", " : "[", u->costs[j], j == QM_DM_TIERS - 1 ? "]" : "");
		}
		if (!End(&track, key))
			return false;
	}
	if (!End(&section, "upgrades") ||
		!Section(root, &section, "economy") ||
		!Integer(&section, "earning_percent", &r->earning_percent, 0, 1000) ||
		!Integer(&section, "starting_sprues", &r->starting_sprues, 0, 99999) ||
		!End(&section, "economy") ||
		!Section(root, &section, "progression") ||
		!Toggle(&section, "enabled", &r->persistence) ||
		!Integer(&section, "retention_days", &r->retention_days, 0, 36500))
		return false;
	v = Field(&section, "group");
	const char *group = v ? JSON_GetString(v, "") : r->group;
	if (!PP_RulesName(group))
		return Fail(root->error, "Invalid group name");
	if (v)
		Q_strlcpy(r->group, group, sizeof(r->group));
	if (root->out)
		fprintf(root->out, "\"%s\"", group);
	return End(&section, "progression") && End(root, "ruleset");
}

qboolean
PP_RulesValidate(const pp_rules_t *r, char *error)
{
	pp_rules_t copy = *r;
	fields_t root = {NULL, NULL, error, 0, 1};
	error[0] = 0;
	return Schema(&root, &copy);
}

qboolean
PP_RulesLoad(pp_rules_t *r, const char *dir, const char *name, char *error)
{
	char path[MAX_OSPATH + 64], text[32769];
	pp_rules_t candidate;
	error[0] = 0;
	if (PP_RulesPreset(r, name))
		return true;
	if (!PP_RulesName(name) || strlen(dir) >= MAX_OSPATH)
		return Fail(error, "Invalid ruleset path or name");
	snprintf(path, sizeof(path), "%s/rulesets/%s.json", dir, name);
	FILE *file = fopen(path, "rb");
	if (!file)
		return Fail(error, "Cannot open rulesets/%s.json", name);
	size_t bytes = fread(text, 1, sizeof(text), file);
	int failed = ferror(file);
	fclose(file);
	if (failed || bytes == sizeof(text) || memchr(text, 0, bytes))
		return Fail(error, "Unreadable or oversized ruleset");
	text[bytes] = 0;
	json_value_t *json = JSON_Parse(text, error, PP_RULE_ERROR);
	if (!json)
		return false;

	fields_t root = {json, NULL, error, 0, 1};
	json_value_t *v = Field(&root, "preset");
	qboolean ok = false;
	if (!JSON_IsObject(json) || !PP_RulesPreset(&candidate, v ? JSON_GetString(v, "") : "standard"))
		Fail(error, "Expected a rules object with a valid preset");
	else if (Schema(&root, &candidate))
	{
		*r = candidate;
		ok = true;
	}
	JSON_Free(json);
	return ok;
}

qboolean
PP_RulesSave(const pp_rules_t *r, const char *dir, const char *name, char *error)
{
	char folder[MAX_OSPATH + 16], path[MAX_OSPATH + 64], tmp[MAX_OSPATH + 80];
	pp_rules_t copy;
	if (!PP_RulesName(name) || PP_RulesPreset(&copy, name) || strlen(dir) >= MAX_OSPATH)
		return Fail(error, "Invalid or reserved ruleset name");
	if (!PP_RulesValidate(r, error))
		return false;
	snprintf(folder, sizeof(folder), "%s/rulesets", dir);
	snprintf(path, sizeof(path), "%s/%s.json", folder, name);
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if (!PP_MakeDir(folder))
		return Fail(error, "Cannot create rulesets folder");
	FILE *file = fopen(tmp, "wb");
	if (!file)
		return Fail(error, "Cannot write rulesets/%s.json", name);
	fields_t root = {NULL, file, error, 0, 1};
	copy = *r;
	fputc('{', file);
	Schema(&root, &copy);
	fputc('\n', file);
	if (!PP_CommitFile(file, tmp, path))
		return Fail(error, "Cannot replace rulesets/%s.json", name);
	return true;
}
