/* The server menu's game side: votes for everyone, server control for
 * admins, and the bot roster the server keeps filled.
 *
 * Clients send "ppmenu", "callvote" and "vote" commands over the normal
 * connection. Admins log in with admin_password (or rcon_password when that
 * is empty); the player on a listen server's own machine is always admin.
 * Replies go back as stufftext "ppm_*" commands that only the server menu
 * handles, a little per frame so the reliable stream never overflows. */
#include <ctype.h>
#include <stdarg.h>
#include "header/local.h"
#include "header/bot_nav.h"
#include "header/bot_combat.h"
#include "header/bot_brain.h"

#define ADMIN_QUEUE 16384
#define ADMIN_RATE 6000.0f /* bytes per second per client */

static struct
{
	char data[ADMIN_QUEUE];
	int length;
	float credit;
} outq[MAX_CLIENTS];

static qboolean admins[MAX_CLIENTS];
/* The address each client connected from: the userinfo carries it only into ClientConnect. */
static char addresses[MAX_CLIENTS][64];
static int login_failures[MAX_CLIENTS];
static float login_locked[MAX_CLIENTS], next_state[MAX_CLIENTS], vote_cooldown[MAX_CLIENTS];
static cvar_t *admin_password, *vote_allow, *vote_time, *bot_fill, *bot_count, *bot_free_slots, *admin_maps;

typedef struct
{
	qboolean active;
	char kind[16], arg[64], text[96];
	int caller;
	float ends;
	signed char ballot[MAX_CLIENTS];
} vote_t;

static vote_t vote;

void EndDMLevel(void);

static const char *dm_maps[] = {"pp_sandbox2", "pp_tile_tide", "pp_playroom"};

/* ------------------------------------------------------------------------
 * Output
 * ---------------------------------------------------------------------- */

static int
Slot(const edict_t *ent)
{
	return ent ? (int)(ent - g_edicts) - 1 : -1;
}

/* A value safe inside quotes in a stufftext line. */
static const char *
Clean(const char *in, char *out, size_t size)
{
	size_t n = 0;
	for (; *in && n + 1 < size; in++)
	{
		char c = *in;
		if (c == '"')
			c = '\'';
		else if (c == ';' || c == '$' || c == '\\' || (unsigned char)c < ' ')
			c = ' ';
		out[n++] = c;
	}
	out[n] = 0;
	return out;
}

static void
Out(edict_t *ent, const char *fmt, ...)
{
	char line[1024];
	va_list args;
	int slot = Slot(ent), n;
	if (!ent || !ent->client || (ent->svflags & SVF_BOT) || slot < 0 || slot >= MAX_CLIENTS)
		return;
	va_start(args, fmt);
	n = vsnprintf(line, sizeof(line) - 1, fmt, args);
	va_end(args);
	if (n < 0 || n >= (int)sizeof(line) - 1)
		n = (int)strlen(line);
	line[n++] = '\n';
	line[n] = 0;
	if (outq[slot].length + n >= ADMIN_QUEUE)
		return;
	memcpy(outq[slot].data + outq[slot].length, line, n + 1);
	outq[slot].length += n;
}

static void
Toast(edict_t *ent, const char *text)
{
	char clean[256];
	if (ent)
		Out(ent, "ppm_msg \"%s\"", Clean(text, clean, sizeof(clean)));
	else
		gi.dprintf("%s\n", text);
}

static void
Admin_Flush(void)
{
	for (int i = 0; i < game.maxclients && i < MAX_CLIENTS; i++)
	{
		edict_t *ent = &g_edicts[i + 1];
		int sent = 0;
		if (!outq[i].length)
		{
			outq[i].credit = 0;
			continue;
		}
		if (!ent->inuse || !ent->client || (ent->svflags & SVF_BOT))
		{
			outq[i].length = 0;
			continue;
		}
		outq[i].credit = Q_min(1500.0f, outq[i].credit + ADMIN_RATE * g_frametime);
		while (sent < outq[i].length && outq[i].credit > 0)
		{
			/* Whole lines, as many as the credit covers, always at least one. */
			int limit = sent + (int)Q_min(1000.0f, outq[i].credit), end = sent, cut = 0;
			char chunk[1100];
			while (end < outq[i].length)
			{
				if (outq[i].data[end++] != '\n')
					continue;
				if (end > limit && cut)
					break;
				cut = end;
				if (end >= limit)
					break;
			}
			if (!cut || cut - sent >= (int)sizeof(chunk))
			{
				outq[i].length = sent = 0; /* never happens: Out keeps lines short */
				break;
			}
			memcpy(chunk, outq[i].data + sent, cut - sent);
			chunk[cut - sent] = 0;
			gi.WriteByte(svc_stufftext);
			gi.WriteString(chunk);
			gi.unicast(ent, true);
			outq[i].credit -= cut - sent;
			sent = cut;
		}
		if (sent)
		{
			memmove(outq[i].data, outq[i].data + sent, outq[i].length - sent + 1);
			outq[i].length -= sent;
		}
	}
}

/* ------------------------------------------------------------------------
 * Who is who
 * ---------------------------------------------------------------------- */

qboolean
Admin_IsLocal(const edict_t *ent)
{
	int slot = Slot(ent);
	return slot >= 0 && slot < MAX_CLIENTS && strstr(addresses[slot], "loopback") != NULL; /* "[loopback-client1]:1" */
}

static qboolean
Admin_Is(const edict_t *ent)
{
	int slot = Slot(ent);
	return ent && ent->client && slot >= 0 && slot < MAX_CLIENTS && (admins[slot] || Admin_IsLocal(ent));
}

static const char *
Admin_Team(const edict_t *ent)
{
	const char *skin = Info_ValueForKey(ent->client->pers.userinfo, "skin");
	const char *color = strchr(skin, '/');
	return color ? color + 1 : "";
}

static qboolean
Admin_Human(const edict_t *ent)
{
	return ent->inuse && ent->client && !(ent->svflags & SVF_BOT);
}

/* level.time restarts at zero. Keep connected admins but never carry
 * queued menu responses, ballots or level-relative deadlines to a new map. */
void
Admin_LevelReset(void)
{
	memset(&vote, 0, sizeof(vote));
	memset(next_state, 0, sizeof(next_state));
	memset(vote_cooldown, 0, sizeof(vote_cooldown));
	for (int i = 0; i < MAX_CLIENTS; i++)
	{
		login_locked[i] = Q_max(0, login_locked[i] - level.time);
		outq[i].length = 0;
		outq[i].credit = 0;
	}
}

void
Admin_ClientConnect(edict_t *ent, const char *userinfo)
{
	int slot = Slot(ent);
	if (slot < 0 || slot >= MAX_CLIENTS)
		return;
	admins[slot] = false;
	Q_strlcpy(addresses[slot], (ent->svflags & SVF_BOT) ? "" : Info_ValueForKey((char *)userinfo, "ip"),
		sizeof(addresses[slot]));
}

void
Admin_ClientDisconnect(edict_t *ent)
{
	int slot = Slot(ent);
	if (slot < 0 || slot >= MAX_CLIENTS)
		return;
	admins[slot] = false;
	addresses[slot][0] = 0;
	login_failures[slot] = 0;
	login_locked[slot] = 0;
	outq[slot].length = 0;
	vote.ballot[slot] = 0;
	next_state[slot] = vote_cooldown[slot] = 0;
	if (vote.active)
	{
		if (vote.caller == slot)
			vote.caller = -1;
		if (!Q_stricmp(vote.kind, "kick") && atoi(vote.arg) == slot)
		{
			vote.active = false;
			gi.bprintf(PRINT_HIGH, "Vote cancelled. The player left.\n");
		}
	}
}

static void
Admin_Cvars(void)
{
	if (admin_password)
		return;
	admin_password = gi.cvar("admin_password", "", 0);
	gi.cvar("bot_difficulty", "normal", CVAR_SERVERINFO);
	vote_allow = gi.cvar("vote_allow", "1", 0);
	vote_time = gi.cvar("vote_time", "30", 0);
	bot_fill = gi.cvar("bot_fill", "0", CVAR_SERVERINFO);
	bot_count = gi.cvar("bot_count", "-1", CVAR_SERVERINFO);
	bot_free_slots = gi.cvar("bot_free_slots", "1", 0);
	admin_maps = gi.cvar("admin_maps", "", 0);
}

/* ------------------------------------------------------------------------
 * Maps
 * ---------------------------------------------------------------------- */

static qboolean
Admin_MapName(const char *name)
{
	int n = 0;
	for (; *name; name++, n++)
	{
		if (!isalnum((unsigned char)*name) && *name != '_' && *name != '-')
			return false;
	}
	return n > 0 && n < 32;
}

/* The maps this server offers: the deathmatch maps, the rotation and
   admin_maps. Anything else could take a dedicated server down. */
static int
Admin_Maps(char names[][32], int max)
{
	int count = 0;
	const char *lists[2] = {sv_maplist->string, admin_maps->string};
	for (int i = 0; i < ARRLEN(dm_maps) && count < max; i++)
		Q_strlcpy(names[count++], dm_maps[i], 32);
	for (int l = 0; l < 2; l++)
	{
		char copy[1024], *token, *save = NULL;
		Q_strlcpy(copy, lists[l], sizeof(copy));
		for (token = Q_strtok(copy, " ,\n\r", &save); token && count < max; token = Q_strtok(NULL, " ,\n\r", &save))
		{
			int k;
			if (!Admin_MapName(token))
				continue;
			for (k = 0; k < count && Q_stricmp(names[k], token); k++)
				;
			if (k == count)
				Q_strlcpy(names[count++], token, 32);
		}
	}
	return count;
}

static qboolean
Admin_KnownMap(const char *name)
{
	char names[48][32];
	int count = Admin_Maps(names, 48);
	for (int i = 0; i < count; i++)
	{
		if (!Q_stricmp(names[i], name))
			return true;
	}
	return false;
}

static void
Admin_ChangeMap(const char *name)
{
	char command[64];
	Com_sprintf(command, sizeof(command), "gamemap %s\n", name);
	gi.AddCommandString(command);
}

/* ------------------------------------------------------------------------
 * Settings an admin may change
 * ---------------------------------------------------------------------- */

typedef struct
{
	const char *name;
	int type; /* 0 integer, 1 on/off, 2 text, 3 number */
	float min, max;
} admin_setting_t;

static const admin_setting_t settings[] = {
	{"fraglimit", 0, 0, 500},
	{"timelimit", 0, 0, 180},
	{"sv_maprandom", 1, 0, 1},
	{"sv_roundlimit", 0, 0, 999},
	{"sv_hilltime", 0, 0, 999},
	{"sv_zombie_mutations", 0, 0, 2},
	{"sv_zombie_ultimates", 0, 0, 2},
	{"pp_coop_bleedout_seconds", 3, FRAMETIME, 300},
	{"pp_coop_revive_seconds", 3, FRAMETIME, 60},
	{"pp_coop_revive_health_percent", 3, 1, 100},
	{"maxclients", 0, 2, 32},
	{"bot_count", 0, -1, 24},
	{"bot_fill", 1, 0, 1},
	{"bot_free_slots", 0, 0, 8},
	{"bot_chat", 1, 0, 1},
	{"bot_learning", 1, 0, 1},
	{"bot_grudges", 3, 0, 2},
	{"bot_zones", 1, 0, 1},
	{"vote_allow", 1, 0, 1},
	{"vote_time", 0, 10, 120},
	{"hostname", 2, 0, 0},
	{"password", 2, 0, 0},
};

static const struct
{
	const char *name;
	int bit;
	qboolean inverted;
} flags[] = {
	{"weapons_stay", DF_WEAPONS_STAY, false},
	{"instant_items", DF_INSTANT_ITEMS, false},
	{"infinite_ammo", DF_INFINITE_AMMO, false},
	{"falling_damage", DF_NO_FALLING, true},
	{"spawn_farthest", DF_SPAWN_FARTHEST, false},
	{"force_respawn", DF_FORCE_RESPAWN, false},
	{"friendly_fire", DF_NO_FRIENDLY_FIRE, true},
	{"health", DF_NO_HEALTH, true},
	{"armor", DF_NO_ARMOR, true},
	{"same_map", DF_SAME_LEVEL, false},
};

static qboolean Admin_Number(const char *arg, int max);

static qboolean
Admin_Set(const char *name, const char *value, char *message, size_t size)
{
	for (int i = 0; i < MR_COUNT; ++i)
	{
		const pp_mode_rule_t *rule = &pp_mode_rules[i];
		if (rule->mode != dm_match_mode || Q_stricmp(rule->cvar, name)) continue;
		if (strcmp(value, "-1") && (!Admin_Number(value, rule->max) || atoi(value) < rule->min))
		{
			Com_sprintf(message, size, "%s requires %d to %d.", rule->label, rule->min, rule->max);
			return false;
		}
		gi.cvar_set(rule->cvar, value);
		Com_sprintf(message, size, "%s = %d%s%s", rule->label, DM_PendingRule(i), rule->suffix,
			dm_match_mode == MATCH_ZOMBIES || dm_match_mode == MATCH_SURVIVAL ? " next round" : "");
		return true;
	}
	for (int i = 0; i < ARRLEN(settings); i++)
	{
		char text[64];
		float v;
		if (Q_stricmp(settings[i].name, name))
			continue;
		if (settings[i].type == 2)
		{
			char clean[64];
			Clean(value, clean, sizeof(clean));
			gi.cvar_set(settings[i].name, clean);
			Com_sprintf(message, size, "%s set%s.", settings[i].name, !strcmp(name, "password") && !*clean ? " to none" : "");
			return true;
		}
		v = Q_clamp((float)atof(value), settings[i].min, settings[i].max);
		if (settings[i].type != 3)
			v = roundf(v);
		Com_sprintf(text, sizeof(text), "%g", v);
		gi.cvar_set(settings[i].name, text);
		Com_sprintf(message, size, "%s = %s%s", settings[i].name, text,
			!strcmp(name, "maxclients") ? " (takes effect on the next map)" : "");
		return true;
	}
	if (!Q_stricmp(name, "bot_difficulty"))
	{
		static const char *levels[] = {"easy", "normal", "hard", "brutal"};
		for (int i = 0; i < ARRLEN(levels); i++)
		{
			if (!Q_stricmp(value, levels[i]))
			{
				gi.cvar_set("bot_difficulty", levels[i]);
				Com_sprintf(message, size, "Bot difficulty: %s.", levels[i]);
				return true;
			}
		}
		Com_sprintf(message, size, "Difficulty is easy, normal, hard or brutal.");
		return false;
	}
	Com_sprintf(message, size, "\"%s\" cannot be set from the menu.", name);
	return false;
}

static qboolean
Admin_Flag(const char *name, qboolean on, char *message, size_t size)
{
	for (int i = 0; i < ARRLEN(flags); i++)
	{
		int value = (int)dmflags->value;
		char text[16];
		if (Q_stricmp(flags[i].name, name))
			continue;
		if (on != flags[i].inverted)
			value |= flags[i].bit;
		else
			value &= ~flags[i].bit;
		Com_sprintf(text, sizeof(text), "%d", value);
		gi.cvar_set("dmflags", text);
		Com_sprintf(message, size, "%s %s.", flags[i].name, on ? "on" : "off");
		return true;
	}
	Com_sprintf(message, size, "No match rule \"%s\".", name);
	return false;
}

static qboolean
Admin_Mode(const char *mode, char *message, size_t size)
{
	qboolean team = !Q_stricmp(mode, "team") || !Q_stricmp(mode, "tdm");
	if (!team && Q_stricmp(mode, "ffa"))
	{
		Com_sprintf(message, size, "Modes: ffa, team.");
		return false;
	}
	gi.cvar_set("sv_team_deathmatch", team ? "1" : "0");
	if ((team && dm_match_mode == MATCH_ZOMBIES) || (!team && dm_match_mode == MATCH_CTF))
		gi.cvar_set("sv_matchmode", "0");
	Com_sprintf(message, size, "Teams %s. Restarting the map.", team ? "on" : "off");
	Admin_ChangeMap(level.mapname);
	return true;
}

/* ------------------------------------------------------------------------
 * State for the menu
 * ---------------------------------------------------------------------- */

static void
Admin_SendVote(edict_t *ent)
{
	int yes = 0, no = 0, voters = 0, slot = Slot(ent);
	char clean[128];
	if (slot < 0 || slot >= MAX_CLIENTS)
		return;
	for (int i = 1; i <= game.maxclients; i++)
	{
		if (!Admin_Human(&g_edicts[i]))
			continue;
		voters++;
		yes += vote.ballot[i - 1] > 0;
		no += vote.ballot[i - 1] < 0;
	}
	Out(ent, "ppm_vote %d \"%s\" %d %d %d %d %d %d", vote.active, Clean(vote.text, clean, sizeof(clean)), yes, no,
		voters / 2 + 1, vote.active ? (int)ceilf(vote.ends - level.time) : 0,
		vote.ballot[slot],
		vote_allow->value != 0 && (vote_cooldown[slot] <= level.time));
}

static void
Admin_SendState(edict_t *ent, qboolean full)
{
	char a[128], b[128], c[64], d[64];
	char maps[48][32];
	int count, admin = Admin_Is(ent);
	static const char *keys[] = {"hostname", "fraglimit", "timelimit", "maxclients", "bot_difficulty",
		"sv_roundlimit", "sv_hilltime", "sv_zombie_mutations", "sv_zombie_ultimates",
		"bot_count", "bot_fill", "bot_free_slots", "bot_chat", "bot_learning", "bot_grudges", "bot_zones",
		"vote_allow", "vote_time", "coop", "sv_maprandom"};

	Out(ent, "ppm_begin %d", full);
	Out(ent, "ppm_auth %d %d", admin, Admin_IsLocal(ent));
	for (int i = 0; i < ARRLEN(keys); i++)
		Out(ent, "ppm_kv %s \"%s\"", keys[i], Clean(gi.cvar(keys[i], "", 0)->string, a, sizeof(a)));
	if (coop->value)
	{
		Out(ent, "ppm_kv pp_coop_bleedout_seconds \"%g\"", gi.cvar("pp_coop_bleedout_seconds", "25", 0)->value);
		Out(ent, "ppm_kv pp_coop_revive_seconds \"%g\"", gi.cvar("pp_coop_revive_seconds", "2", 0)->value);
		Out(ent, "ppm_kv pp_coop_revive_health_percent \"%g\"", gi.cvar("pp_coop_revive_health_percent", "30", 0)->value);
	}
	else if (deathmatch->value)
	{
		for (int i = 0; i < MR_COUNT; ++i)
			if (pp_mode_rules[i].mode == dm_match_mode)
				Out(ent, "ppm_kv %s \"%d\"", pp_mode_rules[i].cvar, DM_PendingRule(i));
	}
	Out(ent, "ppm_kv mapname \"%s\"", Clean(level.mapname, a, sizeof(a)));
	Out(ent, "ppm_kv maplist \"%s\"", Clean(sv_maplist->string, a, sizeof(a)));
	Out(ent, "ppm_kv mode \"%s\"", DM_IsTeamMatch() ? "team" : "ffa");
	Out(ent, "ppm_kv matchmode \"%d\"", dm_match_mode);
	Out(ent, "ppm_kv password_set \"%d\"", *gi.cvar("password", "", 0)->string != 0);
	Out(ent, "ppm_kv zones \"%d\"", Brain_ZoneCount());
	for (int i = 0; i < ARRLEN(flags); i++)
		Out(ent, "ppm_kv flag_%s \"%d\"", flags[i].name,
			(((int)dmflags->value & flags[i].bit) != 0) != flags[i].inverted);
	count = Admin_Maps(maps, 48);
	Out(ent, "ppm_maps_clear");
	for (int i = 0; i < count; i++)
		Out(ent, "ppm_map %s", maps[i]);
	Out(ent, "ppm_players_clear");
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *e = &g_edicts[i];
		qboolean bot;
		if (!e->inuse || !e->client)
			continue;
		bot = (e->svflags & SVF_BOT) != 0;
		Out(ent, "ppm_player %d %d %d %d \"%s\" \"%s\" \"%s\" \"%s\"", i - 1, e->client->resp.score,
			bot ? 0 : e->client->ping, bot, Clean(e->client->pers.netname, a, sizeof(a)), Clean(Admin_Team(e), c, sizeof(c)),
			bot ? Brain_StyleName(e) : "", bot ? Clean(Info_ValueForKey(e->client->pers.userinfo, "skill"), b, sizeof(b)) : "");
	}
	Out(ent, "ppm_roster_clear");
	for (int r = 0; r < Brain_RosterCount(); r++)
		Out(ent, "ppm_roster %d \"%s\" \"%s\" \"%s\" \"%s\" %d", r,
			Clean(Brain_RosterField(r, "name"), a, sizeof(a)), Clean(Brain_RosterField(r, "color"), b, sizeof(b)),
			Clean(Brain_RosterField(r, "personality"), c, sizeof(c)), Clean(Brain_RosterField(r, "skill"), d, sizeof(d)),
			Roster_FindPlayer(Brain_RosterField(r, "name")) != NULL);
	if (full)
	{
		Out(ent, "ppm_pers_clear");
		for (int p = 0; p < Brain_PersonalityCount(); p++)
		{
			const bot_personality_t *style = Brain_PersonalityAt(p);
			char ranking[256] = "";
			for (int w = 0; w < BOT_RANKED_WEAPONS; w++)
			{
				Q_strlcat(ranking, w ? " " : "", sizeof(ranking));
				Q_strlcat(ranking, Brain_WeaponId(style->ranking[w]), sizeof(ranking));
			}
			Out(ent, "ppm_pers \"%s\" \"%s\" \"%s\"", style->name, Clean(style->description, a, sizeof(a)), ranking);
		}
		for (int w = 0; w < BOT_RANKED_WEAPONS; w++)
		{
			int model = Brain_WeaponFromId(Brain_WeaponId(Brain_PersonalityAt(0)->ranking[w]));
			Out(ent, "ppm_weapon %s \"%s\"", Brain_WeaponId(model), Clean(Brain_WeaponName(model), a, sizeof(a)));
		}
	}
	Admin_SendVote(ent);
	Out(ent, "ppm_end");
}

static void
Admin_SendTraits(edict_t *ent, const char *name)
{
	const bot_personality_t *style = Brain_FindPersonality(name);
	char value[160], clean[160], ranking[256] = "";
	if (!style)
		return;
	for (int w = 0; w < BOT_RANKED_WEAPONS; w++)
	{
		Q_strlcat(ranking, w ? " " : "", sizeof(ranking));
		Q_strlcat(ranking, Brain_WeaponId(style->ranking[w]), sizeof(ranking));
	}
	Out(ent, "ppm_pers \"%s\" \"%s\" \"%s\"", style->name, Clean(style->description, clean, sizeof(clean)), ranking);
	Out(ent, "ppm_traits_clear \"%s\"", style->name);
	for (int t = 0; t < Brain_TraitCount(); t++)
	{
		const char *key = Brain_TraitInfo(t, style, value, sizeof(value));
		Out(ent, "ppm_trait \"%s\" %s \"%s\"", style->name, key, Clean(value, clean, sizeof(clean)));
	}
	Out(ent, "ppm_traits_end \"%s\"", style->name);
}

static void
Admin_TextLine(void *context, const char *text)
{
	char clean[256];
	if (context)
		Out((edict_t *)context, "ppm_text \"%s\"", Clean(text, clean, sizeof(clean)));
	else
		gi.dprintf("%s\n", text);
}

static void
Admin_RefreshAll(void)
{
	for (int i = 1; i <= game.maxclients; i++)
	{
		if (Admin_Human(&g_edicts[i]) && next_state[i - 1] > 0)
			Admin_SendVote(&g_edicts[i]);
	}
}

/* ------------------------------------------------------------------------
 * Votes
 * ---------------------------------------------------------------------- */

static void Admin_Apply(edict_t *ent, const char *kind, const char *arg, char *message, size_t size);

static void
Vote_End(qboolean passed)
{
	char message[160];
	gi.bprintf(PRINT_HIGH, "Vote %s: %s.\n", passed ? "passed" : "failed", vote.text);
	if (!passed && vote.caller >= 0 && vote.caller < MAX_CLIENTS)
		vote_cooldown[vote.caller] = level.time + 30;
	vote.active = false;
	if (passed)
	{
		Admin_Apply(NULL, vote.kind, vote.arg, message, sizeof(message));
		gi.dprintf("vote: %s\n", message);
	}
	Admin_RefreshAll();
}

static void
Vote_Check(void)
{
	int yes = 0, no = 0, voters = 0, needed;
	if (!vote.active)
		return;
	for (int i = 1; i <= game.maxclients; i++)
	{
		if (!Admin_Human(&g_edicts[i]))
			continue;
		voters++;
		yes += vote.ballot[i - 1] > 0;
		no += vote.ballot[i - 1] < 0;
	}
	needed = voters / 2 + 1;
	if (!Q_stricmp(vote.kind, "kick") && Admin_Is(&g_edicts[atoi(vote.arg) + 1]))
		Vote_End(false);
	else if (yes >= needed)
		Vote_End(true);
	else if (no > voters - needed || level.time >= vote.ends || !voters)
		Vote_End(false);
}

static qboolean
Admin_Number(const char *arg, int max)
{
	return *arg && strlen(arg) <= 9 && !arg[strspn(arg, "0123456789")] && atoi(arg) <= max;
}

static qboolean
Vote_Describe(edict_t *ent, const char *kind, const char *arg, char *text, size_t size)
{
	if (!Q_stricmp(kind, "map"))
	{
		if (!Admin_KnownMap(arg))
			return false;
		Com_sprintf(text, size, "change the map to %s", arg);
	}
	else if (!Q_stricmp(kind, "nextmap"))
		Com_sprintf(text, size, "go to the next map");
	else if (!Q_stricmp(kind, "restart"))
		Com_sprintf(text, size, "restart this map");
	else if (!Q_stricmp(kind, "fraglimit") || !Q_stricmp(kind, "timelimit"))
	{
		qboolean frags = !Q_stricmp(kind, "fraglimit");
		if (!Admin_Number(arg, frags ? 500 : 180))
			return false;
		Com_sprintf(text, size, "set the %s limit to %d%s", frags ? "score" : "time", atoi(arg),
			frags ? "" : " minutes");
	}
	else if (!Q_stricmp(kind, "bots"))
	{
		if (!Admin_Number(arg, 24))
			return false;
		Com_sprintf(text, size, "play with %d bots", atoi(arg));
	}
	else if (!Q_stricmp(kind, "difficulty"))
	{
		if (Q_stricmp(arg, "easy") && Q_stricmp(arg, "normal") && Q_stricmp(arg, "hard") && Q_stricmp(arg, "brutal"))
			return false;
		Com_sprintf(text, size, "make the bots %s", arg);
	}
	else if (!Q_stricmp(kind, "mode"))
	{
		if (Q_stricmp(arg, "ffa") && Q_stricmp(arg, "team"))
			return false;
		Com_sprintf(text, size, "turn teams %s", !Q_stricmp(arg, "team") ? "on" : "off");
	}
	else if (!Q_stricmp(kind, "kick"))
	{
		if (!Admin_Number(arg, game.maxclients - 1))
			return false;
		edict_t *target = &g_edicts[atoi(arg) + 1];
		if (!target->inuse || !target->client || target == ent || (Admin_Human(target) && Admin_Is(target)))
			return false;
		Com_sprintf(text, size, "kick %s", target->client->pers.netname);
	}
	else
		return false;
	return true;
}

static void
Vote_Call(edict_t *ent)
{
	const char *kind = gi.argv(1), *arg = gi.argv(2);
	int slot = Slot(ent), voters = 0;
	char text[96];
	if (vote_allow->value == 0)
	{
		Toast(ent, "Voting is off on this server.");
		return;
	}
	if (vote.active)
	{
		Toast(ent, "A vote is already running.");
		return;
	}
	if (level.time < vote_cooldown[slot])
	{
		Toast(ent, va("You can call another vote in %.0f seconds.", vote_cooldown[slot] - level.time));
		return;
	}
	if (!Vote_Describe(ent, kind, arg, text, sizeof(text)))
	{
		Toast(ent, "Votes: map <name>, nextmap, restart, fraglimit <n>, timelimit <n>, bots <n>, "
			"difficulty <level>, mode <ffa|team>, kick <slot>.");
		return;
	}
	memset(&vote, 0, sizeof(vote));
	vote.active = true;
	Q_strlcpy(vote.kind, kind, sizeof(vote.kind));
	Q_strlcpy(vote.arg, arg, sizeof(vote.arg));
	Q_strlcpy(vote.text, text, sizeof(vote.text));
	vote.caller = slot;
	vote.ends = level.time + Q_clamp(vote_time->value, 10, 120);
	vote.ballot[slot] = 1;
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *e = &g_edicts[i];
		if (!Admin_Human(e))
			continue;
		voters++;
		if (e != ent)
			gi.centerprintf(e, "%s wants to %s.\nVote in the server menu,\nor: vote yes / vote no", ent->client->pers.netname, text);
	}
	gi.bprintf(PRINT_HIGH, "%s called a vote: %s. Vote with \"vote yes\" or \"vote no\" (%d voter%s).\n",
		ent->client->pers.netname, text, voters, voters == 1 ? "" : "s");
	Vote_Check();
	Admin_RefreshAll();
}

static void
Vote_Cast(edict_t *ent)
{
	const char *choice = gi.argv(1);
	int slot = Slot(ent);
	if (!vote.active)
	{
		Toast(ent, "No vote is running.");
		return;
	}
	if (!Q_stricmp(choice, "yes") || !strcmp(choice, "1"))
		vote.ballot[slot] = 1;
	else if (!Q_stricmp(choice, "no") || !strcmp(choice, "0"))
		vote.ballot[slot] = -1;
	else
	{
		Toast(ent, "vote yes or vote no");
		return;
	}
	gi.bprintf(PRINT_HIGH, "%s voted %s.\n", ent->client->pers.netname, vote.ballot[slot] > 0 ? "yes" : "no");
	Vote_Check();
	Admin_RefreshAll();
}

/* ------------------------------------------------------------------------
 * Actions
 * ---------------------------------------------------------------------- */

static void
Admin_Apply(edict_t *ent, const char *kind, const char *arg, char *message, size_t size)
{
	if (!Q_stricmp(kind, "map"))
	{
		Com_sprintf(message, size, "Changing the map to %s.", arg);
		Admin_ChangeMap(arg);
	}
	else if (!Q_stricmp(kind, "nextmap"))
	{
		Com_sprintf(message, size, "Ending the round.");
		if (deathmatch->value && !level.intermissiontime)
			EndDMLevel();
	}
	else if (!Q_stricmp(kind, "restart"))
	{
		Com_sprintf(message, size, "Restarting %s.", level.mapname);
		Admin_ChangeMap(level.mapname);
	}
	else if (!Q_stricmp(kind, "fraglimit") || !Q_stricmp(kind, "timelimit"))
		Admin_Set(kind, arg, message, size);
	else if (!Q_stricmp(kind, "bots"))
	{
		Admin_Set("bot_count", arg, message, size);
		if (bot_fill->value == 0)
			gi.cvar_set("bot_fill", "1");
	}
	else if (!Q_stricmp(kind, "difficulty"))
		Admin_Set("bot_difficulty", arg, message, size);
	else if (!Q_stricmp(kind, "mode"))
		Admin_Mode(arg, message, size);
	else if (!Q_stricmp(kind, "kick"))
	{
		char command[32];
		Com_sprintf(command, sizeof(command), "kick %d\n", atoi(arg));
		gi.AddCommandString(command);
		Com_sprintf(message, size, "Kicked.");
	}
	(void)ent;
}

static qboolean
Admin_Login(edict_t *ent, const char *password)
{
	int slot = Slot(ent);
	const char *wanted = *admin_password->string ? admin_password->string : gi.cvar("rcon_password", "", 0)->string;
	if (Admin_Is(ent))
		return true;
	if (level.time < login_locked[slot])
	{
		Toast(ent, "Too many wrong passwords. Wait a little.");
		return false;
	}
	if (!*wanted)
	{
		Toast(ent, "This server has no admin_password or rcon_password set.");
		return false;
	}
	if (strcmp(password, wanted))
	{
		gi.dprintf("admin: wrong password from %s (%s)\n", ent->client->pers.netname,
			addresses[slot]);
		if (++login_failures[slot] >= 3)
		{
			login_failures[slot] = 0;
			login_locked[slot] = level.time + 30;
		}
		Toast(ent, "Wrong password.");
		return false;
	}
	admins[slot] = true;
	login_failures[slot] = 0;
	gi.dprintf("admin: %s logged in\n", ent->client->pers.netname);
	Toast(ent, "Logged in as server admin.");
	return true;
}

static edict_t *
Admin_SlotArg(const char *arg)
{
	if (!Admin_Number(arg, game.maxclients - 1))
		return NULL;
	int slot = atoi(arg);
	return g_edicts[slot + 1].inuse && g_edicts[slot + 1].client ? &g_edicts[slot + 1] : NULL;
}

static qboolean
Admin_SaveConfig(char *message, size_t size)
{
	char path[MAX_OSPATH];
	cvar_t *dir = gi.cvar("fs_writedir", "", CVAR_NOSET);
	static const char *keys[] = {"fraglimit", "timelimit", "dmflags", "bot_difficulty", "bot_count", "bot_fill",
		"sv_roundlimit", "sv_hilltime", "sv_zombie_mutations", "sv_zombie_ultimates",
		"bot_free_slots", "bot_chat", "bot_learning", "bot_grudges", "bot_zones", "vote_allow", "vote_time",
		"pp_coop_bleedout_seconds", "pp_coop_revive_seconds", "pp_coop_revive_health_percent",
		"sv_team_deathmatch", "sv_matchmode", "sv_maplist", "sv_maprandom"};
	FILE *f;
	Com_sprintf(path, sizeof(path), "%s%sadmin.cfg", dir->string, *dir->string ? "/" : "");
	f = fopen(path, "w");
	if (!f)
	{
		Com_sprintf(message, size, "Cannot write %s.", path);
		return false;
	}
	fprintf(f, "// Written by the server menu. Run it from server.cfg with: exec admin.cfg\n");
	for (int i = 0; i < ARRLEN(keys); i++)
	{
		char clean[256];
		fprintf(f, "set %s \"%s\"\n", keys[i], Clean(gi.cvar(keys[i], "", 0)->string, clean, sizeof(clean)));
	}
	for (int i = 0; i < MR_COUNT; ++i)
	{
		const pp_mode_rule_t *rule = &pp_mode_rules[i];
		float value = gi.cvar(rule->cvar, "-1", 0)->value;
		if (value >= rule->min && value <= rule->max)
			fprintf(f, "set %s %d\n", rule->cvar, (int)value);
	}
	fclose(f);
	Com_sprintf(message, size, "Saved the settings to %s.", path);
	return true;
}

static void
Admin_Do(edict_t *ent)
{
	const char *action = gi.argv(2), *a1 = gi.argv(3), *a2 = gi.argv(4), *a3 = gi.argv(5);
	char message[256] = "";
	qboolean full = false;

	if (!Admin_Is(ent))
	{
		Toast(ent, "Log in as admin first.");
		return;
	}
	gi.dprintf("admin: %s: %s\n", ent->client->pers.netname, action);
	if (!Q_stricmp(action, "map") || !Q_stricmp(action, "nextmap") || !Q_stricmp(action, "restart"))
	{
		if (!Q_stricmp(action, "map") && !Admin_KnownMap(a1))
			Com_sprintf(message, sizeof(message), "%s is not one of this server's maps.", a1);
		else
			Admin_Apply(ent, action, a1, message, sizeof(message));
	}
	else if (!Q_stricmp(action, "rotation_add") || !Q_stricmp(action, "rotation_remove") ||
		!Q_stricmp(action, "rotation_move"))
	{
		char names[32][32], list[1024] = "", copy[1024], *token, *save = NULL;
		int count = 0, at = -1, dir = atoi(a2);
		Q_strlcpy(copy, sv_maplist->string, sizeof(copy));
		for (token = Q_strtok(copy, " ,\n\r", &save); token && count < 32; token = Q_strtok(NULL, " ,\n\r", &save))
		{
			if (!Q_stricmp(token, a1))
				at = count;
			Q_strlcpy(names[count++], token, 32);
		}
		if (action[9] == 'a' && at < 0 && Admin_KnownMap(a1) && count < 32)
			Q_strlcpy(names[count++], a1, 32);
		else if (action[9] == 'r' && at >= 0)
		{
			memmove(names[at], names[at + 1], (count - at - 1) * 32);
			count--;
		}
		else if (action[9] == 'm' && at >= 0 && at + dir >= 0 && at + dir < count && dir)
		{
			char swap[32];
			Q_strlcpy(swap, names[at], 32);
			Q_strlcpy(names[at], names[at + dir], 32);
			Q_strlcpy(names[at + dir], swap, 32);
		}
		for (int i = 0; i < count; i++)
		{
			Q_strlcat(list, i ? " " : "", sizeof(list));
			Q_strlcat(list, names[i], sizeof(list));
		}
		gi.cvar_set("sv_maplist", list);
		Com_sprintf(message, sizeof(message), "Rotation: %s", *list ? list : "(none: the map repeats)");
	}
	else if (!Q_stricmp(action, "set"))
		Admin_Set(a1, a2, message, sizeof(message));
	else if (!Q_stricmp(action, "reset_mode"))
	{
		for (int i = 0; i < MR_COUNT; ++i)
			if (pp_mode_rules[i].mode == dm_match_mode)
				gi.cvar_set(pp_mode_rules[i].cvar, "-1");
		Com_sprintf(message, sizeof(message), "Restored %s rules%s.", PP_MatchName(dm_match_mode),
			dm_match_mode == MATCH_ZOMBIES || dm_match_mode == MATCH_SURVIVAL ? " for next round" : "");
	}
	else if (!Q_stricmp(action, "flag"))
		Admin_Flag(a1, atoi(a2) != 0, message, sizeof(message));
	else if (!Q_stricmp(action, "mode"))
		Admin_Mode(a1, message, sizeof(message));
	else if (!Q_stricmp(action, "matchmode") && Admin_Number(a1, MATCH_COUNT - 1))
	{
		int mode = atoi(a1);
		if ((mode == MATCH_CTF && !DM_IsTeamMatch()) || (mode == MATCH_ZOMBIES && DM_IsTeamMatch()))
			Com_sprintf(message, sizeof(message), "Change Teams first.");
		else
		{
			gi.cvar_set("sv_matchmode", a1);
			Com_sprintf(message, sizeof(message), "%s. Restarting the map.", PP_MatchName(mode));
			Admin_ChangeMap(level.mapname);
		}
	}
	else if (!Q_stricmp(action, "kick") || !Q_stricmp(action, "ban"))
	{
		edict_t *target = Admin_SlotArg(a1);
		char command[96];
		if (!target)
			Com_sprintf(message, sizeof(message), "No such player.");
		else if (target == ent)
			Com_sprintf(message, sizeof(message), "That is you.");
		else
		{
			if (action[0] == 'b' && !(target->svflags & SVF_BOT))
			{
				/* "[1.2.3.4]:27910" or "1.2.3.4:27910"; sv addip takes IPv4 only */
				char ip[64], *end;
				const char *address = addresses[Slot(target)];
				Q_strlcpy(ip, address + (*address == '['), sizeof(ip));
				if ((end = strchr(ip, ']')) != NULL || (end = strchr(ip, ':')) != NULL)
					*end = 0;
				if (*ip && !strchr(ip, ':') && !strstr(ip, "loopback"))
				{
					Com_sprintf(command, sizeof(command), "sv addip %s\n", ip);
					gi.AddCommandString(command);
				}
			}
			Com_sprintf(message, sizeof(message), "%s %s.", action[0] == 'b' ? "Banned" : "Kicked", target->client->pers.netname);
			Com_sprintf(command, sizeof(command), "kick %d\n", Slot(target));
			gi.AddCommandString(command);
		}
	}
	else if (!Q_stricmp(action, "team"))
	{
		edict_t *target = Admin_SlotArg(a1);
		pp_team_t team = PP_TeamFromColor(a2);
		if (!DM_IsTeamMatch() || !target || team == PP_TEAM_AUTO)
			Com_sprintf(message, sizeof(message), "team <slot> green|red");
		else
		{
			/* Change the server's assignment, including for guests and bots. */
			gi.AddCommandString(va("forceteam %d %s\n", Slot(target), PP_TeamColor(team)));
			Com_sprintf(message, sizeof(message), "Moving %s to %s.", target->client->pers.netname, a2);
		}
	}
	else if (!Q_stricmp(action, "addbot"))
	{
		/* addbot <name> <personality> <skill> <color> */
		char name[16];
		if (*a1)
			Q_strlcpy(name, a1, sizeof(name));
		else
		{
			int n = Brain_RosterCount() + 1;
			do
				Com_sprintf(name, sizeof(name), "Pvt.Plastic%d", n++);
			while (Brain_RosterIndex(name) >= 0 || Roster_FindPlayer(name));
		}
		if (Brain_RosterSet(name, "add", "", message, sizeof(message)) &&
			(!*a2 || Brain_RosterSet(name, "personality", a2, message, sizeof(message))) &&
			(!*a3 || Brain_RosterSet(name, "skill", !Q_stricmp(a3, "match") ? "" : a3, message, sizeof(message))) &&
			(!*gi.argv(6) || Brain_RosterSet(name, "color", gi.argv(6), message, sizeof(message))))
		{
			int index = Brain_RosterIndex(name);
			if (bot_fill->value == 0)
				gi.cvar_set("bot_fill", "1");
			if (bot_count->value >= 0 && bot_count->value <= index)
				gi.cvar_set("bot_count", va("%d", index + 1));
			Roster_FillSoon();
			Com_sprintf(message, sizeof(message), "%s joins the roster and the match.", name);
		}
	}
	else if (!Q_stricmp(action, "removebot"))
	{
		/* Leaves the match: the bot goes to the end of the roster, one fewer plays. */
		edict_t *target = Admin_SlotArg(a1);
		if (!target || !(target->svflags & SVF_BOT))
			Com_sprintf(message, sizeof(message), "That is not a bot.");
		else
		{
			char name[16];
			int present = 0;
			Q_strlcpy(name, target->client->pers.netname, sizeof(name));
			for (int i = 1; i <= game.maxclients; i++)
				present += g_edicts[i].inuse && (g_edicts[i].svflags & SVF_BOT);
			if (Brain_RosterIndex(name) >= 0)
				while (Brain_RosterMove(name, 1))
					;
			if (bot_fill->value != 0)
				gi.cvar_set("bot_count", va("%d", Q_max(0, present - 1)));
			gi.AddCommandString(va("removebot %d\n", Slot(target)));
			Com_sprintf(message, sizeof(message), "%s leaves the match.", name);
		}
	}
	else if (!Q_stricmp(action, "removebots"))
	{
		gi.cvar_set("bot_count", "0");
		gi.AddCommandString("removebot all\n");
		Com_sprintf(message, sizeof(message), "All bots removed.");
	}
	else if (!Q_stricmp(action, "botset"))
	{
		if (Brain_RosterSet(a1, a2, !Q_stricmp(a3, "match") ? "" : a3, message, sizeof(message)) && !Q_stricmp(a2, "color"))
			Roster_ApplyColor(a1);
	}
	else if (!Q_stricmp(action, "roster_remove"))
	{
		edict_t *bot = Roster_FindPlayer(a1);
		if (Brain_RosterRemove(a1))
		{
			if (bot && (bot->svflags & SVF_BOT))
				gi.AddCommandString(va("removebot %d\n", Slot(bot)));
			Com_sprintf(message, sizeof(message), "%s is off the roster.", a1);
		}
	}
	else if (!Q_stricmp(action, "roster_move"))
	{
		if (Brain_RosterMove(a1, atoi(a2) < 0 ? -1 : 1))
			Com_sprintf(message, sizeof(message), "Roster order changed.");
	}
	else if (!Q_stricmp(action, "trait"))
		Brain_SetTrait(a1, a2, a3, message, sizeof(message));
	else if (!Q_stricmp(action, "rank"))
		Brain_MoveRank(a1, a2, atoi(a3) < 0 ? -1 : 1, message, sizeof(message));
	else if (!Q_stricmp(action, "pers_reset"))
		Brain_ResetPersonality(a1, message, sizeof(message));
	else if (!Q_stricmp(action, "pers_save"))
		Brain_SavePersonalities(message, sizeof(message));
	else if (!Q_stricmp(action, "pers_reload"))
	{
		Brain_LoadPersonalities(true);
		Com_sprintf(message, sizeof(message), "Reloaded %d personalities and %d roster bots.", Brain_PersonalityCount(),
			Brain_RosterCount());
		full = true;
	}
	else if (!Q_stricmp(action, "memory"))
	{
		Out(ent, "ppm_text_clear \"%s\"", a1);
		Brain_Report(a1, Admin_TextLine, ent, true);
		Out(ent, "ppm_text_end");
	}
	else if (!Q_stricmp(action, "forget"))
	{
		Brain_Forget(!Q_stricmp(a1, "all") ? "" : a1);
		Com_sprintf(message, sizeof(message), "%s forgot what %s learned.", !Q_stricmp(a1, "all") ? "Every bot" : a1,
			!Q_stricmp(a1, "all") ? "they" : "it");
	}
	else if (!Q_stricmp(action, "savecfg"))
		Admin_SaveConfig(message, sizeof(message));
	else if (!Q_stricmp(action, "say"))
	{
		const char *rest = strstr(gi.args(), "say ");
		char clean[200];
		if (rest && rest[4])
			gi.bprintf(PRINT_CHAT, "[server] %s\n", Clean(rest + 4, clean, sizeof(clean)));
	}
	else if (!Q_stricmp(action, "exec"))
	{
		const char *rest = strstr(gi.args(), "exec ");
		if (rest && rest[5])
		{
			gi.AddCommandString(va("%s\n", rest + 5));
			Com_sprintf(message, sizeof(message), "Ran: %s", rest + 5);
		}
	}
	else
		Com_sprintf(message, sizeof(message), "Unknown admin action \"%s\".", action);
	if (*message)
		Toast(ent, message);
	if (Q_stricmp(action, "memory"))
		Admin_SendState(ent, full || !Q_stricmp(action, "pers_reset") || !Q_stricmp(action, "rank"));
	if (!Q_stricmp(action, "trait") || !Q_stricmp(action, "pers_reset") || !Q_stricmp(action, "rank"))
		Admin_SendTraits(ent, a1);
}

/* ------------------------------------------------------------------------
 * Entry points
 * ---------------------------------------------------------------------- */

qboolean
Admin_ClientCommand(edict_t *ent, const char *cmd)
{
	int slot = Slot(ent);
	Admin_Cvars();
	if (slot < 0 || slot >= MAX_CLIENTS || (ent->svflags & SVF_BOT))
		return false;
	if (!Q_stricmp(cmd, "callvote"))
	{
		Vote_Call(ent);
		return true;
	}
	if (!Q_stricmp(cmd, "vote"))
	{
		Vote_Cast(ent);
		return true;
	}
	if (Q_stricmp(cmd, "ppmenu"))
		return false;
	cmd = gi.argv(1);
	if (!Q_stricmp(cmd, "hello") || !Q_stricmp(cmd, "state"))
	{
		/* At most one full state a second per client. */
		if (level.time < next_state[slot])
			return true;
		next_state[slot] = level.time + 1;
		Admin_SendState(ent, !Q_stricmp(cmd, "hello"));
	}
	else if (!Q_stricmp(cmd, "login"))
	{
		Admin_Login(ent, gi.argv(2));
		Admin_SendState(ent, true);
	}
	else if (!Q_stricmp(cmd, "logout"))
	{
		admins[slot] = false;
		Admin_SendState(ent, false);
	}
	else if (!Q_stricmp(cmd, "traits"))
		Admin_SendTraits(ent, gi.argv(2));
	else if (!Q_stricmp(cmd, "do"))
		Admin_Do(ent);
	return true;
}


void
Admin_Frame(void)
{
	Admin_Cvars();
	if (vote.active)
		Vote_Check();
	Admin_Flush();
}
