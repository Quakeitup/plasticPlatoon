/* Only in the private rotation build. Resolve keys against the live catalog. */
static bot_shop_t
TrialGear(edict_t *bot, int *count)
{
	bot_shop_t plan = {0};
	char key[32], items[160];
	snprintf(key, sizeof(key), "FFA_GEAR_%d", (int)(bot - g_edicts - 1));
	const char *value = getenv(key);
	if (!value)
		gi.error("Missing rotation plan %s", key);
	*count = 0;
	for (int i = 0; i < QM_UPGRADE_COUNT; ++i) plan.upgrades[i] = i;
	if (!strcmp(value, "bank") || !strcmp(value, "upgrades")) return plan;
	Q_strlcpy(items, value, sizeof(items));
	char *next = items;
	while (next)
	{
		char *item = next;
		next = strchr(item, '+');
		if (next) *next++ = 0;
		int id;
		for (id = 0; id < PERK_COUNT; ++id)
			if (!strcmp(item, pp_perks[id].key)) break;
		if (id < PERK_COUNT && *count < DM_MAX_PERKS)
		{
			plan.perks[(*count)++] = id;
			continue;
		}
		for (id = 1; id < ULT_COUNT; ++id)
			if (!strcmp(item, pp_ultimates[id].key)) break;
		if (id == ULT_COUNT || plan.ultimate)
			gi.error("Invalid rotation plan %s", value);
		plan.ultimate = id;
	}
	return plan;
}

static void
TrialGrant(edict_t *bot)
{
	int count;
	bot_shop_t plan = TrialGear(bot, &count);
	dm_loadout_t *k = &bot->client->loadout;
	for (int i = 0; i < count; ++i)
		k->owned_perks |= 1u << plan.perks[i];
	k->preferred_perks = k->perks = k->owned_perks;
	k->preferred_ultimate = k->ultimate = plan.ultimate;
	if (plan.ultimate) k->owned_ultimates |= 1u << plan.ultimate;
}
