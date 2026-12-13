/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Touch bindings, action setup and stick handling adapted from Team Beef's
 * Quake2Quest, Projects/Android/jni/Quake2VR/{Q2VR_SurfaceView,VrInputDefault,
 * VrInputCommon}.c (Simon Brown and contributors, d4dac8b5).
 *
 * Keep the headset as a single local input device. The existing client owns
 * remapping, press/release timing, prediction and the wire format.
 */
#include "../header/client.h"
#include "vr.h"

typedef enum { NO_INPUT, MENU, SHOP, GAME } input_mode_t;

static const struct
{
	const char *name, *path;
	int game, menu, shop;
} buttons[] = {
	{"menu", "left/input/menu/click", K_ESCAPE, K_ESCAPE, K_BTN_START},
	{"a", "right/input/a/click", K_BTN_SOUTH, K_ENTER, K_BTN_SOUTH},
	{"b", "right/input/b/click", K_BTN_EAST, K_ESCAPE, K_ESCAPE},
	{"x", "left/input/x/click", K_BTN_WEST, 0, 0},
	{"y", "left/input/y/click", K_BTN_NORTH, 0, 0},
	{"left_trigger", "left/input/trigger/value", K_TRIG_LEFT, 0, K_TRIG_LEFT},
	{"right_trigger", "right/input/trigger/value", K_TRIG_RIGHT, K_ENTER, K_TRIG_RIGHT},
	{"left_grip", "left/input/squeeze/value", K_BTN_BACK, 0, K_SHOULDER_LEFT},
	{"right_grip", "right/input/squeeze/value", K_SHOULDER_RIGHT, 0, K_SHOULDER_RIGHT},
	{"left_click", "left/input/thumbstick/click", K_STICK_LEFT, 0, 0},
	{"right_click", "right/input/thumbstick/click", K_STICK_RIGHT, 0, 0}
};

static struct
{
	XrSession session;
	XrActionSet set;
	XrAction button[ARRLEN(buttons)], stick[2];
	input_mode_t mode;
	bool pressed[ARRLEN(buttons)], blocked[ARRLEN(buttons)], deflected[2];
	XrVector2f movement;
	float pending_yaw;
	cvar_t *snap_angle;
} input;

static bool
CreateAction(XrInstance instance, XrActionType type, const char *name, const char *path,
	XrAction *action, XrActionSuggestedBinding *binding)
{
	XrActionCreateInfo info = {.type = XR_TYPE_ACTION_CREATE_INFO, .actionType = type};
	char full_path[XR_MAX_PATH_LENGTH];
	snprintf(full_path, sizeof(full_path), "/user/hand/%s", path);
	Q_strlcpy(info.actionName, name, sizeof(info.actionName));
	Q_strlcpy(info.localizedActionName, name, sizeof(info.localizedActionName));

	if (XR_FAILED(xrStringToPath(instance, full_path, &binding->binding)) ||
		XR_FAILED(xrCreateAction(input.set, &info, action)))
	{
		Com_Printf("OpenXR: could not create action %s\n", name);
		return false;
	}
	binding->action = *action;
	return true;
}

bool
VR_InputInit(XrInstance instance, XrSession session)
{
	XrActionSuggestedBinding bindings[ARRLEN(buttons) + 2];
	XrInteractionProfileSuggestedBinding suggested = {
		.type = XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING,
		.countSuggestedBindings = ARRLEN(bindings), .suggestedBindings = bindings
	};
	XrActionSetCreateInfo set_info = {
		.type = XR_TYPE_ACTION_SET_CREATE_INFO,
		.actionSetName = "gameplay", .localizedActionSetName = "Gameplay"
	};
	XrSessionActionSetsAttachInfo attach = {
		.type = XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO,
		.countActionSets = 1, .actionSets = &input.set
	};

	if (XR_FAILED(xrStringToPath(instance, "/interaction_profiles/oculus/touch_controller",
		&suggested.interactionProfile)) || XR_FAILED(xrCreateActionSet(instance, &set_info, &input.set)))
	{
		return false;
	}

	for (size_t i = 0; i < ARRLEN(buttons); i++)
	{
		if (!CreateAction(instance, XR_ACTION_TYPE_BOOLEAN_INPUT, buttons[i].name,
			buttons[i].path, &input.button[i], &bindings[i]))
		{
			VR_InputShutdown();
			return false;
		}
	}

	if (!CreateAction(instance, XR_ACTION_TYPE_VECTOR2F_INPUT, "move", "left/input/thumbstick",
			&input.stick[0], &bindings[ARRLEN(buttons)]) ||
		!CreateAction(instance, XR_ACTION_TYPE_VECTOR2F_INPUT, "turn", "right/input/thumbstick",
			&input.stick[1], &bindings[ARRLEN(buttons) + 1]) ||
		XR_FAILED(xrSuggestInteractionProfileBindings(instance, &suggested)) ||
		XR_FAILED(xrAttachSessionActionSets(session, &attach)))
	{
		VR_InputShutdown();
		return false;
	}
	input.session = session;
	input.snap_angle = Cvar_Get("vr_snapturn_angle", "30", CVAR_ARCHIVE);
	return true;
}

static input_mode_t
InputMode(void)
{
	if (cls.key_dest != key_game || cls.state != ca_active)
	{
		return MENU;
	}
	return (cl.frame.playerstate.stats[STAT_LAYOUTS] & LAYOUT_QUARTERMASTER) ? SHOP : GAME;
}

static void
SendKey(int key, bool down)
{
	int previous = Key_GetEventGamepadIndex();
	Key_SetEventGamepadIndex(0);
	Key_Event(key, down, true);
	Key_SetEventGamepadIndex(previous);
}

static void
TapKey(int key)
{
	SendKey(key, true);
	SendKey(key, false);
}

static void
ReleaseInput(void)
{
	if (input.mode == GAME)
	{
		for (size_t i = 0; i < ARRLEN(buttons); i++)
		{
			if (input.pressed[i])
			{
				SendKey(buttons[i].game, false);
			}
		}
		IN_ResetADSState();
	}
	input.movement = (XrVector2f){0};
	input.pending_yaw = 0;
	memset(input.pressed, 0, sizeof(input.pressed));
	input.mode = NO_INPUT;
}

void
VR_InputShutdown(void)
{
	ReleaseInput();
	if (input.set != XR_NULL_HANDLE)
	{
		xrDestroyActionSet(input.set);
	}
	memset(&input, 0, sizeof(input));
}

/* Require a return near center before another step. A diagonal can only
 * perform one action, even if it moves across the 45-degree boundary. */
static void
ReadStick(int hand, XrVector2f stick)
{
	float radius = hypotf(stick.x, stick.y);
	if (radius < 0.35f)
	{
		input.deflected[hand] = false;
	}
	if (input.deflected[hand])
	{
		return;
	}

	if (input.mode == GAME && hand == 0)
	{
		float scale = radius > 0.1f ?
			powf((fminf(radius, 1.0f) - 0.1f) / 0.9f, 2.2f) / radius : 0;
		input.movement = (XrVector2f){stick.x * scale, stick.y * scale};
		return;
	}

	if (radius < 0.7f)
	{
		return;
	}
	input.deflected[hand] = true;

	bool horizontal = fabsf(stick.x) > fabsf(stick.y);
	if (input.mode != GAME)
	{
		TapKey(horizontal ? (stick.x > 0 ? K_RIGHTARROW : K_LEFTARROW) :
			(stick.y > 0 ? K_UPARROW : K_DOWNARROW));
	}
	else if (horizontal)
	{
		float angle = Q_clamp(input.snap_angle->value, 0.0f, 90.0f);
		input.pending_yaw += stick.x > 0 ? -angle : angle;
	}
	else
	{
		Cbuf_AddText(stick.y > 0 ? "weapprev\n" : "weapnext\n");
	}
}

void
VR_InputUpdate(bool focused)
{
	XrActiveActionSet active = {.actionSet = input.set};
	XrActionsSyncInfo sync = {
		.type = XR_TYPE_ACTIONS_SYNC_INFO,
		.countActiveActionSets = 1, .activeActionSets = &active
	};
	XrActionStateGetInfo get = {.type = XR_TYPE_ACTION_STATE_GET_INFO};

	/* XR_SESSION_NOT_FOCUSED is a positive status and must release keys. */
	if (!focused || !input.session || xrSyncActions(input.session, &sync) != XR_SUCCESS)
	{
		ReleaseInput();
		return;
	}

	input_mode_t mode = InputMode();
	bool changed = mode != input.mode;
	if (changed)
	{
		ReleaseInput();
		input.mode = mode;
		input.deflected[0] = input.deflected[1] = true;
	}

	for (size_t i = 0; i < ARRLEN(buttons); i++)
	{
		XrActionStateBoolean state = {.type = XR_TYPE_ACTION_STATE_BOOLEAN};
		get.action = input.button[i];
		bool down = XR_SUCCEEDED(xrGetActionStateBoolean(input.session, &get, &state)) &&
			state.isActive && state.currentState;
		/* A held confirm must never become a shot on exiting the menu.
		 * Suppress its matching key-up too, so it cannot release a binding
		 * that wasn't pressed in this mode. */
		if (changed || input.blocked[i])
		{
			input.blocked[i] = down;
			continue;
		}
		if (down == input.pressed[i])
		{
			continue;
		}
		input.pressed[i] = down;
		if (mode == GAME)
		{
			SendKey(buttons[i].game, down);
		}
		else if (down)
		{
			int key = mode == SHOP ? buttons[i].shop : buttons[i].menu;
			if (key)
			{
				TapKey(key);
			}
		}
		if (mode != InputMode())
		{
			ReleaseInput();
			return;
		}
	}

	for (int hand = 0; hand < 2; hand++)
	{
		XrActionStateVector2f state = {.type = XR_TYPE_ACTION_STATE_VECTOR2F};
		get.action = input.stick[hand];
		if (XR_FAILED(xrGetActionStateVector2f(input.session, &get, &state)) || !state.isActive)
		{
			input.deflected[hand] = true;
			if (!hand)
			{
				input.movement = (XrVector2f){0};
			}
			continue;
		}
		ReadStick(hand, state.currentState);
	}
}

void
VR_ApplyInput(usercmd_t *cmd)
{
	if (input.mode == GAME && InputMode() == GAME)
	{
		cmd->forwardmove += cl_forwardspeed->value * input.movement.y;
		cmd->sidemove += cl_sidespeed->value * input.movement.x;
		cl.viewangles[YAW] += input.pending_yaw;
	}
	input.pending_yaw = 0;
}
