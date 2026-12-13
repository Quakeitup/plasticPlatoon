/* Plastic Platoon multiplayer movement abilities. GPL version 2 or later. */

#include "../header/local.h"

#define GRAPPLE_RANGE 768.0f
#define GRAPPLE_COOLDOWN 5.0f
#define GRAPPLE_TIMEOUT 2.0f

static qboolean
GrappleTrace(edict_t *player, const vec3_t angles, short *stats)
{
	vec3_t forward, start, end;
	trace_t trace;

	AngleVectors(angles, forward, NULL, NULL);
	VectorCopy(player->s.origin, start);
	start[2] += player->viewheight;
	VectorMA(start, GRAPPLE_RANGE, forward, end);
	trace = gi.trace(start, NULL, NULL, end, player, MASK_SHOT);
	if (trace.fraction == 1 || trace.startsolid || trace.ent != world ||
		(trace.surface && (trace.surface->flags & SURF_SKY)))
	{
		return false;
	}

	for (int i = 0; i < 3; ++i)
	{
		stats[STAT_GRAPPLE_X + i] =
			(short)Q_clamp(trace.endpos[i] * 8, -32768, 32767);
	}
	return true;
}

/* A tap latches the cable to solid scenery. Tap again to let go early
 * and keep momentum. Misses don't cost a cooldown. */
static void
GrappleUse(edict_t *player, pmove_state_t *state, const vec3_t angles)
{
	gclient_t *client = player->client;

	if (state->pm_flags & PMF_GRAPPLING)
	{
		state->pm_flags &= ~PMF_GRAPPLING;
		return;
	}
	if (client->grapple_ready > level.time)
	{
		gi.centerprintf(player, "Hook ready in %ds", (int)ceilf(client->grapple_ready - level.time));
		return;
	}
	if (!GrappleTrace(player, angles, client->ps.stats))
	{
		gi.centerprintf(player, "Aim the hook at a solid surface");
		return;
	}
	client->grapple_ready = level.time + GRAPPLE_COOLDOWN;
	client->grapple_end = level.time + GRAPPLE_TIMEOUT;
	client->grapple_frame = -1;
	state->pm_flags |= PMF_GRAPPLING;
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

/* Predict a proposed hook without spending the charge or publishing an anchor. */
qboolean
DM_PreviewGrapple(edict_t *player, const vec3_t angles, short *stats)
{
	return player->client->grapple_ready <= level.time &&
		GrappleAvailable(player, &player->client->ps.pmove) && GrappleTrace(player, angles, stats);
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
DM_MobilityResult(edict_t *player, const pmove_t *pm)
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
	if ((flags & PMF_GRAPPLING) && client->grapple_frame != level.framenum)
	{
		vec3_t hand, right, anchor;

		client->grapple_frame = level.framenum;
		AngleVectors(pm->viewangles, NULL, right, NULL);
		for (int i = 0; i < 3; ++i)
		{
			anchor[i] = client->ps.stats[STAT_GRAPPLE_X + i] * 0.125f;
			hand[i] = pm->s.origin[i] * 0.125f + right[i] * 8;
		}
		hand[2] += pm->viewheight - 9;
		/* Render a cable once per server tick using the built-in beam,
		 * including on clients without a separate grapple model. */
		gi.WriteByte(svc_temp_entity);
		gi.WriteByte(TE_BFG_LASER);
		gi.WritePosition(hand);
		gi.WritePosition(anchor);
		gi.multicast(hand, MULTICAST_PVS);
	}
}
