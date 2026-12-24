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
 * Server entity handling. Just encodes the entties of a client side
 * frame into network / local communication packages and sends them to
 * the appropriate clients.
 *
 * =======================================================================
 */

#include <stdint.h>

#include "header/server.h"

qboolean sv_snapshot_truncated;

// DG: is casted to int32_t* in SV_FatPVS() so align accordingly
static YQ2_ALIGNAS_TYPE(int32_t) byte fatpvs[65536 / 8];

/*
 * Writes a delta update of an entity_state_t list to the message.
 */
static void
SV_EmitPacketEntities(client_frame_t *from, client_frame_t *to, sizebuf_t *msg)
{
	entity_state_t *oldent, *newent;
	int oldindex, newindex;
	int from_num_entities;

	MSG_WriteByte(msg, svc_packetentities);

	if (!from)
	{
		from_num_entities = 0;
	}
	else
	{
		from_num_entities = from->num_entities;
	}

	newindex = 0;
	oldindex = 0;
	newent = NULL;
	oldent = NULL;

	while (newindex < to->num_entities || oldindex < from_num_entities)
	{
		int oldnum, newnum;
		int bits;

		/* Reserve space for one complete delta, the terminator and
		 * ordinary sound or effect messages following the snapshot. */
		if (msg->cursize > msg->maxsize - 150)
		{
			/* CL_ParsePacketEntities implicitly copies the unmentioned
			 * old suffix. Keep exactly that history for the next delta,
			 * including pending removals, or stale entities can persist. */
			while (oldindex < from_num_entities)
			{
				entity_state_t *copy = &svs.client_entities[(to->first_entity +
					newindex++) % svs.num_client_entities];
				*copy = svs.client_entities[(from->first_entity +
					oldindex++) % svs.num_client_entities];
				copy->event = 0;
				VectorCopy(copy->origin, copy->old_origin);
			}
			/* The retained suffix can be longer than the new list.
			 * Never rewind past slots already overwritten while building. */
			svs.next_client_entities = Q_max(svs.next_client_entities,
				to->first_entity + newindex);
			sv_snapshot_truncated = true;
			break;
		}

		if (newindex >= to->num_entities)
		{
			newnum = 99999;
		}
		else
		{
			newent = &svs.client_entities[(to->first_entity +
					 newindex) % svs.num_client_entities];
			newnum = newent->number;
		}

		if (oldindex >= from_num_entities)
		{
			oldnum = 99999;
		}
		else
		{
			oldent = &svs.client_entities[(from->first_entity +
					 oldindex) % svs.num_client_entities];
			oldnum = oldent->number;
		}

		if (newnum == oldnum)
		{
			/* The decoder defaults old_origin to the baseline's origin.
			 * Preserve the player's actual previous pose when it differs,
			 * without sending it for every stationary player every tick. */
			MSG_WriteDeltaEntity(oldent, newent, msg,
					false, newnum <= maxclients->value &&
					!VectorCompare(newent->old_origin, oldent->origin));
			oldindex++;
			newindex++;
			continue;
		}

		if (newnum < oldnum)
		{
			/* this is a new entity, send it from the baseline */
			MSG_WriteDeltaEntity(
				(newnum < sv.numbaselines) ? &sv.baselines[newnum] : NULL,
				newent, msg, true, true);

			newindex++;
			continue;
		}

		if (newnum > oldnum)
		{
			/* the old entity isn't present in the new message */
			bits = U_REMOVE;

			if (oldnum >= 256)
			{
				bits |= U_NUMBER16 | U_MOREBITS1;
			}

			MSG_WriteByte(msg, bits & 255);

			if (bits & 0x0000ff00)
			{
				MSG_WriteByte(msg, (bits >> 8) & 255);
			}

			if (bits & U_NUMBER16)
			{
				MSG_WriteShort(msg, oldnum);
			}
			else
			{
				MSG_WriteByte(msg, oldnum);
			}

			oldindex++;
			continue;
		}
	}

	to->num_entities = newindex;

	MSG_WriteShort(msg, 0);
}

static void
SV_WritePlayerstateToClient(client_frame_t *from, client_frame_t *to,
		sizebuf_t *msg)
{
	int i;
	int pflags;
	player_state_t *ps, *ops;
	player_state_t dummy;
	uint64_t statbits;

	ps = &to->ps;

	if (!from)
	{
		memset(&dummy, 0, sizeof(dummy));
		ops = &dummy;
	}
	else
	{
		ops = &from->ps;
	}

	/* determine what needs to be sent */
	pflags = 0;

	if (ps->pmove.pm_type != ops->pmove.pm_type)
	{
		pflags |= PS_M_TYPE;
	}

	if ((ps->pmove.origin[0] != ops->pmove.origin[0]) ||
		(ps->pmove.origin[1] != ops->pmove.origin[1]) ||
		(ps->pmove.origin[2] != ops->pmove.origin[2]))
	{
		pflags |= PS_M_ORIGIN;
	}

	if ((ps->pmove.velocity[0] != ops->pmove.velocity[0]) ||
		(ps->pmove.velocity[1] != ops->pmove.velocity[1]) ||
		(ps->pmove.velocity[2] != ops->pmove.velocity[2]))
	{
		pflags |= PS_M_VELOCITY;
	}

	if (ps->pmove.pm_time != ops->pmove.pm_time)
	{
		pflags |= PS_M_TIME;
	}

	if (ps->pmove.pm_flags != ops->pmove.pm_flags)
	{
		pflags |= PS_M_FLAGS;
	}

	if (ps->pmove.gravity != ops->pmove.gravity)
	{
		pflags |= PS_M_GRAVITY;
	}

	if ((ps->pmove.delta_angles[0] != ops->pmove.delta_angles[0]) ||
		(ps->pmove.delta_angles[1] != ops->pmove.delta_angles[1]) ||
		(ps->pmove.delta_angles[2] != ops->pmove.delta_angles[2]))
	{
		pflags |= PS_M_DELTA_ANGLES;
	}

	if ((ps->viewoffset[0] != ops->viewoffset[0]) ||
		(ps->viewoffset[1] != ops->viewoffset[1]) ||
		(ps->viewoffset[2] != ops->viewoffset[2]))
	{
		pflags |= PS_VIEWOFFSET;
	}

	if ((ps->viewangles[0] != ops->viewangles[0]) ||
		(ps->viewangles[1] != ops->viewangles[1]) ||
		(ps->viewangles[2] != ops->viewangles[2]))
	{
		pflags |= PS_VIEWANGLES;
	}

	if ((ps->kick_angles[0] != ops->kick_angles[0]) ||
		(ps->kick_angles[1] != ops->kick_angles[1]) ||
		(ps->kick_angles[2] != ops->kick_angles[2]))
	{
		pflags |= PS_KICKANGLES;
	}

	if ((ps->blend[0] != ops->blend[0]) ||
		(ps->blend[1] != ops->blend[1]) ||
		(ps->blend[2] != ops->blend[2]) ||
		(ps->blend[3] != ops->blend[3]))
	{
		pflags |= PS_BLEND;
	}

	if (ps->fov != ops->fov)
	{
		pflags |= PS_FOV;
	}

	if (ps->rdflags != ops->rdflags)
	{
		pflags |= PS_RDFLAGS;
	}

	if ((ps->gunframe != ops->gunframe) ||
		/* added so weapon angle/offset update during pauseframes */
		(ps->gunoffset[0] != ops->gunoffset[0]) ||
		(ps->gunoffset[1] != ops->gunoffset[1]) ||
		(ps->gunoffset[2] != ops->gunoffset[2]) ||

		(ps->gunangles[0] != ops->gunangles[0]) ||
		(ps->gunangles[1] != ops->gunangles[1]) ||
		(ps->gunangles[2] != ops->gunangles[2]))
	{
		pflags |= PS_WEAPONFRAME;
	}

	pflags |= PS_WEAPONINDEX;

	/* write it */
	MSG_WriteByte(msg, svc_playerinfo);
	MSG_WriteShort(msg, pflags);

	/* write the pmove_state_t */
	if (pflags & PS_M_TYPE)
	{
		MSG_WriteByte(msg, ps->pmove.pm_type);
	}

	if (pflags & PS_M_ORIGIN)
	{
		MSG_WriteShort(msg, ps->pmove.origin[0]);
		MSG_WriteShort(msg, ps->pmove.origin[1]);
		MSG_WriteShort(msg, ps->pmove.origin[2]);
	}

	if (pflags & PS_M_VELOCITY)
	{
		MSG_WriteShort(msg, ps->pmove.velocity[0]);
		MSG_WriteShort(msg, ps->pmove.velocity[1]);
		MSG_WriteShort(msg, ps->pmove.velocity[2]);
	}

	if (pflags & PS_M_TIME)
	{
		MSG_WriteByte(msg, ps->pmove.pm_time);
	}

	if (pflags & PS_M_FLAGS)
	{
		MSG_WriteShort(msg, ps->pmove.pm_flags);
	}

	if (pflags & PS_M_GRAVITY)
	{
		MSG_WriteShort(msg, ps->pmove.gravity);
	}

	if (pflags & PS_M_DELTA_ANGLES)
	{
		MSG_WriteShort(msg, ps->pmove.delta_angles[0]);
		MSG_WriteShort(msg, ps->pmove.delta_angles[1]);
		MSG_WriteShort(msg, ps->pmove.delta_angles[2]);
	}

	/* write the rest of the player_state_t */
	if (pflags & PS_VIEWOFFSET)
	{
		MSG_WriteChar(msg, ps->viewoffset[0] * 4);
		MSG_WriteChar(msg, ps->viewoffset[1] * 4);
		MSG_WriteChar(msg, ps->viewoffset[2] * 4);
	}

	if (pflags & PS_VIEWANGLES)
	{
		MSG_WriteAngle16(msg, ps->viewangles[0]);
		MSG_WriteAngle16(msg, ps->viewangles[1]);
		MSG_WriteAngle16(msg, ps->viewangles[2]);
	}

	if (pflags & PS_KICKANGLES)
	{
		MSG_WriteChar(msg, ps->kick_angles[0] * 4);
		MSG_WriteChar(msg, ps->kick_angles[1] * 4);
		MSG_WriteChar(msg, ps->kick_angles[2] * 4);
	}

	if (pflags & PS_WEAPONINDEX)
	{
		MSG_WriteByte(msg, ps->gunindex);
	}

	if (pflags & PS_WEAPONFRAME)
	{
		MSG_WriteByte(msg, ps->gunframe);
		MSG_WriteChar(msg, ps->gunoffset[0] * 4);
		MSG_WriteChar(msg, ps->gunoffset[1] * 4);
		MSG_WriteChar(msg, ps->gunoffset[2] * 4);
		MSG_WriteChar(msg, ps->gunangles[0] * 4);
		MSG_WriteChar(msg, ps->gunangles[1] * 4);
		MSG_WriteChar(msg, ps->gunangles[2] * 4);
	}

	if (pflags & PS_BLEND)
	{
		MSG_WriteByte(msg, ps->blend[0] * 255);
		MSG_WriteByte(msg, ps->blend[1] * 255);
		MSG_WriteByte(msg, ps->blend[2] * 255);
		MSG_WriteByte(msg, ps->blend[3] * 255);
	}

	if (pflags & PS_FOV)
	{
		MSG_WriteByte(msg, ps->fov);
	}

	if (pflags & PS_RDFLAGS)
	{
		MSG_WriteByte(msg, ps->rdflags);
	}

	/* send stats */
	statbits = 0;

	for (i = 0; i < MAX_STATS; i++)
	{
		if (ps->stats[i] != ops->stats[i])
		{
			statbits |= UINT64_C(1) << i;
		}
	}

	MSG_WriteLong(msg, (int)(uint32_t)statbits);
	MSG_WriteLong(msg, (int)(uint32_t)(statbits >> 32));

	for (i = 0; i < MAX_STATS; i++)
	{
		if (statbits & (UINT64_C(1) << i))
		{
			MSG_WriteShort(msg, ps->stats[i]);
		}
	}
}

void
SV_WriteFrameToClient(client_t *client, sizebuf_t *msg)
{
	client_frame_t *frame, *oldframe;
	int lastframe;
	int framenum = SV_ClientFrame(client);

	/* this is the frame we are creating */
	frame = &client->frames[framenum & UPDATE_MASK];

	if (client->lastframe <= 0 || client->lastframe >= framenum)
	{
		/* client is asking for a retransmit */
		oldframe = NULL;
		lastframe = -1;
	}
	else if (framenum - client->lastframe >= (UPDATE_BACKUP - 3) ||
		svs.next_client_entities - client->frames[client->lastframe & UPDATE_MASK].first_entity
			>= svs.num_client_entities)
	{
		/* The frame or its shared entity history has expired. Slower
		 * clients can outlive the ring when other clients run at 40 Hz. */
		oldframe = NULL;
		lastframe = -1;
	}
	else
	{
		/* we have a valid message to delta from */
		oldframe = &client->frames[client->lastframe & UPDATE_MASK];
		lastframe = client->lastframe;
	}

	MSG_WriteByte(msg, svc_frame);
	MSG_WriteLong(msg, framenum);
	MSG_WriteLong(msg, lastframe); /* what we are delta'ing from */
	MSG_WriteByte(msg, client->surpressCount); /* rate dropped packets */
	client->surpressCount = 0;

	/* send over the areabits */
	MSG_WriteByte(msg, frame->areabytes);
	SZ_Write(msg, frame->areabits, frame->areabytes);

	/* delta encode the playerstate */
	SV_WritePlayerstateToClient(oldframe, frame, msg);

	/* delta encode the entities */
	SV_EmitPacketEntities(oldframe, frame, msg);
}

/*
 * The client will interpolate the view position,
 * so we can't use a single PVS point
 */
static void
SV_FatPVS(vec3_t org, qboolean merge)
{
	int leafs[64];
	int i, j, count;
	// DG: used to be called "longs" and long was used which isn't really correct on 64bit
	int32_t numInt32s;
	byte *src;
	vec3_t mins, maxs;

	for (i = 0; i < 3; i++)
	{
		mins[i] = org[i] - 8;
		maxs[i] = org[i] + 8;
	}

	count = CM_BoxLeafnums(mins, maxs, leafs, 64, NULL);

	if (count < 1)
	{
		Com_Error(ERR_FATAL, "SV_FatPVS: count < 1");
	}

	numInt32s = (CM_NumClusters() + 31) >> 5;

	/* convert leafs to clusters */
	for (i = 0; i < count; i++)
	{
		leafs[i] = CM_LeafCluster(leafs[i]);
	}

	if (!merge)
	{
		memcpy(fatpvs, CM_ClusterPVS(leafs[0]), numInt32s << 2);
	}

	/* or in all the other leaf bits */
	for (i = merge ? 0 : 1; i < count; i++)
	{
		for (j = 0; j < i; j++)
		{
			if (leafs[i] == leafs[j])
			{
				break;
			}
		}

		if (j != i)
		{
			continue; /* already have the cluster we want */
		}

		src = CM_ClusterPVS(leafs[i]);

		for (j = 0; j < numInt32s; j++)
		{
			((int32_t *)fatpvs)[j] |= ((int32_t *)src)[j];
		}
	}
}

/*
 * Decides which entities are going to be visible to the client, and
 * copies off the playerstat and areabits.
 */
/*
 * The entity's event as this client should see it: the current one, or for a
 * client sent every Nth frame, the latest one from the frames it skipped.
 */
static qboolean
SV_EventSkipped(const client_t *client, int frame)
{
	int span = client->frame_div * (1 + client->surpressCount);
	return frame > 0 && frame > sv.framenum - span && frame < sv.framenum;
}

static int
SV_PendingEvent(const client_t *client, int e, const edict_t *ent)
{
	if (ent->s.event || (client->frame_div <= 1 && !client->surpressCount))
	{
		return ent->s.event;
	}

	return SV_EventSkipped(client, sv.event_frame[e]) ? sv.event_value[e] : 0;
}

/* Events of the frames this client skipped that the one it gets replaces
 * (an entity can send one event per snapshot). */
static int
SV_LostEvents(const client_t *client, int e, const edict_t *ent)
{
	int count;

	if (client->frame_div <= 1 && !client->surpressCount)
	{
		return 0;
	}

	count = (ent->s.event != 0) + SV_EventSkipped(client, sv.event_frame[e]) +
		SV_EventSkipped(client, sv.event_prev_frame[e]);
	return count > 1 ? count - 1 : 0;
}

/* Seated players are hidden. Their hull carries the driver's client number
 * in skinnum, so reveal the occupied vehicle instead of the hidden body. */
static qboolean
SV_SurvivorTarget(const edict_t *ent)
{
	if (ent->client)
		return (ent->s.renderfx & RF_PP_SURVIVOR) != 0;

	int driver = ent->s.skinnum;
	if (!(ent->s.renderfx & RF_PP_PLAYER_COLOR) || driver < 0 ||
		driver >= maxclients->value || driver + 1 >= ge->num_edicts)
		return false;
	const edict_t *pilot = EDICT_NUM(driver + 1);
	if (!pilot->client || !(pilot->svflags & SVF_NOCLIENT) ||
		!(pilot->s.renderfx & RF_PP_SURVIVOR))
		return false;
	const player_state_t *ps = &pilot->client->ps;
	return ps->pmove.pm_type == PM_VEHICLE || PP_HelicopterPilot(ps);
}

void
SV_BuildClientFrame(client_t *client)
{
	int e, i;
	int event;
	vec3_t org;
	vec3_t vehicle_anchor;
	edict_t *ent;
	edict_t *clent;
	client_frame_t *frame;
	entity_state_t *state;
	int l;
	int clientarea, clientcluster;
	int leafnum;
	int vehicle_entity = 0;
	byte *clientphs;
	byte *bitvector;

	clent = CL_EDICT(client);

	if (!clent->client)
	{
		return; /* not in game yet */
	}

	/* this is the frame we are creating */
	frame = &client->frames[SV_ClientFrame(client) & UPDATE_MASK];

	frame->senttime = svs.realtime; /* save it for ping calc later */

	/* find the client's PVS */
	for (i = 0; i < 3; i++)
	{
		org[i] = clent->client->ps.pmove.origin[i] * 0.125 +
				 clent->client->ps.viewoffset[i];
	}

	/* The camera boom extends beyond the signed viewoffset in the wire state.
	 * Include visibility at both the camera and its anchor at the vehicle. */
	const player_state_t *ps = &clent->client->ps;
	const qboolean senses = (clent->s.renderfx & RF_PP_INFECTED) && PP_UnnaturalSenses(ps->stats);
	const int thermal = PP_ThermalRange(ps->stats);
	int thermal_left = 12;
	if (ps->pmove.pm_type == PM_VEHICLE && ps->stats[STAT_VEHICLE_ENTITY] > 0 &&
		ps->stats[STAT_VEHICLE_ENTITY] < ge->num_edicts)
	{
		vec3_t hull, camera_end;
		vec3_t mins = {-PP_VEHICLE_CAMERA_RADIUS, -PP_VEHICLE_CAMERA_RADIUS, -PP_VEHICLE_CAMERA_RADIUS};
		vec3_t maxs = {PP_VEHICLE_CAMERA_RADIUS, PP_VEHICLE_CAMERA_RADIUS, PP_VEHICLE_CAMERA_RADIUS};

		vehicle_entity = ps->stats[STAT_VEHICLE_ENTITY];
		for (i = 0; i < 3; i++)
		{
			hull[i] = ps->pmove.origin[i] * 0.125f;
		}
		PP_GroundVehicleCameraPoints(hull, ps->viewangles[YAW],
			ps->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER, vehicle_anchor, camera_end);
		trace_t trace = SV_Trace(vehicle_anchor, mins, maxs, camera_end, EDICT_NUM(vehicle_entity),
			MASK_SOLID);
		VectorCopy(trace.endpos, org);
	}

	leafnum = CM_PointLeafnum(org);
	clientarea = CM_LeafArea(leafnum);
	clientcluster = CM_LeafCluster(leafnum);

	/* calculate the visible areas */
	frame->areabytes = CM_WriteAreaBits(frame->areabits, clientarea);

	/* grab the current player_state_t */
	frame->ps = clent->client->ps;

	SV_FatPVS(org, false);
	if (vehicle_entity)
	{
		SV_FatPVS(vehicle_anchor, true);
	}
	else if ((clent->svflags & SVF_NOCLIENT) && PP_HelicopterPilot(ps))
	{
		/* Include the hull as well as the pilot's eye above it. */
		SV_FatPVS(clent->s.origin, true);
	}
	clientphs = CM_ClusterPHS(clientcluster);

	/* build up the list of visible entities */
	frame->num_entities = 0;
	frame->first_entity = svs.next_client_entities;

	for (e = 1; e < ge->num_edicts; e++)
	{
		ent = EDICT_NUM(e);

		/* ignore ents without visible models */
		if (ent->svflags & SVF_NOCLIENT)
		{
			continue;
		}

		/* ignore ents without visible models unless they have an effect */
		event = SV_PendingEvent(client, e, ent);
		if (!ent->s.modelindex && !ent->s.effects &&
			!ent->s.sound && !event)
		{
			continue;
		}

		/* A mutation reveals individual targets through walls and closed
		 * doors. Never expand the viewer's area bits or the PVS itself. */
		qboolean highlight = senses && SV_SurvivorTarget(ent);
		if (thermal && thermal_left && (ent->svflags & SVF_THERMAL_TARGET) &&
			(ent->svflags & SVF_MONSTER) && !(ent->svflags & SVF_DEADMONSTER) &&
			(ent->s.renderfx & RF_PP_ENEMY_COLOR) && ent->s.modelindex)
		{
			vec3_t delta;
			VectorSubtract(ent->s.origin, org, delta);
			if (VectorLengthSquared(delta) <= thermal * thermal)
			{
				highlight = true;
				thermal_left--;
			}
		}
		if (ent != clent && !highlight)
		{
			/* check area */
			if (!CM_AreasConnected(clientarea, ent->areanum))
			{
				/* doors can legally straddle two areas,
				   so we may need to check another one */
				if (!ent->areanum2 ||
					!CM_AreasConnected(clientarea, ent->areanum2))
				{
					continue; /* blocked by a door */
				}
			}

			/* beams just check one point for PHS */
			if (ent->s.renderfx & RF_BEAM)
			{
				l = ent->clusternums[0];

				if (!(clientphs[l >> 3] & (1 << (l & 7))))
				{
					continue;
				}
			}
			else
			{
				bitvector = fatpvs;

				if (ent->num_clusters == -1)
				{
					/* too many leafs for individual check, go by headnode */
					if (!CM_HeadnodeVisible(ent->headnode, bitvector))
					{
						continue;
					}
				}
				else
				{
					/* check individual leafs */
					for (i = 0; i < ent->num_clusters; i++)
					{
						l = ent->clusternums[i];

						if (bitvector[l >> 3] & (1 << (l & 7)))
						{
							break;
						}
					}

					if (i == ent->num_clusters)
					{
						continue; /* not visible */
					}
				}

				if (!ent->s.modelindex)
				{
					/* don't send sounds if they
					   will be attenuated away */
					vec3_t delta;
					float len;

					VectorSubtract(org, ent->s.origin, delta);
					len = VectorLength(delta);

					if (len > 400)
					{
						continue;
					}
				}
			}
		}

		/* add it to the circular client_entities array */
		state = &svs.client_entities[svs.next_client_entities %
				svs.num_client_entities];

		if (ent->s.number != e)
		{
			Com_DPrintf("FIXING ENT->S.NUMBER!!!\n");
			ent->s.number = e;
		}

		*state = ent->s;
		if (highlight)
			state->renderfx |= RF_PP_SURVIVOR;
		else
			state->renderfx &= ~RF_PP_SURVIVOR;
		state->event = event;
		client->net_events += event != 0;
		client->net_events_lost += SV_LostEvents(client, e, ent);

		/* don't mark players missiles as solid */
		if (ent->owner == clent)
		{
			state->solid = 0;
		}

		svs.next_client_entities++;
		frame->num_entities++;
	}
}

/*
 * Save everything in the world out without deltas.
 * Used for recording footage for merged or assembled demos
 */
void
SV_RecordDemoMessage(void)
{
	int e;
	edict_t *ent;
	entity_state_t nostate;
	sizebuf_t buf;
	byte buf_data[32768];
	int len;

	static client_t demo; /* only its frame_div is used */

	if (!svs.demofile)
	{
		return;
	}

	/* server demos are 10 Hz whatever the server runs at */
	demo.frame_div = sv.fps > 10 ? sv.fps / 10 : 1;
	if (!SV_ClientSnapshotDue(&demo))
	{
		return;
	}

	memset(&nostate, 0, sizeof(nostate));
	SZ_Init(&buf, buf_data, sizeof(buf_data));

	/* write a frame message that doesn't
	   contain a player_state_t */
	MSG_WriteByte(&buf, svc_frame);
	MSG_WriteLong(&buf, SV_ClientFrame(&demo));

	MSG_WriteByte(&buf, svc_packetentities);

	e = 1;
	ent = EDICT_NUM(e);

	while (e < ge->num_edicts)
	{
		/* ignore ents without visible models unless they have an effect */
		int event = SV_PendingEvent(&demo, e, ent);

		if (ent->inuse && ent->s.number &&
			(ent->s.modelindex || ent->s.effects || ent->s.sound ||
			 event) && !(ent->svflags & SVF_NOCLIENT))
		{
			entity_state_t state = ent->s;

			state.event = event;
			MSG_WriteDeltaEntity(&nostate, &state, &buf, false, true);
		}

		e++;
		ent = EDICT_NUM(e);
	}

	MSG_WriteShort(&buf, 0); /* end of packetentities */

	/* now add the accumulated multicast information */
	SZ_Write(&buf, svs.demo_multicast.data, svs.demo_multicast.cursize);
	SZ_Clear(&svs.demo_multicast);

	/* now write the entire message to the file, prefixed by the length */
	len = LittleLong(buf.cursize);
	fwrite(&len, 4, 1, svs.demofile);
	fwrite(buf.data, buf.cursize, 1, svs.demofile);
}

