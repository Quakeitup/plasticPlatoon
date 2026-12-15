/* Exercise SDL3 mode negotiation and battery events without a device. */
#include <assert.h>
#include "../../src/client/input/sdl3.c"
#include "../../src/client/vid/glimp_sdl3.c"

static int warnings, alerts, queries, switches;
static bool allow_default;
static float requested[2];

void Com_Printf(const char *fmt, ...) { warnings++; }
void SCR_CenterPrint(char *msg) { alerts++; }
SDL_Joystick *SDL_GetGamepadJoystick(SDL_Gamepad *pad) { return (SDL_Joystick *)pad; }
SDL_JoystickID SDL_GetJoystickID(SDL_Joystick *joy) { return 7; }

static void TestBattery(void)
{
	SDL_JoyBatteryEvent battery = {.which = 7, .state = SDL_POWERSTATE_CHARGING, .percent = 1};
	controller = (SDL_Gamepad *)&battery;
	IN_GamepadBatteryUpdated(&battery);
	battery.state = SDL_POWERSTATE_ON_BATTERY;
	battery.percent = -1;
	IN_GamepadBatteryUpdated(&battery);
	battery.percent = 21;
	IN_GamepadBatteryUpdated(&battery);
	assert(!warnings && !alerts);
	battery.percent = 20;
	IN_GamepadBatteryUpdated(&battery);
	battery.percent = 1;
	IN_GamepadBatteryUpdated(&battery);
	assert(warnings == 1 && alerts == 1);
	controller = NULL;
}

void Cvar_SetValue(const char *name, float value)
{
	assert(!strcmp(name, "vid_rate"));
	vid_rate->value = value;
}
const char *SDL_GetError(void) { return "test"; }
bool SDL_GetClosestFullscreenDisplayMode(SDL_DisplayID id, int w, int h, float rate,
		bool high_density, SDL_DisplayMode *mode)
{
	assert(queries < 2);
	requested[queries++] = rate;
	if (rate || !allow_default)
		return false;
	*mode = (SDL_DisplayMode){.w = w, .h = h, .refresh_rate = 60};
	return true;
}
bool SDL_SetWindowFullscreenMode(SDL_Window *win, const SDL_DisplayMode *mode)
{
	if (!switches)
		assert(!mode);
	else
		assert(mode && mode->refresh_rate == 60);
	switches++;
	return true;
}
bool SDL_SetWindowFullscreen(SDL_Window *win, bool enabled) { return enabled; }
bool SDL_SyncWindow(SDL_Window *win) { return true; }

static void TestDisplayModes(void)
{
	static SDL_DisplayID display = 1;
	static cvar_t rate;
	displays = &display;
	vid_rate = &rate;
	assert(SetFullscreenMode(FULLSCREEN_DESKTOP, 800, 600));
	assert(queries == 0 && switches == 1);
	assert(!SetFullscreenMode(FULLSCREEN_EXCLUSIVE, 800, 600));
	assert(queries == 1 && switches == 1);
	queries = 0;
	rate.value = 75;
	assert(!SetFullscreenMode(FULLSCREEN_EXCLUSIVE, 800, 600));
	assert(queries == 2 && switches == 1 && rate.value == 75);
	queries = 0;
	allow_default = true;
	assert(SetFullscreenMode(FULLSCREEN_EXCLUSIVE, 800, 600));
	assert(queries == 2 && requested[0] == 75 && requested[1] == 0);
	assert(switches == 2 && rate.value == 0);
}

int main(void)
{
	TestBattery();
	TestDisplayModes();
	puts("SDL3 battery and fullscreen tests passed.");
	return 0;
}
