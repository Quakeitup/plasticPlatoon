/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * Player movement code. This is the core of Quake IIs legendary physics
 * engine
 *
 * =======================================================================
 */

#include "header/common.h"
#include "../client/sound/header/local.h"
#include "../client/header/client.h"

#define STEPSIZE 18
#define WALL_CLIMB_DOT 0.75f

/* all of the locals will be zeroed before each
 * pmove, just to make damn sure we don't have
 * any differences when running on client or server */

typedef struct
{
	vec3_t origin; /* full float precision */
	vec3_t velocity; /* full float precision */

	vec3_t forward, right, up;
	float frametime;

	csurface_t *groundsurface;
	cplane_t groundplane;
	int groundcontents;

	vec3_t previous_origin;
} pml_t;

pmove_t *pm;
pml_t pml;

/* movement parameters */
float pm_stopspeed = 100;
float pm_maxspeed = 300;
float pm_duckspeed = 100;
#define COOP_CRAWL_SPEED 60.0f
float pm_accelerate = 10;
float pm_airaccelerate = 0;
float pm_wateraccelerate = 10;
float pm_friction = 6;
float pm_waterfriction = 1;
float pm_waterspeed = 400;

#define STOP_EPSILON 0.1 /* Slide off of the impacting object returns the blocked flags (1 = floor, 2 = step / wall) */
#define MIN_STEP_NORMAL 0.7 /* can't step up onto very steep slopes */
#define MAX_CLIP_PLANES 5

static void
PM_ClipVelocity(vec3_t in, vec3_t normal, vec3_t out, float overbounce)
{
	float backoff;
	float change;
	int i;

	backoff = DotProduct(in, normal) * overbounce;

	for (i = 0; i < 3; i++)
	{
		change = normal[i] * backoff;
		out[i] = in[i] - change;

		if ((out[i] > -STOP_EPSILON) && (out[i] < STOP_EPSILON))
		{
			out[i] = 0;
		}
	}
}

/*
 * Each intersection will try to step over the obstruction instead of
 * sliding along it.
 *
 * Returns a new origin, velocity, and contact entity
 * Does not modify any world state?
 */
static void
PM_StepSlideMove_(void)
{
	int bumpcount, numbumps;
	vec3_t dir;
	float d;
	int numplanes;
	vec3_t planes[MAX_CLIP_PLANES];
	vec3_t primal_velocity;
	int i, j;
	trace_t trace;
	vec3_t end;
	float time_left;

	numbumps = 4;

	VectorCopy(pml.velocity, primal_velocity);
	numplanes = 0;

	time_left = pml.frametime;

	for (bumpcount = 0; bumpcount < numbumps; bumpcount++)
	{
		for (i = 0; i < 3; i++)
		{
			end[i] = pml.origin[i] + time_left * pml.velocity[i];
		}

		trace = pm->trace(pml.origin, pm->mins, pm->maxs, end);

		if (trace.allsolid)
		{
			/* entity is trapped in another solid */
			pml.velocity[2] = 0; /* don't build up falling damage */
			return;
		}

		if (trace.fraction > 0)
		{
			/* actually covered some distance */
			VectorCopy(trace.endpos, pml.origin);
			numplanes = 0;
		}

		if (trace.fraction == 1)
		{
			break; /* moved the entire distance */
		}

		/* save entity for contact */
		if ((pm->numtouch < MAXTOUCH) && trace.ent)
		{
			pm->touchents[pm->numtouch] = trace.ent;
			pm->numtouch++;
		}

		time_left -= time_left * trace.fraction;

		/* slide along this plane */
		if (numplanes >= MAX_CLIP_PLANES)
		{
			/* this shouldn't really happen */
			VectorCopy(vec3_origin, pml.velocity);
			break;
		}

		VectorCopy(trace.plane.normal, planes[numplanes]);
		numplanes++;

		/* modify original_velocity so it parallels all of the clip planes */
		for (i = 0; i < numplanes; i++)
		{
			PM_ClipVelocity(pml.velocity, planes[i], pml.velocity, 1.01f);

			for (j = 0; j < numplanes; j++)
			{
				if (j != i)
				{
					if (DotProduct(pml.velocity, planes[j]) < 0)
					{
						break; /* not ok */
					}
				}
			}

			if (j == numplanes)
			{
				break;
			}
		}

		if (i != numplanes)
		{
			/* go along this plane */
		}
		else
		{
			/* go along the crease */
			if (numplanes != 2)
			{
				VectorCopy(vec3_origin, pml.velocity);
				break;
			}

			CrossProduct(planes[0], planes[1], dir);
			d = DotProduct(dir, pml.velocity);
			VectorScale(dir, d, pml.velocity);
		}

		/* if velocity is against the original velocity, stop dead
		   to avoid tiny occilations in sloping corners */
		if (DotProduct(pml.velocity, primal_velocity) <= 0)
		{
			VectorCopy(vec3_origin, pml.velocity);
			break;
		}
	}

	/* Ladders and Sticky Boots also use pm_time to store a direction. */
	if (pm->s.pm_time && (pm->s.pm_flags & PMF_TIMED))
	{
		VectorCopy(primal_velocity, pml.velocity);
	}
}

static void
PM_StepSlideMove(void)
{
	vec3_t start_o, start_v;
	vec3_t down_o, down_v;
	trace_t trace;
	float down_dist, up_dist;
	vec3_t up, down;

	VectorCopy(pml.origin, start_o);
	VectorCopy(pml.velocity, start_v);

	PM_StepSlideMove_();

	VectorCopy(pml.origin, down_o);
	VectorCopy(pml.velocity, down_v);

	VectorCopy(start_o, up);
	up[2] += STEPSIZE;

	trace = pm->trace(up, pm->mins, pm->maxs, up);

	if (trace.allsolid)
	{
		return; /* can't step up */
	}

	/* try sliding above */
	VectorCopy(up, pml.origin);
	VectorCopy(start_v, pml.velocity);

	PM_StepSlideMove_();

	/* push down the final amount */
	VectorCopy(pml.origin, down);
	down[2] -= STEPSIZE;
	trace = pm->trace(pml.origin, pm->mins, pm->maxs, down);

	if (!trace.allsolid)
	{
		VectorCopy(trace.endpos, pml.origin);
	}

	VectorCopy(pml.origin, up);

	/* decide which one went farther */
	down_dist = (down_o[0] - start_o[0]) * (down_o[0] - start_o[0])
				+ (down_o[1] - start_o[1]) * (down_o[1] - start_o[1]);
	up_dist = (up[0] - start_o[0]) * (up[0] - start_o[0])
			  + (up[1] - start_o[1]) * (up[1] - start_o[1]);

	if ((down_dist > up_dist) || (trace.plane.normal[2] < MIN_STEP_NORMAL))
	{
		VectorCopy(down_o, pml.origin);
		VectorCopy(down_v, pml.velocity);
		return;
	}

	pml.velocity[2] = down_v[2];
}

/*
 * Handles both ground friction and water friction
 */
static void
PM_Friction(void)
{
	float *vel;
	float speed, newspeed, control;
	float friction;
	float drop;

	vel = pml.velocity;

	speed = VectorLength(vel);

	if (speed < 1)
	{
		vel[0] = 0;
		vel[1] = 0;
		return;
	}

	drop = 0;

	/* apply ground friction */
	if (pm->groundentity && pml.groundsurface &&
		 !(pml.groundsurface->flags & SURF_SLICK))
	{
		friction = pm_friction;
		control = speed < pm_stopspeed ? pm_stopspeed : speed;
		drop += control * friction * pml.frametime;
	}

	/* apply water friction */
	if (pm->waterlevel)
	{
		drop += speed * pm_waterfriction * pm->waterlevel * pml.frametime;
	}

	/* scale the velocity */
	newspeed = speed - drop;

	if (newspeed < 0)
	{
		newspeed = 0;
	}

	newspeed /= speed;

	vel[0] = vel[0] * newspeed;
	vel[1] = vel[1] * newspeed;
	vel[2] = vel[2] * newspeed;
}

/* Used for speedoomter display. */
void GetPlayerSpeed(float *speed, float *speedxy)
{
	*speedxy = sqrt(pml.velocity[0] * pml.velocity[0] + pml.velocity[1] * pml.velocity[1]);
	*speed = VectorLength(pml.velocity);
}

/*
 * Handles user intended acceleration
 */
static void
PM_Accelerate(vec3_t wishdir, float wishspeed, float accel)
{
	int i;
	float addspeed, accelspeed, currentspeed;

	currentspeed = DotProduct(pml.velocity, wishdir);
	addspeed = wishspeed - currentspeed;

	if (addspeed <= 0)
	{
		return;
	}

	accelspeed = accel * pml.frametime * wishspeed;

	if (accelspeed > addspeed)
	{
		accelspeed = addspeed;
	}

	for (i = 0; i < 3; i++)
	{
		pml.velocity[i] += accelspeed * wishdir[i];
	}
}

static void
PM_AirAccelerate(vec3_t wishdir, float wishspeed, float accel)
{
	int i;
	float addspeed, accelspeed, currentspeed, wishspd = wishspeed;

	if (wishspd > 30)
	{
		wishspd = 30;
	}

	currentspeed = DotProduct(pml.velocity, wishdir);
	addspeed = wishspd - currentspeed;

	if (addspeed <= 0)
	{
		return;
	}

	accelspeed = accel * wishspeed * pml.frametime;

	if (accelspeed > addspeed)
	{
		accelspeed = addspeed;
	}

	for (i = 0; i < 3; i++)
	{
		pml.velocity[i] += accelspeed * wishdir[i];
	}
}

static void
PM_AddCurrents(vec3_t wishvel)
{
	/* add water currents */
	if (pm->watertype & MASK_CURRENT)
	{
		vec3_t v;
		float s;

		VectorClear(v);

		if (pm->watertype & CONTENTS_CURRENT_0)
		{
			v[0] += 1;
		}

		if (pm->watertype & CONTENTS_CURRENT_90)
		{
			v[1] += 1;
		}

		if (pm->watertype & CONTENTS_CURRENT_180)
		{
			v[0] -= 1;
		}

		if (pm->watertype & CONTENTS_CURRENT_270)
		{
			v[1] -= 1;
		}

		if (pm->watertype & CONTENTS_CURRENT_UP)
		{
			v[2] += 1;
		}

		if (pm->watertype & CONTENTS_CURRENT_DOWN)
		{
			v[2] -= 1;
		}

		s = pm_waterspeed;

		if ((pm->waterlevel == 1) && (pm->groundentity))
		{
			s /= 2;
		}

		VectorMA(wishvel, s, v, wishvel);
	}

	/* add conveyor belt velocities */
	if (pm->groundentity)
	{
		vec3_t v;

		VectorClear(v);

		if (pml.groundcontents & CONTENTS_CURRENT_0)
		{
			v[0] += 1;
		}

		if (pml.groundcontents & CONTENTS_CURRENT_90)
		{
			v[1] += 1;
		}

		if (pml.groundcontents & CONTENTS_CURRENT_180)
		{
			v[0] -= 1;
		}

		if (pml.groundcontents & CONTENTS_CURRENT_270)
		{
			v[1] -= 1;
		}

		if (pml.groundcontents & CONTENTS_CURRENT_UP)
		{
			v[2] += 1;
		}

		if (pml.groundcontents & CONTENTS_CURRENT_DOWN)
		{
			v[2] -= 1;
		}

		VectorMA(wishvel, 100, v, wishvel);
	}
}

static float
PM_InfectedSpeed(void)
{
	int percent = pm->zombie_speed_percent > 0 ? pm->zombie_speed_percent : 125;
	if (pm->s.pm_flags & PMF_ULTRASPEED) percent += 50;
	return percent / 100.0f;
}

static void
PM_WaterMove(void)
{
	int i;
	vec3_t wishvel;
	float wishspeed;
	vec3_t wishdir;
	float maxspeed = (pm->s.pm_flags & PMF_COOP_DOWNED) ? COOP_CRAWL_SPEED : pm_maxspeed;

	/* user intentions */
	for (i = 0; i < 3; i++)
	{
		wishvel[i] = pml.forward[i] * pm->cmd.forwardmove +
					 pml.right[i] * pm->cmd.sidemove;
	}

	if (!pm->cmd.forwardmove && !pm->cmd.sidemove && !pm->cmd.upmove)
	{
		wishvel[2] -= 60; /* drift towards bottom */
	}
	else
	{
		wishvel[2] += pm->cmd.upmove;
	}

	PM_AddCurrents(wishvel);

	VectorCopy(wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);

	if (pm->zombie)
	{
		wishspeed *= PM_InfectedSpeed();
		maxspeed *= PM_InfectedSpeed();
	}
	if (wishspeed > maxspeed)
	{
		wishspeed = maxspeed;
	}

	wishspeed *= 0.5;

	PM_Accelerate(wishdir, wishspeed, pm_wateraccelerate);

	PM_StepSlideMove();
}

static qboolean
PM_IsRunnableWall(const trace_t *trace)
{
	return trace->fraction < 1 && !trace->startsolid && (trace->contents & CONTENTS_SOLID) &&
		(!trace->surface || !(trace->surface->flags & SURF_SKY)) &&
		fabsf(trace->plane.normal[2]) <= 0.1f;
}

static void
PM_LastWallNormal(vec3_t normal)
{
	float yaw = PM_LadderTimeToYaw(pm->s.pm_time) * (M_PI / 180.0f);
	VectorSet(normal, cosf(yaw), sinf(yaw), 0);
}

/* Keep the current face ahead of a bump's leading edge in the probe order.
 * Only an ongoing run can follow a recess as deep as a stair step. */
static qboolean
PM_WallContact(const vec3_t dir, qboolean running, vec3_t normal)
{
	vec3_t probes[] = {
		{0, 0, 0},
		{dir[0], dir[1], 0},
		{-dir[1], dir[0], 0},
		{dir[1], -dir[0], 0}
	};

	if (running)
	{
		PM_LastWallNormal(normal);
		VectorNegate(normal, probes[0]);
	}

	for (int i = running ? 0 : 1; i < ARRLEN(probes); ++i)
	{
		vec3_t end;
		/* Allow for snapping the previous position to eighths. */
		float reach = i == 0 ? STEPSIZE + 0.125f : 6;
		VectorMA(pml.origin, reach, probes[i], end);
		trace_t trace = pm->trace(pml.origin, pm->mins, pm->maxs, end);
		if (!PM_IsRunnableWall(&trace) ||
			(i == 0 && DotProduct(trace.plane.normal, normal) < MIN_STEP_NORMAL))
		{
			continue;
		}

		VectorCopy(trace.plane.normal, normal);
		normal[2] = 0;
		VectorNormalize(normal);
		if (DotProduct(dir, normal) <= 0.15f)
		{
			if (trace.fraction * reach > 6)
				VectorCopy(trace.endpos, pml.origin);
			return true;
		}
	}
	return false;
}

/* A wall step goes out from the wall, along it (including a vertical
 * climb), then back onto a supporting face. Sweep the hull on all legs. */
static void
PM_WallStepSlideMove(const vec3_t normal)
{
	vec3_t start, along, goal, remaining, out, ahead;
	VectorCopy(pml.origin, start);
	VectorMA(pml.velocity, -DotProduct(pml.velocity, normal), normal, along);
	VectorMA(start, pml.frametime, along, goal);

	/* Keep the normal move unless it fell short along the wall. */
	PM_StepSlideMove();
	VectorSubtract(goal, pml.origin, remaining);
	if (DotProduct(remaining, along) <= 0)
		return;

	VectorMA(start, STEPSIZE, normal, out);
	trace_t trace = pm->trace(start, pm->mins, pm->maxs, out);
	if (trace.startsolid || trace.fraction == 0)
		return;
	VectorCopy(trace.endpos, out);

	VectorMA(out, pml.frametime, along, ahead);
	trace = pm->trace(out, pm->mins, pm->maxs, ahead);
	if (trace.startsolid || trace.fraction < 1)
		return;

	trace = pm->trace(ahead, pm->mins, pm->maxs, goal);
	if (!PM_IsRunnableWall(&trace) || DotProduct(trace.plane.normal, normal) < MIN_STEP_NORMAL)
		return;

	VectorCopy(trace.endpos, pml.origin);
	VectorCopy(along, pml.velocity);
}

/* Keep the last face in the predicted state, even after a kick. Turning
 * along that wall or tapping Jump again cannot refill its vertical speed. */
static void
PM_ClearWallRun(void)
{
	if ((pm->s.pm_flags & PMF_BOOTS_SPENT) && !(pm->s.pm_flags & (PMF_TIMED | PMF_ON_LADDER)))
		pm->s.pm_time = 0;
	pm->s.pm_flags &= ~(PMF_BOOTS_SPENT | PMF_WALL_RUN);
}

static qboolean
PM_WallRun(const vec3_t dir, float speed, vec3_t normal)
{
	qboolean running = (pm->s.pm_flags & PMF_WALL_RUN) != 0;

	pm->s.pm_flags &= ~PMF_WALL_RUN;
	if (!(pm->s.pm_flags & PMF_STICKY_BOOTS) ||
		(pm->s.pm_flags & (PMF_CHUTE_OPEN | PMF_TIMED)))
		return false;

	/* Release into the wall to finish a climb straight up. Keep the
	 * outward kick for side runs and turns toward the opposite wall. */
	if (running && pm->cmd.upmove >= 0 && pm->cmd.upmove < 10)
	{
		PM_LastWallNormal(normal);
		/* When movement and Jump are released together, use the view
		 * and remaining speed to distinguish a climb from a strafe. */
		qboolean climb = speed >= 100 ? -DotProduct(dir, normal) >= WALL_CLIMB_DOT :
			-DotProduct(pml.forward, normal) >= WALL_CLIMB_DOT &&
			hypotf(pml.velocity[0], pml.velocity[1]) < 180;
		if (climb)
		{
			pml.velocity[0] = pml.velocity[1] = 0;
		}
		else
		{
			float push = 280 - DotProduct(pml.velocity, normal);
			VectorMA(pml.velocity, push, normal, pml.velocity);
		}
		pml.velocity[2] = Q_max(360, pml.velocity[2] + 120);
		return true;
	}
	if (pm->cmd.upmove < 10 || speed < 100 || pml.velocity[2] < -160)
		return false;

	if (!PM_WallContact(dir, running, normal))
	{
		/* Settle onto narrow perches instead of launching past them at
		 * full climbing speed. Releasing Jump still gives the normal leap. */
		if (pm->zombie && running && pml.velocity[2] > 150)
			pml.velocity[2] = 60;
		/* Carry a blocked climber over the lip. Keep a side runner's speed. */
		if (running && pml.velocity[2] > 0 && hypotf(pml.velocity[0], pml.velocity[1]) < 180)
		{
			pml.velocity[0] = dir[0] * 180;
			pml.velocity[1] = dir[1] * 180;
		}
		return false;
	}

	float yaw = atan2f(normal[1], normal[0]) * (180.0f / M_PI);
	if (!running && !pm->zombie && (pm->s.pm_flags & PMF_BOOTS_SPENT) &&
		fabsf(PM_LadderAngleDelta(yaw, PM_LadderTimeToYaw(pm->s.pm_time))) < 35)
		return false;

	float into = -DotProduct(dir, normal);
	if (into >= WALL_CLIMB_DOT)
	{
		/* Clawed Feet keep climbing while pushing into the wall. Ordinary
		 * boots lose lift after about 210 units from first contact. */
		if (!running || pm->zombie)
		{
			pml.velocity[2] = 420;
		}
		if (pml.velocity[2] <= 0)
		{
			return false;
		}
		pml.velocity[0] = dir[0] * speed;
		pml.velocity[1] = dir[1] * speed;
		if (!pm->zombie)
			pml.velocity[2] -= 400 * pml.frametime;
	}
	else
	{
		/* A shallow arc lasts up to 1.2 seconds. Redirect the full input
		 * speed along the wall even when pushing diagonally into it. */
		vec3_t along;
		VectorMA(dir, into, normal, along);
		VectorNormalize(along);
		if (pm->zombie)
		{
			/* Hold altitude on an unlimited sideways wall run. */
			pml.velocity[2] = running ? 0 : 150;
		}
		else if (!running || pml.velocity[2] > 150)
		{
			pml.velocity[2] = 150;
		}
		if (pml.velocity[2] <= -150)
		{
			return false;
		}
		pml.velocity[0] = along[0] * speed;
		pml.velocity[1] = along[1] * speed;
		if (!pm->zombie)
			pml.velocity[2] -= 250 * pml.frametime;
	}

	pm->s.pm_time = PM_LadderYawToTime(yaw);
	pm->s.pm_flags |= PMF_BOOTS_SPENT | PMF_WALL_RUN | PMF_JUMP_HELD;
	return true;
}

static void
PM_AirMove(void)
{
	int i;
	vec3_t wishvel;
	float fmove, smove;
	vec3_t wishdir;
	float wishspeed;
	float maxspeed;

	fmove = pm->cmd.forwardmove;
	smove = pm->cmd.sidemove;

	for (i = 0; i < 2; i++)
	{
		wishvel[i] = pml.forward[i] * fmove + pml.right[i] * smove;
	}

	wishvel[2] = 0;

	PM_AddCurrents(wishvel);

	VectorCopy(wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);

	/* clamp to server defined max speed */
	maxspeed = (pm->s.pm_flags & PMF_DUCKED) ? pm_duckspeed : pm_maxspeed;
	if (pm->zombie)
	{
		wishspeed *= PM_InfectedSpeed();
		maxspeed *= PM_InfectedSpeed();
	}
	else if (pm->s.pm_flags & PMF_ULTRASPEED)
	{
		/* Scale both the analog demand and the running speed limit. */
		wishspeed *= 1.5f;
		maxspeed *= 1.5f;
	}
	if (pm->s.pm_flags & PMF_COOP_DOWNED)
	{
		maxspeed = COOP_CRAWL_SPEED;
	}

	if (wishspeed > maxspeed)
	{
		VectorScale(wishvel, maxspeed / wishspeed, wishvel);
		wishspeed = maxspeed;
	}

	if (pm->groundentity)
	{
		/* walking on ground */
		pml.velocity[2] = 0;
		PM_Accelerate(wishdir, wishspeed, pm_accelerate);

		if (pm->s.gravity > 0)
		{
			pml.velocity[2] = 0;
		}
		else
		{
			pml.velocity[2] -= pm->s.gravity * pml.frametime;
		}

		if (!pml.velocity[0] && !pml.velocity[1])
		{
			return;
		}

		PM_StepSlideMove();
	}
	else
	{
		vec3_t normal;
		if (PM_WallRun(wishdir, wishspeed, normal))
		{
			/* A slightly inclined face can redirect horizontal speed upward.
			 * Don't let that refill the run on every collision. */
			float vertical = pml.velocity[2];
			if (pm->s.pm_flags & PMF_WALL_RUN)
				PM_WallStepSlideMove(normal);
			else
				PM_StepSlideMove(); /* jump off */
			pml.velocity[2] = Q_min(pml.velocity[2], vertical);
			return;
		}

		/* not on ground, so little effect on velocity */
		if (pm_airaccelerate)
		{
			PM_AirAccelerate(wishdir, wishspeed, pm_accelerate);
		}
		else
		{
			PM_Accelerate(wishdir, wishspeed, 1);
		}

		pml.velocity[2] -= pm->s.gravity * pml.frametime;
		if (pm->s.pm_flags & PMF_CHUTE_OPEN)
		{
			pml.velocity[2] = Q_max(-85, pml.velocity[2]);
		}
		PM_StepSlideMove();
	}
}

/* Ground movement is deck-relative because the pusher carries the player.
 * Air movement is world-relative. Convert once at each transition using
 * the velocity at the player's feet (pivot velocity + omega cross offset). */
static void
PM_RailMomentum(qboolean landing)
{
	/* Prediction returns a snapshot entity or the world sentinel. Server
	 * edicts start with the same entity_state_t. */
	if (!pm->groundentity || pm->groundentity == (struct edict_s *)1)
		return;
	const entity_state_t *car = (const entity_state_t *)pm->groundentity;
	if (car->solid != 31 || !(car->skinnum & PP_RAIL_MOTION))
		return;

	vec3_t deck;
	float speed = (car->skinnum & 0xfff) * 0.125f;
	float turn = ((car->skinnum >> 12) & 0xffff) / 4096.0f;
	AngleVectors(car->angles, deck, NULL, NULL);
	deck[0] = speed * deck[0] - turn * (pml.origin[1] - car->origin[1]);
	deck[1] = speed * deck[1] + turn * (pml.origin[0] - car->origin[0]);
	deck[2] = 0;

	if (landing)
	{
		/* Cancel only the shared forward motion. Boarding from the side
		 * with no forward speed shouldn't kick the player backwards. */
		float squared = VectorLengthSquared(deck);
		if (squared > 0)
		{
			float shared = DotProduct(pml.velocity, deck) / squared;
			VectorMA(pml.velocity, -Q_clamp(shared, 0, 1), deck, pml.velocity);
		}
	}
	else
		VectorAdd(pml.velocity, deck, pml.velocity);
}

static void
PM_CatagorizePosition(void)
{
	vec3_t point;
	int cont;
	trace_t trace;
	float sample1;
	float sample2;

	/* if the player hull point one unit down
	   is solid, the player is on ground */

	/* see if standing on something solid */
	point[0] = pml.origin[0];
	point[1] = pml.origin[1];
	point[2] = pml.origin[2] - 0.25f;

	if (pml.velocity[2] > 180)
	{
		pm->s.pm_flags &= ~PMF_ON_GROUND;
		pm->groundentity = NULL;
	}
	else
	{
		trace = pm->trace(pml.origin, pm->mins, pm->maxs, point);
		pml.groundplane = trace.plane;
		pml.groundsurface = trace.surface;
		pml.groundcontents = trace.contents;

		if (!trace.ent || ((trace.plane.normal[2] < 0.7) && !trace.startsolid))
		{
			pm->groundentity = NULL;
			pm->s.pm_flags &= ~PMF_ON_GROUND;
		}
		else
		{
			pm->groundentity = trace.ent;

			/* hitting solid ground will end a waterjump */
			if (pm->s.pm_flags & PMF_TIME_WATERJUMP)
			{
				pm->s.pm_flags &=
					~(PMF_TIME_WATERJUMP | PMF_TIME_LAND | PMF_TIME_TELEPORT);
				pm->s.pm_time = 0;
			}

			if (!(pm->s.pm_flags & PMF_ON_GROUND))
			{
				/* just hit the ground */
				PM_RailMomentum(true);
				pm->s.pm_flags |= PMF_ON_GROUND;

				/* don't do landing time if we were just going down a slope;
				   a climber's pm_time is the ladder's facing */
				if ((pml.velocity[2] < -200) && !(pm->s.pm_flags & PMF_ON_LADDER))
				{
					pm->s.pm_flags |= PMF_TIME_LAND;

					/* don't allow another jump for a little while */
					if (pml.velocity[2] < -400)
					{
						pm->s.pm_time = 25;
					}
					else
					{
						pm->s.pm_time = 18;
					}
				}
			}
		}

		if ((pm->numtouch < MAXTOUCH) && trace.ent)
		{
			pm->touchents[pm->numtouch] = trace.ent;
			pm->numtouch++;
		}
	}

	/* get waterlevel, accounting for ducking */
	pm->waterlevel = 0;
	pm->watertype = 0;

	sample2 = pm->viewheight - pm->mins[2];
	sample1 = sample2 / 2;

	point[2] = pml.origin[2] + pm->mins[2] + 1;
	cont = pm->pointcontents(point);

	if (cont & MASK_WATER)
	{
		pm->watertype = cont;
		pm->waterlevel = 1;
		point[2] = pml.origin[2] + pm->mins[2] + sample1;
		cont = pm->pointcontents(point);

		if (cont & MASK_WATER)
		{
			pm->waterlevel = 2;
			point[2] = pml.origin[2] + pm->mins[2] + sample2;
			cont = pm->pointcontents(point);

			if (cont & MASK_WATER)
			{
				pm->waterlevel = 3;
			}
		}
	}
}

static void
PM_JumpImpulse(void)
{
	float speed = 270;
	pm->leap_started = pm->leap;
	if (pm->zombie)
	{
		/* Height varies with the square of takeoff speed. Account for
		 * gravity being applied before movement in each command. */
		float half_step = Q_clamp(pm->s.gravity * pml.frametime * .5f, 0, 135);
		int percent = pm->zombie_jump_percent > 0 ? pm->zombie_jump_percent : 150;
		if (pm->leap || pm->monstrosity) percent = Q_max(percent, 300);
		speed = half_step + (270 - half_step) * sqrtf(percent / 100.0f);
		if (pm->monstrosity)
		{
			vec3_t dir;
			VectorScale(pml.forward, pm->cmd.forwardmove, dir);
			VectorMA(dir, pm->cmd.sidemove, pml.right, dir);
			dir[2] = 0;
			if (VectorNormalize(dir) > 0)
			{
				pml.velocity[0] = dir[0] * 720;
				pml.velocity[1] = dir[1] * 720;
			}
		}
	}
	pml.velocity[2] = Q_max(0, pml.velocity[2]) + speed;
}

static void
PM_CheckJump(void)
{
	if (pm->s.pm_flags & PMF_TIME_LAND)
	{
		/* hasn't been long enough since landing to jump again */
		return;
	}

	if (pm->cmd.upmove < 10)
	{
		/* not holding jump */
		pm->s.pm_flags &= ~PMF_JUMP_HELD;
		return;
	}

	/* must wait for jump to be released */
	if (pm->s.pm_flags & PMF_JUMP_HELD)
	{
		return;
	}

	if (pm->s.pm_type == PM_DEAD)
	{
		return;
	}

	if (pm->waterlevel >= 2)
	{
		/* swimming, not jumping */
		pm->groundentity = NULL;

		if (pml.velocity[2] <= -300)
		{
			return;
		}

		if (pm->watertype == CONTENTS_WATER)
		{
			pml.velocity[2] = 100;
		}
		else if (pm->watertype == CONTENTS_SLIME)
		{
			pml.velocity[2] = 80;
		}
		else
		{
			pml.velocity[2] = 50;
		}

		return;
	}

	if (pm->groundentity == NULL)
	{
		if ((pm->s.pm_flags & PMF_PARACHUTE) &&
			((pm->s.pm_flags & PMF_CHUTE_OPEN) || pml.velocity[2] < 0))
		{
			pm->s.pm_flags ^= PMF_CHUTE_OPEN;
			pm->s.pm_flags |= PMF_JUMP_HELD;
		}
		else if (pm->s.pm_flags & PMF_BOOTS_SPENT)
		{
			/* Holding Jump for the next wall must not deploy a parachute
			 * when the kick passes its apex. */
			pm->s.pm_flags |= PMF_JUMP_HELD;
		}
		return;
	}

	pm->s.pm_flags |= PMF_JUMP_HELD;

	PM_RailMomentum(false);
	pm->groundentity = NULL;
	PM_JumpImpulse();
}

static void
PM_CheckSpecialMovement(void)
{
	vec3_t spot;
	int cont;
	vec3_t flatforward;

	if (pm->s.pm_time && (pm->s.pm_flags & PMF_TIMED))
	{
		return;
	}

	/* Plastic Platoon: walking into a ladder no longer climbs it; Use grabs
	   one (PM_LadderMove) */
	flatforward[0] = pml.forward[0];
	flatforward[1] = pml.forward[1];
	flatforward[2] = 0;
	VectorNormalize(flatforward);

	/* check for water jump */
	if (pm->waterlevel != 2)
	{
		return;
	}

	VectorMA(pml.origin, 30, flatforward, spot);
	spot[2] += 4;
	cont = pm->pointcontents(spot);

	if (!(cont & CONTENTS_SOLID))
	{
		return;
	}

	spot[2] += 16;
	cont = pm->pointcontents(spot);

	if (cont)
	{
		return;
	}

	/* jump out of water */
	VectorScale(flatforward, 50, pml.velocity);
	pml.velocity[2] = 350;

	pm->s.pm_flags |= PMF_TIME_WATERJUMP;
	pm->s.pm_time = 255;
}

/*
 * Ladders. Use (game code) sets PMF_ON_LADDER and the facing; from then on
 * the climber holds on. Forward and back climb, jump leaps off, and the ends
 * of the ladder let go by themselves. A ladder is a brush with
 * CONTENTS_LADDER: a solid one, held while it is within reach in front, or a
 * non-solid volume (mappers add CONTENTS_MIST, which keeps the BSP compiler
 * from making it solid), held while the climber's body is inside it.
 */
#define PM_LADDER_PULL_SPEED 200.0f
#define PM_LADDER_LEAP_SPEED 200.0f
#define PM_LADDER_LEAP_UP 220.0f
#define PM_LADDER_MANTLE_SPEED 150.0f
#define PM_LADDER_MANTLE_UP 200.0f

static void
PM_LadderRelease(void)
{
	pm->s.pm_flags &= ~PMF_ON_LADDER;
	pm->s.pm_time = 0;
}

static void
PM_LadderFacing(vec3_t facing)
{
	float yaw = PM_LadderTimeToYaw(pm->s.pm_time) * (float)(M_PI / 180.0);

	facing[0] = cosf(yaw);
	facing[1] = sinf(yaw);
	facing[2] = 0;
}

/* Feet, middle or head inside a ladder volume. */
static qboolean
PM_LadderInVolume(const vec3_t origin)
{
	float heights[3] = {pm->mins[2] + 1, 0, pm->maxs[2] - 1};
	vec3_t point;

	for (int i = 0; i < 3; i++)
	{
		VectorCopy(origin, point);
		point[2] += heights[i];

		if (pm->pointcontents(point) & CONTENTS_LADDER)
		{
			return true;
		}
	}

	return false;
}

static qboolean
PM_LadderHeld(const vec3_t origin, const vec3_t facing)
{
	vec3_t start, end;
	trace_t trace;

	if (PM_LadderInVolume(origin))
	{
		return true;
	}

	VectorCopy(origin, start);
	VectorMA(start, PM_LADDER_HOLD_REACH, facing, end);
	trace = pm->trace(start, pm->mins, pm->maxs, end);

	return (trace.fraction < 1) && (trace.contents & CONTENTS_LADDER);
}

/* Pull in until touching something in front or, in a volume, until the
   climber's chest reaches its far side. */
static qboolean
PM_LadderShouldPull(const vec3_t facing)
{
	vec3_t end, chest;
	trace_t trace;

	VectorMA(pml.origin, 1, facing, end);
	trace = pm->trace(pml.origin, pm->mins, pm->maxs, end);

	if (trace.fraction < 1)
	{
		return false;
	}

	VectorMA(pml.origin, 17, facing, chest);

	return !PM_LadderInVolume(pml.origin) ||
		(pm->pointcontents(chest) & CONTENTS_LADDER);
}

/* The ladder ended under a climber going up: hop onto a floor that way. */
static qboolean
PM_LadderMantle(const vec3_t dir)
{
	vec3_t up, ahead, down;
	trace_t trace;

	VectorCopy(pml.origin, up);
	up[2] += STEPSIZE;
	trace = pm->trace(pml.origin, pm->mins, pm->maxs, up);

	if (trace.allsolid)
	{
		return false;
	}

	VectorCopy(trace.endpos, up);
	VectorMA(up, 24, dir, ahead);
	trace = pm->trace(up, pm->mins, pm->maxs, ahead);

	if (trace.allsolid || (trace.fraction < 0.5f))
	{
		return false;
	}

	VectorCopy(trace.endpos, ahead);
	VectorCopy(ahead, down);
	down[2] -= STEPSIZE * 2 + 8;
	trace = pm->trace(ahead, pm->mins, pm->maxs, down);

	if ((trace.fraction == 1) || trace.allsolid ||
		(trace.plane.normal[2] < MIN_STEP_NORMAL))
	{
		return false;
	}

	PM_LadderRelease();
	VectorScale(dir, PM_LADDER_MANTLE_SPEED, pml.velocity);
	pml.velocity[2] = PM_LADDER_MANTLE_UP;

	return true;
}

static void
PM_LadderMove(void)
{
	vec3_t facing, start, end, dir;
	float climb;
	trace_t trace;

	PM_LadderFacing(facing);

	/* jump leaps off, away from the ladder and toward where the climber looks */
	if (pm->cmd.upmove >= 10)
	{
		if (!(pm->s.pm_flags & PMF_JUMP_HELD))
		{
			pm->s.pm_flags |= PMF_JUMP_HELD;
			PM_LadderRelease();

			dir[0] = pml.forward[0];
			dir[1] = pml.forward[1];
			dir[2] = 0;

			if ((VectorNormalize(dir) < 0.01f) ||
				(DotProduct(dir, facing) > -0.25f))
			{
				VectorScale(facing, -1, dir);
			}

			VectorScale(dir, PM_LADDER_LEAP_SPEED, pml.velocity);
			pml.velocity[2] = PM_LADDER_LEAP_UP;
			PM_StepSlideMove();
			return;
		}
	}
	else
	{
		pm->s.pm_flags &= ~PMF_JUMP_HELD;
	}

	climb = pm->cmd.forwardmove / 200.0f;
	climb = Q_clamp(climb, -1.0f, 1.0f);

	VectorClear(pml.velocity);
	if (PM_LadderShouldPull(facing))
	{
		VectorScale(facing, PM_LADDER_PULL_SPEED, pml.velocity);
	}
	pml.velocity[2] = climb * PM_LADDER_CLIMB_SPEED;

	VectorCopy(pml.origin, start);
	PM_StepSlideMove_();

	if (!PM_LadderHeld(pml.origin, facing))
	{
		if (climb > 0)
		{
			/* the top: climb over onto a floor in front or, out of a hatch,
			   onto one the climber looks at; otherwise stay */
			dir[0] = pml.forward[0];
			dir[1] = pml.forward[1];
			dir[2] = 0;

			if (!PM_LadderMantle(facing) &&
				!((VectorNormalize(dir) > 0.01f) && (DotProduct(dir, facing) < 0.5f) &&
					PM_LadderMantle(dir)))
			{
				VectorCopy(start, pml.origin);
				VectorClear(pml.velocity);
			}
		}
		else
		{
			/* the bottom of a ladder that ends in the air: drop */
			PM_LadderRelease();
		}

		return;
	}

	/* back down on the floor: step off */
	if (climb < 0)
	{
		VectorCopy(pml.origin, end);
		end[2] -= 0.25f;
		trace = pm->trace(pml.origin, pm->mins, pm->maxs, end);

		if ((trace.fraction < 1) && (trace.plane.normal[2] >= MIN_STEP_NORMAL))
		{
			PM_LadderRelease();
			VectorClear(pml.velocity);
		}
	}
}

static void
PM_FlyMove(qboolean wings)
{
	float speed, drop, friction, control, newspeed;
	float currentspeed, addspeed, accelspeed;
	int i;
	vec3_t wishvel;
	float fmove, smove;
	vec3_t wishdir;
	float wishspeed;

	if (!wings)
		pm->viewheight = 22;

	/* friction */
	speed = VectorLength(pml.velocity);

	if (speed < 1)
	{
		VectorCopy(vec3_origin, pml.velocity);
	}
	else
	{
		drop = 0;

		friction = pm_friction * 1.5f; /* extra friction */
		control = speed < pm_stopspeed ? pm_stopspeed : speed;
		drop += control * friction * pml.frametime;

		/* scale the velocity */
		newspeed = speed - drop;

		if (newspeed < 0)
		{
			newspeed = 0;
		}

		newspeed /= speed;

		VectorScale(pml.velocity, newspeed, pml.velocity);
	}

	/* accelerate */
	fmove = pm->cmd.forwardmove;
	smove = pm->cmd.sidemove;

	VectorNormalize(pml.forward);
	VectorNormalize(pml.right);

	for (i = 0; i < 3; i++)
	{
		wishvel[i] = pml.forward[i] * fmove + pml.right[i] * smove;
	}

	wishvel[2] += pm->cmd.upmove;

	VectorCopy(wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);

	/* clamp to server defined max speed */
	if (wings)
	{
		/* Fly where you look. Jump and crouch move vertically while
		 * facing the target. Keep the player hull and slide on impact. */
		PM_Accelerate(wishdir, 2 * Q_min(wishspeed, pm_maxspeed), pm_accelerate);
		PM_StepSlideMove_();
		return;
	}
	if (wishspeed > pm_maxspeed)
	{
		VectorScale(wishvel, pm_maxspeed / wishspeed, wishvel);
		wishspeed = pm_maxspeed;
	}

	currentspeed = DotProduct(pml.velocity, wishdir);
	addspeed = wishspeed - currentspeed;

	if (addspeed <= 0)
	{
		return;
	}

	accelspeed = pm_accelerate * pml.frametime * wishspeed;

	if (accelspeed > addspeed)
	{
		accelspeed = addspeed;
	}

	for (i = 0; i < 3; i++)
	{
		pml.velocity[i] += accelspeed * wishdir[i];
	}

	VectorMA(pml.origin, pml.frametime, pml.velocity, pml.origin);
}

/*
 * Sets mins, maxs, and pm->viewheight
 */
static void
PM_CheckDuck(void)
{
	trace_t trace;

	if (pm->s.pm_type == PM_DEAD || pm->s.pm_type == PM_GIB)
	{
		PM_DeadBounds(pm->s.pm_type, pm->mins, pm->maxs);
		if (pm->s.pm_type == PM_DEAD)
			pm->s.pm_flags |= PMF_DUCKED;
		pm->viewheight = pm->s.pm_type == PM_GIB ? 8 : -2;
		return;
	}

	pm->mins[0] = -16;
	pm->mins[1] = -16;

	pm->maxs[0] = 16;
	pm->maxs[1] = 16;

	pm->mins[2] = -24;

	if (pm->s.pm_flags & PMF_COOP_DOWNED)
	{
		pm->s.pm_flags |= PMF_DUCKED;
	}
	else if ((pm->cmd.upmove < 0) && (pm->s.pm_flags & PMF_ON_GROUND) &&
			 !(pm->s.pm_flags & PMF_ON_LADDER))
	{
		/* duck */
		pm->s.pm_flags |= PMF_DUCKED;
	}
	else
	{
		/* stand up if possible */
		if (pm->s.pm_flags & PMF_DUCKED)
		{
			/* try to stand up */
			pm->maxs[2] = 32;
			trace = pm->trace(pml.origin, pm->mins, pm->maxs, pml.origin);

			if (!trace.allsolid)
			{
				pm->s.pm_flags &= ~PMF_DUCKED;
			}
		}
	}

	if (pm->s.pm_flags & PMF_DUCKED)
	{
		pm->maxs[2] = 4;
		pm->viewheight = -2;
	}
	else
	{
		pm->maxs[2] = 32;
		pm->viewheight = 22;
	}

	/* A transformation can happen under a shelf or right against a wall.
	 * Expand to the monster's silhouette as soon as it fits. Keeping the
	 * ordinary hull as a fallback lets the player get clear of the obstruction. */
	if (pm->monstrosity && pm->s.pm_type == PM_NORMAL)
	{
		qboolean crouch = (pm->s.pm_flags & PMF_DUCKED) != 0;
		vec3_t mins = {-24, -24, -24}, maxs = {24, 24, crouch ? 24 : 48};
		trace = pm->trace(pml.origin, mins, maxs, pml.origin);
		if (!trace.allsolid && !trace.startsolid)
		{
			VectorCopy(mins, pm->mins);
			VectorCopy(maxs, pm->maxs);
			pm->viewheight = crouch ? 12 : 30;
		}
	}
}

static void
PM_DeadMove(void)
{
	float forward;

	if (!pm->groundentity)
	{
		return;
	}

	/* extra friction */
	forward = VectorLength(pml.velocity);
	forward -= 20;

	if (forward <= 0)
	{
		VectorClear(pml.velocity);
	}
	else
	{
		VectorNormalize(pml.velocity);
		VectorScale(pml.velocity, forward, pml.velocity);
	}
}

static qboolean
PM_GoodPosition(void)
{
	trace_t trace;
	vec3_t origin, end;
	int i;

	if (pm->s.pm_type == PM_SPECTATOR)
	{
		return true;
	}

	for (i = 0; i < 3; i++)
	{
		origin[i] = end[i] = pm->s.origin[i] * 0.125f;
	}

	trace = pm->trace(origin, pm->mins, pm->maxs, end);

	return !trace.allsolid;
}

/*
 * On exit, the origin will have a value that is pre-quantized to the 0.125
 * precision of the network channel and in a valid position.
 */
static void
PM_SnapPosition(void)
{
	int sign[3];
	int i, j, bits;
	short base[3];
	/* try all single bits first */
	static int jitterbits[8] = {0, 4, 1, 2, 3, 5, 6, 7};

	/* snap velocity to eigths */
	for (i = 0; i < 3; i++)
	{
		pm->s.velocity[i] = (int)(pml.velocity[i] * 8);
	}

	for (i = 0; i < 3; i++)
	{
		if (pml.origin[i] >= 0)
		{
			sign[i] = 1;
		}
		else
		{
			sign[i] = -1;
		}

		pm->s.origin[i] = (int)(pml.origin[i] * 8);

		if (pm->s.origin[i] * 0.125f == pml.origin[i])
		{
			sign[i] = 0;
		}
	}

	VectorCopy(pm->s.origin, base);

	/* try all combinations */
	for (j = 0; j < 8; j++)
	{
		bits = jitterbits[j];
		VectorCopy(base, pm->s.origin);

		for (i = 0; i < 3; i++)
		{
			if (bits & (1 << i))
			{
				pm->s.origin[i] += sign[i];
			}
		}

		if (PM_GoodPosition())
		{
			return;
		}
	}

	/* go back to the last position */
	VectorCopy(pml.previous_origin, pm->s.origin);
}

static void
PM_InitialSnapPosition(void)
{
	int x, y, z;
	short base[3];
	static int offset[3] = {0, -1, 1};

	VectorCopy(pm->s.origin, base);

	for (z = 0; z < 3; z++)
	{
		pm->s.origin[2] = base[2] + offset[z];

		for (y = 0; y < 3; y++)
		{
			pm->s.origin[1] = base[1] + offset[y];

			for (x = 0; x < 3; x++)
			{
				pm->s.origin[0] = base[0] + offset[x];

				if (PM_GoodPosition())
				{
					pml.origin[0] = pm->s.origin[0] * 0.125f;
					pml.origin[1] = pm->s.origin[1] * 0.125f;
					pml.origin[2] = pm->s.origin[2] * 0.125f;
					VectorCopy(pm->s.origin, pml.previous_origin);
					return;
				}
			}
		}
	}

	Com_DPrintf("Bad InitialSnapPosition\n");
}

static void
PM_ClampAngles(void)
{
	short temp;
	int i;

	if (pm->s.pm_flags & PMF_TIME_TELEPORT)
	{
		pm->viewangles[YAW] = SHORT2ANGLE(
				pm->cmd.angles[YAW] + pm->s.delta_angles[YAW]);
		pm->viewangles[PITCH] = 0;
		pm->viewangles[ROLL] = 0;
	}
	else
	{
		/* circularly clamp the angles with deltas */
		for (i = 0; i < 3; i++)
		{
			temp = pm->cmd.angles[i] + pm->s.delta_angles[i];
			pm->viewangles[i] = SHORT2ANGLE(temp);
		}

		/* don't let the player look up or down more than 90 degrees */
		if ((pm->viewangles[PITCH] > 89) && (pm->viewangles[PITCH] < 180))
		{
			pm->viewangles[PITCH] = 89;
		}
		else if ((pm->viewangles[PITCH] < 271) && (pm->viewangles[PITCH] >= 180))
		{
			pm->viewangles[PITCH] = 271;
		}

		/* a climber can't turn their back on the ladder */
		if (pm->s.pm_flags & PMF_ON_LADDER)
		{
			pm->viewangles[YAW] = PM_LadderClampYaw(pm->viewangles[YAW],
					PM_LadderTimeToYaw(pm->s.pm_time));
		}
	}

	AngleVectors(pm->viewangles, pml.forward, pml.right, pml.up);
}

#if !defined(DEDICATED_ONLY)
static void
PM_CalculateViewHeightForDemo()
{
	if (pm->s.pm_type == PM_GIB)
		pm->viewheight = 8;
	else {
		if ((pm->s.pm_flags & PMF_DUCKED) != 0)
			pm->viewheight = -2;
		else
			pm->viewheight = 22;
	}
}

static void
PM_CalculateWaterLevelForDemo()
{
	vec3_t point;
	int cont;

	point[0] = pml.origin[0];
	point[1] = pml.origin[1];
	point[2] = pml.origin[2] + pm->viewheight;

	pm->waterlevel = 0;
	pm->watertype = 0;

	cont = pm->pointcontents(point);

	if ((cont & MASK_WATER) != 0) {
		pm->waterlevel = 3;
		pm->watertype = cont;
	}
}

static void
PM_UpdateUnderwaterSfx()
{
	static int underwater;

	if ((pm->waterlevel == 3) && !underwater)
	{
		underwater = 1;
		snd_is_underwater = 1;

#ifdef USE_OPENAL
		AL_Underwater();
#endif
	}

	if ((pm->waterlevel < 3) && underwater)
	{
		underwater = 0;
		snd_is_underwater = 0;

#ifdef USE_OPENAL
		AL_Overwater();
#endif
	}
}
#endif

/*
 * Can be called by either the server or the client
 */
static void
PM_Move(pmove_t *pmove, qboolean presentation)
{
	pm = pmove;

	/* clear results */
	pm->numtouch = 0;
	pm->leap_started = false;
	VectorClear(pm->viewangles);
	pm->viewheight = 0;
	pm->groundentity = 0;
	pm->watertype = 0;
	pm->waterlevel = 0;

	/* clear all pmove local vars */
	memset(&pml, 0, sizeof(pml));

	/* convert origin and velocity to float values */
	pml.origin[0] = pm->s.origin[0] * 0.125f;
	pml.origin[1] = pm->s.origin[1] * 0.125f;
	pml.origin[2] = pm->s.origin[2] * 0.125f;

	pml.velocity[0] = pm->s.velocity[0] * 0.125f;
	pml.velocity[1] = pm->s.velocity[1] * 0.125f;
	pml.velocity[2] = pm->s.velocity[2] * 0.125f;

	/* save old org in case we get stuck */
	VectorCopy(pm->s.origin, pml.previous_origin);

	pml.frametime = pm->cmd.msec * 0.001f;

	if (pm->s.pm_type != PM_NORMAL || (pm->s.pm_flags &
		(PMF_ON_LADDER | PMF_COOP_DOWNED | PMF_TIME_WATERJUMP | PMF_TIME_TELEPORT)))
	{
		PM_ClearWallRun();
		pm->s.pm_flags &= ~(PMF_CHUTE_OPEN | PMF_GRAPPLING);
	}

	/* death, a vehicle, being downed or a teleport let go of a ladder; a
	   PMF_TIME flag set over a climb owns pm_time from then on */
	if ((pm->s.pm_flags & PMF_ON_LADDER) &&
		((pm->s.pm_type != PM_NORMAL) || (pm->s.pm_flags & (PMF_COOP_DOWNED |
			PMF_TIME_WATERJUMP | PMF_TIME_LAND | PMF_TIME_TELEPORT))))
	{
		pm->s.pm_flags &= ~PMF_ON_LADDER;

		if (!(pm->s.pm_flags & (PMF_TIME_WATERJUMP | PMF_TIME_LAND | PMF_TIME_TELEPORT)))
		{
			pm->s.pm_time = 0;
		}
	}

	PM_ClampAngles();

	if (pm->s.pm_type == PM_SPECTATOR)
	{
		PM_FlyMove(false);
		PM_SnapPosition();
		return;
	}

	if (pm->s.pm_type == PM_VEHICLE)
	{
		return;
	}

	if (pm->s.pm_type >= PM_DEAD)
	{
		pm->cmd.forwardmove = 0;
		pm->cmd.sidemove = 0;
		pm->cmd.upmove = 0;
	}

	if (pm->s.pm_type == PM_FREEZE)
	{
#if !defined(DEDICATED_ONLY)
		if (presentation && cl.attractloop) {
			PM_CalculateViewHeightForDemo();
			PM_CalculateWaterLevelForDemo();
			PM_UpdateUnderwaterSfx();
		}
#endif

		return; /* no movement at all */
	}

	/* set mins, maxs, and viewheight */
	PM_CheckDuck();

	if (pm->snapinitial)
	{
		PM_InitialSnapPosition();
	}

	/* set groundentity, watertype, and waterlevel */
	PM_CatagorizePosition();

	if (pm->groundentity || pm->waterlevel >= 2)
	{
		PM_ClearWallRun();
		pm->s.pm_flags &= ~PMF_CHUTE_OPEN;
	}

	if (pm->s.pm_type == PM_DEAD)
	{
		PM_DeadMove();
	}

	if (pm->s.pm_flags & PMF_ON_LADDER)
	{
		PM_LadderMove();
		PM_CatagorizePosition();
#if !defined(DEDICATED_ONLY)
		if (presentation)
			PM_UpdateUnderwaterSfx();
#endif
		PM_SnapPosition();
		return;
	}

	if (pm->s.pm_flags & PMF_COOP_DOWNED)
	{
		pm->cmd.upmove = 0;
	}
	else
	{
		PM_CheckSpecialMovement();
	}

	/* drop timing counter */
	if (pm->s.pm_time && (pm->s.pm_flags & PMF_TIMED))
	{
		int msec;

		msec = pm->cmd.msec >> 3;

		if (!msec)
		{
			msec = 1;
		}

		if (msec >= pm->s.pm_time)
		{
			pm->s.pm_flags &= ~(PMF_TIME_WATERJUMP | PMF_TIME_LAND | PMF_TIME_TELEPORT);
			pm->s.pm_time = 0;
		}
		else
		{
			pm->s.pm_time -= msec;
		}
	}

	if (pm->s.pm_flags & PMF_TIME_TELEPORT)
	{
		/* teleport pause stays exactly in place */
	}
	else if (pm->s.pm_flags & PMF_GRAPPLING)
	{
		/* Pull velocity was computed by PM_GrapplePull before the move.
		 * Keep normal hull collisions and skip friction and gravity. */
		pm->s.pm_flags &= ~(PMF_CHUTE_OPEN | PMF_WALL_RUN);
		if (pm->vehicle_latch && pm->cmd.upmove >= 10 && !(pm->s.pm_flags & PMF_JUMP_HELD))
		{
			pm->s.pm_flags &= ~PMF_GRAPPLING;
			pm->s.pm_flags |= PMF_JUMP_HELD;
			pm->groundentity = NULL;
			VectorClear(pml.velocity);
			PM_JumpImpulse();
		}
		else if (pm->vehicle_latch && pm->cmd.upmove < 10)
			pm->s.pm_flags &= ~PMF_JUMP_HELD;
		PM_StepSlideMove_();
		if (!pm->vehicle_latch && VectorLengthSquared(pml.velocity) < 40 * 40)
		{
			/* A ceiling or another solid blocked the pull. */
			pm->s.pm_flags &= ~PMF_GRAPPLING;
		}
	}
	else if (pm->s.pm_type == PM_NORMAL && pm->wings && pm->waterlevel < 2)
	{
		PM_ClearWallRun();
		PM_FlyMove(true);
	}
	else if (pm->s.pm_flags & PMF_TIME_WATERJUMP)
	{
		/* waterjump has no control, but falls */
		pml.velocity[2] -= pm->s.gravity * pml.frametime;

		if (pml.velocity[2] < 0)
		{
			/* cancel as soon as we are falling down again */
			pm->s.pm_flags &= ~(PMF_TIME_WATERJUMP | PMF_TIME_LAND | PMF_TIME_TELEPORT);
			pm->s.pm_time = 0;
		}

		PM_StepSlideMove();
	}
	else
	{
		PM_CheckJump();

		PM_Friction();

		if (pm->waterlevel >= 2)
		{
			PM_WaterMove();
		}
		else
		{
			vec3_t angles;

			VectorCopy(pm->viewangles, angles);

			if (angles[PITCH] > 180)
			{
				angles[PITCH] = angles[PITCH] - 360;
			}

			angles[PITCH] /= 3;

			AngleVectors(angles, pml.forward, pml.right, pml.up);

			PM_AirMove();
		}
	}

	/* set groundentity, watertype, and waterlevel for final spot */
	PM_CatagorizePosition();

#if !defined(DEDICATED_ONLY)
	if (presentation)
		PM_UpdateUnderwaterSfx();
#else
	(void)presentation;
#endif

	PM_SnapPosition();
}

void
Pmove(pmove_t *pmove)
{
	PM_Move(pmove, true);
}

void
PM_ServerPmove(pmove_t *pmove)
{
	PM_Move(pmove, false);
}
