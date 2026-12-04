/* Aiming while climbing: a free crosshair inside a box, the camera turning at
 * its edge, A/D turning, the climb tilt and its hand-off to the player. */
#include "../../src/client/header/client.h"
#include <assert.h>

#define NEAR(a, b) (fabsf((a) - (b)) < 0.01f)

static pp_ladder_aim_input_t
Input(void)
{
	pp_ladder_aim_input_t in = {
		.on_ladder = true, .ladder_yaw = 0, .seconds = 0.01f, .fov_x = 90, .fov_y = 73.74f,
		.box = 0.6f, .tilt = 60, .yaw_speed = 140, .pitch_speed = 150, .side_speed = 200,
	};
	return in;
}

/* One input frame in which the mouse adds `look` to the aim. */
static void
Frame(pp_ladder_aim_t *state, vec3_t angles, float look_pitch, float look_yaw,
	usercmd_t cmd, const pp_ladder_aim_input_t *in)
{
	vec3_t from;

	VectorCopy(angles, from);
	angles[PITCH] += look_pitch;
	angles[YAW] += look_yaw;
	PP_LadderAimUpdate(state, angles, from, &cmd, in);
}

static float
Camera(const pp_ladder_aim_t *state, const vec3_t angles, int axis)
{
	return angles[axis] - state->offset[axis == PITCH ? 0 : 1];
}

static void
CheckFreeCrosshair(void)
{
	pp_ladder_aim_input_t in = Input();
	pp_ladder_aim_t state = {0};
	vec3_t angles = {0, 0, 0};
	usercmd_t none = {0};
	float limit = atanf(0.6f) * 180.0f / (float)M_PI;

	/* the mouse moves the crosshair and leaves the camera */
	Frame(&state, angles, 0, 10, none, &in);
	assert(state.active && state.manual);
	assert(NEAR(angles[YAW], 10) && NEAR(Camera(&state, angles, YAW), 0));

	/* past the edge of the box the camera turns */
	Frame(&state, angles, 0, 30, none, &in);
	assert(NEAR(angles[YAW], 40) && NEAR(state.offset[1], limit));
	assert(NEAR(Camera(&state, angles, YAW), 40 - limit));

	/* coming back the crosshair crosses the screen before the camera moves */
	Frame(&state, angles, 0, -20, none, &in);
	assert(NEAR(Camera(&state, angles, YAW), 40 - limit));

	/* A and D turn camera and crosshair together and never strafe */
	usercmd_t right = {.sidemove = 200};
	float offset = state.offset[1];
	Frame(&state, angles, 0, 0, right, &in);
	assert(NEAR(angles[YAW], 20 - 1.4f) && NEAR(state.offset[1], offset));

	/* the camera stays within the usual pitch limits */
	pp_ladder_aim_t low = {.active = true, .offset = {-20, 0}};
	vec3_t down = {80, 0, 0};
	Frame(&low, down, 0, 0, none, &in);
	assert(NEAR(Camera(&low, down, PITCH), 89) && NEAR(low.offset[0], -9));

	/* no box: the crosshair stays in the middle */
	pp_ladder_aim_t centred = {0};
	vec3_t straight = {0, 0, 0};
	in.box = 0;
	Frame(&centred, straight, 5, 10, none, &in);
	assert(NEAR(centred.offset[0], 0) && NEAR(centred.offset[1], 0));
}

static void
CheckTilt(void)
{
	pp_ladder_aim_input_t in = Input();
	pp_ladder_aim_t state = {0};
	vec3_t angles = {0, 0, 0};
	usercmd_t up = {.forwardmove = 400}, down = {.forwardmove = -400}, none = {0};

	/* climbing tilts the view toward the way the player goes, up to 60 degrees */
	for (int i = 0; i < 100; ++i)
		Frame(&state, angles, 0, 0, up, &in);
	assert(NEAR(Camera(&state, angles, PITCH), -60) && !state.manual);
	/* and leaves it there */
	Frame(&state, angles, 0, 0, none, &in);
	assert(NEAR(Camera(&state, angles, PITCH), -60));
	for (int i = 0; i < 20; ++i)
		Frame(&state, angles, 0, 0, down, &in);
	assert(NEAR(Camera(&state, angles, PITCH), -30));
	for (int i = 0; i < 100; ++i)
		Frame(&state, angles, 0, 0, down, &in);
	assert(NEAR(Camera(&state, angles, PITCH), 60));

	/* once the player aims, climbing no longer moves the camera */
	pp_ladder_aim_t aimed = {0};
	vec3_t look = {0, 0, 0};
	Frame(&aimed, look, 0.5f, 0, none, &in);
	assert(!aimed.manual);
	Frame(&aimed, look, 20, 0, none, &in);
	assert(aimed.manual);
	float camera = Camera(&aimed, look, PITCH);
	for (int i = 0; i < 100; ++i)
		Frame(&aimed, look, 0, 0, up, &in);
	assert(NEAR(Camera(&aimed, look, PITCH), camera));

	/* aiming down the sights hands the camera over too */
	pp_ladder_aim_t sights = {0};
	vec3_t view = {0, 0, 0};
	in.ads = true;
	Frame(&sights, view, 0, 0, none, &in);
	assert(sights.manual);
	in.ads = false;

	/* a tilt of 0 never moves the camera */
	pp_ladder_aim_t flat = {0};
	vec3_t level = {0, 0, 0};
	in.tilt = 0;
	for (int i = 0; i < 100; ++i)
		Frame(&flat, level, 0, 0, up, &in);
	assert(NEAR(Camera(&flat, level, PITCH), 0));
}

static void
CheckSights(void)
{
	pp_ladder_aim_input_t in = Input();
	pp_ladder_aim_t state = {0};
	vec3_t angles = {0, 0, 0};
	usercmd_t none = {0};

	Frame(&state, angles, 10, 20, none, &in);
	in.ads = true;
	for (int i = 0; i < 100; ++i)
		Frame(&state, angles, 0, 0, none, &in);
	/* the camera swings onto the crosshair; the aim stays on the target */
	assert(NEAR(state.offset[0], 0) && NEAR(state.offset[1], 0));
	assert(NEAR(angles[PITCH], 10) && NEAR(angles[YAW], 20));
}

static void
CheckTurnLimit(void)
{
	pp_ladder_aim_input_t in = Input();
	pp_ladder_aim_t state = {0};
	vec3_t angles = {0, 0, 0};
	usercmd_t left = {.sidemove = -200}, none = {0};

	in.ladder_yaw = 90;
	in.delta_yaw = 90;
	for (int i = 0; i < 300; ++i)
		Frame(&state, angles, 0, 0, left, &in);
	assert(NEAR(PM_LadderAngleDelta(angles[YAW] + 90, 90), 120));
	/* pushing on past the limit moves neither the crosshair nor the camera */
	float camera = Camera(&state, angles, YAW);
	Frame(&state, angles, 0, 30, none, &in);
	assert(NEAR(PM_LadderAngleDelta(angles[YAW] + 90, 90), 120));
	assert(NEAR(Camera(&state, angles, YAW), camera));

	/* the camera may not pass the limit either */
	pp_ladder_aim_t right = {0};
	vec3_t view = {0, 0, 0};
	in.ladder_yaw = 0;
	in.delta_yaw = 0;
	Frame(&right, view, 0, -25, none, &in);
	assert(NEAR(Camera(&right, view, YAW), 0));
	for (int i = 0; i < 100; ++i)
		Frame(&right, view, 0, 0, (usercmd_t){.sidemove = -200}, &in);
	assert(PM_LadderAngleDelta(Camera(&right, view, YAW), 0) <= 120.01f);
	assert(PM_LadderAngleDelta(view[YAW], 0) <= 120.01f);
}

static void
CheckLetGo(void)
{
	pp_ladder_aim_input_t in = Input();
	pp_ladder_aim_t state = {0};
	vec3_t angles = {0, 0, 0};
	usercmd_t none = {0};

	Frame(&state, angles, 5, 10, none, &in);
	assert(NEAR(angles[PITCH], 5) && NEAR(angles[YAW], 10));
	/* off the ladder the aim snaps back to the camera, which stays put */
	in.on_ladder = false;
	Frame(&state, angles, 0, 0, none, &in);
	assert(NEAR(angles[PITCH], 0) && NEAR(angles[YAW], 0));
	assert(!state.active && !state.manual && !state.offset[0] && !state.offset[1]);
	/* and off a ladder nothing changes */
	usercmd_t strafe = {.sidemove = 200, .forwardmove = 400};
	Frame(&state, angles, 3, 4, strafe, &in);
	assert(NEAR(angles[PITCH], 3) && NEAR(angles[YAW], 4) && !state.active);
}

static void
CheckReticle(void)
{
	pp_ladder_aim_t state = {.active = true};
	vec3_t camera = {0, 0, 0};
	float x, y;

	PP_LadderAimReticle(&state, camera, 640, 480, 90, 73.74f, &x, &y);
	assert(NEAR(x, 0) && NEAR(y, 0));
	/* aim to the left and below the middle */
	state.offset[1] = 10;
	state.offset[0] = 5;
	PP_LadderAimReticle(&state, camera, 640, 480, 90, 73.74f, &x, &y);
	assert(x < -50 && x > -60 && y > 0);
	assert(fabsf(x + tanf(10 * (float)M_PI / 180) * 320) < 1.5f);
	/* not climbing: the middle */
	state.active = false;
	PP_LadderAimReticle(&state, camera, 640, 480, 90, 73.74f, &x, &y);
	assert(!x && !y);

	/* camera and aim convert into each other */
	vec3_t aim, back;
	state.active = true;
	PP_LadderAimAim(&state, camera, aim);
	assert(NEAR(aim[PITCH], 5) && NEAR(aim[YAW], 10));
	VectorCopy(aim, back);
	PP_LadderAimCamera(&state, back);
	assert(NEAR(back[PITCH], 0) && NEAR(back[YAW], 0));
}

int
main(void)
{
	CheckFreeCrosshair();
	CheckTilt();
	CheckSights();
	CheckTurnLimit();
	CheckLetGo();
	CheckReticle();
	puts("Ladder free aim, box edge, A/D turning, climb tilt, sights, turn limit and let-go passed");
	return 0;
}
