/* SPDX-License-Identifier: GPL-2.0-or-later
 * Exercise the Touch input path without a headset or loader.
 * cc -std=c11 -D_DEFAULT_SOURCE -I<OpenXR include> tests/vr/vr_input_test.c -lm
 */
#define YQ2OSTYPE "test"
#define YQ2ARCH "test"
#include "../../src/client/vr/vr_input.c"

client_state_t cl;
client_static_t cls;
static cvar_t speed = {.value = 200}, snap = {.value = 30};
cvar_t *cl_forwardspeed = &speed, *cl_sidespeed = &speed;
static int presses[K_LAST], releases[K_LAST], cycles;
static int gamepad = -1, sets;
static bool trigger, a, menu, reject_attach;
static XrVector2f move, turn;
static XrResult status;

void Com_Printf(const char *fmt, ...) {}
int Q_strlcpy(char *dst, const char *src, int n) { return snprintf(dst, n, "%s", src); }
cvar_t *Cvar_Get(const char *name, const char *value, int flags) { return &snap; }
void IN_ResetADSState(void) {}
void Cbuf_AddText(char *text) { assert(!strcmp(text, "weapprev\n")); cycles++; }
int Key_GetEventGamepadIndex(void) { return gamepad; }
void Key_SetEventGamepadIndex(int index) { gamepad = index; }
void Key_Event(int key, qboolean down, qboolean special)
{
	assert(gamepad == 0 && special);
	if (down)
	{
		presses[key]++;
		if (key == K_ESCAPE) cls.key_dest = key_menu;
		if (key == K_ENTER) cls.key_dest = key_game;
	}
	else
	{
		releases[key]++;
	}
}

XrResult xrStringToPath(XrInstance instance, const char *name, XrPath *path)
{
	assert(!strncmp(name, "/user/hand/", 11) ||
		!strcmp(name, "/interaction_profiles/oculus/touch_controller"));
	*path = 1;
	return XR_SUCCESS;
}
XrResult xrCreateActionSet(XrInstance instance, const XrActionSetCreateInfo *info, XrActionSet *set)
{
	assert(!sets++);
	*set = (XrActionSet)&sets;
	return XR_SUCCESS;
}
XrResult xrDestroyActionSet(XrActionSet set)
{
	assert(sets-- == 1);
	return XR_SUCCESS;
}
XrResult xrCreateAction(XrActionSet set, const XrActionCreateInfo *info, XrAction *action)
{
	static bool inactive;
	*action = (XrAction)&inactive;
	if (!strcmp(info->actionName, "menu")) *action = (XrAction)&menu;
	if (!strcmp(info->actionName, "a")) *action = (XrAction)&a;
	if (!strcmp(info->actionName, "right_trigger")) *action = (XrAction)&trigger;
	if (!strcmp(info->actionName, "move")) *action = (XrAction)&move;
	if (!strcmp(info->actionName, "turn")) *action = (XrAction)&turn;
	return XR_SUCCESS;
}
XrResult xrSuggestInteractionProfileBindings(XrInstance instance,
	const XrInteractionProfileSuggestedBinding *info)
{
	assert(info->countSuggestedBindings == 13);
	return XR_SUCCESS;
}
XrResult xrAttachSessionActionSets(XrSession session, const XrSessionActionSetsAttachInfo *info)
{
	return reject_attach ? XR_ERROR_HANDLE_INVALID : XR_SUCCESS;
}
XrResult xrSyncActions(XrSession session, const XrActionsSyncInfo *info)
{
	assert(sets && info->countActiveActionSets == 1);
	return status;
}
XrResult xrGetActionStateBoolean(XrSession session, const XrActionStateGetInfo *get,
	XrActionStateBoolean *state)
{
	state->isActive = true;
	state->currentState = *(bool *)get->action;
	return XR_SUCCESS;
}
XrResult xrGetActionStateVector2f(XrSession session, const XrActionStateGetInfo *get,
	XrActionStateVector2f *state)
{
	state->isActive = true;
	state->currentState = *(XrVector2f *)get->action;
	return XR_SUCCESS;
}

static usercmd_t frame(void)
{
	usercmd_t cmd = {0};
	VR_InputUpdate(true);
	VR_ApplyInput(&cmd);
	assert(gamepad == -1);
	return cmd;
}

int main(void)
{
	XrInstance instance = (XrInstance)&cl;
	XrSession session = (XrSession)&cls;
	reject_attach = true;
	assert(!VR_InputInit(instance, session) && !sets);
	reject_attach = false;
	assert(VR_InputInit(instance, session));
	cls.state = ca_active;
	cls.key_dest = key_game;
	frame();

	move = (XrVector2f){0, 1};
	turn.x = 1;
	trigger = true;
	assert(frame().forwardmove == 200 && cl.viewangles[YAW] == -30);
	turn.x = 0.5f;
	frame();
	turn.x = 0.9f;
	frame();
	assert(cl.viewangles[YAW] == -30 && presses[K_TRIG_RIGHT] == 1);
	turn.x = 0;
	frame();
	turn.y = 1;
	frame();
	frame();
	assert(cycles == 1);

	status = XR_SESSION_NOT_FOCUSED;
	assert(!frame().forwardmove && releases[K_TRIG_RIGHT] == 1);
	status = XR_SUCCESS;
	assert(!frame().forwardmove); /* Still held when focus returned. */
	trigger = false;
	move.y = 0;
	assert(!frame().forwardmove);
	assert(presses[K_TRIG_RIGHT] == 1 && releases[K_TRIG_RIGHT] == 1);
	move = (XrVector2f){1, 1};
	usercmd_t diagonal = frame();
	assert(diagonal.sidemove == 141 && diagonal.forwardmove == 141);
	move = (XrVector2f){0};

	menu = true;
	assert(!frame().forwardmove && cls.key_dest == key_menu);
	menu = false;
	turn.y = 0;
	frame();
	turn.y = -1;
	frame();
	assert(presses[K_DOWNARROW] == 1);
	trigger = true;
	frame();
	assert(cls.key_dest == key_game && presses[K_ENTER] == 1);
	frame();
	frame();
	assert(presses[K_TRIG_RIGHT] == 1 && cl.viewangles[YAW] == -30);

	cl.frame.playerstate.stats[STAT_LAYOUTS] = LAYOUT_QUARTERMASTER;
	frame();
	a = true;
	assert(!frame().forwardmove && presses[K_BTN_SOUTH] == 1);
	menu = true;
	frame();
	assert(presses[K_BTN_START] == 1);

	VR_InputShutdown();
	assert(!sets);
	puts("Touch input, menu transitions, snap hysteresis and focus loss passed");
}
