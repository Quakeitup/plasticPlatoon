/* Plastic Platoon movement abilities. GPL version 2 or later. */

#include "../header/local.h"

#define GRAPPLE_COOLDOWN 5.0f
#define GRAPPLE_TIMEOUT 3.0f
#define GRAPPLE_SPEED 1600.0f
#define CLAW_COOLDOWN 10.0f
/* A full-length pull must have enough time to clear the lip. */
#define CLAW_TIMEOUT (PP_GRAPPLE_RANGE / PP_CLAW_PULL_SPEED + 1.0f)

static void
GrapplePosition(short *stats, const vec3_t tip)
{
	for (int i = 0; i < 3; ++i)
		stats[STAT_GRAPPLE_X + i] = (short)Q_clamp(tip[i] * 8, -32768, 32767);
}

/* Only scenery can catch the line. The anchor stays fixed in world space. */
static qboolean
GrappleHit(const trace_t *trace)
{
	return trace->fraction < 1 && !trace->startsolid && !trace->allsolid &&
		!(trace->surface && (trace->surface->flags & SURF_SKY)) &&
		(trace->ent == world || (trace->ent && trace->ent->solid == SOLID_BSP &&
			VectorCompare(trace->ent->velocity, vec3_origin) &&
			VectorCompare(trace->ent->avelocity, vec3_origin)));
}

/* A relay can close a lane or remove its anchor while a shot is airborne. */
static qboolean
Campaign_HookPair(const edict_t *box, const edict_t *hit)
{
	const edict_t *anchor = box->target_ent;
	return box->inuse && box->classname && !strcmp(box->classname, "trigger_platoon_grapple") &&
		!(box->spawnflags & 1) && anchor && anchor->inuse && (!hit || anchor == hit) &&
		anchor->classname && !strcmp(anchor->classname, "func_platoon_anchor");
}

/* Campaign hooks are borrowed at a marked launch box, never granted to
 * inventory. Recheck the origin because server area links have padded bounds.
 * Overlapping boxes can offer different anchors from the same launch pad. */
static edict_t *
Campaign_HookLane(edict_t *player, const edict_t *hit)
{
	edict_t *nearby[MAX_EDICTS];
	float *pos = player->s.origin;
	int count = gi.BoxEdicts(pos, pos, nearby, ARRLEN(nearby), AREA_TRIGGERS);
	for (int i = 0; i < count; i++)
	{
		edict_t *box = nearby[i];
		if (!Campaign_HookPair(box, hit))
			continue;
		int axis;
		for (axis = 0; axis < 3; axis++)
		{
			float relative = pos[axis] - box->s.origin[axis];
			if (relative < box->mins[axis] || relative > box->maxs[axis])
				break;
		}
		if (axis == 3)
			return box;
	}
	return NULL;
}

static qboolean
Campaign_HookLaunch(edict_t *player)
{
	gclient_t *client = player->client;
	vec3_t eye, end;
	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	VectorMA(eye, PP_GRAPPLE_RANGE, client->grapple_dir, end);
	trace_t trace = gi.trace(eye, NULL, NULL, end, player, MASK_SHOT);
	edict_t *box = GrappleHit(&trace) ? Campaign_HookLane(player, trace.ent) : NULL;
	if (!box)
	{
		gi.centerprintf(player, "Aim at the hook marker");
		return false;
	}
	/* Remember the exact lane for this player's outbound shot. Movement can
	 * carry the player outside it before contact. */
	client->grapple_target = box - g_edicts;
	return true;
}

/* A shelf's exposed rim can be only a few pixels tall from the floor.
 * For an upward shot into its side or underside, look for a walkable top
 * and aim at the near edge only if that edge is visible and in range. */
static trace_t
ClawAim(edict_t *player, vec3_t start, const vec3_t forward)
{
	vec3_t end, above, inside;
	VectorMA(start, PP_GRAPPLE_RANGE, forward, end);
	trace_t hit = gi.trace(start, NULL, NULL, end, player, MASK_SOLID);
	if (forward[2] <= 0 || !GrappleHit(&hit) || hit.plane.normal[2] > 0.1f)
		return hit;

	VectorMA(hit.endpos, -1, hit.plane.normal, inside);
	for (int rise = 32; rise <= 128; rise += 32)
	{
		VectorCopy(inside, above);
		above[2] += rise;
		trace_t top = gi.trace(above, NULL, NULL, inside, player, MASK_SOLID);
		if (!GrappleHit(&top) || top.plane.normal[2] < 0.7f)
			continue;
		VectorCopy(start, above);
		above[2] = inside[2] = top.endpos[2] - 2;
		trace_t rim = gi.trace(above, NULL, NULL, inside, player, MASK_SOLID);
		if (!GrappleHit(&rim) || fabsf(rim.plane.normal[2]) > 0.1f ||
			hypotf(rim.endpos[0] - inside[0], rim.endpos[1] - inside[1]) > 128)
			break;
		VectorSubtract(rim.endpos, start, end);
		VectorNormalize(end);
		VectorMA(start, PP_GRAPPLE_RANGE, end, above);
		trace_t shot = gi.trace(start, NULL, NULL, above, player, MASK_SOLID);
		VectorSubtract(shot.endpos, rim.endpos, end);
		if (GrappleHit(&shot) && VectorLengthSquared(end) < 4)
			return shot;
		break;
	}
	return hit;
}

static void
GrappleLaunch(edict_t *player, qboolean claw)
{
	gclient_t *client = player->client;
	vec3_t eye;
	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	if (claw)
	{
		/* Keep the aimed point as the player slows to a stop. Still
		 * sweep the entire flight from the new eye position. */
		VectorSubtract(client->grapple_tip, eye, client->grapple_dir);
		VectorNormalize(client->grapple_dir);
	}
	VectorCopy(eye, client->grapple_tip);
	client->grapple_remaining = PP_GRAPPLE_RANGE;
	client->grapple_frame = -1;
	GrapplePosition(client->ps.stats, client->grapple_tip);
	client->ps.stats[STAT_GRAPPLE_FLIGHT] = GRAPPLE_OUTBOUND;
}

static void
GrappleUse(edict_t *player, pmove_state_t *state, const vec3_t angles)
{
	gclient_t *client = player->client;
	short *stats = client->ps.stats;
	qboolean claw = DM_IsZombie(player) && !Z_HasMutation(player, MUT_TENTACLES);

	if (stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_VEHICLE)
		return; /* Jump releases a vehicle, even when Use is held. */
	if (client->claw_windup || stats[STAT_GRAPPLE_FLIGHT] || (state->pm_flags & PMF_GRAPPLING))
	{
		client->claw_windup = 0;
		stats[STAT_GRAPPLE_FLIGHT] = 0;
		state->pm_flags &= ~PMF_GRAPPLING;
		return;
	}
	if (client->grapple_ready > level.time)
	{
		gi.centerprintf(player, "%s ready in %ds", claw ? "Climbing Claw" : "Hook",
			(int)ceilf(client->grapple_ready - level.time));
		return;
	}

	/* Use may carry a VR controller aim for just this command. */
	AngleVectors(angles, client->grapple_dir, NULL, NULL);
	if (!deathmatch->value && !Campaign_HookLaunch(player))
		return;
	if (claw)
	{
		if (!player->groundentity)
		{
			gi.centerprintf(player, "Stand on the ground to use the Climbing Claw");
			return;
		}
		vec3_t eye;
		VectorCopy(player->s.origin, eye);
		eye[2] += player->viewheight;
		trace_t shot = ClawAim(player, eye, client->grapple_dir);
		VectorCopy(shot.endpos, client->grapple_tip);
		client->claw_windup = PP_CLAW_WINDUP_MSEC;
	}
	else
		GrappleLaunch(player, false);
}

static int
TentacleTarget(const edict_t *target)
{
	if (!target || !target->inuse || target->health <= 0 || target->deadflag ||
		target->solid == SOLID_NOT)
		return 0;
	if (target->client)
		return !target->client->resp.spectator && !DM_IsZombie(target) &&
			!DM_SpawnProtected(target) ? GRAPPLE_SURVIVOR : 0;
	return target->classname && (!strcmp(target->classname, "pp_vehicle_tank") ||
		!strcmp(target->classname, "pp_vehicle_jeep") ||
		!strcmp(target->classname, "vehicle_plastic_helicopter")) ? GRAPPLE_VEHICLE : 0;
}

static int
TentacleLife(const edict_t *target)
{
	return target->client ? target->client->life_id : (int)(target->freetime * 10);
}

/* The server owns moving anchors. A new life in the same slot, a closed
 * door or a broken vehicle severs the link. Never teleport a victim. */
static void
TentacleTrack(edict_t *player, pmove_t *pm)
{
	gclient_t *client = player->client;
	short *stats = client->ps.stats;
	int kind = stats[STAT_GRAPPLE_FLIGHT];
	edict_t *target = &g_edicts[client->grapple_target];
	vec3_t eye, dir, tip;
	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	VectorAdd(target->s.origin, client->grapple_offset, tip);
	VectorSubtract(player->s.origin, target->s.origin, dir);
	float distance = VectorNormalize(dir);
	if (kind != TentacleTarget(target) || client->grapple_life != TentacleLife(target) ||
		distance > PP_GRAPPLE_RANGE + 128 ||
		(kind == GRAPPLE_SURVIVOR && (distance <= 45 || level.time >= client->grapple_end)) ||
		gi.trace(eye, NULL, NULL, tip, player, MASK_SOLID).fraction < 1)
	{
		stats[STAT_GRAPPLE_FLIGHT] = 0;
		pm->s.pm_flags &= ~PMF_GRAPPLING;
		return;
	}
	GrapplePosition(stats, tip);
	if (kind == GRAPPLE_SURVIVOR)
	{
		/* Apply an impulse through ordinary player movement so the pulled
		 * survivor can still aim, shoot and collide with walls. Lift just
		 * clear of ground friction on the initial tug. */
		VectorScale(dir, Q_min(750, distance * 7), target->velocity);
		target->velocity[2] += 70;
		if (target->groundentity)
			target->velocity[2] = Q_max(target->velocity[2], 190);
	}
}

/* Sweep only the distance flown this command. Turning and moving after
 * launch affect the player end of the cable, never the shot's direction. */
static void
GrappleAdvance(edict_t *player, pmove_t *pm, int msec)
{
	gclient_t *client = player->client;
	short *stats = client->ps.stats;
	vec3_t end;
	float step = Q_min(client->grapple_remaining, GRAPPLE_SPEED * msec * 0.001f);
	VectorMA(client->grapple_tip, step, client->grapple_dir, end);
	qboolean tentacle = Z_HasMutation(player, MUT_TENTACLES);
	trace_t trace = gi.trace(client->grapple_tip, NULL, NULL, end, player,
		tentacle || !deathmatch->value ? MASK_SHOT : MASK_SOLID);
	client->grapple_remaining -= step;
	VectorCopy(trace.endpos, client->grapple_tip);
	GrapplePosition(stats, trace.endpos);
	if (trace.fraction == 1 && !trace.startsolid && !trace.allsolid && client->grapple_remaining > 0)
		return;

	stats[STAT_GRAPPLE_FLIGHT] = 0;
	if (!deathmatch->value)
	{
		int id = client->grapple_target;
		if (id <= game.maxclients || id >= globals.num_edicts ||
			!trace.ent || !Campaign_HookPair(&g_edicts[id], trace.ent))
			return;
	}
	int kind = tentacle && trace.fraction < 1 && !trace.startsolid ? TentacleTarget(trace.ent) : 0;
	if (kind || GrappleHit(&trace))
	{
		client->grapple_ready = level.time + (pm->climbing_claw ? CLAW_COOLDOWN : GRAPPLE_COOLDOWN);
		client->grapple_end = level.time + (pm->climbing_claw ? CLAW_TIMEOUT : GRAPPLE_TIMEOUT);
		if (kind)
		{
			client->spawn_protect_framenum = 0;
			stats[STAT_GRAPPLE_FLIGHT] = kind;
			client->grapple_target = trace.ent - g_edicts;
			client->grapple_life = TentacleLife(trace.ent);
			VectorSubtract(trace.endpos, trace.ent->s.origin, client->grapple_offset);
		}
		if (kind != GRAPPLE_SURVIVOR)
			pm->s.pm_flags |= PMF_GRAPPLING;
	}
}

static qboolean
GrappleAllowed(edict_t *player, const pmove_state_t *state)
{
	gclient_t *client = player->client;

	return state->pm_type == PM_NORMAL && !(state->pm_flags &
			(PMF_ON_LADDER | PMF_TIME_TELEPORT | PMF_TIME_WATERJUMP)) &&
		player->health > 0 && !player->deadflag && player->movetype == MOVETYPE_WALK &&
		!level.intermissiontime && !client->resp.spectator && !client->dm_mount &&
		!client->tank && !client->jeep && !PP_HelicopterForPilot(player);
}

qboolean
Campaign_HookAvailable(edict_t *player)
{
	gclient_t *client = player->client;
	if (!QM_Campaign() || !Coop_IsStanding(player) || client->base.mode != BASE_IDLE ||
		client->campaign_radio || !GrappleAllowed(player, &client->ps.pmove))
		return false;
	/* An attached line may be released outside its launch box. */
	return (client->ps.pmove.pm_flags & PMF_GRAPPLING) || client->ps.stats[STAT_GRAPPLE_FLIGHT] ||
		(Campaign_HookLane(player, NULL) && !Coop_ReviveInReach(player));
}

static qboolean
GrappleAvailable(edict_t *player, const pmove_state_t *state)
{
	if (!deathmatch->value)
		return Campaign_HookAvailable(player);
	return (Z_CanGrapple(player) || (DM_HasPerk(player, PERK_GRAPPLING_HOOK) &&
		player->client->pers.inventory[ITEM_INDEX(FindItem("Grappling Hook"))] > 0)) &&
		GrappleAllowed(player, state);
}

/* A bot can trace the proposed path once, then simulate ordinary movement
 * for this many milliseconds before reeling in. Zero means no viable shot. */
int
DM_PreviewGrapple(edict_t *player, const vec3_t angles, short *stats)
{
	gclient_t *client = player->client;
	vec3_t start, forward, end;
	qboolean tentacles = Z_HasMutation(player, MUT_TENTACLES);
	qboolean claw = DM_IsZombie(player) && !tentacles;
	if (client->grapple_ready > level.time || client->claw_windup || (claw && !player->groundentity) ||
		client->ps.stats[STAT_GRAPPLE_FLIGHT] ||
		!GrappleAvailable(player, &client->ps.pmove))
		return 0;

	VectorCopy(player->s.origin, start);
	start[2] += player->viewheight;
	AngleVectors(angles, forward, NULL, NULL);
	VectorMA(start, PP_GRAPPLE_RANGE, forward, end);
	trace_t trace = claw ? ClawAim(player, start, forward) :
		gi.trace(start, NULL, NULL, end, player, tentacles ? MASK_SHOT : MASK_SOLID);
	if (!GrappleHit(&trace))
		return 0;
	GrapplePosition(stats, trace.endpos);
	return (claw ? PP_CLAW_WINDUP_MSEC : 0) +
		Q_max(1, (int)ceilf(trace.fraction * PP_GRAPPLE_RANGE * 1000 / GRAPPLE_SPEED));
}

/* A running hunter can coast several body widths during windup. Check
 * the locked point from its predicted release position, as GrappleLaunch
 * will do, and return the remaining flight time in command milliseconds. */
int
DM_PreviewClawRelease(edict_t *player, const pmove_t *pm, const short *stats)
{
	vec3_t start, tip, span;
	for (int i = 0; i < 3; ++i)
	{
		start[i] = pm->s.origin[i] * 0.125f;
		tip[i] = stats[STAT_GRAPPLE_X + i] * 0.125f;
	}
	start[2] += pm->viewheight;
	VectorSubtract(tip, start, span);
	float distance = VectorLength(span);
	if (distance > PP_GRAPPLE_RANGE)
		return 0;
	trace_t trace = gi.trace(start, NULL, NULL, tip, player, MASK_SOLID);
	if (trace.startsolid || (1 - trace.fraction) * distance > 1)
		return 0;
	return Q_max(1, (int)ceilf(distance * 1000 / GRAPPLE_SPEED));
}

/* Also accessible through the inventory and "use Grappling Hook". */
void
DM_UseGrapple(edict_t *player, gitem_t *item)
{
	if (GrappleAvailable(player, &player->client->ps.pmove))
	{
		GrappleUse(player, &player->client->ps.pmove, player->client->v_angle);
	}
}

void
DM_MobilityTraits(const edict_t *player, pmove_t *pm)
{
	pm->zombie = DM_IsZombie(player);
	if (pm->zombie)
	{
		pm->zombie_speed_percent = DM_ModeValue(MR_ZOMBIE_SPEED);
		pm->zombie_jump_percent = DM_ModeValue(MR_ZOMBIE_JUMP);
	}
	pm->leap = pm->zombie && Z_HasMutation(player, MUT_LEAP);
	pm->climbing_claw = Z_CanGrapple(player) && !Z_HasMutation(player, MUT_TENTACLES);
	pm->wings = pm->zombie && Z_Active(player, ZULT_WINGS);
	pm->monstrosity = pm->zombie && Z_Active(player, ZULT_MONSTROSITY);
}

void
DM_MobilityInput(edict_t *player, pmove_t *pm)
{
	gclient_t *client = player->client;
	pmove_state_t *s = &pm->s;

	s->pm_flags &= ~(PMF_PARACHUTE | PMF_STICKY_BOOTS | PMF_ULTRASPEED);
	DM_MobilityTraits(player, pm);
	if (pm->cmd.msec && (client->claw_windup || client->ps.stats[STAT_GRAPPLE_FLIGHT] ||
		(s->pm_flags & PMF_GRAPPLING)) && !GrappleAvailable(player, s))
	{
		client->claw_windup = 0;
		client->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
		s->pm_flags &= ~PMF_GRAPPLING;
	}
	if (s->pm_type != PM_NORMAL)
	{
		return;
	}
	if (DM_HasPerk(player, PERK_PARACHUTE))
	{
		s->pm_flags |= PMF_PARACHUTE;
	}
	if (DM_HasPerk(player, PERK_STICKY_BOOTS) || Z_HasMutation(player, MUT_CLAWED_FEET))
	{
		s->pm_flags |= PMF_STICKY_BOOTS;
	}
	if (DM_UltimateActive(player, ULT_ULTRASPEED) || Z_Active(player, ZULT_RAGE))
	{
		s->pm_flags |= PMF_ULTRASPEED;
	}

	/* Ladder, vehicle and station interactions have first claim on Use. */
	if ((pm->cmd.buttons & BUTTON_USE) && !(client->buttons & BUTTON_USE) &&
		GrappleAvailable(player, s))
	{
		vec3_t angles;
		for (int i = 0; i < 3; ++i)
		{
			angles[i] = SHORT2ANGLE((short)(pm->cmd.angles[i] + s->delta_angles[i]));
		}
		angles[PITCH] = Q_clamp(angles[PITCH], -89, 89);
		GrappleUse(player, s, angles);
	}
	/* Empty commands are read-only bot navigation previews. */
	if (pm->cmd.msec && client->ps.stats[STAT_GRAPPLE_FLIGHT] >= GRAPPLE_SURVIVOR)
	{
		if (Z_HasMutation(player, MUT_TENTACLES))
			TentacleTrack(player, pm);
		else
		{
			client->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
			s->pm_flags &= ~PMF_GRAPPLING;
		}
	}
	if (s->pm_flags & PMF_GRAPPLING)
	{
		if ((level.time >= client->grapple_end && client->ps.stats[STAT_GRAPPLE_FLIGHT] != GRAPPLE_VEHICLE) ||
			(s->pm_flags & (PMF_ON_LADDER | PMF_TIME_TELEPORT | PMF_TIME_WATERJUMP)))
		{
			s->pm_flags &= ~PMF_GRAPPLING;
		}
		else
		{
			PM_GrapplePull(pm, client->ps.stats);
		}
	}
}

void
DM_MobilityResult(edict_t *player, pmove_t *pm)
{
	gclient_t *client = player->client;
	int flags = pm->s.pm_flags;

	if (deathmatch->value && (!(flags & PMF_CHUTE_OPEN) || pm->groundentity))
	{
		player->s.modelindex3 = 0;
	}
	else if (deathmatch->value && !player->s.modelindex3)
	{
		player->s.modelindex3 = gi.modelindex(PP_PARACHUTE_MODEL);
	}
	if (flags & (PMF_CHUTE_OPEN | PMF_GRAPPLING))
	{
		/* Falling damage compares velocities across a server tick. Opening a
		 * canopy or catching the hook can slow a fall within one command. */
		client->oldvelocity[2] = Q_max(client->oldvelocity[2], -85);
	}
	if (client->ps.stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_VEHICLE && !(flags & PMF_GRAPPLING))
		client->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
	int msec = pm->cmd.msec;
	if (client->claw_windup)
	{
		if (!pm->climbing_claw || !pm->groundentity ||
			(flags & (PMF_ON_LADDER | PMF_TIME_WATERJUMP | PMF_TIME_TELEPORT)))
		{
			client->claw_windup = 0;
			return;
		}
		int wait = Q_min(msec, client->claw_windup);
		client->claw_windup -= wait;
		msec -= wait;
		if (client->claw_windup) return;
		GrappleLaunch(player, true);
	}
	if (client->ps.stats[STAT_GRAPPLE_FLIGHT] == GRAPPLE_OUTBOUND)
	{
		if (flags & (PMF_TIME_WATERJUMP | PMF_TIME_TELEPORT | PMF_ON_LADDER))
			client->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
		else if (msec)
			GrappleAdvance(player, pm, msec);
	}
	if ((client->ps.stats[STAT_GRAPPLE_FLIGHT] || (pm->s.pm_flags & PMF_GRAPPLING)) &&
		client->grapple_frame != level.framenum)
	{
		vec3_t origin, offset, anchor;

		client->grapple_frame = level.framenum;
		AngleVectors(pm->viewangles, NULL, offset, NULL);
		VectorScale(offset, 8, offset);
		for (int i = 0; i < 3; ++i)
		{
			anchor[i] = client->ps.stats[STAT_GRAPPLE_X + i] * 0.125f;
			origin[i] = pm->s.origin[i] * 0.125f;
		}
		offset[2] += pm->viewheight - 9;
		gi.WriteByte(svc_temp_entity);
		gi.WriteByte(TE_GRAPPLE_CABLE);
		gi.WriteShort(player - g_edicts);
		gi.WritePosition(origin);
		gi.WritePosition(anchor);
		gi.WritePosition(offset);
		gi.multicast(origin, MULTICAST_PVS);
	}
}
