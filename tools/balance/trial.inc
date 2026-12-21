/* Offline game module only. Snapshots at the start of play and after shopping. */
#include "header/bot_brain.h"
static int trial_round = 1;
static qboolean trial_started;
static void
TrialSnapshot(const char *phase)
{
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *bot = g_edicts + i;
		if (!bot->inuse || !(bot->svflags & SVF_BOT)) continue;
		char key[32];
		snprintf(key, sizeof(key), "FFA_STYLE_%d", i-1);
		const char *expected = getenv(key);
		if (!expected || strcmp(Brain_Style(bot)->name, expected))
			gi.error("Unexpected personality in slot %d", i-1);
		gclient_t *cl = bot->client;
		deathmatch_round_t *r = &cl->deathmatch_round;
		quartermaster_progress_t *p = &cl->quartermaster.progress;
		dm_loadout_t *k = &cl->loadout;
		int award = 0;
		for (int j = 0; j < DM_METRIC_COUNT; ++j)
			award += r->award_sprues[j];
		gi.dprintf("FFA %s %d %d %s %.2f %d %d %d %d %d %d %d %d %u %d %d %d %d %d %d\n",
			phase, trial_round, i-1, cl->pers.netname, level.intermissiontime ? level.intermissiontime : level.time,
			cl->resp.score, r->stats[DM_FRAGS], r->stats[DM_DEATHS], r->stats[DM_STREAK],
			r->stats[DM_SPRUES_FOUND], r->stats[DM_AMMO], award, p->sprues, k->perks, k->ultimate,
			p->tier[0], p->tier[1], p->tier[2], p->tier[3], p->tier[4]);
	}
}

static void
TrialStart(void)
{
	if (trial_started || !(g_edicts[2].svflags & SVF_BOT) || !g_edicts[2].inuse) return;
	if (!deathmatch->value || dm_match_mode != MATCH_DEATHMATCH || DM_IsTeamMatch() ||
		pp_rules.starting_sprues || pp_rules.earning_percent != 100)
		gi.error("Expected standard FFA economy");
	TrialSnapshot("start");
	trial_started = true;
}

static qboolean
TrialFinish(void)
{
	TrialSnapshot("end");
	trial_started = false;
	return trial_round++ == atoi(getenv("FFA_ROUNDS"));
}
