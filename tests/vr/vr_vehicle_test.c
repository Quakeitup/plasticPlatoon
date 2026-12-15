/* SPDX-License-Identifier: GPL-2.0-or-later
 * Exercise the real client camera paths with synthetic server snapshots.
 */
#include <assert.h>
#include "../../src/client/vr/vr_vehicle.h"

client_state_t cl;
static centity_t bodies[16];
centity_t *cl_entities = bodies;
int cl_numentities = ARRLEN(bodies);
entity_state_t cl_parse_entities[MAX_PARSE_ENTITIES];
static int ignored, traced_mask, traces;
static float fraction = 1;
static bool blocked;

trace_t
CL_TraceSnapshot(const frame_t *frame, const entity_state_t *entities, int ignore, int mask,
	vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end)
{
	assert(frame == &cl.frame && entities == cl_parse_entities);
	ignored = ignore;
	traced_mask = mask;
	++traces;
	trace_t result = {.fraction = fraction, .startsolid = blocked};
	for (int i = 0; i < 3; ++i)
	{
		assert(maxs[i] == (mask == MASK_SOLID ? PP_VEHICLE_CAMERA_RADIUS : 0));
		assert(mins[i] == -maxs[i]);
		result.endpos[i] = start[i] + fraction * (end[i] - start[i]);
	}
	return result;
}

static void
CheckPoint(const vec3_t p, float x, float y, float z)
{
	assert(fabsf(p[0] - x) < 0.001f && fabsf(p[1] - y) < 0.001f && fabsf(p[2] - z) < 0.001f);
}

static void
TestGround(void)
{
	refdef_t view = {0};
	vr_vehicle_state_t state = {0};
	player_state_t *ps = &cl.frame.playerstate;
	ps->pmove.pm_type = PM_VEHICLE;
	ps->stats[STAT_LAYOUTS] = LAYOUT_JEEP_DRIVER;
	ps->stats[STAT_VEHICLE_ENTITY] = 9;
	VectorSet(ps->pmove.origin, 160, -32, 80);
	VectorSet(ps->viewangles, 8, 10, 20);
	player_state_t prev = *ps;
	prev.viewangles[YAW] = 350;
	prev.pmove.origin[0] = 0;
	CL_ApplyGroundVehicleView(&view, &cl.frame, &prev, cl_parse_entities, .5f, NULL);
	assert(!VR_TankDriver(ps) && ignored == 9 && traced_mask == MASK_SOLID);
	CheckPoint(view.vieworg, 10, -4, 54);
	assert(view.viewangles[PITCH] == 0 && view.viewangles[ROLL] == 0);

	/* Crossing zero while steering, then turning the head across 180. */
	assert(VR_VehicleYaw(&state, ps, &prev, .5f, 170) == 360);
	assert(VR_VehicleYaw(&state, ps, &prev, 1, -170) == 390);
	ps->stats[STAT_VEHICLE_ENTITY] = 10;
	assert(VR_VehicleYaw(&state, ps, &prev, 0, 45) == 10);
	fraction = .5f; /* Low ceiling, including on the first frame of a new seat. */
	CL_ApplyGroundVehicleView(&view, &cl.frame, &prev, cl_parse_entities, 0, NULL);
	CheckPoint(view.vieworg, 20, -4, 32);
	blocked = true;
	CL_ApplyGroundVehicleView(&view, &cl.frame, &prev, cl_parse_entities, 0, NULL);
	CheckPoint(view.vieworg, 20, -4, 10);
	blocked = false;
	fraction = 1;

	ps->stats[STAT_LAYOUTS] = 0;
	assert(VR_TankDriver(ps));
	VectorSet(ps->viewangles, 0, 90, 0);
	assert(VR_VehicleYaw(&state, ps, &prev, 1, -43) == -43 && !state.jeep);
	CL_ApplyGroundVehicleView(&view, &cl.frame, &prev, cl_parse_entities, 1, NULL);
	CheckPoint(view.vieworg, 20, -4, 78);
	vec3_t target;
	fraction = 0.125f;
	CL_TankReticleTarget(&cl.frame, &prev, cl_parse_entities, 1, NULL, target);
	assert(ignored == 10 && traced_mask == MASK_SHOT);
	CheckPoint(target, 20, 1020, 42);
	fraction = 1;
	/* View movement does not orbit even when the game turns the turret. */
	VectorSet(ps->viewangles, -24, 176, 0);
	CL_ApplyGroundVehicleView(&view, &cl.frame, &prev, cl_parse_entities, 1, NULL);
	CheckPoint(view.vieworg, 20, -4, 78);
	ps->stats[STAT_VEHICLE_ENTITY] = 0;
	assert(!VR_TankDriver(ps));
}

static void
TestHelicopter(void)
{
	frame_t *frame = &cl.frame;
	player_state_t *ps = &frame->playerstate;
	cl.playernum = 0;
	frame->serverframe = 15;
	ps->pmove.pm_type = PM_FREEZE;
	ps->stats[STAT_LAYOUTS] = LAYOUT_HELICOPTER_BOARD;
	assert(!VR_HelicopterPilot(ps));
	ps->stats[STAT_LAYOUTS] = LAYOUT_HELICOPTER_PILOT | LAYOUT_HELICOPTER_LANDED;
	assert(VR_HelicopterPilot(ps));
	frame->parse_entities = MAX_PARSE_ENTITIES - 1;
	frame->num_entities = 2;
	strcpy(cl.configstrings[CS_MODELS + 1], "models/monsters/plastic_helicopter/body.md2");
	strcpy(cl.configstrings[CS_MODELS + 2], "models/monsters/plastic_helicopter/main_rotor.md2");
	strcpy(cl.configstrings[CS_MODELS + 3], "models/monsters/plastic_helicopter/tail_rotor.md2");
	centity_t *body = &bodies[7];
	body->serverframe = frame->serverframe;
	body->current = (entity_state_t){.number = 7, .modelindex = 1, .renderfx = RF_PP_PLAYER_COLOR};
	VectorSet(body->prev.origin, 40, 80, 0);
	VectorSet(body->current.origin, 80, 96, -40);
	VectorSet(body->current.angles, 25, -110, 30);
	cl_parse_entities[0] = body->current;
	cl_parse_entities[MAX_PARSE_ENTITIES - 1] = body->current;
	cl_parse_entities[MAX_PARSE_ENTITIES - 1].number = 6;
	cl_parse_entities[MAX_PARSE_ENTITIES - 1].skinnum = 2; /* Someone else's aircraft. */
	bodies[6].serverframe = frame->serverframe;
	assert(CL_LocalHelicopter(frame, cl_parse_entities) == 7);
	assert(CL_HelicopterPart(&body->current, 7));
	entity_state_t rotor = {.number = 8, .modelindex = 2, .skinnum = 7};
	assert(CL_HelicopterPart(&rotor, 7) && !CL_HelicopterPart(&rotor, 6));
	rotor.modelindex = 3;
	assert(CL_HelicopterPart(&rotor, 7));
	rotor.modelindex = 1;
	assert(!CL_HelicopterPart(&rotor, 7));

	refdef_t view = {.viewangles = {70, 20, 17}};
	CL_ApplyHelicopterView(&view, frame, cl_parse_entities, bodies, ARRLEN(bodies), 0, .25f, NULL);
	CheckPoint(view.vieworg, 50, 84, 6);
	CheckPoint(view.viewangles, 0, 20, 0);
	assert(ignored == 7 && traced_mask == MASK_SOLID);
	/* Returning to the server seat is safer than using a stale aircraft. */
	--body->serverframe;
	int before = traces;
	VectorSet(view.vieworg, 20, -20, 15);
	CL_ApplyHelicopterView(&view, frame, cl_parse_entities, bodies, ARRLEN(bodies), 0, .75f, NULL);
	assert(traces == before && !CL_LocalHelicopter(frame, cl_parse_entities));
	CheckPoint(view.vieworg, 20, -20, 15);

	frame_t *previous = &cl.frames[14];
	previous->serverframe = 14;
	previous->valid = true;
	assert(CL_PreviousPlayerState(frame, cl.frames) == ps);
	previous->playerstate = *ps;
	assert(CL_PreviousPlayerState(frame, cl.frames) == &previous->playerstate);
	ps->pmove.pm_type = PM_NORMAL;
	assert(!VR_HelicopterPilot(ps));
	assert(CL_PreviousPlayerState(frame, cl.frames) == ps);
}

int main(void)
{
	TestGround();
	TestHelicopter();
	puts("VR vehicle seating, steering, reticle and cockpit visibility passed");
	return 0;
}
