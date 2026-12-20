/* Deathmatch progress is independent of edict slots and campaign saves.
 * Each player has one writer per group. Keep the lock on a separate inode
 * so replacing the JSON file never releases it. */
#include "header/local.h"
#include "../common/header/pp_json.h"
#include "../common/header/pp_localfile.h"
#include "../common/header/blind_bags.h"
#include <limits.h>
#ifdef _WIN32
#include <share.h>
#include <io.h>
#else
#include <sys/file.h>
#include <dirent.h>
#endif

typedef struct
{
	int owned[BAG_SLOTS], equipped[BAG_SLOTS], pellets;
} collection_t;

static const char *const bag_keys[BAG_SLOTS] = {"soldier", "weapon", "tank", "zombie"};
static qboolean bags_enabled;

typedef struct
{
	collection_t collection;
	char id[33];
	FILE *lock;
	qboolean warned;
	int totals[DM_METRIC_COUNT];
	int accounted[DM_METRIC_COUNT];
} profile_t;

static profile_t profiles[MAX_CLIENTS];
static char directory[MAX_OSPATH + 64];
static const char *const metrics[DM_METRIC_COUNT] = {
	[DM_FRAGS] = "frags", [DM_DEATHS] = "deaths", [DM_STREAK] = "best_streak",
	[DM_HEALTH] = "health", [DM_AMMO] = "ammo", [DM_SPRUES_FOUND] = "sprues_found"
};

/* These limits belong to this match only. A player can move to another
 * server and back, so never write a round's restrictions into shared data. */
static struct
{
	char id[33];
	unsigned int bought;
	int field, next_field;
} purchases[MAX_CLIENTS];
static int purchase_count;
static time_t next_cleanup;

static qboolean
ValidId(const char *id)
{
	return id && ((strlen(id) == 32 && strspn(id, "0123456789abcdef") == 32) ||
		(!strncmp(id, "local", 5) && strlen(id) == 6 && id[5] >= '1' && id[5] <= '4'));
}

static FILE *
LockProfile(const char *id)
{
	char path[MAX_OSPATH + 128];
	snprintf(path, sizeof(path), "%s/%s.lock", directory, id);
#ifdef _WIN32
	return _fsopen(path, "ab", _SH_DENYRW);
#else
	FILE *file = fopen(path, "ab");
	if (file && flock(fileno(file), LOCK_EX | LOCK_NB))
	{
		fclose(file);
		return NULL;
	}
	return file;
#endif
}

static qboolean
Number(json_value_t *obj, const char *key, int max, int *value)
{
	double n = JSON_GetNumber(JSON_GetMember(obj, key), -1);
	if (!(n >= 0 && n <= max) || (int)n != n)
		return false;
	*value = (int)n;
	return true;
}

static qboolean
ReadZombieLoadout(json_value_t *profile, dm_loadout_t *kit)
{
	/* Version 1 records written before the zombie shop have no such object. */
	json_value_t *obj = JSON_GetMember(profile, "zombie");
	if (!obj)
		return true;
	int mutations, ultimates, equipped, ultimate;
	if (!Number(obj, "owned_mutations", (1 << MUT_COUNT) - 1, &mutations) ||
		!Number(obj, "owned_ultimates", (1 << ZULT_COUNT) - 1, &ultimates) ||
		!Number(obj, "mutations", (1 << MUT_COUNT) - 1, &equipped) ||
		!Number(obj, "ultimate", ZULT_COUNT - 1, &ultimate) ||
		(equipped & ~mutations) || (ultimates & 1) || (ultimate && !(ultimates & (1 << ultimate))))
		return false;
	int slots = 0;
	for (int bits = equipped; bits; bits &= bits - 1)
		++slots;
	if (slots > QM_MUTATION_SLOTS)
		return false;
	kit->owned_mutations = mutations;
	kit->owned_zombie_ultimates = ultimates;
	kit->preferred_mutations = equipped;
	kit->preferred_zombie_ultimate = ultimate;
	return true;
}

static qboolean
ReadPaint(json_value_t *obj, int *owned, int *equipped)
{
	return Number(obj, "owned", BAG_MASK, owned) && Number(obj, "equipped", BAG_COUNT, equipped) &&
		(!*equipped || (*owned & (1 << (*equipped - 1))));
}

static qboolean
ReadCollection(json_value_t *bags, collection_t *c)
{
	if (!bags) return true;
	if (!Number(bags, "pellets", INT_MAX, &c->pellets)) return false;
	if (JSON_GetMember(bags, "owned"))
	{
		/* The first experiment sold pairs. Preserve both halves and their selection. */
		if (!ReadPaint(bags, &c->owned[BAG_BODY], &c->equipped[BAG_BODY])) return false;
		c->owned[BAG_WEAPON] = c->owned[BAG_BODY];
		c->equipped[BAG_WEAPON] = c->equipped[BAG_BODY];
		return true;
	}
	for (int i = 0; i < BAG_SLOTS; ++i)
		if (!ReadPaint(JSON_GetMember(bags, bag_keys[i]), &c->owned[i], &c->equipped[i]))
			return false;
	return true;
}

static qboolean
ReadProfile(profile_t *p, gclient_t *cl)
{
	char path[MAX_OSPATH + 128], text[4096];
	snprintf(path, sizeof(path), "%s/%s.json", directory, p->id);
	FILE *file = fopen(path, "rb");
	if (!file)
		return errno == ENOENT;
	size_t size = fread(text, 1, sizeof(text), file);
	int failed = ferror(file);
	fclose(file);
	if (failed || size == sizeof(text) || memchr(text, 0, size))
		return false;
	text[size] = 0;
	json_value_t *obj = JSON_Parse(text, NULL, 0);
	if (!obj)
		return false;

	quartermaster_progress_t wallet = {0};
	dm_loadout_t kit = {0};
	collection_t collection = {0};
	int perks, ultimates, selected, ultimate, tier;
	int totals[DM_METRIC_COUNT];
	double seen = JSON_GetNumber(JSON_GetMember(obj, "last_seen"), -1);
	qboolean valid = JSON_GetNumber(JSON_GetMember(obj, "version"), 0) == 1 &&
		seen > 0 && Number(obj, "sprues", INT_MAX, &wallet.sprues) &&
		Number(obj, "owned_perks", (1 << PERK_COUNT) - 1, &perks) &&
		Number(obj, "owned_ultimates", (1 << ULT_COUNT) - 1, &ultimates) &&
		Number(obj, "preferred_perks", (1 << PERK_COUNT) - 1, &selected) &&
		Number(obj, "preferred_ultimate", ULT_COUNT - 1, &ultimate) &&
		ReadZombieLoadout(obj, &kit) && ReadCollection(JSON_GetMember(obj, "blind_bags"), &collection);
	for (int i = 0; valid && i < QM_UPGRADE_COUNT; i++)
	{
		valid = Number(obj, pp_upgrades[i].key, QM_DM_TIERS, &tier);
		if (valid)
			wallet.tier[i] = tier;
	}
	for (int i = 0; valid && i < DM_METRIC_COUNT; i++)
		valid = Number(obj, metrics[i], INT_MAX, &totals[i]);
	JSON_Free(obj);
	if (!valid)
		return false;
	if (pp_rules.retention_days && time(NULL) - seen >= pp_rules.retention_days * 86400.0)
	{
		if (!cl && remove(path))
			gi.dprintf("Progression: could not expire an inactive record.\n");
		return true;
	}
	if (!cl)
		return true;

	p->collection = collection;
	cl->quartermaster.progress = wallet;
	kit.owned_perks = perks;
	kit.owned_ultimates = ultimates;
	kit.preferred_perks = selected;
	kit.preferred_ultimate = ultimate;
	cl->loadout = kit;
	memcpy(p->totals, totals, sizeof(totals));
	return true;
}

/* Never remove unrecognized files, unreadable records or active profiles.
 * Keep the empty lock file to avoid racing another process opening it. */
static void
CheckInactive(const char *filename)
{
	const char *ext = strrchr(filename, '.');
	profile_t profile = {0};
	if (!ext || strcmp(ext, ".json") || ext - filename >= (int)sizeof(profile.id))
		return;
	memcpy(profile.id, filename, ext - filename);
	if (ValidId(profile.id) && (profile.lock = LockProfile(profile.id)) != NULL)
	{
		ReadProfile(&profile, NULL);
		fclose(profile.lock);
	}
}

static void
ExpireInactive(void)
{
	if (!pp_rules.retention_days || time(NULL) < next_cleanup)
		return;
	next_cleanup = time(NULL) + 86400;
#ifdef _WIN32
	char pattern[MAX_OSPATH + 80];
	struct _finddata_t entry;
	snprintf(pattern, sizeof(pattern), "%s/*.json", directory);
	intptr_t handle = _findfirst(pattern, &entry);
	if (handle != -1)
	{
		do
			CheckInactive(entry.name);
		while (!_findnext(handle, &entry));
		_findclose(handle);
	}
#else
	DIR *dir = opendir(directory);
	if (dir)
	{
		struct dirent *entry;
		while ((entry = readdir(dir)) != NULL)
			CheckInactive(entry->d_name);
		closedir(dir);
	}
#endif
}

static void
Collect(profile_t *p, const gclient_t *cl)
{
	for (int i = 0; i < DM_METRIC_COUNT; i++)
	{
		int n = cl->deathmatch_round.stats[i];
		if (i == DM_STREAK)
			p->totals[i] = Q_max(p->totals[i], n);
		else if (n > p->accounted[i])
			p->totals[i] += Q_min(n - p->accounted[i], INT_MAX - p->totals[i]);
		p->accounted[i] = n;
	}
}

static qboolean
WriteProfile(profile_t *p, const gclient_t *cl)
{
	char path[MAX_OSPATH + 128], tmp[MAX_OSPATH + 144];
	snprintf(path, sizeof(path), "%s/%s.json", directory, p->id);
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	FILE *file = fopen(tmp, "wb");
	if (!file)
		return false;
	const dm_loadout_t *kit = &cl->loadout;
	const quartermaster_progress_t *wallet = &cl->quartermaster.progress;
	fprintf(file, "{\n  \"version\": 1,\n  \"last_seen\": %lld,\n  \"name\": \"", (long long)time(NULL));
	for (const unsigned char *s = (const unsigned char *)cl->pers.netname; *s; ++s)
	{
		if (*s == '"' || *s == '\\')
			fputc('\\', file);
		fputc(*s >= 32 && *s < 127 ? *s : '?', file);
	}
	fprintf(file, "\",\n  \"sprues\": %d,\n  \"owned_perks\": %u,\n  \"owned_ultimates\": %u,"
		"\n  \"preferred_perks\": %u,\n  \"preferred_ultimate\": %d",
		wallet->sprues, kit->owned_perks, kit->owned_ultimates, kit->preferred_perks, kit->preferred_ultimate);
	fprintf(file, ",\n  \"zombie\": {\"owned_mutations\": %u, \"owned_ultimates\": %u, "
		"\"mutations\": %u, \"ultimate\": %d}", kit->owned_mutations, kit->owned_zombie_ultimates,
		kit->preferred_mutations, kit->preferred_zombie_ultimate);
	for (int i = 0; i < QM_UPGRADE_COUNT; i++)
		fprintf(file, ",\n  \"%s\": %d", pp_upgrades[i].key, wallet->tier[i]);
	for (int i = 0; i < DM_METRIC_COUNT; i++)
		fprintf(file, ",\n  \"%s\": %d", metrics[i], p->totals[i]);
	const collection_t *c = &p->collection;
	if (c->pellets || c->owned[0] || c->owned[1] || c->owned[2] || c->owned[3])
	{
		fprintf(file, ",\n  \"blind_bags\": {\"pellets\": %d", c->pellets);
		for (int i = 0; i < BAG_SLOTS; ++i)
			fprintf(file, ",\n    \"%s\": {\"owned\": %d, \"equipped\": %d}",
				bag_keys[i], c->owned[i], c->equipped[i]);
		fputc('}', file);
	}
	fputs("\n}\n", file);
	return PP_CommitFile(file, tmp, path);
}

static void
Save(int slot)
{
	profile_t *p = &profiles[slot];
	if (!p->lock)
		return;
	gclient_t *cl = game.clients + slot;
	Collect(p, cl);
	if (WriteProfile(p, cl))
		p->warned = false;
	else if (!p->warned)
	{
		gi.dprintf("Progression: save failed for slot %d. Check %s\n", slot + 1, directory);
		p->warned = true;
	}
}

static void
Close(int slot)
{
	profile_t *p = &profiles[slot];
	if (p->lock)
	{
		Save(slot);
		fclose(p->lock);
	}
	memset(p, 0, sizeof(*p));
}

void
Progress_Connect(edict_t *ent, const char *id)
{
	int slot = ent - g_edicts - 1;
	if (slot < 0 || slot >= game.maxclients)
		return;
	Close(slot);
	ent->client->quartermaster.progress.sprues = pp_rules.starting_sprues;
	if (directory[0] && !(ent->svflags & SVF_BOT) && ValidId(id))
		Q_strlcpy(profiles[slot].id, id, sizeof(profiles[slot].id));
}

void
Progress_Begin(edict_t *ent)
{
	if (!directory[0] || (ent->svflags & SVF_BOT))
		return;
	int slot = ent - g_edicts - 1;
	profile_t *p = &profiles[slot];
	if (p->lock)
		return;
	if (!p->id[0])
	{
		gi.cprintf(ent, PRINT_HIGH, "Guest player. No persistent player ID.\n");
		return;
	}
	p->lock = LockProfile(p->id);
	if (!p->lock || !ReadProfile(p, ent->client))
	{
		if (p->lock)
			fclose(p->lock);
		memset(p, 0, sizeof(*p));
		gi.cprintf(ent, PRINT_HIGH, "Profile busy or unreadable. Guest session only, reconnect to retry.\n");
		gi.dprintf("Progression: busy or unreadable profile for slot %d\n", slot + 1);
		return;
	}
	for (int i = 0; i < purchase_count; i++)
		if (!strcmp(purchases[i].id, p->id))
			ent->client->deathmatch_round.upgrades_bought = purchases[i].bought;
	gi.cprintf(ent, PRINT_HIGH, "Progress group %s. %d Sprues. Type mystats for totals.\n",
		pp_rules.group, ent->client->quartermaster.progress.sprues);
	Save(slot);
}

void
Progress_Stats(edict_t *ent)
{
	profile_t *p = &profiles[ent - g_edicts - 1];
	if (!p->lock)
	{
		gi.cprintf(ent, PRINT_HIGH, "No persistent profile for this session.\n");
		return;
	}
	Collect(p, ent->client);
	gi.cprintf(ent, PRINT_HIGH, "%s | %d Sprues\n%d frags, %d deaths, best streak %d\n"
		"%d ammo, %d health, %d Sprues found\n",
		pp_rules.group, ent->client->quartermaster.progress.sprues, p->totals[DM_FRAGS],
		p->totals[DM_DEATHS], p->totals[DM_STREAK], p->totals[DM_AMMO],
		p->totals[DM_HEALTH], p->totals[DM_SPRUES_FOUND]);
}

static int
PurchaseIndex(const profile_t *p, qboolean create)
{
	int i = 0;
	while (i < purchase_count && strcmp(purchases[i].id, p->id))
		i++;
	if (i < purchase_count) return i;
	if (!create || i == MAX_CLIENTS) return -1;
	memset(&purchases[i], 0, sizeof(purchases[i]));
	Q_strlcpy(purchases[i].id, p->id, sizeof(purchases[i].id));
	return purchase_count++;
}

void
Progress_Disconnect(edict_t *ent)
{
	int slot = ent - g_edicts - 1;
	if (slot < 0 || slot >= game.maxclients)
		return;
	profile_t *p = &profiles[slot];
	unsigned int bought = ent->client->deathmatch_round.upgrades_bought;
	if (p->lock && bought)
	{
		int i = PurchaseIndex(p, true);
		if (i >= 0) purchases[i].bought = bought;
	}
	Close(slot);
}

void
Progress_NewRound(void)
{
	/* Only a bonus issued at the previous awards screen follows the player. */
	int kept = 0;
	for (int i = 0; i < purchase_count; ++i)
	{
		if (!purchases[i].next_field) continue;
		purchases[kept] = purchases[i];
		purchases[kept].bought = 0;
		purchases[kept].field = purchases[kept].next_field;
		purchases[kept].next_field = FIELD_NONE;
		kept++;
	}
	purchase_count = kept;
	if (!directory[0])
		return;
	for (int i = 0; i < game.maxclients; i++)
	{
		profile_t *p = &profiles[i];
		if (!p->lock)
			continue;
		/* A client that times out during the next map download never
		 * receives ClientDisconnect. Reacquire on ClientBegin instead. */
		Save(i);
		fclose(p->lock);
		p->lock = NULL;
		memset(p->accounted, 0, sizeof(p->accounted));
	}
	ExpireInactive();
}

void
Progress_Frame(void)
{
	/* Stagger checkpoints across ten seconds of simulation. */
	if (directory[0])
		for (int i = level.framenum % 100; i < game.maxclients; i += 100)
			Save(i);
}

void
Progress_Shutdown(void)
{
	bags_enabled = false;
	for (int i = 0; i < MAX_CLIENTS; i++)
		Close(i);
	directory[0] = 0;
	next_cleanup = 0;
	purchase_count = 0;
}

void
Progress_Init(void)
{
	bags_enabled = false;
	char error[PP_RULE_ERROR], base[MAX_OSPATH + 16];
	const char *dir = gi.cvar("fs_writedir", "", CVAR_NOSET)->string;
	if (!*dir)
		dir = "baseq2";
	const char *name = gi.cvar("sv_ruleset", "standard", 0)->string;
	directory[0] = 0;
	PP_RulesDefault(&pp_rules);
	gi.cvar("sv_dm_profiles", "0", CVAR_NOSET);
	if (gi.cvar_forceset)
		gi.cvar_forceset("sv_dm_profiles", "0");
	if (!deathmatch->value)
		return;
	if (!PP_RulesLoad(&pp_rules, dir, name, error))
	{
		gi.error("Cannot load ruleset '%s': %s", name, error);
		return;
	}
	gi.dprintf("Deathmatch ruleset: %s\n", name);
	if (!gi.cvar_forceset || !pp_rules.persistence || gi.cvar("sv_test_loadout", "0", CVAR_LATCH)->value)
		return;

	const char *path = gi.cvar("sv_progression_path", "", 0)->string;
	if (strlen(*path ? path : dir) >= MAX_OSPATH)
	{
		gi.error("Progression path is too long");
		return;
	}
	if (*path)
		Q_strlcpy(base, path, sizeof(base));
	else
		snprintf(base, sizeof(base), "%s/progression", dir);
	snprintf(directory, sizeof(directory), "%s/%s", base, pp_rules.group);
	if (!PP_MakeDir(base) || !PP_MakeDir(directory))
	{
		gi.error("Cannot create progression group at %s", directory);
		return;
	}
	gi.cvar_forceset("sv_dm_profiles", "1");
	bags_enabled = gi.cvar("sv_blind_bags", "1", CVAR_LATCH)->value != 0;
	ExpireInactive();
	gi.dprintf("Progression group: %s (retention %d days, 0 = forever)\n", directory, pp_rules.retention_days);
}

/* Profiles share cosmetics across modes. Only FFA awards a spawn bonus. */
qboolean
Progress_BagsEnabled(void)
{
	return bags_enabled;
}

static qboolean
BagFieldBonus(void)
{
	return dm_match_mode == MATCH_DEATHMATCH && !DM_IsTeamMatch();
}

qboolean
Progress_BagPlayer(const edict_t *player)
{
	if (!Progress_BagsEnabled() || !player || (player->svflags & SVF_BOT)) return false;
	int slot = player - g_edicts - 1;
	return slot >= 0 && slot < game.maxclients && profiles[slot].lock != NULL;
}

const char *
Progress_BagSkin(const edict_t *player, const char *skin)
{
	/* Reserve the synthetic color names. Never trust client-supplied paint IDs. */
	const char *slash = strpbrk(skin, "/\\");
	if (slash && (!Q_strncasecmp(slash + 1, "bb", 2) || !Q_strncasecmp(slash + 1, "bag", 3)))
		skin = "soldier/green";
	if (DM_IsZombie(player)) skin = "soldier/gray";
	if (!Progress_BagPlayer(player)) return skin;
	const int *e = profiles[player - g_edicts - 1].collection.equipped;
	if (DM_IsZombie(player))
		return e[BAG_ZOMBIE] ? va("soldier/bb000%d_gray", e[BAG_ZOMBIE]) : skin;

	/* Team uniforms and vehicle liveries identify friend and foe. */
	qboolean team = DM_IsTeamMatch() || dm_match_mode == MATCH_CTF;
	int body = team ? 0 : e[BAG_BODY], tank = team ? 0 : e[BAG_TANK];
	if (!(body || e[BAG_WEAPON] || tank)) return skin;
	const char *base = !Q_strncasecmp(skin, "soldier/", 8) && skin[8] ? skin + 8 : "green";
	return va("soldier/bb%d%d%d0_%.20s", body, e[BAG_WEAPON], tank, base);
}

void
Progress_BagSpawn(edict_t *player)
{
	if (!BagFieldBonus() || !Progress_BagPlayer(player) || level.intermissiontime || player->client->pers.spectator)
		return;
	int i = PurchaseIndex(&profiles[player - g_edicts - 1], false);
	if (i < 0) return;
	gclient_t *cl = player->client;
	int field = purchases[i].field;
	switch (field)
	{
		case FIELD_RATIONS:
			player->health = cl->pers.health += 10;
			break;
		case FIELD_VEST:
			cl->pers.inventory[ITEM_INDEX(FindItem("Jacket Armor"))] += 25;
			break;
		case FIELD_CHARGE:
			cl->deathmatch_round.ultimate_charge = Q_min(DM_CHARGE_FULL,
				cl->deathmatch_round.ultimate_charge + DM_CHARGE_FULL / 5);
			break;
		default:
			return;
	}
	purchases[i].field = FIELD_USED;
	gi.cprintf(player, PRINT_HIGH, "Blind Bag bonus: %s\n", Bag_FieldName(field));
}

const char *
Progress_BagSelect(edict_t *player)
{
	if (!Progress_BagPlayer(player)) return "No saved profile";
	profile_t *p = &profiles[player - g_edicts - 1];
	quartermaster_t *shop = &player->client->quartermaster;
	int row = shop->row;
	if (row < 0 || row >= BAG_WALL) return "";
	qboolean reveal = row > BAG_TOTAL;
	if (reveal) row -= BAG_TOTAL;
	collection_t *c = &p->collection;
	collection_t previous = *c;
	int cost = 0, *field = NULL;
	const char *message = "Equipped";
	if (!row)
	{
		if (shop->progress.sprues < BAG_PRICE) return "Need 25 Sprues";
		if (BagFieldBonus())
		{
			int i = PurchaseIndex(p, true);
			if (i < 0) return "Counter full this match";
			field = level.intermissiontime ? &purchases[i].next_field : &purchases[i].field;
		}
		qboolean complete = true;
		for (int k = 0; k < BAG_SLOTS; ++k)
			if (c->owned[k] != BAG_MASK) complete = false;
		if (complete && (!field || *field)) return "Series complete";
		/* A single roll chooses one of four equally likely slots, then its rarity. */
		unsigned roll = (unsigned)randk() % (100 * BAG_SLOTS);
		row = (roll / 100) * BAG_COUNT + Bag_Finish(roll % 100);
		cost = BAG_PRICE;
	}
	int slot = (row - 1) / BAG_COUNT, paint = (row - 1) % BAG_COUNT + 1;
	int bit = 1 << (paint - 1);
	if (!(c->owned[slot] & bit))
	{
		if (!cost)
		{
			if (c->pellets < BAG_CRAFT) return "Need 5 pellets";
			c->pellets -= BAG_CRAFT;
		}
		c->owned[slot] |= bit;
		message = cost ? "New finish" : "Crafted";
		row += BAG_TOTAL;
	}
	else if (cost)
	{
		if (c->pellets < INT_MAX) c->pellets++;
		message = "Duplicate  +1 pellet";
		row += BAG_TOTAL;
	}
	else if (c->equipped[slot] == paint)
	{
		if (reveal)
		{
			shop->row = row;
			return "Equipped";
		}
		c->equipped[slot] = 0;
		message = "Original restored";
	}
	else
		c->equipped[slot] = paint;

	/* Commit payment and reward together before revealing the result. */
	shop->progress.sprues -= cost;
	Collect(p, player->client);
	if (!WriteProfile(p, player->client))
	{
		shop->progress.sprues += cost;
		*c = previous;
		return "Save failed - no charge";
	}
	if (field && !*field)
	{
		int choices[3] = {FIELD_RATIONS};
		int n = 1;
		if (pp_rules.items[RI_JACKET].allowed) choices[n++] = FIELD_VEST;
		if (player->client->loadout.ultimate) choices[n++] = FIELD_CHARGE;
		*field = choices[(unsigned)randk() % n];
	}
	shop->row = row;
	if (previous.equipped[slot] != c->equipped[slot])
	{
		const char *skin = Progress_BagSkin(player, Info_ValueForKey(player->client->pers.userinfo, "skin"));
		char info[MAX_QPATH];
		Com_sprintf(info, sizeof(info), "%s\\%s", player->client->pers.netname, skin);
		gi.configstring(CS_PLAYERSKINS + (player - g_edicts - 1), info);
		if (c->equipped[slot] && (slot == BAG_BODY || slot == BAG_TANK) &&
			(DM_IsTeamMatch() || dm_match_mode == MATCH_CTF))
			return "Saved - team colors on";
	}
	return message;
}

void
Progress_BagLayout(edict_t *player, int seconds)
{
	if (!Progress_BagPlayer(player)) return;
	profile_t *p = &profiles[player - g_edicts - 1];
	int i = PurchaseIndex(p, false);
	int field = i < 0 ? FIELD_NONE : level.intermissiontime ? purchases[i].next_field : purchases[i].field;
	if (!BagFieldBonus()) field = FIELD_COSMETIC;
	quartermaster_t *shop = &player->client->quartermaster;
	const collection_t *c = &p->collection;
	char layout[384], status[BAG_OTHER + 1] = "";
	if (shop->row >= BAG_WALL && shop->row < BAG_DONE) QM_CollectionStatus(player->client, status);
	Com_sprintf(layout, sizeof(layout),
		"quartermaster qmbags %d %d %d %d %d %d %d %d %d %d %d %d %d \"%s\" \"%s\" qmdm ",
		shop->row, shop->progress.sprues, c->pellets, field,
		level.intermissiontime ? Q_max(0, seconds) : player->deadflag ? -1 : -2,
		c->owned[0], c->owned[1], c->owned[2], c->owned[3],
		c->equipped[0], c->equipped[1], c->equipped[2], c->equipped[3], shop->feedback, status);
	gi.WriteByte(svc_layout);
	gi.WriteString(layout);
	gi.unicast(player, true);
}
