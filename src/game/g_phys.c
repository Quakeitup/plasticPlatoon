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
 * Quake IIs legendary physic engine.
 *
 * =======================================================================
 */


#include "header/local.h"

#define STOP_EPSILON 0.1
#define MAX_CLIP_PLANES 5
#define STOPSPEED 100
#define FRICTION 6
#define WATERFRICTION 1

/*
 * pushmove objects do not obey gravity, and do not interact
 * with each other or trigger fields, but block normal movement
 * and push normal objects when they move.
 *
 * onground is set for toss objects when they come to a complete
 * rest. It is set for steping or walking objects.
 *
 * doors, plats, etc are SOLID_BSP, and MOVETYPE_PUSH
 * bonus items are SOLID_TRIGGER touch, and MOVETYPE_TOSS
 * corpses are SOLID_NOT and MOVETYPE_TOSS
 * crates are SOLID_BBOX and MOVETYPE_TOSS
 * walking monsters are SOLID_SLIDEBOX and MOVETYPE_STEP
 * flying/floating monsters are SOLID_SLIDEBOX and MOVETYPE_FLY
 *
 * solid_edge items only clip against bsp models.
 */

static edict_t *
SV_TestEntityPosition(edict_t *ent)
{
	trace_t trace;
	int mask;

	if (!ent)
	{
		return NULL;
	}

	/* dead bodies are supposed to not be solid so lets
	   ensure they only collide with BSP during pushmoves
	*/
	if (ent->clipmask && !(ent->svflags & SVF_DEADMONSTER))
	{
		mask = ent->clipmask;
	}
	else
	{
		mask = MASK_SOLID;
	}

	trace = gi.trace(ent->s.origin, ent->mins, ent->maxs,
			ent->s.origin, ent, mask);

	if (trace.startsolid)
	{
		return trace.ent ? trace.ent : g_edicts;
	}

	return NULL;
}

static void
SV_CheckVelocity(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	if (VectorLength(ent->velocity) > sv_maxvelocity->value)
	{
		VectorNormalize(ent->velocity);
		VectorScale(ent->velocity, sv_maxvelocity->value, ent->velocity);
	}
}

/*
 * Runs thinking code for
 * this frame if necessary
 */
static qboolean
SV_RunThink(edict_t *ent)
{
	float thinktime;

	if (!ent)
	{
		return false;
	}

	thinktime = ent->nextthink;

	if (thinktime <= 0)
	{
		return true;
	}

	if (thinktime > level.time + 0.001)
	{
		return true;
	}

	ent->nextthink = 0;

	if (!ent->think)
	{
		gi.error("NULL ent->think");
		return false;
	}

	ent->think(ent);

	return false;
}

/*
 * Two entities have touched, so
 * run their touch functions
 */
static void
SV_Impact(edict_t *e1, trace_t *trace)
{
	edict_t *e2;

	if (!e1 || !trace)
	{
		return;
	}

	e2 = trace->ent;

	if (e1->touch && (e1->solid != SOLID_NOT))
	{
		e1->touch(e1, e2, &trace->plane, trace->surface);
	}

	if (e2->touch && (e2->solid != SOLID_NOT))
	{
		e2->touch(e2, e1, NULL, NULL);
	}
}

/*
 * Slide off of the impacting object
 * returns the blocked flags (1 = floor,
 * 2 = step / wall)
 */
static int
ClipVelocity(vec3_t in, vec3_t normal, vec3_t out, float overbounce)
{
	float backoff;
	float change;
	int i, blocked;

	blocked = 0;

	if (normal[2] > 0)
	{
		blocked |= 1; /* floor */
	}

	if (!normal[2])
	{
		blocked |= 2; /* step */
	}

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

	return blocked;
}

static qboolean
SV_IsCrushingVehicle(const edict_t *ent)
{
	return ent->think == PP_Tank_Think || ent->think == PP_HelicopterThink;
}

static void
SV_RailCrush(edict_t *car, edict_t *actor, qboolean forced)
{
	if (!actor->takedamage || !actor->die)
		return;

	T_Damage(actor, car, car, vec3_origin, actor->s.origin, vec3_origin,
			forced ? Q_max(100000, actor->health) : car->dmg, 0,
			forced ? DAMAGE_NO_ARMOR | DAMAGE_NO_PROTECTION : 0, MOD_CRUSH);
}

static qboolean
SV_RunOver(edict_t *vehicle, edict_t *actor)
{
	edict_t *driver = vehicle->activator;
	if (actor == driver || (!actor->client && !(actor->svflags & SVF_MONSTER)) ||
		!actor->takedamage || !actor->die || actor->health <= 0)
		return false;

	/* Easy mode halves player damage. Credit the driver while occupied. */
	T_Damage(actor, vehicle, driver && driver->inuse ? driver : vehicle,
			vec3_origin, actor->s.origin, vec3_origin, 2 * (actor->health + 1), 0,
			DAMAGE_NO_ARMOR | DAMAGE_NO_PROTECTION, MOD_RUN_OVER);
	return !actor->inuse || actor->solid == SOLID_NOT || (actor->svflags & SVF_DEADMONSTER);
}

/*
 * The basic solid body movement clip
 * that slides along multiple planes
 * Returns the clipflags if the velocity
 * was modified (hit something solid)
 *
 * 1 = floor
 * 2 = wall / step
 * 4 = dead stop
 */
int
SV_FlyMove(edict_t *ent, float time, int mask)
{
	edict_t *hit;
	int bumpcount, numbumps;
	vec3_t dir;
	float d;
	int numplanes;
	vec3_t planes[MAX_CLIP_PLANES];
	vec3_t primal_velocity, original_velocity, new_velocity;
	int i, j;
	trace_t trace;
	vec3_t end;
	float time_left;
	int blocked;

	if (!ent)
	{
		return 0;
	}

	numbumps = 4;

	blocked = 0;
	VectorCopy(ent->velocity, original_velocity);
	VectorCopy(ent->velocity, primal_velocity);
	numplanes = 0;

	time_left = time;

	ent->groundentity = NULL;

	for (bumpcount = 0; bumpcount < numbumps; bumpcount++)
	{
		for (i = 0; i < 3; i++)
		{
			end[i] = ent->s.origin[i] + time_left * ent->velocity[i];
		}

		trace = gi.trace(ent->s.origin, ent->mins, ent->maxs, end, ent, mask);

		if (trace.allsolid)
		{
			/* entity is trapped in another solid */
			VectorCopy(vec3_origin, ent->velocity);
			return 3;
		}

		if (trace.fraction > 0)
		{
			/* actually covered some distance */
			VectorCopy(trace.endpos, ent->s.origin);
			VectorCopy(ent->velocity, original_velocity);
			numplanes = 0;
		}

		if (trace.fraction == 1)
		{
			break; /* moved the entire distance */
		}

		hit = trace.ent;

		/* Only the moving hull can run someone over. Boarding, ground
		 * probes and actors walking into a parked vehicle are harmless. */
		if (SV_IsCrushingVehicle(ent) && DotProduct(ent->velocity, trace.plane.normal) < 0)
		{
			if (G_IsRailcar(hit))
			{
				SV_RailCrush(hit, ent, true);
				return blocked;
			}
			qboolean cleared = SV_RunOver(ent, hit);
			if (!ent->inuse || ent->deadflag)
				return blocked;
			if (cleared)
			{
				/* Sweep the remaining distance without clipping speed. */
				time_left -= time_left * trace.fraction;
				continue;
			}
		}

		if (trace.plane.normal[2] > 0.7)
		{
			blocked |= 1; /* floor */

			if (hit->solid == SOLID_BSP)
			{
				ent->groundentity = hit;
				ent->groundentity_linkcount = hit->linkcount;
			}
		}

		if (!trace.plane.normal[2])
		{
			blocked |= 2; /* step */
		}

		/* run the impact function */
		SV_Impact(ent, &trace);

		if (!ent->inuse)
		{
			break; /* removed by the impact function */
		}

		time_left -= time_left * trace.fraction;

		/* cliped to another plane */
		if (numplanes >= MAX_CLIP_PLANES)
		{
			/* this shouldn't really happen */
			VectorCopy(vec3_origin, ent->velocity);
			return 3;
		}

		VectorCopy(trace.plane.normal, planes[numplanes]);
		numplanes++;

		/* modify original_velocity so it
		   parallels all of the clip planes */
		for (i = 0; i < numplanes; i++)
		{
			ClipVelocity(original_velocity, planes[i], new_velocity, 1);

			for (j = 0; j < numplanes; j++)
			{
				if ((j != i) && !VectorCompare(planes[i], planes[j]))
				{
					if (DotProduct(new_velocity, planes[j]) < 0)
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
			VectorCopy(new_velocity, ent->velocity);
		}
		else
		{
			/* go along the crease */
			if (numplanes != 2)
			{
				VectorCopy(vec3_origin, ent->velocity);
				return 7;
			}

			CrossProduct(planes[0], planes[1], dir);
			d = DotProduct(dir, ent->velocity);
			VectorScale(dir, d, ent->velocity);
		}

		/* if original velocity is against the original
		   velocity, stop dead to avoid tiny occilations
		   in sloping corners */
		if (DotProduct(ent->velocity, primal_velocity) <= 0)
		{
			VectorCopy(vec3_origin, ent->velocity);
			return blocked;
		}
	}

	return blocked;
}

/* Ground vehicles sweep the full hull. A single supporting contact is
 * sufficient, so the nose can overhang an edge before the vehicle falls. */
static qboolean
SV_VehicleSettle(edict_t *vehicle, vec3_t start, float depth)
{
	vec3_t below;

	VectorCopy(start, below);
	below[2] -= depth;
	trace_t tr = gi.trace(start, vehicle->mins, vehicle->maxs, below, vehicle, MASK_PLAYERSOLID);
	if (tr.startsolid || tr.allsolid || tr.fraction == 1 || !tr.ent || tr.ent->solid != SOLID_BSP ||
		tr.plane.normal[2] < 0.7f)
	{
		return false;
	}
	VectorCopy(tr.endpos, vehicle->s.origin);
	vehicle->groundentity = tr.ent;
	vehicle->groundentity_linkcount = tr.ent->linkcount;
	vehicle->velocity[2] = 0;
	return true;
}

static qboolean
SV_VehicleStepUp(edict_t *vehicle, const vec3_t end, float step)
{
	vec3_t above, across;

	VectorCopy(vehicle->s.origin, above);
	above[2] += step;
	trace_t tr = gi.trace(vehicle->s.origin, vehicle->mins, vehicle->maxs, above, vehicle, MASK_PLAYERSOLID);
	if (tr.startsolid || tr.allsolid || tr.fraction <= 0)
	{
		return false;
	}
	/* A low ceiling can still leave enough clearance for a small curb. */
	above[2] = tr.endpos[2];
	VectorCopy(end, across);
	across[2] = above[2];
	tr = gi.trace(above, vehicle->mins, vehicle->maxs, across, vehicle, MASK_PLAYERSOLID);
	return !tr.startsolid && !tr.allsolid && tr.fraction == 1 &&
		SV_VehicleSettle(vehicle, across, above[2] - vehicle->s.origin[2] + step);
}

void
SV_VehicleRefreshGround(edict_t *vehicle)
{
	if (vehicle->groundentity && vehicle->groundentity->inuse &&
		vehicle->groundentity->linkcount == vehicle->groundentity_linkcount)
	{
		return;
	}
	vehicle->groundentity = NULL;
	if (vehicle->velocity[2] <= 0 && SV_VehicleSettle(vehicle, vehicle->s.origin, 2))
	{
		gi.linkentity(vehicle);
	}
}

void
SV_VehicleMove(edict_t *vehicle, float seconds, float step)
{
	if (!vehicle->groundentity)
	{
		vehicle->velocity[2] -= vehicle->gravity * sv_gravity->value * seconds;
		SV_FlyMove(vehicle, seconds, MASK_PLAYERSOLID);
	}
	else
	{
		vec3_t end;

		if (!vehicle->velocity[0] && !vehicle->velocity[1])
		{
			return;
		}
		vehicle->velocity[2] = 0;
		VectorMA(vehicle->s.origin, seconds, vehicle->velocity, end);
		trace_t tr = gi.trace(vehicle->s.origin, vehicle->mins, vehicle->maxs, end, vehicle, MASK_PLAYERSOLID);
		if (!tr.startsolid && !tr.allsolid && tr.fraction == 1)
		{
			VectorCopy(tr.endpos, vehicle->s.origin);
		}
		else if (!tr.startsolid && !tr.allsolid && tr.plane.normal[2] < 0.7f &&
			tr.ent && tr.ent->solid == SOLID_BSP &&
			!(SV_IsCrushingVehicle(vehicle) && G_IsRailcar(tr.ent)) &&
			SV_VehicleStepUp(vehicle, end, step))
		{
			/* StepUp already found a supporting floor. */
			gi.linkentity(vehicle);
			return;
		}
		else
		{
			SV_FlyMove(vehicle, seconds, MASK_PLAYERSOLID);
		}
		if (vehicle->inuse && !SV_VehicleSettle(vehicle, vehicle->s.origin, step))
		{
			vehicle->groundentity = NULL;
		}
	}
	if (vehicle->inuse)
	{
		gi.linkentity(vehicle);
	}
}

void
SV_AddGravity(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	ent->velocity[2] -= ent->gravity * sv_gravity->value * g_frametime;
}

/*
 * Returns the actual bounding box of a bmodel.
 * This is a big improvement over what q2 normally
 * does with rotating bmodels - q2 sets absmin,
 * absmax to a cube that will completely contain
 * the bmodel at *any* rotation on *any* axis, whether
 * the bmodel can actually rotate to that angle or not.
 * This leads to a lot of false block tests in SV_Push
 * if another bmodel is in the vicinity.
 */
static void
RealBoundingBox(edict_t *ent, vec3_t mins, vec3_t maxs)
{
	vec3_t forward, left, up, f1, l1, u1;
	vec3_t p[8];
	int i, j, k, j2, k4;

	if (!ent)
	{
		return;
	}

	for (k = 0; k < 2; k++)
	{
		k4 = k * 4;

		if (k)
		{
			p[k4][2] = ent->maxs[2];
		}
		else
		{
			p[k4][2] = ent->mins[2];
		}

		p[k4 + 1][2] = p[k4][2];
		p[k4 + 2][2] = p[k4][2];
		p[k4 + 3][2] = p[k4][2];

		for (j = 0; j < 2; j++)
		{
			j2 = j * 2;

			if (j)
			{
				p[j2 + k4][1] = ent->maxs[1];
			}
			else
			{
				p[j2 + k4][1] = ent->mins[1];
			}

			p[j2 + k4 + 1][1] = p[j2 + k4][1];

			for (i = 0; i < 2; i++)
			{
				if (i)
				{
					p[i + j2 + k4][0] = ent->maxs[0];
				}
				else
				{
					p[i + j2 + k4][0] = ent->mins[0];
				}
			}
		}
	}

	AngleVectors(ent->s.angles, forward, left, up);

	for (i = 0; i < 8; i++)
	{
		VectorScale(forward, p[i][0], f1);
		VectorScale(left, -p[i][1], l1);
		VectorScale(up, p[i][2], u1);
		VectorAdd(ent->s.origin, f1, p[i]);
		VectorAdd(p[i], l1, p[i]);
		VectorAdd(p[i], u1, p[i]);
	}

	VectorCopy(p[0], mins);
	VectorCopy(p[0], maxs);

	for (i = 1; i < 8; i++)
	{
		if (mins[0] > p[i][0])
		{
			mins[0] = p[i][0];
		}

		if (mins[1] > p[i][1])
		{
			mins[1] = p[i][1];
		}

		if (mins[2] > p[i][2])
		{
			mins[2] = p[i][2];
		}

		if (maxs[0] < p[i][0])
		{
			maxs[0] = p[i][0];
		}

		if (maxs[1] < p[i][1])
		{
			maxs[1] = p[i][1];
		}

		if (maxs[2] < p[i][2])
		{
			maxs[2] = p[i][2];
		}
	}
}

/* ================================================================== */

/* PUSHMOVE */

/*
 * Does not change the entities velocity at all
 */
static trace_t
SV_PushEntity(edict_t *ent, vec3_t push)
{
	trace_t trace;
	vec3_t start;
	vec3_t end;
	int mask;

	VectorCopy(ent->s.origin, start);
	VectorAdd(start, push, end);

retry:

	if (ent->clipmask)
	{
		mask = ent->clipmask;
	}
	else
	{
		mask = MASK_SOLID;
	}

	trace = gi.trace(start, ent->mins, ent->maxs, end, ent, mask);

	/* startsolid treats different-content volumes
	   as continuous, like the bbox of a monster/player
	   and the floor of an elevator. So do another trace
	   that only collides with BSP so that we make a best
	   effort to keep these entities inside non-solid space
	*/
	if (trace.startsolid && (mask & ~MASK_SOLID))
	{
		trace = gi.trace (start, ent->mins, ent->maxs, end, ent, MASK_SOLID);
	}

	VectorCopy(trace.endpos, ent->s.origin);
	gi.linkentity(ent);

	/* Push slightly away from non-horizontal surfaces to avoid black
	 * lighting. A gib can come to rest on a slope this frame, so keep
	 * the actual point of contact on those landings. */
	if (trace.plane.type != 2 &&
			!((ent->s.effects & EF_GIB) && trace.plane.normal[2] > 0.7f))
	{
		/* Limit the fix to gibs, debris and dead monsters.
		   Everything else may break existing maps. Items
		   may slide to unreachable locations, monsters may
		   get stuck, etc. */
		if (((strncmp(ent->classname, "monster_", 8) == 0) && ent->health < 1) ||
				(strcmp(ent->classname, "debris") == 0) || (ent->s.effects & EF_GIB))
		{
			VectorAdd(ent->s.origin, trace.plane.normal, ent->s.origin);
		}
	}

	if (trace.fraction != 1.0)
	{
		SV_Impact(ent, &trace);

		/* if the pushed entity went away
		   and the pusher is still there */
		if (!trace.ent->inuse && ent->inuse)
		{
			/* move the pusher back and try again */
			VectorCopy(start, ent->s.origin);
			gi.linkentity(ent);
			goto retry;
		}
	}

	if (ent->inuse)
	{
		G_TouchTriggers(ent);
	}

	return trace;
}

typedef struct
{
	edict_t *ent;
	edict_t *groundentity;
	vec3_t origin;
	vec3_t angles;
} pushed_t;

static pushed_t pushed[MAX_EDICTS], *pushed_p;

/* The pushed position preserves the actor's original car-local coordinates.
 * Sweeping back to the unpushed position against the moved brush gives us
 * the actual face that crossed the actor, including on a bend. */
static qboolean
SV_RailNoseHit(edict_t *car, edict_t *actor, vec3_t destination)
{
	vec3_t forward, offset;
	trace_t hit;

	if (G_IsRailcar(actor->groundentity))
		return false;

	/* TrenchBroom can reorder entities. The furthest +X starting pivot
	 * leads the train regardless of which car is the team master. */
	for (edict_t *part = car->teammaster ? car->teammaster : car; part; part = part->teamchain)
		if (part->moveinfo.start_origin[0] > car->moveinfo.start_origin[0])
			return false;

	AngleVectors(car->s.angles, forward, NULL, NULL);
	hit = gi.trace(destination, actor->mins, actor->maxs, actor->s.origin, actor, MASK_SOLID);
	if (hit.ent != car || hit.startsolid || DotProduct(hit.plane.normal, forward) < 0.9f)
		return false;

	/* Only the last 16 units contain the bumper and boiler face. The
	 * stack, cab and side details also have forward-facing planes. */
	VectorSubtract(hit.endpos, car->s.origin, offset);
	return DotProduct(offset, forward) + actor->mins[0] >= car->maxs[0] - 16;
}

/*
 * Objects need to be moved back on a failed push,
 * otherwise riders would continue to slide.
 */
static qboolean
SV_Push(edict_t *pusher, vec3_t move, vec3_t amove, qboolean rail, edict_t **obstacle)
{
	int i, e;
	edict_t *check, *block;
	pushed_t *p;
	vec3_t org, org2, move2, destination, forward, right, up;
	vec3_t realmins, realmaxs;

	if (!pusher)
	{
		return false;
	}

	/* clamp the move to 1/8 units, so the position will
	   be accurate for client side prediction */
	for (i = 0; i < 3; i++)
	{
		float temp;
		temp = move[i] * 8.0;

		if (temp > 0.0)
		{
			temp += 0.5;
		}
		else
		{
			temp -= 0.5;
		}

		move[i] = 0.125 * (int)temp;
	}

	/* we need this for pushing things later */
	VectorSubtract(vec3_origin, amove, org);
	AngleVectors(org, forward, right, up);

	/* save the pusher's original position */
	pushed_p->ent = pusher;
	pushed_p->groundentity = pusher->groundentity;
	VectorCopy(pusher->s.origin, pushed_p->origin);
	VectorCopy(pusher->s.angles, pushed_p->angles);
	pushed_p++;

	/* move the pusher to it's final position */
	VectorAdd(pusher->s.origin, move, pusher->s.origin);
	VectorAdd(pusher->s.angles, amove, pusher->s.angles);
	gi.linkentity(pusher);

	/* Create a real bounding box for
	   rotating brush models. */
	RealBoundingBox(pusher, realmins, realmaxs);

	/* see if any solid entities
	   are inside the final position */
	check = g_edicts + 1;

	for (e = 1; e < globals.num_edicts; e++, check++)
	{
		if (!check->inuse)
		{
			continue;
		}

		qboolean rail_actor = rail && !(check->s.effects & EF_GIB) &&
			(check->client || (check->svflags & (SVF_MONSTER | SVF_DEADMONSTER)));
		qboolean rail_vehicle = rail && SV_IsCrushingVehicle(check);
		qboolean corpse = rail_actor && (check->health <= 0 || (check->svflags & SVF_DEADMONSTER));

		if ((check->movetype == MOVETYPE_PUSH) ||
			(check->movetype == MOVETYPE_STOP) ||
			(check->movetype == MOVETYPE_NONE && !corpse && !rail_vehicle && check->think != PP_Jeep_Think) ||
			(check->movetype == MOVETYPE_NOCLIP))
		{
			continue;
		}

		if (!check->area.prev)
		{
			continue; /* not linked in anywhere */
		}

		/* if the entity is standing on the pusher,
		   it will definitely be moved */
		if (check->groundentity != pusher)
		{
			/* Loose objects and existing gibs pass through the cars. */
			if (rail && !rail_actor && !rail_vehicle)
				continue;

			/* see if the ent needs to be tested */
			if ((check->absmin[0] >= realmaxs[0]) ||
				(check->absmin[1] >= realmaxs[1]) ||
				(check->absmin[2] >= realmaxs[2]) ||
				(check->absmax[0] <= realmins[0]) ||
				(check->absmax[1] <= realmins[1]) ||
				(check->absmax[2] <= realmins[2]))
			{
				continue;
			}

			/* see if the ent's bbox is inside
			   the pusher's final position */
			block = SV_TestEntityPosition(check);
			if (!block || (rail && block != pusher))
			{
				continue;
			}
		}

		/* Any car destroys a vehicle on contact, even an empty one. */
		if (rail_vehicle || (corpse && check->groundentity != pusher))
		{
			check->groundentity = NULL;
			SV_RailCrush(pusher, check, true);
			continue;
		}

		if ((pusher->movetype == MOVETYPE_PUSH) ||
			(check->groundentity == pusher))
		{
			/* move this entity */
			pushed_p->ent = check;
			pushed_p->groundentity = check->groundentity;
			VectorCopy(check->s.origin, pushed_p->origin);
			VectorCopy(check->s.angles, pushed_p->angles);
			pushed_p++;

			/* A landing command already moved through this tick in world
			 * space. Let the car catch up underneath, provided the deck
			 * still supports the player and no rail swept into them. */
			if (rail && check->groundentity == pusher && check->client &&
				check->client->rail_landing_frame == g_physframe)
			{
				vec3_t below;
				VectorCopy(check->s.origin, below);
				below[2] -= 0.25f;
				trace_t tr = gi.trace(check->s.origin, check->mins, check->maxs,
						below, check, MASK_PLAYERSOLID);
				if (!tr.startsolid && tr.ent == pusher && tr.plane.normal[2] >= 0.7f)
					continue;
			}

			/* try moving the contacted entity */
			VectorAdd(check->s.origin, move, destination);

			/* figure movement due to the pusher's amove */
			VectorSubtract(destination, pusher->s.origin, org);
			org2[0] = DotProduct(org, forward);
			org2[1] = -DotProduct(org, right);
			org2[2] = DotProduct(org, up);
			VectorSubtract(org2, org, move2);
			VectorAdd(destination, move2, destination);

			if (rail_actor && SV_RailNoseHit(pusher, check, destination))
			{
				SV_RailCrush(pusher, check, false);
				if (!check->inuse || check->health <= 0)
				{
					pushed_p--;
					continue;
				}
			}
			VectorCopy(destination, check->s.origin);

			/* may have pushed them off an edge */
			if (check->groundentity != pusher)
			{
				check->groundentity = NULL;
			}

			block = SV_TestEntityPosition(check);

			if (!block)
			{
				/* pushed ok */
				gi.linkentity(check);

				/* impact? */
				continue;
			}

			/* if it is ok to leave in the old position, do it
			   this is only relevent for riding entities, not
			   pushed */
			VectorCopy(pushed_p[-1].origin, check->s.origin);
			block = SV_TestEntityPosition(check);

			if (!block)
			{
				pushed_p--;
				continue;
			}
		}

		if (rail)
		{
			/* The car is committed to its route. Crush an actor that can
			 * neither move with it nor stay at their original position. */
			pushed_p--;
			check->groundentity = NULL;
			if (rail_actor)
				SV_RailCrush(pusher, check, true);
			continue;
		}
		*obstacle = check;

		/* move back any entities we already moved
		   go backwards, so if the same entity was pushed
		   twice, it goes back to the original position */
		for (p = pushed_p - 1; p >= pushed; p--)
		{
			VectorCopy(p->origin, p->ent->s.origin);
			VectorCopy(p->angles, p->ent->s.angles);
			p->ent->groundentity = p->groundentity;

			gi.linkentity(p->ent);
		}

		return false;
	}

	/* A rider cannot collect something from a car that hasn't moved yet. */
	if (rail)
		return true;

	/* see if anything we moved has touched a trigger */
	for (p = pushed_p - 1; p >= pushed; p--)
	{
		G_TouchTriggers(p->ent);
	}

	return true;
}

/*
 * Bmodel objects don't interact with each
 * other, but push all box objects
 */
static void
SV_Physics_Pusher(edict_t *ent)
{
	vec3_t move, amove;
	edict_t *part, *mv;
	edict_t *obstacle = NULL;
	qboolean rail;
	float remaining = 0;

	if (!ent)
	{
		return;
	}

	/* if not a team captain, so movement
	   will be handled elsewhere */
	if (ent->flags & FL_TEAMSLAVE)
	{
		return;
	}

	/* make sure all team slaves can move before commiting
	   any moves or calling any think functions if the move
	   is blocked, all moved objects will be backed out */
	rail = G_IsRailcar(ent);
	if (rail)
	{
		if (level.time < ent->timestamp)
			return;
		remaining = G_PlanRailcars(ent);
	}
	pushed_p = pushed;

	for (part = ent; part; part = part->teamchain)
	{
		if (part->velocity[0] || part->velocity[1] || part->velocity[2] ||
			part->avelocity[0] || part->avelocity[1] || part->avelocity[2])
		{
			/* object is moving */
			VectorScale(part->velocity, g_frametime, move);
			VectorScale(part->avelocity, g_frametime, amove);

			if (!SV_Push(part, move, amove, rail, &obstacle))
			{
				break; /* move was blocked */
			}
		}
	}

	if (pushed_p > &pushed[MAX_EDICTS - 1])
	{
		gi.error("pushed_p > &pushed[MAX_EDICTS - 1], memory corrupted");
		return;
	}

	if (rail)
	{
		/* Relinking the cars changes the riders' ground link counts. */
		for (pushed_t *p = pushed; p < pushed_p; ++p)
		{
			edict_t *rider = p->ent;
			if (G_IsRailcar(rider->groundentity))
				rider->groundentity_linkcount = rider->groundentity->linkcount;
		}
		/* Riders launch along the tangent, with constant angular speed
		 * in each bend. */
		for (mv = ent; mv; mv = mv->teamchain)
		{
			float yaw = fmodf(mv->s.angles[YAW], 360.0f);
			float turn = fmodf(yaw, 90.0f) ? ent->speed / ent->moveinfo.distance : 0;
			mv->s.angles[YAW] = yaw;
			mv->s.skinnum = PP_RailMotion(ent->speed, turn);
		}
		ent->moveinfo.remaining_distance = remaining;
		G_MoveRailCargo(ent);
		for (pushed_t *p = pushed; p < pushed_p; ++p)
			if (p->ent->inuse && !G_IsRailcar(p->ent))
				G_TouchTriggers(p->ent);
	}

	if (part)
	{
		/* the move failed, bump all nextthink
		   times and back out moves */
		for (mv = ent; mv; mv = mv->teamchain)
		{
			if (mv->nextthink > 0)
			{
				mv->nextthink += g_frametime;
			}
		}

		/* if the pusher has a "blocked" function, call it
		   otherwise, just stay in place until the obstacle
		   is gone. It deals crush damage and may reverse the
		   mover, so it runs on the 100 ms steps: a faster
		   server must not crush more often. */
		if (obstacle && part->blocked && g_step_frame)
		{
			part->blocked(part, obstacle);
		}
	}
	else
	{
		/* the move succeeded, so call all think functions */
		for (part = ent; part; part = part->teamchain)
		{
			SV_RunThink(part);
		}
	}
}

/* ================================================================== */

/*
 * Non moving objects can only think
 */
static void
SV_Physics_None(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	/* regular thinking */
	SV_RunThink(ent);
}

/*
 * A moving object that doesn't obey physics
 */
static void
SV_Physics_Noclip(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	/* regular thinking */
	if (!SV_RunThink(ent))
	{
		return;
	}

	VectorMA(ent->s.angles, g_frametime, ent->avelocity, ent->s.angles);
	VectorMA(ent->s.origin, g_frametime, ent->velocity, ent->s.origin);

	gi.linkentity(ent);
}

/* ================================================================== */

/* TOSS / BOUNCE */

/*
 * Toss, bounce, and fly movement.
 * When onground, do nothing.
 */
static void
SV_Physics_Toss(edict_t *ent)
{
	trace_t trace;
	vec3_t move;
	float backoff;
	edict_t *slave;
	qboolean wasinwater;
	qboolean isinwater;
	vec3_t old_origin;

	if (!ent)
	{
		return;
	}

	/* regular thinking */
	SV_RunThink(ent);

	/* entities are very often freed during thinking */
	if (!ent->inuse)
	{
		return;
	}

	/* if not a team captain, so movement
	   will be handled elsewhere */
	if (ent->flags & FL_TEAMSLAVE)
	{
		return;
	}

	if (ent->velocity[2] > 0)
	{
		ent->groundentity = NULL;
	}

	/* check for the groundentity going away */
	if (ent->groundentity)
	{
		if (!ent->groundentity->inuse)
		{
			ent->groundentity = NULL;
		}
	}

	/* if onground, return without moving */
	if (ent->groundentity)
	{
		return;
	}

	VectorCopy(ent->s.origin, old_origin);

	SV_CheckVelocity(ent);

	/* add gravity */
	if ((ent->movetype != MOVETYPE_FLY) &&
		(ent->movetype != MOVETYPE_FLYMISSILE))
	{
		SV_AddGravity(ent);
	}

	/* move angles */
	VectorMA(ent->s.angles, g_frametime, ent->avelocity, ent->s.angles);

	/* move origin */
	VectorScale(ent->velocity, g_frametime, move);

	/* Gravity is applied once a frame, so the arc depends on the frame
	   length: 10 Hz drops g*t*(t+0.1)/2 by time t. Shorter frames add the
	   difference, so a grenade lands where it did at 10 Hz (bots aim for that
	   arc) and passes the same points every 100 ms. */
	if ((ent->movetype != MOVETYPE_FLY) &&
		(ent->movetype != MOVETYPE_FLYMISSILE) && (g_frametime < FRAMETIME))
	{
		move[2] -= ent->gravity * sv_gravity->value * g_frametime *
			(FRAMETIME - g_frametime) * 0.5f;
	}
	trace = SV_PushEntity(ent, move);

	if (!ent->inuse)
	{
		return;
	}

	if (trace.fraction < 1)
	{
		if (ent->movetype == MOVETYPE_BOUNCE)
		{
			backoff = 1.5;
		}
		else
		{
			backoff = 1;
		}

		ClipVelocity(ent->velocity, trace.plane.normal, ent->velocity, backoff);

		/* stop if on ground */
		if (trace.plane.normal[2] > 0.7)
		{
			if ((ent->velocity[2] < 60) || (ent->movetype != MOVETYPE_BOUNCE))
			{
				ent->groundentity = trace.ent;
				ent->groundentity_linkcount = trace.ent->linkcount;
				VectorCopy(vec3_origin, ent->velocity);
				VectorCopy(vec3_origin, ent->avelocity);
			}
		}
	}

	/* check for water transition */
	wasinwater = (ent->watertype & MASK_WATER);
	ent->watertype = gi.pointcontents(ent->s.origin);
	isinwater = ent->watertype & MASK_WATER;

	if (isinwater)
	{
		ent->waterlevel = 1;
	}
	else
	{
		ent->waterlevel = 0;
	}

	if (!wasinwater && isinwater)
	{
		/* don't play splash sound for entities already in water on level start */
		if (level.framenum > 3)
		{
			gi.positioned_sound(old_origin, g_edicts, CHAN_AUTO,
					gi.soundindex("misc/h2ohit1.wav"), 1, 1, 0);
		}
	}
	else if (wasinwater && !isinwater)
	{
		gi.positioned_sound(ent->s.origin, g_edicts, CHAN_AUTO,
				gi.soundindex("misc/h2ohit1.wav"), 1, 1, 0);
	}

	/* move teamslaves */
	for (slave = ent->teamchain; slave; slave = slave->teamchain)
	{
		VectorCopy(ent->s.origin, slave->s.origin);
		gi.linkentity(slave);
	}
}

/* ================================================================== */

/* STEPPING MOVEMENT */

/*
 * Monsters freefall when they don't have a ground
 * entity, otherwise all movement is done with
 * discrete steps.
 *
 * This is also used for objects that have become
 * still on the ground, but  will fall if the floor
 * is pulled out from under them.
 */
static void
SV_AddRotationalFriction(edict_t *ent)
{
	int n;
	float adjustment;

	if (!ent)
	{
		return;
	}

	VectorMA(ent->s.angles, g_frametime, ent->avelocity, ent->s.angles);
	adjustment = g_frametime * STOPSPEED * FRICTION;

	for (n = 0; n < 3; n++)
	{
		if (ent->avelocity[n] > 0)
		{
			ent->avelocity[n] -= adjustment;

			if (ent->avelocity[n] < 0)
			{
				ent->avelocity[n] = 0;
			}
		}
		else
		{
			ent->avelocity[n] += adjustment;

			if (ent->avelocity[n] > 0)
			{
				ent->avelocity[n] = 0;
			}
		}
	}
}

static void
SV_Physics_Step(edict_t *ent)
{
	qboolean wasonground;
	qboolean hitsound = false;
	float *vel;
	float speed, newspeed, control;
	float friction;
	edict_t *groundentity;
	int mask;
	vec3_t oldorig;
	trace_t tr;

	if (!ent)
	{
		return;
	}

	/* airborn monsters should always check for ground */
	if (!ent->groundentity)
	{
		M_CheckGround(ent);
	}

	groundentity = ent->groundentity;

	SV_CheckVelocity(ent);

	if (groundentity)
	{
		wasonground = true;
	}
	else
	{
		wasonground = false;
	}

	if (ent->avelocity[0] || ent->avelocity[1] || ent->avelocity[2])
	{
		SV_AddRotationalFriction(ent);
	}

	/* add gravity except:
	     flying monsters
	     swimming monsters who are in the water */
	if (!wasonground)
	{
		if (!(ent->flags & FL_FLY))
		{
			if (!((ent->flags & FL_SWIM) && (ent->waterlevel > 2)))
			{
				if (ent->velocity[2] < sv_gravity->value * -0.1)
				{
					hitsound = true;
				}

				if (ent->waterlevel == 0)
				{
					SV_AddGravity(ent);
				}
			}
		}
	}

	/* friction for flying monsters that have been given vertical velocity */
	if ((ent->flags & FL_FLY) && (ent->velocity[2] != 0))
	{
		speed = fabs(ent->velocity[2]);
		control = speed < STOPSPEED ? STOPSPEED : speed;
		friction = FRICTION / 3;
		newspeed = speed - (g_frametime * control * friction);

		if (newspeed < 0)
		{
			newspeed = 0;
		}

		newspeed /= speed;
		ent->velocity[2] *= newspeed;
	}

	/* friction for flying monsters that have been given vertical velocity */
	if ((ent->flags & FL_SWIM) && (ent->velocity[2] != 0))
	{
		speed = fabs(ent->velocity[2]);
		control = speed < STOPSPEED ? STOPSPEED : speed;
		newspeed = speed - (g_frametime * control * WATERFRICTION * ent->waterlevel);

		if (newspeed < 0)
		{
			newspeed = 0;
		}

		newspeed /= speed;
		ent->velocity[2] *= newspeed;
	}

	if (ent->velocity[2] || ent->velocity[1] || ent->velocity[0])
	{
		/* apply friction: let dead monsters who
		   aren't completely onground slide */
		if ((wasonground) || (ent->flags & (FL_SWIM | FL_FLY)))
		{
			if (!((ent->health <= 0.0) && !M_CheckBottom(ent)))
			{
				vel = ent->velocity;
				speed = sqrt(vel[0] * vel[0] + vel[1] * vel[1]);

				if (speed)
				{
					friction = FRICTION;

					control = speed < STOPSPEED ? STOPSPEED : speed;
					newspeed = speed - g_frametime * control * friction;

					if (newspeed < 0)
					{
						newspeed = 0;
					}

					newspeed /= speed;

					vel[0] *= newspeed;
					vel[1] *= newspeed;
				}
			}
		}

		if (ent->svflags & SVF_MONSTER)
		{
			mask = MASK_MONSTERSOLID;
		}
		else
		{
			mask = MASK_SOLID;
		}

		VectorCopy(ent->s.origin, oldorig);
		SV_FlyMove(ent, g_frametime, mask);

		/* Evil hack to work around dead parasites (and maybe other monster)
		   falling through the worldmodel into the void. We copy the current
		   origin (see above) and after the SV_FlyMove() was performend we
		   checl if we're stuck in the world model. If yes we're undoing the
		   move. */
		if (!VectorCompare(ent->s.origin, oldorig))
		{
			tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, ent->s.origin, ent, mask);

			if (tr.startsolid)
			{
				VectorCopy(oldorig, ent->s.origin);
			}
		}

		gi.linkentity(ent);
		G_TouchTriggers(ent);

		if (!ent->inuse)
		{
			return;
		}

		if (ent->groundentity)
		{
			if (!wasonground)
			{
				if (hitsound)
				{
					gi.sound(ent, 0, gi.soundindex("world/land.wav"), 1, 1, 0);
				}
			}
		}
	}

	/* regular thinking */
	SV_RunThink(ent);
}

/* ================================================================== */

void
G_RunEntity(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	if (ent->prethink)
	{
		ent->prethink(ent);
	}

	switch ((int)ent->movetype)
	{
		case MOVETYPE_PUSH:
		case MOVETYPE_STOP:
			SV_Physics_Pusher(ent);
			break;
		case MOVETYPE_NONE:
			SV_Physics_None(ent);
			break;
		case MOVETYPE_NOCLIP:
			SV_Physics_Noclip(ent);
			break;
		case MOVETYPE_STEP:
			if (ent->think == PP_Tank_Think)
			{
				/* Track motion is driven by commands. Only gravity and
				 * airborne travel advance on the server physics clock. */
				PP_Tank_Physics(ent);
				if (ent->inuse)
					SV_RunThink(ent);
				break;
			}
			SV_Physics_Step(ent);
			break;
		case MOVETYPE_TOSS:
		case MOVETYPE_BOUNCE:
		case MOVETYPE_FLY:
		case MOVETYPE_FLYMISSILE:
			SV_Physics_Toss(ent);
			break;
		default:
			gi.error("%s: bad movetype %i", __func__, (int)ent->movetype);
	}
}
