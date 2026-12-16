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
	X(PERK_DUAL_PISTOLS, dual_pistols, "Dual Pistols", 150) \
	X(PERK_GRENADIER, grenadier, "Grenadier", 175) \
	X(PERK_STICKY_BOOTS, sticky_boots, "Sticky Boots", 200) \
	X(PERK_STRAPPED, strapped, "Strapped", 250) \
	X(PERK_SPRUE_SPREE, sprue_spree, "Sprue Spree", 300) \
	X(PERK_GRAPPLING_HOOK, grappling_hook, "Grappling Hook", 400) \
	X(PERK_CRACKSHOT, crackshot, "Crackshot", 500)
#define ULTIMATES(X) \
	X(ULT_RESUPPLY, resupply, "Resupply", 25) \
	X(ULT_SHOCKWAVE, shockwave, "Shockwave", 50) \
	X(ULT_MOUNTED, mounted, "Mounted", 100) \
	X(ULT_MEDIC, medic, "Medic", 150) \
	X(ULT_HARD_SHELL, hard_shell, "Hard Shell", 200) \
	X(ULT_ULTRASPEED, ultraspeed, "Ultraspeed", 300) \
	X(ULT_BATTLE_TANK, battle_tank, "Battle Tank", 400) \
	X(ULT_POWER_SURGE, power_surge, "Power Surge", 500) \
	X(ULT_AIR_SUPPORT, air_support, "Air Support", 750) \
	X(ULT_HELICOPTER, helicopter, "Helicopter", 1000)

#define OFFER(id, key, label, cost) [id] = {#key, label, cost},
const pp_offer_def_t pp_perks[PERK_COUNT] = { PERKS(OFFER) };
const pp_offer_def_t pp_ultimates[ULT_COUNT] = { ULTIMATES(OFFER) };
const pp_offer_def_t pp_upgrades[QM_UPGRADE_COUNT] = {
	[QM_HEALTH] = {"reinforced_body", "Reinforced Body", 0},
	[QM_ARMOR] = {"reinforced_vest", "Reinforced Vest", 0},
	[QM_BANDOLIER] = {"bandolier", "Bandolier", 0},
	[QM_FIELD_TRAINING] = {"field_training", "Field Training", 0},
	[QM_LUCKY_SOLDIER] = {"lucky_soldier", "Lucky Soldier", 0}
};

#define INITIAL_OFFER(id, key, label, cost) [id] = {RULE_PURCHASABLE, cost},
#define TRACK {5, {50, 100, 250, 500, 1000}}
#define INITIAL_ITEM(id, key, label, entity, category, ammo, start, map, drop) [id] = {1, start, map, drop, -1},
#define STANDARD { \
	.items = { ITEMS(INITIAL_ITEM) }, \
	.starting_weapon = RI_PISTOL, .map_vehicles = 1, .perks_enabled = 1, .ultimates_enabled = 1, .upgrades_enabled = 1, \
	.perk_slots = 2, .forced_consumes_slot = 1, .perks = { PERKS(INITIAL_OFFER) }, \
	.ultimates = { ULTIMATES(INITIAL_OFFER) }, .upgrades = { TRACK, TRACK, TRACK, TRACK, TRACK }, \
	.recharge_seconds = 120, .earning_percent = 100, .persistence = true, .group = "main" \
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
		if (!Section(&items, &it, d->key) ||
			!Toggle(&it, "allowed", &a->allowed) ||
			(d->category != RI_PICKUP && !Integer(&it, "start", &a->start, 0, d->category == RI_WEAPON ? 1 : 999)) ||
			!Toggle(&it, "map", &a->map) ||
			!Toggle(&it, "drop", &a->drop) ||
			!ItemKey(&it, "replace", &a->replace) || !End(&it, d->key))
			return false;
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
Offers(fields_t *root, pp_rules_t *r, qboolean perk)
{
	fields_t section, offer;
	const char *key = perk ? "perks" : "ultimates";
	int *enabled = perk ? &r->perks_enabled : &r->ultimates_enabled;
	if (!Section(root, &section, key) || !Toggle(&section, "enabled", enabled))
		return false;
	if (perk)
	{
		if (!Integer(&section, "slots", &r->perk_slots, 0, PERK_COUNT) ||
			!Toggle(&section, "forced_consumes_slot", &r->forced_consumes_slot))
			return false;
	}
	else if (!Integer(&section, "spawn_charge", &r->spawn_charge, 0, 100) ||
		!Integer(&section, "recharge_seconds", &r->recharge_seconds, 1, 600))
		return false;
	int used = 0;
	for (int i = perk ? 0 : 1; i < (perk ? PERK_COUNT : ULT_COUNT); i++)
	{
		const char *name = (perk ? pp_perks : pp_ultimates)[i].key;
		pp_offer_t *o = &(perk ? r->perks : r->ultimates)[i];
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
		if (o->state == RULE_EQUIPPED || (o->state == RULE_FORCED && (!perk || r->forced_consumes_slot)))
			used++;
	}
	if (*enabled && used > (perk ? r->perk_slots : 1))
		return Fail(root->error, "Too many forced or equipped %s", key);
	return End(&section, key);
}

static qboolean
Schema(fields_t *root, pp_rules_t *r)
{
	fields_t section, track;
	json_value_t *v;
	if (!Items(root, r) || !Offers(root, r, true) || !Offers(root, r, false) ||
		!Section(root, &section, "upgrades") || !Toggle(&section, "enabled", &r->upgrades_enabled))
		return false;
	for (int i = 0; i < QM_UPGRADE_COUNT; i++)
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
