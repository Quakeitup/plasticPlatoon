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
static cvar_t turn_mode, turn_speed = {.value = 120};
cvar_t *cl_forwardspeed = &speed, *cl_sidespeed = &speed;
static int presses[K_LAST], releases[K_LAST], cycles, next_cycles;
static int gamepad = -1, sets;
static float trigger, cycle_trigger, squeeze, grenade_grip;
static bool a, x, y, right_click, menu, reject_attach, trigger_lost;
static bool aim_held, use_held;
static int spaces;
static bool pose_active;
static XrQuaternionf head = {.w = 1}, right_aim, left_aim;
static XrPosef grips[2];
static bool grip_lost[2];
static XrSpaceLocationFlags tracking = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
	XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
static XrSpace local = (XrSpace)&cl;
static XrVector2f move, turn;
static XrResult status;
static XrTime pose_time = 12345;
static bool scoped;
static cvar_t smoothing = {.value = 60};
qboolean CL_ScopeAvailable(void) { return scoped; }
qboolean CL_IsKnifeEquipped(const player_state_t *ps) { return ps->gunindex == 2; }

void Com_Printf(const char *fmt, ...) {}
int Q_strlcpy(char *dst, const char *src, int n) { return snprintf(dst, n, "%s", src); }
cvar_t *Cvar_Get(const char *name, const char *value, int flags)
{
	if (!strcmp(name, "vr_scope_stabilization")) return &smoothing;
	if (!strcmp(name, "vr_turn_mode"))
	{
		assert(!strcmp(value, "0"));
		return &turn_mode;
	}
	if (!strcmp(name, "vr_turn_speed"))
	{
		assert(!strcmp(value, "120"));
		return &turn_speed;
	}
	if (!strcmp(name, "vr_aim_hand")) return &hand;
	assert(!strcmp(name, "vr_snapturn_angle"));
	return &snap;
}
void IN_ResetADSState(void) {}
int M_TouchMenuKey(int game_key, int menu_key) { return menu_key; }
qboolean CL_IsADSHeld(void) { return aim_held; }
qboolean CL_UsesModelADS(const player_state_t *ps) { return ps->gunindex != 0; }
qboolean CL_DualPistols(const player_state_t *ps)
{
	return (ps->stats[STAT_DM_PERKS] & (1 << PERK_DUAL_PISTOLS)) != 0;
}
void Cbuf_AddText(char *text)
{
	if (!strcmp(text, "weapnext\n")) next_cycles++;
	else assert(!strcmp(text, "weapprev\n"));
	cycles++;
}
int Key_GetEventGamepadIndex(void) { return gamepad; }
void Key_SetEventGamepadIndex(int index) { gamepad = index; }
void Key_Event(int key, qboolean down, qboolean special)
{
	assert(gamepad == 0 && special);
	if (key == K_TRIG_LEFT) aim_held = down;
	if (key == K_BTN_WEST) use_held = down;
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
	if (!strcmp(info->actionName, "x")) *action = (XrAction)&x;
	if (!strcmp(info->actionName, "y")) *action = (XrAction)&y;
	if (!strcmp(info->actionName, "right_click")) *action = (XrAction)&right_click;
	if (!strcmp(info->actionName, "right_trigger")) *action = (XrAction)&trigger;
	if (!strcmp(info->actionName, "left_trigger")) *action = (XrAction)&cycle_trigger;
	if (!strcmp(info->actionName, "move")) *action = (XrAction)&move;
	if (!strcmp(info->actionName, "turn")) *action = (XrAction)&turn;
	if (!strcmp(info->actionName, "right_aim")) *action = (XrAction)&right_aim;
	if (!strcmp(info->actionName, "left_aim")) *action = (XrAction)&left_aim;
	if (!strcmp(info->actionName, "left_grip")) *action = (XrAction)&squeeze;
	if (!strcmp(info->actionName, "right_grip")) *action = (XrAction)&grenade_grip;
	if (!strcmp(info->actionName, "right_grip_pose")) *action = (XrAction)&grips[0];
	if (!strcmp(info->actionName, "left_grip_pose")) *action = (XrAction)&grips[1];
	if (*action == (XrAction)&right_aim || *action == (XrAction)&left_aim ||
		*action == (XrAction)&grips[0] || *action == (XrAction)&grips[1])
		assert(info->actionType == XR_ACTION_TYPE_POSE_INPUT);
	if (*action == (XrAction)&trigger || *action == (XrAction)&cycle_trigger ||
		*action == (XrAction)&squeeze || *action == (XrAction)&grenade_grip)
		assert(info->actionType == XR_ACTION_TYPE_FLOAT_INPUT);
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
	state->isActive = true;
	state->currentState = *(bool *)get->action;
	return XR_SUCCESS;
}
XrResult xrGetActionStateFloat(XrSession session, const XrActionStateGetInfo *get,
	XrActionStateFloat *state)
{
	state->isActive = !(trigger_lost && get->action == (XrAction)&trigger);
	state->currentState = *(float *)get->action;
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
	assert(base == local && time == pose_time);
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

static bool controller_hits, head_hits;
static int hook_traces;
bool VR_GrappleInReach(const usercmd_t *cmd)
{
	++hook_traces;
	return cmd->angles[YAW] == (short)ANGLE2SHORT(cl.viewangles[YAW]) ? head_hits : controller_hits;
}

static usercmd_t frame_step(float seconds)
{
	usercmd_t cmd = {0};
	pose_time += (XrTime)(seconds * 1e9f);
	VR_InputUpdate(true, local, pose_time, head);
	VR_ApplyInput(&cmd, seconds);
	cmd.angles[YAW] = ANGLE2SHORT(cl.viewangles[YAW]);
	VR_ApplyAim(&cmd, use_held, false);
	assert(gamepad == -1);
	return cmd;
}

static usercmd_t frame(void) { return frame_step(.02f); }

static void test_smooth_turn(void)
{
	turn.x = .20f;
	frame();
	assert(cl.viewangles[YAW] == 0);
	turn.x = 1;
	frame();
	frame_step(.03f);
	assert(fabsf(cl.viewangles[YAW] + 6) < .001f);
	turn = (XrVector2f){.3f, .9f};
	frame(); /* Drift onto the diagonal during a turn without changing weapon. */
	assert(cycles == 0 && cl.viewangles[YAW] < -6);
	turn = (XrVector2f){0};
	frame();
	cl.viewangles[YAW] = 0;
	turn_speed.value = 180;
	turn.x = -1;
	frame_step(.05f);
	assert(fabsf(cl.viewangles[YAW] - 9) < .001f);
	VR_InputUpdate(false, local, 12345, head);
	usercmd_t cmd = {0};
	VR_ApplyInput(&cmd, .02f);
	assert(fabsf(cl.viewangles[YAW] - 9) < .001f);
	turn = (XrVector2f){0};
	cl.viewangles[YAW] = 0;
	turn_mode.value = 1;
	frame();
}

static void test_stick_cycles(void)
{
	for (int snap_turn = 0; snap_turn <= 1; snap_turn++)
	{
		turn_mode.value = snap_turn;
		for (int dir = -1; dir <= 1; dir += 2)
		{
			int before = cycles, next_before = next_cycles;
			cl.viewangles[YAW] = 0;
			/* A fast diagonal can cross both thresholds in the first frame. */
			turn = (XrVector2f){.4f * dir, .9f * dir};
			frame();
			turn = (XrVector2f){0, dir};
			frame();
			assert(cycles == before);
			turn = (XrVector2f){dir, 0};
			frame();
			assert(cl.viewangles[YAW] * dir < 0 && cycles == before);
			turn = (XrVector2f){0};
			frame();

			/* Start sideways below the snap threshold, then roll vertically. */
			turn = (XrVector2f){.5f * dir, 0};
			frame();
			turn = (XrVector2f){0, dir};
			frame();
			assert(cycles == before);
			turn = (XrVector2f){0};
			frame();

			/* A deliberate push gives one step, even if held or rolled sideways. */
			float yaw = cl.viewangles[YAW];
			turn = (XrVector2f){.1f, .84f * dir};
			frame();
			assert(cycles == before);
			turn.y = .85f * dir;
			frame();
			assert(cycles == before + 1 && next_cycles == next_before + (dir < 0));
			frame();
			turn = (XrVector2f){dir, 0};
			frame();
			assert(cycles == before + 1 && cl.viewangles[YAW] == yaw);
			turn = (XrVector2f){0};
			frame();
		}
	}
	cycles = next_cycles = 0;
	cl.viewangles[YAW] = 0;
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
	/* Looking up to swim does not hide the held mesh. The attack command
	 * still follows the same controller ray as the visible underwater dot. */
	cl.frame.playerstate.rdflags = RDF_UNDERWATER;
	usercmd_t swim = {.forwardmove = 200, .angles = {ANGLE2SHORT(-25), ANGLE2SHORT(-30), 0}};
	VR_ApplyAim(&swim, false, false);
	assert(VR_ControllerAim(aim) && swim.forwardmove == 200 && swim.sidemove == 0);
	assert(swim.angles[PITCH] == (short)ANGLE2SHORT(-25));
	VR_ApplyAim(&swim, false, true);
	assert(VR_ControllerAim(aim) && swim.angles[YAW] == cmd.angles[YAW]);
	assert(swim.sidemove == cmd.sidemove && swim.angles[PITCH] == cmd.angles[PITCH]);
	cl.frame.playerstate.rdflags = 0;
	cl.frame.playerstate.stats[STAT_DM_PERKS] = 1 << PERK_GRAPPLING_HOOK;
	usercmd_t look = {.forwardmove = 200};
	look.angles[YAW] = ANGLE2SHORT(cl.viewangles[YAW]);
	head_hits = true;
	VR_ApplyAim(&look, true, false);
	assert(hook_traces == 2 && look.forwardmove == 200 && !look.sidemove);
	assert(look.angles[YAW] == (short)ANGLE2SHORT(cl.viewangles[YAW]));
	controller_hits = true;
	VR_ApplyAim(&look, true, false);
	assert(hook_traces == 3 && look.sidemove == 200 && look.angles[YAW] == cmd.angles[YAW]);
	controller_hits = false;
	look = (usercmd_t){.forwardmove = 200};
	VR_ApplyAim(&look, true, true);
	assert(hook_traces == 3 && look.angles[YAW] == cmd.angles[YAW]);
	cl.frame.playerstate.stats[STAT_LAYOUTS] = LAYOUT_HELICOPTER_BOARD;
	look = (usercmd_t){.forwardmove = 200};
	VR_ApplyAim(&look, true, false);
	assert(hook_traces == 3 && look.forwardmove == 200 && !VR_ControllerAim(NULL));
	cl.frame.playerstate.stats[STAT_LAYOUTS] = 0;
	cl.frame.playerstate.stats[STAT_DM_PERKS] = 0;
	cl.frame.playerstate.stats[STAT_MATCH_MODE] = MATCH_ZOMBIES;
	cl.frame.playerstate.stats[STAT_OBJECTIVE_A + 1] = 1;
	/* The basic Climbing Claw uses the same controller ray and fallback. */
	look = (usercmd_t){.forwardmove = 200};
	look.angles[YAW] = ANGLE2SHORT(cl.viewangles[YAW]);
	VR_ApplyAim(&look, true, false);
	assert(hook_traces == 5 && VR_ControllerAim(NULL) && look.forwardmove == 200);
	assert(look.angles[YAW] == (short)ANGLE2SHORT(cl.viewangles[YAW]));
	controller_hits = true;
	for (int tentacles = 0; tentacles <= 1; ++tentacles)
	{
		cl.frame.playerstate.stats[STAT_DM_PERKS] = tentacles << MUT_TENTACLES;
		look = (usercmd_t){.forwardmove = 200};
		VR_ApplyAim(&look, true, false);
		assert(hook_traces == 6 + tentacles && look.sidemove == 200 && look.angles[YAW] == cmd.angles[YAW]);
	}
	controller_hits = false;
	cl.frame.playerstate.pmove.pm_flags = PMF_GRAPPLING;
	cl.frame.playerstate.stats[STAT_GRAPPLE_FLIGHT] = GRAPPLE_VEHICLE;
	look = (usercmd_t){.forwardmove = 200};
	VR_ApplyAim(&look, false, true);
	assert(VR_ControllerAim(aim) && look.angles[YAW] == cmd.angles[YAW]);
	cl.frame.playerstate.pmove.pm_flags = 0;
	cl.frame.playerstate.stats[STAT_GRAPPLE_FLIGHT] = 0;
	cl.frame.playerstate.stats[STAT_DM_ULTIMATE] = ZULT_WINGS;
	cl.frame.playerstate.stats[STAT_DM_CHARGE] = -30;
	look = (usercmd_t){.forwardmove = 200, .angles = {ANGLE2SHORT(-25), ANGLE2SHORT(-30), 0}};
	VR_ApplyAim(&look, false, false);
	assert(look.forwardmove == 200 && look.angles[PITCH] == (short)ANGLE2SHORT(-25));
	VR_ApplyAim(&look, false, true);
	assert(VR_ControllerAim(aim) && look.sidemove == 200 && look.angles[YAW] == cmd.angles[YAW]);
	cl.frame.playerstate.stats[STAT_DM_ULTIMATE] = cl.frame.playerstate.stats[STAT_DM_CHARGE] = 0;
	cl.frame.playerstate.stats[STAT_MATCH_MODE] = MATCH_DEATHMATCH;
	cl.frame.playerstate.stats[STAT_OBJECTIVE_A + 1] = 0;
	cl.frame.playerstate.stats[STAT_DM_PERKS] = 0;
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
	x = true; /* Use faces the ladder with the headset, even before server confirmation. */
	cmd = frame();
	assert(cmd.forwardmove == 200 && cmd.sidemove == 0 && !VR_ControllerAim(NULL));
	assert(presses[K_BTN_WEST] == 1 && cmd.angles[YAW] == (short)ANGLE2SHORT(cl.viewangles[YAW]));
	x = false;
	cl.frame.playerstate.pmove.pm_flags = PMF_ON_LADDER;
	assert(frame().forwardmove == 200 && !VR_ControllerAim(NULL));
	move.y = -1;
	assert(frame().forwardmove == -200 && !VR_ControllerAim(NULL));
	move.y = 1;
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

static void test_braced_aim(void)
{
	vec3_t angles;
	int initial_presses = presses[K_TRIG_LEFT], initial_releases = releases[K_TRIG_LEFT];
	cl.frame.playerstate.pmove.delta_angles[YAW] = 0;
	cl.frame.playerstate.pmove.delta_angles[PITCH] = 0;
	cl.frame.playerstate.gunindex = 1;
	pose_active = true;
	right_aim = left_aim = head;
	grips[0] = (XrPosef){head, {0, -.30f, -.30f}};
	grips[1] = (XrPosef){head, {.10f, -.25f, -.60f}};
	move.y = 1;

	squeeze = .50f;
	assert(frame().forwardmove == 200 && !VR_WeaponBraced());
	squeeze = .65f;
	usercmd_t cmd = frame();
	assert(VR_WeaponBraced() && VR_ControllerAim(angles));
	assert(fabsf(angles[YAW] + 18.435f) < .01f && fabsf(angles[PITCH] + 8.985f) < .01f);
	assert(cmd.forwardmove == 190 && cmd.sidemove == -63);
	squeeze = .50f;
	frame();
	assert(VR_WeaponBraced() && presses[K_TRIG_LEFT] == initial_presses + 1);
	grip_lost[1] = true;
	frame();
	assert(!VR_WeaponBraced() && VR_ControllerAim(angles) && angles[YAW] == 0);
	grip_lost[1] = false;
	hand.value = 2;
	frame(); /* Right hand is now behind the firing hand. */
	assert(!VR_WeaponBraced());
	XrPosef grip = grips[0];
	grips[0] = grips[1];
	grips[1] = grip;
	frame();
	assert(VR_WeaponBraced());
	cl.frame.playerstate.stats[STAT_DM_PERKS] = 1 << PERK_DUAL_PISTOLS;
	frame();
	assert(!VR_WeaponBraced());
	cl.frame.playerstate.stats[STAT_DM_PERKS] = 0;
	squeeze = .30f;
	frame();
	assert(!VR_WeaponBraced() && releases[K_TRIG_LEFT] == initial_releases + 1);

	hand.value = 1;
	move.y = 0;
	squeeze = 0;
	pose_active = false;
	frame();
}

static float scope_sample(float degrees)
{
	float a = degrees * 0.5f / VR_DEGREES;
	right_aim = (XrQuaternionf){0, sinf(a), 0, cosf(a)};
	usercmd_t cmd = frame_step(.014f);
	vec3_t aim;
	assert(VR_ControllerAim(aim));
	assert(fabsf(aim[YAW] - SHORT2ANGLE(cmd.angles[YAW])) < .001f);
	return aim[YAW];
}

static void test_scope_filter(void)
{
	pose_active = scoped = true;
	assert(scope_sample(0) == 0);
	float small = scope_sample(.2f);
	assert(small > 0 && small < .1f);
	assert(fabsf(scope_sample(10) - 10) < .01f);
	smoothing.value = 0;
	assert(fabsf(scope_sample(10.2f) - 10.2f) < .01f);
	smoothing.value = 60;
	assert(fabsf(scope_sample(179.9f) - 179.9f) < .01f);
	assert(scope_sample(-179.9f) > 179.9f);
	pose_active = false;
	frame();
	pose_active = true;
	assert(fabsf(scope_sample(-179.8f) + 179.8f) < .01f);
	scoped = false;
	assert(fabsf(scope_sample(-179.6f) + 179.6f) < .01f);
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
	left_aim = head;
	grips[1] = (XrPosef){{sqrtf(.5f), 0, 0, sqrtf(.5f)}, {-.2f, -.3f, -.4f}};
	pose_active = true;
	squeeze = true;
	usercmd_t cmd = frame();
	vec3_t angles;
	assert(VR_ControllerAim(angles) && fabsf(angles[ROLL] + 90) < .01f && cmd.angles[ROLL] == 0);
	assert(VR_AimHand() == 0 && VR_GripPose(0, &pose, &down) && !down && pose.position.x == .2f);
	assert(VR_GripPose(1, &pose, &down) && down && pose.position.x == -.2f);
	VR_Angles(pose.orientation, angles);
	assert(fabsf(angles[PITCH]) < .01f && fabsf(angles[ROLL]) < .01f);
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

static bool swing_sample(float x)
{
	grips[0].position.x = x;
	cls.forcePacket = false;
	usercmd_t cmd = frame_step(.015f);
	assert(!!(cmd.buttons & BUTTON_ATTACK) == !!cls.forcePacket);
	return cmd.buttons & BUTTON_ATTACK;
}

static void test_knife(void)
{
	player_state_t *ps = &cl.frame.playerstate;
	head = left_aim = right_aim = (XrQuaternionf){.w = 1};
	grips[0] = grips[1] = (XrPosef){head, {0, -.25f, -.35f}};
	pose_active = true;
	ps->gunindex = 2;
	assert(VR_MotionKnife() && !swing_sample(0));
	/* Slow repositioning, jitter and offhand movement. */
	for (int i = 1; i <= 12; ++i)
	{
		grips[1].position.x += .03f;
		assert(!swing_sample(.008f * i));
	}
	assert(!swing_sample(.13f) && !swing_sample(.10f));
	assert(!swing_sample(.10f));
	assert(!swing_sample(.13f) && swing_sample(.16f));
	assert(!swing_sample(.19f) && !swing_sample(.22f));
	/* A fresh stroke during recovery is consumed, even if the server
	 * returns to idle while the controller is still moving. */
	ps->gunframe = 4;
	assert(!swing_sample(.22f) && !swing_sample(.19f) && !swing_sample(.16f));
	ps->gunframe = 0;
	assert(!swing_sample(.13f) && !swing_sample(.10f));
	assert(!swing_sample(.10f) && !swing_sample(.07f) && swing_sample(.04f));

	/* Reacquisition, a long frame, and switching items reset the stroke. */
	grip_lost[0] = true;
	assert(!swing_sample(.1f));
	grip_lost[0] = false;
	assert(!swing_sample(.16f) && !swing_sample(.19f));
	pose_time += 100000000;
	assert(!swing_sample(.22f));
	ps->gunindex = 1;
	assert(!VR_MotionKnife() && !swing_sample(.25f) && !swing_sample(.28f));
	ps->gunindex = 2;
	assert(!swing_sample(.31f));
	ps->pmove.pm_flags = PMF_ON_LADDER;
	assert(!swing_sample(.34f) && !swing_sample(.37f));
	ps->pmove.pm_flags = 0;
	assert(!swing_sample(.40f));

	/* Left-handed wrist arc without translation. */
	hand.value = 2;
	assert(!swing_sample(.40f));
	left_aim = (XrQuaternionf){0, sinf(.09f), 0, cosf(.09f)};
	assert(!swing_sample(.40f));
	left_aim = (XrQuaternionf){0, sinf(.18f), 0, cosf(.18f)};
	assert(swing_sample(.40f));
	hand.value = 0;
	assert(!VR_MotionKnife() && !swing_sample(.40f));
	hand.value = 1;
	ps->gunindex = 0;
	pose_active = false;
	frame();
	puts("Touch knife swings, recovery, wrist arcs and tracking resets passed");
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
	test_smooth_turn();
	test_stick_cycles();
	test_aim();
	test_grips();
	test_braced_aim();
	test_scope_filter();
	test_knife();

	y = true;
	frame();
	assert(presses[K_BTN_BACK] == 1 && !presses[K_BTN_NORTH]);
	y = false;
	right_click = true;
	frame();
	assert(presses[K_BTN_NORTH] == 1 && !presses[K_STICK_RIGHT]);
	right_click = false;
	cycle_trigger = 1;
	grenade_grip = 1;
	frame();
	frame();
	assert(presses[K_STICK_RIGHT] == 1 && presses[K_SHOULDER_RIGHT] == 1 && !aim_held);
	assert(!strcmp(VR_TouchButtonName(K_BTN_BACK), "Y") &&
		!strcmp(VR_TouchButtonName(K_TRIG_LEFT), "Left Grip") &&
		!strcmp(VR_TouchButtonName(K_STICK_RIGHT), "Left Trigger") &&
		!strcmp(VR_TouchButtonName(K_BTN_NORTH), "Right Stick"));
	cycle_trigger = grenade_grip = 0;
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
	cl.frame.playerstate.stats[STAT_LAYOUTS] |= LAYOUT_COLLECTION;
	int west = presses[K_BTN_WEST], north = presses[K_BTN_NORTH];
	menu = a = x = y = false;
	frame();
	x = y = true;
	frame();
	assert(presses[K_BTN_WEST] == west + 1 && presses[K_BTN_NORTH] == north + 1);

	VR_InputShutdown();
	assert(!sets && !spaces);
	puts("Touch controls, stick cycling, scope stabilization, braced aim, ladders, turns and tracking passed");
}
