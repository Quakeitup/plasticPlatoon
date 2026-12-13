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
#include "vr_math.h"
#include "vr_vehicle.h"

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

typedef struct
{
	XrAction action;
	XrSpace space;
} pose_action_t;

static struct
{
	XrSession session;
	XrActionSet set;
	XrAction button[ARRLEN(buttons)], stick[2];
	pose_action_t aim[2], grip[2];
	XrPosef grip_pose[2];
	bool grip_valid[2];
	input_mode_t mode;
	bool pressed[ARRLEN(buttons)], blocked[ARRLEN(buttons)], deflected[2];
	XrVector2f movement;
	float pending_yaw;
	cvar_t *snap_angle, *aim_hand;
	bool pose_valid, aiming;
	float pitch, yaw_offset, roll;
	vec3_t aim_angles;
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

static void
CreatePoseSpace(XrSession session, pose_action_t *pose, const char *name)
{
	XrActionSpaceCreateInfo space = {.type = XR_TYPE_ACTION_SPACE_CREATE_INFO,
		.action = pose->action, .poseInActionSpace.orientation.w = 1};
	if (XR_FAILED(xrCreateActionSpace(session, &space, &pose->space)))
	{
		pose->space = XR_NULL_HANDLE;
		Com_Printf("OpenXR: %s unavailable\n", name);
	}
}

bool
VR_InputInit(XrInstance instance, XrSession session)
{
	XrActionSuggestedBinding bindings[ARRLEN(buttons) + 6];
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
		!CreateAction(instance, XR_ACTION_TYPE_POSE_INPUT, "right_aim", "right/input/aim/pose",
			&input.aim[0].action, &bindings[ARRLEN(buttons) + 2]) ||
		!CreateAction(instance, XR_ACTION_TYPE_POSE_INPUT, "left_aim", "left/input/aim/pose",
			&input.aim[1].action, &bindings[ARRLEN(buttons) + 3]) ||
		!CreateAction(instance, XR_ACTION_TYPE_POSE_INPUT, "right_grip_pose", "right/input/grip/pose",
			&input.grip[0].action, &bindings[ARRLEN(buttons) + 4]) ||
		!CreateAction(instance, XR_ACTION_TYPE_POSE_INPUT, "left_grip_pose", "left/input/grip/pose",
			&input.grip[1].action, &bindings[ARRLEN(buttons) + 5]) ||
		XR_FAILED(xrSuggestInteractionProfileBindings(instance, &suggested)) ||
		XR_FAILED(xrAttachSessionActionSets(session, &attach)))
	{
		VR_InputShutdown();
		return false;
	}
	for (int i = 0; i < 2; ++i)
	{
		CreatePoseSpace(session, &input.aim[i], i ? "left aim" : "right aim");
		CreatePoseSpace(session, &input.grip[i], i ? "left grip" : "right grip");
	}
	input.session = session;
	input.snap_angle = Cvar_Get("vr_snapturn_angle", "30", CVAR_ARCHIVE);
	input.aim_hand = Cvar_Get("vr_aim_hand", "1", CVAR_ARCHIVE);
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
	input.pose_valid = input.aiming = false;
	input.grip_valid[0] = input.grip_valid[1] = false;
	memset(input.pressed, 0, sizeof(input.pressed));
	input.mode = NO_INPUT;
}

void
VR_InputShutdown(void)
{
	ReleaseInput();
	for (int i = 0; i < 2; ++i)
	{
		if (input.aim[i].space) xrDestroySpace(input.aim[i].space);
		if (input.grip[i].space) xrDestroySpace(input.grip[i].space);
	}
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

int
VR_AimHand(void)
{
	if (!input.aim_hand) return -1;
	return input.aim_hand->value == 1 ? 0 : input.aim_hand->value == 2 ? 1 : -1;
}

/* Aim needs only orientation. A visible hand also needs current position. */
static bool
ReadPose(pose_action_t action, XrSpace local, XrTime time, bool position, XrPosef *pose)
{
	XrActionStateGetInfo get = {.type = XR_TYPE_ACTION_STATE_GET_INFO, .action = action.action};
	XrActionStatePose state = {.type = XR_TYPE_ACTION_STATE_POSE};
	XrSpaceLocation location = {.type = XR_TYPE_SPACE_LOCATION};
	XrSpaceLocationFlags flags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
		XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
	if (position) flags |= XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
	if (!action.space || xrGetActionStatePose(input.session, &get, &state) != XR_SUCCESS ||
		!state.isActive || xrLocateSpace(action.space, local, time, &location) != XR_SUCCESS ||
		(location.locationFlags & flags) != flags) return false;
	const XrQuaternionf q = location.pose.orientation;
	const XrVector3f p = location.pose.position;
	float norm = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
	if (!(norm > 0.99f && norm < 1.01f) ||
		(position && (!isfinite(p.x) || !isfinite(p.y) || !isfinite(p.z)))) return false;
	*pose = location.pose;
	return true;
}

bool
VR_GripPose(int hand, XrPosef *pose, bool *squeezed)
{
	if (hand < 0 || hand >= 2 || !input.grip_valid[hand] || InputMode() != GAME) return false;
	*pose = input.grip_pose[hand];
	*squeezed = false;
	for (size_t i = 0; i < ARRLEN(buttons); i++)
		if (buttons[i].game == (hand ? K_BTN_BACK : K_SHOULDER_RIGHT))
			*squeezed = input.pressed[i];
	return true;
}

static void
ReadControllers(XrSpace local, XrTime time, XrQuaternionf head)
{
	int hand = VR_AimHand();
	if (hand < 0) return;
	for (int i = 0; i < 2; i++)
		input.grip_valid[i] = ReadPose(input.grip[i], local, time, true, &input.grip_pose[i]);
	XrPosef pose;
	if (!ReadPose(input.aim[hand], local, time, false, &pose)) return;

	vec3_t aim, look;
	VR_Angles(pose.orientation, aim);
	VR_Angles(head, look);
	input.pitch = Q_clamp(aim[PITCH], -89.0f, 89.0f);
	input.roll = aim[ROLL];
	input.yaw_offset = remainderf(aim[YAW] - look[YAW], 360.0f);
	input.pose_valid = true;
}

void
VR_InputUpdate(bool focused, XrSpace local, XrTime time, XrQuaternionf head)
{
	input.pose_valid = input.aiming = false;
	input.grip_valid[0] = input.grip_valid[1] = false;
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
		if (xrGetActionStateBoolean(input.session, &get, &state) != XR_SUCCESS || !state.isActive)
		{
			/* A lost device must release its keys. Require an observed up
			 * before accepting another press after it reconnects. */
			if (mode == GAME && input.pressed[i]) SendKey(buttons[i].game, false);
			input.pressed[i] = false;
			input.blocked[i] = true;
			continue;
		}
		bool down = state.currentState;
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
	if (mode == GAME) ReadControllers(local, time, head);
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

/* The camera keeps cl.viewangles. Only the ordinary player command and its
 * local prediction use the controller direction. No pose data goes on the wire. */
void
VR_ApplyAim(usercmd_t *cmd)
{
	const player_state_t *ps = &cl.frame.playerstate;
	input.aiming = false;
	bool tank = VR_TankDriver(ps);
	if (!input.pose_valid || InputMode() != GAME) return;
	if (!tank && (ps->pmove.pm_type != PM_NORMAL ||
		(ps->pmove.pm_flags & (PMF_ON_LADDER | PMF_COOP_DOWNED | PMF_TIME_TELEPORT |
			PMF_NO_PREDICTION | PMF_CHUTE_OPEN | PMF_WALL_RUN | PMF_GRAPPLING)) ||
		(cl.predicted_pm_flags & PMF_ON_LADDER) || (ps->rdflags & RDF_UNDERWATER) ||
		ps->stats[STAT_DM_MOUNT] || VR_HelicopterPilot(ps)))
		return;

	/* Pmove interprets the stick in command space. Rotate it back so that
	 * pushing forward still walks where the player looks, even mid-snap. */
	if (!tank)
	{
		const float c = cosf(input.yaw_offset / VR_DEGREES);
		const float s = sinf(input.yaw_offset / VR_DEGREES);
		const float forward = cmd->forwardmove, side = cmd->sidemove;
		cmd->forwardmove = lroundf(forward * c - side * s);
		cmd->sidemove = lroundf(forward * s + side * c);
	}
	cmd->angles[YAW] = ANGLE2SHORT(cl.viewangles[YAW] + input.yaw_offset);
	cmd->angles[PITCH] = ANGLE2SHORT(input.pitch - SHORT2ANGLE(ps->pmove.delta_angles[PITCH]));
	for (int i = 0; i < 3; ++i)
		input.aim_angles[i] = SHORT2ANGLE(cmd->angles[i] + ps->pmove.delta_angles[i]);
	input.aim_angles[ROLL] = input.roll; /* local model only */
	input.aiming = true;
}

bool
VR_ControllerAim(vec3_t angles)
{
	if (!input.aiming) return false;
	if (angles) VectorCopy(input.aim_angles, angles);
	return true;
}
