/* Plastic Platoon campaign loadouts. GPL version 2 or later. */
#include "../header/local.h"

/* Resolve the slot floor on entry as well as on successful extraction.
 * Joining the squad partway through a mission never awards extra purchases. */
static int
Campaign_Slots(const char *map)
{
	if (!Q_stricmp(map, "pp_swing_extraction")) return 3;
	if (!Q_stricmp(map, "pp_sandbox_assault")) return 2;
	return 1;
}

void
Campaign_InitClient(gclient_t *client)
{
	campaign_progress_t *kit = &client->campaign;
	if (!kit->slots)
	{
		kit->rank[CP_MEDIC] = kit->rank[CP_CRACKSHOT] = 1;
		kit->equipped[0] = CP_MEDIC;
		kit->ultimate = ULT_HARD_SHELL;
	}
	int slots = Campaign_Slots(level.mapname);
	kit->slots = Q_max(kit->slots, slots);
}

void
Campaign_Complete(gclient_t *client)
{
	Campaign_InitClient(client);
	if (level.changemap)
	{
		const char *map = level.changemap;
		int slots = Campaign_Slots(map + (*map == '*'));
		client->campaign.slots = Q_max(client->campaign.slots, slots);
	}
}

void
Campaign_ResetEffects(gclient_t *client)
{
	client->campaign_ultimate_end = 0;
	client->campaign_radio = 0;
	client->radio_attack_held = false;
	client->ps.pmove.pm_flags &= ~PMF_GRAPPLING;
	client->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
	client->ps.stats[STAT_CAMPAIGN_THERMAL] = 0;
}

static qboolean
Campaign_Playing(const edict_t *player)
{
	return player && player->client && QM_Campaign() && !level.intermissiontime &&
		Coop_IsStanding(player) && player->client->base.mode == BASE_IDLE &&
		!player->client->chase_target;
}

int
Campaign_Rank(const edict_t *player, int perk)
{
	if (perk <= CP_NONE || perk >= CP_COUNT || !Campaign_Playing(player))
		return 0;
	const campaign_progress_t *kit = &player->client->campaign;
	for (int i = 0; i < kit->slots; i++)
		if (kit->equipped[i] == perk)
			return kit->rank[perk];
	return 0;
}

/* The whole squad earns charge for a fight. A personal kill earns a
 * little more. No waiting in a cleared room to fill the meter. */
static void
Campaign_Charge(edict_t *player, int amount)
{
	if (!Campaign_Playing(player)) return;
	gclient_t *client = player->client;
	campaign_progress_t *kit = &client->campaign;
	if (!kit->ultimate || kit->charge == 100 || client->campaign_ultimate_end > level.framenum)
		return;
	kit->charge = Q_min(100, kit->charge + amount);
	if (kit->charge == 100)
		G_PlayerSound(player, DM_ULT_READY_SOUND);
}

void
Campaign_Kill(edict_t *attacker)
{
	if (!Campaign_Playing(attacker)) return;
	int armor = Campaign_Rank(attacker, CP_SALVAGE);
	if (armor)
		QM_AddArmor(attacker, armor);
	for (int i = 1; i <= game.maxclients; i++)
		Campaign_Charge(&g_edicts[i], attacker == &g_edicts[i] ? 5 : 3);
}

void
Campaign_Objective(void)
{
	if (!QM_Campaign()) return;
	for (int i = 1; i <= game.maxclients; i++)
		Campaign_Charge(&g_edicts[i], 20);
}

qboolean
Campaign_Active(const edict_t *player, int ultimate)
{
	return Campaign_Playing(player) && player->client->campaign.ultimate == ultimate &&
		player->client->campaign_ultimate_end > level.framenum;
}

void
Campaign_UseUltimate(edict_t *player)
{
	gclient_t *client = player->client;
	campaign_progress_t *kit = &client->campaign;
	if (!Campaign_Playing(player) || client->tank || client->jeep || client->campaign_radio ||
		PP_HelicopterForPilot(player) || !kit->ultimate || kit->charge != 100 ||
		client->campaign_ultimate_end > level.framenum)
		return;
	kit->charge = 0;
	client->campaign_ultimate_end = level.framenum + CP_ULT_SECONDS * 10;
	gi.centerprintf(player, "%s active", QM_UltimateName(kit->ultimate, false));
}

void
Campaign_Frame(edict_t *player)
{
	gclient_t *client = player->client;
	int remaining = client->campaign_ultimate_end - level.framenum;
	if (remaining < 0 || !client->campaign_ultimate_end || remaining % 10 ||
		client->campaign.ultimate != ULT_MEDIC || !Campaign_Playing(player))
		return;

	/* Twelve pulses, the first one second after activation. */
	if (remaining == CP_ULT_SECONDS * 10) return;
	for (int i = 1; i <= game.maxclients; i++)
	{
		edict_t *ally = &g_edicts[i];
		if (!Coop_IsStanding(ally) || ally->health >= ally->max_health ||
			ally->client->base.mode != BASE_IDLE)
			continue;
		if (ally != player)
		{
			vec3_t delta;
			VectorSubtract(ally->s.origin, player->s.origin, delta);
			if (VectorLengthSquared(delta) > 256 * 256 ||
				gi.trace(player->s.origin, NULL, NULL, ally->s.origin, player, MASK_SOLID).fraction < 1)
				continue;
		}
		ally->health = Q_min(ally->health + 5, ally->max_health);
	}
}

void
Campaign_Stats(edict_t *player)
{
	gclient_t *client = player->client;
	short *stats = client->ps.stats;
	/* G_SetTeamScores and DM_LoadoutStats already cleared these words. */
	if (!Campaign_Playing(player)) return;
	const campaign_progress_t *kit = &client->campaign;
	for (int i = 0; i < kit->slots; i++)
	{
		int perk = kit->equipped[i];
		if (perk)
			stats[STAT_CAMPAIGN_RANKS] |= kit->rank[perk] << (2 * (perk - 1));
	}
	if (client->weapon_state.ads_active && !client->tank && !client->jeep &&
		!client->campaign_radio && !PP_HelicopterForPilot(player))
		stats[STAT_CAMPAIGN_THERMAL] = Campaign_Rank(player, CP_THERMAL);
	if (Campaign_HookAvailable(player))
		stats[STAT_DM_PERKS] = 1 << PERK_GRAPPLING_HOOK;
	stats[STAT_DM_ULTIMATE] = kit->ultimate;
	int remaining = client->campaign_ultimate_end - level.framenum;
	stats[STAT_DM_CHARGE] = remaining > 0 ? -((remaining + 9) / 10) : kit->charge;
}
