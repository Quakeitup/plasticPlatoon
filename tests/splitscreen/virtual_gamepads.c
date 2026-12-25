/* Real SDL input smoke fixture. Loaded only by the smoke scripts into their
 * isolated client process; no engine test commands or source hooks needed. */
#define _GNU_SOURCE
#ifdef USE_SDL3
#include <SDL3/SDL.h>
#else
#include <SDL.h>
#endif
#include <dlfcn.h>
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef EV_NONE /* elf.h and the game protocol use the same name. */
#include "../../src/client/cl_splitscreen.h"

#ifdef USE_SDL3
typedef bool sdl_result_t;
typedef SDL_InitFlags sdl_init_flags_t;
#define SMOKE_GAMEPAD_INIT SDL_INIT_GAMEPAD
#define SMOKE_SET_BUTTON SDL_SetJoystickVirtualButton
#define SMOKE_SET_AXIS SDL_SetJoystickVirtualAxis
#define SMOKE_UPDATE_JOYSTICKS SDL_UpdateJoysticks
#define SMOKE_QUIT SDL_EVENT_QUIT
#else
typedef int sdl_result_t;
typedef Uint32 sdl_init_flags_t;
#define SMOKE_GAMEPAD_INIT SDL_INIT_GAMECONTROLLER
#define SMOKE_SET_BUTTON SDL_JoystickSetVirtualButton
#define SMOKE_SET_AXIS SDL_JoystickSetVirtualAxis
#define SMOKE_UPDATE_JOYSTICKS SDL_JoystickUpdate
#define SMOKE_QUIT SDL_QUIT
#endif

typedef struct { unsigned time; char op[32], a[64], b[64], c[64]; } action_t;
static action_t actions[512];
static int action_count, next_action, initialized, attached;
static unsigned started, next_due;
static SDL_Joystick *pads[4];
static SDL_JoystickID pad_ids[4];
static ss_state_t *state;
static client_state_t *primary;
static client_static_t *client_static;
static int *menu_depth;
static cvar_t **cvars;

static int find_main(struct dl_phdr_info *info, size_t size, void *data)
{
    if (!info->dlpi_name[0]) {
        state = (ss_state_t *)(info->dlpi_addr + strtoull(getenv("PP_SMOKE_STATE_OFFSET"), NULL, 16));
        primary = (client_state_t *)(info->dlpi_addr + strtoull(getenv("PP_SMOKE_CLIENT_OFFSET"), NULL, 16));
        client_static = (client_static_t *)(info->dlpi_addr + strtoull(getenv("PP_SMOKE_STATIC_OFFSET"), NULL, 16));
        if (getenv("PP_SMOKE_MENU_OFFSET"))
            menu_depth = (int *)(info->dlpi_addr + strtoull(getenv("PP_SMOKE_MENU_OFFSET"), NULL, 16));
        if (getenv("PP_SMOKE_CVARS_OFFSET"))
            cvars = (cvar_t **)(info->dlpi_addr + strtoull(getenv("PP_SMOKE_CVARS_OFFSET"), NULL, 16));
        return 1;
    }
    return 0;
}

static void attach_pad(int index)
{
    static const char *names[] = {"Split-screen Test Pad 1", "Split-screen Test Pad 2",
                                 "Split-screen Test Pad 3", "Split-screen Test Pad 4"};
    SDL_VirtualJoystickDesc desc;
#ifdef USE_SDL3
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
#else
    memset(&desc, 0, sizeof(desc));
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = SDL_CONTROLLER_AXIS_MAX;
    desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
#endif
    desc.button_mask = (1U << desc.nbuttons) - 1;
    desc.axis_mask = (1U << desc.naxes) - 1;
    desc.name = names[index];
#ifdef USE_SDL3
    SDL_JoystickID device = SDL_AttachVirtualJoystick(&desc);
    if (!device || !(pads[index] = SDL_OpenJoystick(device))) {
#else
    int device = SDL_JoystickAttachVirtualEx(&desc);
    if (device < 0 || !(pads[index] = SDL_JoystickOpen(device))) {
#endif
        fprintf(stderr, "PP_SMOKE_ERROR attach: %s\n", SDL_GetError());
        exit(90);
    }
#ifdef USE_SDL3
    pad_ids[index] = device;
    SMOKE_SET_AXIS(pads[index], SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
    SMOKE_SET_AXIS(pads[index], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
#else
    pad_ids[index] = SDL_JoystickInstanceID(pads[index]);
    SMOKE_SET_AXIS(pads[index], SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
    SMOKE_SET_AXIS(pads[index], SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
#endif
    fprintf(stderr, "PP_SMOKE_ATTACH %d id=%d\n", index, (int)pad_ids[index]);
}

sdl_result_t SDL_Init(sdl_init_flags_t flags)
{
    static sdl_result_t (*real_init)(sdl_init_flags_t);
    if (!real_init) real_init = dlsym(RTLD_NEXT, "SDL_Init");
    sdl_result_t result = real_init(flags);
#ifdef USE_SDL3
    bool success = result;
#else
    bool success = result == 0;
#endif
    if (success && (flags & SMOKE_GAMEPAD_INIT) && !attached) {
        attached = 1;
        int count = atoi(getenv("PP_SMOKE_PADS") ? getenv("PP_SMOKE_PADS") : "2");
        for (int i = 0; i < count && i < 4; i++) attach_pad(i);
    }
    return result;
}

static void snapshot(const char *label)
{
    int connected_pads = 0;
    int skill = -1;
    int timelimit = -1, fraglimit = -1, paused = -1;
    int bots = 0, green_bots = 0, red_bots = 0, dmflags = 0, team_deathmatch = 0;
    const char *bot_difficulty = "", *maplist = "";
    int maprandom = 0;
    for (const cvar_t *var = cvars ? *cvars : NULL; var; var = var->next) {
        if (!strcmp(var->name, "skill")) {
            skill = var->value;
        } else if (!strcmp(var->name, "timelimit")) {
            timelimit = var->value;
        } else if (!strcmp(var->name, "fraglimit")) {
            fraglimit = var->value;
        } else if (!strcmp(var->name, "paused")) {
            paused = var->value;
        } else if (!strcmp(var->name, "bot_difficulty")) {
            bot_difficulty = var->string;
        } else if (!strcmp(var->name, "sv_maplist")) {
            maplist = var->string;
        } else if (!strcmp(var->name, "sv_maprandom")) {
            maprandom = var->value;
        } else if (!strcmp(var->name, "dmflags")) {
            dmflags = var->value;
        } else if (!strcmp(var->name, "sv_team_deathmatch")) {
            team_deathmatch = var->value;
        }
    }
    for (int i = 0; i < MAX_CLIENTS; i++) {
        const char *info = primary->configstrings[CS_PLAYERSKINS + i];
        if (!strncmp(info, "Bot ", 4)) {
            const char *skin = strchr(info, '\\');
            ++bots;
            green_bots += skin && !strcmp(skin + 1, "soldier/green");
            red_bots += skin && !strcmp(skin + 1, "soldier/red");
        }
    }
    for (int i = 2; i < SS_MAX_INPUT_DEVICES; i++)
        if (state->device_connected[i]) connected_pads++;
    const char *model = primary->configstrings[CS_MODELS + 1];
    char map[MAX_QPATH] = {0};
    if (!strncmp(model, "maps/", 5)) {
        snprintf(map, sizeof(map), "%s", model + 5);
        char *extension = strrchr(map, '.');
        if (extension) *extension = 0;
    }
    fprintf(stderr, "PP_SMOKE_STATE {\"label\":\"%s\",\"lobby\":%d,\"session\":%d,\"players\":%d,\"primary_connection\":%d,\"menu_depth\":%d,\"connected_pads\":%d,\"map\":\"%s\",\"skill\":%d,\"timelimit\":%d,\"fraglimit\":%d,\"paused\":%d,\"bots\":%d,\"green_bots\":%d,\"red_bots\":%d,\"bot_difficulty\":\"%s\",\"dmflags\":%d,\"team_deathmatch\":%d,\"maplist\":\"%s\",\"maprandom\":%d,\"slots\":[",
            label, state->lobby_active, state->session_active, state->requested_players, client_static->state,
            menu_depth ? *menu_depth : -1, connected_pads, map, skill, timelimit, fraglimit, paused,
            bots, green_bots, red_bots, bot_difficulty, dmflags, team_deathmatch, maplist, maprandom);
    for (int i = 0; i < state->requested_players; i++) {
        ss_local_player_t *slot = &state->slots[i];
        const player_state_t *ps = i ? &slot->frame.playerstate : &primary->frame.playerstate;
        const short *stats = ps->stats;
        unsigned sprues = (unsigned short)stats[STAT_SPRUES_LOW] |
                          ((unsigned)(unsigned short)stats[STAT_SPRUES_HIGH] << 16);
        const float *predicted_origin = i ? slot->prediction.origin : primary->predicted_origin;
        fprintf(stderr, "%s{\"device\":%d,\"ready\":%d,\"connection\":%d,\"snapshot\":%d,\"forward\":%d,\"side\":%d,\"attack\":%d,\"buttons\":%d,\"up\":%d,\"health\":%d,\"armor\":%d,\"ammo\":%d,\"gun\":%d,\"sprues\":%u,\"rescue\":%d,\"bleedout\":%d,\"progress\":%d,\"teammate\":%d,\"origin\":[%d,%d,%d],\"yaw\":%.3f,\"packets\":%d,\"prediction_valid\":%d,\"predicted_y\":%.3f,\"skin_index\":%d",
                i ? "," : "", slot->device_index, slot->ready, slot->connection_state,
                slot->snapshot_valid, i ? slot->cmd.forwardmove : primary->cmd.forwardmove,
                i ? slot->cmd.sidemove : primary->cmd.sidemove, slot->attack_down,
                i ? slot->cmd.buttons : primary->cmd.buttons,
                i ? slot->cmd.upmove : primary->cmd.upmove,
                stats[STAT_HEALTH], stats[STAT_ARMOR], stats[STAT_AMMO], ps->gunindex, sprues,
                stats[STAT_COOP_RESCUE], stats[STAT_COOP_BLEEDOUT],
                stats[STAT_COOP_REVIVE], stats[STAT_COOP_TEAMMATE],
                ps->pmove.origin[0] / 8, ps->pmove.origin[1] / 8, ps->pmove.origin[2] / 8,
                i ? slot->viewangles[YAW] : primary->viewangles[YAW],
                i ? slot->netchan.outgoing_sequence : client_static->netchan.outgoing_sequence,
                i ? slot->prediction.valid : primary->frame.valid, predicted_origin[1], slot->skin_index);
        int playernum = i ? slot->playernum : primary->playernum;
        const char *info = playernum >= 0 && playernum < MAX_CLIENTS ?
            primary->configstrings[CS_PLAYERSKINS + playernum] : "";
        const char *voice = strstr(slot->userinfo, "\\pp_voice\\");
        fprintf(stderr, ",\"voice\":%d,\"sent_voice\":%d", slot->profile.voice,
                voice ? atoi(voice + strlen("\\pp_voice\\")) : -1);
        int name_length = strcspn(info, "\\\"");
        const char *skin = info[name_length] == '\\' ? info + name_length + 1 : "";
        fprintf(stderr, ",\"pitch\":%.3f,\"name\":\"%s\",\"wire_name\":\"%.*s\",\"wire_skin\":\"%.*s\","
                "\"team\":\"%s\",\"invert_y\":%d,\"look_speed\":%d,\"west\":%d,\"menu_open\":%d,\"options_open\":%d,"
                "\"team_hud\":%d,\"green_score\":%d,\"red_score\":%d}",
                i ? slot->viewangles[PITCH] : primary->viewangles[PITCH],
                slot->profile.name, name_length, info, (int)strcspn(skin, "\\\""), skin,
                PP_TeamColor(slot->team), slot->profile.invert_y, slot->profile.look_speed,
                slot->profile.buttons[K_BTN_WEST - K_JOY_FIRST_BTN], slot->menu_open, slot->profile_menu.open,
                !!(stats[STAT_LAYOUTS] & LAYOUT_TEAM_DEATHMATCH),
                stats[STAT_TEAM_GREEN_SCORE], stats[STAT_TEAM_RED_SCORE]);
    }
    fprintf(stderr, "]}\n");
    fflush(stderr);
}

static void run_action(action_t *a)
{
    SDL_Event event;
    memset(&event, 0, sizeof(event));
    fprintf(stderr, "PP_SMOKE_ACTION %u %s %s %s %s\n", a->time, a->op, a->a, a->b, a->c);
    if (!strcmp(a->op, "keydown") || !strcmp(a->op, "keyup")) {
        bool down = !strcmp(a->op, "keydown");
#ifdef USE_SDL3
        event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.down = down;
        event.key.key = SDL_GetKeyFromName(a->a);
        event.key.scancode = SDL_GetScancodeFromKey(event.key.key, NULL);
#else
        event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        event.key.state = event.type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
        event.key.keysym.sym = SDL_GetKeyFromName(a->a);
        event.key.keysym.scancode = SDL_GetScancodeFromKey(event.key.keysym.sym);
#endif
        SDL_PushEvent(&event);
    } else if (!strcmp(a->op, "text")) {
#ifdef USE_SDL3
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.text = a->a;
#else
        event.type = SDL_TEXTINPUT;
        snprintf(event.text.text, sizeof(event.text.text), "%.31s", a->a);
#endif
        SDL_PushEvent(&event);
    } else if (!strcmp(a->op, "button")) {
        SMOKE_SET_BUTTON(pads[atoi(a->a)], atoi(a->b), atoi(a->c));
        SMOKE_UPDATE_JOYSTICKS();
    } else if (!strcmp(a->op, "axis")) {
        SMOKE_SET_AXIS(pads[atoi(a->a)], atoi(a->b), atoi(a->c));
        SMOKE_UPDATE_JOYSTICKS();
    } else if (!strcmp(a->op, "detach")) {
        int index = atoi(a->a);
#ifdef USE_SDL3
        SDL_CloseJoystick(pads[index]);
        pads[index] = NULL;
        SDL_DetachVirtualJoystick(pad_ids[index]);
#else
        for (int i = 0; i < SDL_NumJoysticks(); i++) {
            if (SDL_JoystickGetDeviceInstanceID(i) == pad_ids[index]) {
                SDL_JoystickClose(pads[index]);
                pads[index] = NULL;
                SDL_JoystickDetachVirtual(i);
                break;
            }
        }
#endif
    } else if (!strcmp(a->op, "attach")) {
        attach_pad(atoi(a->a));
    } else if (!strcmp(a->op, "state")) {
        snapshot(a->a);
    } else if (!strcmp(a->op, "quit")) {
        event.type = SMOKE_QUIT;
        SDL_PushEvent(&event);
    }
}

static void log_gamepad_event(const SDL_Event *event)
{
#ifdef USE_SDL3
    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        fprintf(stderr, "PP_SMOKE_EVENT %u type=%u id=%d button=%d\n", (unsigned)SDL_GetTicks() - started,
                event->type, (int)event->gbutton.which, event->gbutton.button);
    }
#else
    if (event->type == SDL_CONTROLLERBUTTONDOWN || event->type == SDL_CONTROLLERBUTTONUP) {
        fprintf(stderr, "PP_SMOKE_EVENT %u type=%u id=%d button=%d\n", SDL_GetTicks() - started,
                event->type, event->cbutton.which, event->cbutton.button);
    }
#endif
}

sdl_result_t SDL_PollEvent(SDL_Event *event)
{
    static sdl_result_t (*real_poll)(SDL_Event *);
    if (!real_poll) real_poll = dlsym(RTLD_NEXT, "SDL_PollEvent");
    if (!initialized) {
        initialized = 1;
        FILE *script = fopen(getenv("PP_SMOKE_SCRIPT"), "r");
        if (!script) exit(91);
        char line[256];
        while (action_count < ARRLEN(actions) && fgets(line, sizeof(line), script)) {
            action_t *a = &actions[action_count];
            if (sscanf(line, "%u %31s %63s %63s %63s", &a->time, a->op, a->a, a->b, a->c) >= 2)
                action_count++;
        }
        fclose(script);
        dl_iterate_phdr(find_main, NULL);
        if (!state) exit(92);
        started = SDL_GetTicks();
        next_due = actions[0].time;
    }
    if (real_poll(event)) {
        if (event) log_gamepad_event(event);
        return 1;
    }
    unsigned elapsed = SDL_GetTicks() - started;
    /* A software-rendered screenshot can take seconds. Never replay several
     * overdue actions before the engine has consumed the preceding input. */
    if (next_action < action_count && elapsed >= next_due) {
        action_t *action = &actions[next_action];
        if (!strcmp(action->op, "wait_active") &&
            (client_static->state != ca_active || !primary->refresh_prepped || !primary->frame.valid) &&
            elapsed - next_due < 30000)
            return 0;
        if (!strcmp(action->op, "wait_rescue") &&
            primary->frame.playerstate.stats[STAT_COOP_RESCUE] != atoi(action->a) &&
            elapsed - next_due < 25000)
            return 0;
        unsigned previous_time = actions[next_action].time;
        run_action(&actions[next_action++]);
        if (next_action < action_count)
            next_due = SDL_GetTicks() - started + actions[next_action].time - previous_time;
    }
    sdl_result_t result = real_poll(event);
    if (result && event) log_gamepad_event(event);
    return result;
}
