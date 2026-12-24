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
 * This file implements all static entities at client site.
 *
 * =======================================================================
 */

#include <math.h>
#include "header/client.h"
#include "../common/header/pp_json.h"
#include "header/performance.h"
#include "header/helicopter_rotor.h"
#include "header/style_effects.h"
#include "cl_splitscreen.h"
#include "header/player_muzzle_points.h"
#include "header/weapon_model_ads.h"
#include "../game/monster/misc/player.h"
#ifdef PP_VR
#include "vr/vr.h"
#include "vr/vr_vehicle.h"
#endif

/* Weapon types for per-weapon recoil tuning */
typedef enum {
	PP_WEAPON_UNKNOWN = 0,
	PP_WEAPON_M9_PISTOL,      /* Blaster */
	PP_WEAPON_SHOTGUN,        /* Shotgun */
	PP_WEAPON_SUPER_SHOTGUN,  /* Super Shotgun */
	PP_WEAPON_THUNDERHEAD,
	PP_WEAPON_M16,            /* Machinegun */
	PP_WEAPON_SMG,
	PP_WEAPON_M60,            /* Chaingun */
	PP_WEAPON_HAND_GRENADE,   /* Hand Grenades */
	PP_WEAPON_GRENADE_LAUNCHER,
	PP_WEAPON_ROCKET_LAUNCHER,
	PP_WEAPON_FLAMETHROWER,   /* HyperBlaster */
	PP_WEAPON_SNIPER,         /* Railgun */
	PP_WEAPON_MORTAR          /* BFG */
} pp_weapon_type_t;

/* Compiled defaults; tuning/default.json overrides them per weapon with a
 * "recoil" block under weapon_overrides (PP_LoadRecoilTuning). */
static pp_recoil_config_t pp_recoil_configs[] = {
	/* PP_WEAPON_UNKNOWN */        { 0.3f, 7.5f, 0.25f, 2.0f, 4.0f },
	/* PP_WEAPON_M9_PISTOL */      { 0.85f, 10.0f, 0.18f, 5.0f, 5.0f },
	/* PP_WEAPON_SHOTGUN */        { 1.0f, 6.0f, 0.45f, 6.0f, 7.0f },
	/* PP_WEAPON_SUPER_SHOTGUN */  { 1.0f, 5.0f, 0.55f, 8.0f, 9.0f },
	/* PP_WEAPON_THUNDERHEAD */    { 0.88f, 12.0f, 0.12f, 5.2f, 5.8f },
	/* PP_WEAPON_M16 */            { 0.75f, 28.0f, 0.06f, 2.8f, 3.2f },
	/* PP_WEAPON_SMG */            { 0.58f, 26.0f, 0.05f, 2.0f, 2.6f },
	/* PP_WEAPON_M60 */            { 0.65f, 26.0f, 0.06f, 2.4f, 3.0f },
	/* PP_WEAPON_HAND_GRENADE */   { 0.2f, 6.0f, 0.50f, 1.0f, 2.0f },
	/* PP_WEAPON_GRENADE_LAUNCHER */ { 1.0f, 5.0f, 0.55f, 7.0f, 8.0f },
	/* PP_WEAPON_ROCKET_LAUNCHER */ { 0.9f, 6.0f, 0.60f, 5.0f, 6.0f },
	/* PP_WEAPON_FLAMETHROWER */   { 0.2f, 35.0f, 0.05f, 0.8f, 1.2f },
	/* PP_WEAPON_SNIPER */         { 1.0f, 4.0f, 0.85f, 9.0f, 7.0f },
	/* PP_WEAPON_MORTAR */         { 1.0f, 3.5f, 1.00f, 12.0f, 12.0f }
};

/* weapon_overrides keys in tuning/default.json; NULL keeps the default. */
static const char *pp_recoil_tuning_names[] = {
	NULL, "PISTOL", "SHOTGUN", "DOUBLE_BARREL_SHOTGUN", "THUNDERHEAD", "M16", "SMG",
	"M60", NULL, "GRENADE_LAUNCHER", "BAZOOKA", "M1_FLAMETHROWER", "SNIPER_RIFLE",
	"MORTAR_CANNON"
};

/* Read each weapon's "recoil" block. Missing fields keep their current value,
 * and values are clamped so a typo cannot freeze or fling the viewmodel. */
void
PP_LoadRecoilTuning(json_value_t *weapon_overrides)
{
	size_t i;
	int loaded = 0;

	if (!weapon_overrides)
	{
		return;
	}

	for (i = 0; i < sizeof(pp_recoil_tuning_names) / sizeof(pp_recoil_tuning_names[0]); i++)
	{
		pp_recoil_config_t *cfg = &pp_recoil_configs[i];
		json_value_t *recoil;

		if (!pp_recoil_tuning_names[i] ||
			!(recoil = JSON_GetMember(JSON_GetMember(weapon_overrides, pp_recoil_tuning_names[i]), "recoil")))
		{
			continue;
		}

		cfg->strength = Q_clamp(JSON_GetFloat(JSON_GetMember(recoil, "strength"), cfg->strength), 0.0f, 2.0f);
		cfg->recovery = Q_clamp(JSON_GetFloat(JSON_GetMember(recoil, "recovery"), cfg->recovery), 0.5f, 100.0f);
		cfg->interval = Q_clamp(JSON_GetFloat(JSON_GetMember(recoil, "interval"), cfg->interval), 0.0f, 2.0f);
		cfg->pitch_kick = Q_clamp(JSON_GetFloat(JSON_GetMember(recoil, "pitch_kick"), cfg->pitch_kick), 0.0f, 30.0f);
		cfg->push_back = Q_clamp(JSON_GetFloat(JSON_GetMember(recoil, "push_back"), cfg->push_back), 0.0f, 30.0f);
		loaded++;
	}

	Com_DPrintf("Recoil: %d weapons from tuning\n", loaded);
}

/* Procedural viewmodel animation state */
static float pp_viewmodel_recoil = 0.0f;
static int pp_viewmodel_last_gunindex = 0;
static float pp_viewmodel_last_fire_time = 0.0f;
static float pp_viewmodel_raise_progress = 0.0f; /* 0 = hidden, 1 = fully raised */
static int pp_viewmodel_last_muzzle_seq = 0;
/* Extra rounds from one 10 Hz muzzle message, kicked evenly across the tick. */
static int pp_viewmodel_pending_rounds = 0;
static float pp_viewmodel_round_spacing = 0.0f;
static float pp_viewmodel_next_round_time = 0.0f;
static pp_weapon_type_t pp_current_weapon = PP_WEAPON_UNKNOWN;
static float pp_viewmodel_smoothed_recoil;
static pp_model_ads_state_t pp_model_ads;
static pp_scope_t pp_scope;
static float pp_scoped_fov; /* fov through the sights before the screen shape, 0 = none yet */
static float pp_plain_fov;  /* the player's fov without zoom, 0 = none yet (PP_ScopePlainFov) */

static qboolean
PP_IsBoss2Helicopter(const entity_state_t *state)
{
	const char *model_path;

	if (!state || (state->modelindex <= 0) || (state->modelindex >= MAX_MODELS))
	{
		return false;
	}

	model_path = cl.configstrings[CS_MODELS + state->modelindex];

	return model_path && (!Q_stricmp(model_path, "models/monsters/boss2/tris.md2") ||
		!Q_stricmp(model_path, "models/monsters/plastic_boss/body.md2") ||
		!Q_stricmp(model_path, "models/vehicles/platoon_dropship/body.md2"));
}

/* Official lower-poly bodies. The retained compatibility toggle restores the
 * original models, whose textures and animation-frame indices are shared. */
static void
PP_ApplySoldierBodyTrial(const entity_state_t *state, entity_t *ent)
{
	static cvar_t *enabled;
	static int available[4], map_id = -1;
	const char *candidate = NULL;
	struct model_s *model;
	int kind = -1;
	if (!enabled) enabled = Cvar_Get("cl_soldier_body_test", "1", CVAR_ARCHIVE);
	if (!enabled->value || !state || !ent || !ent->model) return;
	if (map_id != cl.servercount)
	{
		memset(available, 0, sizeof(available));
		map_id = cl.servercount;
	}
	if (state->modelindex == 255)
	{
		if (ent->model == R_RegisterModel("players/soldier/tris.md2"))
			kind = 2, candidate = "models/experimental/soldier/player.md2";
		else if (ent->model == R_RegisterModel("players/soldier/tris_pistol.md2"))
			kind = 3, candidate = "models/experimental/soldier/player_pistol.md2";
	}
	else if (state->modelindex > 0 && state->modelindex < MAX_MODELS)
	{
		const char *path = cl.configstrings[CS_MODELS + state->modelindex];
		if (!Q_stricmp(path, "models/monsters/soldier/tris.md2"))
			kind = 0, candidate = "models/experimental/soldier/enemy.md2";
		else if (!Q_stricmp(path, "models/monsters/soldier/tall/tris.md2"))
			kind = 1, candidate = "models/experimental/soldier/enemy_tall.md2";
	}
	if (kind < 0) return;
	if (!available[kind]) available[kind] = FS_LoadFile(candidate, NULL) > 0 ? 1 : -1;
	if (available[kind] > 0 &&
		(model = R_RegisterModel(candidate)) != NULL) ent->model = model;
}

static float
PP_AliasRollSign(void)
{
	/* GL alias meshes negate roll compared with AngleVectors and the
	 * software renderer. Compose the attachment in the rendered basis. */
	return Q_stricmp(vid_renderer->string, "soft") ? -1.0f : 1.0f;
}

/* The aircraft, both rotors and the pilot's camera must all agree on the
 * body pose, including while rendering from buffered network samples. */
static void
CL_HelicopterPose(const centity_t *body, float lerp, vec3_t origin, vec3_t angles)
{
	if ((body->current.renderfx & RF_PP_PLAYER_COLOR) &&
		CL_RemoteAircraftPose(&cl.remote_motion, &body->current, origin, angles))
		return;
	for (int i = 0; i < 3; ++i)
	{
		origin[i] = body->prev.origin[i] + lerp * (body->current.origin[i] - body->prev.origin[i]);
		angles[i] = LerpAngle(body->prev.angles[i], body->current.angles[i], lerp);
	}
}

/* The server uses the helicopter's skin index for the pilot's client number.
 * Never use a stale body if it drops out of server visibility. */
static int
CL_HelicopterEntity(const frame_t *frame, const entity_state_t *entities,
	const centity_t *bodies, int count, int playernum)
{
	if (!PP_HelicopterPilot(&frame->playerstate))
		return 0;
	for (int i = 0; i < frame->num_entities; ++i)
	{
		const entity_state_t *body = &entities[(frame->parse_entities + i) & (MAX_PARSE_ENTITIES - 1)];
		if ((body->renderfx & RF_PP_PLAYER_COLOR) && body->skinnum == playernum &&
			body->number > 0 && body->number < count &&
			bodies[body->number].serverframe == frame->serverframe &&
			body->modelindex > 0 && body->modelindex < MAX_MODELS &&
			PP_IsPlasticHelicopterBody(cl.configstrings[CS_MODELS + body->modelindex]))
			return body->number;
	}
	return 0;
}

int
CL_LocalHelicopter(const frame_t *frame, const entity_state_t *entities)
{
	return CL_HelicopterEntity(frame, entities, cl_entities, cl_numentities, cl.playernum);
}

qboolean
CL_HelicopterPart(const entity_state_t *state, int helicopter)
{
	if (!helicopter)
		return false;
	if (state->number == helicopter)
		return true;
	if (state->skinnum != helicopter || state->modelindex <= 0 || state->modelindex >= MAX_MODELS)
		return false;
	const char *path = cl.configstrings[CS_MODELS + state->modelindex];
	return PP_HelicopterRotorIndex(path) >= 0;
}

/* Build one cockpit per pilot viewport, before VR head lean and stereo offsets.
 * The cabin follows the aircraft yaw while the pilot looks through its windows. */
static void
CL_AddHelicopterCockpit(const centity_t *body)
{
	if (!cl.helicopter_cockpit)
		return;

	vec3_t origin, angles;
	CL_HelicopterPose(body, cl.lerpfrac, origin, angles);
	entity_t cabin = {.model = cl.helicopter_cockpit, .flags = RF_FULLBRIGHT | RF_NOSHADOW};
	if (body->current.renderfx & RF_PP_PLAYER_COLOR)
		cabin.skin = CL_PlayerOwnedModelSkin(CL_ColorClientinfo(body->current.skinnum), "models/vr/cockpit.md2");
	cabin.angles[YAW] = angles[YAW];
	VectorCopy(cl.refdef.vieworg, cabin.origin);
	VectorCopy(cabin.origin, cabin.oldorigin);
	V_AddEntity(&cabin);

	/* Left and right instruments show ground speed and climb rate. */
	if (!cl.helicopter_needle || cl.serverframetime <= 0)
		return;
	vec3_t velocity, forward, right;
	VectorSubtract(body->current.origin, body->prev.origin, velocity);
	VectorScale(velocity, 1000.0f / cl.serverframetime, velocity);
	AngleVectors(cabin.angles, forward, right, NULL);
	float sweep[] = {
		-120 + 240 * Q_min(hypotf(velocity[0], velocity[1]) / 380.0f, 1.0f),
		90 - 80 * Q_clamp(velocity[2] / 220.0f, -1.0f, 1.0f)
	};
	for (int i = 0; i < 2; i++)
	{
		entity_t needle = cabin;
		needle.skin = NULL;
		needle.model = cl.helicopter_needle;
		needle.angles[ROLL] = PP_AliasRollSign() * sweep[i];
		VectorMA(cabin.origin, 21.0f, forward, needle.origin);
		VectorMA(needle.origin, i ? 13.0f : -13.0f, right, needle.origin);
		needle.origin[2] -= 12.5f;
		VectorCopy(needle.origin, needle.oldorigin);
		V_AddEntity(&needle);
	}
}

static void
PP_ApplyHelicopterPilotSkin(const entity_state_t *body, entity_t *ent)
{
	if (body->renderfx & RF_PP_PLAYER_COLOR)
	{
		ent->skin = CL_HelicopterPilotSkin(body->skinnum);
		ent->skinnum = 0;
	}
}

/* Rotor snapshots carry their owner's entity number in skinnum and their
 * local spin phase in frame. Keep the one-frame mesh and its skin fixed, and
 * attach it to the same interpolated body pose the renderer displays. */
static void
PP_ApplyPlasticHelicopterRotor(const entity_state_t *state, const centity_t *rotor,
		const frame_t *frame, entity_t *ent)
{
	const char *path;
	centity_t *body;
	vec3_t body_origin, body_angles;
	float lerp, phase, previous_phase, roll_sign;
	int tail;

	if (state->modelindex <= 0 || state->modelindex >= MAX_MODELS)
		return;
	path = cl.configstrings[CS_MODELS + state->modelindex];
	tail = PP_HelicopterRotorIndex(path);
	if (tail < 0)
		return;

	ent->frame = ent->oldframe = 0;
	ent->backlerp = 0;
	ent->skinnum = 0;
	if (state->skinnum <= 0 || state->skinnum >= cl_numentities)
		return;
	body = &cl_entities[state->skinnum];
	if (body->serverframe != frame->serverframe || body->current.modelindex <= 0 ||
		body->current.modelindex >= MAX_MODELS ||
		!PP_IsPlasticHelicopterBody(cl.configstrings[CS_MODELS + body->current.modelindex]))
		return;

	PP_ApplyHelicopterPilotSkin(&body->current, ent);
	lerp = Q_clamp(cl.lerpfrac, 0.0f, 1.0f);
	CL_HelicopterPose(body, lerp, body_origin, body_angles);
	previous_phase = (rotor->prev.modelindex == state->modelindex &&
		rotor->prev.skinnum == state->skinnum) ? rotor->prev.frame : state->frame;
	phase = LerpAngle(previous_phase, state->frame, lerp);
	if (body->current.renderfx & RF_PP_PLAYER_COLOR)
		phase = CL_RemoteRotorPhase(&cl.remote_motion, &body->current, tail, phase);
	roll_sign = PP_AliasRollSign();
	if (!(body->current.renderfx & RF_PP_FRIENDLY_COLOR))
	{
		body_angles[ROLL] *= roll_sign;
	}
	PP_HelicopterRotorTransform(body_origin, body_angles, phase, tail, ent->origin, ent->angles);
	ent->angles[ROLL] *= roll_sign;
	VectorCopy(ent->origin, ent->oldorigin);
}

static void
PP_ApplyBoss2PropellerSpin(entity_t *ent)
{
	const float spin_rate = 1.8f;
	float roll_sign = PP_AliasRollSign();

	/* The propeller uses a single mesh frame, with spin in body space. */
	ent->frame = 0;
	ent->oldframe = 0;
	ent->backlerp = 0.0f;
	ent->angles[ROLL] *= roll_sign;
	PP_Boss2RotorTransform(anglemod(cl.time * spin_rate), ent->origin, ent->angles);
	ent->angles[ROLL] *= roll_sign;
	VectorCopy(ent->origin, ent->oldorigin);
}

static qboolean
PP_IsBoss2PropellerModel(int modelindex)
{
	const char *model_path;

	if ((modelindex <= 0) || (modelindex >= MAX_MODELS))
	{
		return false;
	}

	model_path = cl.configstrings[CS_MODELS + modelindex];

	return model_path && (!Q_stricmp(model_path, "models/monsters/boss2/propeller.md2") ||
		!Q_stricmp(model_path, "models/monsters/plastic_boss/main_rotor.md2") ||
		!Q_stricmp(model_path, "models/vehicles/platoon_dropship/main_rotor.md2"));
}

static void
PP_ApplyBoss2HelicopterTransform(const entity_state_t *state,
		const centity_t *cent, entity_t *ent)
{
	vec3_t move_delta;
	float speed_scale;
	float bob;

	if (!state || !cent || !ent)
	{
		return;
	}

	/* These helicopter bodies have one rigid pose. Network frame numbers
	 * drive the monster's attack/pain state, not geometry animation. */
	ent->frame = ent->oldframe = 0;
	ent->backlerp = 0;

	VectorSubtract(cent->current.origin, cent->prev.origin, move_delta);
	speed_scale = Q_clamp(VectorLength(move_delta) * 0.08f, 0.0f, 1.0f);

	bob = sinf((cl.time * 0.0125f) + (state->number * 0.37f)) *
		(1.0f - speed_scale) * 2.0f;
	ent->origin[2] += bob;
	ent->oldorigin[2] += bob;
}

qboolean
CL_IsKnifeEquipped(const player_state_t *ps)
{
	/* Both melee weapons interpolate each swipe, disable aiming and can
	 * be swung with a tracked controller. */
	if (!ps || ps->gunindex <= 0 || ps->gunindex >= MAX_MODELS)
		return false;
	const char *model = cl.configstrings[CS_MODELS + ps->gunindex];
	return !Q_stricmp(model, "models/weapons/v_knife/tris.md2") ||
		!Q_stricmp(model, "models/zombie/claws.md2") ||
		!Q_stricmp(model, "models/zombie/fists.md2");
}

static pp_weapon_type_t
PP_ClassifyWeaponModel(const char *model)
{
	if (strstr(model, "v_blast")) return PP_WEAPON_M9_PISTOL;
	if (strstr(model, "v_shotg2")) return PP_WEAPON_SUPER_SHOTGUN;
	if (strstr(model, "v_shotg")) return PP_WEAPON_SHOTGUN;
	if (strstr(model, "v_thunderhead")) return PP_WEAPON_THUNDERHEAD;
	if (strstr(model, "v_machn")) return PP_WEAPON_M16;
	if (strstr(model, "v_smg")) return PP_WEAPON_SMG;
	if (strstr(model, "v_chain")) return PP_WEAPON_M60;
	if (strstr(model, "v_handgr")) return PP_WEAPON_HAND_GRENADE;
	if (strstr(model, "v_launch")) return PP_WEAPON_GRENADE_LAUNCHER;
	if (strstr(model, "v_rocket")) return PP_WEAPON_ROCKET_LAUNCHER;
	if (strstr(model, "v_hyperb")) return PP_WEAPON_FLAMETHROWER;
	if (strstr(model, "v_rail")) return PP_WEAPON_SNIPER;
	if (strstr(model, "v_bfg")) return PP_WEAPON_MORTAR;

	return PP_WEAPON_UNKNOWN;
}

static pp_weapon_type_t
PP_DetectWeaponType(const player_state_t *ps)
{
	/* Each split view may use a different gun. Check the name too, since
	 * configstrings can be replaced in place and indices reused across maps. */
	static struct { char name[MAX_QPATH]; pp_weapon_type_t type; } cache[MAX_MODELS];

	if (!ps || ps->gunindex <= 0 || ps->gunindex >= MAX_MODELS)
		return PP_WEAPON_UNKNOWN;

	int index = ps->gunindex;
	const char *model = cl.configstrings[CS_MODELS + index];
	if (strcmp(cache[index].name, model))
	{
		Q_strlcpy(cache[index].name, model, sizeof(cache[index].name));
		cache[index].type = PP_ClassifyWeaponModel(model);
	}
	return cache[index].type;
}

/* How far a model frame change that began at `start` (servertime) has
 * blended in, over the 100 ms the frame lasts. */
static float
CL_AnimLerp(int start)
{
	return Q_clamp((cl.time - start) * 0.01f, 0.0f, 1.0f);
}

const pp_recoil_config_t *
PP_RecoilForPlayerState(const player_state_t *ps)
{
	return &pp_recoil_configs[PP_DetectWeaponType(ps)];
}

static const char *
PP_ADSOverlayPicForWeapon(pp_weapon_type_t weapon)
{
	switch (weapon)
	{
		case PP_WEAPON_M9_PISTOL: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_SHOTGUN: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_SUPER_SHOTGUN: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_M16: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_M60: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_HAND_GRENADE: return "ads_handgrenade.png";
		case PP_WEAPON_GRENADE_LAUNCHER: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_ROCKET_LAUNCHER: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_FLAMETHROWER: return NULL; /* aligned 3D viewmodel */
		case PP_WEAPON_SNIPER: return NULL; /* aligned 3D scope/viewmodel */
		case PP_WEAPON_MORTAR: return NULL; /* aligned 3D viewmodel */
		default: return NULL;
	}
}

const char *
CL_GetADSOverlayPicName(void)
{
	pp_weapon_type_t weapon;

	weapon = PP_DetectWeaponType(&cl.frame.playerstate);
	return PP_ADSOverlayPicForWeapon(weapon);
}

qboolean
CL_IsSniperEquipped(const player_state_t *ps)
{
	return PP_DetectWeaponType(ps) == PP_WEAPON_SNIPER;
}

qboolean
CL_UsesModelADS(const player_state_t *ps)
{
	pp_weapon_type_t weapon = PP_DetectWeaponType(ps);
	return weapon == PP_WEAPON_M16 || weapon == PP_WEAPON_SMG || weapon == PP_WEAPON_M9_PISTOL ||
		weapon == PP_WEAPON_SHOTGUN || weapon == PP_WEAPON_SUPER_SHOTGUN ||
		weapon == PP_WEAPON_THUNDERHEAD || weapon == PP_WEAPON_M60 ||
		weapon == PP_WEAPON_GRENADE_LAUNCHER || weapon == PP_WEAPON_ROCKET_LAUNCHER ||
		weapon == PP_WEAPON_SNIPER || weapon == PP_WEAPON_FLAMETHROWER || weapon == PP_WEAPON_MORTAR;
}

qboolean
CL_DualPistols(const player_state_t *ps)
{
	return ps && !PP_InfectedView(ps->stats) && (ps->stats[STAT_DM_PERKS] & (1 << PERK_DUAL_PISTOLS)) &&
		PP_DetectWeaponType(ps) == PP_WEAPON_M9_PISTOL;
}

qboolean
CL_KeepsADSCrosshair(const player_state_t *ps)
{
	return PP_DetectWeaponType(ps) == PP_WEAPON_MORTAR || CL_DualPistols(ps);
}

pp_model_ads_config_t
CL_GetModelADSConfig(const player_state_t *ps)
{
	pp_weapon_type_t weapon = PP_DetectWeaponType(ps);
	if (weapon == PP_WEAPON_M9_PISTOL && CL_DualPistols(ps))
	{
		/* Bring the two hands halfway in, leaving the reticle clear. */
		pp_model_ads_config_t pose = PP_ModelADSConfig(PP_MODEL_ADS_PISTOL);
		pose.forward *= 0.5f;
		pose.right *= 0.5f;
		pose.up *= 0.5f;
		return pose;
	}
	return PP_ModelADSConfig(weapon == PP_WEAPON_MORTAR ? PP_MODEL_ADS_MORTAR :
		weapon == PP_WEAPON_SMG ? PP_MODEL_ADS_SMG :
		weapon == PP_WEAPON_THUNDERHEAD ? PP_MODEL_ADS_THUNDERHEAD :
		weapon == PP_WEAPON_FLAMETHROWER ? PP_MODEL_ADS_FLAMETHROWER :
		weapon == PP_WEAPON_SNIPER ? PP_MODEL_ADS_SNIPER :
		weapon == PP_WEAPON_ROCKET_LAUNCHER ? PP_MODEL_ADS_RLAUNCHER :
		weapon == PP_WEAPON_GRENADE_LAUNCHER ? PP_MODEL_ADS_GLAUNCHER :
		weapon == PP_WEAPON_M60 ? PP_MODEL_ADS_M60 :
		weapon == PP_WEAPON_SUPER_SHOTGUN ? PP_MODEL_ADS_SSHOTGUN :
		weapon == PP_WEAPON_SHOTGUN ? PP_MODEL_ADS_SHOTGUN :
		weapon == PP_WEAPON_M9_PISTOL ? PP_MODEL_ADS_PISTOL : PP_MODEL_ADS_RIFLE);
}

float
CL_GetModelADSBlend(int slot_index)
{
	const ss_local_player_t *slot;
	if (SS_IsSessionActive() && slot_index >= 0 &&
		(slot = SS_GetSlot(slot_index)) != NULL)
	{
		return PP_ModelADSAmount(&slot->model_ads);
	}
	return PP_ModelADSAmount(&pp_model_ads);
}

int
CL_CameraClientNum(const player_state_t *ps)
{
	int target = ps->stats[STAT_CHASE] - CS_PLAYERSKINS;
	if ((ps->stats[STAT_SPECTATOR] == SPECTATOR_FIRST_PERSON ||
		ps->stats[STAT_SPECTATOR] == SPECTATOR_FIRST_PERSON_ADS) &&
		target >= 0 && target < MAX_CLIENTS)
	{
		return target;
	}
	return cl.playernum;
}

qboolean
CL_IsADSActive(void)
{
	if (cls.state != ca_active)
	{
		return false;
	}

	if (cls.key_dest != key_game)
	{
		return false;
	}

	if (cl.frame.playerstate.stats[STAT_SPECTATOR])
	{
		return cl.frame.playerstate.stats[STAT_SPECTATOR] == SPECTATOR_FIRST_PERSON_ADS;
	}

	if (!(cl.cmd.buttons & BUTTON_ADS))
	{
		return false;
	}

	return CL_UsesModelADS(&cl.frame.playerstate) || CL_GetADSOverlayPicName() != NULL;
}

void
CL_TouchADSOverlayPics(void)
{
	const char *pic;
	/* Every overlay retains its authored 1920x1080 size. Load only the active
	 * player/weapon color instead of preloading eleven images per color. */
	if (cl.cmd.buttons & BUTTON_ADS)
	{
		pic = CL_PlayerADSPic(CL_ColorClientinfo(cl.playernum), CL_GetADSOverlayPicName());
		if (pic) Draw_FindPic(pic);
	}
}

static qboolean
CL_MFlashTuneCameraActive(void)
{
	return cl_mflash_tune_mode && (cl_mflash_tune_mode->value > 0.0f);
}

static const char *
CL_MFlashTuneWeaponFileForGun(void)
{
	const player_state_t *ps = &cl.frame.playerstate;
	const char *gun_model;

	if (!ps || ps->gunindex <= 0)
	{
		return "weapon.md2";
	}

	gun_model = cl.configstrings[CS_MODELS + ps->gunindex];
	if (!gun_model || !gun_model[0])
	{
		return "weapon.md2";
	}

	if (strstr(gun_model, "v_blast")) return "w_blaster.md2";
	if (strstr(gun_model, "v_shotg2")) return "w_sshotgun.md2";
	if (strstr(gun_model, "v_shotg")) return "w_shotgun.md2";
	if (strstr(gun_model, "v_thunderhead")) return "w_thunderhead.md2";
	if (strstr(gun_model, "v_machn")) return "w_machinegun.md2";
	if (strstr(gun_model, "v_smg")) return "w_smg.md2";
	if (strstr(gun_model, "v_chain")) return "w_chaingun.md2";
	if (strstr(gun_model, "v_handgr")) return "w_glauncher.md2";
	if (strstr(gun_model, "v_launch")) return "w_glauncher.md2";
	if (strstr(gun_model, "v_rocket")) return "w_rlauncher.md2";
	if (strstr(gun_model, "v_hyperb")) return "w_hyperblaster.md2";
	if (strstr(gun_model, "v_rail")) return "w_railgun.md2";
	if (strstr(gun_model, "v_bfg")) return "w_bfg.md2";
	if (strstr(gun_model, "v_etf")) return "w_machinegun.md2";
	if (!Q_stricmp(gun_model, "models/weapons/v_knife/tris.md2")) return "w_knife.md2";

	return "weapon.md2";
}

static void
CL_MFlashTuneGetClientModelName(const clientinfo_t *ci, char *model_name, size_t model_name_size)
{
	const char *model_start;
	const char *sep;
	size_t copy_len;

	if (!model_name || model_name_size == 0)
	{
		return;
	}

	Q_strlcpy(model_name, "soldier", model_name_size);

	if (!ci || !ci->cinfo[0])
	{
		return;
	}

	model_start = strchr(ci->cinfo, '\\');
	if (!model_start || !model_start[1])
	{
		return;
	}
	model_start++;

	sep = strpbrk(model_start, "/\\");
	if (!sep || sep <= model_start)
	{
		Q_strlcpy(model_name, model_start, model_name_size);
		return;
	}

	copy_len = (size_t)(sep - model_start);
	if (copy_len >= model_name_size)
	{
		copy_len = model_name_size - 1;
	}

	memcpy(model_name, model_start, copy_len);
	model_name[copy_len] = '\0';

	if (!model_name[0])
	{
		Q_strlcpy(model_name, "soldier", model_name_size);
	}
}

static struct model_s *
CL_MFlashTuneResolveWeaponModel(const clientinfo_t *ci, const char **project_weapon_file)
{
	char model_name[MAX_QPATH];
	char weapon_filename[MAX_QPATH];
	const char *weapon_file;
	struct model_s *model;

	weapon_file = CL_MFlashTuneWeaponFileForGun();
	if (project_weapon_file) *project_weapon_file = NULL;
	CL_MFlashTuneGetClientModelName(ci, model_name, sizeof(model_name));

	Com_sprintf(weapon_filename, sizeof(weapon_filename),
		"players/%s/%s", model_name, weapon_file);
	model = R_RegisterModel(weapon_filename);
	if (model && !Q_stricmp(model_name, "soldier") && project_weapon_file)
		*project_weapon_file = weapon_file;

	if (!model && Q_stricmp(model_name, "soldier"))
	{
		Com_sprintf(weapon_filename, sizeof(weapon_filename),
			"players/soldier/%s", weapon_file);
		model = R_RegisterModel(weapon_filename);
		if (model && project_weapon_file) *project_weapon_file = weapon_file;
	}

	if (!model && ci)
	{
		model = ci->weaponmodel[0];
		if (model && project_weapon_file && (ci->weapon_soldier_mask & 1U))
			*project_weapon_file = "weapon.md2";
	}

	if (!model)
	{
		model = cl.baseclientinfo.weaponmodel[0];
		if (model && project_weapon_file && (cl.baseclientinfo.weapon_soldier_mask & 1U))
			*project_weapon_file = "weapon.md2";
	}

	return model;
}


static qboolean
CL_IsMount(const entity_state_t *state)
{
	return state->modelindex2 && state->modelindex > 0 && state->modelindex < MAX_MODELS &&
		!Q_stricmp(cl.configstrings[CS_MODELS + state->modelindex], PP_MOUNT_MODEL);
}

/* The operator turns immediately with local input. Other views interpolate
 * the networked angles. Both rotate the weapon about the same fixed pin. */
static void
CL_MountPose(const centity_t *cent, vec3_t pivot, vec3_t angles)
{
	PP_MountPivot(cent->current.origin, pivot);
	if (cl.frame.playerstate.stats[STAT_DM_MOUNT] == cent->current.number)
	{
		VectorCopy(cl.refdef.viewangles, angles);
	}
	else
	{
		for (int i = 0; i < 3; ++i)
			angles[i] = LerpAngle(cent->prev.angles[i], cent->current.angles[i], cl.lerpfrac);
	}
}

static void CL_MarkerLine(vec3_t start, vec3_t end, int color, int width);

static void
CL_AddMount(const centity_t *cent)
{
	const entity_state_t *state = &cent->current;
	entity_t part = {0};
	vec3_t pivot, up;

	const clientinfo_t *owner = state->renderfx & RF_PP_PLAYER_COLOR ? CL_ColorClientinfo(state->skinnum) : NULL;
	part.skin = CL_PlayerOwnedModelSkin(owner, PP_MOUNT_MODEL);
	part.flags = RF_GLOW;
	part.model = cl.model_draw[state->modelindex];
	VectorCopy(state->origin, part.origin);
	VectorCopy(part.origin, part.oldorigin);
	V_AddEntity(&part);

	CL_MountPose(cent, pivot, part.angles);
	part.model = cl.model_draw[state->modelindex2];
	/* The campaign radio pairs the field stand with a battery box.
	 * Its base sits on the pin and the green beacon marks a live call. */
	if (!Q_stricmp(cl.configstrings[CS_MODELS + state->modelindex2], PP_RADIO_MODEL))
	{
		VectorCopy(pivot, part.origin);
		part.origin[2] += 6;
		VectorCopy(part.origin, part.oldorigin);
		part.skin = NULL;
		part.flags = RF_FULLBRIGHT;
		V_AddEntity(&part);
		vec3_t tip;
		VectorCopy(part.origin, tip);
		tip[2] += 27;
		CL_MarkerLine(part.origin, tip, 31, 2);
		V_AddLight(tip, 130 + 30 * sinf(cl.time * .007f), .1f, 1, .2f);
		return;
	}
	AngleVectors(part.angles, NULL, NULL, up);
	/* Undo the pickup mesh's built-in lift and reversed facing. */
	VectorMA(pivot, -PP_MOUNT_HEIGHT, up, part.origin);
	VectorCopy(part.origin, part.oldorigin);
	part.angles[PITCH] *= -1;
	part.angles[YAW] += 180;
	part.skin = CL_PlayerOwnedModelSkin(owner, cl.configstrings[CS_MODELS + state->modelindex2]);
	V_AddEntity(&part);
}

static const pp_player_muzzle_model_t *
CL_MuzzlePoints(const char *filename)
{
	for (size_t i = 0; i < PP_PLAYER_MUZZLE_MODEL_COUNT; ++i)
		if (!Q_stricmp(filename, pp_player_muzzle_models[i].filename))
			return &pp_player_muzzle_models[i];
	return NULL;
}

#ifdef PP_VR
/* The tracked models are the same soldier attachments, frozen at frame 0. */
const float *
CL_HeldMuzzlePoint(const char *path)
{
	const char *slash = strrchr(path, '/');
	const pp_player_muzzle_model_t *model = CL_MuzzlePoints(slash ? slash + 1 : path);
	return model ? model->points[0] : NULL;
}
#endif

/* Resolve the same linked weapon and MD2 pose used by CL_AddPacketEntities.
 * These authored barrel points move with every frame, including crouch/fire.
 * No eye height, view pitch or velocity extrapolation belongs in this transform. */
qboolean
CL_GetThirdPersonMuzzle(int entnum, int weapon, vec3_t origin,
	vec3_t forward, vec3_t right, vec3_t up)
{
	const centity_t *cent;
	const entity_state_t *state;
	const clientinfo_t *ci;
	const char *expected, *filename;
	const pp_player_muzzle_model_t *points = NULL;
	struct model_s *model;
	char path[MAX_QPATH];
	vec3_t angles, local;
	float lerp, pose_lerp;
	const char *lerp_models;
	int index, oldframe, frame;

	if (entnum <= 0 || entnum >= cl_numentities || !cl_entities)
		return false;
	cent = &cl_entities[entnum];
	state = &cent->current;
	if (cent->serverframe == cl.frame.serverframe && CL_IsMount(state) &&
		weapon >= MZ_CHAINGUN1 && weapon <= MZ_CHAINGUN3)
	{
		CL_MountPose(cent, origin, angles);
		AngleVectors(angles, forward, right, up);
		VectorMA(origin, PP_MOUNT_LENGTH, forward, origin);
		return true;
	}
	if (cent->serverframe != cl.frame.serverframe || state->modelindex != 255 ||
		state->modelindex2 != 255)
		return false;

	switch (weapon)
	{
		case MZ_BLASTER: expected = "w_blaster.md2"; break;
		case MZ_SHOTGUN: case MZ_SHOTGUN2: expected = "w_shotgun.md2"; break;
		case MZ_SSHOTGUN: expected = "w_sshotgun.md2"; break;
		case MZ_THUNDERHEAD: expected = "w_thunderhead.md2"; break;
		case MZ_MACHINEGUN: case MZ_ETF_RIFLE: expected = "w_machinegun.md2"; break;
		case MZ_SMG: expected = "w_smg.md2"; break;
		case MZ_CHAINGUN1: case MZ_CHAINGUN2: case MZ_CHAINGUN3: expected = "w_chaingun.md2"; break;
		case MZ_GRENADE: expected = "w_glauncher.md2"; break;
		case MZ_ROCKET: expected = "w_rlauncher.md2"; break;
		case MZ_HYPERBLASTER: expected = "w_hyperblaster.md2"; break;
		case MZ_RAILGUN: expected = "w_railgun.md2"; break;
		case MZ_BFG: expected = "w_bfg.md2"; break;
		default: return false;
	}

	ci = &cl.clientinfo[state->skinnum & PP_PLAYER_SKINNUM_PLAYER_MASK];
	index = (state->skinnum >> PP_PLAYER_SKINNUM_WEAPON_SHIFT) & PP_PLAYER_SKINNUM_WEAPON_MASK;
	if (!cl_vwep->value || index >= MAX_CLIENTWEAPONMODELS)
		index = 0;
	filename = index < num_cl_weaponmodels ? cl_weaponmodels[index] : "weapon.md2";
	/* A short-lived flash must not follow a different weapon after a switch. */
	if (index && Q_stricmp(filename, expected))
		return false;
	model = ci->weaponmodel[index];
	if (!model)
	{
		index = 0;
		filename = "weapon.md2";
		model = ci->weaponmodel[0] ? ci->weaponmodel[0] : cl.baseclientinfo.weaponmodel[0];
	}
	if (CL_MFlashTuneCameraActive() && entnum == cl.playernum + 1)
	{
		filename = CL_MFlashTuneWeaponFileForGun();
		if (Q_stricmp(filename, expected))
			return false;
		model = CL_MFlashTuneResolveWeaponModel(ci, NULL);
	}
	if (!model)
		return false;
	Com_sprintf(path, sizeof(path), "players/soldier/%s", filename);
	if (R_RegisterModel(path) != model)
		return false; /* Optional custom player assets retain their tuning fallback. */

	points = CL_MuzzlePoints(filename);
	if (!points)
		return false;
	frame = state->frame;
	lerp = Q_clamp(cl.lerpfrac, 0.0f, 1.0f);
	qboolean fast = cl.serverframetime > 0 && cl.serverframetime < 100;
	pose_lerp = fast ? CL_AnimLerp(cent->anim_time) : lerp;
	oldframe = fast ? cent->anim_from : cent->prev.frame;
	CL_RemoteAnimation(&cl.remote_motion, entnum, &frame, &oldframe, &pose_lerp);
	if (frame < 0 || frame >= points->num_frames) frame = 0;
	if (oldframe < 0 || oldframe >= points->num_frames) oldframe = 0;
	lerp_models = Cvar_VariableString("r_lerpmodels");
	if (lerp_models[0] && atof(lerp_models) == 0.0)
		pose_lerp = 1.0f;
	for (int i = 0; i < 3; ++i)
	{
		local[i] = points->points[oldframe][i] * (1.0f - pose_lerp) + points->points[frame][i] * pose_lerp;
		origin[i] = cent->prev.origin[i] + lerp * (state->origin[i] - cent->prev.origin[i]);
		angles[i] = LerpAngle(cent->prev.angles[i], state->angles[i], lerp);
	}
	CL_RemotePose(&cl.remote_motion, entnum, origin, angles);
	/* Alias renderers apply Rz(yaw)*Ry(pitch)*Rx(-roll). AngleVectors
	 * supplies forward/-right/up with that matrix when roll is negated. */
	angles[ROLL] = -angles[ROLL];
	AngleVectors(angles, forward, right, up);
	VectorMA(origin, local[0], forward, origin);
	VectorMA(origin, -local[1], right, origin);
	VectorMA(origin, local[2], up, origin);
	return true;
}

static qboolean
CL_BuildPlayerGibSkinPath(const char *model_path, char *skin_path, size_t skin_path_size)
{
	const char *slash;
	size_t dir_len;

	if (!model_path || !model_path[0] || !skin_path || (skin_path_size == 0))
	{
		return false;
	}

	slash = strrchr(model_path, '/');
	if (!slash)
	{
		return false;
	}

	dir_len = (size_t)(slash - model_path);
	if (dir_len + sizeof("/player.png") > skin_path_size)
	{
		return false;
	}

	memcpy(skin_path, model_path, dir_len);
	skin_path[dir_len] = '\0';
	Q_strlcat(skin_path, "/player.png", skin_path_size);
	return true;
}

static void
CL_EntityEffectLight(qboolean draw, vec3_t origin, float intensity,
	float red, float green, float blue)
{
	if (draw)
	{
		V_AddLight(origin, intensity, red, green, blue);
	}
}

static void
CL_EntityEffects(entity_t *entity, centity_t *cent, const entity_state_t *s1,
	unsigned int effects, qboolean emit_particles, qboolean draw_lights)
{
	entity_t ent = *entity;
	int i;
	if ((effects & ~EF_ROTATE))
	{
		if (effects & EF_ROCKET)
		{
			if (emit_particles)
			{
				CL_RocketTrail(cent->lerp_origin, ent.origin, cent);
			}

			if (cl_r1q2_lightstyle->value)
			{
				CL_EntityEffectLight(draw_lights, ent.origin, 200, 1, 0.23f, 0);
			}
			else
			{
				CL_EntityEffectLight(draw_lights, ent.origin, 200, 1, 1, 0);
			}
		}

		/* Do not reorder EF_BLASTER and EF_HYPERBLASTER.
		   EF_BLASTER | EF_TRACKER is a special case for
		   EF_BLASTER2 */
		else if (effects & EF_BLASTER)
		{
			if (effects & EF_TRACKER)
			{
				if (emit_particles)
				{
					CL_BlasterTrail2(cent->lerp_origin, ent.origin);
				}
				CL_EntityEffectLight(draw_lights, ent.origin, 200, 0, 1, 0);
			}
			else
			{
				if (emit_particles)
				{
					CL_BlasterTrail(cent->lerp_origin, ent.origin);
				}
				CL_EntityEffectLight(draw_lights, ent.origin, 200, 1, 1, 0);
			}
		}
		else if (effects & EF_HYPERBLASTER)
		{
			/* Continuous fire can stack six pools right under the camera.
			 * Give the overlapping liquids a soft glow, preserving the floor. */
			if ((effects & EF_TRACKER) && s1->modelindex > 0 &&
				s1->modelindex < MAX_MODELS &&
				!strcmp(cl.configstrings[CS_MODELS + s1->modelindex], "sprites/z_pool.sp2"))
				CL_EntityEffectLight(draw_lights, ent.origin, 92, .032f, .11f, .008f);
			else if ((effects & EF_TRACKER) && s1->modelindex > 0 &&
				s1->modelindex < MAX_MODELS &&
				!strcmp(cl.configstrings[CS_MODELS + s1->modelindex], "sprites/z_vomit.sp2"))
				CL_EntityEffectLight(draw_lights, ent.origin, 110, .10f, .36f, .025f);
			else if (effects & EF_TRACKER)
			{
				CL_EntityEffectLight(draw_lights, ent.origin, 200, 0, 1, 0);
			}
			else
			{
				/* Flame projectile: orange trail and light */
				if (emit_particles)
				{
					CL_FlameTrail(cent->lerp_origin, ent.origin);
				}
				CL_EntityEffectLight(draw_lights, ent.origin, 150, 1.0f, 0.5f, 0.1f);
			}
		}
		else if (effects & (EF_GIB | EF_GREENGIB))
		{
			if (emit_particles)
			{
				CL_DiminishingTrail(cent->lerp_origin, ent.origin,
						cent, effects);
			}
		}
		else if (effects & EF_GRENADE)
		{
			if (emit_particles)
			{
				CL_DiminishingTrail(cent->lerp_origin, ent.origin,
						cent, effects);
			}
		}
		else if (effects & EF_FLIES)
		{
			if (emit_particles)
			{
				CL_FlyEffect(cent, ent.origin);
			}
		}
		else if (effects & EF_BFG)
		{
			static int bfg_lightramp[6] = {300, 400, 600, 300, 150, 75};

			if (effects & EF_ANIM_ALLFAST)
			{
				if (emit_particles)
				{
					CL_BfgParticles(&ent);
				}
				i = 200;
			}
			else
			{
				i = bfg_lightramp[Q_clamp(s1->frame, 0, 5)];
			}

			CL_EntityEffectLight(draw_lights, ent.origin, i, 0, 1, 0);
		}
		else if (effects & EF_TRAP)
		{
			ent.origin[2] += 32;
			if (emit_particles)
			{
				CL_TrapParticles(&ent);
			}
			i = (CL_EffectNoise(s1->number, 1) % 100) + 100;
			CL_EntityEffectLight(draw_lights, ent.origin, i, 1, 0.8f, 0.1f);
		}
		else if (effects & EF_FLAG1)
		{
			if (emit_particles)
			{
				CL_FlagTrail(cent->lerp_origin, ent.origin, 242);
			}
			CL_EntityEffectLight(draw_lights, ent.origin, 225, 1, 0.1f, 0.1f);
		}
		else if (effects & EF_FLAG2)
		{
			if (emit_particles)
			{
				CL_FlagTrail(cent->lerp_origin, ent.origin, 115);
			}
			CL_EntityEffectLight(draw_lights, ent.origin, 225, 0.1f, 0.1f, 1);
		}
		else if (effects & EF_TAGTRAIL)
		{
			if (emit_particles)
			{
				CL_TagTrail(cent->lerp_origin, ent.origin, 220);
			}
			CL_EntityEffectLight(draw_lights, ent.origin, 225, 1.0, 1.0, 0.0);
		}
		else if (effects & EF_TRACKERTRAIL)
		{
			if (effects & EF_TRACKER)
			{
				float intensity;

				intensity = 50 + (500 * ((float)sin(cl.time / 500.0f) + 1.0f));
				CL_EntityEffectLight(draw_lights, ent.origin, intensity, -1.0, -1.0, -1.0);
			}
			else
			{
				if (emit_particles)
				{
					CL_Tracker_Shell(cent->lerp_origin);
				}
				CL_EntityEffectLight(draw_lights, ent.origin, 155, -1.0, -1.0, -1.0);
			}
		}
		else if (effects & EF_TRACKER)
		{
			if (emit_particles)
			{
				CL_TrackerTrail(cent->lerp_origin, ent.origin, 0);
			}
			CL_EntityEffectLight(draw_lights, ent.origin, 200, -1, -1, -1);
		}
		else if (effects & EF_IONRIPPER)
		{
			if (emit_particles)
			{
				CL_IonripperTrail(cent->lerp_origin, ent.origin);
			}
			CL_EntityEffectLight(draw_lights, ent.origin, 100, 1, 0.5, 0.5);
		}
		else if (effects & EF_BLUEHYPERBLASTER)
		{
			CL_EntityEffectLight(draw_lights, ent.origin, 200, 0, 0, 1);
		}
		else if (effects & EF_PLASMA)
		{
			if (effects & EF_ANIM_ALLFAST)
			{
				if (emit_particles)
				{
					CL_BlasterTrail(cent->lerp_origin, ent.origin);
				}
			}

			CL_EntityEffectLight(draw_lights, ent.origin, 130, 1, 0.5, 0.5);
		}
	}

	*entity = ent;
}

/* Only effect preparation is shared. Model poses, local-player exclusions,
 * visibility, and all other camera-dependent entity work retain their own
 * snapshot and interpolation inputs. */
typedef struct
{
	centity_t *sources[SS_MAX_LOCAL_PLAYERS];
	const entity_state_t *state;
	entity_t entity;
	float lerp;
	unsigned int view_mask;
	int source_count;
	int number;
	int next;
} entity_effect_task_t;

static entity_effect_task_t entity_effect_tasks[MAX_PACKET_ENTITIES * SS_MAX_LOCAL_PLAYERS];
static int entity_effect_heads[MAX_CL_ENTNUM + 1];
static byte entity_effect_variants[MAX_CL_ENTNUM + 1];
static int entity_effect_count;

void
CL_ResetEntityEffectQueue(void)
{
	int i;
	for (i = 0; i < entity_effect_count; ++i)
	{
		int number = entity_effect_tasks[i].number;
		entity_effect_heads[number] = 0;
		entity_effect_variants[number] = 0;
	}
	entity_effect_count = 0;
}

static qboolean
CL_EquivalentEntityEffect(const entity_effect_task_t *task,
	const centity_t *cent, const entity_state_t *state)
{
	const centity_t *first = task->sources[0];
	return task->lerp == cl.lerpfrac &&
		first->serverframe == cent->serverframe &&
		first->trailcount == cent->trailcount &&
		first->fly_stoptime == cent->fly_stoptime &&
		VectorCompare(first->lerp_origin, cent->lerp_origin) &&
		!memcmp(&first->current, &cent->current, sizeof(cent->current)) &&
		!memcmp(&first->prev, &cent->prev, sizeof(cent->prev)) &&
		!memcmp(task->state, state, sizeof(*state));
}

/* Sample the actual displayed path once per view in the effects pass.
 * A puff has a fixed birth position, even when the runner reverses course. */
enum { FUME_COUNT = 6, FUME_INTERVAL = 100 };

typedef struct
{
	int time, frame;
	vec3_t last, birth[FUME_COUNT];
} fume_trail_t;

static fume_trail_t fume_trails[SS_MAX_LOCAL_PLAYERS][MAX_CLIENTS];

static float
CL_FumeHeight(int frame)
{
	return frame >= 135 && frame <= 172 ? -9 : 0;
}

void
CL_ClearFumeTrails(void)
{
	memset(fume_trails, 0, sizeof(fume_trails));
}

static void
CL_RecordFumes(int view, const entity_state_t *state, int frame, const vec3_t position)
{
	if (state->number < 1 || state->number > MAX_CLIENTS)
		return;
	fume_trail_t *trail = &fume_trails[view][state->number - 1];
	if (!(state->renderfx & RF_PP_FUMES))
	{
		trail->frame = 0;
		return;
	}

	int now = Q_max(cl.time, 0);
	int elapsed = now - trail->time;
	/* A single render can span several snapshots on fast servers. */
	int frame_ms = cl.serverframetime > 0 ? cl.serverframetime : 100;
	vec3_t origin, delta;
	VectorCopy(position, origin);
	origin[2] += CL_FumeHeight(state->frame);
	VectorSubtract(origin, trail->last, delta);
	if (!trail->frame || elapsed < 0 || elapsed > 250 || frame < trail->frame ||
		frame - trail->frame > 1 + elapsed / frame_ms || DotProduct(delta, delta) > 112*112 ||
		(frame != trail->frame && (state->event == EV_PLAYER_TELEPORT ||
			state->event == EV_OTHER_TELEPORT)))
	{
		for (int i = 0; i < FUME_COUNT; ++i)
			VectorCopy(origin, trail->birth[i]);
	}
	else if (elapsed)
	{
		/* Interpolate the emission instant, independent of display rate. */
		int offset = state->number * 37;
		int tick = (trail->time + offset) / FUME_INTERVAL + 1;
		for (; tick <= (now + offset) / FUME_INTERVAL; ++tick)
		{
			float f = (tick * FUME_INTERVAL - offset - trail->time) / (float)elapsed;
			VectorMA(trail->last, f, delta, trail->birth[tick % FUME_COUNT]);
		}
	}
	VectorCopy(origin, trail->last);
	trail->time = now;
	trail->frame = frame;
}

void
CL_QueueEntityEffects(frame_t *frame, int view_slot)
{
	int pnum;
	if (!frame->valid || view_slot < 0 || view_slot >= SS_MAX_LOCAL_PLAYERS)
	{
		return;
	}
	for (pnum = 0; pnum < frame->num_entities; ++pnum)
	{
		const entity_state_t *state = &cl_entity_parse_stream[(frame->parse_entities + pnum) & (MAX_PARSE_ENTITIES - 1)];
		centity_t *cent;
		entity_effect_task_t *task;
		vec3_t origin;
		int j, index;

		if (state->number < 0 || state->number >= cl_numentities ||
			state->number > MAX_CL_ENTNUM || !state->modelindex ||
			(state->number == cl.playernum + 1 && !CL_MFlashTuneCameraActive()))
		{
			continue;
		}
		cent = &cl_entities[state->number];
		if (state->renderfx & (RF_FRAMELERP | RF_BEAM))
		{
			VectorCopy(cent->current.origin, origin);
		}
		else
		{
			for (j = 0; j < 3; ++j)
			{
				origin[j] = cent->prev.origin[j] + cl.lerpfrac *
					(cent->current.origin[j] - cent->prev.origin[j]);
			}
		}
		if (state->modelindex == 255 && state->number != cl.playernum + 1)
			CL_RemotePose(&cl.remote_motion, state->number, origin, NULL);
		else if (CL_IsRailEntity(state))
			CL_RemoteRailPose(&cl.remote_motion, state->number, origin, NULL);
		if (state->modelindex == 255)
			CL_RecordFumes(view_slot, state, frame->serverframe, origin);
		if (!(state->effects & ~EF_ROTATE))
		{
			VectorCopy(origin, cent->lerp_origin);
			continue;
		}
		for (index = entity_effect_heads[state->number]; index; index = task->next)
		{
			task = &entity_effect_tasks[index - 1];
			if (CL_EquivalentEntityEffect(task, cent, state))
			{
				task->view_mask |= 1u << view_slot;
				if (task->source_count < SS_MAX_LOCAL_PLAYERS)
				{
					task->sources[task->source_count++] = cent;
				}
				++cl_effect_stats.entity_effect_reuses;
				break;
			}
		}
		if (index)
		{
			continue;
		}
		if (entity_effect_count == (int)ARRLEN(entity_effect_tasks))
		{
			/* More than the protocol's maximum entity count is malformed. */
			Com_Error(ERR_DROP, "Too many local entity effect inputs");
			return;
		}
		task = &entity_effect_tasks[entity_effect_count++];
		memset(task, 0, sizeof(*task));
		task->sources[0] = cent;
		task->source_count = 1;
		task->state = state;
		task->number = state->number;
		task->lerp = cl.lerpfrac;
		task->view_mask = 1u << view_slot;
		task->next = entity_effect_heads[state->number];
		entity_effect_heads[state->number] = entity_effect_count;
		++entity_effect_variants[state->number];
		VectorCopy(origin, task->entity.origin);
		task->entity.frame = state->frame;
	}
}

static int
CL_CompareEntityEffects(const void *left, const void *right)
{
	const entity_effect_task_t *a = left, *b = right;
	if (a->state->number != b->state->number)
	{
		return a->state->number < b->state->number ? -1 : 1;
	}
	return a->view_mask < b->view_mask ? -1 : a->view_mask != b->view_mask;
}

void
CL_EmitQueuedEntityEffects(void)
{
	int i, j;
	unsigned int saved_mask = cl_particle_view_mask;

	/* Stable entity/view ordering is independent of viewport draw order. */
	qsort(entity_effect_tasks, entity_effect_count, sizeof(entity_effect_tasks[0]), CL_CompareEntityEffects);
	for (i = 0; i < entity_effect_count; ++i)
	{
		entity_effect_task_t *task = &entity_effect_tasks[i];
		centity_t *cent = task->sources[0];
		/* A single representation belongs to the union of local views. If
		 * histories differ, each representation belongs only to its views. */
		cl_particle_view_mask = entity_effect_variants[task->state->number] > 1 ?
			task->view_mask : ~0u;
		CL_EntityEffects(&task->entity, cent, task->state, task->state->effects, true, false);
		++cl_effect_stats.entity_effect_evaluations;
		for (j = 0; j < task->source_count; ++j)
		{
			task->sources[j]->trailcount = cent->trailcount;
			task->sources[j]->fly_stoptime = cent->fly_stoptime;
			VectorCopy(task->entity.origin, task->sources[j]->lerp_origin);
		}
	}
	cl_particle_view_mask = saved_mask;
}

/* The server applies the driver's look command directly. Use the same
 * quantized angles immediately while the hull follows server snapshots. */
static void
CL_LocalTankAim(const player_state_t *ps, const vec3_t input, vec3_t angles)
{
#ifndef PP_VR
	if (!input || cl.attractloop || ps->stats[STAT_SPECTATOR] || ps->stats[STAT_CHASE] ||
		ps->pmove.pm_type != PM_VEHICLE || (ps->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER))
		return;

	for (int i = PITCH; i <= YAW; ++i)
		angles[i] = SHORT2ANGLE((short)(ANGLE2SHORT(input[i]) + ps->pmove.delta_angles[i]));
	angles[PITCH] = Q_clamp(angles[PITCH], PP_TANK_PITCH_MIN, PP_TANK_PITCH_MAX);
	angles[ROLL] = 0;
#endif
}

static void
CL_FirecrackerLight(const entity_t *ent, int number)
{
	/* Follow the animated ember in perk_props.py, including frame blending.
	 * A steady base keeps the warning visible between the warm pulses. */
	float frame = ent->frame + ent->backlerp * (ent->oldframe - ent->frame);
	float t = 1 - .9f * Q_clamp(frame / (PP_FIRECRACKER_FRAMES - 1), 0, 1);
	vec3_t tip;
	VectorCopy(ent->origin, tip);
	tip[0] += 3.6f * t * t;
	tip[1] += 4.8f * t * t;
	tip[2] += 18 + 11 * t - 3 * t * t;
	float phase = cl.time * .018f + number;
	float pulse = 128 + 28 * sinf(phase) + 9 * sinf(phase * 2.6f);
	V_AddLight(tip, pulse, 1.0f, .46f, .08f);
}

/* Build objective markers locally from the same snapshot as the HUD.
 * Beams also work on renderers with dynamic lights disabled. */
static void
CL_MarkerLine(vec3_t start, vec3_t end, int color, int width)
{
	entity_t beam = {0};
	beam.flags = RF_BEAM | RF_TRANSLUCENT;
	beam.frame = width;
	beam.skinnum = color;
	beam.alpha = 0.85f;
	VectorCopy(start, beam.origin);
	VectorCopy(end, beam.oldorigin);
	V_AddEntity(&beam);
}

/* Broken rings keep the point of impact readable against bright floors.
 * Unlike a HUD overlay, these lines are depth-tested in both eyes. */
static void
CL_StrikeRing(const vec3_t point, int color, float radius, qboolean incoming)
{
	vec3_t a, b;
	for (int i = 0; i < 12; ++i)
	{
		if (i % 3 == 0) continue;
		float u = (i - .5f) * (M_PI / 6), v = (i + .5f) * (M_PI / 6);
		VectorSet(a, point[0] + cosf(u)*radius, point[1] + sinf(u)*radius, point[2] + 3);
		VectorSet(b, point[0] + cosf(v)*radius, point[1] + sinf(v)*radius, point[2] + 3);
		CL_MarkerLine(a, b, color, incoming ? 4 : 2);
	}
	VectorCopy(point, a);
	VectorCopy(point, b);
	b[2] += incoming ? 34 : 14;
	CL_MarkerLine(a, b, color, 3);
}

static void
CL_StrikeSight(const player_state_t *ps)
{
	const short *s = ps->stats + PP_STRIKE_STAT(ps->stats);
	if ((s[0] != STRIKE_MORTAR && s[0] != STRIKE_AIR) ||
		(ps->stats[STAT_LAYOUTS] & (LAYOUT_QUARTERMASTER | LAYOUT_DM_AWARDS | LAYOUT_RESPAWN_SHOP)))
		return;
	vec3_t point = {s[1], s[2], s[3]};
	qboolean air = s[0] == STRIKE_AIR;
	int color = air ? 31 : 204;
	if (air && !(ps->stats[STAT_LAYOUTS] & LAYOUT_DEATHMATCH) && ps->stats[STAT_RADIO_CALLS])
	{
		const short *last = ps->stats + STAT_RADIO_END;
		vec3_t end = {last[0], last[1], last[2]};
		CL_StrikeRing(point, color, 18, false);
		if (!VectorCompare(point, end))
		{
			CL_StrikeRing(end, color, 18, false);
			/* Keep the connecting line above small rises between endpoints. */
			float height = Q_max(point[2], end[2]) + 24;
			point[2] = end[2] = height;
			CL_MarkerLine(point, end, color, 3);
		}
		return;
	}
	CL_StrikeRing(point, color, air ? 26 : 18, false);
	if (air)
	{
		vec3_t right, a, b;
		AngleVectors(ps->viewangles, NULL, right, NULL);
		point[2] += 4;
		for (int side = -1; side <= 1; side += 2)
		{
			VectorMA(point, side * 34, right, a);
			VectorMA(point, side * 72, right, b);
			CL_MarkerLine(a, b, color, 3);
		}
	}
}

static void
CL_AddObjectives(const short *stats)
{
	static const vec3_t colors[] = {{1, .78f, .02f}, {.05f, 1, .15f}, {1, .04f, .03f}, {1, .35f, .03f}};
	static const int palette[] = {204, 31, 180, 192};
	int mode = stats[STAT_MATCH_MODE], state = stats[STAT_OBJECTIVE];
	if ((mode != MATCH_HILL && mode != MATCH_CTF) ||
		(stats[STAT_LAYOUTS] & (LAYOUT_DM_AWARDS | LAYOUT_QUARTERMASTER))) return;

	for (int i = 0; i < (mode == MATCH_HILL ? 1 : 2); ++i)
	{
		qboolean hill = mode == MATCH_HILL;
		int tint = hill ? state & 3 : i + 1;
		int color = palette[tint];
		const short *xyz = stats + STAT_OBJECTIVE_A + 3*i;
		vec3_t base = {xyz[0], xyz[1], xyz[2]}, tip, edge;
		if (!hill && (state & CTF_HOME_TARGET) && i + 1 != ((state >> 4) & 3))
		{
			/* The flag on this player would hide the destination. Mark home. */
			CL_StrikeRing(base, palette[2-i], Q_clamp(stats[STAT_CTF_RADIUS], 32, 144), false);
			continue;
		}
		qboolean carried = !hill && ((state >> (2*i)) & 3) == FLAG_TAKEN;
		if (carried) base[2] += 36;
		VectorCopy(base, tip);
		tip[2] += carried ? 38 : 82;
		CL_MarkerLine(base, tip, color, 3);
		/* A tapering pennant with a gently waving tip. */
		for (int j = 0; j < 6; ++j)
		{
			VectorMA(tip, 34 - 5*j, cl.v_right, edge);
			VectorMA(edge, 5 * sinf(cl.time * .005f + j * .22f), cl.v_forward, edge);
			edge[2] -= 3;
			CL_MarkerLine(tip, edge, color, 5);
			tip[2] -= 4;
		}
		if (hill)
		{
			int radius = stats[STAT_OBJECTIVE_B+2];
			if (radius < 64 || radius > 384) radius = HILL_RADIUS;
			vec3_t prev = {base[0] + radius, base[1], base[2]};
			for (int j = 1; j <= 24; ++j)
			{
				float angle = j * (2 * M_PI / 24);
				VectorSet(edge, base[0] + radius*cosf(angle), base[1] + radius*sinf(angle), base[2]);
				CL_MarkerLine(prev, edge, color, 3);
				VectorCopy(edge, prev);
			}
		}
		float pulse = 1 + .08f * sinf(cl.time * .004f);
		V_AddLight(tip, (hill ? 360 : 190) * pulse, colors[tint][0], colors[tint][1], colors[tint][2]);
	}
}

/* Exhaust is attached to the rendered hull, so a second eye or viewport
 * cannot advance the animation or leave particles behind a hidden vehicle. */
static void
CL_VehicleExhaust(const entity_state_t *state, const centity_t *cent, const entity_t *hull)
{
	const clientinfo_t *ci = CL_StyleOwner(state->skinnum, BAG_EXHAUST);
	if (!ci || (state->renderfx & RF_PP_INVISIBLE))
		return;
	const char *path = cl.configstrings[CS_MODELS + state->modelindex];
	int slot;
	vec3_t port;
	if (PP_IsPlasticHelicopterBody(path))
	{
		slot = BAG_HELI;
		VectorSet(port, -40.6f, 12, 25.4f);
	}
	else if (!strcmp(path, "models/monsters/plastic_tank/hull.md2"))
	{
		slot = BAG_TANK;
		VectorSet(port, -52.5f, 14.4f, 2);
	}
	else if (!strcmp(path, "models/vehicles/plastic_jeep/tris.md2"))
	{
		slot = BAG_JEEP;
		VectorSet(port, -38, 12, -7);
	}
	else return;

	vec3_t delta, angles, forward, right, up;
	VectorSubtract(hull->origin, cl.refdef.vieworg, delta);
	if (DotProduct(delta, delta) > 1024*1024) return;
	VectorCopy(hull->angles, angles);
	angles[ROLL] *= PP_AliasRollSign();
	AngleVectors(angles, forward, right, up);
	VectorSubtract(cent->current.origin, cent->prev.origin, delta);
	float length = 8 + Q_min(14, VectorLength(delta));
	int tint = CL_FinishAccent(ci->paint[slot]);
	for (int side = -1; side <= 1; side += 2)
	{
		vec3_t nozzle;
		VectorMA(hull->origin, port[0], forward, nozzle);
		VectorMA(nozzle, side * port[1], right, nozzle);
		VectorMA(nozzle, port[2], up, nozzle);
		for (int i = 0; i < 6; i++)
		{
			float t = ((cl.time % 40) / 40.f + i) / 6;
			float sway = sinf((cl.time % 960) * (2*M_PI / 960) - 6*t);
			vec3_t pos;
			VectorMA(nozzle, -1 - length*t, forward, pos);
			VectorMA(pos, side * sway * 3*t, right, pos);
			pos[2] += 8*t*t;
			V_AddParticle(pos, i ? tint : 254, .86f * (1 - t));
		}
	}
}

static void
CL_AddZombieFumes(const entity_t *body, int flags, int number)
{
	if (!cl.zombie_fumes || number < 1 || number > MAX_CLIENTS)
		return;
	int slot = cl_effect_render_slot < 0 ? 0 : cl_effect_render_slot;
	const fume_trail_t *trail = &fume_trails[slot][number - 1];
	int now = Q_max(cl.time, 0);
	int clock = now + number * 37;
	int tick = clock / FUME_INTERVAL;
	qboolean heavy = (flags & RF_PP_MONSTER) != 0;
	vec3_t torso;
	VectorCopy(body->origin, torso);
	torso[2] += CL_FumeHeight(body->oldframe)*body->backlerp +
		CL_FumeHeight(body->frame)*(1-body->backlerp);
	for (int i = FUME_COUNT - 1; i >= 0; --i)
	{
		int birth = tick - i;
		float t = (clock % FUME_INTERVAL + i * FUME_INTERVAL) /
			(float)(FUME_COUNT * FUME_INTERVAL);
		const float *start = trail->frame && trail->time == now ?
			trail->birth[(birth + FUME_COUNT) % FUME_COUNT] : torso;
		/* Young wisps follow the torso briefly. The older ones rise in
		 * world space and dissipate before they trail beyond damage range. */
		vec3_t delta;
		VectorSubtract(start, torso, delta);
		float follow = (1-t)*(1-t)*(1-t);
		float distance = VectorLength(delta) * (1-follow);
		float fade = Q_clamp((105-distance) / 48, 0.f, 1.f);
		float alpha = Q_min(t*9, 1.f) * (1-t)*(1-t) * fade;
		if (alpha < .015f)
			continue;

		float angle = (birth % 21) * (8 * 2*M_PI / 21) + number + .9f*t;
		float drift = (heavy ? 16 : 8) + 14*t;
		entity_t smoke = {.model = cl.zombie_fumes,
			.flags = RF_TRANSLUCENT | RF_NOSHADOW | RF_FULLBRIGHT};
		VectorMA(torso, 1-follow, delta, smoke.origin);
		smoke.origin[0] += drift*cosf(angle);
		smoke.origin[1] += drift*sinf(angle);
		smoke.origin[2] += -5 + (heavy ? 44 : 31)*t + 3*sinf(2*angle);
		VectorCopy(smoke.origin, smoke.oldorigin);
		smoke.frame = (int)(6*t);
		smoke.angles[ROLL] = (birth % 8)*45 + ((birth & 1) ? 35 : -35)*t;
		smoke.skinnum = -(int)((heavy ? 112 : 86) + 136*t);
		smoke.alpha = alpha * ((flags & RF_PP_INVISIBLE) ? .09f : .48f);
		V_AddEntity(&smoke);
	}
}

static void
CL_ZombieInvisibility(entity_t *ent)
{
	ent->flags |= RF_TRANSLUCENT | RF_NOSHADOW;
	ent->alpha = .11f;
}

void
CL_ZombieHands(entity_t *hands, const player_state_t *ps, const clientinfo_t *owner)
{
	hands->skin = CL_ZombieGear(owner);
	if (ps->stats[STAT_DM_ULTIMATE] == ZULT_INVISIBILITY && ps->stats[STAT_DM_CHARGE] < 0)
		CL_ZombieInvisibility(hands);
#ifndef PP_VR
	/* Carry the standard weapon raise a little past guard, then settle.
	 * A punch immediately takes priority over the flourish. */
	int number = CL_CameraClientNum(ps) + 1;
	if (ps->stats[STAT_DM_ULTIMATE] == ZULT_MONSTROSITY && ps->stats[STAT_DM_CHARGE] < 0 &&
		!ps->gunframe && number > 0 && number < cl_numentities)
	{
		int age = CL_MonsterChangeAge(&cl_entities[number], cl.time);
		if (age > 150 && age < 530)
		{
			float lift = sinf((age - 150) * (M_PI / 380));
			VectorMA(hands->origin, 2.3f * lift * lift, cl.v_up, hands->origin);
			VectorCopy(hands->origin, hands->oldorigin);
		}
	}
#endif
}

/* Apply form changes to this submission only, so the original soldier
 * and weapon skins are intact when players change sides next round. */
static void
CL_ZombieBody(entity_t *ent, int flags, int number, const clientinfo_t *owner)
{
	qboolean monster = (flags & RF_PP_MONSTER) != 0;
	int age = CL_MonsterChangeAge(&cl_entities[number], cl.time);
	if (monster && age >= 0 && age < MONSTER_BURST_MS &&
		(ent->frame < FRAME_crdeath1 || ent->frame > FRAME_death308))
	{
		CL_AddMonsterBurst(ent->origin, age);
		/* Both bodies share a crouched pose. Coil as a zombie, change at
		 * peak splatter, then spring up. Leave combat poses untouched. */
		if (ent->frame < FRAME_attack1 && age < MONSTER_SWAP_MS + MONSTER_RISE_MS)
		{
			monster = age >= MONSTER_SWAP_MS;
			float t = monster ? 1.f - (age - MONSTER_SWAP_MS) / (float)MONSTER_RISE_MS :
				age / (float)MONSTER_SWAP_MS;
			ent->oldframe = FRAME_crstnd01;
			ent->backlerp = t * t * (3 - 2 * t);
		}
	}
	struct model_s *body = monster ? cl.zombie_monster : cl.zombie_body;
	ent->flags = (ent->flags & ~RF_PP_INFECTED) | RF_MINLIGHT;
	if (body)
	{
		ent->model = body;
		ent->skin = CL_ZombiePaint(owner);
		ent->skinnum = 0;
		/* Both bodies carry the extra melee clips after the rock throw. */
		if (!monster && ent->oldframe >= FRAME_zthrow1 && ent->oldframe < FRAME_zleft1)
			ent->oldframe = ent->frame;
		if (!monster && ent->frame >= FRAME_zthrow1 && ent->frame < FRAME_zleft1)
			ent->frame = ent->oldframe = 0;
	}
	else if (cl.zombie_skin)
		ent->skin = cl.zombie_skin;
	if (flags & RF_PP_INVISIBLE)
		CL_ZombieInvisibility(ent);
	if ((flags & RF_PP_WINGS) && cl.zombie_wings)
	{
		entity_t wings = *ent;
		wings.model = cl.zombie_wings;
		if (ent->frame >= 135 && ent->frame <= 172)
		{
			wings.origin[2] -= 12;
			wings.oldorigin[2] -= 12;
		}
		wings.skin = CL_ZombieGear(owner);
		wings.frame = (cl.time / 65) % 8;
		wings.oldframe = (wings.frame + 7) % 8;
		wings.backlerp = 1 - (cl.time % 65) / 65.f;
		V_AddEntity(&wings);
	}
	/* The original black atlas needs full brightness for its eyes. Painted
	 * uniforms use the room's lighting and the same minimum light as the hands. */
	if ((body && !ent->skin) || (!body && cl.zombie_skin))
		ent->flags |= RF_FULLBRIGHT;
	if (flags & RF_PP_FUMES)
		CL_AddZombieFumes(ent, flags, number);
}

/* The attachment MD2s use the soldier's full animation table. Inherit both
 * interpolated poses, including the crouch, and use the model's own skin. */
static void
CL_AddSoldierStyle(const entity_state_t *state, const entity_t *body)
{
	static const unsigned pieces[] = {BAG_HELMET, BAG_SHADES, BAG_PACK};
	const clientinfo_t *owner = CL_ColorClientinfo(state->skinnum & PP_PLAYER_SKINNUM_PLAYER_MASK);
	if (!owner || !(owner->style & (BAG_HELMET | BAG_SHADES | BAG_PACK))) return;
	int pistol = (state->skinnum & PP_PLAYER_SKINNUM_PISTOL_FLAG) != 0;
	entity_t piece = *body;
	piece.skin = NULL;
	piece.skinnum = 0;
	piece.flags |= RF_NOSHADOW;
	for (int i = 0; i < ARRLEN(pieces); ++i)
	{
		piece.model = cl.soldier_style[i][pistol];
		if ((owner->style & pieces[i]) && piece.model) V_AddEntity(&piece);
	}
}

void
CL_AddPacketEntities(frame_t *frame)
{
	entity_t ent = {0};
	entity_state_t *s1;
	float autorotate;
	int i;
	int pnum;
	centity_t *cent;
	int autoanim;
	int camera_entity = CL_CameraClientNum(&frame->playerstate) + 1;
	int helicopter = CL_LocalHelicopter(frame, cl_entity_parse_stream);
	clientinfo_t *ci;
	unsigned int effects, renderfx;

	/* To distinguish baseq2, xatrix and rogue. */
	cvar_t *game = Cvar_Get("game",  "", CVAR_LATCH | CVAR_SERVERINFO);

	if (helicopter)
		CL_AddHelicopterCockpit(&cl_entities[helicopter]);

	CL_AddObjectives(frame->playerstate.stats);
	CL_StrikeSight(&frame->playerstate);

	/* bonus items rotate at a fixed rate */
	autorotate = anglemod(cl.time * 0.1f);

	/* brush models can auto animate their frames */
	autoanim = 2 * cl.time / 1000;

	for (pnum = 0; pnum < frame->num_entities; pnum++)
	{
		qboolean boss2;
		s1 = &cl_entity_parse_stream[(frame->parse_entities +
				pnum) & (MAX_PARSE_ENTITIES - 1)];

		if ((s1->number < 0) || (s1->number >= cl_numentities))
		{
			continue;
		}

		/* The exterior model has no interior. Hide only the local aircraft. */
		if (helicopter && CL_HelicopterPart(s1, helicopter))
			continue;
		cent = &cl_entities[s1->number];

		if (s1->renderfx & RF_PP_STRIKE)
		{
			CL_StrikeRing(s1->origin, 180, 34 + 5 * sinf(cl.time * .012f), true);
			continue;
		}

		if (CL_IsMount(s1))
		{
			CL_AddMount(cent);
			continue;
		}

		effects = s1->effects;
		renderfx = s1->renderfx & ~RF_PP_SURVIVOR;
		boss2 = PP_IsBoss2Helicopter(s1);
		/* The dropship carries RF_FRAMELERP, but old_origin can be stale.
		 * Use snapshot interpolation so both meshes share one moving pose. */
		if (boss2)
		{
			renderfx &= ~RF_FRAMELERP;
		}

		/* set frame */
		if (effects & EF_ANIM01)
		{
			ent.frame = autoanim & 1;
		}

		else if (effects & EF_ANIM23)
		{
			ent.frame = 2 + (autoanim & 1);
		}

		else if (effects & EF_ANIM_ALL)
		{
			ent.frame = autoanim;
		}

		else if (effects & EF_ANIM_ALLFAST)
		{
			ent.frame = cl.time / 100;
		}

		else
		{
			ent.frame = s1->frame;
		}

		/* quad and pent can do different things on client */
		if (effects & EF_PENT)
		{
			effects &= ~EF_PENT;
			effects |= EF_COLOR_SHELL;
			renderfx |= RF_SHELL_RED;
		}

		if (effects & EF_QUAD)
		{
			effects &= ~EF_QUAD;
			effects |= EF_COLOR_SHELL;
			renderfx |= RF_SHELL_BLUE;
		}

		if (effects & EF_DOUBLE)
		{
			effects &= ~EF_DOUBLE;
			effects |= EF_COLOR_SHELL;
			renderfx |= RF_SHELL_DOUBLE;
		}

		if (effects & EF_HALF_DAMAGE)
		{
			effects &= ~EF_HALF_DAMAGE;
			effects |= EF_COLOR_SHELL;
			renderfx |= RF_SHELL_HALF_DAM;
		}

		ent.oldframe = cent->prev.frame;
		ent.backlerp = 1.0f - cl.lerpfrac;

		/* a faster server still steps model frames every 100 ms: blend each
		   step over 100 ms, not over one short snapshot interval */
		if (cl.serverframetime > 0 && cl.serverframetime < 100)
		{
			ent.oldframe = cent->anim_from;
			ent.backlerp = 1.0f - CL_AnimLerp(cent->anim_time);
		}

		if (renderfx & (RF_FRAMELERP | RF_BEAM))
		{
			/* step origin discretely, because the
			   frames do the animation properly */
			VectorCopy(cent->current.origin, ent.origin);
			VectorCopy(cent->current.old_origin, ent.oldorigin);
		}
		else
		{
			/* interpolate origin */
			for (i = 0; i < 3; i++)
			{
				ent.origin[i] = ent.oldorigin[i] = cent->prev.origin[i] + cl.lerpfrac *
				   	(cent->current.origin[i] - cent->prev.origin[i]);
			}
		}

		/* tweak the color of beams */
		if (renderfx & RF_BEAM)
		{
			ent.alpha = cl_laseralpha->value;
			if (ent.alpha < 0.0f)
			{
				ent.alpha = 0.0f;
			}
			else if (ent.alpha > 1.0f)
			{
				ent.alpha = 1.0f;
			}

			/* the four beam colors are encoded in 32 bits of skinnum (hack) */
			ent.skinnum = (s1->skinnum >> ((CL_EffectNoise(s1->number, 0) % 4) * 8)) & 0xff;
			ent.model = NULL;
		}
		else
		{
			/* set skin */
			if (s1->modelindex == 255)
			{
				/* use custom player skin */
				ent.skinnum = 0;
				ci = &cl.clientinfo[s1->skinnum & PP_PLAYER_SKINNUM_PLAYER_MASK];
				ent.skin = ci->skin;
				if (s1->skinnum & PP_PLAYER_SKINNUM_PISTOL_FLAG)
				{
					ent.model = ci->model_pistol;
				}
				else
				{
					ent.model = ci->model;
				}

				if (!ent.skin || !ent.model)
				{
					ent.skin = cl.baseclientinfo.skin;
					ent.model = cl.baseclientinfo.model;
				}

				if (renderfx & RF_USE_DISGUISE)
				{
					if (ent.skin != NULL)
					{
						if (!strncmp((char *)ent.skin, "players/male", 12))
						{
							ent.skin = R_RegisterSkin("players/male/disguise.pcx");
							ent.model = R_RegisterModel("players/male/tris.md2");
						}
						else if (!strncmp((char *)ent.skin, "players/female", 14))
						{
							ent.skin = R_RegisterSkin("players/female/disguise.pcx");
							ent.model = R_RegisterModel("players/female/tris.md2");
						}
						else if (!strncmp((char *)ent.skin, "players/cyborg", 14))
						{
							ent.skin = R_RegisterSkin("players/cyborg/disguise.pcx");
							ent.model = R_RegisterModel("players/cyborg/tris.md2");
						}
					}
				}
			}
			else
			{
				const char *model_path = cl.configstrings[CS_MODELS + s1->modelindex];
				char player_gib_skin[MAX_QPATH];

				ent.skinnum = s1->skinnum;
				ent.skin = NULL;
				ent.model = cl.model_draw[s1->modelindex];
				if (s1->renderfx & RF_PP_PLAYER_COLOR)
				{
					if (PP_IsPlasticHelicopterBody(model_path))
					{
						PP_ApplyHelicopterPilotSkin(s1, &ent);
					}
					else
					{
						ent.skin = CL_PlayerOwnedModelSkin(CL_ColorClientinfo(s1->skinnum), model_path);
						ent.skinnum = 0;
					}
				}
				else if (s1->skinnum >= PP_PROJECTILE_PAINT + 2 &&
					s1->skinnum <= PP_PROJECTILE_PAINT + 2 * BAG_PRESTIGE + 1 &&
					(!strncmp(model_path, "models/objects/", 15) || !strncmp(model_path, "models/zombie/", 14)))
				{
					ent.skin = CL_ProjectileSkin(model_path, s1->skinnum);
					ent.skinnum = ent.skin ? 0 : s1->skinnum & 1;
				}
				else
				{
					ent.skin = CL_EnemyModelSkin(model_path, s1->skinnum, s1->renderfx);
					if (ent.skin) ent.skinnum = 0;
				}

				if ((s1->skinnum & PP_GIB_PLAYER_SKIN_OVERRIDE) &&
					(s1->modelindex > 0) && (s1->modelindex < MAX_MODELS))
				{
					if (CL_BuildPlayerGibSkinPath(model_path, player_gib_skin,
						sizeof(player_gib_skin)))
					{
						ent.skin = R_RegisterSkin(player_gib_skin);
						if (ent.skin)
						{
							ent.skinnum = 0;
						}
					}
				}
			}
		}

		/* only used for black hole model right now */
		if (renderfx & RF_TRANSLUCENT && !(renderfx & RF_BEAM))
		{
			ent.alpha = 0.70f;
		}

		/* render effects (fullbright, translucent, etc) */
		if ((effects & EF_COLOR_SHELL))
		{
			ent.flags = 0; /* renderfx go on color shell entity */
		}
		else
		{
			ent.flags = renderfx;
		}

		/* calculate angles */
		if (effects & EF_ROTATE)
		{
			/* some bonus items auto-rotate */
			ent.angles[0] = 0;
			ent.angles[1] = autorotate;
			ent.angles[2] = 0;
		}
		else if (effects & EF_SPINNINGLIGHTS)
		{
			ent.angles[0] = 0;
			ent.angles[1] = anglemod(cl.time / 2) + s1->angles[1];
			ent.angles[2] = 180;
			{
				vec3_t forward;
				vec3_t start;

				AngleVectors(ent.angles, forward, NULL, NULL);
				VectorMA(ent.origin, 64, forward, start);
				V_AddLight(start, 100, 1, 0, 0);
			}
		}
		else
		{
			/* interpolate angles */
			float a1, a2;

			for (i = 0; i < 3; i++)
			{
				a1 = cent->current.angles[i];
				a2 = cent->prev.angles[i];
				ent.angles[i] = LerpAngle(a2, a1, cl.lerpfrac);
			}
		}

#ifndef PP_VR
		if (frame->playerstate.pmove.pm_type == PM_VEHICLE &&
			s1->number == frame->playerstate.stats[STAT_TANK_TURRET])
		{
			const ss_local_player_t *slot = cl_effect_render_slot > 0 ? SS_GetSlot(cl_effect_render_slot) : NULL;
			CL_LocalTankAim(&frame->playerstate, slot ? slot->viewangles : cl.viewangles, ent.angles);
		}
#endif

		/* Use the same pose for body, linked models, canopy and effects. */
		if (s1->modelindex == 255 && s1->number != camera_entity &&
			CL_RemotePose(&cl.remote_motion, s1->number, ent.origin, ent.angles))
		{
			float blend;
			VectorCopy(ent.origin, ent.oldorigin);
			if (CL_RemoteAnimation(&cl.remote_motion, s1->number, &ent.frame, &ent.oldframe, &blend))
				ent.backlerp = 1.0f - blend;
		}
		else if (CL_IsRailEntity(s1) && CL_RemoteRailPose(&cl.remote_motion,
			s1->number, ent.origin, s1->solid == 31 ? ent.angles : NULL))
		{
			/* Pickups keep their normal spin, only the brush turns with the track. */
			VectorCopy(ent.origin, ent.oldorigin);
		}

		/* Match a flyable hull's bank to its flight basis and weapon mounts. */
		if ((s1->renderfx & RF_PP_FRIENDLY_COLOR) && s1->modelindex < MAX_MODELS &&
			PP_IsPlasticHelicopterBody(cl.configstrings[CS_MODELS + s1->modelindex]))
		{
			CL_HelicopterPose(cent, cl.lerpfrac, ent.origin, ent.angles);
			VectorCopy(ent.origin, ent.oldorigin);
			ent.angles[ROLL] *= PP_AliasRollSign();
		}
		PP_ApplyPlasticHelicopterRotor(s1, cent, frame, &ent);

		if (boss2)
		{
			PP_ApplyBoss2HelicopterTransform(s1, cent, &ent);
		}

		/* A player canopy hangs vertically, independent of the torso's
		 * aim pitch and animation. Show it even when hiding our own body. */
		qboolean canopy = s1->modelindex == 255 && s1->modelindex3 &&
			!Q_stricmp(cl.configstrings[CS_MODELS + s1->modelindex3], PP_PARACHUTE_MODEL);
		if (canopy)
		{
			entity_t chute = {0};
			chute.model = cl.model_draw[s1->modelindex3];
			chute.skin = CL_PlayerOwnedModelSkin(CL_ColorClientinfo(s1->skinnum & PP_PLAYER_SKINNUM_PLAYER_MASK),
				PP_PARACHUTE_MODEL);
			if (s1->number == camera_entity && !CL_MFlashTuneCameraActive())
			{
				VectorSubtract(cl.refdef.vieworg, frame->playerstate.viewoffset, chute.origin);
				chute.angles[YAW] = cl.refdef.viewangles[YAW];
			}
			else
			{
				VectorCopy(ent.origin, chute.origin);
				chute.angles[YAW] = ent.angles[YAW];
			}
			VectorCopy(chute.origin, chute.oldorigin);
			V_AddEntity(&chute);
		}

		if (s1->number == camera_entity)
		{
			if (!CL_MFlashTuneCameraActive())
			{
				ent.flags |= RF_VIEWERMODEL;

				if (effects & EF_FLAG1)
				{
					V_AddLight(ent.origin, 225, 1.0f, 0.1f, 0.1f);
				}

				else if (effects & EF_FLAG2)
				{
					V_AddLight(ent.origin, 225, 0.1f, 0.1f, 1.0f);
				}

				else if (effects & EF_TAGTRAIL)
				{
					V_AddLight(ent.origin, 225, 1.0f, 1.0f, 0.0f);
				}

				else if (effects & EF_TRACKERTRAIL)
				{
					V_AddLight(ent.origin, 225, -1.0f, -1.0f, -1.0f);
				}

				continue;
			}
		}

		/* if set to invisible, skip */
		if (!s1->modelindex)
		{
			continue;
		}

		if (effects & EF_BFG)
		{
			ent.flags |= RF_TRANSLUCENT;
			ent.alpha = 0.30f;
		}

		if (effects & EF_PLASMA)
		{
			ent.flags |= RF_TRANSLUCENT;
			ent.alpha = 0.6f;
		}

		if (effects & EF_SPHERETRANS)
		{
			ent.flags |= RF_TRANSLUCENT;

			if (effects & EF_TRACKERTRAIL)
			{
				ent.alpha = 0.6f;
			}

			else
			{
				ent.alpha = 0.3f;
			}
		}

		if (s1->modelindex > 0 && s1->modelindex < MAX_MODELS &&
			!Q_stricmp(cl.configstrings[CS_MODELS + s1->modelindex], PP_FIRECRACKER_MODEL))
			CL_FirecrackerLight(&ent, s1->number);
		if ((s1->renderfx & RF_PP_PLAYER_COLOR) && s1->modelindex > 0 && s1->modelindex < MAX_MODELS)
			CL_VehicleExhaust(s1, cent, &ent);

		PP_ApplySoldierBodyTrial(s1, &ent);
		if (s1->modelindex == 255 && (renderfx & RF_PP_INFECTED))
		{
			CL_ZombieBody(&ent, renderfx, s1->number,
				CL_ColorClientinfo(s1->skinnum & PP_PLAYER_SKINNUM_PLAYER_MASK));
			renderfx &= ~RF_PP_INFECTED;
		}
		/* add to refresh list */
		V_AddEntity(&ent);
		if (s1->modelindex == 255 && !(s1->renderfx & (RF_PP_INFECTED | RF_PP_MONSTER | RF_USE_DISGUISE | RF_BEAM)))
			CL_AddSoldierStyle(s1, &ent);

		/* Submit a separate shell at the interpolated pose so the ordinary
		 * body and any linked gun retain normal depth in every viewport. */
		if ((s1->renderfx & RF_PP_SURVIVOR) &&
			(PP_UnnaturalSenses(frame->playerstate.stats) || PP_ThermalRange(frame->playerstate.stats)))
		{
			entity_t shell = ent;
			shell.flags = RF_PP_SURVIVOR | RF_SHELL_RED | RF_TRANSLUCENT | RF_DEPTHHACK | RF_NOSHADOW;
			shell.alpha = 0.42f;
			V_AddEntity(&shell);
		}

		/* color shells generate a seperate entity for the main model */
		if (effects & EF_COLOR_SHELL)
		{
			/* all of the solo colors are fine.  we need to catch any of
			   the combinations that look bad (double & half) and turn
			   them into the appropriate color, and make double/quad
			   something special */
			if (renderfx & RF_SHELL_HALF_DAM)
			{
				if (strcmp(game->string, "rogue") == 0)
				{
					/* ditch the half damage shell if any of red, blue, or double are on */
					if (renderfx & (RF_SHELL_RED | RF_SHELL_BLUE | RF_SHELL_DOUBLE))
					{
						renderfx &= ~RF_SHELL_HALF_DAM;
					}
				}
			}

			if (renderfx & RF_SHELL_DOUBLE)
			{
				if (strcmp(game->string, "rogue") == 0)
				{
					/* lose the yellow shell if we have a red, blue, or green shell */
					if (renderfx & (RF_SHELL_RED | RF_SHELL_BLUE | RF_SHELL_GREEN))
					{
						renderfx &= ~RF_SHELL_DOUBLE;
					}

					/* if we have a red shell, turn it to purple by adding blue */
					if (renderfx & RF_SHELL_RED)
					{
						renderfx |= RF_SHELL_BLUE;
					}

					/* if we have a blue shell (and not a red shell),
					   turn it to cyan by adding green */
					else if (renderfx & RF_SHELL_BLUE)
					{
						/* go to green if it's on already,
						   otherwise do cyan (flash green) */
						if (renderfx & RF_SHELL_GREEN)
						{
							renderfx &= ~RF_SHELL_BLUE;
						}

						else
						{
							renderfx |= RF_SHELL_GREEN;
						}
					}
				}
			}

			ent.flags = renderfx | RF_TRANSLUCENT;
			ent.alpha = 0.30f;
			V_AddEntity(&ent);
		}

		ent.skin = NULL; /* never use a custom skin on others */
		ent.skinnum = 0;
		ent.flags = 0;
		ent.alpha = 0;

		/* duplicate for linked models */
		if (s1->modelindex2)
		{
			entity_t linked;

			if (s1->modelindex2 == 255)
			{
				char weapon_path[MAX_QPATH];
				const char *weapon_file;
				const clientinfo_t *source;
				if (CL_MFlashTuneCameraActive() && (s1->number == cl.playernum + 1))
				{
					ci = &cl.clientinfo[cl.playernum];
					ent.model = CL_MFlashTuneResolveWeaponModel(ci, &weapon_file);
					if (weapon_file)
					{
						Com_sprintf(weapon_path, sizeof(weapon_path), "players/soldier/%s", weapon_file);
						ent.skin = CL_PlayerWeaponSkin(ci, weapon_path);
					}
				}
				else
				{
					/* custom weapon */
					ci = &cl.clientinfo[s1->skinnum & PP_PLAYER_SKINNUM_PLAYER_MASK];
					source = ci;
					i = (s1->skinnum >> PP_PLAYER_SKINNUM_WEAPON_SHIFT) & PP_PLAYER_SKINNUM_WEAPON_MASK;

					if (!cl_vwep->value || (i > MAX_CLIENTWEAPONMODELS - 1))
					{
						i = 0;
					}

					ent.model = ci->weaponmodel[i];

					if (!ent.model)
					{
						if (i != 0)
						{
							ent.model = ci->weaponmodel[0];
							i = 0;
						}

						if (!ent.model)
						{
							ent.model = cl.baseclientinfo.weaponmodel[0];
							source = &cl.baseclientinfo;
							i = 0;
						}
					}
					ent.skin = CL_PlayerLinkedWeaponSkin(ci, source, i);
				}
			}
			else
			{
				ent.model = cl.model_draw[s1->modelindex2];
				ent.skin = CL_EnemyModelSkin(cl.configstrings[CS_MODELS + s1->modelindex2],
					0, s1->renderfx);
			}

			linked = ent;
			if (boss2 && PP_IsBoss2PropellerModel(s1->modelindex2))
			{
				PP_ApplyBoss2PropellerSpin(&linked);
			}

			/* check for the defender sphere shell and make it translucent */
			if (!Q_strcasecmp(cl.configstrings[CS_MODELS + (s1->modelindex2)],
						"models/items/shell/tris.md2"))
			{
				linked.alpha = 0.32f;
				linked.flags = RF_TRANSLUCENT;
			}

			V_AddEntity(&linked);
		}

		if (s1->modelindex3 && !canopy)
		{
			ent.model = cl.model_draw[s1->modelindex3];
			ent.skin = CL_EnemyModelSkin(cl.configstrings[CS_MODELS + s1->modelindex3], 0, s1->renderfx);
			V_AddEntity(&ent);
		}

		if (s1->modelindex4)
		{
			ent.model = cl.model_draw[s1->modelindex4];
			ent.skin = CL_EnemyModelSkin(cl.configstrings[CS_MODELS + s1->modelindex4], 0, s1->renderfx);
			V_AddEntity(&ent);
		}

		if (effects & EF_POWERSCREEN)
		{
			ent.model = CL_PowerScreenModel();
			ent.skin = NULL;
			ent.oldframe = 0;
			ent.frame = 0;
			ent.flags |= (RF_TRANSLUCENT | RF_SHELL_GREEN);
			ent.alpha = 0.30f;
			V_AddEntity(&ent);
		}

		/* Particle/trail state was prepared over the union of local snapshots.
		 * This per-view call only submits lighting with this view's pose. */
		CL_EntityEffects(&ent, cent, s1, effects, false, true);
	}
}

/* The view model includes the soldier's hand. Reflect the entire casting,
 * including its authored lateral offset, and kick only the firing hand.
 * Return that pose for the attached muzzle flash in this viewport. */
void
CL_AddDualPistols(entity_t *gun, const refdef_t *view, const pp_ladder_aim_t *aim,
	float ads_blend, float recoil, const player_state_t *ps)
{
	const pp_recoil_config_t *cfg = &pp_recoil_configs[PP_WEAPON_M9_PISTOL];
	entity_t pair[2] = {*gun, *gun};
	/* Weapon_Blaster advances to 11 after the first shot, then back
	 * to idle (5) after the second. A predicted press starts on the
	 * main hand even though the latest snapshot still shows idle. */
	qboolean offhand = ps->gunframe == 5 && (SS_IsSessionActive() || !CL_FirePredict_Pending());
	entity_t *active = &pair[offhand ? 1 : 0];
	pp_ladder_aim_t mirrored = {0};
	vec3_t forward, up;
	float push = cfg->push_back * (1.0f - ads_blend) +
		PP_ModelADSConfig(PP_MODEL_ADS_PISTOL).recoil_back * ads_blend;

	AngleVectors(view->viewangles, forward, NULL, up);
	VectorMA(active->origin, -recoil * push, forward, active->origin);
	VectorMA(active->origin, recoil * (1.0f - ads_blend), up, active->origin);
	active->angles[PITCH] -= recoil * cfg->pitch_kick * (1.0f - ads_blend);
	pair[1].flags |= RF_OFFHAND;
	if (aim)
	{
		mirrored = *aim;
		mirrored.offset[YAW] *= -1.0f;
	}
	for (int i = 0; i < 2; i++)
	{
		CL_AimViewWeapon(&pair[i], view, i ? &mirrored : aim, ads_blend);
		VectorCopy(pair[i].origin, pair[i].oldorigin);
		V_AddEntity(&pair[i]);
	}
	*gun = *active;
}

static void
CL_AddViewWeapon(player_state_t *ps, const player_state_t *ops, entity_t *view_weapon)
{
	entity_t gun = {0}; /* view model */
	vec3_t base_origin;
	vec3_t base_angles;
	float ads_blend;
	float gun_lerp = cl.lerpfrac;
	int predicted_frame, predicted_oldframe;
	qboolean knife = CL_IsKnifeEquipped(ps);
	qboolean dual = CL_DualPistols(ps);
	qboolean model_ads = CL_UsesModelADS(ps);
	pp_model_ads_config_t ads_config = CL_GetModelADSConfig(ps);
	int i;

	if (cl_skip_view_weapon)
	{
		return;
	}
#ifdef PP_VR
	/* Controller models are placed after the stereo head position is clipped. */
	if (VR_AimHand() >= 0 || CL_ScopeAvailable()) return;
#endif

	if (CL_MFlashTuneCameraActive() && (!cl_mflash_tune_show_viewmodel ||
		(cl_mflash_tune_show_viewmodel->value <= 0.0f)))
	{
		return;
	}

	/* allow the gun to be completely removed */
	if (!cl_gun->value)
	{
		return;
	}

	ads_blend = PP_ModelADSUpdate(&pp_model_ads, model_ads, CL_IsADSActive(),
		ps->gunindex, cl.servercount, cls.realtime * 0.001f, cls.rframetime);
	if (CL_IsADSActive() && !model_ads)
	{
		return;
	}

	/* Looking through the scope picture, not past a 3D scope tube. */
	if (CL_ScopeMaskProgress() > PP_SCOPE_MODEL_HIDDEN_PROGRESS)
	{
		return;
	}

	/* don't draw gun if in wide angle view and drawing not forced */
	if (ps->fov > 90)
	{
		if (cl_gun->value < 2)
		{
			return;
		}
	}

	if (gun_model)
	{
		gun.model = gun_model;
	}

	else
	{
		gun.model = cl.model_draw[ps->gunindex];
	}

	if (!gun.model)
	{
		return;
	}

	/* Local turns should start and settle with input. Spectators and
	 * recorded views keep the original server-authored motion. */
	vec3_t sway;
	if (cl.view_offsets.valid && cl_predict->value && !cl.attractloop && !cl_paused->value)
	{
		CL_ViewSway(&cl.view_sway, cls.realtime, cl.predicted_angles,
			cl.predicted_speed, cl.predicted_pm_flags, sway);
	}
	else
	{
		cl.view_sway.valid = false;
		for (i = 0; i < 3; ++i)
			sway[i] = LerpAngle(ops->gunangles[i], ps->gunangles[i], cl.lerpfrac);
	}

	/* set up gun position */
	for (i = 0; i < 3; i++)
	{
		gun.origin[i] = cl.refdef.vieworg[i] + (1.0f - ads_blend) * (ops->gunoffset[i]
			+ cl.lerpfrac * (ps->gunoffset[i] - ops->gunoffset[i]));
		gun.angles[i] = cl.refdef.viewangles[i] + (1.0f - ads_blend) * sway[i];
	}
	VectorMA(gun.origin, ads_blend * ads_config.forward, cl.v_forward, gun.origin);
	VectorMA(gun.origin, ads_blend * ads_config.right, cl.v_right, gun.origin);
	VectorMA(gun.origin, ads_blend * ads_config.up, cl.v_up, gun.origin);

	VectorCopy(gun.origin, base_origin);
	VectorCopy(gun.angles, base_angles);

	/* Use server frames for weapons with authored poses, or the frames of a
	 * shot already shown at the trigger press. */
	if (!knife && CL_FirePredict_GunFrame(ps->gunindex, &predicted_frame,
		&predicted_oldframe, &gun_lerp))
	{
		gun.frame = PP_ModelADSFrame(ads_config, predicted_frame);
		gun.oldframe = PP_ModelADSPreviousFrame(ads_config, predicted_oldframe, gun.frame);
	}
	else
	{
		gun.frame = knife ? ps->gunframe : PP_ModelADSFrame(ads_config, ps->gunframe);
		gun.oldframe = gun.frame;
		if (ps->gunindex == cl.gun_anim_index && ps->gunframe == cl.gun_anim_frame)
		{
			/* The animation runs for 100 ms even if the world clock is
			 * clamped while waiting for another network snapshot. */
			gun.oldframe = knife ? cl.gun_anim_from :
				PP_ModelADSPreviousFrame(ads_config, cl.gun_anim_from, gun.frame);
			gun_lerp = CL_ViewFraction(cl.attractloop ? (unsigned)cl.time : cls.realtime,
				cl.gun_anim_time, 100);
		}
		else if (ps->gunindex == ops->gunindex)
		{
			gun.oldframe = knife ? ops->gunframe :
				PP_ModelADSPreviousFrame(ads_config, ops->gunframe, gun.frame);
		}
	}

	/* Procedural viewmodel animation for all weapons */
	{
		float dt = cls.rframetime;
		float raise;
		float recoil;
		float t;
		float bob_up;
		float bob_right;
		float bob_scale;
		float hide;
		float current_time = (float)cls.realtime * 0.001f;
		float time_since_fire;
		int muzzle_seq;
		const pp_recoil_config_t *recoil_cfg;
		static float pp_viewmodel_last_time;
		static int pp_viewmodel_servercount;

		dt = Q_clamp(dt, 0.0f, 0.1f);
		if (current_time < pp_viewmodel_last_time || pp_viewmodel_servercount != cl.servercount)
		{
			pp_viewmodel_last_muzzle_seq = pp_viewmodel_muzzle_seq;
			pp_viewmodel_last_gunindex = 0;
			pp_viewmodel_servercount = cl.servercount;
		}

		if (pp_viewmodel_last_gunindex != ps->gunindex)
		{
			pp_viewmodel_raise_progress = 0.0f;
			pp_viewmodel_pending_rounds = 0;
			pp_viewmodel_smoothed_recoil = pp_viewmodel_recoil = 0.0f;
			pp_viewmodel_last_fire_time = current_time - 2.0f;
			pp_current_weapon = PP_DetectWeaponType(ps);
		}

		recoil_cfg = &pp_recoil_configs[pp_current_weapon];

		/* Decay the previous impulse first. At 30 fps a single frame's
		 * recovery could otherwise erase a new kick before it was drawn. */
		pp_viewmodel_recoil = Q_max(0.0f, pp_viewmodel_recoil - dt * recoil_cfg->recovery);
		muzzle_seq = pp_viewmodel_muzzle_seq;
		if (!knife && muzzle_seq != pp_viewmodel_last_muzzle_seq &&
			(dual || current_time - pp_viewmodel_last_fire_time >= recoil_cfg->interval))
		{
			pp_viewmodel_recoil = recoil_cfg->strength;
			pp_viewmodel_last_fire_time = current_time;
			pp_viewmodel_pending_rounds = Q_clamp(pp_viewmodel_muzzle_rounds, 1, 3) - 1;
			pp_viewmodel_round_spacing = 0.1f / (pp_viewmodel_pending_rounds + 1);
			pp_viewmodel_next_round_time = current_time + pp_viewmodel_round_spacing;
		}
		/* Extra rounds share a message. They must not restart the interval
		 * gate or they suppress the next tick's entire burst. */
		while (pp_viewmodel_pending_rounds > 0 && current_time >= pp_viewmodel_next_round_time)
		{
			pp_viewmodel_recoil = recoil_cfg->strength;
			pp_viewmodel_pending_rounds--;
			pp_viewmodel_next_round_time += pp_viewmodel_round_spacing;
		}
		pp_viewmodel_last_muzzle_seq = muzzle_seq;

		/* Smooth the amount in camera space. Filtering world coordinates
		 * dragged a previous turn's offsets sideways across the screen. */
		float smooth = 1.0f - expf(-dt * 30.0f);
		float travel = fabsf(pp_viewmodel_recoil - pp_viewmodel_smoothed_recoil) * recoil_cfg->push_back;
		if (travel > 4.0f)
			smooth = 1.0f;
		else if (travel > 1.5f)
			smooth = Q_max(smooth, 0.6f);
		pp_viewmodel_smoothed_recoil += (pp_viewmodel_recoil - pp_viewmodel_smoothed_recoil) * smooth;

		pp_viewmodel_raise_progress = Q_min(1.0f, pp_viewmodel_raise_progress + dt * 4.0f);
		raise = pp_viewmodel_raise_progress;
		raise = raise * raise * (3.0f - 2.0f * raise);
		recoil = dual ? 0.0f : pp_viewmodel_smoothed_recoil * raise;

		t = current_time;
		time_since_fire = current_time - pp_viewmodel_last_fire_time;

		/* Suppress idle bob while firing or shortly after (2 second cooldown) */
		if (time_since_fire < 2.0f)
		{
			bob_scale = time_since_fire / 2.0f;
			if (bob_scale < 0.0f)
			{
				bob_scale = 0.0f;
			}
		}
		else
		{
			bob_scale = 1.0f;
		}

		bob_scale *= 1.0f - ads_blend;
		bob_up = sinf(t * 2.0f) * 0.45f * raise * bob_scale;
		bob_right = sinf(t * 1.5f) * 0.35f * raise * bob_scale;

		VectorMA(gun.origin, bob_up, cl.v_up, gun.origin);
		VectorMA(gun.origin, bob_right, cl.v_right, gun.origin);
		gun.angles[ROLL] += sinf(t * 1.5f) * 0.75f * raise * bob_scale;
		gun.angles[YAW] += sinf(t * 1.0f) * 0.5f * raise * bob_scale;

		hide = 1.0f - raise;
		VectorMA(gun.origin, -hide * 18.0f, cl.v_up, gun.origin);
		VectorMA(gun.origin, -hide * 10.0f, cl.v_forward, gun.origin);
		gun.angles[PITCH] += hide * 22.0f;
		gun.angles[ROLL] += hide * 8.0f;

		VectorMA(gun.origin, -recoil * recoil_cfg->push_back, cl.v_forward, gun.origin);
		VectorMA(gun.origin, recoil * 1.0f, cl.v_up, gun.origin);
		gun.angles[PITCH] -= recoil * recoil_cfg->pitch_kick;

		pp_viewmodel_last_gunindex = ps->gunindex;
		pp_viewmodel_last_time = current_time;
	}

	PP_ModelADSConstrainMotion(ads_config, ads_blend,
		pp_recoil_configs[pp_current_weapon].push_back, cl.v_forward, cl.v_right, cl.v_up,
		base_origin, base_angles, gun.origin, gun.angles);

	gun.flags = RF_MINLIGHT | RF_DEPTHHACK | RF_WEAPONMODEL;
	const clientinfo_t *owner = CL_ColorClientinfo(CL_CameraClientNum(ps));
	if (PP_InfectedView(ps->stats))
		CL_ZombieHands(&gun, ps, owner);
	else if (ps->gunindex > 0 && ps->gunindex < MAX_MODELS)
		gun.skin = CL_PlayerWeaponSkin(owner, cl.configstrings[CS_MODELS + ps->gunindex]);
	gun.backlerp = 1.0f - gun_lerp;
	if (dual)
	{
		CL_AddDualPistols(&gun, &cl.refdef, CL_LadderAim(), ads_blend,
			pp_viewmodel_recoil * pp_viewmodel_raise_progress, ps);
	}
	else
	{
		CL_AimViewWeapon(&gun, &cl.refdef, CL_LadderAim(), ads_blend);
		VectorCopy(gun.origin, gun.oldorigin); /* don't lerp at all */
		V_AddEntity(&gun);
	}
	if (view_weapon)
	{
		*view_weapon = gun;
	}
}

/* Swings a view weapon built around the camera onto the aim of a climber
 * whose crosshair is off centre, so the gun points at the crosshair. */
void
CL_AimViewWeapon(entity_t *gun, const refdef_t *view, const pp_ladder_aim_t *aim, float ads_blend)
{
	vec3_t camera[3], aimed[3], aim_angles, delta, local;
	int i;

	if (!gun || !view || !aim || !aim->active || (!aim->offset[0] && !aim->offset[1]))
	{
		return;
	}

	AngleVectors(view->viewangles, camera[0], camera[1], camera[2]);
	PP_LadderAimAim(aim, view->viewangles, aim_angles);
	AngleVectors(aim_angles, aimed[0], aimed[1], aimed[2]);
	VectorSubtract(gun->origin, view->vieworg, delta);

	for (i = 0; i < 3; ++i)
	{
		local[i] = DotProduct(delta, camera[i]);
	}

	VectorCopy(view->vieworg, gun->origin);

	/* Keep the sleeve near the lower edge while the gun swings up toward
	 * the reticle. Blend back to the eye pivot as the sights come up. */
	float pivot_drop = 18.0f * (1.0f - ads_blend);
	local[2] += pivot_drop;
	VectorMA(gun->origin, -pivot_drop, camera[2], gun->origin);

	for (i = 0; i < 3; ++i)
	{
		VectorMA(gun->origin, local[i], aimed[i], gun->origin);
	}

	VectorCopy(gun->origin, gun->oldorigin);
	gun->angles[PITCH] += aim->offset[0];
	gun->angles[YAW] += aim->offset[1];
}

/*
 * Adapts a 4:3 aspect FOV to the current aspect (Hor+)
 */
float
CL_AdaptFov(float fov, float w, float h)
{
	static const float pi = M_PI; /* float instead of double */

	if (!horplus->value || w <= 0 || h <= 0)
		return fov;

	/*
	 * Formula:
	 *
	 * fov = 2.0 * atan(width / height * 3.0 / 4.0 * tan(fov43 / 2.0))
	 *
	 * The code below is equivalent but precalculates a few values and
	 * converts between degrees and radians when needed.
	 */
	return (atanf(tanf(fov / 360.0f * pi) * (w / h * 0.75f)) / pi * 360.0f);
}

const player_state_t *
CL_PreviousPlayerState(const frame_t *frame, const frame_t *frames)
{
	const frame_t *previous = &frames[(frame->serverframe - 1) & UPDATE_MASK];
	const player_state_t *ps = &frame->playerstate;
	const player_state_t *ops = &previous->playerstate;

	if (!previous->valid || previous->serverframe != frame->serverframe - 1)
	{
		return ps;
	}

	/* The seat and walking camera have different origins. Interpolating
	 * between them sweeps the player through the vehicle on dismount. */
	if ((ops->pmove.pm_type == PM_VEHICLE) != (ps->pmove.pm_type == PM_VEHICLE) ||
		PP_HelicopterPilot(ops) != PP_HelicopterPilot(ps))
		return ps;
	if (ops->stats[STAT_DM_MOUNT] != ps->stats[STAT_DM_MOUNT] ||
		ops->stats[STAT_CHASE] != ps->stats[STAT_CHASE] ||
		CL_CameraClientNum(ops) != CL_CameraClientNum(ps))
	{
		return ps;
	}

	for (int i = 0; i < 3; ++i)
	{
		if (abs(ops->pmove.origin[i] - ps->pmove.origin[i]) > 256 * 8)
		{
			return ps; /* Teleport. */
		}
	}
	return ops;
}

static void
CL_GroundVehicleViewPose(const player_state_t *ps, const player_state_t *previous,
	float lerp, const vec3_t input, vec3_t origin, vec3_t angles)
{
	if (previous->pmove.pm_type != PM_VEHICLE ||
		previous->stats[STAT_VEHICLE_ENTITY] != ps->stats[STAT_VEHICLE_ENTITY])
	{
		previous = ps;
	}

	for (int i = 0; i < 3; i++)
	{
		origin[i] = (previous->pmove.origin[i] + lerp *
			(ps->pmove.origin[i] - previous->pmove.origin[i])) * 0.125f;
		angles[i] = LerpAngle(previous->viewangles[i], ps->viewangles[i], lerp);
	}
	CL_LocalTankAim(ps, input, angles);
}

void
CL_ApplyMountView(refdef_t *view, const frame_t *frame, const entity_state_t *entities)
{
	const player_state_t *ps = &frame->playerstate;
	vec3_t pivot, end, mins, maxs;
	float r = PP_MOUNT_CAMERA_RADIUS;

	for (int i = 0; i < 3; i++)
		pivot[i] = ps->pmove.origin[i] * 0.125f;
	view->viewangles[ROLL] = 0;
	PP_MountCameraPoint(pivot, view->viewangles, end);
	VectorSet(mins, -r, -r, -r);
	VectorSet(maxs, r, r, r);
	trace_t trace = CL_TraceSnapshot(frame, entities, ps->stats[STAT_DM_MOUNT],
		MASK_SOLID, pivot, mins, maxs, end);
	VectorCopy(trace.endpos, view->vieworg);
}

/* A vertical offset stays fixed during steering and banking. Clip the center
 * once here, before OpenXR applies the player's lean and eye separation. */
static void
CL_VehicleSeat(refdef_t *view, const frame_t *frame, const entity_state_t *entities,
	int vehicle, vec3_t origin, float height)
{
	vec3_t end;
	vec3_t mins = {-PP_VEHICLE_CAMERA_RADIUS, -PP_VEHICLE_CAMERA_RADIUS, -PP_VEHICLE_CAMERA_RADIUS};
	vec3_t maxs = {PP_VEHICLE_CAMERA_RADIUS, PP_VEHICLE_CAMERA_RADIUS, PP_VEHICLE_CAMERA_RADIUS};

	VectorCopy(origin, end);
	end[2] += height;
	trace_t trace = CL_TraceSnapshot(frame, entities, vehicle, MASK_SOLID, origin, mins, maxs, end);
	const float *center = trace.startsolid || trace.allsolid ? origin : trace.endpos;
	VectorCopy(center, view->vieworg);
#ifdef PP_VR
	view->viewangles[PITCH] = view->viewangles[ROLL] = 0;
#endif
}

void
CL_ApplyHelicopterView(refdef_t *view, const frame_t *frame, const entity_state_t *entities,
	const centity_t *bodies, int count, int playernum, float lerp, const vec3_t input)
{
	int helicopter = CL_HelicopterEntity(frame, entities, bodies, count, playernum);
	if (!helicopter)
		return; /* Keep the server's collision-checked seat. */

	vec3_t origin, angles;
	CL_HelicopterPose(&bodies[helicopter], lerp, origin, angles);
	CL_VehicleSeat(view, frame, entities, helicopter, origin, PP_HELICOPTER_SEAT_HEIGHT);
#ifndef PP_VR
	/* PM_FREEZE disables walking prediction. Keep mouse and stick look immediate. */
	if (input && !cl.attractloop)
	{
		for (int i = PITCH; i <= YAW; ++i)
			view->viewangles[i] = SHORT2ANGLE((short)(ANGLE2SHORT(input[i]) + frame->playerstate.pmove.delta_angles[i]));
		view->viewangles[PITCH] = Q_clamp(view->viewangles[PITCH],
			-PP_HELICOPTER_PITCH_LIMIT, PP_HELICOPTER_PITCH_LIMIT);
	}
	view->viewangles[ROLL] = remainderf(angles[ROLL], 360.0f) * PP_HELICOPTER_CAMERA_BANK;
#endif
}

void
CL_ApplyGroundVehicleView(refdef_t *view, const frame_t *frame, const player_state_t *previous,
	const entity_state_t *entities, float lerp, const vec3_t input)
{
	const player_state_t *ps = &frame->playerstate;
	vec3_t origin, angles;
	CL_GroundVehicleViewPose(ps, previous, lerp, input, origin, angles);
#ifdef PP_VR
	/* Clear the windscreen or turret, including room to lean downward. */
	float height = ps->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER ? 44.0f : 68.0f;
	CL_VehicleSeat(view, frame, entities, ps->stats[STAT_VEHICLE_ENTITY], origin, height);
	view->viewangles[YAW] = angles[YAW];
#else
	vec3_t start, end, forward, direction;
	vec3_t mins = {-PP_VEHICLE_CAMERA_RADIUS, -PP_VEHICLE_CAMERA_RADIUS, -PP_VEHICLE_CAMERA_RADIUS};
	vec3_t maxs = {PP_VEHICLE_CAMERA_RADIUS, PP_VEHICLE_CAMERA_RADIUS, PP_VEHICLE_CAMERA_RADIUS};

	PP_GroundVehicleCameraPoints(origin, angles[YAW], ps->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER,
		start, end);
	trace_t trace = CL_TraceSnapshot(frame, entities, ps->stats[STAT_VEHICLE_ENTITY],
		MASK_SOLID, start, mins, maxs, end);
	VectorCopy(trace.endpos, view->vieworg);

	/* Look ahead of the vehicle so the route stays visible while turning. */
	AngleVectors(angles, forward, NULL, NULL);
	VectorMA(start, (ps->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER) ? 230.0f : 400.0f, forward, end);
	VectorSubtract(end, view->vieworg, direction);
	AngleVectors2(direction, view->viewangles);
#endif
}

#ifndef PP_VR
static
#endif
void
CL_TankReticleTarget(const frame_t *frame, const player_state_t *previous,
	const entity_state_t *entities, float lerp, const vec3_t input, vec3_t target)
{
	const player_state_t *ps = &frame->playerstate;
	vec3_t origin, angles, forward, up, breech, end;

	CL_GroundVehicleViewPose(ps, previous, lerp, input, origin, angles);
	AngleVectors(angles, forward, NULL, up);
	origin[2] += PP_TANK_TURRET_HEIGHT;
	VectorMA(origin, PP_TANK_CANNON_HEIGHT, up, breech);
	VectorMA(breech, 8192.0f, forward, end);
	trace_t trace = CL_TraceSnapshot(frame, entities, ps->stats[STAT_VEHICLE_ENTITY],
		MASK_SHOT, breech, vec3_origin, vec3_origin, end);
	VectorCopy(trace.endpos, target);
}

void
CL_TankReticleOffset(const refdef_t *view, const frame_t *frame, const player_state_t *previous,
	const entity_state_t *entities, float lerp, const vec3_t input, float *x, float *y)
{
	vec3_t target, forward, right, up, delta;
	CL_TankReticleTarget(frame, previous, entities, lerp, input, target);
	VectorSubtract(target, view->vieworg, delta);
	AngleVectors(view->viewangles, forward, right, up);
	float depth = DotProduct(delta, forward);
	*x = *y = 0.0f;
	if (depth > 1.0f)
	{
		float horizontal = DotProduct(delta, right) / (depth * tanf(view->fov_x * (M_PI / 360)));
		float vertical = DotProduct(delta, up) / (depth * tanf(view->fov_y * (M_PI / 360)));
		*x = Q_clamp(horizontal, -0.92f, 0.92f) * view->width * 0.5f;
		*y = -Q_clamp(vertical, -0.92f, 0.92f) * view->height * 0.5f;
	}
}

/*
 * Sets cl.refdef view values
 */
/* The aim key is down and the view should zoom. Spectators follow the
 * player they watch. */
static qboolean
CL_ScopeWanted(const player_state_t *ps)
{
	if (cls.state != ca_active || cls.key_dest != key_game)
	{
		return false;
	}

	if (ps->stats[STAT_SPECTATOR])
	{
		return ps->stats[STAT_SPECTATOR] == SPECTATOR_FIRST_PERSON_ADS;
	}

	return ps->pmove.pm_type == PM_NORMAL &&
		!CL_IsKnifeEquipped(ps) &&
		PP_DetectWeaponType(ps) != PP_WEAPON_FLAMETHROWER &&
		CL_IsADSHeld();
}

void
CL_ResetScopeState(void)
{
	memset(&pp_scope, 0, sizeof(pp_scope));
	pp_scoped_fov = 0.0f;
	pp_plain_fov = 0.0f;
}

/* The sniper's chosen magnification step. */
int
CL_ScopeLevel(void)
{
	return PP_ScopeClampLevel((int)Cvar_VariableValue(PP_SCOPE_LEVEL_CVAR));
}

/* A scope with steps is up: the aim key is down on the sniper rifle. */
qboolean
CL_ScopeAvailable(void)
{
	const player_state_t *ps = &cl.frame.playerstate;

	return CL_ScopeWanted(ps) && !ps->stats[STAT_SPECTATOR] &&
		CL_IsSniperEquipped(ps);
}

/* Steps the scope in (+1) or out (-1) and keeps the choice. */
void
CL_ScopeStep(int direction)
{
	int level = CL_ScopeLevel();
	int stepped = PP_ScopeClampLevel(level + direction);

	if (stepped != level)
	{
		Cvar_SetValue(PP_SCOPE_LEVEL_CVAR, (float)stepped);
	}
}

/* How far the sniper's scope picture is up, 0 when it is not the weapon in hand. */
float
CL_ScopeMaskProgress(void)
{
	return CL_IsSniperEquipped(&cl.frame.playerstate) ? PP_ScopeProgress(&pp_scope) : 0.0f;
}

/* fov before the screen shape adapts it; the player's fov when not aiming. */
float
CL_ScopedFov(void)
{
	return pp_scoped_fov > 0.0f ? pp_scoped_fov : cl.frame.playerstate.fov;
}

/* The fov the zoom works from: the player's own, even from a server that
 * narrows it while aiming. */
float
CL_PlainFov(void)
{
	return pp_plain_fov > 0.0f ? pp_plain_fov : cl.frame.playerstate.fov;
}

static float
CL_ScopeUpdate(const player_state_t *ps, float base_fov)
{
	float dt = cls.rframetime;
	const qboolean wanted = CL_ScopeWanted(ps);

	if (cl_paused->value)
	{
		dt = 0.0f;
	}

	base_fov = PP_ScopePlainFov(&pp_plain_fov, base_fov, wanted);
	pp_scoped_fov = PP_ScopeUpdate(&pp_scope, ps->gunindex,
		CL_IsSniperEquipped(ps), wanted,
		CL_ScopeLevel(), base_fov, dt);
	return pp_scoped_fov;
}

void
CL_CalcViewValues(entity_t *view_weapon)
{
	int i;
	float lerp, backlerp, ifov;
	player_state_t *ps = &cl.frame.playerstate;
	const player_state_t *ops = CL_PreviousPlayerState(&cl.frame, cl.frames);
	vec3_t player_origin;
	vec3_t base_viewangles;
	vec3_t view_offset, view_kick;

	if(cl_paused->value){
		lerp = 1.0f;
	}
	else
	{
		lerp = cl.lerpfrac;
	}

	if (cl.view_offsets.valid && cl_predict->value && !cl.attractloop && !cl_paused->value)
	{
		CL_ViewOffsets(&cl.view_offsets, cls.realtime, view_offset, view_kick);
	}
	else
	{
		VectorLerp(ops->viewoffset, ps->viewoffset, lerp, view_offset);
		VectorLerp(ops->kick_angles, ps->kick_angles, lerp, view_kick);
	}

	/* calculate the origin */
	if ((cl_predict->value) && !(cl.frame.playerstate.pmove.pm_flags & PMF_NO_PREDICTION))
	{
		/* use predicted values */
		unsigned delta;

		/* A packet can arrive while the snapshot clock is clamped. Still
		 * give a correction its full interval to settle on screen. */
		backlerp = cl_paused->value ? 0.0f :
			1.0f - CL_ViewFraction(cls.realtime, cl.prediction_error_time, cl.serverframetime);

		VectorCopy(cl.predicted_origin, player_origin);
		qboolean riding = (cl.predicted_pm_flags & PMF_ON_GROUND) &&
			CL_RemoteDeckView(&cl.remote_motion, player_origin);
		for (i = 0; i < 3; i++)
		{
			/* The server's horizontal push is already in the deck pose.
			 * Applying it again as a prediction miss makes the view judder. */
			cl.refdef.vieworg[i] = player_origin[i];
			if (!riding || i == 2)
				cl.refdef.vieworg[i] -= backlerp * cl.prediction_error[i];
		}
		if (cl.remote_motion.interval && ps->pmove.pm_type == PM_NORMAL &&
			!(ps->pmove.pm_flags & PMF_TIME_TELEPORT))
			CL_DeckTransition(&cl.remote_motion, cls.realtime, riding, cl.refdef.vieworg);
		else
			cl.remote_motion.rider.valid = false;
		VectorAdd(cl.refdef.vieworg, view_offset, cl.refdef.vieworg);

		/* smooth out stair climbing */
		delta = cls.realtime - cl.predicted_step_time;

		if (delta < 100)
		{
			cl.refdef.vieworg[2] -= cl.predicted_step * (100 - delta) * 0.01;
		}
	}
	else
	{
		/* just use interpolated values */
		cl.remote_motion.rider.valid = false;
		for (i = 0; i < 3; i++)
		{
			cl.refdef.vieworg[i] = ops->pmove.origin[i] * 0.125 +
				ops->viewoffset[i] + lerp * (ps->pmove.origin[i] * 0.125 +
						ps->viewoffset[i] - (ops->pmove.origin[i] * 0.125 +
							ops->viewoffset[i]));
			player_origin[i] = ops->pmove.origin[i] * 0.125f +
				lerp * (ps->pmove.origin[i] * 0.125f - ops->pmove.origin[i] * 0.125f);
		}
	}

	/* if not running a demo or on a locked frame, add the local angle movement */
	if (cl.frame.playerstate.pmove.pm_type < PM_DEAD)
	{
		/* use predicted values */
		for (i = 0; i < 3; i++)
		{
			cl.refdef.viewangles[i] = cl.predicted_angles[i];
		}

		/* a climber's camera trails the free crosshair */
		PP_LadderAimCamera(CL_LadderAim(), cl.refdef.viewangles);
		VectorCopy(cl.refdef.viewangles, base_viewangles);
	}
	else
	{
		/* just use interpolated values */
		for (i = 0; i < 3; i++)
		{
			cl.refdef.viewangles[i] = LerpAngle(ops->viewangles[i],
					ps->viewangles[i], lerp);
			base_viewangles[i] = cl.refdef.viewangles[i];
		}
	}

	if (cl_kickangles->value)
	{
		VectorAdd(cl.refdef.viewangles, view_kick, cl.refdef.viewangles);
	}

	if (ps->pmove.pm_type == PM_VEHICLE)
	{
		CL_ApplyGroundVehicleView(&cl.refdef, &cl.frame, ops, cl_parse_entities, lerp, cl.viewangles);
	}
	else if (PP_HelicopterPilot(ps))
	{
		CL_ApplyHelicopterView(&cl.refdef, &cl.frame, cl_parse_entities, cl_entities,
			cl_numentities, cl.playernum, lerp, cl.viewangles);
	}
	else if (ps->stats[STAT_DM_MOUNT])
	{
		CL_ApplyMountView(&cl.refdef, &cl.frame, cl_parse_entities);
	}
	else if (CL_MFlashTuneCameraActive())
	{
		vec3_t cam_angles, cam_forward, cam_right, cam_up;
		vec3_t target, desired, to_target;
		trace_t tr;
		float cam_back = cl_mflash_tune_cam_back ? cl_mflash_tune_cam_back->value : 105.0f;
		float cam_right_off = cl_mflash_tune_cam_right ? cl_mflash_tune_cam_right->value : 95.0f;
		float cam_up_off = cl_mflash_tune_cam_up ? cl_mflash_tune_cam_up->value : 16.0f;
		float target_up = cl_mflash_tune_target_up ? cl_mflash_tune_target_up->value : 24.0f;
		int tune_mode = (int)cl_mflash_tune_mode->value;

		if (tune_mode == 2)
		{
			cam_right_off = -fabsf(cam_right_off);
		}
		else if (tune_mode == 3)
		{
			cam_right_off = 0.0f;
			cam_back *= 1.35f;
		}
		else
		{
			cam_right_off = fabsf(cam_right_off);
		}

		VectorCopy(base_viewangles, cam_angles);
		AngleVectors(cam_angles, cam_forward, cam_right, cam_up);

		VectorCopy(player_origin, target);
		target[2] += target_up;

		VectorCopy(target, desired);
		VectorMA(desired, -cam_back, cam_forward, desired);
		VectorMA(desired, cam_right_off, cam_right, desired);
		VectorMA(desired, cam_up_off, cam_up, desired);

		tr = CL_PMTrace(target, vec3_origin, vec3_origin, desired);
		VectorCopy(tr.endpos, cl.refdef.vieworg);

		if (tr.fraction < 1.0f)
		{
			VectorMA(cl.refdef.vieworg, 4.0f, tr.plane.normal, cl.refdef.vieworg);
		}

		if (!cl_mflash_tune_lookat || (cl_mflash_tune_lookat->value > 0.0f))
		{
			VectorSubtract(target, cl.refdef.vieworg, to_target);
			AngleVectors2(to_target, cl.refdef.viewangles);
		}
	}

	AngleVectors(cl.refdef.viewangles, cl.v_forward, cl.v_right, cl.v_up);

	/* interpolate field of view */
	ifov = ops->fov + lerp * (ps->fov - ops->fov);
	ifov = CL_ScopeUpdate(ps, ifov);
	cl.refdef.fov_x = CL_AdaptFov(ifov, cl.refdef.width, cl.refdef.height);

	/* don't interpolate blend color */
	for (i = 0; i < 4; i++)
	{
		cl.refdef.blend[i] = ps->blend[i];
	}

	/* add the weapon */
	CL_AddViewWeapon(ps, ops, view_weapon);
}

/*
 * Emits all entities, particles, and lights to the refresh
 */
void
CL_CalcRenderLerp(void)
{
	if (cls.state != ca_active)
	{
		return;
	}

	if (cl.time > cl.frame.servertime)
	{
		if (cl_showclamp->value)
		{
			Com_Printf("high clamp %i\n", cl.time - cl.frame.servertime);
		}

		cl.time = cl.frame.servertime;
		cl.lerpfrac = 1.0;
	}
	else if (cl.time < cl.frame.servertime - cl.serverframetime)
	{
		if (cl_showclamp->value)
		{
			Com_Printf("low clamp %i\n", cl.frame.servertime - cl.serverframetime - cl.time);
		}

		cl.time = cl.frame.servertime - cl.serverframetime;
		cl.lerpfrac = 0;
	}
	else
	{
		cl.lerpfrac = 1.0 - (cl.frame.servertime - cl.time) / (float)cl.serverframetime;
	}

	if (cl_timedemo->value)
	{
		cl.lerpfrac = 1.0;
	}

	CL_AdvanceRemoteMotion(&cl.remote_motion, cls.realtime);
	if (cl_showclamp->value >= 2)
	{
		double playback = cl.remote_motion.interval ?
			CL_RemotePlayerTime(&cl.remote_motion) : cl.time;
		Com_Printf("motion now=%u snapshot=%d legacy=%d playback=%.2f\n",
			(unsigned)cls.realtime, cl.frame.servertime, cl.time, playback);
	}
}

void
CL_AddEntities(void)
{
	entity_t view_weapon = {0};

	if (cls.state != ca_active)
	{
		return;
	}
	CL_PerfBeginPrepare();
	CL_CalcRenderLerp();
	CL_CalcViewValues(&view_weapon);
	if (CL_BeginSharedEffects())
	{
		CL_QueueEntityEffects(&cl.frame, 0);
		CL_EmitQueuedEntityEffects();
		CL_PrepareTEnts();
		CL_PrepareViewBeamParticles();
		CL_PrepareParticles();
	}
	CL_AddPacketEntities(&cl.frame);
	CL_AddViewTEnts(view_weapon.model ? &view_weapon : NULL);
	CL_AddParticles();
	CL_AddDLights();
	CL_AddLightStyles();
	CL_PerfEndPrepare();
}

/*
 * Called to get the sound spatialization
 */
void
CL_GetEntitySoundVelocity(int ent, vec3_t vel)
{
	centity_t *old;

	if ((ent < 0) || (ent >= cl_numentities))
	{
		VectorClear(vel);
		return;
	}

	old = &cl_entities[ent];

	VectorSubtract(old->current.origin, old->prev.origin, vel);
}

void
CL_GetViewVelocity(vec3_t vel)
{
	// restore value from 12.3 fixed point
	const float scale_factor = 1.0f / 8.0f;

	vel[0] = (float)cl.frame.playerstate.pmove.velocity[0] * scale_factor;
	vel[1] = (float)cl.frame.playerstate.pmove.velocity[1] * scale_factor;
	vel[2] = (float)cl.frame.playerstate.pmove.velocity[2] * scale_factor;
}
