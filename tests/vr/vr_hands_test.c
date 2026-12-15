/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include "../../src/client/vr/vr_hands.c"

client_state_t cl;
static cvar_t enabled = {.value = 1};
cvar_t *cl_gun = &enabled, *cl_add_entities = &enabled;
qboolean cl_skip_view_weapon;
static entity_t entities[MAX_ENTITIES];
static int primary;
static bool braced;
static vec3_t aim = {20, 120, -23};
static XrPosef grips[2] = {
	{{0, 0, 0, 1}, {.25f, -.25f, -.5f}},
	{{0, 0, 0, 1}, {-.25f, -.25f, -.5f}}
};

struct model_s *R_RegisterModel(const char *name)
{
	return (struct model_s *)name;
}
const clientinfo_t *CL_ColorClientinfo(int n) { return &cl.baseclientinfo; }
struct image_s *CL_PlayerWeaponSkin(const clientinfo_t *ci, const char *name)
{
	assert(ci == &cl.baseclientinfo);
	return (struct image_s *)name;
}
int VR_AimHand(void) { return primary; }
bool VR_WeaponBraced(void) { return braced; }
bool VR_ControllerAim(vec3_t angles)
{
	VectorCopy(aim, angles);
	return true;
}
bool VR_GripPose(int i, XrPosef *out, bool *squeezed)
{
	*out = grips[i];
	*squeezed = false;
	return true;
}

static int draw(int existing)
{
	refdef_t scene = {.num_entities = existing, .entities = entities};
	VR_AddHands(&scene, (XrVector3f){0}, 90, (vec3_t){10, 20, 30});
	return scene.num_entities;
}

int main(void)
{
	player_state_t *ps = &cl.frame.playerstate;
	ps->gunindex = 1;
	VR_RegisterHands();
	for (int i = 0; i < ARRLEN(attachments); ++i)
	{
		strcpy(cl.configstrings[CS_MODELS + 1], attachments[i].view_path);
		assert(draw(0) == 3);
		assert(entities[0].model == hands[0] && entities[0].frame == 1);
		assert(entities[2].model == hands[1] && entities[2].frame == 0);
		assert(entities[1].model == attachments[i].model);
		assert(!(entities[1].flags & (RF_DEPTHHACK | RF_WEAPONMODEL)));
		assert(fabsf(entities[0].origin[0] - 18) < .001f);
		assert(fabsf(entities[0].origin[1] - 36) < .001f);
		assert(fabsf(entities[0].origin[2] - 22) < .001f);
		assert(fabsf(entities[2].origin[0] - 2) < .001f);
		assert(entities[0].angles[ROLL] == -aim[ROLL] && entities[2].angles[YAW] == 90);
		vec3_t forward, right, up, anchor;
		assert(entities[1].angles[ROLL] == -aim[ROLL]);
		AngleVectors(aim, forward, right, up);
		VectorMA(entities[1].origin, attachments[i].anchor[0], forward, anchor);
		VectorMA(anchor, -attachments[i].anchor[1], right, anchor);
		VectorMA(anchor, attachments[i].anchor[2], up, anchor);
		VectorSubtract(anchor, entities[0].origin, anchor);
		assert(VectorLength(anchor) < .001f);
	}
	strcpy(cl.configstrings[CS_MODELS + 1], "models/weapons/v_blast/tris.md2");
	braced = true;
	assert(draw(0) == 3 && entities[2].model == hands[1] && entities[2].frame == 1);
	braced = false;
	ps->stats[STAT_DM_PERKS] = 1 << PERK_DUAL_PISTOLS;
	/* Each pistol shares its own hand's orientation, including the off hand. */
	grips[1].orientation = (XrQuaternionf){0, sinf(.25f), 0, cosf(.25f)};
	assert(draw(0) == 4 && entities[2].model == hands[1]);
	assert(VectorCompare(entities[2].angles, entities[3].angles));
	assert(fabsf(entities[2].angles[PITCH]) < .01f);
	assert(fabsf(entities[2].angles[YAW] - 90 - .5f * VR_DEGREES) < .01f);
	primary = 1;
	assert(draw(0) == 4 && entities[0].model == hands[1] && entities[1].model == entities[3].model);
	assert(draw(MAX_ENTITIES - 1) == MAX_ENTITIES - 1);
	grips[0].position.z = 10;
	assert(draw(0) == 2 && entities[0].model == hands[1]);
	ps->pmove.pm_type = PM_VEHICLE;
	assert(draw(0) == 0);
	ps->pmove.pm_type = PM_NORMAL;
	primary = -1;
	assert(draw(0) == 0);
	puts("VR hand transforms, equipment anchors, handedness and entity limits passed");
}
