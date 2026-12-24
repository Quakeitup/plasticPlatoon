#include "../../src/game/savegame/savegame.h"

/* Construct pre-extension save fixtures from the unchanged client prefix.
 * Both seats must read correctly, including the record after the first kit. */
static void test_campaign_saves(const char *path)
{
    reset();
    coop->value = 1;
    strcpy(level.mapname, "pp_swing_extraction");
    for (int i = 0; i < 2; ++i)
    {
        gclient_t *cl = &game.clients[i];
        Campaign_InitClient(cl);
        assert(cl->campaign.slots == 3);
        cl->campaign.rank[CP_DIVER] = 2 + i;
        cl->campaign.equipped[2] = CP_DIVER;
        cl->campaign.charge = 44 + i;
        cl->old_waterlevel = 3;
        g_edicts[i + 1].watertype = CONTENTS_WATER;
        g_edicts[i + 1].waterlevel = 3;
        g_edicts[i + 1].air_finished = level.time + 14 + i;
        cl->campaign_ultimate_end = level.framenum + 60;
        cl->campaign_radio = 5;
        cl->quartermaster.progress.sprues = 133 + i;
        cl->range_progress.earned[2][1] = 4 + i;
        cl->ps.pmove.pm_flags |= PMF_GRAPPLING;
        cl->ps.stats[STAT_GRAPPLE_FLIGHT] = GRAPPLE_OUTBOUND;
    }
    WriteGame(path, false);
    WriteLevel("dive.sav");
    FILE *file = fopen(path, "rb");
    assert(file);
    savegameHeader_t header;
    assert(fread(&header, sizeof(header), 1, file) == 1 && !strcmp(header.ver, "YQ2-11"));
    game_locals_t saved_game;
    assert(fread(&saved_game, sizeof(saved_game), 1, file) == 1);
    size_t base = (offsetof(gclient_t, deathmatch_round) + _Alignof(gclient_t) - 1) /
        _Alignof(gclient_t) * _Alignof(gclient_t) + sizeof(game.clients->tips_seen);
    size_t v10 = base + sizeof(range_progress_t);
    byte data[2][sizeof(gclient_t)];
    for (int i = 0; i < 2; ++i)
        assert(fread(data[i], v10 + sizeof(campaign_progress_t), 1, file) == 1);
    assert(fgetc(file) == EOF);
    fclose(file);
    for (int version = 11; version >= 9; --version)
    {
        if (version < 11)
        {
            file = fopen(path, "wb");
            assert(file);
            snprintf(header.ver, sizeof(header.ver), "YQ2-%d", version);
            assert(fwrite(&header, sizeof(header), 1, file) == 1);
            assert(fwrite(&saved_game, sizeof(saved_game), 1, file) == 1);
            for (int i = 0; i < 2; ++i)
                assert(fwrite(data[i], version == 10 ? v10 : base, 1, file) == 1);
            fclose(file);
        }
        ReadGame(path);
        if (version == 11)
        {
            ReadLevel("dive.sav");
            unlink("dive.sav");
        }
        for (int i = 0; i < 2; ++i)
        {
            gclient_t *cl = &game.clients[i];
            Campaign_InitClient(cl);
            assert(cl->campaign.slots == 3 && cl->campaign.rank[CP_MEDIC] == 1);
            assert(cl->quartermaster.progress.sprues == 133 + i);
            assert(cl->range_progress.earned[2][1] == (version >= 10 ? 4 + i : 0));
            assert(cl->campaign.rank[CP_DIVER] == (version == 11 ? 2 + i : 0));
            assert(cl->campaign.equipped[2] == (version == 11 ? CP_DIVER : CP_NONE));
            assert(cl->campaign.charge == (version == 11 ? 44 + i : 0));
            assert(!cl->ps.stats[STAT_GRAPPLE_FLIGHT] && !(cl->ps.pmove.pm_flags & PMF_GRAPPLING));
            assert(!cl->campaign_ultimate_end && !cl->campaign_radio);
            if (version == 11)
            {
                edict_t *p = &g_edicts[i + 1];
                assert(p->waterlevel == 3 && cl->old_waterlevel == 3);
                assert(p->air_finished == level.time + 14 + i);
            }
        }
    }
    unlink(path);
    coop->value = 0;
    puts("Campaign v9/v10 migration and v11 save round trip passed for two seats");
}

static void test_campaign_effects(void)
{
    reset();
    coop->value = 1;
    PP_Weapon_Init();
    strcpy(level.mapname, "pp_sandbox_assault");
    edict_t *p = &g_edicts[1], *other = &g_edicts[2];
    gclient_t *cl = p->client;
    campaign_progress_t *kit = &cl->campaign;
    Campaign_InitClient(cl);
    Campaign_InitClient(other->client);
    assert(kit->slots == 2 && kit->ultimate == ULT_HARD_SHELL);
    assert(Campaign_Rank(p, CP_MEDIC) == 1);
    gitem_t *ammo = FindItem("Light Bullets");
    edict_t box = {.item = ammo, .count = 20};
    gitem_t *health = FindItem("Health");
    edict_t medkit = {.item = health, .count = 10};
    assert(health && ammo);
    int *stock = &cl->pers.inventory[ITEM_INDEX(ammo)];
    float base = PP_Weapon_GetParams(WEAP_PP_PISTOL)->hitscan.spread_base;
    for (int rank = 1; rank <= 3; rank++)
    {
        kit->rank[CP_MEDIC] = kit->rank[CP_CRACKSHOT] = kit->rank[CP_SCAVENGER] = rank;
        kit->equipped[1] = CP_CRACKSHOT;
        assert(fabsf(PP_Weapon_GetSpreadMultiplier(p, WEAP_PP_PISTOL) - base * (1 - .1f * rank)) < .001f);
        cl->base.mode = BASE_RUN;
        assert(!Campaign_Rank(p, CP_MEDIC) && PP_Weapon_GetSpreadMultiplier(p, WEAP_PP_PISTOL) == base);
        cl->base.mode = BASE_IDLE;
        p->health = 50;
        assert(health->pickup(&medkit, p) && p->health == 60 + 2 * rank);
        kit->equipped[1] = CP_SCAVENGER;
        *stock = 0;
        assert(ammo->pickup(&box, p) && *stock == 20 + 4 * rank);
    }
    box.spawnflags = DROPPED_ITEM;
    assert(ammo->pickup(&box, p) && *stock == 52);
    *stock = 145;
    assert(ammo->pickup(&box, p) && *stock == 150);
    kit->equipped[1] = CP_SALVAGE;
    kit->rank[CP_SALVAGE] = 3;
    edict_t *enemy = G_Spawn();
    enemy->svflags = SVF_MONSTER;
    enemy->classname = "monster_soldier";
    enemy->die = test_monster_die;
    Killed(enemy, p, p, 50, vec3_origin);
    Killed(enemy, p, p, 50, vec3_origin);
    assert(QM_ArmorPoints(p) == 3 && kit->charge == 5 && other->client->campaign.charge == 3);
    Campaign_Objective();
    assert(kit->charge == 25 && other->client->campaign.charge == 23);
    kit->equipped[1] = CP_THERMAL;
    kit->rank[CP_THERMAL] = 2;
    G_SetStats(p);
    assert(!PP_ThermalRange(cl->ps.stats));
    cl->weapon_state.ads_active = true;
    G_SetStats(p);
    G_SetStats(other);
    assert(PP_ThermalRange(cl->ps.stats) == 384 && !PP_ThermalRange(other->client->ps.stats));
    cl->resp.spectator = true;
    assert(!Campaign_Rank(p, CP_THERMAL));
    cl->resp.spectator = false;
    deathmatch->value = 1;
    assert(!Campaign_Rank(p, CP_THERMAL));
    deathmatch->value = 0;
    level.changemap = "pp_swing_extraction";
    Campaign_Complete(cl);
    Campaign_Complete(cl);
    assert(kit->slots == 3 && kit->equipped[1] == CP_THERMAL);

    sv_rollspeed = sv_rollangle = run_pitch = run_roll = &zero;
    bob_pitch = bob_roll = bob_up = gun_x = gun_y = gun_z = g_footsteps = &zero;
    p->s.modelindex = 255;
    p->flags |= FL_NOTARGET;
    p->takedamage = DAMAGE_YES;
    p->pain = player_pain;
    skill = &zero;
    gi.WritePosition = gi.WriteDir = zombie_write_vec;
    gi.multicast = multicast;
    cl->pers.inventory[ArmorIndex(p)] = 0;
    cl->pers.weapon = FindItem("Pistol");
    kit->equipped[1] = CP_DIVER;
    for (int rank = 1; rank <= 3; ++rank)
    {
        kit->rank[CP_DIVER] = rank;
        p->waterlevel = 2;
        p->watertype = CONTENTS_WATER;
        ClientEndServerFrame(p);
        assert(p->air_finished == level.time + 12);
        p->waterlevel = 3;
        ClientEndServerFrame(p);
        assert(p->air_finished == level.time + 12 * (1 + rank));
        float air = p->air_finished;
        int hp = p->health;
        level.time += rank == 3 ? 90 : 10;
        level.framenum = (int)(level.time * 10);
        ClientEndServerFrame(p);
        assert(p->health == hp);
        assert(rank == 3 ? p->air_finished > level.time : p->air_finished == air);
    }
    int hp = p->health;
    p->watertype = CONTENTS_SLIME;
    ClientEndServerFrame(p);
    assert(p->health < hp);
    coop->value = 0;
    puts("Campaign perk effects, pickup caps, kill rewards, viewer and mode isolation passed");
}
