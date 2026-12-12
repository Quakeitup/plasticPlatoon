/*
 * The roster at play: with bot_fill on, the server keeps the bots.json roster
 * in the game by itself, leaving bot_free_slots open for people and keeping
 * teams even in a team match. Also the console commands for what bots learn
 * and for the roster file.
 */
#include "header/local.h"
#include "header/bot_brain.h"

static cvar_t *bot_fill, *bot_count, *bot_free_slots;
static float next_fill;

static void
Roster_Cvars(void)
{
	if (bot_fill)
		return;
	bot_fill = gi.cvar("bot_fill", "0", CVAR_SERVERINFO);
	bot_count = gi.cvar("bot_count", "-1", CVAR_SERVERINFO);
	bot_free_slots = gi.cvar("bot_free_slots", "1", 0);
}

edict_t *
Roster_FindPlayer(const char *name)
{
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *e = &g_edicts[i];
		if (e->inuse && e->client && !Q_stricmp(e->client->pers.netname, name))
			return e;
	}
	return NULL;
}

static const char *
Roster_Team(const edict_t *ent)
{
	const char *skin = Info_ValueForKey(ent->client->pers.userinfo, "skin");
	const char *color = strchr(skin, '/');
	return color ? color + 1 : "";
}

/* Check the roster again on the next frame, not after the usual pause. */
void
Roster_FillSoon(void)
{
	next_fill = 0;
}

static void
Roster_Fill(void)
{
	int humans = 0, bots = 0, want, room;
	char command[160];
	Roster_Cvars();
	if (bot_fill->value == 0 || !deathmatch->value || level.intermissiontime ||
		level.time < 2 || level.time < next_fill)
		return;
	next_fill = level.time + 0.5f;
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *e = &g_edicts[i];
		if (!e->inuse || !e->client)
			continue;
		if (e->svflags & SVF_BOT)
			bots++;
		else
			humans++;
	}
	room = game.maxclients - (int)bot_free_slots->value - humans;
	want = bot_count->value < 0 ? Brain_RosterCount() : Q_min((int)bot_count->value, Brain_RosterCount());
	want = Q_max(0, Q_min(want, room));
	/* Drop bots that should not be here: not on the roster's first `want`. */
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *e = &g_edicts[i];
		int index;
		if (!e->inuse || !e->client || !(e->svflags & SVF_BOT))
			continue;
		index = Brain_RosterIndex(e->client->pers.netname);
		if (index < 0 || index >= want)
		{
			Com_sprintf(command, sizeof(command), "removebot %d\n", i - 1);
			gi.AddCommandString(command);
			return;
		}
	}
	for (int r = 0; r < want; r++)
	{
		const char *name = Brain_RosterField(r, "name"), *color = Brain_RosterField(r, "color");
		const char *skill = Brain_RosterField(r, "skill");
		if (Roster_FindPlayer(name))
			continue;
		if (DM_IsTeamMatch())
		{
			int green = 0, red = 0;
			for (int i = 1; i <= game.maxclients; i++)
			{
				edict_t *e = &g_edicts[i];
				if (e->inuse && e->client)
				{
					green += !Q_stricmp(Roster_Team(e), "green");
					red += !Q_stricmp(Roster_Team(e), "red");
				}
			}
			color = green <= red ? "green" : "red";
		}
		Com_sprintf(command, sizeof(command), "addbot %s %s %s %s\n", name, color,
			Brain_RosterField(r, "personality"), *skill ? skill : "match");
		gi.AddCommandString(command);
		return;
	}
}

/* A bot's colour changes at once; its personality and skill are read from
   the roster as it plays. */
void
Roster_ApplyColor(const char *name)
{
	edict_t *e = Roster_FindPlayer(name);
	int index = Brain_RosterIndex(name);
	char userinfo[MAX_INFO_STRING], skin[64];
	if (!e || !(e->svflags & SVF_BOT) || index < 0 || DM_IsTeamMatch())
		return;
	Q_strlcpy(userinfo, e->client->pers.userinfo, sizeof(userinfo));
	Com_sprintf(skin, sizeof(skin), "soldier/%s", Brain_RosterField(index, "color"));
	Info_SetValueForKey(userinfo, "skin", skin);
	ClientUserinfoChanged(e, userinfo);
}

static void
Roster_PrintLine(void *context, const char *text)
{
	(void)context;
	gi.dprintf("%s\n", text);
}

/* sv botmemory <name>, sv bot_reload, sv bot_save */
void
Roster_ServerCommand(const char *cmd)
{
	char message[256] = "";
	if (!Q_stricmp(cmd, "botmemory"))
	{
		if (gi.argc() < 3)
			gi.dprintf("Usage: sv botmemory <bot name>\n");
		else
			Brain_Report(gi.argv(2), Roster_PrintLine, NULL);
		return;
	}
	if (!Q_stricmp(cmd, "bot_reload"))
	{
		Brain_LoadPersonalities(true);
		return;
	}
	if (!Q_stricmp(cmd, "bot_save"))
	{
		Brain_SavePersonalities(message, sizeof(message));
		gi.dprintf("%s\n", message);
	}
}

void
Roster_Frame(void)
{
	Roster_Fill();
}
