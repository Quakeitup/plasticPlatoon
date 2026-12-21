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
enum { TOUCH_LEFT_GRIP, TOUCH_RIGHT_GRIP };

static const struct
{
	const char *name, *path;
	char *label;
	bool analog;
	int game, menu, shop;
} buttons[] = {
	/* Keep the existing configurable gamepad bindings behind the Touch layout. */
	[TOUCH_LEFT_GRIP] = {"left_grip", "left/input/squeeze/value", "Left Grip", true, K_TRIG_LEFT, 0, K_SHOULDER_LEFT},
	[TOUCH_RIGHT_GRIP] = {"right_grip", "right/input/squeeze/value", "Right Grip", true, K_SHOULDER_RIGHT, 0, K_SHOULDER_RIGHT},
	{"menu", "left/input/menu/click", "Menu", false, K_ESCAPE, K_ESCAPE, K_BTN_START},
	{"a", "right/input/a/click", "A", false, K_BTN_SOUTH, K_ENTER, K_BTN_SOUTH},
	{"b", "right/input/b/click", "B", false, K_BTN_EAST, K_ESCAPE, K_ESCAPE},
	{"x", "left/input/x/click", "X", false, K_BTN_WEST, 0, 0},
	{"y", "left/input/y/click", "Y", false, K_BTN_BACK, 0, 0},
	{"left_trigger", "left/input/trigger/value", "Left Trigger", true, K_STICK_RIGHT, 0, K_TRIG_LEFT},
	{"right_trigger", "right/input/trigger/value", "Right Trigger", true, K_TRIG_RIGHT, K_ENTER, K_TRIG_RIGHT},
	{"left_click", "left/input/thumbstick/click", "Left Stick", false, K_STICK_LEFT, 0, 0},
	{"right_click", "right/input/thumbstick/click", "Right Stick", false, K_BTN_NORTH, 0, 0}
};

char *
VR_TouchButtonName(int key)
{
	for (size_t i = 0; i < ARRLEN(buttons); i++)
		if (buttons[i].game == key) return buttons[i].label;
	return NULL;
}

typedef struct
{
	XrAction action;
	XrSpace space;
} pose_action_t;

typedef struct
{
	XrTime time;
	int hand;
	XrVector3f last, start;
	bool moving, spent;
} knife_motion_t;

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
	bool turning;
	float pending_yaw, turn_axis;
	cvar_t *turn_mode, *turn_speed, *snap_angle, *aim_hand;
	bool pose_valid, aiming, braced;
	XrQuaternionf aim_orientation, head_orientation;
	vec3_t aim_angles;
	cvar_t *stabilization;
	XrTime pose_time, filtered_time;
	vec3_t filtered;
	int filtered_hand;
	bool filtered_braced;
	knife_motion_t knife;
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
		XrActionType type = buttons[i].analog ? XR_ACTION_TYPE_FLOAT_INPUT : XR_ACTION_TYPE_BOOLEAN_INPUT;
		if (!CreateAction(instance, type, buttons[i].name,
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
	input.stabilization = Cvar_Get("vr_scope_stabilization", "60", CVAR_ARCHIVE);
	input.turn_mode = Cvar_Get("vr_turn_mode", "0", CVAR_ARCHIVE);
	input.turn_speed = Cvar_Get("vr_turn_speed", "120", CVAR_ARCHIVE);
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
	input.pending_yaw = input.turn_axis = 0;
	input.turning = false;
	input.filtered_time = 0;
	input.knife.time = 0;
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

/* Require a return near center before another step or a change of action. */
static void
ReadStick(int hand, XrVector2f stick)
{
	float radius = hypotf(stick.x, stick.y);
	if (radius < 0.35f)
	{
		input.deflected[hand] = false;
		if (hand) input.turning = false;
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

	bool horizontal = fabsf(stick.x) > fabsf(stick.y);
	if (input.mode != GAME)
	{
		if (radius < 0.7f) return;
		input.deflected[hand] = true;
		TapKey(horizontal ? (stick.x > 0 ? K_RIGHTARROW : K_LEFTARROW) :
			(stick.y > 0 ? K_UPARROW : K_DOWNARROW));
		return;
	}

	/* Only a firm vertical push from center can cycle items or zoom.
	 * Even a partial turn below the snap threshold blocks cycling. */
	const float deadzone = 0.25f;
	if (fabsf(stick.x) <= deadzone)
	{
		if (input.turning || fabsf(stick.y) < 0.85f) return;
		input.deflected[hand] = true;
		Cbuf_AddText(stick.y > 0 ? "weapprev\n" : "weapnext\n");
		return;
	}

	input.turning = true;
	if (input.turn_mode->value != 1)
	{
		input.turn_axis = copysignf((fminf(fabsf(stick.x), 1.0f) - deadzone) /
			(1.0f - deadzone), stick.x);
	}
	else if (horizontal && radius >= 0.7f)
	{
		input.deflected[hand] = true;
		float angle = Q_clamp(input.snap_angle->value, 0.0f, 90.0f);
		input.pending_yaw += stick.x > 0 ? -angle : angle;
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
	*squeezed = input.pressed[hand ? TOUCH_LEFT_GRIP : TOUCH_RIGHT_GRIP];
	return true;
}

static void
ReadControllers(XrSpace local, XrTime time, XrQuaternionf head)
{
	int hand = VR_AimHand();
	if (hand < 0) return;
	/* The mesh points along the controller ray. The grip locates the palm
	 * but its orientation follows the handle and can be nearly vertical. */
	XrPosef rays[2];
	bool tracked[2];
	for (int i = 0; i < 2; i++)
	{
		tracked[i] = ReadPose(input.aim[i], local, time, false, &rays[i]);
		input.grip_valid[i] = ReadPose(input.grip[i], local, time, true, &input.grip_pose[i]);
		if (tracked[i] && input.grip_valid[i])
			input.grip_pose[i].orientation = rays[i].orientation;
	}
	if (!tracked[hand]) return;

	input.pose_time = time;
	input.aim_orientation = rays[hand].orientation;
	input.head_orientation = head;
	input.pose_valid = true;
}

static bool
ReadButton(size_t index, bool *down)
{
	XrActionStateGetInfo get = {
		.type = XR_TYPE_ACTION_STATE_GET_INFO, .action = input.button[index]
	};
	if (buttons[index].analog)
	{
		XrActionStateFloat state = {.type = XR_TYPE_ACTION_STATE_FLOAT};
		if (xrGetActionStateFloat(input.session, &get, &state) != XR_SUCCESS ||
			!state.isActive || !isfinite(state.currentState)) return false;
		/* A small gap keeps an unsteady pull from sending extra presses. */
		float threshold = input.pressed[index] || input.blocked[index] ? 0.40f : 0.55f;
		*down = state.currentState >= threshold;
		return true;
	}

	XrActionStateBoolean state = {.type = XR_TYPE_ACTION_STATE_BOOLEAN};
	if (xrGetActionStateBoolean(input.session, &get, &state) != XR_SUCCESS ||
		!state.isActive) return false;
	*down = state.currentState;
	return true;
}

void
VR_InputUpdate(bool focused, XrSpace local, XrTime time, XrQuaternionf head)
{
	input.pose_valid = input.aiming = false;
	input.grip_valid[0] = input.grip_valid[1] = false;
	input.turn_axis = 0;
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
		bool down;
		if (!ReadButton(i, &down))
		{
			/* A lost device must release its keys. Require an observed up
			 * before accepting another press after it reconnects. */
			if (mode == GAME && input.pressed[i]) SendKey(buttons[i].game, false);
			input.pressed[i] = false;
			input.blocked[i] = true;
			continue;
		}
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
			int key = mode == SHOP ? buttons[i].shop : M_TouchMenuKey(buttons[i].game, buttons[i].menu);
			/* Match the X/Y collection prompts without changing gameplay bindings. */
			if (mode == SHOP && (cl.frame.playerstate.stats[STAT_LAYOUTS] & LAYOUT_COLLECTION))
			{
				if (buttons[i].game == K_BTN_WEST) key = K_BTN_WEST;
				if (buttons[i].game == K_BTN_BACK) key = K_BTN_NORTH;
				if (buttons[i].game == K_STICK_LEFT) key = K_STICK_LEFT;
				if (buttons[i].game == K_BTN_NORTH) key = K_STICK_RIGHT;
			}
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
		if (xrGetActionStateVector2f(input.session, &get, &state) != XR_SUCCESS ||
			!state.isActive || !isfinite(state.currentState.x) || !isfinite(state.currentState.y))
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
VR_ApplyInput(usercmd_t *cmd, float seconds)
{
	if (input.mode == GAME && InputMode() == GAME)
	{
		cmd->forwardmove += cl_forwardspeed->value * input.movement.y;
		cmd->sidemove += cl_sidespeed->value * input.movement.x;
		cl.viewangles[YAW] += input.pending_yaw;
		if (input.turn_mode->value != 1)
		{
			float speed = Q_clamp(input.turn_speed->value, VR_TURN_SPEED_MIN, VR_TURN_SPEED_MAX);
			cl.viewangles[YAW] -= input.turn_axis * speed * Q_clamp(seconds, 0.0f, 0.1f);
		}
	}
	input.pending_yaw = 0;
}

/* Point from the firing grip through the support grip. The support hand
 * must be in front and far enough away to give a stable direction. */
static bool
BraceWeapon(const player_state_t *ps, vec3_t aim)
{
	int hand = VR_AimHand();
	if (hand < 0 || !input.grip_valid[hand] || !input.grip_valid[1 - hand] ||
		!CL_IsADSHeld() || !CL_UsesModelADS(ps) || CL_DualPistols(ps))
		return false;

	XrVector3f primary = input.grip_pose[hand].position;
	XrVector3f support = input.grip_pose[1 - hand].position;
	vec3_t direction = {support.x - primary.x, support.y - primary.y, support.z - primary.z};
	float length = sqrtf(DotProduct(direction, direction));
	if (length < 0.12f || length > 0.80f) return false;

	XrVector3f forward = VR_Rotate(input.aim_orientation, (XrVector3f){0, 0, -1});
	if (direction[0] * forward.x + direction[1] * forward.y + direction[2] * forward.z < 0.6f * length)
		return false;

	float horizontal = hypotf(direction[0], direction[2]);
	aim[PITCH] = atan2f(-direction[1], horizontal) * VR_DEGREES;
	if (horizontal > 0.00001f)
		aim[YAW] = atan2f(-direction[0], -direction[2]) * VR_DEGREES;
	return true;
}

/* Smooth in tracking space before applying game yaw or constructing the
 * command. The lens and reticle then see exactly the same direction. */
static void
StabilizeScope(vec3_t aim, XrTime previous)
{
	float strength = Q_clamp(input.stabilization->value, 0.0f, 100.0f) * 0.01f;
	if (strength <= 0 || !CL_ScopeAvailable()) return;

	int hand = VR_AimHand();
	if (previous && input.pose_time >= previous && input.pose_time - previous < 100000000 &&
		input.filtered_hand == hand && input.filtered_braced == input.braced)
	{
		float dt = (input.pose_time - previous) * 1e-9f;
		float pitch = aim[PITCH] - input.filtered[PITCH];
		float yaw = remainderf(aim[YAW] - input.filtered[YAW], 360.0f);
		/* Up to 80 ms time constant for tiny motions, tapering to
		 * unfiltered tracking for deliberate changes of 2 degrees. */
		float t = Q_clamp((hypotf(pitch, yaw) - 0.2f) / 1.8f, 0.0f, 1.0f);
		float retained = (1 - t * t * (3 - 2 * t)) * expf(-dt / (0.08f * strength));
		aim[PITCH] -= retained * pitch;
		aim[YAW] -= retained * yaw;
	}
	VectorCopy(aim, input.filtered);
	input.filtered_time = input.pose_time;
	input.filtered_hand = hand;
	input.filtered_braced = input.braced;
}

bool
VR_MotionKnife(void)
{
	const player_state_t *ps = &cl.frame.playerstate;
	return VR_AimHand() >= 0 && ps->pmove.pm_type == PM_NORMAL &&
		!ps->stats[STAT_SPECTATOR] && !ps->stats[STAT_DM_MOUNT] &&
		!VR_HelicopterPilot(ps) && CL_IsKnifeEquipped(ps);
}

static float
Travel(XrVector3f a, XrVector3f b)
{
	float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
	return sqrtf(x*x + y*y + z*z);
}

/* Sample a point ahead of the grip so short wrist arcs work too. OpenXR
 * local space excludes stick movement, camera motion and snap turns. */
static bool
KnifeSwing(const player_state_t *ps)
{
	knife_motion_t *motion = &input.knife;
	int hand = VR_AimHand();
	if (hand < 0 || !input.grip_valid[hand])
	{
		motion->time = 0;
		return false;
	}

	XrVector3f point = VR_Rotate(input.aim_orientation, (XrVector3f){0, 0, -.16f});
	XrVector3f grip = input.grip_pose[hand].position;
	point.x += grip.x;
	point.y += grip.y;
	point.z += grip.z;

	float dt = (input.pose_time - motion->time) * 1e-9f;
	float distance = Travel(point, motion->last);
	if (!motion->time || motion->hand != hand || dt <= 0 || dt > .08f ||
		distance > 10.0f * dt)
	{
		*motion = (knife_motion_t){.time = input.pose_time, .hand = hand, .last = point};
		return false;
	}
	motion->time = input.pose_time;
	XrVector3f last = motion->last;
	motion->last = point;

	/* Require two samples of deliberate motion and 4 cm net travel.
	 * One continuous stroke stays spent until the hand slows down. */
	float speed = distance / dt;
	if (speed < .45f) motion->spent = false;
	if (speed < 1.0f || motion->spent)
	{
		motion->moving = false;
		return false;
	}
	if (!motion->moving)
	{
		motion->moving = true;
		motion->start = last;
		return false;
	}
	if (Travel(point, motion->start) < .04f) return false;
	motion->spent = true;
	/* The knife stays on a nonzero frame through server-side recovery.
	 * Consume strokes during that time instead of queuing a later hit. */
	return ps->gunframe == 0;
}

/* The camera keeps cl.viewangles. Only the ordinary player command and its
 * local prediction use the controller direction. No pose data goes on the wire. */
void
VR_ApplyAim(usercmd_t *cmd, bool use_tap, bool firing)
{
	const player_state_t *ps = &cl.frame.playerstate;
	XrTime previous = input.filtered_time;
	input.filtered_time = 0;
	input.aiming = input.braced = false;
	bool tank = VR_TankDriver(ps);
	if (!input.pose_valid || InputMode() != GAME)
	{
		input.knife.time = 0;
		return;
	}
	/* Board and grab ladders facing the headset. A grapple instead follows
	 * the controller unless the player is interacting with nearby scenery. */
	bool grapple = use_tap && !tank && CL_HasGrapple(ps) &&
		!(ps->stats[STAT_LAYOUTS] & (LAYOUT_LADDER_GRAB | LAYOUT_HELICOPTER_BOARD |
			LAYOUT_TANK_BOARD | LAYOUT_JEEP_BOARD));
	if (!tank && ((use_tap && !grapple) || ps->pmove.pm_type != PM_NORMAL ||
		(ps->pmove.pm_flags & (PMF_ON_LADDER | PMF_COOP_DOWNED | PMF_TIME_TELEPORT |
			PMF_NO_PREDICTION | PMF_CHUTE_OPEN | PMF_WALL_RUN)) ||
		((ps->pmove.pm_flags & PMF_GRAPPLING) && ps->stats[STAT_GRAPPLE_FLIGHT] != GRAPPLE_VEHICLE) ||
		(cl.predicted_pm_flags & PMF_ON_LADDER) ||
		ps->stats[STAT_DM_MOUNT] || VR_HelicopterPilot(ps)))
	{
		input.knife.time = 0;
		return;
	}

	if (VR_MotionKnife() && !use_tap)
	{
		firing = KnifeSwing(ps);
		if (firing)
		{
			cmd->buttons |= BUTTON_ATTACK;
			cls.forcePacket = true;
		}
	}
	else input.knife.time = 0;

	usercmd_t head = *cmd;
	vec3_t aim, look;
	VR_Angles(input.aim_orientation, aim);
	VR_Angles(input.head_orientation, look);
	input.braced = !tank && BraceWeapon(ps, aim);
	if (!tank) StabilizeScope(aim, previous);
	float yaw_offset = remainderf(aim[YAW] - look[YAW], 360.0f);
	float pitch = Q_clamp(aim[PITCH], -89.0f, 89.0f);

	/* Pmove interprets the stick in command space. Rotate it back so that
	 * pushing forward still walks where the player looks, even mid-snap. */
	if (!tank)
	{
		const float c = cosf(yaw_offset / VR_DEGREES);
		const float s = sinf(yaw_offset / VR_DEGREES);
		const float forward = cmd->forwardmove, side = cmd->sidemove;
		cmd->forwardmove = lroundf(forward * c - side * s);
		cmd->sidemove = lroundf(forward * s + side * c);
	}
	cmd->angles[YAW] = ANGLE2SHORT(cl.viewangles[YAW] + yaw_offset);
	cmd->angles[PITCH] = ANGLE2SHORT(pitch - SHORT2ANGLE(ps->pmove.delta_angles[PITCH]));
	for (int i = 0; i < 3; ++i)
		input.aim_angles[i] = SHORT2ANGLE(cmd->angles[i] + ps->pmove.delta_angles[i]);
	input.aim_angles[ROLL] = aim[ROLL]; /* local model only */
	input.aiming = true;

	/* Swimming uses the command pitch for vertical movement. Keep the
	 * headset's swim direction between shots without dropping the tracked
	 * pose, which also drives the hands, sights and stereo reticle. */
	bool flying = PP_InfectedView(ps->stats) && ps->stats[STAT_DM_ULTIMATE] == ZULT_WINGS &&
		ps->stats[STAT_DM_CHARGE] < 0;
	if (((ps->rdflags & RDF_UNDERWATER) || flying) && !tank && !firing && !grapple)
		*cmd = head;

	/* Keep both hands tracked. Only the Use command and its movement
	 * basis fall back to the headset when the controller misses scenery. */
	if (grapple && !firing && !VR_GrappleInReach(cmd) && VR_GrappleInReach(&head))
		*cmd = head;
}

bool
VR_WeaponBraced(void)
{
	return input.aiming && input.braced;
}

bool
VR_ControllerAim(vec3_t angles)
{
	if (!input.aiming) return false;
	if (angles) VectorCopy(input.aim_angles, angles);
	return true;
}
