/* A launch box with a marked surface at x=240, and a movable obstruction.
 * Reuse the Sandstorm harness for level saves, co-op and game imports. */
static edict_t *hook_surface, *hook_zone, *hook_obstruction;

static int hook_boxes(vec3_t lo, vec3_t hi, edict_t **list, int limit, int type)
{
    if (type != AREA_TRIGGERS || !limit) return 0;
    list[0] = hook_zone; /* Include broad-phase padding. */
    return 1;
}

static trace_t hook_trace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end, edict_t *pass, int mask)
{
    trace_t trace = clear_spawn_trace(start, mins, maxs, end, pass, mask);
    if (mask == MASK_SHOT && start[0] < 240 && end[0] >= 240)
    {
        trace.fraction = (240 - start[0]) / (end[0] - start[0]);
        trace.ent = hook_obstruction ? hook_obstruction : hook_surface;
        trace.endpos[0] = 240;
    }
    return trace;
}

static void test_campaign_hook(void)
{
    game_import_t original = gi;
    float old_coop = coop->value;
    reset();
    coop->value = 0;
    strcpy(level.mapname, "pp_quartermaster_test");
    gi.BoxEdicts = hook_boxes;
    gi.trace = hook_trace;
    gi.WriteShort = write_byte;
    gi.WritePosition = zombie_write_vec;
    gi.multicast = multicast;

    edict_t *player = &g_edicts[1], *other = &g_edicts[2];
    player->movetype = other->movetype = MOVETYPE_WALK;
    gclient_t *cl = player->client;
    gitem_t *hook = FindItem("Grappling Hook");
    hook_zone = G_Spawn();
    hook_zone->classname = "trigger_platoon_grapple";
    hook_zone->model = "*4";
    hook_zone->target = "marker";
    hook_zone->spawnflags = 1;
    ED_CallSpawn(hook_zone);
    hook_surface = G_Spawn();
    hook_surface->classname = "func_platoon_anchor";
    hook_surface->targetname = "marker";
    hook_surface->model = "*5";
    ED_CallSpawn(hook_surface);
    edict_t *bad = G_Spawn();
    bad->classname = "trigger_platoon_grapple";
    bad->target = "absent";
    bad->model = "*6";
    ED_CallSpawn(bad);
    Campaign_LinkHooks();
    assert(!bad->inuse && hook_zone->target_ent == hook_surface);
    assert(!Campaign_HookAvailable(player));
    restore("hook.sav");
    unlink("hook.sav");
    assert(hook_zone->use && hook_zone->target_ent == hook_surface);
    hook_zone->use(hook_zone, NULL, player);
    assert(Campaign_HookAvailable(player));
    assert(!cl->pers.inventory[ITEM_INDEX(hook)]);
    player->s.origin[0] = 128; /* Outside the unpadded bounds. */
    hook->use(player, hook);
    assert(!Campaign_HookAvailable(player) && !cl->ps.stats[STAT_GRAPPLE_FLIGHT]);
    player->s.origin[0] = 0;
    hook_obstruction = world;
    hook->use(player, hook);
    assert(!cl->ps.stats[STAT_GRAPPLE_FLIGHT] && !cl->grapple_ready);

    coop->value = 1;
    other->health = 0;
    other->client->coop_rescue.bleedout_frame = 40;
    assert(Coop_ReviveInReach(player));
    hook_obstruction = NULL;
    pmove_t pm = {.cmd = {.buttons = BUTTON_USE, .msec = 100}};
    DM_MobilityInput(player, &pm);
    assert(!cl->ps.stats[STAT_GRAPPLE_FLIGHT]); /* Rescue gets priority before HUD update. */
    other->health = 100;
    other->client->coop_rescue.bleedout_frame = 0;
    DM_MobilityInput(player, &pm);
    assert(cl->ps.stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_OUTBOUND);
    DM_MobilityResult(player, &pm);
    hook_obstruction = other; /* A teammate moves into the outbound shot. */
    DM_MobilityResult(player, &pm);
    assert(!cl->ps.stats[STAT_GRAPPLE_FLIGHT] && !(pm.s.pm_flags & PMF_GRAPPLING));
    assert(!cl->grapple_ready);
    hook_obstruction = NULL;
    hook->use(player, hook);
    DM_MobilityResult(player, &pm);
    hook_zone->spawnflags |= 1; /* Lane closes while the line is in flight. */
    DM_MobilityResult(player, &pm);
    assert(!cl->ps.stats[STAT_GRAPPLE_FLIGHT] && !(pm.s.pm_flags & PMF_GRAPPLING));
    hook_zone->use(hook_zone, NULL, player);
    hook->use(player, hook);
    DM_MobilityResult(player, &pm);
    player->s.origin[0] = 130; /* Moving off the pad after firing is allowed. */
    DM_MobilityResult(player, &pm);
    assert(pm.s.pm_flags & PMF_GRAPPLING);
    cl->ps.pmove = pm.s;
    hook_zone->spawnflags |= 1; /* Already attached, so the pull may finish. */
    assert(Campaign_HookAvailable(player));
    assert(!(other->client->ps.pmove.pm_flags & PMF_GRAPPLING));
    hook->use(player, hook);
    assert(!(cl->ps.pmove.pm_flags & PMF_GRAPPLING) && !Campaign_HookAvailable(player));
    gi = original;
    coop->value = old_coop;
    puts("Campaign hook pairing, save, revive priority, restricted flight and release passed");
}
