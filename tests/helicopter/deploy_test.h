/* Use the vehicle fixture's level floor and real entity factories. */
#include "../../src/game/header/bot_combat.h"

static edict_t *deployment_player(int ultimate)
{
    edict_t *player = &g_edicts[1];
    memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
    memset(game.clients, 0, sizeof(*game.clients));
    memset(&level, 0, sizeof(level));
    globals.num_edicts = 1 + game.maxclients + BODY_QUEUE_SIZE;
    for (int i = 0; i < globals.num_edicts; ++i)
        G_InitEdict(&g_edicts[i]);
    no_floor = bullet_rays = 0;
    level.time = 10;
    player->client = game.clients;
    player->client->pers.connected = true;
    player->client->loadout.ultimate = ultimate;
    player->client->deathmatch_round.ultimate_charge = 1200;
    player->health = 100;
    player->viewheight = 22;
    player->groundentity = g_edicts;
    player->movetype = MOVETYPE_WALK;
    VectorSet(player->mins, -16, -16, -24);
    VectorSet(player->maxs, 16, 16, 32);
    VectorSet(player->s.origin, 0, 0, 24);
    return player;
}

static void test_vehicle_charge(edict_t *player)
{
    deathmatch_round_t *round = &player->client->deathmatch_round;
    DM_RewardFrag(player, NULL);
    assert(round->stats[DM_FRAGS] == 1 && round->streak == 1);
    assert(round->ultimate_charge == 0);
    for (int i = 0; i < 20; ++i)
        DM_LoadoutFrame(player);
    assert(round->ultimate_charge == DM_CHARGE_FULL / 100);
}

extern void P_FallingDamage(edict_t *ent);

static void test_vehicle_timeouts(void)
{
    dm_match_mode = MATCH_ZOMBIES;
    edict_t *player = deployment_player(ULT_HELICOPTER);
    DM_UseUltimate(player);
    edict_t *heli = PP_HelicopterBoardingTarget(player);
    assert(heli && PP_HelicopterTryBoard(player));
    edict_t *main = heli->chain, *tail = main->chain;
    player->client->pers.selected_item = -1;
    G_SetStats(player);
    assert(player->client->ps.stats[STAT_VEHICLE_SECONDS] == 30);
    heli->s.origin[2] += 1000;
    for (int tick = 1; tick < 300; ++tick)
    {
        level.time = 10 + tick * FRAMETIME;
        G_RunEntity(heli);
        assert(heli->inuse && heli->health == 300 && heli->activator == player);
    }
    int before = explosions;
    level.time = 40;
    G_RunEntity(heli);
    assert(explosions == before + 1 && !heli->inuse && !main->inuse && !tail->inuse);
    assert(!player->target_ent && player->client->ps.pmove.pm_type == PM_NORMAL);
    assert(player->s.origin[2] > 900 && player->velocity[2] > 0 && !player->groundentity);
    assert(player->health == 100 && player->takedamage == DAMAGE_AIM);
    player->s.modelindex = 255;
    player->pain = player_pain;
    P_FallingDamage(player);
    assert(player->flags & FL_VEHICLE_EJECTED);
    player->client->oldvelocity[2] = -1100;
    player->velocity[2] = 0;
    player->groundentity = g_edicts;
    P_FallingDamage(player);
    assert(player->health == 100 && !(player->flags & FL_VEHICLE_EJECTED));
    P_FallingDamage(player); /* A later impact at the same speed still hurts. */
    assert(player->health < 100);

    player = deployment_player(ULT_BATTLE_TANK);
    DM_UseUltimate(player);
    edict_t *tank = PP_Tank_BoardingTarget(player);
    assert(tank && PP_Tank_ClientThink(player, &(usercmd_t){.buttons = BUTTON_USE}));
    level.time = 30;
    PP_Tank_ReleaseDriver(player);
    level.time = 80;
    G_RunEntity(tank);
    assert(tank->inuse && !tank->activator);
    player->client->buttons = 0;
    assert(PP_Tank_ClientThink(player, &(usercmd_t){.buttons = BUTTON_USE}));
    assert(tank->vehicle_expires == 90);
    level.time = 90;
    G_RunEntity(tank);
    assert(!tank->inuse && explosions == before + 2 && player->health == 100);
    player = deployment_player(ULT_BATTLE_TANK);
    DM_UseUltimate(player);
    tank = PP_Tank_BoardingTarget(player);
    assert(tank);
    level.time += 45;
    G_RunEntity(tank);
    assert(!tank->inuse && explosions == before + 2);
    puts("Zombie mode airborne ejection, landing and parked tank fuel passed");
}

static void test_deployments(void)
{
    deathmatch = &one;
    PP_Weapon_Init();
    DM_DeployPrecache();
    test_vehicle_timeouts();

    edict_t *player = deployment_player(ULT_HELICOPTER);
    gclient_t *client = player->client;
    int empty = globals.num_edicts;
    dm_match_mode = MATCH_ZOMBIES;
    assert(DM_UltimateReady(player));
    client->deathmatch_round.infected = true;
    assert(!DM_UltimateReady(player) && !DM_DeployUltimate(player, ULT_HELICOPTER));
    client->deathmatch_round.infected = false;
    assert(globals.num_edicts == empty);
    dm_match_mode = MATCH_DEATHMATCH;
    no_floor = 1;
    DM_UseUltimate(player);
    assert(globals.num_edicts == empty && client->deathmatch_round.ultimate_charge == 1200);
    no_floor = 0;
    int capacity = game.maxentities;
    game.maxentities = empty + 2; /* Body fits but both rotors do not. */
    DM_UseUltimate(player);
    assert(globals.num_edicts == empty && client->deathmatch_round.ultimate_charge == 1200);
    game.maxentities = capacity;
    DM_UseUltimate(player);
    edict_t *heli = PP_HelicopterBoardingTarget(player);
    assert(heli && heli->chain && heli->chain->chain);
    assert(client->deathmatch_round.ultimate_charge == 0);
    assert(!DM_DeployUltimate(player, ULT_HELICOPTER));
    assert(PP_HelicopterTryBoard(player));
    test_vehicle_charge(player);
    DM_DeployDisconnect(player);
    rotor_thinks();
    assert(!heli->inuse && !PP_HelicopterForPilot(player));
    assert(!rotor(heli, MAIN_ROTOR) && !rotor(heli, TAIL_ROTOR));

    player = deployment_player(ULT_BATTLE_TANK);
    DM_UseUltimate(player);
    edict_t *tank = PP_Tank_BoardingTarget(player);
    assert(tank && tank->chain && tank->groundentity);
    usercmd_t use = {.buttons = BUTTON_USE};
    assert(PP_Tank_ClientThink(player, &use));
    test_vehicle_charge(player);
    level.time += 20;
    G_RunEntity(tank);
    assert(tank->inuse && client->tank == tank);
    PP_Tank_ReleaseDriver(player);
    DM_RewardFrag(player, NULL);
    assert(client->deathmatch_round.ultimate_charge == DM_CHARGE_FULL * 11 / 100);
    level.time += 50;
    G_RunEntity(tank);
    assert(tank->inuse && !client->tank);
    DM_DeployDisconnect(player);
    assert(!tank->inuse);

    player = deployment_player(ULT_MOUNTED);
    client->pers.weapon = FindItem("Pistol");
    client->pers.selected_item = -1;
    client->weapon_state.current_bloom = .5f;
    player->s.modelindex2 = 255;
    client->ps.gunframe = 5;
    DM_UseUltimate(player);
    ClientThink(player, &use);
    ClientThink(player, &use); /* Holding use should not immediately exit. */
    edict_t *mount = client->dm_mount;
    assert(mount && mount->activator == player && client->ps.gunframe != 5);
    assert(mount->s.modelindex2 == model_index(FindItemByClassname("weapon_chaingun")->world_model));
    assert(!client->ps.gunindex && !player->s.modelindex2);
    assert(client->ps.stats[STAT_DM_MOUNT] == mount - g_edicts);
    assert(client->ps.pmove.origin[2] == (mount->s.origin[2] + PP_MOUNT_HEIGHT) * 8);
    assert(client->ps.viewoffset[0] < -28 && client->ps.viewoffset[2] > 9);
    usercmd_t turn = {.angles = {ANGLE2SHORT(30), ANGLE2SHORT(90), 0}};
    ClientThink(player, &turn);
    assert(fabsf(mount->s.angles[YAW]-90) < .01f && fabsf(mount->s.angles[PITCH]-30) < .01f);
    assert(fabsf(client->ps.viewoffset[0]) < .01f && client->ps.viewoffset[1] < -19 &&
        client->ps.viewoffset[2] > 22);
    assert(mount->s.modelindex2 && mount->s.origin[0] == 48 && player->s.origin[0] == 0);
    gclient_t viewer = {.chase_target = player, .chase_first_person = true};
    edict_t spectator = {.client = &viewer};
    viewer.resp.spectator = true;
    UpdateChaseCam(&spectator);
    assert(viewer.ps.stats[STAT_DM_MOUNT] == mount - g_edicts);
    assert(viewer.ps.pmove.origin[0] == client->ps.pmove.origin[0]);
    assert(VectorCompare(viewer.ps.viewoffset, client->ps.viewoffset));
    viewer.chase_first_person = false;
    UpdateChaseCam(&spectator);
    assert(!viewer.ps.stats[STAT_DM_MOUNT] && VectorLength(viewer.ps.viewoffset) == 0);
    usercmd_t attack = {.buttons = BUTTON_ATTACK};
    assert(PP_Weapon_ActiveBloom(player) == 0);
    ClientThink(player, &attack);
    ClientThink(player, &attack);
    assert(bullet_rays == 1); /* One game tick, no ammo in inventory. */
    G_SetStats(player);
    assert(client->ps.stats[STAT_WEAPON_BLOOM] == 100);
    advance();
    assert(fabsf(PP_Weapon_ActiveBloom(player) - .01f) < .001f);
    ClientThink(player, &attack);
    assert(bullet_rays == 2);
    assert(fabsf(PP_Weapon_ActiveBloom(player) - .11f) < .001f);
    ClientThink(player, &use);
    assert(!client->dm_mount && !mount->activator && client->ps.gunframe == 5);
    assert(!client->ps.stats[STAT_DM_MOUNT] && client->ps.pmove.origin[0] == 0);
    assert(player->s.modelindex2 == 255 && client->ps.gunindex && mount->s.modelindex2);
    assert(PP_Weapon_ActiveBloom(player) == .5f);
    client->buttons = 0;
    ClientThink(player, &use);
    assert(client->dm_mount == mount);
    assert(fabsf(PP_Weapon_ActiveBloom(player) - .11f) < .001f);
    player->s.origin[0] -= 90;
    ClientThink(player, &attack);
    assert(!client->dm_mount && !mount->activator && client->ps.gunframe == 5);
    player->s.origin[0] += 90;
    advance();
    advance();
    ClientThink(player, &use);
    assert(client->dm_mount == mount);
    assert(PP_Weapon_ActiveBloom(player) == 0);
    /* The release M60 alternates three and four rounds in a tick. */
    cvar_t tuning = {.string = "tuning"};
    sv_weapon_profile_dir = &tuning;
    assert(PP_Weapon_LoadProfile("default"));
    bullet_rays = 0;
    for (int tick = 0; tick < 10; tick++)
    {
        advance();
        ClientThink(player, &attack);
        if (!tick) assert(fabsf(PP_Weapon_ActiveBloom(player) - .3f) < .001f);
    }
    assert(bullet_rays == 35 && PP_Weapon_ActiveBloom(player) == 2.0f);
    assert(client->weapon_state.current_bloom == .5f);
    PP_Weapon_Init();
    level.time = 10 + DM_ULT_DURATION;
    G_RunEntity(mount);
    assert(!mount->inuse && !client->dm_mount && client->ps.gunframe == 5);

    player = deployment_player(ULT_AIR_SUPPORT);
    client->v_angle[PITCH] = 45;
    client->ps.gunindex = 1;
    client->pers.selected_item = -1;
    aimfix = &zero;
    client->pers.weapon = FindItem("Mortar Cannon");
    G_SetStats(player);
    short *sight = client->ps.stats + PP_STRIKE_STAT(client->ps.stats);
    assert(sight[0] == STRIKE_MORTAR && sight[1] == 46 && !sight[3]);
    client->pers.weapon = FindItem("Pistol");
    no_floor = 1;
    G_SetStats(player);
    assert(sight[0] == STRIKE_NO_PASS);
    DM_UseUltimate(player);
    assert(DM_UltimateReady(player) && globals.num_edicts == empty);
    no_floor = 0;
    G_SetStats(player);
    assert(sight[0] == STRIKE_AIR && sight[1] == 46 && !sight[2] && !sight[3]);
    DM_UseUltimate(player);
    edict_t *strike = G_Find(NULL, FOFS(classname), "dm_air_support");
    assert(strike && strike->owner == player && strike->timestamp > level.time);
    assert(fabsf(strike->s.origin[0] - 46) < .01f);
    assert(globals.num_edicts == empty + 6);
    for (int i = 0; i < 6; i++)
    {
        edict_t *bomb = &g_edicts[empty + i];
        assert(bomb->s.renderfx & RF_PP_STRIKE);
        assert(fabsf(bomb->s.origin[1] - (300 - 120*i)) < .01f);
        assert(!i || bomb->timestamp > bomb[-1].timestamp);
    }
    G_SetStats(player);
    assert(!sight[0]);
    DM_DeployDisconnect(player);
    assert(!G_Find(NULL, FOFS(classname), "dm_air_support"));
    puts("Ultimate deployment, boarding, use and cleanup passed");
}

static qboolean deployment_pvs(vec3_t a, vec3_t b)
{
    (void)a; (void)b;
    return true;
}

/* The on-foot activation command is stationary on the test floor. */
static void deployment_pmove(pmove_t *pm)
{
    pm->groundentity = g_edicts;
    pm->viewheight = 22;
    VectorSet(pm->mins, -16, -16, -24);
    VectorSet(pm->maxs, 16, 16, 32);
    for (int i = 0; i < 3; i++)
        pm->viewangles[i] = SHORT2ANGLE((short)(pm->cmd.angles[i] + pm->s.delta_angles[i]));
}

static void test_bot_deployments(void)
{
    static gclient_t clients[3];
    const int ultimates[] = {ULT_MOUNTED, ULT_AIR_SUPPORT, ULT_BATTLE_TANK, ULT_HELICOPTER};
    game.clients = clients;
    max_clients.value = game.maxclients = 3;
    gi.inPVS = deployment_pvs;
    gi.Pmove = deployment_pmove;
    for (size_t i = 0; i < ARRLEN(ultimates); i++)
    {
        int ultimate = ultimates[i];
        bot_combat_t combat = {0};
        edict_t *bot = deployment_player(ultimate), *enemy = &g_edicts[2];
        gclient_t *client = bot->client;
        bot->svflags |= SVF_BOT;
        bot->s.modelindex = 255;
        enemy->client = &clients[1];
        enemy->client->pers.connected = true;
        enemy->health = 100;
        enemy->solid = SOLID_BBOX;
        enemy->takedamage = DAMAGE_AIM;
        enemy->viewheight = 22;
        VectorSet(enemy->s.origin, 880, 0, 24);

        assert(!Bot_DeployThink(bot, &combat)); /* no contact */
        ranged_shot_target = enemy;
        /* A hit gives direction only. Confirming the enemy uses the hunter's
         * skill and its own varied memory, just like normal sight. */
        bot_combat_t alert = {0}, sight = {0};
        strcpy(client->pers.userinfo, "\\personality\\hunter");
        BotCombat_OnDamage(bot, &alert, enemy);
        assert(!alert.visible && !alert.enemy && alert.heard_kind == BOT_HEARD_HIT);
        BotCombat_Observe(bot, &alert);
        BotCombat_Observe(bot, &sight);
        assert(alert.visible && alert.difficulty == sight.difficulty);
        assert(alert.seen_until == sight.seen_until);
        assert(alert.seen_until == level.time + BotCombat_Personality(bot)->memory + Brain_MemoryBonus(bot, enemy));
        client->pers.userinfo[0] = 0;
        BotCombat_Observe(bot, &combat);
        assert(combat.visible && !Bot_DeployThink(bot, &combat)); /* still reacting */
        while (level.framenum < combat.react_frame) advance();
        if (ultimate == ULT_MOUNTED)
        {
            /* A stowed mortar must have no influence on the station's aim. */
            usercmd_t look = {.msec = 50};
            vec3_t normal, stowed;
            enemy->velocity[1] = 150;
            BotCombat_DeployAim(bot, &combat, &look, normal);
            client->pers.weapon = FindItemByClassname("weapon_bfg");
            BotCombat_DeployAim(bot, &combat, &look, stowed);
            assert(VectorCompare(normal, stowed));
            enemy->velocity[1] = 0;

            /* The trigger was pressed earlier. Recheck on the firing frame. */
            aimfix = &zero;
            combat.fire_frame = level.framenum;
            assert(BotCombat_CanFire(bot, &combat));
            cvar_t teams = {.value = DF_SKINTEAMS};
            dmflags = &teams;
            edict_t *ally = &g_edicts[3];
            ally->client = &clients[2];
            strcpy(client->pers.userinfo, "\\skin\\soldier/green");
            strcpy(enemy->client->pers.userinfo, "\\skin\\soldier/red");
            strcpy(ally->client->pers.userinfo, client->pers.userinfo);
            VectorSet(ally->s.origin, 0, 300, 24);
            assert(BotCombat_CanFire(bot, &combat));
            VectorSet(ally->s.origin, 880, 300, 24);
            assert(!BotCombat_CanFire(bot, &combat));
            dmflags = &zero;
            ally->client = NULL;
            client->pers.weapon = NULL;
        }
        client->deathmatch_round.ultimate_charge--;
        assert(!Bot_DeployThink(bot, &combat));
        client->deathmatch_round.ultimate_charge++;
        blocked_shots = 1;
        assert(!Bot_DeployThink(bot, &combat)); /* cover since the last observation */
        blocked_shots = 0;
        if (ultimate == ULT_AIR_SUPPORT)
        {
            cvar_t teams = {.value = DF_SKINTEAMS};
            dmflags = &teams;
            edict_t *ally = &g_edicts[3];
            ally->client = &clients[2];
            strcpy(client->pers.userinfo, "\\skin\\soldier/green");
            strcpy(ally->client->pers.userinfo, client->pers.userinfo);
            VectorSet(ally->s.origin, 880, -300, 24);
            assert(!Bot_DeployThink(bot, &combat)); /* ally near an outer marker */
            dmflags = &zero;
        }
        assert(Bot_DeployThink(bot, &combat));
        assert(!client->deathmatch_round.ultimate_charge);
        if (ultimate == ULT_AIR_SUPPORT)
        {
            assert(G_Find(NULL, FOFS(classname), "dm_air_support"));
            assert(!combat.board_pending);
            ranged_shot_target = NULL;
            continue;
        }

        advance();
        assert(combat.board_pending && Bot_DeployThink(bot, &combat));
        assert(client->buttons == BUTTON_USE);
        edict_t *heli = PP_HelicopterForPilot(bot);
        for (int frame = 0; frame < 5; frame++)
        {
            advance();
            BotCombat_Observe(bot, &combat);
            assert(Bot_DeployThink(bot, &combat));
            if (heli) G_RunEntity(heli);
        }
        if (ultimate == ULT_MOUNTED)
            assert(client->dm_mount && bullet_rays > 0);
        else if (ultimate == ULT_BATTLE_TANK)
            assert(client->tank && client->tank->timestamp > level.time && bullet_rays > 0);
        else
            assert(heli && !PP_HelicopterLanded(heli) && heli->wait > level.time && bullet_rays > 0);

        if (client->tank || heli)
        {
            bot_combat_t observer = {0};
            ranged_shot_target = heli ? heli : client->tank;
            enemy->client->v_angle[YAW] = 180;
            BotCombat_Observe(enemy, &observer);
            assert(observer.visible && observer.enemy == 1); /* sight of an occupied hull */
        }
        ranged_shot_target = NULL;
        advance();
        BotCombat_Observe(bot, &combat);
        assert(!combat.visible && Bot_DeployThink(bot, &combat));
        assert(!(client->buttons & (BUTTON_ATTACK | BUTTON_ADS)));
        for (int frame = 0; frame < 60; frame++) advance();
        if (heli)
        {
            for (int frame = 0; frame < 30 && !PP_HelicopterLanded(heli); frame++)
            {
                advance();
                assert(Bot_DeployThink(bot, &combat));
                assert(heli->movedir[2] < 0 && PP_HelicopterForPilot(bot));
                G_RunEntity(heli);
            }
            assert(PP_HelicopterLanded(heli));
        }
        assert(Bot_DeployThink(bot, &combat));
        assert(!client->dm_mount && !client->tank && !PP_HelicopterForPilot(bot));
    }
    puts("Bot deployment, charge, reaction, visibility, boarding, operation and exit passed");
}
