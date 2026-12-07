#include "../../src/game/header/local.h"
#include <assert.h>
#include <stddef.h>
#include <stdarg.h>
#include <unistd.h>

extern void SP_target_screen_image(edict_t *ent);
static int sends, write_index, sent_width, sent_height, sent_duration;
static int opcode, tip;
static int tip_count[3][PP_TIP_COUNT];
static edict_t *recipient;
static void write_byte(int value)
{
    if (opcode == svc_player_tip)
    {
        assert(tip == PP_TIP_NONE && value > PP_TIP_NONE && value < PP_TIP_COUNT);
        tip = value;
    }
    else
    {
        assert(value == svc_screen_image || value == svc_player_tip);
        opcode = value;
        write_index = 0;
    }
}
static void write_string(char *value) { assert(!strcmp(value, "/pics/test.png")); }
static void write_short(int value)
{
    if (write_index == 0) sent_width = value;
    if (write_index == 1) sent_height = value;
    if (write_index == 2) sent_duration = value;
    write_index++;
}
static void unicast(edict_t *ent, qboolean reliable)
{
    assert(reliable);
    if (opcode == svc_player_tip)
    {
        assert(tip != PP_TIP_NONE);
        ++tip_count[ent - g_edicts][tip];
        tip = PP_TIP_NONE;
    }
    else
    {
        recipient = ent;
        sends++;
    }
    opcode = 0;
}
/* Like the engine's zone, keep tagged blocks on a list so FreeTags can release them. */
typedef struct tag_block {
    struct tag_block *next;
    int tag;
    _Alignas(max_align_t) unsigned char data[];
} tag_block_t;
static tag_block_t *tag_blocks;
static void *allocate(int bytes, int tag)
{
    tag_block_t *block = calloc(1, sizeof(*block) + bytes);
    assert(block);
    block->tag = tag;
    block->next = tag_blocks;
    tag_blocks = block;
    return block->data;
}
static void free_tags(int tag)
{
    for (tag_block_t **link = &tag_blocks; *link;)
    {
        tag_block_t *block = *link;
        if (block->tag == tag) { *link = block->next; free(block); }
        else link = &block->next;
    }
}
static void link_entity(edict_t *ent) {}
static void config_string(int index, char *value) { (void)index; (void)value; }
static int asset_index(char *name) { (void)name; return 1; }
static YQ2_ATTR_NORETURN void error(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap); abort(); }

static void test_player_tips(const char *path)
{
    edict_t *host = &g_edicts[1], *guest = &g_edicts[2], *target = &g_edicts[3];
    edict_t grenade = {.item = FindItemByClassname("ammo_grenades")};
    edict_t mine = {.item = FindItemByClassname("ammo_prox_mines")};
    int frag_index = ITEM_INDEX(grenade.item);

    coop->value = 1;
    Q_strlcpy(level.mapname, "pp_garden_infiltration", sizeof(level.mapname));
    host->inuse = guest->inuse = true;
    host->health = guest->health = 100;
    Info_SetValueForKey(host->client->pers.userinfo, "pp_tips", "1");
    grenade.count = QM_AmmoCap(host->client, AMMO_GRENADES);

    target->classname = "target_player_tip";
    target->message = "deploy";
    target->spawnflags = 0;
    ED_CallSpawn(target);
    target->use(target, NULL, host);
    assert(tip_count[1][PP_TIP_DEPLOY] == 1 && tip_count[2][PP_TIP_DEPLOY] == 0);
    Info_SetValueForKey(guest->client->pers.userinfo, "pp_tips", "1");
    target->use(target, NULL, guest);
    assert(tip_count[1][PP_TIP_DEPLOY] == 2 && tip_count[2][PP_TIP_DEPLOY] == 1);

    target->classname = "trigger_player_tip";
    target->message = "aim";
    target->use = NULL;
    VectorSet(st.tip_mins, -50, -32, -16);
    VectorSet(st.tip_maxs, 50, 32, 80);
    ED_CallSpawn(target);
    assert(target->solid == SOLID_TRIGGER && target->mins[1] == -32 && target->maxs[2] == 80);
    target->touch(target, guest, NULL, NULL);
    target->touch(target, guest, NULL, NULL);
    assert(tip_count[2][PP_TIP_AIM] == 1 && !tip_count[1][PP_TIP_AIM]);
    target->touch(target, host, NULL, NULL);
    assert(tip_count[1][PP_TIP_AIM] == 1);

    assert(grenade.item->pickup(&grenade, host));
    assert(mine.item->pickup(&mine, guest));
    assert(!tip_count[1][PP_TIP_QUICK_GRENADE]);
    assert(!tip_count[2][PP_TIP_CYCLE_GRENADE]);

    coop->value = 0;
    host->client->pers.inventory[frag_index] = 0;
    guest->client->pers.inventory[ITEM_INDEX(mine.item)] = 0;
    assert(grenade.item->pickup(&grenade, host));
    assert(!grenade.item->pickup(&grenade, host));
    assert(tip_count[1][PP_TIP_QUICK_GRENADE] == 1 && !tip_count[2][PP_TIP_QUICK_GRENADE]);
    host->client->pers.inventory[frag_index] = 0;
    assert(grenade.item->pickup(&grenade, host));
    assert(tip_count[1][PP_TIP_QUICK_GRENADE] == 2);

    assert(mine.item->pickup(&mine, guest));
    assert(tip_count[2][PP_TIP_CYCLE_GRENADE] == 1 && !tip_count[1][PP_TIP_CYCLE_GRENADE]);
    guest->client->pers.inventory[ITEM_INDEX(mine.item)] = 0;
    assert(mine.item->pickup(&mine, guest));
    assert(tip_count[2][PP_TIP_CYCLE_GRENADE] == 1);
    coop->value = 1;

    WriteLevel(path);
    ReadLevel(path);
    target = &g_edicts[3];
    assert(target->touch && target->style == PP_TIP_AIM);
    WriteGame(path, true);
    ReadGame(path);
    assert(game.clients[0].tips_seen == (1U << PP_TIP_AIM));
    assert(game.clients[1].tips_seen == ((1U << PP_TIP_AIM) | (1U << PP_TIP_CYCLE_GRENADE)));
}

int main(int argc, char **argv)
{
    cvar_t max = {.value = 2}, max_edicts = {.value = 4};
    cvar_t zero = {0}, cooperative = {0}, flags = {0};
    edict_t *target;
    assert(argc == 2);
    gi.WriteByte = write_byte; gi.WriteString = write_string; gi.WriteShort = write_short;
    gi.unicast = unicast; gi.FreeTags = free_tags; gi.TagMalloc = allocate;
    gi.linkentity = link_entity; gi.error = error;
    gi.configstring = config_string;
    gi.modelindex = gi.soundindex = gi.imageindex = asset_index;
    deathmatch = &zero;
    coop = &cooperative;
    dmflags = &flags;
    game.maxclients = 2; game.maxentities = 4;
    maxclients = &max;
    maxentities = &max_edicts;
    InitItems();
    game.clients = calloc(2, sizeof(*game.clients));
    g_edicts = calloc(4, sizeof(*g_edicts));
    globals.num_edicts = 4;
    g_edicts[1].inuse = true; g_edicts[1].client = &game.clients[0];
    g_edicts[2].inuse = true; g_edicts[2].client = &game.clients[1];
    target = &g_edicts[3]; target->inuse = true;
    target->classname = "target_screen_image";
    st.pic = "/pics/test.png"; st.distance = 100000; st.height = -2;
    SP_target_screen_image(target);
    target->count = 100000;
    target->use(target, NULL, &g_edicts[1]);
    assert(sends == 2 && sent_width == 32767 && sent_height == 0 && sent_duration == 32767);
    target->spawnflags = 1;
    target->use(target, NULL, &g_edicts[1]);
    assert(sends == 3 && recipient == &g_edicts[1]);
    WriteLevel(argv[1]);
    ReadLevel(argv[1]);
    target = &g_edicts[3];
    assert(!strcmp(target->message, "/pics/test.png"));
    assert(target->style == 32767 && target->health == 0 && target->use);
    target->count = 0;
    target->use(target, NULL, &g_edicts[2]);
    assert(sends == 4 && recipient == &g_edicts[2] && sent_duration == 1);
    test_player_tips(argv[1]);
    unlink(argv[1]);
    puts("Screen image and player tip delivery, pickup rules and save/load passed");
    return 0;
}
