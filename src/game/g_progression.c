/* Deathmatch progress is independent of edict slots and campaign saves.
 * Each player has one writer per group. Keep the lock on a separate inode
 * so replacing the JSON file never releases it. */
#include "header/local.h"
#include "../common/header/pp_json.h"
#include "../common/header/pp_localfile.h"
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
	int perks, ultimates, selected, ultimate, tier;
	int totals[DM_METRIC_COUNT];
	double seen = JSON_GetNumber(JSON_GetMember(obj, "last_seen"), -1);
	qboolean valid = JSON_GetNumber(JSON_GetMember(obj, "version"), 0) == 1 &&
		seen > 0 && Number(obj, "sprues", INT_MAX, &wallet.sprues) &&
		Number(obj, "owned_perks", (1 << PERK_COUNT) - 1, &perks) &&
		Number(obj, "owned_ultimates", (1 << ULT_COUNT) - 1, &ultimates) &&
		Number(obj, "preferred_perks", (1 << PERK_COUNT) - 1, &selected) &&
		Number(obj, "preferred_ultimate", ULT_COUNT - 1, &ultimate) &&
		ReadZombieLoadout(obj, &kit);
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
		int i = 0;
		while (i < purchase_count && strcmp(purchases[i].id, p->id))
			i++;
		if (i < MAX_CLIENTS)
		{
			Q_strlcpy(purchases[i].id, p->id, sizeof(purchases[i].id));
			purchases[i].bought = bought;
			purchase_count = Q_max(purchase_count, i + 1);
		}
	}
	Close(slot);
}

void
Progress_NewRound(void)
{
	purchase_count = 0;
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
	for (int i = 0; i < MAX_CLIENTS; i++)
		Close(i);
	directory[0] = 0;
	next_cleanup = 0;
	purchase_count = 0;
}

void
Progress_Init(void)
{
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
	ExpireInactive();
	gi.dprintf("Progression group: %s (retention %d days, 0 = forever)\n", directory, pp_rules.retention_days);
}
