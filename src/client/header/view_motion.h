/* First-person motion rendered between game steps. GPL-2.0-or-later. */
#ifndef CL_VIEW_MOTION_H
#define CL_VIEW_MOTION_H

#include "../../common/header/common.h"
#include <math.h>
#include <stdlib.h>

typedef struct
{
	qboolean valid;
	unsigned changed, received;
	int duration;
	short origin[3];
	vec3_t from_offset, from_kick, offset, kick;
} view_offsets_t;

typedef struct
{
	qboolean valid;
	unsigned updated;
	vec3_t angles, turn;
	float phase, speed;
} view_sway_t;

static inline float
CL_ViewFraction(unsigned now, unsigned start, int duration)
{
	unsigned elapsed = now - start;
	return elapsed >= (unsigned)duration ? 1.0f : (float)elapsed / duration;
}

static inline void
CL_ViewOffsets(const view_offsets_t *view, unsigned now, vec3_t offset, vec3_t kick)
{
	float f = CL_ViewFraction(now, view->changed, view->duration);
	/* The outputs can alias the start of the blend when rebasing. */
	for (int i = 0; i < 3; ++i)
	{
		offset[i] = view->from_offset[i] + f * (view->offset[i] - view->from_offset[i]);
		kick[i] = view->from_kick[i] + f * (view->kick[i] - view->from_kick[i]);
	}
}

/* ClientEndServerFrame updates these once per game step. A 40 Hz stream
 * repeats the same values for three intervening snapshots. Rebase early
 * changes on the displayed pose, and let a late packet finish blending. */
static inline void
CL_RecordViewOffsets(view_offsets_t *view, const player_state_t *ps, unsigned now, int interval)
{
	if (ps->pmove.pm_type != PM_NORMAL || ps->stats[STAT_DM_MOUNT] ||
		ps->stats[STAT_SPECTATOR] || (ps->pmove.pm_flags & PMF_NO_PREDICTION))
	{
		view->valid = false;
		return;
	}

	qboolean reset = !view->valid || now - view->received > 250 ||
		(ps->pmove.pm_flags & PMF_TIME_TELEPORT);
	for (int i = 0; i < 3; ++i)
		if (abs(view->origin[i] - ps->pmove.origin[i]) > 256 * 8)
			reset = true;
	VectorCopy(ps->pmove.origin, view->origin);
	view->received = now;
	if (reset)
	{
		view->valid = true;
		VectorCopy(ps->viewoffset, view->from_offset);
		VectorCopy(ps->kick_angles, view->from_kick);
		view->duration = 0;
	}
	else
	{
		if (VectorCompare(view->offset, ps->viewoffset) &&
			VectorCompare(view->kick, ps->kick_angles))
			return;
		CL_ViewOffsets(view, now, view->from_offset, view->from_kick);
		/* Keep the existing short transition into a crouch. */
		view->duration = fabsf(ps->viewoffset[2] - view->offset[2]) > 10 ? interval : 100;
	}
	VectorCopy(ps->viewoffset, view->offset);
	VectorCopy(ps->kick_angles, view->kick);
	view->changed = now;
}

/* Match SV_CalcGunOffset's stride and turn scales using the motion the
 * camera is actually showing. Waiting for the server's copy makes the
 * model sway after the turn has already ended, especially over the WAN. */
static inline void
CL_ViewSway(view_sway_t *sway, unsigned now, const vec3_t angles,
		float speed, int flags, vec3_t result)
{
	unsigned elapsed = now - sway->updated;
	if (!sway->valid || elapsed > 250 || (flags & PMF_TIME_TELEPORT))
	{
		sway->valid = true;
		VectorClear(sway->turn);
		sway->speed = sway->phase = 0;
	}
	else if (elapsed)
	{
		float dt = elapsed * 0.001f;
		float blend = 1 - expf(-dt / 0.04f);
		for (int i = 0; i < 3; ++i)
		{
			float delta = LerpAngle(angles[i], sway->angles[i], 1) - angles[i];
			float turn = Q_clamp(delta * 0.1f / dt, -45.0f, 45.0f);
			sway->turn[i] += blend * (turn - sway->turn[i]);
		}
		float target = (flags & PMF_ON_GROUND) && speed >= 5 ? speed : 0;
		sway->speed += blend * (target - sway->speed);
		if (target)
		{
			float rate = speed > 210 ? 2.5f : speed > 100 ? 1.25f : 0.625f;
			sway->phase += dt * rate * ((flags & PMF_DUCKED) ? 4 : 1);
			sway->phase = fmodf(sway->phase, 2);
		}
		else if (sway->speed < 1)
			sway->phase = 0;
	}
	sway->updated = now;
	VectorCopy(angles, sway->angles);
	float bob = sway->speed * sinf(sway->phase * (float)M_PI) * 0.005f;
	result[PITCH] = fabsf(bob) + 0.2f * sway->turn[PITCH];
	result[YAW] = 2 * bob + 0.2f * sway->turn[YAW];
	result[ROLL] = bob + 0.1f * sway->turn[YAW] + 0.2f * sway->turn[ROLL];
}

#endif
