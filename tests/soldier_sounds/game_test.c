#include "../../src/game/header/local.h"
#include <assert.h>
#include <stdarg.h>

extern void SP_monster_soldier_light(edict_t *self);
extern void SP_monster_soldier(edict_t *self);
extern void SP_monster_soldier_ss(edict_t *self);
extern void SP_monster_soldier_heavy(edict_t *self);
extern void SP_monster_soldier_rocket(edict_t *self);
extern void soldier_footstep(edict_t *self);
extern void soldier_cock(edict_t *self);
extern void soldier_idle(edict_t *self);
extern game_export_t *GetGameAPI(game_import_t *import);
extern mmove_t soldier_move_attack6, soldier_move_stand1, soldier_heavy_move_stand;

static cvar_t zero, one;
static char sound_names[128][MAX_QPATH];
static int sound_count, last_sound, last_channel, played;
static int previous_alert_phrase = -1;

/* A full RunFrame also registers the roster and server menu settings. */
static cvar_t *cvar(const char *name, const char *value, int flags)
{
    static cvar_t vars[32];
    static int count;
    for (int i = 0; i < count; i++)
        if (!strcmp(vars[i].name, name)) return &vars[i];
    assert(count < ARRLEN(vars));
    cvar_t *var = &vars[count++];
    var->name = (char *)name;
    var->string = (char *)value;
    var->value = atof(value);
    var->flags = flags;
    return var;
}

static const struct {
    const char *path;
    int phrase;
} alerts[] = {
    {"soldier/solsrch1.wav", 0},
    {"soldier/solsght1.wav", 1},
    {"soldier/callouts/contact_a.wav", 2},
    {"soldier/callouts/contact_b.wav", 2},
    {"soldier/callouts/enemy_spotted_a.wav", 1},
    {"soldier/callouts/enemy_spotted_b.wav", 1},
    {"soldier/callouts/over_here_a.wav", 3},
    {"soldier/callouts/over_here_b.wav", 3},
    {"soldier/callouts/contact_get_him_a.wav", 0},
    {"soldier/callouts/contact_get_him_b.wav", 0},
};

static int expect_alert(void)
{
    size_t i;
    assert(played == 1 && last_channel == CHAN_VOICE);
    for (i = 0; i < sizeof(alerts) / sizeof(alerts[0]); i++)
    {
        if (!strcmp(sound_names[last_sound], alerts[i].path))
        {
            assert(alerts[i].phrase != previous_alert_phrase);
            previous_alert_phrase = alerts[i].phrase;
            played = 0;
            return (int)i;
        }
    }
    assert(!"unknown soldier alert");
    return -1;
}

static int model_index(char *name) { (void)name; return 1; }
static void set_model(edict_t *ent, char *name)
{
    ent->s.modelindex = model_index(name);
}

static int sound_index(char *name)
{
    int i;
    /* NPCs must not enter the player-only sexed-sound resolver. */
    assert(name[0] != '*');
    for (i = 1; i <= sound_count; i++)
        if (!strcmp(name, sound_names[i])) return i;
    assert(++sound_count < 128);
    assert(strlen(name) < sizeof(sound_names[0]));
    strcpy(sound_names[sound_count], name);
    return sound_count;
}

static void sound_effect(edict_t *ent, int channel, int index,
        float volume, float attenuation, float offset)
{
    (void)ent;
    assert(index > 0 && index <= sound_count);
    assert(volume == 1 && (attenuation == ATTN_NORM || attenuation == ATTN_IDLE) && offset == 0);
    last_sound = index;
    last_channel = channel;
    played++;
}

static void link_entity(edict_t *ent)
{
    ent->linkcount++;
    VectorAdd(ent->s.origin, ent->mins, ent->absmin);
    VectorAdd(ent->s.origin, ent->maxs, ent->absmax);
    VectorSubtract(ent->maxs, ent->mins, ent->size);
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

struct soldier_case {
    char *classname;
    void (*spawn)(edict_t *);
    const char *death;
    const char *weapon;
    int variants;
};

static struct soldier_case cases[] = {
    {"monster_soldier_light", SP_monster_soldier_light,
        "soldier/player/death2.wav", "soldier/player/pistol%d.wav", 4},
    {"monster_soldier", SP_monster_soldier,
        "soldier/player/death1.wav", "soldier/player/shotgf1b.wav", 1},
    {"monster_soldier_ss", SP_monster_soldier_ss,
        "soldier/player/death3.wav", "soldier/player/machgf%db.wav", 5},
    {"monster_soldier_heavy", SP_monster_soldier_heavy,
        "soldier/player/death3.wav", "soldier/player/m60%d.wav", 5},
    {"monster_soldier_rocket", SP_monster_soldier_rocket,
        "soldier/player/death3.wav", "soldier/player/rocklf1a.wav", 1},
};

static edict_t *spawn_soldier_flags(struct soldier_case *test, int aiflags)
{
    edict_t *soldier = &g_edicts[2];
    memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
    memset(&level, 0, sizeof(level));
    Soldier_ResetIdleChatter();
    memset(&st, 0, sizeof(st));
    globals.num_edicts = 3;
    g_edicts[0].inuse = true;
    level.time = 10;
    gibsthisframe = 0;
    soldier->s.number = 2;
    soldier->inuse = true;
    soldier->classname = test->classname;
    soldier->monsterinfo.aiflags = aiflags;
    sound_count = 0; /* Every variant must independently precache its sounds. */
    G_PrecacheVoices();
    test->spawn(soldier);
    played = 0;
    return soldier;
}

static edict_t *spawn_soldier(struct soldier_case *test)
{
    return spawn_soldier_flags(test, 0);
}

static void expect_sound(const char *path, int channel)
{
    assert(played == 1);
    assert(last_channel == channel);
    assert(!strcmp(sound_names[last_sound], path));
    played = 0;
}

extern void P_DamageFeedback(edict_t *player);

static int expect_voice(const char *bank, int previous, int channel)
{
    char path[MAX_QPATH];
    assert(played == 1 && last_channel == channel && last_sound != previous);
    played = 0;
    for (int take = 1; take <= 4; take++)
    {
        snprintf(path, sizeof(path), "voices/%s_%02d.wav", bank, take);
        if (!strcmp(path, sound_names[last_sound]))
            return last_sound;
    }
    assert(!"wrong voice bank");
    return 0;
}

static void test_player_voices(void)
{
    gclient_t clients[4] = {0};
    int previous[4] = {0};
    memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
    memset(&level, 0, sizeof(level));
    sound_count = played = 0;
    dm_match_mode = MATCH_DEATHMATCH;
    G_PrecacheVoices();
    assert(sound_count == 16);
    for (int hit = 0; hit < 32; hit++)
    {
        level.time += 1;
        for (int slot = 0; slot < 4; slot++)
        {
            edict_t *p = &g_edicts[slot + 1];
            char bank[32];
            p->client = &clients[slot];
            p->s.number = slot + 1;
            p->health = 100 - 3 * hit;
            snprintf(bank, sizeof(bank), "soldier_%02d", slot + 1);
            p->client->damage_blood = 3;
            P_DamageFeedback(p);
            previous[slot] = expect_voice(bank, previous[slot], CHAN_VOICE);
            p->client->damage_blood = 3;
            P_DamageFeedback(p);
            assert(!played && sound_count == 16);
        }
    }
    /* Both players can request the same bank. History remains per actor. */
    int manual[2] = {0};
    for (int hit = 0; hit < 16; hit++)
    {
        level.time += 1;
        for (int slot = 0; slot < 2; slot++)
        {
            strcpy(clients[slot].pers.userinfo, "\\name\\Test\\pp_voice\\4");
            clients[slot].damage_blood = 1;
            P_DamageFeedback(&g_edicts[slot + 1]);
            manual[slot] = expect_voice("soldier_04", manual[slot], CHAN_VOICE);
        }
    }
    const char *invalid[] = {"0", "5", "-1", "2x", "03", "1.0", "99999"};
    for (int i = 0; i < ARRLEN(invalid); i++)
    {
        snprintf(clients[0].pers.userinfo, sizeof(clients[0].pers.userinfo),
                 "\\pp_voice\\%s", invalid[i]);
        G_PainVoice(&g_edicts[1]);
        previous[0] = expect_voice("soldier_01", previous[0], CHAN_VOICE);
    }
    g_edicts[1].svflags |= SVF_BOT;
    strcpy(clients[0].pers.userinfo, "\\pp_voice\\4");
    G_PainVoice(&g_edicts[1]);
    expect_voice("soldier_01", previous[0], CHAN_VOICE);
    dm_match_mode = MATCH_ZOMBIES;
    G_PrecacheVoices();
    assert(sound_count == 32);
    for (int slot = 0; slot < 2; slot++)
    {
        edict_t *p = &g_edicts[slot + 1];
        p->svflags |= SVF_BOT;
        p->client->deathmatch_round.infected = true;
        int zombie = 0, roar = 0, giant = 0;
        for (int cycle = 0; cycle < 12; cycle++)
        {
            level.time += 1;
            p->client->damage_blood = 1;
            P_DamageFeedback(p);
            zombie = expect_voice(slot ? "zombie_02" : "zombie_01", zombie, CHAN_VOICE);
            assert(Z_Activate(p, ZULT_MONSTROSITY));
            roar = expect_voice("monstrosity_roar", roar, CHAN_AUTO);
            p->client->deathmatch_round.ultimate_end = level.framenum + 600;
            level.time += 1;
            p->client->damage_blood = 1;
            P_DamageFeedback(p);
            giant = expect_voice("monstrosity_pain", giant, CHAN_VOICE);
            Z_EndUltimate(p);
        }
        level.time += 1;
        p->health = 0;
        p->client->damage_blood = 10;
        P_DamageFeedback(p);
        assert(!played && sound_count == 32);
    }
    dm_match_mode = MATCH_DEATHMATCH;
    puts("four client slots, infected bots, transformation, pain, debounce and no repeats passed");
}

static void test_soldier(struct soldier_case *test)
{
    edict_t *soldier = spawn_soldier(test);
    vec3_t point = {0, 0, -1000};
    int i;

    assert(soldier->s.renderfx & RF_PP_ENEMY_COLOR);
    assert(!(soldier->s.renderfx & RF_PP_FRIENDLY_COLOR));

    /* Every random muzzle report must be registered by the spawning game. */
    for (i = 1; i <= test->variants; i++)
    {
        char path[MAX_QPATH];
        int before = sound_count;
        snprintf(path, sizeof(path), test->weapon, i);
        sound_index(path);
        assert(sound_count == before);
    }
    {
        const char *events[] = {"soldier/solidle1.wav", "soldier/solsght1.wav",
                               "soldier/solsrch1.wav", "infantry/infatck3.wav"};
        for (i = 0; i < 4; i++)
        {
            int before = sound_count;
            sound_index((char *)events[i]);
            assert(sound_count == before);
        }
    }
    for (i = 0; i < (int)(sizeof(alerts) / sizeof(alerts[0])); i++)
    {
        int before = sound_count;
        sound_index((char *)alerts[i].path);
        assert(sound_count == before);
    }
    soldier_cock(soldier);
    expect_sound("infantry/infatck3.wav", CHAN_WEAPON);
    for (i = 0; i < 200 && !played; i++) soldier_idle(soldier);
    expect_sound("soldier/solidle1.wav", CHAN_VOICE);
    soldier->monsterinfo.sight(soldier, &g_edicts[0]);
    expect_alert();
    {
        int before = sound_count;
        sound_index("misc/udeath.wav");
        assert(sound_count == before);
    }

    soldier->pain(soldier, &g_edicts[0], 1, 20);
    int previous = expect_voice("soldier_02", 0, CHAN_VOICE);
    for (int hit = 0; hit < 12; hit++)
    {
        level.time += 4;
        soldier->pain(soldier, &g_edicts[0], 1, 20);
        previous = expect_voice("soldier_02", previous, CHAN_VOICE);
    }
    soldier->pain(soldier, &g_edicts[0], 1, 20);
    assert(played == 0); /* Existing pain debounce remains effective. */

    g_monsterfootsteps = &zero;
    soldier_footstep(soldier);
    assert(played == 0);
    g_monsterfootsteps = &one;
    soldier_footstep(soldier);
    assert(played == 1 && last_channel == CHAN_BODY);
    assert(!strncmp(sound_names[last_sound], "soldier/player/step", strlen("soldier/player/step")));
    played = 0;

    soldier->health = 0;
    soldier->die(soldier, &g_edicts[0], &g_edicts[0], 20, point);
    expect_sound(test->death, CHAN_VOICE);
    soldier->die(soldier, &g_edicts[0], &g_edicts[0], 20, point);
    assert(played == 0); /* No duplicate regular-death voice. */

    /* Breaking an already-dead soldier must not replay a voice. */
    soldier->health = soldier->gib_health;
    soldier->die(soldier, &g_edicts[0], &g_edicts[0], 100, point);
    expect_sound("misc/udeath.wav", CHAN_VOICE);

    soldier = spawn_soldier(test);
    soldier->health = soldier->gib_health;
    soldier->die(soldier, &g_edicts[0], &g_edicts[0], 100, point);
    expect_sound("misc/udeath.wav", CHAN_VOICE);
    for (i = 2; i < globals.num_edicts; i++)
    {
        edict_t *gib = &g_edicts[i];
        if (!gib->inuse || !(gib->s.effects & EF_GIB)) continue;
        assert(gib->s.renderfx & RF_PP_ENEMY_COLOR);
        assert(!(gib->s.renderfx & RF_PP_FRIENDLY_COLOR));
    }
}

static void test_debris_ownership(void)
{
    edict_t *ally = spawn_soldier_flags(&cases[0], AI_GOOD_GUY);
    edict_t *piece, *player;
    int i, found_gib = 0, found_debris = 0;
    assert(ally->s.renderfx & RF_PP_FRIENDLY_COLOR);
    assert(!(ally->s.renderfx & RF_PP_ENEMY_COLOR));
    ThrowGib(ally, "models/objects/gibs/arm/tris.md2", 20, GIB_ORGANIC);
    ThrowDebris(ally, "models/objects/debris1/tris.md2", 1, ally->s.origin);
    for (i = 3; i < globals.num_edicts; i++)
    {
        piece = &g_edicts[i];
        if (!piece->inuse) continue;
        assert(piece->s.renderfx & RF_PP_FRIENDLY_COLOR);
        assert(!(piece->s.renderfx & RF_PP_ENEMY_COLOR));
        if (piece->s.effects & EF_GIB) found_gib++;
        else found_debris++;
    }
    assert(found_gib == 1 && found_debris == 1);
    /* Player debris keeps its selected-skin marker and existing effects. */
    player = &g_edicts[1];
    player->inuse = true;
    player->client = &game.clients[0];
    ThrowGib(player, "models/objects/gibs/arm/tris.md2", 20, GIB_ORGANIC);
    piece = &g_edicts[globals.num_edicts - 1];
    assert(piece->s.skinnum & PP_GIB_PLAYER_SKIN_OVERRIDE);
    assert(piece->s.effects & EF_GREENGIB);
    assert(!(piece->s.renderfx & (RF_PP_ENEMY_COLOR | RF_PP_FRIENDLY_COLOR)));
}

static void test_frame_ownership_refresh(void)
{
    edict_t *actor, *pickup;
    game_export_t *api = GetGameAPI(&gi);
    memset(g_edicts, 0, game.maxentities * sizeof(*g_edicts));
    memset(&level, 0, sizeof(level));
    globals.num_edicts = 4;
    password = spectator_password = &zero;
    actor = &g_edicts[2];
    actor->inuse = true;
    actor->svflags = SVF_MONSTER;
    actor->s.renderfx = RF_GLOW; /* An old save has no ownership bits. */
    pickup = &g_edicts[3];
    pickup->inuse = true;
    pickup->s.renderfx = RF_FULLBRIGHT;
    api->RunFrame();
    assert(actor->s.renderfx == (RF_GLOW | RF_PP_ENEMY_COLOR));
    assert(pickup->s.renderfx == RF_FULLBRIGHT);
    actor->monsterinfo.aiflags |= AI_GOOD_GUY;
    api->RunFrame();
    assert(actor->s.renderfx == (RF_GLOW | RF_PP_FRIENDLY_COLOR));
    actor->monsterinfo.aiflags &= ~AI_GOOD_GUY;
    api->RunFrame();
    assert(actor->s.renderfx == (RF_GLOW | RF_PP_ENEMY_COLOR));
}

static void test_idle_cadence(void)
{
    edict_t *light = spawn_soldier(&cases[0]);
    edict_t *heavy = &g_edicts[3], *distant = &g_edicts[4];
    void (*light_idle)(edict_t *) = soldier_move_stand1.frame[0].thinkfunc;
    void (*heavy_idle)(edict_t *) = soldier_heavy_move_stand.frame[0].thinkfunc;
    int i;

    heavy->health = distant->health = 100;
    heavy->s.origin[0] = 100;
    distant->s.origin[0] = 1600;
    for (i = 0; i < 200 && !played; i++) heavy_idle(heavy);
    expect_sound("soldier/solidle1.wav", CHAN_VOICE);
    level.time += 11;
    for (i = 0; i < 200; i++)
    {
        light_idle(light);
        heavy_idle(heavy);
    }
    assert(played == 0); /* Both hooks honor the same nearby cooldown. */
    for (i = 0; i < 200 && !played; i++) heavy_idle(distant);
    expect_sound("soldier/solidle1.wav", CHAN_VOICE);
    light->monsterinfo.sight(light, &g_edicts[0]);
    expect_alert(); /* Idle cadence must not suppress combat alerts. */

    level.time += 10;
    light->enemy = &g_edicts[0];
    for (i = 0; i < 200; i++) light_idle(light);
    assert(played == 0);
    light->enemy = NULL;
    for (i = 0; i < 200 && !played; i++) light_idle(light);
    expect_sound("soldier/solidle1.wav", CHAN_VOICE);
    for (i = 0; i < 200; i++) heavy_idle(heavy);
    assert(played == 0); /* Ordinary soldiers also quiet nearby heavies. */
    Soldier_ResetIdleChatter();
    for (i = 0; i < 200 && !played; i++) heavy_idle(heavy);
    expect_sound("soldier/solidle1.wav", CHAN_VOICE);
}

static void test_alert_variations(struct soldier_case *test)
{
    edict_t *soldier = spawn_soldier(test);
    mmove_t *move = soldier->monsterinfo.currentmove;
    int i, seen[sizeof(alerts) / sizeof(alerts[0])] = {0};
    int attacks = 0, before = sound_count;
    qboolean specialist = test->spawn == SP_monster_soldier_heavy ||
                          test->spawn == SP_monster_soldier_rocket;

    skill = &one;
    soldier->enemy = &g_edicts[1];
    soldier->enemy->s.origin[0] = 800;
    soldier->monsterinfo.nextframe = 17;
    soldier->monsterinfo.pausetime = 23;
    soldier->monsterinfo.attack_finished = 42;
    for (i = 0; i < 512; i++)
    {
        soldier->monsterinfo.currentmove = move;
        soldier->monsterinfo.sight(soldier, soldier->enemy);
        seen[expect_alert()]++;
        assert(sound_count == before); /* No late unregistered samples. */
        assert(soldier->monsterinfo.nextframe == 17);
        assert(soldier->monsterinfo.pausetime == 23);
        assert(soldier->monsterinfo.attack_finished == 42);
        if (specialist)
            assert(soldier->monsterinfo.currentmove == move);
        else if (soldier->monsterinfo.currentmove != move)
        {
            assert(soldier->monsterinfo.currentmove == &soldier_move_attack6);
            attacks++;
        }
    }
    for (i = 0; i < (int)(sizeof(alerts) / sizeof(alerts[0])); i++)
        assert(seen[i] > 0);
    if (!specialist) assert(attacks > 0 && attacks < 512);
    skill = &zero;
}

int main(void)
{
    size_t i;
    gi.cvar = cvar;
    gi.modelindex = model_index;
    gi.setmodel = set_model;
    gi.soundindex = sound_index;
    gi.sound = sound_effect;
    gi.linkentity = link_entity;
    gi.dprintf = debug_print;
    gi.error = error;
    deathmatch = coop = skill = g_fix_triggered = g_monsterfootsteps = &zero;
    one.value = 1;
    maxclients = &one;
    game.maxclients = 1;
    game.maxentities = 32;
    game.clients = calloc(game.maxclients, sizeof(*game.clients));
    g_edicts = calloc(game.maxentities, sizeof(*g_edicts));
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        test_soldier(&cases[i]);
        test_alert_variations(&cases[i]);
    }
    test_idle_cadence();
    test_debris_ownership();
    test_frame_ownership_refresh();
    test_player_voices();
    free(game.clients);
    free(g_edicts);
    puts("five soldier variants: all ten alerts, no repeated wording, idle cadence, sight combat behavior, precaches, pain, death, gibs and footsteps passed");
    return 0;
}
