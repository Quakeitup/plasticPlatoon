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
} remote_pose_t;

typedef struct
{
	remote_pose_t poses[6];
	int count, head;
} remote_track_t;

typedef struct
{
	remote_track_t players[MAX_CLIENTS];
	int latest, previous, interval;
	unsigned arrival, rendered;
	double cursor;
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
	motion->cursor += (now - motion->rendered) * motion->speed;
	motion->rendered = now;
	/* Never run behind the retained history, even after a burst. */
	int history = ((int)ARRLEN(motion->players[0].poses) - 1) * motion->interval;
	motion->cursor = Q_clamp(motion->cursor,
		(double)motion->latest - Q_min(history, 250), motion->latest);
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
CL_RecordRemotePlayer(remote_motion_t *motion, const entity_state_t *state)
{
	if (state->number < 1 || state->number > MAX_CLIENTS || state->modelindex != 255)
		return;

	remote_track_t *track = &motion->players[state->number - 1];
	remote_pose_t *last = &track->poses[track->head];
	vec3_t delta;
	VectorSubtract(last->origin, state->origin, delta);
	/* A player absent from a received snapshot has left visibility. Do not
	 * bridge that gap, respawns, teleports or a discontinuous change of pose. */
	if (last->time != motion->previous || last->time >= motion->latest ||
		state->event == EV_PLAYER_TELEPORT ||
		state->event == EV_OTHER_TELEPORT || DotProduct(delta, delta) > 256 * 256)
		track->count = 0;

	track->head = (track->head + 1) % ARRLEN(track->poses);
	remote_pose_t *pose = &track->poses[track->head];
	pose->time = motion->latest;
	VectorCopy(state->origin, pose->origin);
	VectorCopy(state->angles, pose->angles);
	if (track->count < (int)ARRLEN(track->poses))
		track->count++;
}

static inline qboolean
CL_RemotePose(const remote_motion_t *motion, int number, vec3_t origin, vec3_t angles)
{
	if (!motion->interval || number < 1 || number > MAX_CLIENTS)
		return false;
	const remote_track_t *track = &motion->players[number - 1];
	int index = track->head;
	const remote_pose_t *b = &track->poses[index];
	if (!track->count || b->time != motion->latest)
		return false;

	double time = motion->cursor;
	for (int i = 1; i < track->count; ++i)
	{
		index = index ? index - 1 : ARRLEN(track->poses) - 1;
		const remote_pose_t *a = &track->poses[index];
		if (time >= a->time)
		{
			float f = (float)((time - a->time) / (b->time - a->time));
			for (int axis = 0; axis < 3; ++axis)
			{
				origin[axis] = a->origin[axis] + f * (b->origin[axis] - a->origin[axis]);
				if (angles)
					angles[axis] = LerpAngle(a->angles[axis], b->angles[axis], f);
			}
			return true;
		}
		b = a;
	}
	VectorCopy(b->origin, origin);
	if (angles)
		VectorCopy(b->angles, angles);
	return true;
}
#endif
