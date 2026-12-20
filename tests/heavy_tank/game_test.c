#include "../../src/game/header/local.h"
#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <unistd.h>
#include "../tagged_alloc.h"

extern void SP_monster_plastic_tank(edict_t *self);
extern void M_MoveFrame(edict_t *self);

#include "../vehicle_objectives/targets.h"

static cvar_t zero, one, max_clients, gravity;
static int blocked_sight, blocked_shots, shot_traces, links;
static qboolean vehicle_floor;
static edict_t *bullet_target;
static int driver_deaths;
static char models[64][MAX_QPATH];
static int model_count;

static float angle_difference(float a, float b)
{
    return fmodf(a - b + 540, 360) - 180;
}

static int model_index(char *name)
{
    int i;
    for (i = 1; i <= model_count; i++)
        if (!strcmp(models[i], name)) return i;
    assert(model_count + 1 < 64);
    snprintf(models[++model_count], MAX_QPATH, "%s", name);
    return model_count;
}

static void config_string(int index, char *value) { (void)index; (void)value; }

static int sound_index(char *name) { (void)name; return 1; }
static void sound_effect(edict_t *ent, int channel, int index,
        float volume, float attenuation, float offset)
{
    (void)ent; (void)channel; (void)index;
    (void)volume; (void)attenuation; (void)offset;
}

static void link_entity(edict_t *ent)
{
    links++;
    ent->linkcount++;
    VectorAdd(ent->s.origin, ent->mins, ent->absmin);
    VectorAdd(ent->s.origin, ent->maxs, ent->absmax);
    VectorSubtract(ent->maxs, ent->mins, ent->size);
}

static void unlink_entity(edict_t *ent) { (void)ent; }
static int box_edicts(vec3_t mins, vec3_t maxs, edict_t **list,
        int maxcount, int areatype)
{
    (void)mins; (void)maxs; (void)list; (void)maxcount; (void)areatype;
    return 0;
}

static trace_t trace_world(vec3_t start, vec3_t mins, vec3_t maxs,
        vec3_t end, edict_t *passent, int mask)
{
    trace_t trace = {0};
    (void)start; (void)mins; (void)maxs; (void)passent;
    trace.fraction = 1;
    trace.plane.normal[2] = 1;
    VectorCopy(end, trace.endpos);
    if (mask == MASK_SHOT) shot_traces++;
    if ((blocked_sight && mask == MASK_OPAQUE) ||
            (blocked_shots && mask == MASK_SHOT))
    {
        trace.fraction = 0.5f;
        trace.ent = &g_edicts[0];
    }
    else if (vehicle_floor && mins && start[2] + mins[2] >= 0 && end[2] + mins[2] < 0)
    {
        vec3_t distance;
        VectorSubtract(end, start, distance);
        trace.fraction = (start[2] + mins[2]) / (start[2] - end[2]);
        VectorMA(start, trace.fraction, distance, trace.endpos);
        trace.ent = &g_edicts[0];
    }
    else if (bullet_target && (mask & MASK_SHOT) == MASK_SHOT && fabsf(end[0] - start[0]) > 4000)
    {
        trace.fraction = 0.1f;
        trace.ent = bullet_target;
    }
    return trace;
}

static int point_contents(vec3_t point) { return vehicle_floor && point[2] < 0 ? CONTENTS_SOLID : 0; }
static void write_byte(int value) { (void)value; }
static void write_short(int value) { (void)value; }
static void write_vector(vec3_t value) { (void)value; }
static void multicast(vec3_t point, multicast_t destination)
{
    (void)point; (void)destination;
}
static void debug_print(const char *fmt, ...) { (void)fmt; }
static YQ2_ATTR_NORETURN void error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    abort();
}

static edict_t *spawn_tank(int spawnflags)
{
    edict_t *tank = &g_edicts[2], *enemy = &g_edicts[1];
    memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
    memset(&level, 0, sizeof(level));
    memset(&st, 0, sizeof(st));
    memset(game.clients, 0, game.maxclients * sizeof(*game.clients));
    blocked_sight = blocked_shots = shot_traces = links = 0;
    level.time = 10;
    globals.num_edicts = 3;
    g_edicts[0].inuse = true;
    g_edicts[0].solid = SOLID_BSP;
    enemy->inuse = true;
    enemy->health = 100;
    enemy->classname = "player";
    enemy->viewheight = 22;
    enemy->light_level = 128;
    enemy->client = &game.clients[0];
    VectorSet(enemy->s.origin, 512, 0, 24);
    tank->inuse = true;
    tank->classname = "monster_plastic_tank";
    tank->spawnflags = spawnflags;
    if (spawnflags & 2) tank->targetname = "tank_trigger";
    VectorSet(tank->s.origin, 0, 0, 24);
    SP_monster_plastic_tank(tank);
    tank->enemy = tank->goalentity = enemy;
    tank->groundentity = &g_edicts[0];
    return tank;
}

static edict_t *new_tank(void) { return spawn_tank(0); }

static edict_t *turret_of(edict_t *tank)
{
    int i;
    for (i = 3; i < globals.num_edicts; i++)
    {
        edict_t *ent = &g_edicts[i];
        if (ent->inuse && ent->owner == tank && ent->think &&
                (!ent->classname || strcmp(ent->classname, "rocket")))
            return ent;
    }
    return NULL;
}

static edict_t *last_rocket(void)
{
    int i;
    edict_t *rocket = NULL;
    for (i = 3; i < globals.num_edicts; i++)
        if (g_edicts[i].inuse && g_edicts[i].classname &&
                !strcmp(g_edicts[i].classname, "rocket"))
            rocket = &g_edicts[i];
    return rocket;
}

static int rockets(void)
{
    int i, count = 0;
    for (i = 3; i < globals.num_edicts; i++)
        if (g_edicts[i].inuse && g_edicts[i].classname &&
                !strcmp(g_edicts[i].classname, "rocket")) count++;
    return count;
}

static void turret_tick(edict_t *tank)
{
    edict_t *turret = turret_of(tank);
    level.framenum++;
    level.time = 10 + level.framenum * FRAMETIME;
    if (turret) turret->think(turret);
}

static void tick(edict_t *tank)
{
    turret_tick(tank);
    M_MoveFrame(tank);
}

static void align_turret(edict_t *tank)
{
    int i;
    for (i = 0; i < 30; i++) turret_tick(tank);
}

static void begin_attack(edict_t *tank)
{
    tank->monsterinfo.attack(tank);
    tank->s.frame = -1;
}

static void test_spawn_and_slow_motion(void)
{
    edict_t *tank = new_tank(), *turret = turret_of(tank);
    int i;
    assert(tank->inuse && tank->health >= 500 && tank->mass >= 500);
    assert(tank->solid == SOLID_BBOX && tank->movetype == MOVETYPE_STEP);
    assert(tank->mins[0] == -56 && tank->mins[1] == -42 && tank->mins[2] == -24);
    assert(tank->maxs[0] == 56 && tank->maxs[1] == 42 && tank->maxs[2] == 48);
    assert(tank->monsterinfo.stand && tank->monsterinfo.walk && tank->monsterinfo.run);
    assert(tank->monsterinfo.attack && tank->monsterinfo.checkattack && tank->pain && tank->die);
    assert(tank->svflags & SVF_MONSTER);
    assert(tank->s.renderfx & RF_PP_ENEMY_COLOR);
    assert(level.total_monsters == 1);
    assert(turret && turret->s.modelindex && turret->s.modelindex != tank->s.modelindex);
    assert(turret->solid == SOLID_NOT && !(turret->svflags & SVF_MONSTER));
    assert(turret->s.origin[0] == tank->s.origin[0]);
    assert(turret->s.origin[1] == tank->s.origin[1]);
    assert(turret->s.origin[2] == tank->s.origin[2] + 24);
    turret_tick(tank);
    assert(turret->s.renderfx & RF_PP_ENEMY_COLOR);
    turret->s.renderfx |= RF_GLOW;
    tank->s.renderfx = (tank->s.renderfx & ~RF_PP_ENEMY_COLOR) | RF_PP_FRIENDLY_COLOR;
    turret_tick(tank);
    assert((turret->s.renderfx & RF_PP_FRIENDLY_COLOR) && !(turret->s.renderfx & RF_PP_ENEMY_COLOR));
    assert(turret->s.renderfx & RF_GLOW);
    tank->s.renderfx = (tank->s.renderfx & ~RF_PP_FRIENDLY_COLOR) | RF_PP_ENEMY_COLOR;
    turret_tick(tank);
    assert((turret->s.renderfx & RF_PP_ENEMY_COLOR) && !(turret->s.renderfx & RF_PP_FRIENDLY_COLOR));
    tank->monsterinfo.walk(tank);
    for (i = 0; i <= tank->monsterinfo.currentmove->lastframe -
            tank->monsterinfo.currentmove->firstframe; i++)
        assert(fabsf(tank->monsterinfo.currentmove->frame[i].dist) <= 4);
    tank->monsterinfo.run(tank);
    for (i = 0; i <= tank->monsterinfo.currentmove->lastframe -
            tank->monsterinfo.currentmove->firstframe; i++)
        assert(fabsf(tank->monsterinfo.currentmove->frame[i].dist) <= 4);
}

static void test_independent_turret(void)
{
    edict_t *tank = new_tank(), *turret = turret_of(tank);
    float yaw;
    assert(turret);
    VectorSet(tank->enemy->s.origin, 0, 512, 128);
    yaw = tank->s.angles[YAW];
    turret_tick(tank);
    assert(turret->s.angles[YAW] > 0 && turret->s.angles[YAW] < 90);
    align_turret(tank);
    assert(fabsf(angle_difference(turret->s.angles[YAW], 90)) < 2);
    assert(fabsf(angle_difference(turret->s.angles[PITCH], 0)) > 2);
    assert(tank->s.angles[YAW] == yaw);
    VectorSet(tank->s.origin, 123, -78, 44);
    tank->s.angles[YAW] = 135;
    turret_tick(tank);
    assert(turret->s.origin[0] == 123 && turret->s.origin[1] == -78);
    assert(turret->s.origin[2] == 68);
    assert(tank->s.angles[YAW] == 135);
    assert(fabsf(angle_difference(turret->s.angles[YAW], 135)) > 10);
}

static void test_rocket_and_recovery(void)
{
    edict_t *tank = new_tank(), *rocket;
    vec3_t aim, direction, offset;
    mmove_t *attack;
    int i;
    float started, first_shot, second_shot = 0;
    align_turret(tank);
    assert(tank->monsterinfo.checkattack(tank));
    begin_attack(tank);
    started = level.time;
    attack = tank->monsterinfo.currentmove;
    for (i = 0; i < 40 && !last_rocket(); i++) tick(tank);
    rocket = last_rocket();
    first_shot = level.time;
    assert(first_shot - started >= .69f && first_shot - started <= .81f);
    assert(rocket && rocket->owner == tank);
    assert(!strcmp(models[rocket->s.modelindex], "models/objects/rocket/tris.md2"));
    assert(rocket->movetype == MOVETYPE_FLYMISSILE && rocket->s.effects & EF_ROCKET);
    assert(rocket->touch && rocket->think == G_FreeEdict);
    assert(rocket->dmg > 0 && rocket->radius_dmg > 0 && rocket->dmg_radius > 0);
    VectorCopy(tank->enemy->s.origin, aim);
    aim[2] += tank->enemy->viewheight;
    VectorSubtract(aim, rocket->s.origin, aim);
    VectorNormalize(aim);
    VectorCopy(rocket->velocity, direction);
    assert(VectorNormalize(direction) >= 300);
    assert(DotProduct(aim, direction) > .98f);
    VectorSubtract(rocket->s.origin, tank->s.origin, offset);
    assert(offset[0] > tank->maxs[0]);
    assert(shot_traces > 0);
    tank->monsterinfo.aiflags |= AI_STAND_GROUND;
    for (i = 0; i < 60 && tank->monsterinfo.currentmove == attack; i++)
    {
        tick(tank);
        if (rockets() == 2 && !second_shot) second_shot = level.time;
    }
    assert(rockets() == 2);
    assert(second_shot - first_shot >= .49f && second_shot - first_shot <= .61f);
    assert(level.time - second_shot >= 1.99f);
    assert(tank->monsterinfo.currentmove != attack);
    assert(tank->monsterinfo.attack_finished > level.time);
    assert(!tank->monsterinfo.checkattack(tank));
}

static void test_ai_acquisition_and_independent_fire(void)
{
    edict_t *tank = new_tank();
    int i;
    /* Start through the real walkmonster initializer and sight acquisition. */
    tank->think(tank);
    tank->enemy = tank->goalentity = NULL;
    level.sight_client = &g_edicts[1];
    level.sight_entity_framenum = level.sound_entity_framenum =
        level.sound2_entity_framenum = -10;
    tick(tank);
    assert(tank->enemy == &g_edicts[1] && tank->goalentity == tank->enemy);
    for (i = 0; i < 50 && !rockets(); i++) tick(tank);
    assert(rockets() > 0);

    tank = new_tank();
    align_turret(tank);
    tank->s.angles[YAW] = 180;
    tank->monsterinfo.run(tank);
    /* Enter through ai_run/checkattack, not a direct attack call. */
    tick(tank);
    for (i = 0; i < 20 && !rockets(); i++) tick(tank);
    assert(rockets() > 0);
    assert(fabsf(angle_difference(tank->s.angles[YAW], 0)) > 90);
    assert(last_rocket()->velocity[0] > 500);
}

static void test_triggered_visibility_and_owner_reuse(void)
{
    edict_t *tank = spawn_tank(2), *turret = turret_of(tank), *replacement;
    assert(turret->svflags & SVF_NOCLIENT);
    tank->think(tank);
    turret_tick(tank);
    assert(tank->svflags & SVF_NOCLIENT);
    assert(turret->svflags & SVF_NOCLIENT);
    assert(tank->solid == SOLID_NOT && tank->nextthink == 0);
    tank->use(tank, &g_edicts[1], &g_edicts[1]);
    assert(tank->svflags & SVF_NOCLIENT);
    tank->think(tank);
    turret_tick(tank);
    assert(!(tank->svflags & SVF_NOCLIENT));
    assert(!(turret->svflags & SVF_NOCLIENT));
    assert(tank->solid == SOLID_BBOX && tank->enemy == &g_edicts[1]);

    tank = new_tank();
    turret = turret_of(tank);
    G_FreeEdict(tank);
    /* Reusing the owner's address for a new tank must not adopt its old child. */
    tank->inuse = true;
    tank->classname = "monster_plastic_tank";
    tank->health = 650;
    replacement = G_Spawn();
    replacement->owner = tank;
    tank->chain = replacement;
    turret->think(turret);
    assert(!turret->inuse && replacement->inuse);
    assert(tank->chain == replacement);

    deathmatch = &one;
    memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
    memset(&level, 0, sizeof(level));
    globals.num_edicts = game.maxclients + BODY_QUEUE_SIZE + 2;
    tank = &g_edicts[globals.num_edicts - 1];
    tank->inuse = true;
    tank->classname = "monster_plastic_tank";
    SP_monster_plastic_tank(tank);
    assert(!tank->inuse && !turret_of(tank));
    assert(level.total_monsters == 0);
    deathmatch = &zero;
}

static void test_attack_guards(void)
{
    int state, i;
    for (state = 0; state < 9; state++)
    {
        edict_t *tank = new_tank();
        align_turret(tank);
        switch (state)
        {
            case 0: blocked_sight = 1; break;
            case 1: blocked_shots = 1; break;
            case 2: tank->enemy->health = 0; break;
            case 3: tank->enemy->inuse = false; break;
            case 4: tank->enemy = NULL; break;
            case 5: tank->monsterinfo.attack_finished = level.time + 10; break;
            case 6: tank->health = 0; tank->deadflag = DEAD_DEAD; break;
            case 7: tank->enemy->s.origin[0] = 100; break;
            case 8: tank->enemy->s.origin[0] = 2500; break;
        }
        assert(!tank->monsterinfo.checkattack(tank));
        begin_attack(tank);
        /* Direct attack callbacks must also respect the same safety guards. */
        for (i = 0; i < 15; i++) tick(tank);
        assert(rockets() == 0);
    }
    /* A barrier appearing after windup must prevent a shot from the muzzle. */
    {
        edict_t *tank = new_tank();
        align_turret(tank);
        begin_attack(tank);
        blocked_shots = 1;
        for (i = 0; i < 15; i++) tick(tank);
        assert(rockets() == 0);
    }
}

static void test_damage_and_cleanup(void)
{
    edict_t *tank = new_tank(), *turret = turret_of(tank);
    int health = tank->health, i;
    vec3_t direction = {1, 0, 0};
    T_Damage(tank, tank->enemy, tank->enemy, direction, tank->s.origin,
            vec3_origin, 25, 0, DAMAGE_NO_ARMOR, MOD_BLASTER);
    assert(tank->health == health - 25);
    T_Damage(tank, tank->enemy, tank->enemy, direction, tank->s.origin,
            vec3_origin, health + 100, 0, DAMAGE_NO_ARMOR, MOD_ROCKET);
    assert(!tank->inuse || (tank->health <= 0 && tank->deadflag == DEAD_DEAD));
    assert(level.killed_monsters == 1);
    assert(!turret->inuse);
    for (i = 0; i < 20 && tank->inuse && tank->monsterinfo.currentmove; i++) tick(tank);
    assert(rockets() == 0);
    tank = new_tank();
    turret = turret_of(tank);
    G_FreeEdict(tank);
    turret_tick(tank);
    /* A parent removed by a map target or administrative command cannot leak. */
    if (turret->inuse && turret->think) turret->think(turret);
    assert(!turret->inuse);
}

static void save_and_restore(const char *filename, edict_t *tank)
{
    edict_t *turret = turret_of(tank);
    ptrdiff_t turret_number = turret - g_edicts;
    mmove_t *move = tank->monsterinfo.currentmove;
    void (*attack)(edict_t *) = tank->monsterinfo.attack;
    void (*think)(edict_t *) = turret->think;
    WriteLevel(filename);
    ReadLevel(filename);
    tank = &g_edicts[2];
    turret = &g_edicts[turret_number];
    assert(tank->monsterinfo.currentmove == move);
    assert(tank->monsterinfo.attack == attack);
    assert(tank->monsterinfo.checkattack && tank->pain && tank->die);
    assert(tank->enemy == &g_edicts[1]);
    assert(turret_of(tank) == turret && turret->think == think);
    assert(turret->owner == tank);
}

static void test_savegame(const char *filename)
{
    edict_t *tank = new_tank();
    int i;
    save_and_restore(filename, tank);
    tank->monsterinfo.walk(tank);
    save_and_restore(filename, tank);
    tank->monsterinfo.run(tank);
    save_and_restore(filename, tank);
    align_turret(tank);
    begin_attack(tank);
    save_and_restore(filename, tank);
    for (i = 0; i < 40 && !rockets(); i++) tick(tank);
    assert(rockets() > 0);
    save_and_restore(filename, tank);
    unlink(filename);
}

static void test_death_objective_after_attack(const char *filename)
{
    int delayed, saved;
    for (delayed = 0; delayed < 2; delayed++)
    for (saved = 0; saved < 2; saved++)
    {
        edict_t *tank = new_tank(), *gate = objective_gate(tank), *use;
        ptrdiff_t gate_number = gate - g_edicts;
        vec3_t direction = {1, 0, 0};
        float authored_delay = delayed ? 3 : 0;
        level.time = 120; /* Reproduce a kill well into a mission, after aiming. */
        tank->delay = authored_delay;
        begin_attack(tank);
        if (saved)
        {
            save_and_restore(filename, tank);
            tank = &g_edicts[2];
            gate = &g_edicts[gate_number];
        }
        T_Damage(tank, tank->enemy, tank->enemy, direction, tank->s.origin,
                vec3_origin, tank->health + 100, 0, DAMAGE_NO_ARMOR, MOD_ROCKET);
        use = G_Find(NULL, FOFS(classname), "DelayedUse");
        if (delayed)
        {
            assert(gate->moveinfo.state == OBJECTIVE_GATE_BOTTOM);
            assert(use && fabsf(use->nextthink - (level.time + authored_delay)) < .001f);
            level.time = use->nextthink;
            use->think(use);
        }
        else
            assert(!use);
        assert_objective_opens(gate);
    }
    unlink(filename);
}

static void record_driver_death(edict_t *player, edict_t *inflictor, edict_t *attacker,
        int damage, vec3_t point)
{
    (void)attacker; (void)damage; (void)point;
    assert(!player->client->tank && !player->owner && !inflictor->activator);
    assert((meansOfDeath & ~MOD_FRIENDLY_FIRE) == MOD_TANK_DESTROYED);
    driver_deaths++;
}

static edict_t *spawn_drivable_tank(edict_t *player)
{
    edict_t *tank = G_Spawn();
    vehicle_floor = true;
    tank->classname = "pp_vehicle_tank";
    VectorSet(tank->s.origin, 0, 0, 24);
    SP_pp_vehicle_tank(tank);
    assert(tank->groundentity == &g_edicts[0]);
    player->movetype = MOVETYPE_WALK;
    player->solid = SOLID_BBOX;
    VectorSet(player->s.origin, -100, 0, 24);
    return tank;
}

extern trace_t trace_box(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end,
                         vec3_t lower, vec3_t upper, int mask);
static struct { vec3_t lower, upper; } terrain[4];
static int terrain_count;

static void add_box(float x, float y, float z, float x2, float y2, float z2)
{
    assert(terrain_count < ARRLEN(terrain));
    VectorSet(terrain[terrain_count].lower, x, y, z);
    VectorSet(terrain[terrain_count].upper, x2, y2, z2);
    terrain_count++;
}

static trace_t trace_terrain(vec3_t start, vec3_t mins, vec3_t maxs,
                             vec3_t end, edict_t *passent, int mask)
{
    trace_t best = {.fraction = 1};
    VectorCopy(end, best.endpos);
    assert(passent && mask == MASK_PLAYERSOLID);
    for (int i = 0; i < terrain_count; ++i)
    {
        trace_t hit = trace_box(start, mins, maxs, end, terrain[i].lower, terrain[i].upper, mask);
        assert(!hit.startsolid && !hit.allsolid);
        if (hit.fraction < best.fraction)
        {
            best = hit;
            best.ent = &g_edicts[0];
        }
    }
    return best;
}

static edict_t *board_for_terrain(float yaw)
{
    gi.trace = trace_world;
    edict_t *driver = new_tank()->enemy;
    edict_t *tank = spawn_drivable_tank(driver);
    usercmd_t cmd = {.buttons = BUTTON_USE, .msec = 100};
    assert(PP_Tank_ClientThink(driver, &cmd));
    tank->s.angles[YAW] = yaw;
    /* The real BSP sweep stops a small distance above the floor. */
    tank->s.origin[2] += 0.03125f;
    terrain_count = 0;
    gi.trace = trace_terrain;
    return tank;
}

static void test_tank_terrain(void)
{
    usercmd_t cmd = {.msec = 100, .forwardmove = 200};
    edict_t *tank = board_for_terrain(45);
    add_box(-512, -512, -256, 512, 512, 0);
    add_box(96, -512, 0, 128, 512, 128);
    for (int i = 0; i < 10; i++)
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
    /* A 112-wide hull should slide along the wall without entering it. */
    assert(tank->s.origin[0] > 39 && tank->s.origin[0] <= 40);
    assert(tank->s.origin[1] > 90 && tank->moveinfo.current_speed == 176);
    add_box(-512, 176, 0, 512, 208, 128);
    for (int i = 0; i < 4; i++)
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
    assert(tank->s.origin[1] > 119 && tank->s.origin[1] <= 120);
    assert(!tank->moveinfo.current_speed);
    cmd.forwardmove = -200;
    assert(PP_Tank_ClientThink(tank->activator, &cmd));
    assert(tank->s.origin[0] < 39 && tank->s.origin[1] < 119);

    cmd.forwardmove = 200;
    tank = board_for_terrain(0);
    add_box(-512, -512, -256, 512, 512, 0);
    add_box(96, -512, 0, 144, 512, 20);
    add_box(-512, -512, 94, 512, 512, 128);
    for (int i = 0; i < 6; i++)
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
    assert(tank->s.origin[0] > 65 && fabsf(tank->s.origin[2] - 44) < 0.1f);
    for (int i = 0; i < 9; i++)
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
    assert(tank->s.origin[0] > 200 && fabsf(tank->s.origin[2] - 24) < 0.1f);
    assert(tank->groundentity == g_edicts);

    tank = board_for_terrain(0);
    add_box(-512, -512, -256, 512, 512, 0);
    add_box(96, -512, 0, 144, 512, 24);
    for (int i = 0; i < 6; i++)
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
    assert(tank->s.origin[0] > 65 && fabsf(tank->s.origin[2] - 48) < 0.1f);

    /* A tall step and insufficient overhead clearance both stop the hull. */
    for (int low = 0; low <= 1; low++)
    {
        tank = board_for_terrain(0);
        add_box(-512, -512, -256, 512, 512, 0);
        add_box(96, -512, 0, 144, 512, low ? 20 : 32);
        if (low) add_box(-512, -512, 88, 512, 512, 128);
        for (int i = 0; i < 8; i++)
            assert(PP_Tank_ClientThink(tank->activator, &cmd));
        assert(tank->s.origin[0] > 39 && tank->s.origin[0] <= 40);
        assert(tank->groundentity && !tank->moveinfo.current_speed);
    }

    /* Allow an overhang, leave the edge, then land without driver input.
     * Run forward and reverse at both standard and higher server rates. */
    float saved_time = g_frametime;
    for (int direction = -1; direction <= 1; direction += 2)
    for (int rate = 10; rate <= 40; rate *= 4)
    {
        g_frametime = 1.0f / rate;
        tank = board_for_terrain(0);
        add_box(-512, -512, -256, 512, 512, -128);
        add_box(direction > 0 ? -512 : -24, -512, -128, direction > 0 ? 24 : 512, 512, 0);
        cmd.forwardmove = direction * 200;
        cmd.sidemove = 0;
        for (int i = 0; i < 16 && tank->groundentity; i++)
        {
            assert(PP_Tank_ClientThink(tank->activator, &cmd));
            if (direction * tank->s.origin[0] < 80)
                assert(tank->groundentity);
        }
        assert(!tank->groundentity && direction * tank->s.origin[0] >= 80);
        float takeoff = tank->s.origin[0];
        assert(direction * tank->velocity[0] > 90);
        cmd.sidemove = 200;
        cmd.forwardmove = -cmd.forwardmove;
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
        assert(tank->s.origin[0] == takeoff && !tank->s.angles[YAW]);
        for (int i = 0; i < rate && !tank->groundentity; i++)
        {
            G_RunEntity(tank);
            assert(tank->s.origin[2] < 24);
            assert(VectorCompare(tank->s.origin, tank->activator->s.origin));
            assert(fabsf(turret_of(tank)->s.origin[2] - tank->s.origin[2] - PP_TANK_TURRET_HEIGHT) < 0.01f);
        }
        assert(tank->groundentity == g_edicts && fabsf(tank->s.origin[2] + 104) < 0.1f);
        assert(direction * (tank->s.origin[0] - takeoff) > 40);
        assert(VectorCompare(tank->velocity, vec3_origin));
        float landed = tank->s.origin[0];
        cmd.sidemove = 0;
        cmd.forwardmove = direction * 200;
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
        assert(direction * (tank->s.origin[0] - landed) > 8);
    }
    /* A wall during the fall stops horizontal motion but not gravity. */
    tank = board_for_terrain(0);
    add_box(-512, -512, -256, 512, 512, -128);
    add_box(-512, -512, -128, 24, 512, 0);
    add_box(176, -512, -128, 208, 512, 128);
    for (int i = 0; i < 12 && tank->groundentity; i++)
        assert(PP_Tank_ClientThink(tank->activator, &cmd));
    assert(!tank->groundentity);
    for (int i = 0; i < 40 && !tank->groundentity; i++)
        G_RunEntity(tank);
    assert(tank->s.origin[0] > 119 && tank->s.origin[0] <= 120);
    assert(tank->groundentity == g_edicts && fabsf(tank->s.origin[2] + 104) < 0.1f);
    assert(!tank->moveinfo.current_speed);
    g_frametime = saved_time;
    gi.trace = trace_world;
    vehicle_floor = false;
    puts("Tank sliding, corners, steps, headroom, cliffs, airborne momentum and landing passed");
}

static void test_tank_timeout(void)
{
    edict_t *player = new_tank()->enemy;
    edict_t *tank = spawn_drivable_tank(player), *turret = turret_of(tank);
    usercmd_t use = {.buttons = BUTTON_USE, .msec = 100};
    level.time = 120;
    G_RunEntity(tank);
    assert(tank->inuse && !tank->vehicle_expires);
    assert(PP_Tank_ClientThink(player, &use));
    assert(tank->vehicle_expires == 150);
    level.time = 140;
    PP_Tank_ReleaseDriver(player);
    player->client->buttons = 0;
    level.time = 170;
    G_RunEntity(tank);
    assert(tank->inuse && !tank->activator);
    assert(PP_Tank_ClientThink(player, &use));
    assert(tank->vehicle_expires == 180);
    level.time = 179.875f;
    G_RunEntity(tank);
    assert(tank->inuse && tank->health == 800 && player->client->tank == tank);
    player->client->pers.selected_item = -1;
    G_SetStats(player);
    assert(player->client->ps.stats[STAT_VEHICLE_SECONDS] == 1);
    assert(player->client->ps.stats[STAT_HEALTH] == 800);
    level.time = 180;
    G_RunEntity(tank);
    assert(!tank->inuse && !turret->inuse && !player->client->tank && !player->owner);
    assert(player->health == 100 && player->solid == SOLID_BBOX && player->takedamage == DAMAGE_AIM);
    assert(player->client->ps.pmove.pm_type == PM_NORMAL && player->velocity[2] > 0);
    assert(player->client->ps.pmove.velocity[2] == player->velocity[2] * 8);
    vehicle_floor = false;
    puts("Tank first boarding, re-entry, countdown and timed ejection passed");
}

static void test_drivable_tank(const char *filename)
{
    edict_t *enemy = new_tank(), *player = enemy->enemy, *tank = spawn_drivable_tank(player);
    int tank_number = tank - g_edicts;
    edict_t *turret = turret_of(tank);
    usercmd_t input = {.buttons = BUTTON_USE, .msec = 100};

    assert(PP_Tank_ClientThink(player, &input));
    assert(tank->activator == player && player->client->tank == tank && player->owner == tank);
    assert(player->client->ps.pmove.pm_type == PM_VEHICLE);
    assert(player->client->ps.stats[STAT_TANK_TURRET] == turret - g_edicts);
    assert(player->client->ps.stats[STAT_TANK_HUD] == TANK_HUD_HINT);
    level.framenum += 60;
    PP_Tank_DriverView(player);
    assert(!player->client->ps.stats[STAT_TANK_HUD]);
    assert(tank->s.renderfx & RF_PP_PLAYER_COLOR);
    assert(turret && (turret->s.renderfx & RF_PP_PLAYER_COLOR));

    input.buttons = 0;
    input.forwardmove = 200;
    input.angles[YAW] = ANGLE2SHORT(30);
    assert(PP_Tank_ClientThink(player, &input));
    assert(tank->s.origin[0] > 0 && fabsf(tank->s.origin[1]) < 0.01f);
    assert(fabsf(angle_difference(tank->s.angles[YAW], 0)) < 0.01f);
    assert(fabsf(angle_difference(turret->s.angles[YAW], 30)) < 0.01f);
    input.sidemove = 18;
    for (int step = 0; step < 4; step++)
        assert(PP_Tank_ClientThink(player, &input));
    assert(fabsf(angle_difference(tank->s.angles[YAW], 0)) < 0.01f);
    assert(tank->moveinfo.current_speed == 176);
    input.forwardmove = 18;
    for (int step = 0; step < 3; step++)
        assert(PP_Tank_ClientThink(player, &input));
    assert(tank->moveinfo.current_speed == 0);
    input.forwardmove = 0;
    input.sidemove = 200;
    assert(PP_Tank_ClientThink(player, &input));
    assert(fabsf(angle_difference(tank->s.angles[YAW], 0)) > 12);
    assert(fabsf(angle_difference(turret->s.angles[YAW], 30)) < 0.01f);

    input.sidemove = 0;
    input.buttons = BUTTON_ATTACK;
    assert(PP_Tank_ClientThink(player, &input));
    assert(rockets() == 1 && last_rocket()->owner == tank && last_rocket()->activator == player);
    assert(PP_Tank_ClientThink(player, &input) && rockets() == 1);
    assert(player->client->ps.stats[STAT_TANK_HUD] == 100);
    bullet_target = enemy;
    int enemy_health = enemy->health;
    input.buttons = BUTTON_ADS;
    assert(PP_Tank_ClientThink(player, &input));
    assert(enemy->health < enemy_health);
    bullet_target = NULL;

    WriteLevel(filename);
    ReadLevel(filename);
    tank = &g_edicts[tank_number];
    assert(player->client->tank == tank && tank->activator == player);
    assert(tank->think && tank->die && turret_of(tank));
    assert(turret_of(tank)->s.renderfx & RF_PP_PLAYER_COLOR);

    input.buttons = BUTTON_USE;
    assert(PP_Tank_ClientThink(player, &input));
    assert(!player->client->tank && player->solid == SOLID_BBOX);
    assert(!player->client->ps.stats[STAT_TANK_HUD] && !player->client->ps.stats[STAT_TANK_TURRET]);
    assert(!(tank->s.renderfx & RF_PP_PLAYER_COLOR));
    assert(fabsf(player->s.origin[0] - tank->s.origin[0]) >= 72 ||
           fabsf(player->s.origin[1] - tank->s.origin[1]) >= 72);

    input.buttons = 0;
    assert(!PP_Tank_ClientThink(player, &input));
    player->client->buttons = 0;
    input.buttons = BUTTON_USE;
    assert(PP_Tank_ClientThink(player, &input));
    assert(!(player->client->ps.stats[STAT_TANK_HUD] & TANK_HUD_HINT));
    player->die = record_driver_death;
    int tank_health = tank->health;
    T_Damage(tank, enemy, enemy, vec3_origin, tank->s.origin, vec3_origin,
            1, 0, DAMAGE_NO_ARMOR, MOD_ROCKET);
    assert(tank->health == tank_health - 1 && player->health == 100 && !driver_deaths);
    T_Damage(tank, enemy, enemy, vec3_origin, tank->s.origin, vec3_origin,
            tank_health, 0, DAMAGE_NO_ARMOR, MOD_ROCKET);
    assert(driver_deaths == 1 && player->health <= 0 && !tank->inuse);

    vehicle_floor = false;
    unlink(filename);
}

static void record_jeep_driver_death(edict_t *player, edict_t *inflictor,
        edict_t *attacker, int damage, vec3_t point)
{
    (void)attacker; (void)damage; (void)point;
    assert(!player->client->jeep && !player->owner && !inflictor->activator);
    assert(meansOfDeath == MOD_JEEP_DESTROYED);
    driver_deaths++;
}

static void test_drivable_jeep(const char *filename)
{
    edict_t *enemy = new_tank(), *driver = enemy->enemy;
    edict_t *tank = spawn_drivable_tank(driver);
    edict_t *jeep = G_Spawn();
    int jeep_number = jeep - g_edicts;
    usercmd_t cmd = {.buttons = BUTTON_USE, .msec = 100};

    jeep->classname = "pp_vehicle_jeep";
    jeep->health = 175;
    VectorSet(driver->mins, -16, -16, -24);
    VectorSet(driver->maxs, 16, 16, 32);
    VectorSet(jeep->s.origin, -165, 0, 16);
    ED_CallSpawn(jeep);
    assert(jeep->health == 175 && jeep->max_health == 175);
    assert(jeep->s.modelindex == model_index("models/vehicles/plastic_jeep/tris.md2"));
    assert(PP_Tank_BoardingTarget(driver) == tank);
    assert(PP_GroundVehicleBoardingHint(driver) == LAYOUT_JEEP_BOARD);

    ClientThink(driver, &cmd);
    assert(driver->client->jeep == jeep && driver->owner == jeep && jeep->activator == driver);
    assert(!tank->activator && driver->solid == SOLID_NOT && driver->takedamage == DAMAGE_NO);
    assert(driver->client->ps.pmove.pm_type == PM_VEHICLE);
    assert((jeep->s.renderfx & RF_PP_PLAYER_COLOR) && jeep->s.skinnum == driver - g_edicts - 1);

    cmd.buttons = 0;
    cmd.forwardmove = 200;
    float start = jeep->s.origin[0];
    for (int i = 0; i < 5; i++)
    {
        ClientThink(driver, &cmd);
    }
    assert(jeep->s.origin[0] > start + 60);
    float yaw = jeep->s.angles[YAW];
    cmd.sidemove = 200;
    cmd.upmove = 200;
    for (int i = 0; i < 3; i++)
    {
        ClientThink(driver, &cmd);
    }
    assert(fabsf(angle_difference(jeep->s.angles[YAW], yaw)) > 20);

    WriteLevel(filename);
    ReadLevel(filename);
    jeep = &g_edicts[jeep_number];
    assert(driver->client->jeep == jeep && driver->owner == jeep && jeep->activator == driver);
    assert(jeep->think == PP_Jeep_Think && jeep->die == PP_Jeep_Die);
    assert(jeep->s.renderfx & RF_PP_PLAYER_COLOR);

    cmd.forwardmove = cmd.sidemove = cmd.upmove = 0;
    cmd.buttons = BUTTON_USE;
    ClientThink(driver, &cmd);
    assert(!driver->client->jeep && driver->solid == SOLID_BBOX && !jeep->activator);
    assert(!(jeep->s.renderfx & RF_PP_PLAYER_COLOR));

    driver->client->buttons = 0;
    assert(PP_Jeep_ClientThink(driver, &cmd));
    driver->die = record_jeep_driver_death;
    driver->flags |= FL_GODMODE;
    driver->client->invincible_framenum = level.framenum + 100;
    driver_deaths = 0;
    T_Damage(jeep, enemy, enemy, vec3_origin, jeep->s.origin, vec3_origin,
            30, 0, DAMAGE_NO_ARMOR, MOD_ROCKET);
    assert(jeep->health == 145 && driver->health == 100 && !driver_deaths);
    T_Damage(jeep, enemy, enemy, vec3_origin, jeep->s.origin, vec3_origin,
            145, 0, DAMAGE_NO_ARMOR, MOD_ROCKET);
    assert(!jeep->inuse && driver->health <= 0 && driver_deaths == 1);

    vehicle_floor = false;
    unlink(filename);
}

static void tick_drivable_tank(edict_t *tank)
{
    level.framenum++;
    level.time = 10 + level.framenum * FRAMETIME;
    tank->think(tank);
}

static void test_machine_gun_heat(const char *filename)
{
    edict_t *enemy = new_tank(), *player = enemy->enemy, *tank = spawn_drivable_tank(player);
    int tank_number = tank - g_edicts;
    int enemy_health = enemy->health = 2000;
    int heat;
    usercmd_t input = {.buttons = BUTTON_USE, .msec = 100};

    assert(PP_Tank_ClientThink(player, &input));
    assert(PP_Tank_MachineGunHeat(tank) == 0);
    input.buttons = BUTTON_ADS;
    bullet_target = enemy;
    blocked_shots = 1;
    assert(PP_Tank_ClientThink(player, &input));
    assert(enemy->health == enemy_health && PP_Tank_MachineGunHeat(tank) == 0);
    blocked_shots = 0;

    assert(PP_Tank_ClientThink(player, &input));
    assert(enemy->health < enemy_health && PP_Tank_MachineGunHeat(tank) == 2);
    enemy_health = enemy->health;
    assert(PP_Tank_ClientThink(player, &input));
    assert(enemy->health == enemy_health && PP_Tank_MachineGunHeat(tank) == 2);
    for (int shot = 2; shot <= 50; shot++)
    {
        tick_drivable_tank(tank);
        assert(PP_Tank_ClientThink(player, &input));
        assert(enemy->health < enemy_health);
        enemy_health = enemy->health;
        assert(PP_Tank_MachineGunHeat(tank) == (shot == 50 ? -100 : 2 * shot));
    }

    WriteLevel(filename);
    ReadLevel(filename);
    tank = &g_edicts[tank_number];
    assert(player->client->tank == tank && PP_Tank_MachineGunHeat(tank) == -100);

    tick_drivable_tank(tank);
    input.buttons = BUTTON_ATTACK | BUTTON_ADS;
    assert(PP_Tank_ClientThink(player, &input));
    assert(rockets() == 1 && last_rocket()->activator == player);
    assert(enemy->health == enemy_health && PP_Tank_MachineGunHeat(tank) == -100);

    input.buttons = BUTTON_ADS;
    heat = -100;
    for (int frame = 0; frame < 30 && heat < 0; frame++)
    {
        int previous_heat = heat;
        tick_drivable_tank(tank);
        heat = PP_Tank_MachineGunHeat(tank);
        assert(heat >= previous_heat);
        assert(PP_Tank_ClientThink(player, &input));
        if (heat < 0)
        {
            assert(enemy->health == enemy_health);
        }
    }
    assert(heat > 0 && heat <= 25);
    assert(enemy->health < enemy_health && PP_Tank_MachineGunHeat(tank) == heat + 2);

    heat = PP_Tank_MachineGunHeat(tank);
    input.buttons = BUTTON_USE;
    assert(PP_Tank_ClientThink(player, &input));
    assert(!player->client->tank && PP_Tank_MachineGunHeat(tank) == heat);
    for (int frame = 0; frame < 30; frame++)
    {
        tick_drivable_tank(tank);
    }
    assert(PP_Tank_MachineGunHeat(tank) == 0);

    bullet_target = NULL;
    vehicle_floor = false;
    unlink(filename);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    gi.configstring = config_string;
    gi.cvar = vehicle_cvar;
    gi.imageindex = model_index;
    gi.modelindex = model_index;
    gi.soundindex = sound_index;
    gi.sound = sound_effect;
    gi.linkentity = link_entity;
    gi.unlinkentity = unlink_entity;
    gi.BoxEdicts = box_edicts;
    gi.trace = trace_world;
    gi.pointcontents = point_contents;
    gi.WriteByte = write_byte;
    gi.WriteShort = write_short;
    gi.WritePosition = write_vector;
    gi.WriteDir = write_vector;
    gi.multicast = multicast;
    gi.TagMalloc = allocate;
    gi.FreeTags = free_tags;
    gi.dprintf = debug_print;
    gi.error = error;
    one.value = 1;
    deathmatch = coop = dmflags = skill = g_fix_triggered = g_monsterfootsteps = &zero;
    gravity.value = 800;
    sv_gravity = &gravity;
    max_clients.value = 1;
    maxclients = &max_clients;
    game.maxclients = 1;
    game.maxentities = 64;
    game.clients = allocate(game.maxclients * sizeof(*game.clients), TAG_GAME);
    g_edicts = allocate(game.maxentities * sizeof(*g_edicts), TAG_GAME);
    InitItems();
    SetItemNames();
    test_spawn_and_slow_motion();
    test_independent_turret();
    test_rocket_and_recovery();
    test_ai_acquisition_and_independent_fire();
    test_triggered_visibility_and_owner_reuse();
    test_attack_guards();
    test_damage_and_cleanup();
    test_savegame(argv[1]);
    test_death_objective_after_attack(argv[1]);
    test_tank_terrain();
    test_tank_timeout();
    test_drivable_tank(argv[1]);
    test_machine_gun_heat(argv[1]);
    test_drivable_jeep(argv[1]);
    puts("Tanks and jeep, boarding, driving, weapons, objectives, vehicle health and save/load passed");
    free_tags(TAG_LEVEL);
    free_tags(TAG_GAME);
    assert(!tag_blocks);
    return 0;
}
