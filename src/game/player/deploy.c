/*
 * Plastic Platoon deployments and mission radios.
 * Distributed under the GNU General Public License, version 2 or later.
 */

#include "../header/local.h"

#define MOUNT_RANGE 68.0f
#define VEHICLE_IDLE_TIME 45.0f

void
DM_DeployPrecache(void)
{
	if (!deathmatch->value)
	{
		return;
	}

	PrecacheItem(FindItemByClassname("weapon_chaingun"));
	gi.modelindex(PP_MOUNT_MODEL);
	gi.modelindex("models/monsters/plastic_tank/hull.md2");
	gi.modelindex("models/monsters/plastic_tank/turret.md2");
	gi.modelindex("models/monsters/plastic_helicopter/body.md2");
	gi.modelindex("models/monsters/plastic_helicopter/main_rotor.md2");
	gi.modelindex("models/monsters/plastic_helicopter/tail_rotor.md2");
	gi.modelindex("models/objects/rocket/tris.md2");
	gi.modelindex("models/objects/grenade/tris.md2");
	gi.modelindex("models/objects/mortar/tris.md2");
	gi.soundindex("weapons/mortar_whistle.wav");
	gi.soundindex("weapons/machgf1b.wav");
	gi.soundindex("weapons/rocklf1a.wav");
	gi.soundindex("weapons/rockfly.wav");
	gi.soundindex("weapons/rocklr1b.wav");
	gi.soundindex("bosshovr/bhvengn1.wav");
	gi.soundindex("bosshovr/bhvdeth1.wav");
}

/* The vehicle factories also allocate a turret or two rotors. Check all
 * slots first so a crowded map can decline a deployment without an error. */
static qboolean
DM_HasEntitySpace(int needed)
{
	int available = game.maxentities - globals.num_edicts;

	for (int i = game.maxclients + BODY_QUEUE_SIZE + 1;
		available < needed && i < globals.num_edicts; ++i)
	{
		available += !g_edicts[i].inuse;
	}
	return available >= needed;
}

/* Try the aim direction first, then nearby angles. The entire hull must
 * fit, including the player still standing next to it. */
static qboolean
DM_FindPad(edict_t *player, int ultimate, vec3_t point)
{
	static const int angles[] = {0, -30, 30, -60, 60};
	vec3_t mins, maxs, eye;
	float distance;

	if (ultimate == ULT_HELICOPTER)
	{
		VectorSet(mins, -66, -66, -30);
		/* Leave headroom for the rotor above the collision hull. */
		VectorSet(maxs, 66, 66, 50);
		distance = 102;
	}
	else if (ultimate == ULT_BATTLE_TANK)
	{
		VectorSet(mins, -56, -56, -24);
		VectorSet(maxs, 56, 56, 48);
		distance = 98;
	}
	else
	{
		VectorSet(mins, -16, -16, -15);
		VectorSet(maxs, 16, 16, 26);
		distance = 48;
	}

	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	for (size_t i = 0; i < ARRLEN(angles); i++)
	{
		vec3_t yaw = {0, player->client->v_angle[YAW] + angles[i], 0};
		vec3_t dir, start, end;
		trace_t tr;

		AngleVectors(yaw, dir, NULL, NULL);
		VectorMA(player->s.origin, distance, dir, start);
		start[2] += player->mins[2] - mins[2] + 16;
		VectorCopy(start, end);
		end[2] -= 40;
		tr = gi.trace(start, mins, maxs, end, NULL, MASK_PLAYERSOLID | MASK_MONSTERSOLID);
		if (tr.startsolid || tr.allsolid || tr.fraction == 1 || tr.plane.normal[2] < .8f ||
			tr.ent != g_edicts || (tr.surface && (tr.surface->flags & SURF_SKY)))
		{
			continue;
		}
		VectorCopy(tr.endpos, point);
		tr = gi.trace(eye, NULL, NULL, point, player, MASK_PLAYERSOLID);
		if (!tr.startsolid && tr.fraction == 1 &&
			!(gi.pointcontents(point) & (CONTENTS_SLIME | CONTENTS_LAVA)))
		{
			return true;
		}
	}
	return false;
}

/* Only unclaimed deployments time out. A parked vehicle keeps its fuel.
 * Keep prethink for owner tracking. */
void
DM_VehicleLifetime(edict_t *vehicle)
{
	if (vehicle->deadflag)
	{
		vehicle->prethink = NULL;
	}
	else if (!vehicle->activator && !vehicle->vehicle_expires &&
		level.time >= vehicle->touch_debounce_time)
	{
		vehicle->think = G_FreeEdict;
		vehicle->nextthink = level.time;
	}
}

void
DM_LeaveMount(edict_t *player)
{
	gclient_t *client = player->client;
	edict_t *mount = client->dm_mount;

	if (!mount)
	{
		return;
	}
	if (mount->inuse && mount->activator == player)
	{
		mount->activator = NULL;
	}
	client->dm_mount = NULL;
	client->ps.stats[STAT_DM_MOUNT] = 0;
	for (int i = 0; i < 3; i++)
		client->ps.pmove.origin[i] = player->s.origin[i] * 8;
	VectorSet(client->ps.viewoffset, 0, 0, player->viewheight);
	client->ps.pmove.pm_flags &= ~PMF_NO_PREDICTION;
	client->ps.gunindex = client->pers.weapon && client->pers.weapon->view_model ?
		gi.modelindex(client->pers.weapon->view_model) : 0;
	client->ps.gunframe = client->dm_gunframe;
	player->s.modelindex2 = client->dm_weapon_model;
	client->latched_buttons = 0;
}

void
DM_ExpireMount(edict_t *mount)
{
	if (mount->activator && mount->activator->client &&
		mount->activator->client->dm_mount == mount)
	{
		DM_LeaveMount(mount->activator);
	}
	G_FreeEdict(mount);
}

edict_t *
DM_NearbyMount(edict_t *player)
{
	edict_t *mount = NULL, *nearest = NULL;
	float best = MOUNT_RANGE;
	vec3_t eye;

	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	while ((mount = G_Find(mount, FOFS(classname), "dm_mounted")))
	{
		vec3_t delta;
		trace_t tr;
		float distance;

		VectorSubtract(mount->s.origin, player->s.origin, delta);
		distance = VectorLength(delta);
		if (mount->activator || mount->nextthink <= level.time || distance >= best)
		{
			continue;
		}
		tr = gi.trace(eye, NULL, NULL, mount->s.origin, player, MASK_PLAYERSOLID);
		if (!tr.startsolid && tr.fraction == 1)
		{
			nearest = mount;
			best = distance;
		}
	}
	return nearest;
}

/* The stand stays on the floor. Only the weapon and the operator's
 * viewpoint rotate around the swivel, leaving the player hull in place. */
void
DM_MountView(edict_t *player)
{
	gclient_t *client = player->client;
	edict_t *mount = client->dm_mount;
	vec3_t pivot, end, mins, maxs;
	float r = PP_MOUNT_CAMERA_RADIUS;

	PP_MountPivot(mount->s.origin, pivot);
	PP_MountCameraPoint(pivot, client->v_angle, end);
	VectorSet(mins, -r, -r, -r);
	VectorSet(maxs, r, r, r);
	trace_t tr = gi.trace(pivot, mins, maxs, end, player, MASK_SOLID);
	for (int i = 0; i < 3; i++)
		client->ps.pmove.origin[i] = pivot[i] * 8;
	VectorSubtract(tr.endpos, pivot, client->ps.viewoffset);
	VectorClear(client->ps.kick_angles);
	client->ps.stats[STAT_DM_MOUNT] = mount - g_edicts;
	client->ps.gunindex = 0;
}

/* count is the next allowed firing tick. Recover on the same clock even
 * if the station was empty or received several commands in one tick. */
float
DM_MountBloom(const edict_t *mount)
{
	const pp_hitscan_params_t *params = &PP_Weapon_GetParams(WEAP_PP_M60)->hitscan;
	int ticks = level.framenum + 1 - mount->count;
	return fmaxf(0, mount->mount_bloom - ticks * FRAMETIME * params->bloom_recover_rate);
}

static void
DM_MountFire(edict_t *player, edict_t *mount)
{
	const pp_weapon_params_t *m60 = PP_Weapon_GetParams(WEAP_PP_M60);
	float bloom = DM_MountBloom(mount);
	float spread = m60->hitscan.spread_base * m60->bracing.spread_ads * (1.0f + bloom);
	vec3_t pivot, eye, forward, target;
	int shots;

	/* Like the handheld M60, all rounds in a tick share the opening
	 * spread, then each adds bloom for the next tick. */
	mount->count = level.framenum + 1;
	mount->speed += m60->hitscan.rate_rps * FRAMETIME;
	shots = Q_min((int)mount->speed, 64);
	mount->speed -= shots;
	mount->mount_bloom = fminf(m60->hitscan.bloom_max, bloom + shots * m60->hitscan.bloom_per_shot);
	if (!shots)
	{
		return;
	}

	player->client->spawn_protect_framenum = 0;
	/* Resolve the crosshair from the camera, then fire from the swivel
	 * so the barrel cannot reach through cover. */
	PP_MountPivot(mount->s.origin, pivot);
	VectorAdd(pivot, player->client->ps.viewoffset, eye);
	AngleVectors(mount->s.angles, forward, NULL, NULL);
	VectorMA(eye, 8192, forward, target);
	trace_t aim = gi.trace(eye, NULL, NULL, target, player, MASK_SHOT);
	VectorSubtract(aim.endpos, pivot, target);
	if (DotProduct(target, forward) > 0)
		VectorNormalize2(target, forward);
	for (int i = 0; i < shots; i++)
	{
		fire_mounted_bullet(player, player, pivot, forward, m60->hitscan.damage, 2,
			DEFAULT_BULLET_HSPREAD * spread, DEFAULT_BULLET_VSPREAD * spread, MOD_CHAINGUN);
	}
	gi.WriteByte(svc_muzzleflash);
	gi.WriteShort(mount - g_edicts);
	gi.WriteByte(MZ_CHAINGUN1 + Q_min(shots, 3) - 1);
	gi.multicast(pivot, MULTICAST_PVS);
}

qboolean
DM_MountedThink(edict_t *player, usercmd_t *cmd)
{
	gclient_t *client = player->client;
	edict_t *mount = client->dm_mount;
	qboolean use = (cmd->buttons & BUTTON_USE) && !(client->buttons & BUTTON_USE);

	if (!deathmatch->value || (!mount && !use))
	{
		return false;
	}
	if (player->health <= 0 || player->deadflag || client->resp.spectator ||
		player->movetype != MOVETYPE_WALK || !player->groundentity || client->grenade_time ||
		(client->ps.pmove.pm_flags & (PMF_ON_LADDER | PMF_GRAPPLING)))
	{
		DM_LeaveMount(player);
		return false;
	}
	if (!mount)
	{
		mount = DM_NearbyMount(player);
		if (!mount)
		{
			return false;
		}
		client->dm_mount = mount;
		mount->activator = player;
		client->dm_gunframe = client->ps.gunframe;
		client->dm_weapon_model = player->s.modelindex2;
		player->s.modelindex2 = 0;
		client->ps.pmove.pm_flags |= PMF_NO_PREDICTION;
		client->ps.gunframe = 0;
		client->weapon_sound = 0;
		PP_AimAssist_ResetClient(player);
		use = false;
	}
	client->oldbuttons = client->buttons;
	client->buttons = cmd->buttons;
	client->latched_buttons = 0;
	vec3_t delta;
	VectorSubtract(player->s.origin, mount->s.origin, delta);
	if (use || !mount->inuse || mount->activator != player || level.time >= mount->nextthink ||
		VectorLengthSquared(delta) > MOUNT_RANGE * MOUNT_RANGE)
	{
		DM_LeaveMount(player);
		return true;
	}

	VectorClear(player->velocity);
	for (int i = 0; i < 3; i++)
	{
		client->resp.cmd_angles[i] = SHORT2ANGLE(cmd->angles[i]);
		client->v_angle[i] = SHORT2ANGLE((short)(cmd->angles[i] + client->ps.pmove.delta_angles[i]));
	}
	client->v_angle[PITCH] = Q_clamp(client->v_angle[PITCH], -89, 89);
	client->v_angle[ROLL] = 0;
	VectorCopy(client->v_angle, client->ps.viewangles);
	VectorCopy(client->v_angle, mount->s.angles);
	DM_MountView(player);
	if ((cmd->buttons & BUTTON_ATTACK) && level.framenum >= mount->count)
	{
		DM_MountFire(player, mount);
	}
	return true;
}

/* The sight, the bot's friendly-fire check and the actual pass use the
 * same line of impact points. The center must have a floor. Trace out
 * from it so a pass cannot continue on the far side of a wall. */
int
DM_AirTargets(edict_t *player, const vec3_t angles, vec3_t center, vec3_t points[AIR_MAX_BOMBS])
{
	const pp_airstrike_params_t *strike = &PP_Weapon_GetParams(WEAP_PP_AIRSTRIKE_MARKER)->airstrike;
	vec3_t eye, forward, right, above;
	int count = 0;
	int bombs = Q_min(strike->bombs_count, AIR_MAX_BOMBS);
	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	AngleVectors(angles, forward, right, NULL);
	if (!Mortar_FindTarget(player, eye, forward, center))
		return 0;

	VectorCopy(center, above);
	above[2] += 32;
	trace_t tr = gi.trace(center, NULL, NULL, above, player, MASK_SOLID);
	if (tr.startsolid || tr.fraction < 1)
		return 0;
	for (int i = 0; i < bombs; ++i)
	{
		vec3_t start, end;
		float offset = (i - (bombs - 1) * .5f) * strike->bomb_spacing_units;
		VectorMA(above, offset, right, start);
		tr = gi.trace(above, NULL, NULL, start, player, MASK_SOLID);
		if (tr.startsolid || tr.fraction < 1)
			continue;
		VectorCopy(start, end);
		end[2] -= 256;
		tr = gi.trace(start, NULL, NULL, end, player, MASK_SOLID);
		if (tr.startsolid || tr.fraction == 1 || tr.plane.normal[2] < .7f ||
			(tr.surface && (tr.surface->flags & SURF_SKY)))
			continue;
		VectorCopy(tr.endpos, points[count]);
		VectorCopy(tr.endpos, end);
		end[2] += 64;
		tr = gi.trace(points[count], NULL, NULL, end, player, MASK_SOLID);
		if (!tr.startsolid && tr.fraction == 1)
			++count;
	}
	return count;
}

static qboolean
LaunchAirPass(edict_t *player, vec3_t points[AIR_MAX_BOMBS], int count)
{
	const pp_airstrike_params_t *strike = &PP_Weapon_GetParams(WEAP_PP_AIRSTRIKE_MARKER)->airstrike;
	if (!DM_HasEntitySpace(count))
	{
		gi.centerprintf(player, "Air support busy. Try again.");
		return false;
	}
	for (int i = 0; i < count; ++i)
	{
		edict_t *bomb = G_SpawnOptional();
		if (!bomb) return i > 0;
		VectorCopy(points[i], bomb->s.origin);
		/* Give players time to see the warning, then sweep at five
		 * impacts per second. Adjacent damage radii overlap. */
		Mortar_StartStrike(bomb, player, strike->damage / 2, strike->radius * .6f,
			strike->telegraph_delay_sec + .8f + i * .2f, true);
	}
	gi.centerprintf(player, "Air support inbound");
	return true;
}

static qboolean
DM_AirSupport(edict_t *player)
{
	vec3_t center, points[AIR_MAX_BOMBS];
	int count = DM_AirTargets(player, player->client->v_angle, center, points);
	if (!count)
	{
		gi.centerprintf(player, "Aim at open ground");
		return false;
	}
	return LaunchAirPass(player, points, count);
}

/* QUAKED misc_platoon_radio (0 1 0) (-16 -16 -15) (16 16 16)
 * Origin 15 above the ground. move_origin is the strike area's center,
 * distance its radius and count the shared passes (default one). Target
 * to open the station and killtarget to close it. Repeated enables never
 * replenish a spent radio. The edict, including count, survives saves. */
#define RADIO_REACH 96

static qboolean
RadioInReach(edict_t *radio, edict_t *player)
{
	if (!radio->inuse || radio->use != Campaign_RadioUse || radio->solid != SOLID_TRIGGER ||
		radio->count <= 0 || !Coop_IsStanding(player) || level.intermissiontime)
		return false;

	gclient_t *cl = player->client;
	if (cl->tank || cl->jeep || !cl->ps.gunindex || cl->grenade_time ||
		(cl->ps.pmove.pm_flags & (PMF_ON_LADDER | PMF_GRAPPLING)) ||
		cl->ps.stats[STAT_GRAPPLE_FLIGHT] || cl->base.mode != BASE_IDLE)
		return false;

	vec3_t delta, eye;
	VectorSubtract(radio->s.origin, player->s.origin, delta);
	if (VectorLengthSquared(delta) > RADIO_REACH * RADIO_REACH)
		return false;
	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	trace_t tr = gi.trace(eye, NULL, NULL, radio->s.origin, player, MASK_SOLID);
	return !tr.startsolid && tr.fraction == 1;
}

void
Campaign_RadioTouch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
	if (!other->client || other->client->campaign_radio ||
		self->touch_debounce_time > level.time || !RadioInReach(self, other))
		return;
	self->touch_debounce_time = level.time + 4;
	gi.centerprintf(other, "Use field radio\nAir support x%d", self->count);
}

void
Campaign_RadioUse(edict_t *self, edict_t *other, edict_t *activator)
{
	if (!self->count || self->solid == SOLID_TRIGGER)
		return;
	self->solid = SOLID_TRIGGER;
	self->svflags &= ~SVF_NOCLIENT;
	gi.linkentity(self);
	gi.bprintf(PRINT_HIGH, "%s\n", self->message ? self->message : "Air support ready at the green radio.");
}

void
SP_misc_platoon_radio(edict_t *ent)
{
	if (!QM_Campaign() || st.distance <= 0 || !ent->targetname)
	{
		G_FreeEdict(ent);
		return;
	}
	gi.modelindex("models/objects/grenade/tris.md2");
	gi.modelindex("models/objects/mortar/tris.md2");
	gi.soundindex("weapons/mortar_whistle.wav");
	ent->s.modelindex = gi.modelindex(PP_MOUNT_MODEL);
	ent->s.modelindex2 = gi.modelindex(PP_RADIO_MODEL);
	ent->solid = SOLID_NOT;
	ent->svflags |= SVF_NOCLIENT;
	ent->count = Q_max(1, ent->count);
	ent->moveinfo.distance = st.distance;
	VectorSet(ent->mins, -RADIO_REACH, -RADIO_REACH, -RADIO_REACH);
	VectorSet(ent->maxs, RADIO_REACH, RADIO_REACH, RADIO_REACH);
	ent->touch = Campaign_RadioTouch;
	ent->use = Campaign_RadioUse;
	gi.linkentity(ent);
}

/* Reject the entire pass if even one blast can cross the authored boundary,
 * hit the squad, or land under cover. The designated area must exclude scripted
 * objectives. Also protect extraction volumes and friendly NPCs in the area. */
static int
RadioTargets(edict_t *player, edict_t *radio, vec3_t center, vec3_t points[AIR_MAX_BOMBS])
{
	int count = DM_AirTargets(player, player->client->v_angle, center, points);
	float radius = PP_Weapon_GetParams(WEAP_PP_AIRSTRIKE_MARKER)->airstrike.radius * .6f;
	for (int i = 0; i < count; ++i)
	{
		vec3_t delta;
		VectorSubtract(points[i], radio->move_origin, delta);
		if (VectorLength(delta) + radius > radio->moveinfo.distance ||
			!Mortar_ClearDrop(player, points[i]))
			return 0;
	}
	for (int j = 1; count && j < globals.num_edicts; ++j)
	{
		edict_t *other = &g_edicts[j];
		if (!other->inuse || (!other->client && !(other->monsterinfo.aiflags & AI_GOOD_GUY) &&
			!(other->s.renderfx & RF_PP_FRIENDLY_COLOR) &&
			(!other->classname || strcmp(other->classname, "trigger_platoon_extract"))))
			continue;
		if (other->client && (!other->client->pers.connected || other->client->resp.spectator))
			continue;
		for (int i = 0; i < count; ++i)
		{
			vec3_t delta;
			VectorSubtract(points[i], other->s.origin, delta);
			for (int axis = 0; axis < 3; ++axis)
				delta[axis] -= Q_clamp(delta[axis], other->mins[axis], other->maxs[axis]);
			if (VectorLength(delta) <= radius)
				return 0;
		}
	}
	return count;
}

qboolean
Campaign_RadioSight(edict_t *player, vec3_t start, vec3_t end, short *calls)
{
	int index = player->client->campaign_radio;
	vec3_t center, points[AIR_MAX_BOMBS];
	*calls = 0;
	if (index <= 0 || index >= globals.num_edicts || !RadioInReach(&g_edicts[index], player))
		return false;
	*calls = Q_min(g_edicts[index].count, 32767);
	int count = RadioTargets(player, &g_edicts[index], center, points);
	if (!count)
		return false;
	VectorCopy(points[0], start);
	VectorCopy(points[count - 1], end);
	return true;
}

void
Campaign_RadioInput(edict_t *player)
{
	gclient_t *cl = player->client;
	qboolean use = (cl->buttons & ~cl->oldbuttons & BUTTON_USE) != 0;
	qboolean fire = (cl->buttons & BUTTON_ATTACK) != 0;
	qboolean confirm = fire && !cl->radio_attack_held;

	/* Consume Fire through release even when a squadmate spends the call
	 * between the last preview and this command. */
	if (cl->campaign_radio || cl->radio_attack_held)
	{
		cl->radio_attack_held = fire;
		cl->buttons &= ~BUTTON_ATTACK;
		cl->latched_buttons &= ~BUTTON_ATTACK;
	}
	if (!cl->campaign_radio)
	{
		if (!use || fire || !QM_Campaign() || Coop_ReviveInReach(player))
			return;
		edict_t *radio = NULL;
		while ((radio = G_Find(radio, FOFS(classname), "misc_platoon_radio")))
		{
			if (!RadioInReach(radio, player))
				continue;
			cl->campaign_radio = radio - g_edicts;
			cl->latched_buttons &= ~BUTTON_USE;
			gi.centerprintf(player, "Air support x%d\nAim at open ground\nFire to call, Use to cancel", radio->count);
			break;
		}
		return;
	}
	int index = cl->campaign_radio;
	if (use || index <= 0 || index >= globals.num_edicts ||
		!RadioInReach(&g_edicts[index], player) || Coop_ReviveInReach(player))
	{
		cl->latched_buttons &= ~BUTTON_USE;
		cl->campaign_radio = 0;
		gi.centerprintf(player, "Radio closed");
		return;
	}
	if (!confirm)
		return;
	edict_t *radio = &g_edicts[index];
	vec3_t center, points[AIR_MAX_BOMBS];
	int count = RadioTargets(player, radio, center, points);
	if (!count)
	{
		gi.cprintf(player, PRINT_HIGH, "Unsafe pass. Aim into the open area.\n");
		return;
	}
	if (!LaunchAirPass(player, points, count))
		return;
	cl->campaign_radio = 0;
	if (!--radio->count)
	{
		radio->solid = SOLID_NOT;
		radio->svflags |= SVF_NOCLIENT;
		gi.linkentity(radio);
	}
	gi.bprintf(PRINT_HIGH, "Air support inbound. Clear the marked area!\n");
}

qboolean
DM_DeployUltimate(edict_t *player, int ultimate)
{
	vec3_t point;
	edict_t *item;

	if (ultimate == ULT_AIR_SUPPORT)
	{
		return DM_AirSupport(player);
	}
	if (DM_IsZombie(player))
		return false;
	if (ultimate != ULT_MOUNTED && ultimate != ULT_BATTLE_TANK && ultimate != ULT_HELICOPTER)
	{
		return false;
	}
	if (!DM_FindPad(player, ultimate, point))
	{
		gi.centerprintf(player, "Need open ground ahead");
		return false;
	}
	if (ultimate != ULT_MOUNTED)
	{
		for (int i = game.maxclients + 1; i < globals.num_edicts; i++)
		{
			edict_t *old = &g_edicts[i];
			if (old->inuse && old->prethink == DM_VehicleLifetime &&
				old->target_ent == player && !old->deadflag)
			{
				gi.centerprintf(player, "Vehicle already deployed");
				return false;
			}
		}
	}
	if (!DM_HasEntitySpace(ultimate == ULT_HELICOPTER ? 3 : ultimate == ULT_BATTLE_TANK ? 2 : 1))
	{
		gi.centerprintf(player, "Deployment busy. Try again.");
		return false;
	}

	item = G_Spawn();
	VectorCopy(point, item->s.origin);
	VectorCopy(point, item->s.old_origin);
	item->s.angles[YAW] = player->client->v_angle[YAW];
	item->target_ent = player;
	if (ultimate == ULT_MOUNTED)
	{
		item->classname = "dm_mounted";
		item->s.modelindex = gi.modelindex(PP_MOUNT_MODEL);
		item->s.modelindex2 = gi.modelindex(FindItemByClassname("weapon_chaingun")->world_model);
		item->s.renderfx = RF_GLOW | RF_PP_PLAYER_COLOR;
		item->s.skinnum = player - g_edicts - 1;
		item->think = DM_ExpireMount;
		item->nextthink = level.time + DM_ULT_DURATION;
		gi.linkentity(item);
		gi.centerprintf(player, "Mounted M60\nPress Use to operate or release");
		return true;
	}

	item->prethink = DM_VehicleLifetime;
	item->touch_debounce_time = level.time + VEHICLE_IDLE_TIME;
	if (ultimate == ULT_HELICOPTER)
	{
		item->classname = "vehicle_plastic_helicopter";
		item->health = 300;
		SP_vehicle_plastic_helicopter(item);
	}
	else
	{
		item->classname = "pp_vehicle_tank";
		item->health = 450;
		SP_pp_vehicle_tank(item);
	}
	return true;
}

void
DM_DeployDisconnect(edict_t *player)
{
	DM_LeaveMount(player);
	for (int i = game.maxclients + 1; i < globals.num_edicts; i++)
	{
		edict_t *item = &g_edicts[i];
		if (!item->inuse)
		{
			continue;
		}
		if (item->target_ent == player && item->think == DM_ExpireMount)
		{
			DM_ExpireMount(item);
		}
		else if (item->target_ent == player && item->prethink == DM_VehicleLifetime)
		{
			item->target_ent = NULL;
			if (!item->activator || item->activator == player)
			{
				G_FreeEdict(item);
			}
		}
		else if (item->owner == player && item->classname &&
			(!strcmp(item->classname, "dm_air_support") || !strcmp(item->classname, "dm_firecracker")))
		{
			G_FreeEdict(item);
		}
	}
}
