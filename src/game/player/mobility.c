/* Plastic Platoon multiplayer movement abilities. GPL version 2 or later. */

#include "../header/local.h"

#define GRAPPLE_COOLDOWN 5.0f
#define GRAPPLE_TIMEOUT 3.0f
#define GRAPPLE_SPEED 1600.0f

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

static void
GrappleUse(edict_t *player, pmove_state_t *state, const vec3_t angles)
{
	gclient_t *client = player->client;
	short *stats = client->ps.stats;

	if (stats[STAT_GRAPPLE_FLIGHT] || (state->pm_flags & PMF_GRAPPLING))
	{
		stats[STAT_GRAPPLE_FLIGHT] = 0;
		state->pm_flags &= ~PMF_GRAPPLING;
		return;
	}
	if (client->grapple_ready > level.time)
	{
		gi.centerprintf(player, "Hook ready in %ds", (int)ceilf(client->grapple_ready - level.time));
		return;
	}

	VectorCopy(player->s.origin, client->grapple_tip);
	client->grapple_tip[2] += player->viewheight;
	AngleVectors(angles, client->grapple_dir, NULL, NULL);
	client->grapple_remaining = PP_GRAPPLE_RANGE;
	client->grapple_frame = -1;
	GrapplePosition(stats, client->grapple_tip);
	stats[STAT_GRAPPLE_FLIGHT] = 1;
}

/* Sweep only the distance flown this command. Turning and moving after
 * launch affect the player end of the cable, never the shot's direction. */
static void
GrappleAdvance(edict_t *player, pmove_t *pm)
{
	gclient_t *client = player->client;
	short *stats = client->ps.stats;
	vec3_t end;
	float step = Q_min(client->grapple_remaining, GRAPPLE_SPEED * pm->cmd.msec * 0.001f);
	VectorMA(client->grapple_tip, step, client->grapple_dir, end);
	trace_t trace = gi.trace(client->grapple_tip, NULL, NULL, end, player, MASK_SOLID);
	client->grapple_remaining -= step;
	VectorCopy(trace.endpos, client->grapple_tip);
	GrapplePosition(stats, trace.endpos);
	if (trace.fraction == 1 && !trace.startsolid && !trace.allsolid && client->grapple_remaining > 0)
		return;

	stats[STAT_GRAPPLE_FLIGHT] = 0;
	if (GrappleHit(&trace))
	{
		client->grapple_ready = level.time + GRAPPLE_COOLDOWN;
		client->grapple_end = level.time + GRAPPLE_TIMEOUT;
		pm->s.pm_flags |= PMF_GRAPPLING;
	}
}

static qboolean
GrappleAvailable(edict_t *player, const pmove_state_t *state)
{
	gclient_t *client = player->client;

	return DM_HasPerk(player, PERK_GRAPPLING_HOOK) &&
		client->pers.inventory[ITEM_INDEX(FindItem("Grappling Hook"))] > 0 &&
		state->pm_type == PM_NORMAL && !(state->pm_flags &
			(PMF_ON_LADDER | PMF_TIME_TELEPORT | PMF_TIME_WATERJUMP)) &&
		player->health > 0 && !player->deadflag && player->movetype == MOVETYPE_WALK &&
		!level.intermissiontime && !client->resp.spectator && !client->dm_mount &&
		!client->tank && !client->jeep && !PP_HelicopterForPilot(player);
}

/* A bot can trace the proposed path once, then simulate ordinary movement
 * for this many milliseconds before reeling in. Zero means no viable shot. */
int
DM_PreviewGrapple(edict_t *player, const vec3_t angles, short *stats)
{
	gclient_t *client = player->client;
	vec3_t start, forward, end;
	if (client->grapple_ready > level.time || client->ps.stats[STAT_GRAPPLE_FLIGHT] ||
		!GrappleAvailable(player, &client->ps.pmove))
		return 0;

	VectorCopy(player->s.origin, start);
	start[2] += player->viewheight;
	AngleVectors(angles, forward, NULL, NULL);
	VectorMA(start, PP_GRAPPLE_RANGE, forward, end);
	trace_t trace = gi.trace(start, NULL, NULL, end, player, MASK_SOLID);
	if (!GrappleHit(&trace))
		return 0;
	GrapplePosition(stats, trace.endpos);
	return Q_max(1, (int)ceilf(trace.fraction * PP_GRAPPLE_RANGE * 1000 / GRAPPLE_SPEED));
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
DM_MobilityInput(edict_t *player, pmove_t *pm)
{
	gclient_t *client = player->client;
	pmove_state_t *s = &pm->s;

	s->pm_flags &= ~(PMF_PARACHUTE | PMF_STICKY_BOOTS | PMF_ULTRASPEED);
	pm->zombie = DM_IsZombie(player);
	if (client->ps.stats[STAT_GRAPPLE_FLIGHT] && !GrappleAvailable(player, s))
		client->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
	if (s->pm_type != PM_NORMAL)
	{
		return;
	}
	if (DM_HasPerk(player, PERK_PARACHUTE))
	{
		s->pm_flags |= PMF_PARACHUTE;
	}
	if (DM_HasPerk(player, PERK_STICKY_BOOTS))
	{
		s->pm_flags |= PMF_STICKY_BOOTS;
	}
	if (DM_UltimateActive(player, ULT_ULTRASPEED))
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
	if (s->pm_flags & PMF_GRAPPLING)
	{
		if (level.time >= client->grapple_end ||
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

	if (!(flags & PMF_CHUTE_OPEN) || pm->groundentity)
	{
		player->s.modelindex3 = 0;
	}
	else if (!player->s.modelindex3)
	{
		player->s.modelindex3 = gi.modelindex(PP_PARACHUTE_MODEL);
	}
	if (flags & (PMF_CHUTE_OPEN | PMF_GRAPPLING))
	{
		/* Falling damage compares velocities across a server tick. Opening a
		 * canopy or catching the hook can slow a fall within one command. */
		client->oldvelocity[2] = Q_max(client->oldvelocity[2], -85);
	}
	if (client->ps.stats[STAT_GRAPPLE_FLIGHT])
	{
		if (flags & (PMF_TIME_WATERJUMP | PMF_TIME_TELEPORT | PMF_ON_LADDER))
			client->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
		else
			GrappleAdvance(player, pm);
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
