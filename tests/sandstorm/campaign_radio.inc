/* Open floor with an optional roof over one end of the strike line. */
static float radio_roof;
static trace_t radio_trace(vec3_t start, vec3_t mins, vec3_t maxs,
                           vec3_t end, edict_t *pass, int mask)
{
    trace_t tr = pickup_trace(start, mins, maxs, end, pass, mask);
    if (radio_roof && start[1] > 250 && end[2] - start[2] > 1024)
        tr.fraction = radio_roof / (end[2] - start[2]);
    if (tr.fraction < 1)
        for (int i = 0; i < 3; i++)
            tr.endpos[i] = start[i] + tr.fraction * (end[i] - start[i]);
    return tr;
}

static void radio_press(edict_t *player, int buttons)
{
    gclient_t *cl = player->client;
    cl->oldbuttons = cl->buttons;
    cl->buttons = buttons;
    cl->latched_buttons = cl->buttons & ~cl->oldbuttons;
    Campaign_RadioInput(player);
}

static void test_campaign_radio(void)
{
    game_import_t saved_imports = gi;
    reset();
    PP_Weapon_Init();
    gi.bprintf = broadcast;
    gi.trace = radio_trace;
    coop->value = 1;
    for (int i = 0; i < BODY_QUEUE_SIZE; ++i)
        G_Spawn()->classname = "bodyque";
    Q_strlcpy(level.mapname, "pp_swing_extraction", sizeof(level.mapname));
    edict_t *first = g_edicts + 1, *second = g_edicts + 2;
    for (int i = 1; i <= 2; ++i)
    {
        g_edicts[i].viewheight = 22;
        g_edicts[i].client->ps.gunindex = 1;
        g_edicts[i].client->v_angle[PITCH] = 5;
    }
    edict_t *radio = G_Spawn();
    radio->classname = "misc_platoon_radio";
    radio->targetname = "swing_green_radio";
    VectorSet(radio->s.origin, 0, 32, 24);
    VectorSet(radio->move_origin, 525, 32, 0);
    st.distance = 900;
    SP_misc_platoon_radio(radio);
    st.distance = 0;
    radio_press(first, BUTTON_USE);
    assert(!first->client->campaign_radio); /* Wave not active yet. */
    radio_press(first, 0);
    radio->use(radio, NULL, first);
    int index = radio - g_edicts;
    restore("radio.sav");
    assert(radio->use == Campaign_RadioUse && radio->touch == Campaign_RadioTouch);
    assert(radio->count == 1 && radio->solid == SOLID_TRIGGER);
    second->client->coop_rescue.bleedout_frame = level.framenum + 10;
    radio_press(first, BUTTON_USE);
    assert(!first->client->campaign_radio); /* Revive wins. */
    second->client->coop_rescue.bleedout_frame = 0;
    radio_press(first, 0);
    radio_press(first, BUTTON_USE);
    assert(first->client->campaign_radio == index);
    radio_press(first, 0);
    radio_press(first, BUTTON_USE);
    assert(!first->client->campaign_radio && radio->count == 1);
    radio_press(first, 0);
    radio_press(first, BUTTON_USE);
    vec3_t start, end;
    short calls;
    assert(Campaign_RadioSight(first, start, end, &calls) && calls == 1);
    assert(start[0] > 520 && start[0] < 530 && end[0] == start[0]);
    assert(start[1] == 332 && end[1] == -268);
    G_SetStats(first);
    G_SetStats(second);
    short *stats = first->client->ps.stats;
    int tag = PP_STRIKE_STAT(stats);
    assert(stats[tag] == STRIKE_AIR && stats[STAT_RADIO_CALLS] == 1);
    assert(stats[tag + 2] == 332 && stats[STAT_RADIO_END + 1] == -268);
    assert(!second->client->ps.stats[STAT_RADIO_CALLS]);
    radio_roof = 1250; /* Swing's tree canopy sits above the release height. */
    assert(Campaign_RadioSight(first, start, end, &calls));
    radio_roof = 384;
    assert(!Campaign_RadioSight(first, start, end, &calls) && calls == 1);
    radio_press(first, BUTTON_ATTACK);
    assert(!(first->client->buttons & BUTTON_ATTACK) && radio->count == 1);
    radio_roof = 0;
    radio_press(first, BUTTON_ATTACK);
    assert(radio->count == 1); /* A held button cannot retry the order. */
    radio_press(first, 0);
    radio->moveinfo.distance = 400;
    assert(!Campaign_RadioSight(first, start, end, &calls)); /* Center legal, blast edges outside. */
    radio->moveinfo.distance = 900;
    edict_t *objective = G_Spawn();
    objective->classname = "trigger_platoon_extract";
    VectorSet(objective->mins, 450, 300, 0);
    VectorSet(objective->maxs, 530, 400, 88);
    assert(!Campaign_RadioSight(first, start, end, &calls));
    G_FreeEdict(objective);
    VectorSet(second->s.origin, 525, 320, 24);
    assert(!Campaign_RadioSight(first, start, end, &calls));
    radio_press(first, BUTTON_ATTACK);
    assert(radio->count == 1);
    radio_press(first, 0);
    VectorSet(second->s.origin, 0, 64, 24);
    radio_press(second, BUTTON_USE);
    assert(Campaign_RadioSight(second, start, end, &calls));
    radio_press(first, BUTTON_ATTACK);
    radio_press(second, BUTTON_ATTACK);
    assert(!radio->count && !first->client->campaign_radio && !second->client->campaign_radio);
    assert(!(second->client->latched_buttons & BUTTON_ATTACK));
    G_SetStats(first);
    assert(!stats[tag] && !stats[STAT_RADIO_CALLS] && !stats[STAT_RADIO_END + 1]);
    int count = 0;
    edict_t *bomb = NULL;
    while ((bomb = G_Find(bomb, FOFS(classname), "dm_air_support")))
    {
        assert(bomb->owner == first);
        count++;
    }
    assert(count == 6);
    restore("radio.sav");
    unlink("radio.sav");
    radio->use(radio, NULL, second);
    assert(!radio->count && radio->solid == SOLID_NOT);
    first->client->campaign_radio = index;
    G_FreeEdict(radio);
    assert(!radio->inuse);
    radio_press(first, 0);
    assert(!first->client->campaign_radio);
    gi = saved_imports;
    coop->value = 0;
    puts("Campaign radio activation, safe targeting, co-op call limit and saves passed");
}
