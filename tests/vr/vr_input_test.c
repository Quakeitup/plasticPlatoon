/* SPDX-License-Identifier: GPL-2.0-or-later
 * Exercise the Touch input path without a headset or loader.
 * cc -std=c11 -D_DEFAULT_SOURCE -I<OpenXR include> tests/vr/vr_input_test.c -lm
 */
#define YQ2OSTYPE "test"
#define YQ2ARCH "test"
#include "../../src/client/vr/vr_input.c"

client_state_t cl;
client_static_t cls;
static cvar_t speed = {.value = 200}, snap = {.value = 30}, hand = {.value = 1};
cvar_t *cl_forwardspeed = &speed, *cl_sidespeed = &speed;
static int presses[K_LAST], releases[K_LAST], cycles;
static int gamepad = -1, sets;
static bool trigger, a, menu, reject_attach, trigger_lost;
static int spaces;
static bool pose_active;
static XrQuaternionf head = {.w = 1}, right_aim, left_aim;
static XrPosef grips[2];
static bool grip_lost[2], squeeze;
static XrSpaceLocationFlags tracking = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
	XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
static XrSpace local = (XrSpace)&cl;
static XrVector2f move, turn;
static XrResult status;

void Com_Printf(const char *fmt, ...) {}
int Q_strlcpy(char *dst, const char *src, int n) { return snprintf(dst, n, "%s", src); }
cvar_t *Cvar_Get(const char *name, const char *value, int flags)
{
	return !strcmp(name, "vr_aim_hand") ? &hand : &snap;
}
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
	assert(!spaces && sets-- == 1);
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
	if (!strcmp(info->actionName, "right_aim")) *action = (XrAction)&right_aim;
	if (!strcmp(info->actionName, "left_aim")) *action = (XrAction)&left_aim;
	if (!strcmp(info->actionName, "left_grip")) *action = (XrAction)&squeeze;
	if (!strcmp(info->actionName, "right_grip_pose")) *action = (XrAction)&grips[0];
	if (!strcmp(info->actionName, "left_grip_pose")) *action = (XrAction)&grips[1];
	if (*action == (XrAction)&right_aim || *action == (XrAction)&left_aim ||
		*action == (XrAction)&grips[0] || *action == (XrAction)&grips[1])
		assert(info->actionType == XR_ACTION_TYPE_POSE_INPUT);
	return XR_SUCCESS;
}
XrResult xrSuggestInteractionProfileBindings(XrInstance instance,
	const XrInteractionProfileSuggestedBinding *info)
{
	assert(info->countSuggestedBindings == 17);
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
	state->isActive = !(trigger_lost && get->action == (XrAction)&trigger);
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

XrResult xrCreateActionSpace(XrSession session, const XrActionSpaceCreateInfo *info, XrSpace *space)
{
	assert(info->poseInActionSpace.orientation.w == 1);
	*space = (XrSpace)info->action;
	spaces++;
	return XR_SUCCESS;
}
XrResult xrDestroySpace(XrSpace space)
{
	assert(spaces-- > 0);
	return XR_SUCCESS;
}
XrResult xrGetActionStatePose(XrSession session, const XrActionStateGetInfo *get, XrActionStatePose *state)
{
	state->isActive = pose_active;
	return XR_SUCCESS;
}
XrResult xrLocateSpace(XrSpace space, XrSpace base, XrTime time, XrSpaceLocation *location)
{
	assert(base == local && time == 12345);
	for (int i = 0; i < 2; ++i)
	{
		if (space != (XrSpace)&grips[i]) continue;
		location->locationFlags = tracking | XR_SPACE_LOCATION_POSITION_VALID_BIT;
		if (!grip_lost[i]) location->locationFlags |= XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
		location->pose = grips[i];
		return XR_SUCCESS;
	}
	assert(space == (XrSpace)&right_aim || space == (XrSpace)&left_aim);
	location->locationFlags = tracking;
	location->pose.orientation = *(XrQuaternionf *)space;
	return XR_SUCCESS;
}

static usercmd_t frame(void)
{
	usercmd_t cmd = {0};
	VR_InputUpdate(true, local, 12345, head);
	VR_ApplyInput(&cmd);
	cmd.angles[YAW] = ANGLE2SHORT(cl.viewangles[YAW]);
	VR_ApplyAim(&cmd);
	assert(gamepad == -1);
	return cmd;
}

static void test_aim(void)
{
	const float c = sqrtf(.5f);
	vec3_t aim;
	pose_active = true;
	right_aim = (XrQuaternionf){0, c, 0, c};
	left_aim = (XrQuaternionf){0, -c, 0, c};
	move.y = turn.x = 1;
	cl.frame.playerstate.pmove.delta_angles[YAW] = ANGLE2SHORT(45);
	cl.frame.playerstate.pmove.delta_angles[PITCH] = ANGLE2SHORT(15);
	usercmd_t cmd = frame();
	assert(VR_ControllerAim(aim) && cl.viewangles[YAW] == -30);
	assert(cmd.forwardmove == 0 && cmd.sidemove == 200);
	assert(fabsf(aim[YAW] - 105) < .01f && fabsf(aim[PITCH]) < .01f);
	assert(cmd.angles[ROLL] == 0);
	hand.value = 2;
	cmd = frame();
	assert(VR_ControllerAim(aim) && fabsf(aim[YAW] + 75) < .01f);
	assert(cmd.forwardmove == 0 && cmd.sidemove == -200);
	/* Head and hand turned together, with the same game yaw offset. */
	head = left_aim;
	cmd = frame();
	assert(cmd.forwardmove == 200 && cmd.sidemove == 0);
	left_aim = (XrQuaternionf){c, 0, 0, c};
	frame();
	assert(VR_ControllerAim(aim) && fabsf(aim[PITCH] + 89) < .01f);

	/* No sticky old orientation across tracking loss or special movement. */
	tracking = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
	assert(frame().forwardmove == 200 && !VR_ControllerAim(NULL));
	tracking |= XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
	hand.value = 0;
	assert(frame().forwardmove == 200 && !VR_ControllerAim(NULL));
	hand.value = 1;
	cl.frame.playerstate.pmove.pm_flags = PMF_ON_LADDER;
	assert(frame().forwardmove == 200 && !VR_ControllerAim(NULL));
	cl.frame.playerstate.pmove.pm_flags = 0;
	cl.frame.playerstate.pmove.pm_type = PM_VEHICLE;
	assert(frame().forwardmove == 200 && !VR_ControllerAim(NULL));
	cl.frame.playerstate.stats[STAT_VEHICLE_ENTITY] = 123;
	cl.frame.playerstate.pmove.pm_flags = PMF_NO_PREDICTION;
	cmd = frame();
	assert(VR_ControllerAim(NULL) && cmd.forwardmove == 200 && !cmd.sidemove);
	cl.frame.playerstate.stats[STAT_LAYOUTS] = LAYOUT_JEEP_DRIVER;
	assert(frame().forwardmove == 200 && !VR_ControllerAim(NULL));
	cl.frame.playerstate.stats[STAT_LAYOUTS] = cl.frame.playerstate.stats[STAT_VEHICLE_ENTITY] = 0;
	cl.frame.playerstate.pmove.pm_flags = 0;
	cl.frame.playerstate.pmove.pm_type = PM_NORMAL;
	frame();
	assert(VR_ControllerAim(NULL));
	VR_InputUpdate(false, local, 12345, head);
	assert(!VR_ControllerAim(NULL));
	move.y = turn.x = cl.viewangles[YAW] = 0;
	pose_active = false;
	frame();
}

static void test_grips(void)
{
	XrPosef pose;
	bool down;
	assert(spaces == 4);
	head = (XrQuaternionf){.w = 1};
	right_aim = (XrQuaternionf){0, 0, sqrtf(.5f), sqrtf(.5f)};
	grips[0] = (XrPosef){head, {.2f, -.3f, -.4f}};
	grips[1] = (XrPosef){head, {-.2f, -.3f, -.4f}};
	pose_active = true;
	squeeze = true;
	usercmd_t cmd = frame();
	vec3_t angles;
	assert(VR_ControllerAim(angles) && fabsf(angles[ROLL] + 90) < .01f && cmd.angles[ROLL] == 0);
	assert(VR_AimHand() == 0 && VR_GripPose(0, &pose, &down) && !down && pose.position.x == .2f);
	assert(VR_GripPose(1, &pose, &down) && down && pose.position.x == -.2f);
	grip_lost[0] = true;
	squeeze = false;
	frame();
	assert(!VR_GripPose(0, &pose, &down) && VR_ControllerAim(NULL));
	assert(VR_GripPose(1, &pose, &down) && !down);
	grip_lost[0] = false;
	grips[1].position.z = NAN;
	frame();
	assert(VR_GripPose(0, &pose, &down) && !VR_GripPose(1, &pose, &down));
	VR_InputUpdate(false, local, 12345, head);
	assert(!VR_GripPose(0, &pose, &down));
	pose_active = false;
	frame();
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
	test_aim();
	test_grips();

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
	trigger = true;
	frame();
	trigger_lost = true;
	frame();
	trigger_lost = false;
	frame();
	assert(presses[K_TRIG_RIGHT] == 2 && releases[K_TRIG_RIGHT] == 2);
	trigger = false;
	frame();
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
	assert(presses[K_TRIG_RIGHT] == 2 && cl.viewangles[YAW] == -30);

	cl.frame.playerstate.stats[STAT_LAYOUTS] = LAYOUT_QUARTERMASTER;
	frame();
	a = true;
	assert(!frame().forwardmove && presses[K_BTN_SOUTH] == 1);
	menu = true;
	frame();
	assert(presses[K_BTN_START] == 1);

	VR_InputShutdown();
	assert(!sets && !spaces);
	puts("Touch aim, movement, menus, snap turns, tracking and focus loss passed");
}
