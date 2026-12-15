/* Local look must work even when no new flight snapshot has arrived. */
#include "../../src/client/header/client.h"
#include <assert.h>

client_state_t cl;
static centity_t bodies[12];
static entity_state_t entities[MAX_PARSE_ENTITIES];
static float fraction = 1;
static qboolean blocked;
static int traces;

trace_t
CL_TraceSnapshot(const frame_t *frame, const entity_state_t *stream, int ignored, int mask,
	vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end)
{
	assert(frame == &cl.frame && stream == entities && ignored == 9 && mask == MASK_SOLID);
	trace_t trace = {.fraction = fraction, .startsolid = blocked};
	++traces;
	for (int i = 0; i < 3; ++i)
	{
		assert(maxs[i] == PP_VEHICLE_CAMERA_RADIUS && mins[i] == -maxs[i]);
		trace.endpos[i] = start[i] + fraction * (end[i] - start[i]);
	}
	return trace;
}

static void
Apply(refdef_t *view, const vec3_t look)
{
	CL_ApplyHelicopterView(view, &cl.frame, entities, bodies, ARRLEN(bodies), 3, .5f, look);
}

int
main(void)
{
	frame_t *frame = &cl.frame;
	player_state_t *ps = &frame->playerstate;
	frame->serverframe = 12;
	frame->parse_entities = MAX_PARSE_ENTITIES - 1;
	frame->num_entities = 2;
	ps->pmove.pm_type = PM_FREEZE;
	ps->stats[STAT_LAYOUTS] = LAYOUT_HELICOPTER_PILOT;
	ps->pmove.delta_angles[YAW] = ANGLE2SHORT(45);
	strcpy(cl.configstrings[CS_MODELS + 1], "models/monsters/plastic_helicopter/body.md2");
	centity_t *body = &bodies[9];
	body->serverframe = frame->serverframe;
	body->current = (entity_state_t){.number = 9, .modelindex = 1, .skinnum = 3,
		.renderfx = RF_PP_PLAYER_COLOR | RF_PP_FRIENDLY_COLOR};
	body->prev = body->current;
	VectorSet(body->prev.origin, 20, 32, 80);
	VectorSet(body->current.origin, 40, 64, 100);
	body->prev.angles[ROLL] = 345;
	body->current.angles[ROLL] = 5;
	entities[0] = entities[MAX_PARSE_ENTITIES - 1] = body->current;
	/* The primary slot's helicopter must not drive a second pilot's camera. */
	entities[MAX_PARSE_ENTITIES - 1].number = 8;
	entities[MAX_PARSE_ENTITIES - 1].skinnum = cl.playernum = 0;
	bodies[8].serverframe = frame->serverframe;

	refdef_t view = {0};
	vec3_t look = {0, 45, 0};
	Apply(&view, look);
	assert(fabsf(view.vieworg[0] - 30) < .01f && fabsf(view.vieworg[1] - 48) < .01f);
	assert(view.vieworg[2] == 106 && view.viewangles[YAW] == 90);
	assert(fabsf(view.viewangles[ROLL] + 5 * PP_HELICOPTER_CAMERA_BANK) < .01f);
	/* When playback trails the normal halfway lerp, the camera must stay
	 * with the buffered body, even as local input turns the view. */
	CL_RemoteSnapshot(&cl.remote_motion, 275, 25, 0);
	CL_RecordRemoteAircraft(&cl.remote_motion, &body->prev);
	CL_RemoteSnapshot(&cl.remote_motion, 300, 25, 25);
	CL_RecordRemoteAircraft(&cl.remote_motion, &body->current);
	cl.remote_motion.cursor = 275;
	Apply(&view, look);
	assert(fabsf(view.vieworg[0] - 20) < .01f && fabsf(view.vieworg[1] - 32) < .01f);
	cl.remote_motion.interval = 0;
	/* Looking down must keep the eye over the hull at every pitch. */
	look[PITCH] = 85;
	Apply(&view, look);
	assert(view.vieworg[0] == 30 && view.vieworg[1] == 48 && view.vieworg[2] == 106);
	assert(fabsf(view.viewangles[PITCH] - 85) < .01f);
	/* Same snapshot. Turn under a low ceiling, then look past the pitch stop. */
	look[YAW] = -45;
	fraction = .5f;
	Apply(&view, look);
	assert(view.vieworg[0] == 30 && view.vieworg[1] == 48 && view.vieworg[2] == 98);
	look[PITCH] = -89;
	Apply(&view, look);
	assert(view.viewangles[PITCH] == -PP_HELICOPTER_PITCH_LIMIT);

	/* A blocked seat falls back to the hull centre. */
	blocked = true;
	Apply(&view, look);
	assert(view.vieworg[2] == 90);
	blocked = false;
	/* Keep the server view for a missing hull or a chase spectator. */
	VectorSet(view.vieworg, 10, 20, 30);
	VectorSet(view.viewangles, 1, 2, 3);
	--body->serverframe;
	Apply(&view, look);
	++body->serverframe;
	ps->stats[STAT_SPECTATOR] = SPECTATOR_FIRST_PERSON;
	Apply(&view, look);
	assert(traces == 6 && view.vieworg[0] == 10 && view.viewangles[YAW] == 2);
	ps->stats[STAT_SPECTATOR] = 0;
	cl.attractloop = true;
	Apply(&view, look);
	assert(view.vieworg[2] == 98 && view.viewangles[YAW] == 2 && view.viewangles[PITCH] == 1);
	puts("Helicopter local look, camera clipping, slot isolation and server fallback passed");
	return 0;
}
