/* Deathmatch deployments use the same input, boarding checks and vehicle
 * controls as a human player. */
#include "header/local.h"
#include "header/bot_nav.h"
#include "header/bot_combat.h"

static qboolean
Bot_AirSupportClear(edict_t *ent, const bot_combat_t *combat, vec3_t angles)
{
	const pp_airstrike_params_t *strike = &PP_Weapon_GetParams(WEAP_PP_AIRSTRIKE_MARKER)->airstrike;
	vec3_t eye, forward, right, center, delta;
	VectorCopy(ent->s.origin, eye);
	eye[2] += ent->viewheight;
	AngleVectors(angles, forward, right, NULL);
	Mortar_FindTarget(ent, eye, forward, center);
	VectorSubtract(combat->last_seen, center, delta);
	if (VectorLength(delta) > strike->radius * .5f)
		return false;

	/* Avoid calling the pass across a teammate, including the outer markers. */
	for (int i = 0; i < strike->bombs_count; i++)
	{
		vec3_t point;
		int offset = ((i + 1) / 2) * ((i & 1) ? 1 : -1);
		VectorMA(center, offset * strike->bomb_spacing_units, right, point);
		if (!BotCombat_ClearBlast(ent, point, strike->radius * .6f))
			return false;
	}
	return true;
}

static qboolean
Bot_RequestDeployment(edict_t *ent, bot_combat_t *combat, usercmd_t *cmd)
{
	gclient_t *client = ent->client;
	int ultimate = client->loadout.ultimate;
	vec3_t angles;

	if (ultimate != ULT_MOUNTED && ultimate != ULT_AIR_SUPPORT &&
		ultimate != ULT_BATTLE_TANK && ultimate != ULT_HELICOPTER)
		return false;
	if (!combat->visible || level.time < combat->deploy_after || !DM_UltimateReady(ent) ||
		!ent->groundentity || ent->waterlevel >= 2 || client->grenade_time ||
		(client->ps.pmove.pm_flags & (PMF_ON_LADDER | PMF_GRAPPLING)) ||
		combat->distance < (ultimate == ULT_MOUNTED ? 125 : 300) || combat->distance > 1700 ||
		!BotCombat_DeployAim(ent, combat, cmd, angles))
		return false;
	if (ultimate == ULT_AIR_SUPPORT && !Bot_AirSupportClear(ent, combat, angles))
		return false;

	cmd->buttons = BUTTON_ULTIMATE;
	ClientThink(ent, cmd);
	/* Blocked placements keep their charge. Move on before trying again. */
	combat->deploy_after = level.time + 2;
	combat->board_pending = ultimate != ULT_AIR_SUPPORT && !client->deathmatch_round.ultimate_charge;
	return true;
}

static qboolean
Bot_BoardDeployment(edict_t *ent, bot_combat_t *combat, usercmd_t *cmd)
{
	int ultimate = ent->client->loadout.ultimate;
	edict_t *item = DM_NearbyMount(ent);
	if (!item)
		item = PP_HelicopterBoardingTarget(ent);
	if (!item && ultimate == ULT_BATTLE_TANK && PP_GroundVehicleBoardingHint(ent) == LAYOUT_TANK_BOARD)
		item = PP_Tank_BoardingTarget(ent);
	combat->board_pending = false;
	if (!item || item->target_ent != ent)
		return false;

	/* The new hull may already obscure the opponent. Use it on a fresh
	 * button edge, then reacquire from the driver's view before firing. */
	for (int i = 0; i < 3; i++)
		cmd->angles[i] = (short)(ANGLE2SHORT(ent->client->v_angle[i]) - ent->client->ps.pmove.delta_angles[i]);
	cmd->buttons = BUTTON_USE;
	ClientThink(ent, cmd);
	combat->abandon_after = level.time + 5;
	return true;
}

static void
Bot_DriveTank(edict_t *ent, const bot_combat_t *combat, usercmd_t *cmd, vec3_t angles)
{
	edict_t *tank = ent->client->tank;
	float turn = remainderf(angles[YAW] - tank->s.angles[YAW], 360);
	cmd->sidemove = Q_clamp(-turn * 4, -180, 180);
	if (fabsf(turn) < 35)
		cmd->forwardmove = combat->distance > 650 ? 170 : combat->distance < 270 ? -110 : 0;
	if (angles[PITCH] < PP_TANK_PITCH_MIN || angles[PITCH] > PP_TANK_PITCH_MAX)
		return;
	if (level.time >= tank->timestamp && BotCombat_ClearBlast(ent, combat->last_seen, 120))
		cmd->buttons = BUTTON_ATTACK;
	else if (PP_Tank_MachineGunHeat(tank) >= 0 && PP_Tank_MachineGunHeat(tank) < 85)
		cmd->buttons = BUTTON_ADS;
}

static void
Bot_FlyHelicopter(edict_t *ent, edict_t *heli, const bot_combat_t *combat, usercmd_t *cmd, vec3_t angles)
{
	float height = heli->s.origin[2] - combat->last_seen[2];
	cmd->upmove = height < 150 ? 165 : height > 290 ? -120 : 0;
	if (fabsf(remainderf(angles[YAW] - heli->s.angles[YAW], 360)) > 65)
		return;
	/* The pilot's camera trails the helicopter by about 180 units. */
	cmd->forwardmove = combat->distance > 940 ? 145 : combat->distance < 560 ? -100 : 0;
	if (level.time >= heli->wait && BotCombat_ClearBlast(ent, combat->last_seen, 108))
		cmd->buttons = BUTTON_ADS;
	else
		cmd->buttons = BUTTON_ATTACK;
}

qboolean
Bot_DeployThink(edict_t *ent, bot_combat_t *combat)
{
	usercmd_t cmd = {.msec = BOT_MOVE_MSEC * BOT_MOVES_PER_FRAME};
	edict_t *tank = ent->client->tank, *heli = PP_HelicopterForPilot(ent);
	vec3_t angles;

	if (!deathmatch->value || ent->deadflag || ent->health <= 0 || level.intermissiontime)
		return false;
	if (!tank && !heli && !ent->client->dm_mount)
	{
		if (combat->board_pending)
			return Bot_BoardDeployment(ent, combat, &cmd);
		return Bot_RequestDeployment(ent, combat, &cmd);
	}

	qboolean aligned = BotCombat_DeployAim(ent, combat, &cmd, angles);
	if (aligned)
		combat->abandon_after = level.time + 5;
	if (level.time >= combat->abandon_after || (tank && tank->health < 60) || (heli && heli->health < 45))
	{
		if (heli && !PP_HelicopterLanded(heli))
			cmd.upmove = -180;
		else if (level.time >= combat->deploy_after)
		{
			cmd.buttons = BUTTON_USE;
			combat->deploy_after = level.time + 1;
		}
		else if (tank || heli)
		{
			/* If there was no room to exit, move a little and retry. */
			cmd.forwardmove = 100;
			cmd.upmove = heli ? 60 : 0;
		}
	}
	else if (aligned)
	{
		if (tank)
			Bot_DriveTank(ent, combat, &cmd, angles);
		else if (heli)
			Bot_FlyHelicopter(ent, heli, combat, &cmd, angles);
		else
			cmd.buttons = BUTTON_ATTACK;
	}
	if (cmd.buttons & (BUTTON_ATTACK | BUTTON_ADS))
		combat->fire_frame = level.framenum;
	ClientThink(ent, &cmd);
	return true;
}
