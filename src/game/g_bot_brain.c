/* Bot personalities, the roster, high ground and what bots learn while they
 * play. Everything a bot learns comes from what it saw, heard, did or what
 * killed it: never from the server's view of the match. */
#include <stddef.h>
#include "header/local.h"
#include "header/bot_nav.h"
#include "header/bot_combat.h"
#include "header/bot_brain.h"
#include "../common/header/pp_json.h"

/* ------------------------------------------------------------------------
 * Weapons, in the order of their combat value: the regular ranking.
 * ---------------------------------------------------------------------- */

static const struct
{
	int weapmodel;
	const char *id;
} weapon_ids[BOT_RANKED_WEAPONS] = {
	{WEAP_RAILGUN, "sniper_rifle"},
	{WEAP_SUPERSHOTGUN, "double_barrel"},
	{WEAP_THUNDERHEAD, "thunderhead"},
	{WEAP_CHAINGUN, "heavy_mg"},
	{WEAP_BFG, "mortar"},
	{WEAP_MACHINEGUN, "rifle"},
	{WEAP_SHOTGUN, "shotgun"},
	{WEAP_GRENADELAUNCHER, "grenade_launcher"},
	{WEAP_ROCKETLAUNCHER, "rocket_launcher"},
	{WEAP_HYPERBLASTER, "flamethrower"},
	{WEAP_SMG, "smg"},
	{WEAP_BLASTER, "pistol"},
	{WEAP_KNIFE, "knife"},
};

/* Every personality shares these weights by rank; they differ only in order.
 * Rank 1 is worth what the best weapon is worth, and so on down. */
static float rank_weights[BOT_RANKED_WEAPONS];

const char *
Brain_WeaponId(int weapmodel)
{
	for (int i = 0; i < BOT_RANKED_WEAPONS; i++)
	{
		if (weapon_ids[i].weapmodel == weapmodel)
			return weapon_ids[i].id;
	}
	return "";
}

int
Brain_WeaponFromId(const char *id)
{
	for (int i = 0; i < BOT_RANKED_WEAPONS; i++)
	{
		if (!Q_stricmp(weapon_ids[i].id, id))
			return weapon_ids[i].weapmodel;
	}
	return 0;
}

const char *
Brain_WeaponName(int weapmodel)
{
	for (int i = 1; i < game.num_items; i++)
	{
		gitem_t *item = GetItemByIndex(i);
		if (item && (item->flags & IT_WEAPON) && !(item->flags & IT_AMMO) &&
			item->weapmodel == weapmodel && item->pickup_name)
			return item->pickup_name;
	}
	return Brain_WeaponId(weapmodel);
}

float
Brain_RankWeight(int rank)
{
	return rank >= 0 && rank < BOT_RANKED_WEAPONS ? rank_weights[rank] : 0;
}

/* ------------------------------------------------------------------------
 * Personalities
 * ---------------------------------------------------------------------- */

#define R(a, b, c, d, e, f, g, h, i, j, k, l, m) {a, b, c, d, e, f, g, h, i, j, k, l, m}
#define RANK_DEFAULT R(WEAP_RAILGUN, WEAP_SUPERSHOTGUN, WEAP_THUNDERHEAD, WEAP_CHAINGUN, WEAP_BFG, \
	WEAP_MACHINEGUN, WEAP_SHOTGUN, WEAP_GRENADELAUNCHER, WEAP_ROCKETLAUNCHER, WEAP_HYPERBLASTER, \
	WEAP_SMG, WEAP_BLASTER, WEAP_KNIFE)

/* name, description,
   view, memory, hearing,
   range, strafe, throws, hurt, chases, investigates,
   ranking, health, armor, weapons, ammo,
   high_ground, dwell, patience, perches,
   danger_rate, danger_memory, opponent_rate, grudge, respect, contest, variation, skill, shop, base */
static const bot_personality_t builtin[] = {
	{"regular", "Plays a bit of everything",
		0.35f, 4, 1.0f,
		1.0f, 1.0f, 1.0f, 1 / 3.0f, true, true,
		RANK_DEFAULT, 1.0f, 1.0f, 1.0f, 1.0f,
		1.0f, 22, 10, true,
		1.0f, 150, 1.0f, 1.0f, 1.0f, 0.5f, 0.12f, 0,
		{{0}, ULT_NONE, {0}, {0}, ZULT_NONE}, ""},
	{"rusher", "Closes in with shotguns and the flamethrower, fights on while hurt",
		0.35f, 6, 1.0f,
		0.5f, 0.6f, 1.0f, 0.2f, true, true,
		R(WEAP_SUPERSHOTGUN, WEAP_HYPERBLASTER, WEAP_SHOTGUN, WEAP_THUNDERHEAD, WEAP_CHAINGUN, WEAP_SMG,
			WEAP_ROCKETLAUNCHER, WEAP_MACHINEGUN, WEAP_GRENADELAUNCHER, WEAP_BFG, WEAP_RAILGUN, WEAP_BLASTER, WEAP_KNIFE),
		0.7f, 0.6f, 1.0f, 1.0f,
		0.3f, 8, 5, false,
		0.5f, 90, 1.0f, 1.5f, 0.3f, 0.9f, 0.12f, 0,
		{{PERK_STICKY_BOOTS, PERK_STRAPPED}, ULT_ULTRASPEED,
		 {QM_HEALTH, QM_BANDOLIER, QM_ARMOR, QM_FIELD_TRAINING, QM_LUCKY_SOLDIER},
	 {MUT_LEAP, MUT_LUNGE}, ZULT_RAGE}, ""},
	{"sniper", "Wants the rifle and high ground, keeps its distance, never chases",
		0.2f, 2, 1.0f,
		1.6f, 0.8f, 0.5f, 0.4f, false, false,
		R(WEAP_RAILGUN, WEAP_MACHINEGUN, WEAP_CHAINGUN, WEAP_BFG, WEAP_ROCKETLAUNCHER, WEAP_SMG,
			WEAP_GRENADELAUNCHER, WEAP_THUNDERHEAD, WEAP_SUPERSHOTGUN, WEAP_SHOTGUN, WEAP_HYPERBLASTER, WEAP_BLASTER, WEAP_KNIFE),
		1.0f, 1.0f, 1.0f, 1.2f,
		2.0f, 40, 18, true,
		1.2f, 180, 1.0f, 0.8f, 1.2f, 0.3f, 0.12f, 0,
		{{PERK_CRACKSHOT, PERK_GRAPPLING_HOOK}, ULT_MOUNTED,
		 {QM_BANDOLIER, QM_ARMOR, QM_HEALTH, QM_LUCKY_SOLDIER, QM_FIELD_TRAINING},
	 {MUT_CLAWED_FEET, MUT_UNNATURAL_SENSES}, ZULT_QUANTUM_TUNNELING}, ""},
	{"grenadier", "Rockets, grenade launcher and mortar; throws grenades and mines often",
		0.35f, 4, 1.0f,
		1.2f, 1.0f, 2.5f, 1 / 3.0f, true, true,
		R(WEAP_ROCKETLAUNCHER, WEAP_GRENADELAUNCHER, WEAP_BFG, WEAP_CHAINGUN, WEAP_SUPERSHOTGUN, WEAP_THUNDERHEAD,
			WEAP_MACHINEGUN, WEAP_RAILGUN, WEAP_SHOTGUN, WEAP_HYPERBLASTER, WEAP_SMG, WEAP_BLASTER, WEAP_KNIFE),
		1.0f, 1.0f, 1.0f, 1.5f,
		1.3f, 20, 10, false,
		1.0f, 150, 1.0f, 1.0f, 1.0f, 0.6f, 0.12f, 0,
		{{PERK_GRENADIER, PERK_STRAPPED}, ULT_AIR_SUPPORT,
		 {QM_BANDOLIER, QM_FIELD_TRAINING, QM_LUCKY_SOLDIER, QM_HEALTH, QM_ARMOR},
	 {MUT_LEAP, MUT_VOLATILE_SPORES}, ZULT_MONSTROSITY}, ""},
	{"cautious", "Collects health and armor, breaks off early, avoids where it got hurt",
		0.25f, 3, 1.0f,
		1.3f, 1.3f, 1.0f, 0.6f, false, false,
		R(WEAP_MACHINEGUN, WEAP_CHAINGUN, WEAP_RAILGUN, WEAP_THUNDERHEAD, WEAP_SUPERSHOTGUN, WEAP_BFG,
			WEAP_SHOTGUN, WEAP_ROCKETLAUNCHER, WEAP_GRENADELAUNCHER, WEAP_SMG, WEAP_HYPERBLASTER, WEAP_BLASTER, WEAP_KNIFE),
		2.0f, 2.0f, 0.8f, 1.0f,
		1.5f, 22, 12, true,
		1.6f, 240, 1.0f, 0.6f, 1.6f, 0.1f, 0.12f, 0,
		{{PERK_SALVAGE, PERK_ITEM_MAGNET}, ULT_MEDIC,
		 {QM_ARMOR, QM_HEALTH, QM_BANDOLIER, QM_LUCKY_SOLDIER, QM_FIELD_TRAINING},
	 {MUT_CLAWED_FEET, MUT_CARAPACE}, ZULT_INVISIBILITY}, ""},
	{"hunter", "Sees almost all around, remembers long, hunts its rivals down",
		-0.2f, 8, 1.2f,
		0.9f, 1.2f, 1.0f, 0.25f, true, true,
		R(WEAP_CHAINGUN, WEAP_MACHINEGUN, WEAP_SMG, WEAP_SUPERSHOTGUN, WEAP_RAILGUN, WEAP_THUNDERHEAD,
			WEAP_BFG, WEAP_SHOTGUN, WEAP_ROCKETLAUNCHER, WEAP_GRENADELAUNCHER, WEAP_HYPERBLASTER, WEAP_BLASTER, WEAP_KNIFE),
		0.9f, 1.0f, 1.0f, 1.0f,
		0.6f, 10, 6, false,
		1.0f, 150, 1.6f, 1.6f, 0.8f, 0.8f, 0.12f, 1,
		{{PERK_DUAL_PISTOLS, PERK_GRAPPLING_HOOK}, ULT_POWER_SURGE,
		 {QM_BANDOLIER, QM_HEALTH, QM_ARMOR, QM_FIELD_TRAINING, QM_LUCKY_SOLDIER},
	 {MUT_TENTACLES, MUT_FEAST}, ZULT_WINGS}, ""},
	{"recruit", "Narrow view, short memory, no grenades, barely dodges, learns slowly",
		0.6f, 2, 0.8f,
		1.0f, 0.3f, 0, 1 / 3.0f, true, true,
		RANK_DEFAULT, 1.2f, 1.0f, 0.7f, 1.0f,
		0.5f, 10, 8, false,
		0.5f, 60, 0.5f, 0.5f, 0.5f, 0.5f, 0.12f, -1,
		{{PERK_ITEM_MAGNET, PERK_PARACHUTE}, ULT_HARD_SHELL,
		 {QM_HEALTH, QM_ARMOR, QM_BANDOLIER, QM_LUCKY_SOLDIER, QM_FIELD_TRAINING},
	 {MUT_LEAP, MUT_TOXIC_FUMES}, ZULT_VOMIT}, ""},
};

static bot_personality_t table[BOT_MAX_PERSONALITIES];
static int table_count;
static int style_serial = 1;
static qboolean loaded;

enum { T_FLOAT, T_BOOL, T_VIEW, T_PERCENT };

typedef struct
{
	const char *group, *key, *label;
	int type;
	size_t offset;
	float min, max, step;
	qboolean varies; /* each bot gets its own value around the personality's */
} brain_trait_t;

#define TRAIT(g, k, l, t, f, mn, mx, st, v) {g, k, l, t, offsetof(bot_personality_t, f), mn, mx, st, v}
static const brain_trait_t traits[] = {
	TRAIT("perception", "view", "View cone (degrees)", T_VIEW, view, 60, 360, 10, true),
	TRAIT("perception", "memory", "Remembers a lost foe (s)", T_FLOAT, memory, 0.5f, 20, 0.5f, true),
	TRAIT("perception", "hearing", "Hearing", T_FLOAT, hearing, 0, 2, 0.1f, true),
	TRAIT("fighting", "range", "Fighting distance", T_FLOAT, range, 0.3f, 2, 0.1f, true),
	TRAIT("fighting", "strafe", "Strafing", T_FLOAT, strafe, 0, 2, 0.1f, true),
	TRAIT("fighting", "throws", "Grenade throwing", T_FLOAT, throws, 0, 3, 0.25f, true),
	TRAIT("fighting", "hurt", "Breaks off at health (%)", T_PERCENT, hurt, 0.05f, 0.8f, 0.05f, true),
	TRAIT("fighting", "chases", "Chases what it saw", T_BOOL, chases, 0, 1, 1, false),
	TRAIT("fighting", "investigates", "Investigates sounds", T_BOOL, investigates, 0, 1, 1, false),
	TRAIT("supplies", "health", "Wants health", T_FLOAT, health, 0, 3, 0.1f, true),
	TRAIT("supplies", "armor", "Wants armor", T_FLOAT, armor, 0, 3, 0.1f, true),
	TRAIT("supplies", "weapons", "Wants new weapons", T_FLOAT, weapons, 0, 3, 0.1f, true),
	TRAIT("supplies", "ammo", "Wants ammo", T_FLOAT, ammo, 0, 3, 0.1f, true),
	TRAIT("positioning", "high_ground", "Wants high ground", T_FLOAT, high_ground, 0, 3, 0.1f, true),
	TRAIT("positioning", "dwell", "Holds high ground (s)", T_FLOAT, dwell, 2, 90, 2, true),
	TRAIT("positioning", "patience", "Leaves when quiet (s)", T_FLOAT, patience, 2, 60, 1, true),
	TRAIT("positioning", "perches", "Uses sniper perches", T_BOOL, perches, 0, 1, 1, false),
	TRAIT("learning", "danger_rate", "Learns danger", T_FLOAT, danger_rate, 0, 2, 0.1f, true),
	TRAIT("learning", "danger_memory", "Danger fades by half (s)", T_FLOAT, danger_memory, 15, 600, 15, false),
	TRAIT("learning", "opponent_rate", "Learns opponents", T_FLOAT, opponent_rate, 0, 2, 0.1f, true),
	TRAIT("learning", "grudge", "Holds grudges", T_FLOAT, grudge, 0, 2, 0.1f, true),
	TRAIT("learning", "respect", "Respects dangerous foes", T_FLOAT, respect, 0, 2, 0.1f, true),
	TRAIT("learning", "contest", "Contests a sniper's spot", T_FLOAT, contest, 0, 1, 0.1f, true),
	TRAIT("learning", "variation", "Bot-to-bot variation", T_FLOAT, variation, 0, 0.3f, 0.02f, false),
};

static float *
Trait_Float(bot_personality_t *p, const brain_trait_t *t)
{
	return (float *)((byte *)p + t->offset);
}

static qboolean *
Trait_Bool(bot_personality_t *p, const brain_trait_t *t)
{
	return (qboolean *)((byte *)p + t->offset);
}

/* What the menu and the file show: degrees and percent, not cosines and fractions. */
static float
Trait_Get(const bot_personality_t *p, const brain_trait_t *t)
{
	bot_personality_t *q = (bot_personality_t *)p;
	switch (t->type)
	{
		case T_BOOL: return *Trait_Bool(q, t) ? 1 : 0;
		case T_VIEW: return 2 * acosf(Q_clamp(*Trait_Float(q, t), -1.0f, 1.0f)) * 180 / (float)M_PI;
		case T_PERCENT: return *Trait_Float(q, t) * 100;
		default: return *Trait_Float(q, t);
	}
}

static void
Trait_Set(bot_personality_t *p, const brain_trait_t *t, float shown)
{
	float lo = t->type == T_PERCENT ? t->min * 100 : t->min;
	float hi = t->type == T_PERCENT ? t->max * 100 : t->max;
	shown = Q_clamp(shown, lo, hi);
	switch (t->type)
	{
		case T_BOOL: *Trait_Bool(p, t) = shown >= 0.5f; break;
		case T_VIEW: *Trait_Float(p, t) = cosf(shown / 2 * (float)M_PI / 180); break;
		case T_PERCENT: *Trait_Float(p, t) = shown / 100; break;
		default: *Trait_Float(p, t) = shown; break;
	}
}

int
Brain_TraitCount(void)
{
	return ARRLEN(traits);
}

/* key, and in value "label|group|shown|min|max|step|bool" for the menu */
const char *
Brain_TraitInfo(int index, const bot_personality_t *style, char *value, size_t size)
{
	const brain_trait_t *t;
	float lo, hi, step;
	if (index < 0 || index >= ARRLEN(traits))
		return NULL;
	t = &traits[index];
	lo = t->type == T_PERCENT ? t->min * 100 : t->min;
	hi = t->type == T_PERCENT ? t->max * 100 : t->max;
	step = t->type == T_PERCENT ? t->step * 100 : t->step;
	Com_sprintf(value, size, "%s|%s|%g|%g|%g|%g|%d", t->label, t->group,
		roundf(Trait_Get(style, t) * 100) / 100, lo, hi, step, t->type == T_BOOL);
	return t->key;
}

int
Brain_PersonalityCount(void)
{
	return table_count;
}

const bot_personality_t *
Brain_PersonalityAt(int index)
{
	return index >= 0 && index < table_count ? &table[index] : NULL;
}

static bot_personality_t *
Brain_Personality(const char *name)
{
	for (int i = 0; i < table_count; i++)
	{
		if (!Q_stricmp(name, table[i].name))
			return &table[i];
	}
	return NULL;
}

const bot_personality_t *
Brain_FindPersonality(const char *name)
{
	return Brain_Personality(name);
}

static void
Brain_FixRanking(bot_personality_t *p)
{
	/* Any weapon the list leaves out goes to the end, in combat-value order. */
	int count = 0, seen[16] = {0}, out[BOT_RANKED_WEAPONS];
	for (int i = 0; i < BOT_RANKED_WEAPONS; i++)
	{
		int w = p->ranking[i];
		if (w > 0 && w < 16 && *Brain_WeaponId(w) && !seen[w])
		{
			seen[w] = 1;
			out[count++] = w;
		}
	}
	for (int i = 0; i < BOT_RANKED_WEAPONS; i++)
	{
		int w = weapon_ids[i].weapmodel;
		if (!seen[w])
			out[count++] = w;
	}
	memcpy(p->ranking, out, sizeof(out));
}

static const char *
Brain_FilePath(char *path, size_t size)
{
	cvar_t *dir = gi.cvar("fs_writedir", "", CVAR_NOSET);
	cvar_t *name = gi.cvar("bot_file", "bots.json", 0);
	if (strstr(name->string, "..") || strchr(name->string, '/') || strchr(name->string, '\\'))
		gi.cvar_set("bot_file", "bots.json");
	Com_sprintf(path, size, "%s%s%s", dir->string, *dir->string ? "/" : "", name->string);
	return path;
}

/* ------------------------------------------------------------------------
 * The roster: the bots this server fields, in order, with what an admin
 * chose for each. Kept by name across maps and saved with the personalities.
 * ---------------------------------------------------------------------- */

typedef struct
{
	char name[16], color[16], personality[16], skill[8];
} bot_roster_t;

#define BOT_MAX_ROSTER 24
static bot_roster_t roster[BOT_MAX_ROSTER];
static int roster_count;

static const bot_roster_t builtin_roster[] = {
	{"Maj.Mayhem", "red", "rusher", ""},
	{"Lt.Longshot", "white", "sniper", ""},
	{"Cpl.Bazooka", "orange", "grenadier", ""},
	{"Maj.Magnifier", "pink", "hunter", "+1"},
	{"Lt.LegoStep", "blue", "cautious", ""},
	{"Pvt.Pinecone", "green", "recruit", "-1"},
	{"Sgt.Sandstorm", "tan", "regular", ""},
	{"Gen.Chaos", "gray", "grenadier", ""},
	{"Cpl.Meltdown", "purple", "rusher", ""},
	{"Sgt.Splinter", "skin", "hunter", "+1"},
};

int
Brain_RosterCount(void)
{
	return roster_count;
}

const char *
Brain_RosterField(int index, const char *key)
{
	if (index < 0 || index >= roster_count)
		return "";
	if (!strcmp(key, "name")) return roster[index].name;
	if (!strcmp(key, "color")) return roster[index].color;
	if (!strcmp(key, "personality")) return roster[index].personality;
	if (!strcmp(key, "skill")) return roster[index].skill;
	return "";
}

static bot_roster_t *
Brain_RosterEntry(const char *name)
{
	for (int i = 0; i < roster_count; i++)
	{
		if (!Q_stricmp(roster[i].name, name))
			return &roster[i];
	}
	return NULL;
}

int
Brain_RosterIndex(const char *name)
{
	bot_roster_t *r = Brain_RosterEntry(name);
	return r ? (int)(r - roster) : -1;
}

static qboolean
Brain_ValidName(const char *s, int max)
{
	int n = 0;
	for (; *s; s++, n++)
	{
		if (*s <= ' ' || *s == '"' || *s == ';' || *s == '\\' || *s == '$' || (unsigned char)*s >= 0x7f)
			return false;
	}
	return n > 0 && n < max;
}

qboolean
Brain_RosterSet(const char *name, const char *key, const char *value, char *message, size_t size)
{
	bot_roster_t *r = Brain_RosterEntry(name);
	if (!Brain_ValidName(name, 16))
	{
		Com_sprintf(message, size, "Bot names are 1-15 characters, no spaces or quotes.");
		return false;
	}
	if (!r)
	{
		if (roster_count >= BOT_MAX_ROSTER)
		{
			Com_sprintf(message, size, "The roster is full (%d bots).", BOT_MAX_ROSTER);
			return false;
		}
		r = &roster[roster_count++];
		memset(r, 0, sizeof(*r));
		Q_strlcpy(r->name, name, sizeof(r->name));
		Q_strlcpy(r->color, "green", sizeof(r->color));
		Q_strlcpy(r->personality, "regular", sizeof(r->personality));
	}
	if (!strcmp(key, "personality"))
	{
		if (!Brain_Personality(value))
		{
			Com_sprintf(message, size, "No personality \"%s\".", value);
			return false;
		}
		Q_strlcpy(r->personality, Brain_Personality(value)->name, sizeof(r->personality));
	}
	else if (!strcmp(key, "skill"))
	{
		if (!Q_stricmp(value, "match"))
			value = "";
		static const char *skills[] = {"", "easy", "normal", "hard", "brutal", "-1", "+1", "-2", "+2"};
		int i;
		for (i = 0; i < ARRLEN(skills) && Q_stricmp(skills[i], value); i++)
			;
		if (i == ARRLEN(skills))
		{
			Com_sprintf(message, size, "Skill is easy, normal, hard, brutal, -1, +1 or empty (match).");
			return false;
		}
		Q_strlcpy(r->skill, skills[i], sizeof(r->skill));
	}
	else if (!strcmp(key, "color"))
	{
		if (!Brain_ValidName(value, 16))
		{
			Com_sprintf(message, size, "Bad colour.");
			return false;
		}
		Q_strlcpy(r->color, value, sizeof(r->color));
	}
	else if (strcmp(key, "add"))
	{
		Com_sprintf(message, size, "Roster fields: personality, skill, color.");
		return false;
	}
	style_serial++;
	Com_sprintf(message, size, "%s: %s %s.", r->name, key, *value ? value : "match");
	return true;
}

qboolean
Brain_RosterRemove(const char *name)
{
	bot_roster_t *r = Brain_RosterEntry(name);
	if (!r)
		return false;
	memmove(r, r + 1, (roster_count - 1 - (r - roster)) * sizeof(*r));
	roster_count--;
	style_serial++;
	return true;
}

qboolean
Brain_RosterMove(const char *name, int direction)
{
	bot_roster_t *r = Brain_RosterEntry(name), swap;
	int i = r ? (int)(r - roster) : -1, j = i + direction;
	if (i < 0 || j < 0 || j >= roster_count)
		return false;
	swap = roster[i];
	roster[i] = roster[j];
	roster[j] = swap;
	return true;
}

/* ------------------------------------------------------------------------
 * Loading and saving bots.json
 * ---------------------------------------------------------------------- */

static void
Brain_Builtins(void)
{
	table_count = ARRLEN(builtin);
	memcpy(table, builtin, sizeof(builtin));
	roster_count = ARRLEN(builtin_roster);
	memcpy(roster, builtin_roster, sizeof(builtin_roster));
}

static void
Brain_ReadPersonality(json_value_t *obj, bot_personality_t *p, int *unknown, char *unknown_list, size_t size)
{
	for (int g = 0; g < obj->child_count; g++)
	{
		json_value_t *group = &obj->children[g];
		if (!strcmp(group->key, "name") || !strcmp(group->key, "description") || !strcmp(group->key, "base"))
			continue;
		if (!JSON_IsObject(group))
		{
			(*unknown)++;
			Q_strlcat(unknown_list, " ", size);
			Q_strlcat(unknown_list, group->key, size);
			continue;
		}
		for (int k = 0; k < group->child_count; k++)
		{
			json_value_t *v = &group->children[k];
			int t;
			if (!strcmp(group->key, "supplies") && !strcmp(v->key, "ranking") && JSON_IsArray(v))
			{
				memset(p->ranking, 0, sizeof(p->ranking));
				for (int r = 0; r < v->child_count && r < BOT_RANKED_WEAPONS; r++)
				{
					p->ranking[r] = Brain_WeaponFromId(JSON_GetString(&v->children[r], ""));
					if (!p->ranking[r])
					{
						(*unknown)++;
						Q_strlcat(unknown_list, " weapon:", size);
						Q_strlcat(unknown_list, JSON_GetString(&v->children[r], "?"), size);
					}
				}
				Brain_FixRanking(p);
				continue;
			}
			for (t = 0; t < ARRLEN(traits); t++)
			{
				if (!strcmp(traits[t].group, group->key) && !strcmp(traits[t].key, v->key))
					break;
			}
			if (t == ARRLEN(traits))
			{
				(*unknown)++;
				Q_strlcat(unknown_list, " ", size);
				Q_strlcat(unknown_list, group->key, size);
				Q_strlcat(unknown_list, ".", size);
				Q_strlcat(unknown_list, v->key, size);
				continue;
			}
			Trait_Set(p, &traits[t], v->type == JSON_BOOL ? (v->bool_val ? 1 : 0) : JSON_GetFloat(v, Trait_Get(p, &traits[t])));
		}
	}
}

qboolean
Brain_LoadPersonalities(qboolean report)
{
	char path[MAX_OSPATH], error[256], unknown_list[512] = "";
	FILE *f;
	long length;
	char *text;
	json_value_t *root, *list, *bots;
	int unknown = 0;

	Brain_Builtins();
	loaded = true;
	style_serial++;
	Brain_FilePath(path, sizeof(path));
	f = fopen(path, "rb");
	if (!f)
	{
		if (report)
			gi.dprintf("Bots: %d built-in personalities, %d on the roster (no %s).\n", table_count, roster_count, path);
		return false;
	}
	fseek(f, 0, SEEK_END);
	length = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (length <= 0 || length > 512 * 1024)
	{
		fclose(f);
		gi.dprintf("Bots: %s is empty or too large, using built-in personalities.\n", path);
		return false;
	}
	text = malloc(length + 1);
	if (!text || fread(text, 1, length, f) != (size_t)length)
	{
		free(text);
		fclose(f);
		return false;
	}
	fclose(f);
	text[length] = 0;
	root = JSON_Parse(text, error, sizeof(error));
	free(text);
	if (!root || !JSON_IsObject(root))
	{
		gi.dprintf("Bots: %s is not valid JSON (%s), using built-in personalities.\n", path, error);
		if (root)
			JSON_Free(root);
		return false;
	}
	list = JSON_GetMember(root, "personalities");
	if (list && JSON_IsArray(list))
	{
		for (int i = 0; i < list->child_count; i++)
		{
			json_value_t *obj = &list->children[i];
			const char *name = JSON_GetString(JSON_GetMember(obj, "name"), "");
			const char *base = JSON_GetString(JSON_GetMember(obj, "base"), "regular");
			bot_personality_t *p;
			if (!JSON_IsObject(obj) || !Brain_ValidName(name, 16))
			{
				gi.dprintf("Bots: personality %d has no usable name, skipped.\n", i + 1);
				continue;
			}
			p = Brain_Personality(name);
			if (!p)
			{
				if (table_count >= BOT_MAX_PERSONALITIES)
				{
					gi.dprintf("Bots: more than %d personalities, %s skipped.\n", BOT_MAX_PERSONALITIES, name);
					continue;
				}
				const bot_personality_t *parent = Brain_Personality(base);
				p = &table[table_count++];
				*p = parent ? *parent : table[0];
				Q_strlcpy(p->base, p->name, sizeof(p->base));
				Q_strlcpy(p->name, name, sizeof(p->name));
			}
			Q_strlcpy(p->description, JSON_GetString(JSON_GetMember(obj, "description"), p->description),
				sizeof(p->description));
			Brain_ReadPersonality(obj, p, &unknown, unknown_list, sizeof(unknown_list));
		}
	}
	bots = JSON_GetMember(root, "roster");
	if (bots && JSON_IsArray(bots))
	{
		roster_count = 0;
		for (int i = 0; i < bots->child_count && roster_count < BOT_MAX_ROSTER; i++)
		{
			json_value_t *obj = &bots->children[i];
			const char *name = JSON_GetString(JSON_GetMember(obj, "name"), "");
			char message[128];
			if (!Brain_ValidName(name, 16) || Brain_RosterEntry(name))
				continue;
			Brain_RosterSet(name, "add", "", message, sizeof(message));
			Brain_RosterSet(name, "color", JSON_GetString(JSON_GetMember(obj, "color"), "green"), message, sizeof(message));
			if (!Brain_RosterSet(name, "personality", JSON_GetString(JSON_GetMember(obj, "personality"), "regular"),
				message, sizeof(message)))
				gi.dprintf("Bots: roster %s: %s\n", name, message);
			Brain_RosterSet(name, "skill", JSON_GetString(JSON_GetMember(obj, "skill"), ""), message, sizeof(message));
		}
	}
	JSON_Free(root);
	if (unknown)
		gi.dprintf("Bots: %s has %d unknown entr%s, ignored:%s\n", path, unknown, unknown == 1 ? "y" : "ies", unknown_list);
	gi.dprintf("Bots: %d personalities, %d on the roster, from %s.\n", table_count, roster_count, path);
	return true;
}

static void
Brain_WriteString(FILE *f, const char *s)
{
	fputc('"', f);
	for (; *s; s++)
	{
		if (*s == '"' || *s == '\\')
			fputc('\\', f);
		if ((unsigned char)*s >= ' ')
			fputc(*s, f);
	}
	fputc('"', f);
}

qboolean
Brain_SavePersonalities(char *message, size_t size)
{
	char path[MAX_OSPATH], temp[MAX_OSPATH + 8];
	FILE *f;

	Brain_FilePath(path, sizeof(path));
	Com_sprintf(temp, sizeof(temp), "%s.tmp", path);
	f = fopen(temp, "w");
	if (!f)
	{
		Com_sprintf(message, size, "Cannot write %s.", temp);
		return false;
	}
	fprintf(f, "{\n  \"version\": 1,\n  \"personalities\": [\n");
	for (int i = 0; i < table_count; i++)
	{
		const bot_personality_t *p = &table[i];
		const char *group = NULL;
		fprintf(f, "    {\n      \"name\": ");
		Brain_WriteString(f, p->name);
		if (*p->base)
		{
			fprintf(f, ",\n      \"base\": ");
			Brain_WriteString(f, p->base);
		}
		fprintf(f, ",\n      \"description\": ");
		Brain_WriteString(f, p->description);
		for (int t = 0; t < ARRLEN(traits); t++)
		{
			if (!group || strcmp(group, traits[t].group))
			{
				fprintf(f, "%s,\n      \"%s\": {", group ? "\n      }" : "", traits[t].group);
				if (!strcmp(traits[t].group, "supplies"))
				{
					fprintf(f, "\n        \"ranking\": [");
					for (int r = 0; r < BOT_RANKED_WEAPONS; r++)
						fprintf(f, "%s\"%s\"", r ? ", " : "", Brain_WeaponId(p->ranking[r]));
					fprintf(f, "],");
				}
				group = traits[t].group;
			}
			else
				fprintf(f, ",");
			if (traits[t].type == T_BOOL)
				fprintf(f, "\n        \"%s\": %s", traits[t].key, Trait_Get(p, &traits[t]) ? "true" : "false");
			else
				fprintf(f, "\n        \"%s\": %g", traits[t].key, roundf(Trait_Get(p, &traits[t]) * 1000) / 1000);
		}
		fprintf(f, "\n      }\n    }%s\n", i + 1 < table_count ? "," : "");
	}
	fprintf(f, "  ],\n  \"roster\": [\n");
	for (int i = 0; i < roster_count; i++)
	{
		fprintf(f, "    {\"name\": ");
		Brain_WriteString(f, roster[i].name);
		fprintf(f, ", \"color\": ");
		Brain_WriteString(f, roster[i].color);
		fprintf(f, ", \"personality\": ");
		Brain_WriteString(f, roster[i].personality);
		fprintf(f, ", \"skill\": ");
		Brain_WriteString(f, roster[i].skill);
		fprintf(f, "}%s\n", i + 1 < roster_count ? "," : "");
	}
	fprintf(f, "  ]\n}\n");
	int failed = ferror(f);
	if (fclose(f) != 0 || failed || !Q_ReplaceFile(temp, path))
	{
		remove(temp);
		Com_sprintf(message, size, "Could not save %s.", path);
		return false;
	}
	Com_sprintf(message, size, "Saved %d personalities and %d bots to %s.", table_count, roster_count, path);
	return true;
}

qboolean
Brain_SetTrait(const char *personality, const char *field, const char *value, char *message, size_t size)
{
	bot_personality_t *p = Brain_Personality(personality);
	if (!p)
	{
		Com_sprintf(message, size, "No personality \"%s\".", personality);
		return false;
	}
	if (!strcmp(field, "description"))
	{
		Q_strlcpy(p->description, value, sizeof(p->description));
		Com_sprintf(message, size, "%s: description set.", p->name);
		return true;
	}
	for (int t = 0; t < ARRLEN(traits); t++)
	{
		if (strcmp(traits[t].key, field))
			continue;
		Trait_Set(p, &traits[t], (float)atof(value));
		style_serial++;
		Com_sprintf(message, size, "%s: %s = %g", p->name, traits[t].label, roundf(Trait_Get(p, &traits[t]) * 100) / 100);
		return true;
	}
	Com_sprintf(message, size, "No trait \"%s\".", field);
	return false;
}

qboolean
Brain_MoveRank(const char *personality, const char *weapon, int direction, char *message, size_t size)
{
	bot_personality_t *p = Brain_Personality(personality);
	int w = Brain_WeaponFromId(weapon), i;
	if (!p || !w)
	{
		Com_sprintf(message, size, "No such personality or weapon.");
		return false;
	}
	for (i = 0; i < BOT_RANKED_WEAPONS && p->ranking[i] != w; i++)
		;
	if (i + direction < 0 || i + direction >= BOT_RANKED_WEAPONS)
	{
		Com_sprintf(message, size, "%s is already %s.", Brain_WeaponName(w), direction < 0 ? "first" : "last");
		return false;
	}
	p->ranking[i] = p->ranking[i + direction];
	p->ranking[i + direction] = w;
	style_serial++;
	Com_sprintf(message, size, "%s: %s is now #%d.", p->name, Brain_WeaponName(w), i + direction + 1);
	return true;
}

qboolean
Brain_ResetPersonality(const char *personality, char *message, size_t size)
{
	bot_personality_t *p = Brain_Personality(personality);
	for (int i = 0; p && i < ARRLEN(builtin); i++)
	{
		if (!Q_stricmp(builtin[i].name, p->name))
		{
			*p = builtin[i];
			style_serial++;
			Com_sprintf(message, size, "%s is back to its built-in values.", p->name);
			return true;
		}
	}
	Com_sprintf(message, size, "%s has no built-in values.", personality);
	return false;
}

/* ------------------------------------------------------------------------
 * Each bot's own style: its personality, varied a little by its name, so
 * two rushers are not clones.
 * ---------------------------------------------------------------------- */

static struct
{
	char name[16], personality[16];
	int serial;
	bot_personality_t style;
} styles[MAX_CLIENTS];

static unsigned int
Brain_Hash(const char *s)
{
	unsigned int h = 2166136261u;
	for (; *s; s++)
		h = (h ^ (unsigned char)*s) * 16777619u;
	return h ? h : 1;
}

static unsigned int
Brain_Next(unsigned int *h)
{
	*h ^= *h << 13;
	*h ^= *h >> 17;
	*h ^= *h << 5;
	return *h;
}

const char *
Brain_StyleName(const edict_t *ent)
{
	const char *name;
	bot_roster_t *r;
	if (!ent || !ent->client)
		return "regular";
	r = Brain_RosterEntry(ent->client->pers.netname);
	if (r && Brain_Personality(r->personality))
		return r->personality;
	name = Info_ValueForKey(ent->client->pers.userinfo, "personality");
	return *name && Brain_Personality(name) ? name : "regular";
}

const bot_personality_t *
Brain_Style(const edict_t *ent)
{
	int slot;
	const char *name;
	bot_personality_t *base;

	if (!loaded)
		Brain_LoadPersonalities(true);
	if (!ent || !ent->client)
		return &table[0];
	slot = (int)(ent - g_edicts) - 1;
	if (slot < 0 || slot >= MAX_CLIENTS)
		return &table[0];
	name = Brain_StyleName(ent);
	if (styles[slot].serial == style_serial && !strcmp(styles[slot].name, ent->client->pers.netname) &&
		!Q_stricmp(styles[slot].personality, name))
		return &styles[slot].style;
	base = Brain_Personality(name);
	if (!base)
		base = &table[0];
	styles[slot].serial = style_serial;
	Q_strlcpy(styles[slot].name, ent->client->pers.netname, sizeof(styles[slot].name));
	Q_strlcpy(styles[slot].personality, base->name, sizeof(styles[slot].personality));
	styles[slot].style = *base;
	if (base->variation > 0)
	{
		bot_personality_t *s = &styles[slot].style;
		unsigned int h = Brain_Hash(ent->client->pers.netname);
		for (int t = 0; t < ARRLEN(traits); t++)
		{
			float u;
			if (!traits[t].varies)
				continue;
			u = (Brain_Next(&h) & 0xffff) / 32767.5f - 1;
			if (traits[t].type == T_VIEW)
				*Trait_Float(s, &traits[t]) = Q_clamp(*Trait_Float(s, &traits[t]) + 0.6f * base->variation * u, -0.9f, 0.9f);
			else
				*Trait_Float(s, &traits[t]) = Q_clamp(*Trait_Float(s, &traits[t]) * (1 + base->variation * u),
					traits[t].min, traits[t].max);
		}
		/* Now and then two neighbouring weapons below the favourite trade places. */
		if (Brain_Next(&h) & 1)
		{
			int k = 1 + (int)(Brain_Next(&h) % 3); /* its favourite stays first */
			int w = s->ranking[k];
			s->ranking[k] = s->ranking[k + 1];
			s->ranking[k + 1] = w;
		}
	}
	return &styles[slot].style;
}

int
Brain_Rank(const edict_t *ent, int weapmodel)
{
	const bot_personality_t *style = Brain_Style(ent);
	for (int i = 0; i < BOT_RANKED_WEAPONS; i++)
	{
		if (style->ranking[i] == weapmodel)
			return i;
	}
	return -1;
}

/* A skill name or a step from the match's: the roster first, then addbot's. */
int
Brain_SkillFor(const edict_t *ent, int match_skill, int levels)
{
	static const char *names[] = {"easy", "normal", "hard", "brutal"};
	const char *skill = "";
	bot_roster_t *r;
	if (ent && ent->client)
	{
		r = Brain_RosterEntry(ent->client->pers.netname);
		skill = r ? r->skill : Info_ValueForKey(ent->client->pers.userinfo, "skill");
		/* A bot from outside the roster that names no skill: its personality's
		   own step, as with addbot <name> <color> hunter. */
		if (!r && !*skill)
			return Q_clamp(match_skill + (int)Brain_Style(ent)->skill, 0, levels - 1);
	}
	if (*skill == '+' || *skill == '-')
		return Q_clamp(match_skill + atoi(skill), 0, levels - 1);
	for (int i = 0; i < ARRLEN(names) && i < levels; i++)
	{
		if (!Q_stricmp(skill, names[i]))
			return i;
	}
	return Q_clamp(match_skill, 0, levels - 1);
}

/* ------------------------------------------------------------------------
 * Learning: fading scores from -1 to +1
 * ---------------------------------------------------------------------- */

typedef struct
{
	float value, time, evidence;
} brain_score_t;

typedef struct
{
	int key;
	brain_score_t danger, threat;
	float visited;
	vec3_t center;
} brain_cell_t;

typedef struct
{
	char name[16];
	brain_score_t grudge, respect;
	vec3_t last_seen;
	float seen;
} brain_opponent_t;

#define BRAIN_CELLS 256
#define BRAIN_OPPONENTS 24
#define BRAIN_BOTS 32

typedef struct
{
	char name[16];
	float used;
	int map_serial;
	brain_cell_t cells[BRAIN_CELLS];
	/* Area scoring shares one ordered list across candidate destinations. */
	float threat_time;
	int threat_count;
	struct { int index; float value; } threats[BRAIN_CELLS];
	brain_opponent_t opponents[BRAIN_OPPONENTS];
	brain_score_t weapons[16];
	brain_score_t retreat;
	float spawned, hurt_since, last_damage, damage_window, damage_time, next_heavy, next_dealt, next_passage;
	vec3_t spawn_origin;
	float chat_after;
} bot_brain_t;

#define HALF_THREAT 120.0f
#define HALF_GRUDGE 240.0f
#define HALF_RESPECT 480.0f
#define HALF_WEAPON 600.0f
#define HALF_RETREAT 900.0f

static bot_brain_t brains[BRAIN_BOTS];
static float brain_clock;
static int map_serial;
static float leader[MAX_CLIENTS];
static float next_leader, chat_global_after;
static cvar_t *bot_learning, *bot_grudges, *bot_chat, *bot_zones;

static float
Score_Fade(const brain_score_t *s, float half)
{
	return s->time > 0 || s->value != 0 ? exp2f(-(brain_clock - s->time) / half) : 0;
}

static float
Score_Get(const brain_score_t *s, float half)
{
	return s->value * Score_Fade(s, half);
}

/* What a score does to a choice: one event counts half, a pattern in full. */
static float
Score_Effect(const brain_score_t *s, float half)
{
	float fade = Score_Fade(s, half);
	return s->value * fade * Q_min(1.0f, s->evidence * fade / 2);
}

/* Each repeat counts a little less: the score nears the limit, never reaches it. */
static void
Score_Nudge(brain_score_t *s, float half, float amount)
{
	float fade = Score_Fade(s, half), v = s->value * fade;
	v += amount * (amount > 0 ? 1 - v : 1 + v);
	s->value = Q_clamp(v, -1.0f, 1.0f);
	s->evidence = s->evidence * fade + 1;
	s->time = brain_clock;
}

static qboolean
Brain_Learning(void)
{
	return deathmatch->value && (!bot_learning || bot_learning->value != 0);
}

static bot_brain_t *
Brain_Get(const edict_t *ent)
{
	static bot_brain_t *by_slot[MAX_CLIENTS];
	if (!ent || !ent->client || !(ent->svflags & SVF_BOT))
		return NULL;

	const char *name = ent->client->pers.netname;
	int slot = ent - g_edicts - 1;
	if (slot < 0 || slot >= MAX_CLIENTS)
		return NULL;
	bot_brain_t *b = by_slot[slot];
	/* Names, client slots and brain records can each be reused independently. */
	if (!b || strcmp(b->name, name))
	{
		bot_brain_t *oldest = brains;
		b = NULL;
		for (int i = 0; i < BRAIN_BOTS; i++)
		{
			if (!strcmp(brains[i].name, name))
			{
				b = &brains[i];
				break;
			}
			if (brains[i].used < oldest->used)
				oldest = &brains[i];
		}
		if (!b)
		{
			b = oldest;
			memset(b, 0, sizeof(*b));
			Q_strlcpy(b->name, name, sizeof(b->name));
		}
		by_slot[slot] = b;
	}
	b->used = brain_clock;
	if (b->map_serial != map_serial)
	{
		memset(b->cells, 0, sizeof(b->cells));
		b->map_serial = map_serial;
		b->threat_count = 0;
	}
	return b;
}

static int
Brain_CellKey(const vec3_t p)
{
	int x = ((int)floorf(p[0] / 256) + 64) & 127;
	int y = ((int)floorf(p[1] / 256) + 64) & 127;
	int z = ((int)floorf(p[2] / 128) + 32) & 63;
	return 1 + (x | y << 7 | z << 14);
}

static brain_cell_t *
Brain_Cell(bot_brain_t *b, const vec3_t p, qboolean create, float half)
{
	int key = Brain_CellKey(p), start = (unsigned int)(key * 2654435761u) % BRAIN_CELLS;
	brain_cell_t *stalest = NULL;
	float stalest_weight = 0;
	/* A writer may replace a cell or change its score within this frame. */
	if (create)
		b->threat_count = -1;
	for (int i = 0; i < 16; i++)
	{
		brain_cell_t *c = &b->cells[(start + i) % BRAIN_CELLS];
		float weight;
		if (c->key == key)
			return c;
		if (!create)
		{
			if (!c->key)
				return NULL;
			continue;
		}
		weight = c->key ? fabsf(Score_Get(&c->danger, half)) + Score_Get(&c->threat, HALF_THREAT) +
			(brain_clock - c->visited < 120 ? 0.05f : 0) : -1;
		if (!stalest || weight < stalest_weight)
		{
			stalest = c;
			stalest_weight = weight;
		}
	}
	if (!create)
		return NULL;
	memset(stalest, 0, sizeof(*stalest));
	stalest->key = key;
	stalest->center[0] = (floorf(p[0] / 256) + 0.5f) * 256;
	stalest->center[1] = (floorf(p[1] / 256) + 0.5f) * 256;
	stalest->center[2] = p[2];
	return stalest;
}

static brain_opponent_t *
Brain_Opponent(bot_brain_t *b, const edict_t *other, qboolean create)
{
	brain_opponent_t *stalest = NULL;
	if (!b || !other || !other->client)
		return NULL;
	for (int i = 0; i < BRAIN_OPPONENTS; i++)
	{
		brain_opponent_t *o = &b->opponents[i];
		if (!strcmp(o->name, other->client->pers.netname))
			return o;
		if (!stalest || o->seen + o->grudge.time < stalest->seen + stalest->grudge.time)
			stalest = o;
	}
	if (!create)
		return NULL;
	memset(stalest, 0, sizeof(*stalest));
	Q_strlcpy(stalest->name, other->client->pers.netname, sizeof(stalest->name));
	return stalest;
}

static void
Brain_Chat(edict_t *bot, bot_brain_t *b, const char *text)
{
	if (!bot_chat || bot_chat->value == 0 || brain_clock < b->chat_after || brain_clock < chat_global_after)
		return;
	b->chat_after = brain_clock + 25;
	chat_global_after = brain_clock + 8;
	gi.bprintf(PRINT_CHAT, "%s: %s\n", bot->client->pers.netname, text);
}

/* How much a grudge drives this bot against this opponent, 0..1. Against
   people it scales with difficulty: none on easy. */
static float
Brain_GrudgeEffect(const edict_t *bot, bot_brain_t *b, const edict_t *other)
{
	brain_opponent_t *o = Brain_Opponent(b, other, false);
	float g, scale = bot_grudges ? bot_grudges->value : 1;
	if (!o || scale <= 0)
		return 0;
	g = Score_Effect(&o->grudge, HALF_GRUDGE);
	if (g <= 0)
		return 0;
	if (!(other->svflags & SVF_BOT))
	{
		static const float human[] = {0, 0.5f, 0.85f, 1};
		scale *= human[Q_clamp(BotCombat_SkillOf(bot), 0, 3)];
	}
	return Q_min(1.0f, g * Brain_Style(bot)->grudge * scale);
}

static float
Brain_RespectEffect(const edict_t *bot, bot_brain_t *b, const edict_t *other)
{
	brain_opponent_t *o = Brain_Opponent(b, other, false);
	if (!o)
		return 0;
	return Q_clamp(Score_Effect(&o->respect, HALF_RESPECT) * Brain_Style(bot)->respect, 0.0f, 1.0f);
}

void
Brain_Spawned(edict_t *ent)
{
	bot_brain_t *b = Brain_Get(ent);
	if (!b)
		return;
	b->spawned = brain_clock;
	b->hurt_since = 0;
	VectorCopy(ent->s.origin, b->spawn_origin);
}

void
Brain_Alive(edict_t *ent)
{
	bot_brain_t *b;
	if (!ent || !Brain_Learning() || !(b = Brain_Get(ent)) || brain_clock < b->next_passage)
		return;
	b->next_passage = brain_clock + 2;
	if (brain_clock - b->last_damage > 3)
	{
		brain_cell_t *c = Brain_Cell(b, ent->s.origin, true, Brain_Style(ent)->danger_memory);
		Score_Nudge(&c->danger, Brain_Style(ent)->danger_memory, 0.01f * Brain_Style(ent)->danger_rate);
		c->visited = brain_clock;
	}
}

void
Brain_Damage(edict_t *targ, edict_t *attacker, int take)
{
	bot_brain_t *b;
	if (!Brain_Learning() || take <= 0 || !targ || !targ->client)
		return;
	if ((b = Brain_Get(targ)) != NULL && targ->health > 0)
	{
		const bot_personality_t *style = Brain_Style(targ);
		gitem_t *weapon = targ->client->pers.weapon;
		b->damage_window = b->damage_window * exp2f(-(brain_clock - b->damage_time) / 1.0f) + take;
		b->damage_time = b->last_damage = brain_clock;
		if ((take >= 25 || b->damage_window >= 40) && brain_clock >= b->next_heavy)
		{
			brain_cell_t *c = Brain_Cell(b, targ->s.origin, true, style->danger_memory);
			Score_Nudge(&c->danger, style->danger_memory, -0.05f * style->danger_rate);
			b->next_heavy = brain_clock + 2;
		}
		if (weapon && weapon->weapmodel > 0 && weapon->weapmodel < 16)
			Score_Nudge(&b->weapons[weapon->weapmodel], HALF_WEAPON, -0.005f * take / 10);
		if (attacker && attacker->client && attacker != targ)
		{
			brain_opponent_t *o = Brain_Opponent(b, attacker, true);
			Score_Nudge(&o->respect, HALF_RESPECT, 0.01f * take / 25 * style->opponent_rate);
		}
		if (!b->hurt_since && targ->health - take <= targ->max_health * (style->hurt + Brain_RetreatShift(targ)))
			b->hurt_since = brain_clock;
	}
	if (attacker && attacker->client && attacker != targ && (b = Brain_Get(attacker)) != NULL && attacker->health > 0)
	{
		const bot_personality_t *style = Brain_Style(attacker);
		gitem_t *weapon = attacker->client->pers.weapon;
		brain_opponent_t *o = Brain_Opponent(b, targ, true);
		if (weapon && weapon->weapmodel > 0 && weapon->weapmodel < 16)
			Score_Nudge(&b->weapons[weapon->weapmodel], HALF_WEAPON, 0.005f * take / 10);
		Score_Nudge(&o->respect, HALF_RESPECT, -0.005f * take / 25 * style->opponent_rate);
		if (brain_clock >= b->next_dealt)
		{
			brain_cell_t *c = Brain_Cell(b, attacker->s.origin, true, style->danger_memory);
			Score_Nudge(&c->danger, style->danger_memory, 0.02f * style->danger_rate);
			b->next_dealt = brain_clock + 1;
		}
	}
}

void
Brain_Death(edict_t *victim, edict_t *attacker, int mod)
{
	bot_brain_t *b;
	qboolean enemy = attacker && attacker != victim && attacker->client;

	if (!Brain_Learning() || !victim || !victim->client)
		return;
	if ((b = Brain_Get(victim)) != NULL)
	{
		const bot_personality_t *style = Brain_Style(victim);
		brain_cell_t *c = Brain_Cell(b, victim->s.origin, true, style->danger_memory);
		Score_Nudge(&c->danger, style->danger_memory, -0.25f * style->danger_rate);
		if (brain_clock - b->spawned < 5)
		{
			c = Brain_Cell(b, b->spawn_origin, true, style->danger_memory);
			Score_Nudge(&c->danger, style->danger_memory, -0.15f * style->danger_rate);
		}
		if (b->hurt_since && brain_clock - b->hurt_since > 3)
			Score_Nudge(&b->retreat, HALF_RETREAT, 0.2f);
		if (enemy)
		{
			brain_opponent_t *o = Brain_Opponent(b, attacker, true);
			vec3_t forward, to;
			float grudge = 0.2f;
			c = Brain_Cell(b, attacker->s.origin, true, style->danger_memory);
			Score_Nudge(&c->threat, HALF_THREAT, 0.5f * style->danger_rate);
			AngleVectors(victim->client->v_angle, forward, NULL, NULL);
			VectorSubtract(attacker->s.origin, victim->s.origin, to);
			VectorNormalize(to);
			/* It feels personal: killed off a fresh spawn, knifed, or from behind. */
			if (brain_clock - b->spawned < 5 || (mod & ~MOD_FRIENDLY_FIRE) == MOD_KNIFE || DotProduct(forward, to) < 0)
				grudge += 0.1f;
			Score_Nudge(&o->grudge, HALF_GRUDGE, grudge * style->opponent_rate);
			Score_Nudge(&o->respect, HALF_RESPECT, 0.15f * style->opponent_rate);
			if (DM_IsTeamMatch())
			{
				/* Teammates hear the callout: where the shot came from, at half weight. */
				for (int i = 1; i <= game.maxclients; i++)
				{
					edict_t *mate = &g_edicts[i];
					bot_brain_t *mb;
					if (mate == victim || !mate->inuse || !(mate->svflags & SVF_BOT) || !OnSameTeam(mate, victim) ||
						!(mb = Brain_Get(mate)))
						continue;
					c = Brain_Cell(mb, attacker->s.origin, true, Brain_Style(mate)->danger_memory);
					Score_Nudge(&c->threat, HALF_THREAT, 0.25f * Brain_Style(mate)->danger_rate);
				}
			}
		}
	}
	if (enemy && (b = Brain_Get(attacker)) != NULL)
	{
		const bot_personality_t *style = Brain_Style(attacker);
		brain_opponent_t *o = Brain_Opponent(b, victim, true);
		brain_cell_t *c = Brain_Cell(b, attacker->s.origin, true, style->danger_memory);
		char line[64];
		Score_Nudge(&c->danger, style->danger_memory, 0.15f * style->danger_rate);
		if (Brain_GrudgeEffect(attacker, b, victim) > 0.5f)
		{
			Com_sprintf(line, sizeof(line), "Payback, %s.", victim->client->pers.netname);
			Brain_Chat(attacker, b, line);
		}
		Score_Nudge(&o->grudge, HALF_GRUDGE, -0.3f);
		Score_Nudge(&o->respect, HALF_RESPECT, -0.1f * style->opponent_rate);
		if (attacker->health <= attacker->max_health * style->hurt)
			Score_Nudge(&b->retreat, HALF_RETREAT, -0.1f);
	}
}

/* ------------------------------------------------------------------------
 * High ground: surveyed once per map, a few frames at a time.
 * ---------------------------------------------------------------------- */

typedef struct
{
	vec3_t origin;
	float score, height, overlook, cover, items, yaw;
	int weapons[4];
} zone_candidate_t;

#define ZONE_CANDIDATES 768
#define ZONE_TARGETS 96
#define ZONE_TRACES_PER_FRAME 1600

enum { SURVEY_WAIT, SURVEY_SCAN, SURVEY_SCORE, SURVEY_DONE };

static struct
{
	int state, column, columns_x, columns_y, scored, count, target_count;
	vec3_t mins, maxs;
	float step, ground, best_overlook;
	int targets[ZONE_TARGETS];
	zone_candidate_t cand[ZONE_CANDIDATES];
} survey;

static bot_zone_t zones[BOT_MAX_ZONES];
static int zone_count;
static const vec3_t player_mins = {-16, -16, -24}, player_maxs = {16, 16, 32};

static int
Zone_Compare(const void *a, const void *b)
{
	float d = ((const zone_candidate_t *)b)->score - ((const zone_candidate_t *)a)->score;
	return d > 0 ? 1 : d < 0 ? -1 : 0;
}

static qboolean
Zone_Standable(vec3_t origin)
{
	vec3_t mins, maxs;
	trace_t tr;
	VectorCopy(player_mins, mins);
	VectorCopy(player_maxs, maxs);
	tr = gi.trace(origin, mins, maxs, origin, NULL, MASK_PLAYERSOLID);
	if (tr.startsolid || tr.allsolid)
		return false;
	return !(gi.pointcontents(origin) & (CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_WATER));
}

static int
Float_Compare(const void *a, const void *b)
{
	float d = *(const float *)a - *(const float *)b;
	return d > 0 ? 1 : d < 0 ? -1 : 0;
}

static void
Survey_Begin(void)
{
	float heights[ZONE_TARGETS];
	int spawns = 0;
	memset(&survey, 0, sizeof(survey));
	ClearBounds(survey.mins, survey.maxs);
	for (int i = game.maxclients + 1; i < globals.num_edicts && survey.target_count < ZONE_TARGETS; i++)
	{
		edict_t *e = &g_edicts[i];
		qboolean spawn = e->inuse && e->classname && !strcmp(e->classname, "info_player_deathmatch");
		if (!e->inuse || (!spawn && !(e->item && e->solid == SOLID_TRIGGER)))
			continue;
		survey.targets[survey.target_count++] = i;
		AddPointToBounds(e->s.origin, survey.mins, survey.maxs);
		if (spawn)
			heights[spawns++] = e->s.origin[2];
	}
	if (survey.target_count < 4 || !spawns)
	{
		survey.state = SURVEY_DONE;
		return;
	}
	qsort(heights, spawns, sizeof(float), Float_Compare);
	survey.ground = heights[spawns / 2];
	for (int a = 0; a < 2; a++)
	{
		survey.mins[a] -= 384;
		survey.maxs[a] += 384;
	}
	survey.mins[2] -= 256;
	survey.maxs[2] += 1024;
	{
		float area = (survey.maxs[0] - survey.mins[0]) * (survey.maxs[1] - survey.mins[1]);
		survey.step = Q_max(80.0f, sqrtf(area / 6000));
	}
	survey.columns_x = (int)((survey.maxs[0] - survey.mins[0]) / survey.step) + 1;
	survey.columns_y = (int)((survey.maxs[1] - survey.mins[1]) / survey.step) + 1;
	survey.state = SURVEY_SCAN;
}

static void
Survey_Add(const vec3_t origin)
{
	float height = origin[2] - survey.ground;
	int slot = survey.count;
	if (height < 56)
		return;
	if (slot >= ZONE_CANDIDATES)
	{
		/* Full: replace the lowest. */
		slot = 0;
		for (int i = 1; i < ZONE_CANDIDATES; i++)
		{
			if (survey.cand[i].height < survey.cand[slot].height)
				slot = i;
		}
		if (survey.cand[slot].height >= height)
			return;
	}
	else
		survey.count++;
	memset(&survey.cand[slot], 0, sizeof(survey.cand[slot]));
	VectorCopy(origin, survey.cand[slot].origin);
	survey.cand[slot].height = height;
}

static int
Survey_Scan(int budget)
{
	int traces = 0;
	while (survey.column < survey.columns_x * survey.columns_y && traces < budget)
	{
		vec3_t start, end;
		float x = survey.mins[0] + (survey.column % survey.columns_x + 0.5f) * survey.step;
		float y = survey.mins[1] + (survey.column / survey.columns_x + 0.5f) * survey.step;
		survey.column++;
		VectorSet(start, x, y, survey.maxs[2]);
		VectorSet(end, x, y, survey.mins[2]);
		/* Every floor in the column: a trace starting inside a brush passes
		   out of it, so each pass finds the next surface below. */
		for (int floors = 0; floors < 6; floors++)
		{
			trace_t tr = gi.trace(start, NULL, NULL, end, NULL, MASK_PLAYERSOLID);
			traces++;
			if (tr.fraction >= 1 || tr.allsolid)
				break;
			if (tr.plane.normal[2] >= 0.7f && !(tr.surface && (tr.surface->flags & SURF_SKY)))
			{
				vec3_t origin;
				VectorSet(origin, x, y, tr.endpos[2] + 25);
				traces++;
				if (Zone_Standable(origin))
					Survey_Add(origin);
			}
			start[2] = tr.endpos[2] - 2;
			if (start[2] <= end[2])
				break;
		}
	}
	return traces;
}

static float
Survey_Cover(vec3_t origin, int *traces)
{
	int hits = 0;
	for (int i = 0; i < 8; i++)
	{
		vec3_t end;
		float a = i * (float)M_PI / 4;
		VectorSet(end, origin[0] + cosf(a) * 96, origin[1] + sinf(a) * 96, origin[2]);
		if (gi.trace(origin, NULL, NULL, end, NULL, MASK_SOLID).fraction < 1)
			hits++;
		(*traces)++;
	}
	if (hits >= 7)
		return -1; /* a room or a corridor, not a vantage */
	return Q_max(0.0f, 1 - fabsf(hits - 3) / 4.0f);
}

static qboolean
Survey_Platform(vec3_t origin, int *traces)
{
	static const float offsets[4][2] = {{40, 0}, {-40, 0}, {0, 40}, {0, -40}};
	int good = 0;
	for (int i = 0; i < 4; i++)
	{
		vec3_t start, end;
		trace_t tr;
		VectorSet(start, origin[0] + offsets[i][0], origin[1] + offsets[i][1], origin[2]);
		VectorSet(end, start[0], start[1], origin[2] - 24 - 40);
		tr = gi.trace(start, NULL, NULL, end, NULL, MASK_PLAYERSOLID);
		(*traces)++;
		if (!tr.startsolid && tr.fraction < 1 && fabsf(tr.endpos[2] - (origin[2] - 25)) <= 18)
			good++;
	}
	return good >= 3;
}

static int
Survey_Score(int budget)
{
	int traces = 0;
	while (survey.scored < survey.count && traces < budget)
	{
		zone_candidate_t *c = &survey.cand[survey.scored++];
		vec3_t eye, facing = {0, 0, 0};
		int visible = 0, weapons = 0, seen_any = 0;
		float items = 0;
		c->score = -1;
		VectorCopy(c->origin, eye);
		eye[2] += 22;
		/* Outside the playable world nothing is in its sight at all. */
		for (int t = 0; t < survey.target_count && !seen_any; t++)
			seen_any = gi.inPVS(eye, g_edicts[survey.targets[t]].s.origin);
		if (!seen_any || !Survey_Platform(c->origin, &traces))
			continue;
		c->cover = Survey_Cover(c->origin, &traces);
		if (c->cover < 0)
			continue;
		for (int t = 0; t < survey.target_count; t++)
		{
			edict_t *e = &g_edicts[survey.targets[t]];
			vec3_t point, delta;
			float distance;
			VectorCopy(e->s.origin, point);
			point[2] += 8;
			VectorSubtract(point, eye, delta);
			distance = VectorLength(delta);
			if (distance > 2600 || !gi.inPVS(eye, point))
				continue;
			traces++;
			if (gi.trace(eye, NULL, NULL, point, NULL, MASK_OPAQUE).fraction < 0.98f)
				continue;
			visible++;
			VectorNormalize(delta);
			VectorAdd(facing, delta, facing);
			if (e->item && (e->item->flags & IT_WEAPON) && distance < 640 && weapons < 4)
			{
				c->weapons[weapons++] = survey.targets[t];
				items += BotCombat_ProfileRange(e->item->weapmodel) >= 370 ? 0.5f : 0.25f;
			}
		}
		c->overlook = (float)visible / survey.target_count;
		c->items = Q_min(1.0f, items);
		c->yaw = atan2f(facing[1], facing[0]) * 180 / (float)M_PI;
		c->score = visible >= 3 ? 0 : -1;
		survey.best_overlook = Q_max(survey.best_overlook, c->overlook);
	}
	return traces;
}

static int
Zone_SpawnEntity(const vec3_t origin, float yaw)
{
	edict_t *e = G_Spawn();
	e->classname = "bot_zone";
	e->svflags |= SVF_NOCLIENT;
	e->solid = SOLID_NOT;
	VectorCopy(origin, e->s.origin);
	e->s.angles[YAW] = yaw;
	return (int)(e - g_edicts);
}

static void
Survey_Finish(void)
{
	int picked = 0;
	for (int i = 0; i < survey.count; i++)
	{
		zone_candidate_t *c = &survey.cand[i];
		float overlook;
		if (c->score < 0 || survey.best_overlook <= 0)
			continue;
		overlook = c->overlook / survey.best_overlook;
		c->score = overlook < 0.25f ? -1 :
			0.35f * Q_min(1.0f, c->height / 256) + 0.4f * overlook + 0.1f * c->cover + 0.15f * c->items;
	}
	qsort(survey.cand, survey.count, sizeof(survey.cand[0]), Zone_Compare);
	for (int i = 0; i < survey.count && zone_count < BOT_MAX_ZONES && picked < 6; i++)
	{
		zone_candidate_t *c = &survey.cand[i];
		qboolean near = false;
		if (c->score < 0.35f)
			break;
		for (int z = 0; z < zone_count && !near; z++)
		{
			vec3_t d;
			VectorSubtract(zones[z].origin, c->origin, d);
			near = VectorLength(d) < 600;
		}
		if (near)
			continue;
		bot_zone_t *zone = &zones[zone_count++];
		memset(zone, 0, sizeof(*zone));
		VectorCopy(c->origin, zone->origin);
		zone->quality = Q_min(1.0f, c->score);
		zone->height = c->height;
		zone->overlook = c->overlook;
		zone->cover = c->cover;
		zone->items = c->items;
		memcpy(zone->weapons, c->weapons, sizeof(zone->weapons));
		zone->entity = Zone_SpawnEntity(c->origin, c->yaw);
		picked++;
	}
	gi.dprintf("bot_zones map=%s zones=%d candidates=%d ground=%.0f\n", level.mapname, zone_count, survey.count, survey.ground);
	for (int z = 0; z < zone_count; z++)
		gi.dprintf("bot_zone %d %s quality=%.2f height=%.0f overlook=%.2f cover=%.2f items=%.2f at %.0f %.0f %.0f\n",
			z, zones[z].mapper ? "perch" : "auto", zones[z].quality, zones[z].height, zones[z].overlook,
			zones[z].cover, zones[z].items, zones[z].origin[0], zones[z].origin[1], zones[z].origin[2]);
	survey.state = SURVEY_DONE;
}

static void
Survey_Run(void)
{
	int traces = 0;
	if (survey.state == SURVEY_DONE || (bot_zones && bot_zones->value == 0))
		return;
	if (survey.state == SURVEY_WAIT)
	{
		if (level.time < 1.5f)
			return;
		/* A mapper's perch is high ground too, and comes first. */
		for (int i = game.maxclients + 1; i < globals.num_edicts && zone_count < BOT_MAX_ZONES; i++)
		{
			edict_t *e = &g_edicts[i];
			if (!e->inuse || !e->classname || strcmp(e->classname, "info_bot_vantage"))
				continue;
			bot_zone_t *zone = &zones[zone_count++];
			memset(zone, 0, sizeof(*zone));
			VectorCopy(e->s.origin, zone->origin);
			zone->quality = 0.85f;
			zone->mapper = true;
			zone->entity = i;
		}
		Survey_Begin();
		if (survey.state == SURVEY_DONE)
			return;
		/* the perches belong to the weapons around them, too */
	}
	while (traces < ZONE_TRACES_PER_FRAME && survey.state != SURVEY_DONE)
	{
		if (survey.state == SURVEY_SCAN)
		{
			traces += Survey_Scan(ZONE_TRACES_PER_FRAME - traces);
			if (survey.column >= survey.columns_x * survey.columns_y)
				survey.state = SURVEY_SCORE;
		}
		else if (survey.state == SURVEY_SCORE)
		{
			traces += Survey_Score(ZONE_TRACES_PER_FRAME - traces);
			if (survey.scored >= survey.count)
				Survey_Finish();
		}
	}
}

qboolean
Brain_IsZone(const edict_t *ent)
{
	return ent && ent->inuse && ent->classname && !strcmp(ent->classname, "bot_zone");
}

const bot_zone_t *
Brain_ZoneFor(const edict_t *ent)
{
	int number = (int)(ent - g_edicts);
	for (int z = 0; z < zone_count; z++)
	{
		if (zones[z].entity == number)
			return &zones[z];
	}
	return NULL;
}

int
Brain_ZoneCount(void)
{
	return zone_count;
}

qboolean
Brain_ZoneUsable(edict_t *bot)
{
	return Brain_Style(bot)->high_ground > 0 && BotCombat_LongGun(bot) != NULL;
}

/* What climbing to this spot is worth right now. */
float
Brain_ZoneValue(edict_t *bot, const edict_t *zone_ent, float best_gun, qboolean hurt)
{
	const bot_zone_t *zone = Brain_ZoneFor(zone_ent);
	const bot_personality_t *style = Brain_Style(bot);
	float situation;
	if (!zone || hurt || level.time < zone->disabled_until || style->high_ground <= 0 ||
		(bot_zones && bot_zones->value == 0))
		return 0;
	situation = BotCombat_LongGun(bot) ? 1.0f : best_gun > 1.2f ? 0.25f : 0.1f;
	if (zone->activity && level.time - zone->activity < 15)
		situation *= 1.4f;
	return 40 * zone->quality * style->high_ground * situation * Brain_AreaFactor(bot, zone->origin);
}

/* A weapon that sits on high ground is worth more: the spot comes with it. */
float
Brain_ZoneWeaponBonus(edict_t *bot, const edict_t *item)
{
	int number = (int)(item - g_edicts);
	float best = 0;
	if (bot_zones && bot_zones->value == 0)
		return 0;
	for (int z = 0; z < zone_count; z++)
	{
		if (level.time < zones[z].disabled_until)
			continue;
		for (int w = 0; w < 4; w++)
		{
			if (zones[z].weapons[w] == number)
				best = Q_max(best, 12 * zones[z].quality);
		}
	}
	return best * Brain_Style(bot)->high_ground;
}

void
Brain_ZoneFailed(const edict_t *zone_ent)
{
	bot_zone_t *zone = (bot_zone_t *)Brain_ZoneFor(zone_ent);
	if (zone && ++zone->failures >= 3)
	{
		/* Nobody gets there: rest it, then let bots try again. */
		zone->failures = 0;
		zone->disabled_until = level.time + 120;
	}
}

void
Brain_ZoneReached(const edict_t *zone_ent)
{
	bot_zone_t *zone = (bot_zone_t *)Brain_ZoneFor(zone_ent);
	if (zone)
		zone->failures = 0;
}

/* ------------------------------------------------------------------------
 * Using what was learned
 * ---------------------------------------------------------------------- */

/* 0.6 to 1.4: danger and the spots it was shot from, against a little
   curiosity for places it has not been lately. */
float
Brain_AreaFactor(const edict_t *bot, const vec3_t origin)
{
	bot_brain_t *b;
	const bot_personality_t *style;
	brain_cell_t *c;
	float score = 0.1f;
	vec3_t eye;
	if (!Brain_Learning() || !(b = Brain_Get(bot)))
		return 1;
	style = Brain_Style(bot);
	c = Brain_Cell(b, origin, false, style->danger_memory);
	if (c)
	{
		score = Score_Effect(&c->danger, style->danger_memory);
		if (!c->visited || brain_clock - c->visited > 90)
			score += 0.1f;
	}
	VectorCopy(origin, eye);
	eye[2] += 22;
	if (b->threat_count < 0 || b->threat_time != brain_clock)
	{
		b->threat_time = brain_clock;
		b->threat_count = 0;
		for (int i = 0; i < BRAIN_CELLS; i++)
		{
			brain_cell_t *t = &b->cells[i];
			float threat;
			if (!t->key || (threat = Score_Effect(&t->threat, HALF_THREAT)) < 0.15f)
				continue;
			b->threats[b->threat_count].index = i;
			b->threats[b->threat_count++].value = threat;
		}
	}
	for (int i = 0; i < b->threat_count; i++)
	{
		brain_cell_t *t = &b->cells[b->threats[i].index];
		float threat = b->threats[i].value;
		vec3_t d;
		VectorSubtract(t->center, origin, d);
		if (VectorLength(d) < 320)
			score += threat * style->contest * 0.6f; /* go and take that spot */
		else if (gi.inPVS(eye, t->center))
			score -= threat * (1 - style->contest) * 0.5f; /* stay out of its sight */
	}
	return 1 + 0.4f * Q_clamp(score, -1.0f, 1.0f);
}

/* Multiplies the distance a bot weighs an opponent at: below 1 is preferred. */
float
Brain_TargetBias(const edict_t *bot, const edict_t *other)
{
	bot_brain_t *b;
	float bias = 1, scale = bot_grudges ? bot_grudges->value : 1;
	if (!Brain_Learning() || !(b = Brain_Get(bot)))
		return 1;
	bias -= 0.35f * Brain_GrudgeEffect(bot, b, other);
	if (scale > 0)
		bias -= 0.2f * Q_min(1.0f, scale) * Brain_Leader(other);
	return Q_max(0.55f, bias);
}

float
Brain_MemoryBonus(const edict_t *bot, const edict_t *other)
{
	bot_brain_t *b;
	if (!Brain_Learning() || !(b = Brain_Get(bot)))
		return 0;
	return Brain_Style(bot)->memory * Brain_GrudgeEffect(bot, b, other);
}

qboolean
Brain_WantsChase(const edict_t *bot, const edict_t *other)
{
	const bot_personality_t *style = Brain_Style(bot);
	bot_brain_t *b;
	float grudge, respect;
	if (!other || !Brain_Learning() || !(b = Brain_Get(bot)))
		return style->chases;
	grudge = Brain_GrudgeEffect(bot, b, other);
	respect = Brain_RespectEffect(bot, b, other);
	if (grudge > 0.5f && respect < 0.6f)
		return true; /* "I've got you this time" */
	if (respect > 0.6f && grudge < 0.3f)
		return false; /* leave that one alone */
	return style->chases;
}

/* With nothing better to do, a bot with a grudge goes where its rival was. */
qboolean
Brain_HuntTarget(const edict_t *bot, vec3_t where)
{
	bot_brain_t *b;
	brain_opponent_t *best = NULL;
	float best_grudge = 0.4f;
	if (!Brain_Learning() || !(b = Brain_Get(bot)))
		return false;
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *other = &g_edicts[i];
		brain_opponent_t *o;
		float g;
		if (!other->inuse || other == bot || !other->client || other->deadflag || OnSameTeam((edict_t *)bot, other) ||
			!(o = Brain_Opponent(b, other, false)) || !o->seen || brain_clock - o->seen > 25)
			continue;
		g = Brain_GrudgeEffect(bot, b, other);
		if (g > best_grudge && Brain_RespectEffect(bot, b, other) < 0.6f)
		{
			best = o;
			best_grudge = g;
		}
	}
	if (!best)
		return false;
	VectorCopy(best->last_seen, where);
	return true;
}

float
Brain_RetreatShift(const edict_t *bot)
{
	bot_brain_t *b;
	if (!Brain_Learning() || !(b = Brain_Get(bot)))
		return 0;
	return 0.15f * Score_Effect(&b->retreat, HALF_RETREAT);
}

float
Brain_WeaponLearned(const edict_t *bot, int weapmodel)
{
	bot_brain_t *b;
	if (!Brain_Learning() || weapmodel <= 0 || weapmodel >= 16 || !(b = Brain_Get(bot)))
		return 0;
	return Q_clamp(Score_Effect(&b->weapons[weapmodel], HALF_WEAPON) * 4, -1.0f, 1.0f);
}

float
Brain_Leader(const edict_t *other)
{
	int slot = (int)(other - g_edicts) - 1;
	return slot >= 0 && slot < MAX_CLIENTS ? leader[slot] : 0;
}

void
Brain_Saw(edict_t *bot, edict_t *other, qboolean new_contact)
{
	bot_brain_t *b;
	brain_opponent_t *o;
	vec3_t eye;
	if (!Brain_Learning() || !(b = Brain_Get(bot)) || !(o = Brain_Opponent(b, other, true)))
		return;
	if (new_contact && Brain_GrudgeEffect(bot, b, other) > 0.6f && brain_clock - o->seen > 10)
	{
		char line[64];
		Com_sprintf(line, sizeof(line), "You again, %s.", other->client->pers.netname);
		Brain_Chat(bot, b, line);
	}
	VectorCopy(other->s.origin, o->last_seen);
	o->seen = brain_clock;
	for (int z = 0; z < zone_count; z++)
	{
		VectorCopy(zones[z].origin, eye);
		eye[2] += 22;
		if (level.time - zones[z].activity > 2 && gi.inPVS(eye, other->s.origin))
			zones[z].activity = level.time;
	}
}

/* The kill feed is public: everyone knows who is running away with it. */
static void
Brain_UpdateLeaders(void)
{
	int scores[MAX_CLIENTS], count = 0, median;
	float span;
	memset(leader, 0, sizeof(leader));
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *e = &g_edicts[i];
		if (e->inuse && e->client && !e->client->resp.spectator)
			scores[count++] = e->client->resp.score;
	}
	if (count < 3)
		return;
	for (int i = 1; i < count; i++)
	{
		for (int j = i; j > 0 && scores[j] < scores[j - 1]; j--)
		{
			int t = scores[j];
			scores[j] = scores[j - 1];
			scores[j - 1] = t;
		}
	}
	median = scores[count / 2];
	span = Q_max(5.0f, fraglimit->value * 0.25f);
	for (int i = 1; i <= game.maxclients && i <= MAX_CLIENTS; i++)
	{
		edict_t *e = &g_edicts[i];
		if (e->inuse && e->client && !e->client->resp.spectator)
			leader[i - 1] = Q_clamp((e->client->resp.score - median - 3) / span, 0.0f, 1.0f);
	}
}

void
Brain_Frame(void)
{
	brain_clock += g_frametime;
	if (!deathmatch->value)
		return;
	if (brain_clock >= next_leader)
	{
		next_leader = brain_clock + 1;
		Brain_UpdateLeaders();
	}
	Survey_Run();
}

/* ------------------------------------------------------------------------
 * Lifecycle and the report
 * ---------------------------------------------------------------------- */

void
Brain_Init(void)
{
	if (!bot_learning)
	{
		bot_learning = gi.cvar("bot_learning", "1", 0);
		bot_grudges = gi.cvar("bot_grudges", "1", 0);
		bot_chat = gi.cvar("bot_chat", "1", 0);
		bot_zones = gi.cvar("bot_zones", "1", 0);
		for (int i = 0; i < BOT_RANKED_WEAPONS; i++)
			rank_weights[i] = BotCombat_ProfileValue(weapon_ids[i].weapmodel);
	}
	if (!loaded)
		Brain_LoadPersonalities(true);
}

void
Brain_LevelReset(void)
{
	Brain_Init();
	map_serial++;
	zone_count = 0;
	memset(&survey, 0, sizeof(survey));
	memset(leader, 0, sizeof(leader));
	memset(styles, 0, sizeof(styles));
}

void
Brain_Forget(const char *bot)
{
	for (int i = 0; i < BRAIN_BOTS; i++)
	{
		if (!*bot || !Q_stricmp(brains[i].name, bot))
			memset(&brains[i], 0, sizeof(brains[i]));
	}
}

static int
Shown(float score)
{
	return (int)roundf(50 + 50 * Q_clamp(score, -1.0f, 1.0f));
}

void
Brain_Report(const char *bot, void (*line)(void *context, const char *text), void *context, qboolean menu)
{
	bot_brain_t *b = NULL;
	char text[160];
	/* Title, retreat and the four section headings. */
	int available = PP_MENU_TEXT_LINES - 6;
	const bot_personality_t *style = &table[0];
	edict_t *ent = NULL;
	for (int i = 0; i < BRAIN_BOTS; i++)
	{
		if (*brains[i].name && !Q_stricmp(brains[i].name, bot))
			b = &brains[i];
	}
	for (int i = 1; i <= game.maxclients; i++)
	{
		if (g_edicts[i].inuse && g_edicts[i].client && !Q_stricmp(g_edicts[i].client->pers.netname, bot))
			ent = &g_edicts[i];
	}
	if (ent && (ent->svflags & SVF_BOT))
		style = Brain_Style(ent);
	if (!b)
	{
		Com_sprintf(text, sizeof(text), "%s has learned nothing yet.", bot);
		line(context, text);
		return;
	}
	Com_sprintf(text, sizeof(text), "%s, %s. Scores: 50 neutral, 0 worst, 100 best.", b->name, style->name);
	line(context, text);
	Com_sprintf(text, sizeof(text), "Retreat: breaks off %+.0f%% health from what it learned.",
		100 * 0.15f * Score_Effect(&b->retreat, HALF_RETREAT));
	line(context, text);
	line(context, "Opponents (grudge / respect):");
	for (int i = 0; i < BRAIN_OPPONENTS; i++)
	{
		brain_opponent_t *o = &b->opponents[i];
		if (!*o->name || (!o->seen && !o->grudge.time && !o->respect.time))
			continue;
		available--;
		Com_sprintf(text, sizeof(text), "  %-15s grudge %3d  respect %3d  seen %s", o->name,
			Shown(Score_Get(&o->grudge, HALF_GRUDGE)), Shown(Score_Get(&o->respect, HALF_RESPECT)),
			o->seen ? va("%.0fs ago", brain_clock - o->seen) : "never");
		line(context, text);
	}
	line(context, "Places on this map (safety, worst first):");
	if (b->map_serial != map_serial)
		line(context, "  nothing on this map yet");
	else
	{
		brain_cell_t *list[BRAIN_CELLS];
		int count = 0;
		for (int i = 0; i < BRAIN_CELLS; i++)
		{
			if (b->cells[i].key && Score_Get(&b->cells[i].danger, style->danger_memory) < -0.02f)
				list[count++] = &b->cells[i];
		}
		for (int i = 1; i < count; i++)
		{
			for (int j = i; j > 0 && Score_Get(&list[j]->danger, style->danger_memory) <
				Score_Get(&list[j - 1]->danger, style->danger_memory); j--)
			{
				brain_cell_t *t = list[j];
				list[j] = list[j - 1];
				list[j - 1] = t;
			}
		}
		for (int i = 0; i < count && i < 6; i++)
		{
			available--;
			Com_sprintf(text, sizeof(text), "  near %5.0f %5.0f %4.0f  safety %3d", list[i]->center[0],
				list[i]->center[1], list[i]->center[2], Shown(Score_Get(&list[i]->danger, style->danger_memory)));
			line(context, text);
		}
	}
	/* Keep the complete weapon section. Only trim threats for the menu. */
	for (int r = 0; r < BOT_RANKED_WEAPONS; r++)
		if (b->weapons[style->ranking[r]].time > 0)
			available--;
	struct { brain_cell_t *cell; float value; } threats[BRAIN_CELLS];
	int count = 0;
	line(context, "Where it was shot from (threat):");
	for (int i = 0; b->map_serial == map_serial && i < BRAIN_CELLS; i++)
	{
		brain_cell_t *c = &b->cells[i];
		float v = c->key ? Score_Get(&c->threat, HALF_THREAT) : 0;
		if (v < 0.1f)
			continue;
		int j = count++;
		while (j > 0 && v > threats[j - 1].value)
		{
			threats[j] = threats[j - 1];
			j--;
		}
		threats[j].cell = c;
		threats[j].value = v;
	}
	int shown = menu && count > available ? available - 1 : count;
	for (int i = 0; i < shown; i++)
	{
		brain_cell_t *c = threats[i].cell;
		Com_sprintf(text, sizeof(text), "  near %5.0f %5.0f %4.0f  threat %3d", c->center[0], c->center[1],
			c->center[2], (int)roundf(100 * threats[i].value));
		line(context, text);
	}
	if (shown < count)
	{
		Com_sprintf(text, sizeof(text), "  %d more threats omitted", count - shown);
		line(context, text);
	}
	line(context, "Weapons (how they worked for it):");
	for (int r = 0; r < BOT_RANKED_WEAPONS; r++)
	{
		int w = style->ranking[r];
		if (b->weapons[w].time > 0)
		{
			Com_sprintf(text, sizeof(text), "  #%-2d %-22s %3d", r + 1, Brain_WeaponName(w),
				Shown(Score_Get(&b->weapons[w], HALF_WEAPON) * 4));
			line(context, text);
		}
	}
}
