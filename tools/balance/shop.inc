/* Included only in the temporary benchmark build, after the standard helpers.
 * A plan is a priority list. Save for the next entry, skipping completed
 * tracks and tracks capped for this round. All costs and limits are live. */
static void
QM_BotHumanShop(edict_t *bot)
{
	int slot = bot - g_edicts - 1;
	char key[32], plan[512];
	snprintf(key, sizeof(key), "FFA_PLAN_%d", slot);
	const char *value = getenv(key);
	if (!value)
		gi.error("Missing plan for slot %d", slot);
	if (!strcmp(value, "stock"))
	{
		QM_StockHumanShop(bot);
		return;
	}
	if (!strcmp(value, "bank"))
		return;

	Q_strlcpy(plan, value, sizeof(plan));
	gclient_t *cl = bot->client;
	char *next = plan;
	while (next)
	{
		char *item = next;
		next = strchr(item, '+');
		if (next) *next++ = 0;
		int id;
		for (id = 0; id < PERK_COUNT; ++id)
			if (!strcmp(item, pp_perks[id].key)) break;
		if (id < PERK_COUNT)
		{
			if (!QM_BotEquip(bot, true, id, 0)) return;
			continue;
		}
		for (id = 1; id < ULT_COUNT; ++id)
			if (!strcmp(item, pp_ultimates[id].key)) break;
		if (id < ULT_COUNT)
		{
			if (!QM_BotEquip(bot, false, id, 0)) return;
			continue;
		}
		for (id = 0; id < QM_UPGRADE_COUNT; ++id)
			if (!strcmp(item, pp_upgrades[id].key)) break;
		if (id == QM_UPGRADE_COUNT)
			gi.error("Unknown trial item %s", item);
		if (QM_Tier(cl, id) == QM_MaxTier(id) ||
			(cl->deathmatch_round.upgrades_bought & (1u << id)))
			continue;
		int spent = 0;
		QM_BuyUpgrade(bot, id, &spent);
		if (!spent) return;
		QM_LogBotPurchase(bot, QM_UpgradeName(id), spent);
	}
}
