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
 * This file implements interpolation between two frames. This is used
 * to smooth down network play
 *
 * =======================================================================
 */

#include "header/client.h"
#include "cl_splitscreen.h"

/* Pmove's trace callbacks have no context argument. Use the guest's own
 * snapshot during its replay and the main client's everywhere else. */
static ss_local_player_t *predicting_slot;

void
CL_CheckPredictionError(void)
{
	int ack = cl.frame.command_ack;
	int frame = ack & (CMD_BACKUP - 1);
	int delta[3];
	int i;
	int len;

	if (!cl_predict->value || ack <= 0 || cl.predicted_sequences[frame] != ack ||
		(cl.frame.playerstate.pmove.pm_flags & (PMF_NO_PREDICTION | PMF_TIME_TELEPORT)))
	{
		VectorClear(cl.prediction_error);
		cl.predicted_step = 0;
		return;
	}

	/* compare what the server returned with what we had predicted it to be */
	VectorSubtract(cl.frame.playerstate.pmove.origin,
			cl.predicted_origins[frame], delta);

	/* save the prediction error for interpolation */
	len = abs(delta[0]) + abs(delta[1]) + abs(delta[2]);
	if (!len)
		return; /* A second packet in the same draw must not cancel a correction. */

	VectorCopy(cl.frame.playerstate.pmove.origin, cl.predicted_origins[frame]);
	/* 80 world units */
	if (len > 640)
	{
		/* a teleport or something */
		VectorClear(cl.prediction_error);
		cl.predicted_step = 0;
	}
	else
	{
		if (cl_showmiss->value)
		{
			Com_Printf("prediction miss on %i: %i\n", cl.frame.serverframe,
					delta[0] + delta[1] + delta[2]);
		}

		cl.prediction_error_time = cls.realtime;
		for (i = 0; i < 3; i++)
		{
			cl.prediction_error[i] = delta[i] * 0.125f;
		}
	}
}

static void
CL_ClipMoveToEntities(const frame_t *snapshot, const entity_state_t *entities,
	int ignored_entity, int mask, vec3_t start, vec3_t mins, vec3_t maxs,
	vec3_t end, trace_t *tr)
{
	int i, x, zd, zu;
	trace_t trace;
	int headnode;
	const float *angles;
	const entity_state_t *ent;
	int num;
	cmodel_t *cmodel;
	vec3_t bmins, bmaxs;

	for (i = 0; i < snapshot->num_entities; i++)
	{
		num = (snapshot->parse_entities + i) & (MAX_PARSE_ENTITIES - 1);
		ent = &entities[num];

		if (!ent->solid)
		{
			continue;
		}

		if (ent->number == ignored_entity)
		{
			continue;
		}

		if (ent->solid == 31)
		{
			/* special value for bmodel */
			cmodel = cl.model_clip[ent->modelindex];

			if (!cmodel)
			{
				continue;
			}

			headnode = cmodel->headnode;
			angles = ent->angles;
		}
		else
		{
			if (!(mask & CONTENTS_MONSTER))
			{
				continue;
			}

			/* encoded bbox */
			x = 8 * (ent->solid & 31);
			zd = 8 * ((ent->solid >> 5) & 31);
			zu = 8 * ((ent->solid >> 10) & 63) - 32;

			bmins[0] = bmins[1] = -(float)x;
			bmaxs[0] = bmaxs[1] = (float)x;
			bmins[2] = -(float)zd;
			bmaxs[2] = (float)zu;

			headnode = CM_HeadnodeForBox(bmins, bmaxs);
			angles = vec3_origin; /* boxes don't rotate */
		}

		if (tr->allsolid)
		{
			return;
		}

		trace = CM_TransformedBoxTrace(start, end,
				mins, maxs, headnode, mask,
				ent->origin, angles);

		if (trace.allsolid || trace.startsolid ||
			(trace.fraction < tr->fraction))
		{
			trace.ent = (struct edict_s *)ent;

			if (tr->startsolid)
			{
				*tr = trace;
				tr->startsolid = true;
			}
			else
			{
				*tr = trace;
			}
		}
	}
}

trace_t
CL_TraceSnapshot(const frame_t *snapshot, const entity_state_t *entities,
	int ignored_entity, int mask, vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end)
{
	trace_t t;

	/* check against world */
	t = CM_BoxTrace(start, end, mins, maxs, 0, mask);

	if (t.fraction < 1.0)
	{
		t.ent = (struct edict_s *)1;
	}

	/* check all other solid models */
	CL_ClipMoveToEntities(snapshot, entities, ignored_entity, mask, start, mins, maxs, end, &t);

	return t;
}

trace_t
CL_PMTrace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end)
{
	const frame_t *snapshot = predicting_slot ? &predicting_slot->frame : &cl.frame;
	const entity_state_t *entities = predicting_slot ? predicting_slot->parse_entities : cl_parse_entities;
	int playernum = predicting_slot ? predicting_slot->playernum : cl.playernum;

	return CL_TraceSnapshot(snapshot, entities, playernum + 1, MASK_PLAYERSOLID, start, mins, maxs, end);
}

int
CL_PMpointcontents(vec3_t point)
{
	int i;
	entity_state_t *ent;
	int num;
	cmodel_t *cmodel;
	int contents;
	const frame_t *snapshot = predicting_slot ? &predicting_slot->frame : &cl.frame;
	entity_state_t *entities = predicting_slot ? predicting_slot->parse_entities : cl_parse_entities;

	contents = CM_PointContents(point, 0);

	for (i = 0; i < snapshot->num_entities; i++)
	{
		num = (snapshot->parse_entities + i) & (MAX_PARSE_ENTITIES - 1);
		ent = &entities[num];

		if (ent->solid != 31) /* special value for bmodel */
		{
			continue;
		}

		cmodel = cl.model_clip[ent->modelindex];

		if (!cmodel)
		{
			continue;
		}

		contents |= CM_TransformedPointContents(point, cmodel->headnode,
				ent->origin, ent->angles);
	}

	return contents;
}

static void
CL_ReplayMovement(pmove_t *pm, int ack, int current, const usercmd_t *cmds,
	const usercmd_t *pending, short origins[CMD_BACKUP][3], int *sequences, const short *stats)
{
	pm->zombie = PP_InfectedView(stats);
	if (pm->zombie)
	{
		/* Older servers leave both strings empty. Pmove supplies defaults. */
		pm->zombie_speed_percent = Q_clamp(atoi(cl.configstrings[CS_ZOMBIE_SPEED]), 0, 300);
		pm->zombie_jump_percent = Q_clamp(atoi(cl.configstrings[CS_ZOMBIE_JUMP]), 0, 500);
	}
	pm->leap = pm->zombie && (stats[STAT_DM_PERKS] & (1 << MUT_LEAP));
	int active = pm->zombie && stats[STAT_DM_CHARGE] < 0 ? stats[STAT_DM_ULTIMATE] : ZULT_NONE;
	pm->wings = active == ZULT_WINGS;
	pm->monstrosity = active == ZULT_MONSTROSITY;
	pm->climbing_claw = pm->zombie && !pm->monstrosity && !(stats[STAT_DM_PERKS] & (1 << MUT_TENTACLES));
	for (int seq = ack + 1; seq <= current; ++seq)
	{
		int index = seq & (CMD_BACKUP - 1);
		const usercmd_t *cmd = pending && seq == current ? pending : &cmds[index];
		if (cmd->msec)
		{
			pm->cmd = *cmd;
			if (pm->zombie && (stats[STAT_LAYOUTS] & LAYOUT_QUARTERMASTER))
			{
				pm->cmd.forwardmove = pm->cmd.sidemove = pm->cmd.upmove = 0;
				pm->cmd.buttons = pm->cmd.impulse = 0;
			}
			PM_ScaleADSMove(&pm->cmd, pm->s.pm_flags, stats[STAT_ADS_MOVE_SCALE]);
			PM_GrapplePull(pm, stats);
			Pmove(pm);
			VectorCopy(pm->s.origin, origins[index]);
			sequences[index] = seq;
		}
	}
}

/*
 * Sets cl.predicted_origin and cl.predicted_angles
 */
void
CL_PredictMovement(void)
{
	int ack, current;
	pmove_t pm;
	int i;
	int step;
	vec3_t tmp;

	if (cls.state != ca_active || !cl.frame.valid)
	{
		return;
	}

	if (cl_paused->value)
	{
		return;
	}

	if (!cl_predict->value ||
		(cl.frame.playerstate.pmove.pm_flags & PMF_NO_PREDICTION))
	{
		/* just set angles */
		for (i = 0; i < 3; i++)
		{
			cl.predicted_angles[i] = cl.viewangles[i] + SHORT2ANGLE(
					cl.frame.playerstate.pmove.delta_angles[i]);
		}

		cl.predicted_pm_flags = cl.frame.playerstate.pmove.pm_flags;
		cl.predicted_pm_time = cl.frame.playerstate.pmove.pm_time;
		return;
	}

	/* A reliable-only packet can acknowledge newer input without
	 * providing a newer movement state. Replay from the snapshot. */
	ack = cl.frame.command_ack;
	current = cls.netchan.outgoing_sequence;

	/* if we are too far out of date, just freeze */
	if (current - ack >= CMD_BACKUP)
	{
		if (cl_showmiss->value)
		{
			Com_Printf("exceeded CMD_BACKUP\n");
		}

		return;
	}

	/* copy current state to pmove */
	memset (&pm, 0, sizeof(pm));
	pm.trace = CL_PMTrace;
	pm.pointcontents = CL_PMpointcontents;
	pm_airaccelerate = atof(cl.configstrings[CS_AIRACCEL]);
	pm.s = cl.frame.playerstate.pmove;

	CL_ReplayMovement(&pm, ack, current, cl.cmds, NULL, cl.predicted_origins,
		cl.predicted_sequences, cl.frame.playerstate.stats);

	// step is used for movement prediction on stairs
	// (so moving up/down stairs is smooth)
	step = pm.s.origin[2] - (int)(cl.predicted_origin[2] * 8);
	VectorCopy(pm.s.velocity, tmp);

	if (((step > 62 && step < 66) || (step > 94 && step < 98) || (step > 126 && step < 130))
		&& !VectorCompare(tmp, vec3_origin)
		&& (pm.s.pm_flags & PMF_ON_GROUND))
	{
		cl.predicted_step = step * 0.125f;
		cl.predicted_step_time = cls.realtime - (int)(cls.nframetime * 500);
	}

	/* copy results out for rendering */
	cl.predicted_origin[0] = pm.s.origin[0] * 0.125f;
	cl.predicted_origin[1] = pm.s.origin[1] * 0.125f;
	cl.predicted_origin[2] = pm.s.origin[2] * 0.125f;
	cl.predicted_speed = hypotf(pm.s.velocity[0], pm.s.velocity[1]) * 0.125f;

	VectorCopy(pm.viewangles, cl.predicted_angles);
	cl.predicted_pm_flags = pm.s.pm_flags;
	cl.predicted_pm_time = pm.s.pm_time;
}

void
SS_PredictLocalViews(void)
{
	if (!SS_IsSessionActive() || cls.state != ca_active || cl_paused->value)
	{
		return;
	}
	for (int i = 1; i < SS_GetPlayerCount(); ++i)
	{
		ss_local_player_t *slot = SS_GetSlot(i);
		ss_prediction_t *prediction = &slot->prediction;
		const pmove_state_t *state = &slot->frame.playerstate.pmove;
		const netchan_t *channel = &slot->netchan;
		if (!cl_predict->value || !slot->active || slot->state == SS_SLOT_DROPPED ||
			slot->connection_state != ca_active || !slot->snapshot_valid ||
			slot->servercount != cl.servercount || (state->pm_flags & PMF_NO_PREDICTION) ||
			channel->outgoing_sequence - slot->frame.command_ack >= CMD_BACKUP)
		{
			prediction->valid = false;
			prediction->step = 0;
			VectorClear(prediction->error);
			continue;
		}

		pmove_t pm = {.s = *state, .trace = CL_PMTrace, .pointcontents = CL_PMpointcontents};
		pm_airaccelerate = atof(cl.configstrings[CS_AIRACCEL]);
		predicting_slot = slot;
		CL_ReplayMovement(&pm, slot->frame.command_ack, channel->outgoing_sequence,
			slot->cmds, &slot->cmd, prediction->origins, prediction->sequences, slot->frame.playerstate.stats);
		predicting_slot = NULL;

		int step = pm.s.origin[2] - (int)(prediction->origin[2] * 8);
		if (prediction->valid && ((step > 62 && step < 66) || (step > 94 && step < 98) ||
			(step > 126 && step < 130)) && (pm.s.pm_flags & PMF_ON_GROUND) &&
			(pm.s.velocity[0] || pm.s.velocity[1] || pm.s.velocity[2]))
		{
			prediction->step = step * 0.125f;
			prediction->step_time = cls.realtime - (int)(cls.nframetime * 500);
		}
		for (int axis = 0; axis < 3; ++axis)
		{
			prediction->origin[axis] = pm.s.origin[axis] * 0.125f;
		}
		prediction->pm_flags = pm.s.pm_flags;
		prediction->pm_time = pm.s.pm_time;
		prediction->valid = true;
	}
}
