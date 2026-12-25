static void test_campaign_purchase_hint(void)
{
    reset();
    coop->value = 1;
    edict_t *first = &g_edicts[1], *second = &g_edicts[2];
    quartermaster_t *shop = &first->client->quartermaster;
    unsigned int seen = 1u << PP_TIP_CAMPAIGN_SHOP;
    strcpy(level.mapname, "pp_sandstorm_briefing");
    QM_OpenLocker(first);
    assert(!strstr(layouts[1], QM_SELECT_HINT) && !(first->client->tips_seen & seen));
    QM_Shortcut(first, "close");

    /* Skip a full health row and consider the price of a partial refill. */
    QM_AddArmor(first, 95);
    shop->progress.sprues = 2;
    QM_OpenLocker(first);
    assert(!strstr(layouts[1], QM_SELECT_HINT) && !(first->client->tips_seen & seen));
    QM_Shortcut(first, "close");
    shop->progress.sprues = 3;
    QM_OpenLocker(first);
    assert(strstr(layouts[1], "> Armor") && strstr(layouts[1], "Select to buy +5 Armor for 3 Sprues"));
    assert(shop->progress.sprues == 3 && QM_ArmorPoints(first) == 95 && !layouts[2][0]);
    QM_Shortcut(first, "select");
    QM_LockerFrame(first);
    assert(!strstr(layouts[1], QM_SELECT_HINT) && strstr(layouts[1], "Resupply received"));
    assert(!shop->progress.sprues && QM_ArmorPoints(first) == 100);
    QM_Shortcut(first, "close");

    /* Each soldier's first affordable visit is independent. */
    strcpy(level.mapname, "pp_garden_infiltration");
    shop->progress.sprues = second->client->quartermaster.progress.sprues = 100;
    G_Spawn()->classname = "info_player_intermission";
    edict_t *exit = G_Spawn();
    exit->map = "pp_sandbox_assault";
    BeginIntermission(exit);
    assert(!QM_Frame() && !strstr(layouts[1], QM_SELECT_HINT));
    assert(strstr(layouts[2], "> Reinforced Body") && strstr(layouts[2], "Select to buy +25 max HP for 100 Sprues"));
    QM_Shortcut(second, "down");
    assert(!QM_Frame() && !strstr(layouts[2], QM_SELECT_HINT));
    QM_Shortcut(second, "ready");
    QM_Shortcut(first, "ready");
    assert(QM_Frame() && second->client->quartermaster.progress.sprues == 100);
    assert(!purchase_sounds[2] && second->max_health == 100);

    reset();
    coop->value = 0;
    strcpy(level.mapname, "pp_sandstorm_briefing");
    QM_AddArmor(first, 100);
    shop->progress.sprues = 50;
    QM_OpenLocker(first);
    assert(strstr(layouts[1], "> Salvage") && strstr(layouts[1], "view a 50-Sprue perk"));
    QM_Shortcut(first, "select");
    QM_LockerFrame(first);
    assert(strstr(layouts[1], "> Buy rank I") && shop->progress.sprues == 50);
    QM_Shortcut(first, "select");
    assert(first->client->campaign.rank[CP_SALVAGE] == 1 && !shop->progress.sprues);
}

/* Exercise the same commands used by the footlockers and Mission Complete. */
static void test_campaign_shop(void)
{
    reset();
    coop->value = 1;
    edict_t *first = &g_edicts[1], *second = &g_edicts[2];
    gclient_t *cl = first->client;
    campaign_progress_t *kit = &cl->campaign;
    quartermaster_t *shop = &cl->quartermaster;
    Q_strlcpy(level.mapname, "pp_sandstorm_briefing", sizeof(level.mapname));
    QM_OpenLocker(first);
    QM_Shortcut(first, "4");
    QM_LockerFrame(first);
    assert(strstr(layouts[1], "qmcapperks") && strstr(layouts[1], "PERKS 1/1"));
    assert(strstr(layouts[1], "Thermal Vision") && strstr(layouts[1], "qmlocker "));
    assert(strstr(layouts[1], "qmkit ") && !layouts[2][0]);
    assert(kit->rank[CP_CRACKSHOT] == 1 && kit->equipped[0] == CP_MEDIC);
    QM_Shortcut(first, "select"); /* View replacement at zero balance. */
    QM_LockerFrame(first);
    assert(strstr(layouts[1], "Replace Field Medic") && strstr(layouts[1], "75 Sprues"));
    QM_Shortcut(first, "close");
    assert(!cl->qm_perk && cl->base.mode == BASE_LOCKER && kit->equipped[0] == CP_MEDIC);
    QM_Shortcut(first, "select");
    QM_Shortcut(first, "select");
    assert(kit->equipped[0] == CP_CRACKSHOT && !shop->progress.sprues);
    QM_Shortcut(first, "close");
    assert(cl->base.mode == BASE_IDLE);
    QM_Shortcut(first, "select"); /* Closed shop. */
    assert(!cl->qm_perk);

    Q_strlcpy(level.mapname, "pp_garden_infiltration", sizeof(level.mapname));
    G_Spawn()->classname = "info_player_intermission";
    edict_t *exit = G_Spawn();
    exit->map = "pp_sandbox_assault";
    BeginIntermission(exit);
    assert(kit->slots == 2 && second->client->campaign.slots == 2);
    shop->progress.sprues = 49;
    second->client->quartermaster.progress.sprues = 75;
    QM_Shortcut(first, "4");
    QM_Shortcut(second, "4");
    QM_Shortcut(first, "down");
    QM_Shortcut(first, "down");
    QM_Shortcut(first, "select"); /* Salvage I */
    QM_Shortcut(second, "select"); /* Crackshot II */
    QM_Shortcut(second, "down");
    assert(!QM_Frame() && strstr(layouts[1], "50 Sprues") && strstr(layouts[2], "75 Sprues"));
    QM_Shortcut(first, "select");
    QM_Shortcut(second, "select");
    assert(!QM_Frame() && strstr(layouts[1], "Need more Sprues"));
    assert(!kit->rank[CP_SALVAGE] && shop->progress.sprues == 49 && !purchase_sounds[1]);
    assert(second->client->campaign.rank[CP_CRACKSHOT] == 2 && purchase_sounds[2] == 1);
    assert(!second->client->quartermaster.progress.sprues && kit->rank[CP_CRACKSHOT] == 1);

    shop->progress.sprues = 250;
    usercmd_t fire = {.buttons = BUTTON_ATTACK}, release = {0};
    QM_Input(first, &release);
    QM_Input(first, &fire);
    QM_Input(first, &fire);
    assert(kit->rank[CP_SALVAGE] == 1 && !kit->equipped[1] && !cl->qm_perk);
    assert(shop->progress.sprues == 200 && purchase_sounds[1] == 1);
    QM_Shortcut(first, "select");
    QM_Shortcut(first, "select"); /* Equip without spending. */
    assert(kit->equipped[1] == CP_SALVAGE && shop->progress.sprues == 200);
    for (int rank = 2; rank <= 3; ++rank)
    {
        QM_Shortcut(first, "select");
        QM_Shortcut(first, "down");
        QM_Shortcut(first, "select");
        assert(kit->rank[CP_SALVAGE] == rank && purchase_sounds[1] == rank);
    }
    QM_Shortcut(first, "select");
    assert(!QM_Frame() && strstr(layouts[1], "Maximum rank") && !strstr(layouts[1], "Upgrade to"));
    QM_Shortcut(first, "select"); /* Remove. */
    assert(!kit->equipped[1] && kit->rank[CP_SALVAGE] == 3 && !shop->progress.sprues);
    QM_Shortcut(first, "select");
    QM_Shortcut(first, "select"); /* Re-equip. */
    QM_Shortcut(first, "up"); /* Field Medic */
    QM_Shortcut(first, "select");
    assert(!QM_Frame() && strstr(layouts[1], "Replace Crackshot") && strstr(layouts[1], "Replace Salvage"));
    QM_Shortcut(first, "down");
    QM_Shortcut(first, "select");
    assert(kit->equipped[0] == CP_CRACKSHOT && kit->equipped[1] == CP_MEDIC);
    assert(kit->rank[CP_SALVAGE] == 3 && !cl->loadout.perks);

    kit->charge = 60;
    QM_Shortcut(first, "5");
    QM_Shortcut(first, "down");
    QM_Shortcut(first, "select");
    assert(!QM_Frame() && strstr(layouts[1], "qmcapults") && strstr(layouts[1], "60% charged"));
    assert(kit->ultimate == ULT_MEDIC && kit->charge == 60);
    assert(second->client->campaign.ultimate == ULT_HARD_SHELL);
    QM_Shortcut(first, "select");
    assert(kit->ultimate == ULT_NONE && kit->charge == 60);
    QM_Shortcut(first, "ready");
    assert(!QM_Frame());
    QM_Shortcut(second, "ready");
    assert(QM_Frame());
    coop->value = 0;
}
