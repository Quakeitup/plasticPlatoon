#include "../../header/local.h"

#define PP_JEEP_CLASSNAME "pp_vehicle_jeep"
#define PP_JEEP_USE_RANGE 90.0f
#define PP_JEEP_FORWARD_SPEED 400.0f
#define PP_JEEP_REVERSE_SPEED 175.0f
#define PP_JEEP_STEP_HEIGHT 18.0f
#define PP_JEEP_WHEEL_FRAMES 8

static qboolean
PP_Jeep_IsVehicle(const edict_t *jeep)
{
	return jeep && jeep->inuse && jeep->think == PP_Jeep_Think;
}

edict_t *
PP_Jeep_BoardingTarget(edict_t *player)
{
	gclient_t *client = player->client;
	edict_t *candidate = NULL, *nearest = NULL;
	float best = PP_JEEP_USE_RANGE * PP_JEEP_USE_RANGE;
	vec3_t eye;

	if (!player->inuse || !client || client->tank || client->jeep ||
		player->movetype != MOVETYPE_WALK || player->health <= 0 || player->deadflag ||
		client->resp.spectator || level.intermissiontime || Coop_IsIncapacitated(player) ||
		client->grenade_time || client->ps.stats[STAT_COOP_RESCUE] == COOP_RESCUE_IN_REACH)
	{
		return NULL;
	}

	VectorCopy(player->s.origin, eye);
	eye[2] += player->viewheight;
	while ((candidate = G_Find(candidate, FOFS(classname), PP_JEEP_CLASSNAME)))
	{
		vec3_t delta;

		if (!candidate->groundentity || candidate->activator || candidate->health <= 0)
		{
			continue;
		}
		VectorSubtract(candidate->s.origin, player->s.origin, delta);
		float distance = DotProduct(delta, delta);
		if (distance >= best)
		{
			continue;
		}
		trace_t tr = gi.trace(eye, NULL, NULL, candidate->s.origin, player, MASK_PLAYERSOLID);
		if (!tr.startsolid && (tr.fraction == 1 || tr.ent == candidate))
		{
			best = distance;
			nearest = candidate;
		}
	}
	return nearest;
}

static qboolean
PP_Jeep_FindExit(edict_t *player, edict_t *jeep, vec3_t exit)
{
	static const float exit_yaws[] = {90, -90, 180, 0, 135, -135, 45, -45};
	vec3_t start;

	VectorCopy(jeep->s.origin, start);
	start[2] += jeep->mins[2] - player->mins[2] + 4;
	for (size_t i = 0; i < sizeof(exit_yaws) / sizeof(exit_yaws[0]); ++i)
	{
		vec3_t angles = {0, jeep->s.angles[YAW] + exit_yaws[i], 0};
		vec3_t direction, spot, below;

		AngleVectors(angles, direction, NULL, NULL);
		float side = Q_max(fabsf(direction[0]), fabsf(direction[1]));
		VectorMA(start, (jeep->maxs[0] + player->maxs[0] + 8) / side, direction, spot);
		/* The trace ignores the player-owned jeep while checking the exit path. */
		trace_t tr = gi.trace(start, player->mins, player->maxs, spot, player, MASK_PLAYERSOLID);
		if (tr.startsolid || tr.fraction < 1)
		{
			continue;
		}
		VectorCopy(spot, below);
		below[2] -= 56;
		tr = gi.trace(spot, player->mins, player->maxs, below, player, MASK_PLAYERSOLID);
		if (!tr.startsolid && tr.fraction < 1 && tr.plane.normal[2] >= 0.7f)
		{
			VectorCopy(tr.endpos, exit);
			return true;
		}
	}
	return false;
}

void
PP_Jeep_DriverView(edict_t *player)
{
	gclient_t *client = player->client;
	edict_t *jeep = client->jeep;

	if (!PP_Jeep_IsVehicle(jeep) || jeep->activator != player || player->owner != jeep)
	{
		PP_Jeep_ReleaseDriver(player);
		return;
	}

	VectorCopy(jeep->s.origin, player->s.origin);
	VectorSet(player->s.angles, 0, jeep->s.angles[YAW], 0);
	VectorSet(client->v_angle, 8, jeep->s.angles[YAW], 0);
	VectorCopy(client->v_angle, client->ps.viewangles);
	for (int i = 0; i < 3; ++i)
	{
		client->ps.pmove.origin[i] = player->s.origin[i] * 8;
		client->ps.pmove.velocity[i] = 0;
	}
	client->ps.pmove.pm_type = PM_VEHICLE;
	client->ps.pmove.pm_flags |= PMF_NO_PREDICTION;
	client->ps.gunindex = 0;
	VectorClear(client->ps.viewoffset);
	VectorClear(client->ps.kick_angles);
	gi.linkentity(player);
}

static void
PP_Jeep_Mount(edict_t *player, edict_t *jeep)
{
	gclient_t *client = player->client;
	int buttons = client->buttons;

	client->jeep = jeep;
	jeep->activator = player;
	jeep->s.renderfx |= RF_PP_PLAYER_COLOR;
	jeep->s.skinnum = player - g_edicts - 1;
	VectorCopy(player->s.origin, jeep->pos1);

	player->owner = jeep;
	player->movetype = MOVETYPE_NONE;
	player->solid = SOLID_NOT;
	player->takedamage = DAMAGE_NO;
	player->svflags |= SVF_NOCLIENT;
	player->groundentity = NULL;
	player->viewheight = 24;
	player->waterlevel = player->watertype = 0;
	player->s.sound = 0;
	VectorClear(player->velocity);
	client->weapon_sound = 0;
	client->ps.blend[3] = 0;
	client->ps.pmove.pm_time = 0;
	client->ps.pmove.pm_flags &= PMF_DUCKED;
	client->buttons &= ~BUTTON_ADS;
	ClientUpdateWeaponFov(client);
	client->buttons = buttons;
	Coop_InterruptRevive(player);
	client->coop_rescue.last_use_frame = 0;
	PP_AimAssist_ResetClient(player);
}

static void
PP_Jeep_ClearDriver(edict_t *jeep)
{
	jeep->activator = NULL;
	jeep->s.renderfx &= ~RF_PP_PLAYER_COLOR;
	jeep->s.skinnum = 0;
	jeep->velocity[0] = jeep->velocity[1] = 0;
}

static void
PP_Jeep_Unmount(edict_t *player)
{
	gclient_t *client = player->client;
	edict_t *jeep = client->jeep;

	if (PP_Jeep_IsVehicle(jeep) && jeep->activator == player)
	{
		PP_Jeep_ClearDriver(jeep);
		VectorSet(client->v_angle, 0, jeep->s.angles[YAW], 0);
	}
	client->jeep = NULL;
	if (player->owner == jeep)
	{
		player->owner = NULL;
	}
	player->movetype = MOVETYPE_WALK;
	player->solid = SOLID_BBOX;
	player->takedamage = DAMAGE_AIM;
	player->groundentity = NULL;
	player->viewheight = (client->ps.pmove.pm_flags & PMF_DUCKED) ? -2 : 22;
	player->air_finished = level.time + 12;
	VectorClear(player->velocity);
	VectorClear(client->oldvelocity);
	VectorCopy(player->s.origin, player->s.old_origin);
	VectorCopy(client->v_angle, client->ps.viewangles);
	client->ps.pmove.pm_type = PM_NORMAL;
	client->ps.pmove.pm_flags &= PMF_DUCKED;
	for (int i = 0; i < 3; ++i)
	{
		client->ps.pmove.origin[i] = player->s.origin[i] * 8;
		client->ps.pmove.velocity[i] = 0;
		client->ps.pmove.delta_angles[i] = ANGLE2SHORT(client->v_angle[i] - client->resp.cmd_angles[i]);
	}
	VectorSet(client->ps.viewoffset, 0, 0, player->viewheight);
	client->ps.gunindex = client->pers.weapon && client->pers.weapon->view_model ?
		gi.modelindex(client->pers.weapon->view_model) : 0;
	client->latched_buttons = 0;
	if (player->inuse)
	{
		player->svflags &= ~SVF_NOCLIENT;
		gi.linkentity(player);
	}
}

void
PP_Jeep_ReleaseDriver(edict_t *player)
{
	edict_t *jeep = player->client->jeep;
	vec3_t exit;

	if (!jeep)
	{
		return;
	}
	if (PP_Jeep_IsVehicle(jeep) && jeep->activator == player && jeep->health > 0)
	{
		if (PP_Jeep_FindExit(player, jeep, exit))
		{
			VectorCopy(exit, player->s.origin);
		}
		else
		{
			trace_t tr = gi.trace(jeep->pos1, player->mins, player->maxs, jeep->pos1,
				NULL, MASK_PLAYERSOLID);
			if (!tr.startsolid && !tr.allsolid && tr.fraction == 1)
			{
				VectorCopy(jeep->pos1, player->s.origin);
			}
		}
	}
	PP_Jeep_Unmount(player);
}

static qboolean
PP_Jeep_Settle(edict_t *jeep, vec3_t start, float depth)
{
	vec3_t below;

	VectorCopy(start, below);
	below[2] -= depth;
	trace_t tr = gi.trace(start, jeep->mins, jeep->maxs, below, jeep, jeep->clipmask);
	if (tr.startsolid || tr.fraction == 1 || !tr.ent || tr.ent->solid != SOLID_BSP ||
		tr.plane.normal[2] < 0.7f)
	{
		return false;
	}
	VectorCopy(tr.endpos, jeep->s.origin);
	jeep->groundentity = tr.ent;
	jeep->groundentity_linkcount = tr.ent->linkcount;
	jeep->velocity[2] = 0;
	return true;
}

static qboolean
PP_Jeep_StepUp(edict_t *jeep, const vec3_t end)
{
	vec3_t above, across;

	VectorCopy(jeep->s.origin, above);
	above[2] += PP_JEEP_STEP_HEIGHT;
	trace_t tr = gi.trace(jeep->s.origin, jeep->mins, jeep->maxs, above, jeep, jeep->clipmask);
	if (tr.startsolid || tr.fraction < 1)
	{
		return false;
	}
	VectorCopy(end, across);
	across[2] = above[2];
	tr = gi.trace(above, jeep->mins, jeep->maxs, across, jeep, jeep->clipmask);
	return !tr.startsolid && tr.fraction == 1 && PP_Jeep_Settle(jeep, across, 2 * PP_JEEP_STEP_HEIGHT);
}

static void
PP_Jeep_RefreshGround(edict_t *jeep)
{
	if (jeep->groundentity && jeep->groundentity->inuse &&
		jeep->groundentity->linkcount == jeep->groundentity_linkcount)
	{
		return;
	}
	jeep->groundentity = NULL;
	if (jeep->velocity[2] <= 0 && PP_Jeep_Settle(jeep, jeep->s.origin, 2))
	{
		gi.linkentity(jeep);
	}
}

static void
PP_Jeep_Move(edict_t *jeep, float seconds)
{
	if (!jeep->groundentity)
	{
		jeep->velocity[2] -= sv_gravity->value * seconds;
		SV_FlyMove(jeep, seconds, jeep->clipmask);
	}
	else
	{
		vec3_t end;

		if (!jeep->velocity[0] && !jeep->velocity[1])
		{
			return;
		}
		jeep->velocity[2] = 0;
		VectorMA(jeep->s.origin, seconds, jeep->velocity, end);
		trace_t tr = gi.trace(jeep->s.origin, jeep->mins, jeep->maxs, end, jeep, jeep->clipmask);
		if (!tr.startsolid && tr.fraction == 1)
		{
			VectorCopy(tr.endpos, jeep->s.origin);
		}
		else if (tr.startsolid || tr.plane.normal[2] >= 0.7f || !tr.ent ||
			tr.ent->solid != SOLID_BSP || !PP_Jeep_StepUp(jeep, end))
		{
			SV_FlyMove(jeep, seconds, jeep->clipmask);
		}
		if (jeep->inuse && !PP_Jeep_Settle(jeep, jeep->s.origin, PP_JEEP_STEP_HEIGHT))
		{
			jeep->groundentity = NULL;
		}
	}
	if (jeep->inuse)
	{
		gi.linkentity(jeep);
	}
}

static void
PP_Jeep_Drive(edict_t *jeep, const usercmd_t *cmd)
{
	float seconds = Q_min(cmd->msec, 100) * 0.001f;
	float throttle = Q_clamp(cmd->forwardmove / 200.0f, -1, 1);
	float steer = Q_clamp(cmd->sidemove / 200.0f, -1, 1);
	qboolean handbrake = cmd->upmove >= 10;
	vec3_t heading = {0, jeep->s.angles[YAW], 0};
	vec3_t forward, right, start, traveled;

	if (!seconds)
	{
		return;
	}
	PP_Jeep_RefreshGround(jeep);
	AngleVectors(heading, forward, NULL, NULL);
	if (jeep->groundentity)
	{
		float speed = DotProduct(jeep->velocity, forward);
		float pace = fabsf(speed);
		float acceleration = 800.0f;
		float desired = throttle * (throttle < 0 ? PP_JEEP_REVERSE_SPEED : PP_JEEP_FORWARD_SPEED);

		/* Steering falls off at high speed. The handbrake trades tire grip for rotation. */
		float yaw_rate = (170 - pace * 0.19f) * Q_min(pace / 85, 1);
		if (handbrake)
		{
			yaw_rate *= 1.55f;
			desired = 0;
			acceleration = 530.0f;
		}
		else if (throttle * speed < 0)
		{
			acceleration = 1100.0f;
		}
		else if (!throttle)
		{
			acceleration = 300.0f;
		}

		heading[YAW] = anglemod(heading[YAW] - steer * yaw_rate * seconds * (speed < 0 ? -1 : 1));
		jeep->s.angles[YAW] = heading[YAW];
		AngleVectors(heading, forward, right, NULL);
		speed = DotProduct(jeep->velocity, forward);
		speed += Q_clamp(desired - speed, -acceleration * seconds, acceleration * seconds);
		float sideways = DotProduct(jeep->velocity, right) * expf(-(handbrake ? 2.1f : 11.0f) * seconds);
		if (fabsf(sideways) < 1)
		{
			sideways = 0;
		}
		VectorScale(forward, speed, jeep->velocity);
		VectorMA(jeep->velocity, sideways, right, jeep->velocity);
	}
	/* Keep wheel rotation tied to distance, including when backing up. */
	VectorCopy(jeep->s.origin, start);
	PP_Jeep_Move(jeep, seconds);
	if (jeep->inuse)
	{
		VectorSubtract(jeep->s.origin, start, traveled);
		jeep->moveinfo.distance = fmodf(jeep->moveinfo.distance + DotProduct(traveled, forward) / 12,
			PP_JEEP_WHEEL_FRAMES);
		if (jeep->moveinfo.distance < 0)
		{
			jeep->moveinfo.distance += PP_JEEP_WHEEL_FRAMES;
		}
		jeep->s.frame = (int)jeep->moveinfo.distance % PP_JEEP_WHEEL_FRAMES;
	}
}

qboolean
PP_Jeep_ClientThink(edict_t *player, usercmd_t *cmd)
{
	gclient_t *client = player->client;
	edict_t *jeep = client->jeep;
	qboolean use_pressed = (cmd->buttons & BUTTON_USE) && !(client->buttons & BUTTON_USE);

	if (jeep && (!PP_Jeep_IsVehicle(jeep) || jeep->activator != player || player->owner != jeep))
	{
		PP_Jeep_ReleaseDriver(player);
		return false;
	}
	if (!jeep)
	{
		jeep = use_pressed ? PP_Jeep_BoardingTarget(player) : NULL;
		if (!jeep)
		{
			return false;
		}
		PP_Jeep_Mount(player, jeep);
		use_pressed = false;
	}

	client->oldbuttons = client->buttons;
	client->buttons = cmd->buttons;
	client->latched_buttons = 0;
	for (int i = 0; i < 3; ++i)
	{
		client->resp.cmd_angles[i] = SHORT2ANGLE(cmd->angles[i]);
	}
	player->light_level = cmd->lightlevel;
	if (use_pressed)
	{
		vec3_t exit;
		if (PP_Jeep_FindExit(player, jeep, exit))
		{
			VectorCopy(exit, player->s.origin);
			PP_Jeep_Unmount(player);
			return true;
		}
		gi.cprintf(player, PRINT_HIGH, "No room to exit the jeep.\n");
	}
	PP_Jeep_Drive(jeep, cmd);
	if (client->jeep)
	{
		PP_Jeep_DriverView(player);
	}
	return true;
}

void
PP_Jeep_Think(edict_t *jeep)
{
	edict_t *player = jeep->activator;

	jeep->nextthink = level.time + FRAMETIME;
	if (player)
	{
		if (!player->client || player->client->jeep != jeep)
		{
			PP_Jeep_ClearDriver(jeep);
		}
		else if (!Coop_HasSavedBody(player) && (!player->inuse || player->owner != jeep ||
			player->health <= 0 || player->deadflag))
		{
			PP_Jeep_ReleaseDriver(player);
		}
	}
	PP_Jeep_RefreshGround(jeep);
	if (!jeep->activator && !jeep->groundentity)
	{
		PP_Jeep_Move(jeep, FRAMETIME);
	}
	if (jeep->inuse)
	{
		G_TouchTriggers(jeep);
	}
}

void
PP_Jeep_Die(edict_t *jeep, edict_t *inflictor, edict_t *attacker, int damage, vec3_t point)
{
	edict_t *player = jeep->activator;

	jeep->solid = SOLID_NOT;
	jeep->takedamage = DAMAGE_NO;
	gi.unlinkentity(jeep);
	if (player && player->client && player->client->jeep == jeep)
	{
		qboolean saved_body = Coop_HasSavedBody(player);
		VectorCopy(jeep->s.origin, player->s.origin);
		player->s.origin[2] += jeep->mins[2] - player->mins[2];
		PP_Jeep_Unmount(player);
		if (player->health > 0 && (player->inuse || saved_body))
		{
			/* Account for the damage scaling on easy difficulty. */
			T_Damage(player, jeep, attacker, vec3_origin, player->s.origin, vec3_origin,
				2 * (player->health + 1), 0, DAMAGE_NO_PROTECTION | DAMAGE_NO_ARMOR,
				MOD_JEEP_DESTROYED);
			if (saved_body)
			{
				player->svflags |= SVF_NOCLIENT;
				gi.unlinkentity(player);
			}
		}
	}
	BecomeExplosion1(jeep);
}

/* QUAKED pp_vehicle_jeep (0.62 0.55 0.34) (-30 -30 -16) (30 30 26)
 * Player-operated toy jeep. "health" overrides the default of 250.
 */
void
SP_pp_vehicle_jeep(edict_t *jeep)
{
	jeep->movetype = MOVETYPE_NONE;
	jeep->solid = SOLID_BBOX;
	jeep->clipmask = MASK_PLAYERSOLID;
	jeep->s.modelindex = gi.modelindex("models/vehicles/plastic_jeep/tris.md2");
	jeep->s.renderfx = RF_PP_FRIENDLY_COLOR;
	VectorSet(jeep->mins, -30, -30, -16);
	VectorSet(jeep->maxs, 30, 30, 26);
	jeep->max_health = jeep->health = jeep->health > 0 ? jeep->health : 250;
	jeep->mass = 350;
	jeep->flags |= FL_NO_KNOCKBACK;
	jeep->takedamage = DAMAGE_YES;
	jeep->think = PP_Jeep_Think;
	jeep->nextthink = level.time + FRAMETIME;
	jeep->die = PP_Jeep_Die;
	M_droptofloor(jeep);
	gi.linkentity(jeep);
}
