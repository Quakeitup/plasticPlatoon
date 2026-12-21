/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../header/client.h"
#include "vr.h"
#include "vr_math.h"

/* The soldier attachments have no baked-in arms. Their first-frame grip
 * anchors come from the player mesh manifests under tools/assets. */
typedef struct
{
	const char *view_path, *model_path;
	vec3_t anchor;
	struct model_s *model;
	const float *muzzle;
} attachment_t;

#define HELD(view, name, x, y, z) {"models/weapons/v_" view "/tris.md2", \
	"players/soldier/w_" name ".md2", {x, y, z}, NULL, NULL}
#define STANDARD(view, name) HELD(view, name, 10.2f, -4.75f, 12.8f)
static attachment_t attachments[] = {
	HELD("blast", "blaster", 9.33f, -4.99f, 12.38f),
	HELD("machn", "machinegun", 10.4f, -5.01f, 13.14f),
	HELD("knife", "knife", 9.33f, -4.99f, 12.38f),
	STANDARD("shotg", "shotgun"),
	STANDARD("shotg2", "sshotgun"),
	HELD("thunderhead", "thunderhead", 10.2f, -4.75f, 13.3f),
	STANDARD("smg", "smg"),
	STANDARD("chain", "chaingun"),
	STANDARD("launch", "glauncher"),
	STANDARD("rocket", "rlauncher"),
	{"models/weapons/v_hyperb/tris.md2", "models/vr/wand.md2", {0, 0, 0}, NULL, NULL},
	STANDARD("rail", "railgun"),
	STANDARD("bfg", "bfg"),
	{"models/weapons/v_handgr/tris.md2", "models/vr/grenade.md2", {0, 0, 0}, NULL, NULL}
};
#undef STANDARD
#undef HELD

static struct model_s *hands[2], *claws[2], *fists[2];

void
VR_RegisterHands(void)
{
	/* build_vr_hands.py centers the standalone wand on GRIP at 0.30 scale. */
	static const vec3_t wand_tip = {17.4f, 0, 2.4f};
	hands[0] = R_RegisterModel("models/vr/hand_r.md2");
	hands[1] = R_RegisterModel("models/vr/hand_l.md2");
	claws[0] = R_RegisterModel("models/zombie/right.md2");
	claws[1] = R_RegisterModel("models/zombie/left.md2");
	fists[0] = R_RegisterModel("models/zombie/fist_r.md2");
	fists[1] = R_RegisterModel("models/zombie/fist_l.md2");
	for (size_t i = 0; i < ARRLEN(attachments); ++i)
	{
		attachments[i].model = R_RegisterModel(attachments[i].model_path);
		attachments[i].muzzle = !strcmp(attachments[i].model_path, "models/vr/wand.md2") ?
			wand_tip : CL_HeldMuzzlePoint(attachments[i].model_path);
	}
}

/* One-based, so a cleared effect has no tracked attachment. Latch the
 * firing hand when the event arrives, before its animation advances. */
int
VR_FlashHand(void)
{
	int hand = VR_AimHand();
	const player_state_t *ps = &cl.frame.playerstate;
	if (hand < 0 || !ps->gunindex || ps->stats[STAT_DM_MOUNT]) return 0;
	if (CL_DualPistols(ps) && ps->gunframe == 5 && !CL_FirePredict_Pending())
		hand = 1 - hand;
	return hand + 1;
}

static const attachment_t *
HeldModel(const player_state_t *ps)
{
	if (ps->gunindex <= 0 || ps->gunindex >= MAX_MODELS) return NULL;
	const char *name = cl.configstrings[CS_MODELS + ps->gunindex];
	for (size_t i = 0; i < ARRLEN(attachments); ++i)
		if (attachments[i].model && !Q_stricmp(name, attachments[i].view_path))
			return &attachments[i];
	return NULL;
}

/* Append only to this frame's stereo copy. A paused client can reuse its
 * scene across many frames, even after a grip loses tracking. Normal world
 * depth keeps the hands behind nearby walls in both eyes. */
void
VR_AddHands(refdef_t *scene, XrVector3f head, float yaw, const vec3_t center)
{
	const player_state_t *ps = &cl.frame.playerstate;
	int primary = VR_AimHand();
	if (primary < 0 || !scene->entities || !cl_gun->value || !cl_add_entities->value ||
		cl_skip_view_weapon || ps->pmove.pm_type != PM_NORMAL || ps->stats[STAT_SPECTATOR] ||
		ps->stats[STAT_DM_MOUNT] || (ps->pmove.pm_flags & PMF_COOP_DOWNED)) return;

	vec3_t aim;
	bool aiming = VR_ControllerAim(aim);
	/* A role change can arrive while the previous weapon is still selected. */
	bool infected = PP_InfectedView(ps->stats);
	const attachment_t *held = aiming && !infected ? HeldModel(ps) : NULL;
	const clientinfo_t *owner = CL_ColorClientinfo(cl.playernum);
	for (int i = 0; i < 2; ++i)
	{
		int hand = i ? 1 - primary : primary;
		XrPosef pose;
		bool squeezed;
		struct model_s *model = infected && claws[hand] ? claws[hand] : hands[hand];
		if (infected && ps->stats[STAT_DM_ULTIMATE] == ZULT_MONSTROSITY &&
			ps->stats[STAT_DM_CHARGE] < 0 && fists[hand])
			model = fists[hand];
		if (!model || !VR_GripPose(hand, &pose, &squeezed)) continue;
		bool carrying = held && (!i || CL_DualPistols(ps));
		if (scene->num_entities > MAX_ENTITIES - (carrying ? 2 : 1)) continue;

		entity_t ent = {.model = model, .flags = RF_MINLIGHT | RF_NOSHADOW};
		VR_Offset(pose.position, head, yaw, ent.origin);
		if (VectorLength(ent.origin) > 1.5f * VR_UNITS_PER_METER) continue;
		VectorAdd(ent.origin, center, ent.origin);
		VectorCopy(ent.origin, ent.oldorigin);
		vec3_t angles;
		if (!i && aiming)
			VectorCopy(aim, angles);
		else
		{
			VR_Angles(pose.orientation, angles);
			angles[YAW] += yaw;
		}
		/* GL3_RotateForEntity negates alias roll. Calculate the attachment
		 * in the original pose basis, then submit both models in GL space. */
		VectorSet(ent.angles, angles[PITCH], angles[YAW], -angles[ROLL]);
		if (infected)
		{
			ent.frame = ent.oldframe = squeezed || ps->gunframe != 0;
			if (!claws[hand]) ent.flags |= RF_PP_INFECTED;
			CL_ZombieHands(&ent, ps, claws[hand] ? owner : NULL);
		}
		else
		{
			ent.frame = ent.oldframe = carrying || squeezed || (held && i && VR_WeaponBraced());
			ent.skin = CL_PlayerWeaponSkin(owner, "models/weapons/v_machn/tris.md2");
		}
		scene->entities[scene->num_entities++] = ent;
		if (!carrying) continue;

		vec3_t forward, right, up;
		AngleVectors(angles, forward, right, up);
		VectorMA(ent.origin, -held->anchor[0], forward, ent.origin);
		VectorMA(ent.origin,  held->anchor[1], right, ent.origin);
		VectorMA(ent.origin, -held->anchor[2], up, ent.origin);
		VectorCopy(ent.origin, ent.oldorigin);
		ent.frame = ent.oldframe = 0;
		ent.model = held->model;
		/* The standalone wand uses the view atlas. The grenade has its own atlas. */
		ent.skin = CL_PlayerWeaponSkin(owner, !strcmp(held->model_path, "models/vr/wand.md2") ?
			held->view_path : held->model_path);
		scene->entities[scene->num_entities++] = ent;
		if (held->muzzle)
		{
			vec3_t tip;
			VectorMA(ent.origin, held->muzzle[0], forward, tip);
			VectorMA(tip, -held->muzzle[1], right, tip);
			VectorMA(tip, held->muzzle[2], up, tip);
			CL_AddVRMuzzleFlashes(scene, hand + 1, tip, angles);
		}
	}
}
