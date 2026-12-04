/*
 * Copyright (C) 2026 Plastic Platoon contributors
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
 * =======================================================================
 *
 * Ladders: Use grabs one and lets go of it. The climbing itself is player
 * movement (PMF_ON_LADDER in src/common/pmove.c), so client prediction runs
 * it too.
 *
 * A ladder is a brush with the ladder content flag: either a solid brush (the
 * Quake II kind), grabbed when it is within reach in front of the player, or
 * a volume the player stands in. A volume is a ladder brush that also has the
 * mist content flag, which keeps the BSP compiler from making it solid; give
 * it a nodraw texture. The climber faces the solid surface in front of them
 * (the ladder model, which can be plain detail) and is pulled against it, or
 * to the volume's far side if nothing is in the way.
 *
 * =======================================================================
 */

#include "../header/local.h"

#define LADDER_SURFACE_SEARCH 48.0f /* how far a volume looks for the climbing surface */
#define LADDER_STEP 18.0f
#define LADDER_HOP_SPEED 150.0f
#define LADDER_HOP_UP 200.0f

static qboolean
Ladder_InVolume(const edict_t *ent)
{
	float heights[3] = {ent->mins[2] + 1, 0, ent->maxs[2] - 1};
	vec3_t point;

	for (int i = 0; i < 3; ++i)
	{
		VectorCopy(ent->s.origin, point);
		point[2] += heights[i];

		if (gi.pointcontents(point) & CONTENTS_LADDER)
		{
			return true;
		}
	}

	return false;
}

/* The yaw that faces the surface to climb: the nearest solid around where
 * the player looks, preferring what they look at. A solid ladder must be
 * flagged as one, be within grab reach and lie within 67.5 degrees of the
 * view. */
static qboolean
Ladder_FindSurface(edict_t *ent, qboolean volume, float view_yaw, float *facing)
{
	float best = 1e9f;
	float reach = volume ? LADDER_SURFACE_SEARCH : PM_LADDER_GRAB_REACH;
	int steps = volume ? 7 : 3;
	qboolean found = false;

	for (int i = -steps; i <= steps; ++i)
	{
		float yaw = (view_yaw + i * 22.5f) * (float)(M_PI / 180.0);
		vec3_t dir = {cosf(yaw), sinf(yaw), 0}, end, normal;
		trace_t trace;
		float score;

		VectorMA(ent->s.origin, reach, dir, end);
		trace = gi.trace(ent->s.origin, ent->mins, ent->maxs, end, ent, MASK_PLAYERSOLID);

		if (trace.startsolid || (trace.fraction >= 1) ||
			(fabsf(trace.plane.normal[2]) > 0.7f) ||
			(!volume && !(trace.contents & CONTENTS_LADDER)))
		{
			continue;
		}

		normal[0] = -trace.plane.normal[0];
		normal[1] = -trace.plane.normal[1];
		normal[2] = 0;

		if ((VectorNormalize(normal) < 0.1f) || (DotProduct(normal, dir) < 0.5f))
		{
			continue;
		}

		score = trace.fraction * reach + fabsf(i * 22.5f) * 0.5f;

		if (score < best)
		{
			best = score;
			*facing = vectoyaw(normal);
			found = true;
		}
	}

	return found;
}

/* Whether this player could grab a ladder now, and the yaw that faces it. */
static qboolean
Ladder_Find(edict_t *ent, float view_yaw, float *facing)
{
	gclient_t *client = ent->client;

	if (!client || !ent->inuse || ent->deadflag || (ent->health <= 0) ||
		(ent->movetype != MOVETYPE_WALK) || client->resp.spectator ||
		client->chase_target || level.intermissiontime ||
		(client->ps.pmove.pm_type != PM_NORMAL) ||
		(client->ps.pmove.pm_flags & (PMF_ON_LADDER | PMF_COOP_DOWNED)) ||
		Coop_IsIncapacitated(ent) || client->tank || client->jeep ||
		PP_HelicopterForPilot(ent))
	{
		return false;
	}

	/* Use boards vehicles and revives teammates before it grabs ladders. */
	if ((client->ps.stats[STAT_COOP_RESCUE] == COOP_RESCUE_IN_REACH) ||
		PP_HelicopterBoardingTarget(ent) || PP_GroundVehicleBoardingHint(ent))
	{
		return false;
	}

	if (Ladder_InVolume(ent))
	{
		if (!Ladder_FindSurface(ent, true, view_yaw, facing))
		{
			*facing = view_yaw;
		}

		return true;
	}

	return Ladder_FindSurface(ent, false, view_yaw, facing);
}

qboolean
PP_Ladder_CanGrab(edict_t *ent)
{
	float facing;

	return ent && ent->client &&
		Ladder_Find(ent, ent->client->v_angle[YAW], &facing);
}

static void
Ladder_Grab(edict_t *ent, float facing)
{
	pmove_state_t *pmove = &ent->client->ps.pmove;

	pmove->pm_flags &= ~(PMF_TIME_WATERJUMP | PMF_TIME_LAND | PMF_TIME_TELEPORT);
	/* a jump held while grabbing doesn't leap straight off */
	pmove->pm_flags |= PMF_ON_LADDER | PMF_JUMP_HELD;
	pmove->pm_time = PM_LadderYawToTime(facing);
	VectorClear(ent->velocity);
}

/* Use while climbing: step onto a floor where the player looks if one is
 * level with their feet, otherwise just let go. */
static void
Ladder_LetGo(edict_t *ent, float aim_yaw)
{
	pmove_state_t *pmove = &ent->client->ps.pmove;
	float yaw = aim_yaw * (float)(M_PI / 180.0);
	vec3_t dir = {cosf(yaw), sinf(yaw), 0}, up, ahead, down;
	trace_t trace;

	pmove->pm_flags &= ~PMF_ON_LADDER;
	pmove->pm_time = 0;
	VectorClear(ent->velocity);

	VectorCopy(ent->s.origin, up);
	up[2] += LADDER_STEP;
	trace = gi.trace(ent->s.origin, ent->mins, ent->maxs, up, ent, MASK_PLAYERSOLID);

	if (trace.allsolid)
	{
		return;
	}

	VectorCopy(trace.endpos, up);
	VectorMA(up, 32, dir, ahead);
	trace = gi.trace(up, ent->mins, ent->maxs, ahead, ent, MASK_PLAYERSOLID);

	if (trace.allsolid || (trace.fraction < 0.5f))
	{
		return;
	}

	VectorCopy(trace.endpos, ahead);
	VectorCopy(ahead, down);
	down[2] -= LADDER_STEP * 2 + 8;
	trace = gi.trace(ahead, ent->mins, ent->maxs, down, ent, MASK_PLAYERSOLID);

	if ((trace.fraction == 1) || trace.allsolid || (trace.plane.normal[2] < 0.7f))
	{
		return;
	}

	VectorScale(dir, LADDER_HOP_SPEED, ent->velocity);
	ent->velocity[2] = LADDER_HOP_UP;
}

/* Handles a new press of Use. Returns true when a ladder took it. */
qboolean
PP_Ladder_Use(edict_t *ent, const usercmd_t *ucmd)
{
	gclient_t *client = ent->client;
	float aim_yaw, facing;

	if (!client || !(ucmd->buttons & BUTTON_USE) || (client->buttons & BUTTON_USE))
	{
		return false;
	}

	aim_yaw = SHORT2ANGLE((short)(ucmd->angles[YAW] + client->ps.pmove.delta_angles[YAW]));

	if (client->ps.pmove.pm_flags & PMF_ON_LADDER)
	{
		Ladder_LetGo(ent, aim_yaw);
		return true;
	}

	if (!Ladder_Find(ent, aim_yaw, &facing))
	{
		return false;
	}

	Ladder_Grab(ent, facing);
	return true;
}
