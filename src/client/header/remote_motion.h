/* Short render history for network players. GPL-2.0-or-later. */
#ifndef CL_REMOTE_MOTION_H
#define CL_REMOTE_MOTION_H

#include "../../common/header/common.h"
#include <math.h>
#include <string.h>

typedef struct
{
	int time;
	vec3_t origin, angles;
	int frame, oldframe, changed;
	short rotor_phase[2]; /* main and tail for occupied aircraft */
} remote_pose_t;

typedef struct
{
	remote_pose_t poses[6];
	int count, head, entity;
} remote_track_t;

typedef struct
{
	remote_track_t players[MAX_CLIENTS];
	remote_track_t aircraft[MAX_CLIENTS]; /* indexed by pilot, not edict */
	remote_track_t rail[32]; /* sparse set of visible cars and cargo */
	int deck; /* entity number supporting the local player */
	struct
	{
		qboolean valid, riding;
		unsigned updated, changed;
		vec3_t point, velocity, correction;
	} rider;
	int latest, previous, interval;
	unsigned arrival, rendered;
	double cursor, trailing;
	float speed, jitter;
} remote_motion_t;

/* Keep an independent, monotonic playback clock. cl.time must still follow
 * the latest frame for prediction, event handling and the local camera. */
static inline void
CL_AdvanceRemoteMotion(remote_motion_t *motion, unsigned now)
{
	if (!motion->interval)
		return;
	/* Once the buffer runs dry, hold the last known position. Discard
	 * that elapsed time so the next packet cannot spend it in one draw. */
	unsigned elapsed = now - motion->rendered;
	motion->cursor += elapsed * motion->speed;
	motion->rendered = now;
	/* Never run behind the retained history, even after a burst. */
	int history = ((int)ARRLEN(motion->players[0].poses) - 1) * motion->interval;
	motion->cursor = Q_clamp(motion->cursor,
		(double)motion->latest - Q_min(history, 250), motion->latest);

	/* A 60 Hz sender alternates one and two commands per 40 Hz tick.
	 * Average poses a tick apart to cancel this oscillation, even when
	 * the server-to-viewer link is perfect. On underrun let the second
	 * sample finish moving to the last pose, then refill gradually. */
	motion->trailing = Q_clamp(motion->trailing + elapsed * 0.92,
		motion->cursor - 25.0, motion->cursor);
}

static inline void
CL_RemoteSnapshot(remote_motion_t *motion, int time, int interval, unsigned now)
{
	int64_t gap = (int64_t)time - motion->latest;
	unsigned elapsed = now - motion->arrival;

	if (motion->interval != interval || gap <= 0 || gap > 200 || elapsed > 250)
	{
		memset(motion, 0, sizeof(*motion));
		motion->interval = interval;
		motion->cursor = (double)time - interval;
		motion->trailing = motion->cursor - 25.0;
		motion->speed = 1;
		motion->rendered = now;
	}
	else
	{
		/* Estimate extra headroom from arrival variation and missing frames.
		 * Slew the clock toward its target instead of resetting it on receipt.
		 * Several snapshots read on the same display frame consume no time. */
		float variation = fabsf((float)elapsed - gap);
		if (gap > interval)
			variation = Q_max(variation, (float)(gap - interval));
		motion->jitter += (variation - motion->jitter) * 0.125f;
		float extra = Q_min(40.0f, 1.5f * motion->jitter);
		double projected = motion->cursor + (now - motion->rendered) * motion->speed;
		float error = (float)(time - projected) - interval - extra;
		motion->speed = 1.0f + Q_clamp(error * 0.004f, -0.08f, 0.08f);
	}
	motion->previous = motion->latest;
	motion->latest = time;
	motion->arrival = now;
}

static inline void
CL_RecordRemoteTrack(const remote_motion_t *motion, remote_track_t *track,
	const entity_state_t *state)
{
	remote_pose_t *last = &track->poses[track->head];
	vec3_t delta;
	VectorSubtract(last->origin, state->origin, delta);
	/* A player absent from a received snapshot has left visibility. Do not
	 * bridge that gap, respawns, teleports or a discontinuous change of pose. */
	if (track->entity != state->number ||
		last->time != motion->previous || last->time >= motion->latest ||
		state->event == EV_PLAYER_TELEPORT ||
		state->event == EV_OTHER_TELEPORT || DotProduct(delta, delta) > 256 * 256)
		track->count = 0;

	track->entity = state->number;
	track->head = (track->head + 1) % ARRLEN(track->poses);
	remote_pose_t *pose = &track->poses[track->head];
	pose->time = motion->latest;
	pose->frame = state->frame;
	/* Repeated snapshots belong to the same 100 ms animation step.
	 * Retain its source frame even if an intervening packet was lost. */
	if (track->count && state->frame == last->frame)
	{
		pose->oldframe = last->oldframe;
		pose->changed = last->changed;
	}
	else
	{
		pose->oldframe = track->count ? last->frame : state->frame;
		pose->changed = motion->latest - motion->interval;
	}
	VectorCopy(state->origin, pose->origin);
	VectorCopy(state->angles, pose->angles);
	if (track->count < (int)ARRLEN(track->poses))
		track->count++;
}

static inline void
CL_RecordRemotePlayer(remote_motion_t *motion, const entity_state_t *state)
{
	if (state->number >= 1 && state->number <= MAX_CLIENTS && state->modelindex == 255)
		CL_RecordRemoteTrack(motion, &motion->players[state->number - 1], state);
}

/* Older servers already send the speed tag while a car is moving. The
 * render flag also identifies stopped cars and their attached pickups. */
static inline qboolean
CL_IsRailEntity(const entity_state_t *state)
{
	return (state->renderfx & RF_PP_RAIL) ||
		(state->solid == 31 && (state->skinnum & PP_RAIL_MOTION));
}

static inline void
CL_RecordRemoteRail(remote_motion_t *motion, const entity_state_t *state)
{
	remote_track_t *available = NULL;
	for (size_t i = 0; i < ARRLEN(motion->rail); ++i)
	{
		remote_track_t *track = &motion->rail[i];
		if (track->entity == state->number)
		{
			CL_RecordRemoteTrack(motion, track, state);
			return;
		}
		int time = track->poses[track->head].time;
		if (!track->count || (time != motion->previous && time != motion->latest))
			available = track;
	}
	if (available)
		CL_RecordRemoteTrack(motion, available, state);
}

static inline remote_pose_t *
CL_RecordRemoteAircraft(remote_motion_t *motion, const entity_state_t *state)
{
	if (state->skinnum < 0 || state->skinnum >= MAX_CLIENTS)
		return NULL;
	remote_track_t *track = &motion->aircraft[state->skinnum];
	CL_RecordRemoteTrack(motion, track, state);
	remote_pose_t *pose = &track->poses[track->head];
	pose->rotor_phase[0] = pose->rotor_phase[1] = -1;
	return pose;
}

/* Return the two poses enclosing time. Hold the oldest available pose
 * when a track has just entered visibility. */
static inline float
CL_RemoteBracket(const remote_track_t *track, double time,
	const remote_pose_t **from, const remote_pose_t **to)
{
	int index = track->head;
	const remote_pose_t *b = &track->poses[index];
	for (int i = 1; i < track->count; ++i)
	{
		index = index ? index - 1 : ARRLEN(track->poses) - 1;
		const remote_pose_t *a = &track->poses[index];
		if (time >= a->time)
		{
			*from = a;
			*to = b;
			return (float)((time - a->time) / (b->time - a->time));
		}
		b = a;
	}
	*from = *to = b;
	return 0;
}

static inline qboolean
CL_RemoteTrackPose(const remote_motion_t *motion, const remote_track_t *track,
	double time, vec3_t origin, vec3_t angles)
{
	if (!motion->interval || !track->count || track->poses[track->head].time != motion->latest)
		return false;
	const remote_pose_t *a, *b;
	float f = CL_RemoteBracket(track, time, &a, &b);
	for (int axis = 0; axis < 3; ++axis)
	{
		origin[axis] = a->origin[axis] + f * (b->origin[axis] - a->origin[axis]);
		if (angles)
			angles[axis] = LerpAngle(a->angles[axis], b->angles[axis], f);
	}
	return true;
}

static inline qboolean
CL_RemotePose(const remote_motion_t *motion, int number, vec3_t origin, vec3_t angles)
{
	if (number < 1 || number > MAX_CLIENTS)
		return false;
	const remote_track_t *track = &motion->players[number - 1];
	if (!CL_RemoteTrackPose(motion, track, motion->cursor, origin, angles))
		return false;

	/* At 10 Hz interpolation already spans 100 ms. Keep that path and
	 * never delay a newly visible player or an explicit discontinuity. */
	if (motion->interval < 100 && track->count > 1)
	{
		vec3_t previous, previous_angles;
		CL_RemoteTrackPose(motion, track, motion->trailing, previous, angles ? previous_angles : NULL);
		for (int axis = 0; axis < 3; ++axis)
		{
			origin[axis] = (origin[axis] + previous[axis]) * 0.5f;
			if (angles)
				angles[axis] = LerpAngle(previous_angles[axis], angles[axis], 0.5f);
		}
	}
	return true;
}

static inline double
CL_RemotePlayerTime(const remote_motion_t *motion)
{
	return motion->interval < 100 ? (motion->cursor + motion->trailing) * 0.5 : motion->cursor;
}

/* Sample the train on the same timeline as the players aboard it. */
static inline const remote_pose_t *
CL_RemoteRailPose(const remote_motion_t *motion, int number, vec3_t origin, vec3_t angles)
{
	if (!motion->interval || !number)
		return NULL;
	for (size_t i = 0; i < ARRLEN(motion->rail); ++i)
	{
		const remote_track_t *track = &motion->rail[i];
		if (track->entity == number &&
			CL_RemoteTrackPose(motion, track, CL_RemotePlayerTime(motion), origin, angles))
			return &track->poses[track->head];
	}
	return NULL;
}

/* Replay walks on the latest collision model. Move that predicted point
 * into the displayed car's frame without rotating the player's aim. */
static inline qboolean
CL_RemoteDeckView(const remote_motion_t *motion, vec3_t point)
{
	vec3_t origin, angles;
	const remote_pose_t *car = CL_RemoteRailPose(motion, motion->deck, origin, angles);
	if (!car)
		return false;
	float yaw = (angles[YAW] - car->angles[YAW]) * (float)(M_PI / 180.0);
	float dx = point[0] - car->origin[0], dy = point[1] - car->origin[1];
	point[0] = origin[0] + dx * cosf(yaw) - dy * sinf(yaw);
	point[1] = origin[1] + dx * sinf(yaw) + dy * cosf(yaw);
	return true;
}

/* Deck playback trails prediction by the jitter buffer. When crossing
 * between those clocks, carry the last displayed horizontal velocity for
 * one draw and ease out the difference. Never delay jump height or aim. */
static inline void
CL_DeckTransition(remote_motion_t *motion, unsigned now, qboolean riding, vec3_t point)
{
	unsigned dt = now - motion->rider.updated;
	if (!motion->rider.valid || dt > 100)
	{
		VectorClear(motion->rider.correction);
		VectorClear(motion->rider.velocity);
	}
	else if (riding != motion->rider.riding)
	{
		vec3_t target;
		VectorMA(motion->rider.point, dt * 0.001f, motion->rider.velocity, target);
		VectorSubtract(target, point, motion->rider.correction);
		motion->rider.correction[2] = 0;
		if (VectorLengthSquared(motion->rider.correction) > 32 * 32)
			VectorClear(motion->rider.correction);
		motion->rider.changed = now;
	}
	unsigned age = now - motion->rider.changed;
	if (age < 150)
		VectorMA(point, 1 - age / 150.0f, motion->rider.correction, point);
	if (motion->rider.valid && dt && dt <= 100)
	{
		VectorSubtract(point, motion->rider.point, motion->rider.velocity);
		VectorScale(motion->rider.velocity, 1000.0f / dt, motion->rider.velocity);
	}
	VectorCopy(point, motion->rider.point);
	motion->rider.updated = now;
	motion->rider.riding = riding;
	motion->rider.valid = true;
}

/* Pick the animation that belongs to the displayed body. A burst can
 * deliver the next step while we're still drawing the previous one. */
static inline qboolean
CL_RemoteAnimation(const remote_motion_t *motion, int number, int *frame,
	int *oldframe, float *lerp)
{
	if (!motion->interval || number < 1 || number > MAX_CLIENTS)
		return false;
	const remote_track_t *track = &motion->players[number - 1];
	int index = track->head;
	if (!track->count || track->poses[index].time != motion->latest)
		return false;

	double time = CL_RemotePlayerTime(motion);
	for (int i = 1; i < track->count && time < track->poses[index].changed; ++i)
		index = index ? index - 1 : ARRLEN(track->poses) - 1;
	const remote_pose_t *pose = &track->poses[index];
	*frame = pose->frame;
	*oldframe = pose->oldframe;
	*lerp = Q_clamp((float)(time - pose->changed) * 0.01f, 0.0f, 1.0f);
	return true;
}

/* Aircraft are integrated by the server at fixed intervals. They need
 * the delivery jitter buffer but not the player command filter. */
static inline qboolean
CL_RemoteAircraftPose(const remote_motion_t *motion, const entity_state_t *body,
	vec3_t origin, vec3_t angles)
{
	if (body->skinnum < 0 || body->skinnum >= MAX_CLIENTS)
		return false;
	const remote_track_t *track = &motion->aircraft[body->skinnum];
	return track->entity == body->number &&
		CL_RemoteTrackPose(motion, track, motion->cursor, origin, angles);
}

static inline float
CL_RemoteRotorPhase(const remote_motion_t *motion, const entity_state_t *body,
	int rotor, float fallback)
{
	if (!motion->interval || body->skinnum < 0 || body->skinnum >= MAX_CLIENTS ||
		rotor < 0 || rotor > 1)
		return fallback;
	const remote_track_t *track = &motion->aircraft[body->skinnum];
	if (track->entity != body->number || !track->count || track->poses[track->head].time != motion->latest)
		return fallback;
	const remote_pose_t *a, *b;
	float f = CL_RemoteBracket(track, motion->cursor, &a, &b);
	int start = a->rotor_phase[rotor], end = b->rotor_phase[rotor];
	if (start < 0 || end < 0)
		return fallback;
	/* Rotation is always forward, even if a lost 10 Hz packet leaves
	 * more than half a turn between two tail rotor samples. */
	return start + f * ((end - start + 360) % 360);
}
#endif
