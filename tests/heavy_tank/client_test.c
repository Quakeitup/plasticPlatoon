/* Exercise the desktop tank view with a delayed server snapshot. */
#include "../../src/client/header/client.h"
#include <assert.h>

client_state_t cl;
static vec3_t shot;
static float camera_fraction = 1.0f;

trace_t
CL_TraceSnapshot(const frame_t *frame, const entity_state_t *entities, int ignored, int mask,
	vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end)
{
	assert(ignored == 9);
	trace_t trace = {.fraction = mask == MASK_SOLID ? camera_fraction : 400.0f / 8192};
	for (int i = 0; i < 3; ++i)
		trace.endpos[i] = start[i] + trace.fraction * (end[i] - start[i]);
	if (mask == MASK_SHOT)
		VectorSubtract(trace.endpos, start, shot);
	return trace;
}

int
main(void)
{
	frame_t frame = {0};
	player_state_t *ps = &frame.playerstate;
	ps->pmove.pm_type = PM_VEHICLE;
	ps->stats[STAT_VEHICLE_ENTITY] = 9;
	ps->pmove.origin[0] = 160;
	ps->pmove.delta_angles[YAW] = ANGLE2SHORT(45);
	player_state_t prev = *ps;
	prev.pmove.origin[0] = 0;
	refdef_t view = {.width = 640, .height = 480, .fov_x = 90, .fov_y = 74};
	vec3_t look = {0, 45, 0};
	float dx, dy;

	/* Server still faces east, but this driver's camera and shot already
	 * point north. Only hull translation is interpolated. */
	CL_ApplyGroundVehicleView(&view, &frame, &prev, NULL, .5f, look);
	assert(fabsf(view.vieworg[0] - 10) < .01f && fabsf(view.vieworg[1] + 176) < .01f);
	assert(view.vieworg[2] == 122);
	CL_TankReticleOffset(&view, &frame, &prev, NULL, .5f, look, &dx, &dy);
	assert(fabsf(shot[0]) < .01f && fabsf(shot[1] - 400) < .01f);
	assert(fabsf(dx) < .01f && fabsf(dy) < .01f);

	/* No new packet. Another input rotates the camera, hits the pitch
	 * stop and shortens the boom at a wall. */
	VectorSet(look, -65, -45, 0);
	camera_fraction = .5f;
	CL_ApplyGroundVehicleView(&view, &frame, &prev, NULL, .5f, look);
	assert(fabsf(view.vieworg[0] + 78) < .01f && view.vieworg[2] == 77);
	CL_TankReticleOffset(&view, &frame, &prev, NULL, .5f, look, &dx, &dy);
	assert(fabsf(shot[2] + 400 * sinf(PP_TANK_PITCH_MIN * M_PI / 180)) < .01f);

	/* Neither spectator input nor a jeep's free look steers the camera. */
	camera_fraction = 1;
	look[YAW] = 45;
	ps->stats[STAT_SPECTATOR] = SPECTATOR_FIRST_PERSON;
	CL_ApplyGroundVehicleView(&view, &frame, &prev, NULL, .5f, look);
	assert(fabsf(view.vieworg[0] + 166) < .01f);
	ps->stats[STAT_SPECTATOR] = 0;
	ps->stats[STAT_LAYOUTS] = LAYOUT_JEEP_DRIVER;
	CL_ApplyGroundVehicleView(&view, &frame, &prev, NULL, .5f, look);
	assert(fabsf(view.vieworg[0] + 120) < .01f && view.vieworg[2] == 73);
	puts("Tank camera, local aim, projected reticle, wall clipping and spectator isolation passed");
	return 0;
}
