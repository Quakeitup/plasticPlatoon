/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include "../../src/client/vr/vr_hands.c"
#include "../../src/client/cl_tempentities.c"

client_state_t cl;
static cvar_t enabled = {.value = 1};
cvar_t *cl_gun = &enabled, *cl_add_entities = &enabled;
cvar_t *cl_add_lights = &enabled;
cdlight_t cl_dlights[MAX_DLIGHTS];
static dlight_t lights[MAX_DLIGHTS];
static bool predicting;
qboolean CL_FirePredict_Pending(void) { return predicting; }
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
struct image_s *CL_ZombieGear(const clientinfo_t *ci) { (void)ci; return NULL; }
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
	refdef_t scene = {.num_entities = existing, .entities = entities, .dlights = lights};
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
		assert((attachments[i].muzzle != NULL) ==
			(!strstr(attachments[i].view_path, "v_knife") && !strstr(attachments[i].view_path, "v_handgr")));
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
	strcpy(cl.configstrings[CS_MODELS + 1], "models/weapons/v_knife/tris.md2");
	ps->stats[STAT_MATCH_MODE] = MATCH_ZOMBIES;
	ps->stats[STAT_OBJECTIVE_A+1] = 1;
	/* No stale knife on the first infected snapshot. Both hands use the
	 * claws' own material and switch from the open to the striking pose. */
	assert(draw(0) == 2);
	for (int i = 0; i < 2; ++i)
	{
		assert(entities[i].model == claws[i] && !entities[i].frame);
		assert(!entities[i].skin && !(entities[i].flags & RF_PP_INFECTED));
	}
	strcpy(cl.configstrings[CS_MODELS + 1], "models/zombie/claws.md2");
	ps->gunframe = 13;
	primary = 1;
	assert(draw(0) == 2 && entities[0].model == claws[1] && entities[1].model == claws[0]);
	assert(entities[0].frame == 1 && entities[1].frame == 1);
	ps->stats[STAT_DM_ULTIMATE] = ZULT_INVISIBILITY;
	ps->stats[STAT_DM_CHARGE] = -1;
	assert(draw(0) == 2);
	for (int i = 0; i < 2; ++i)
		assert((entities[i].flags & RF_TRANSLUCENT) && entities[i].alpha == .11f);
	ps->stats[STAT_DM_ULTIMATE] = ZULT_MONSTROSITY;
	ps->stats[STAT_DM_CHARGE] = -60;
	assert(draw(0) == 2 && entities[0].model == fists[1] && entities[1].model == fists[0]);
	assert(!((entities[0].flags | entities[1].flags) & RF_TRANSLUCENT));
	assert(!entities[0].skin && !entities[1].skin);
	ps->stats[STAT_DM_CHARGE] = 0;
	struct model_s *left = claws[1];
	claws[1] = NULL;
	assert(draw(0) == 2 && entities[0].model == hands[1] && (entities[0].flags & RF_PP_INFECTED));
	claws[1] = left;
	ps->gunframe = primary = 0;
	ps->stats[STAT_OBJECTIVE_A+1] = 0;
	strcpy(cl.configstrings[CS_MODELS + 1], "models/weapons/v_knife/tris.md2");
	assert(draw(0) == 3);
	for (int i = 0; i < 3; ++i) assert(!(entities[i].flags & RF_PP_INFECTED));
	ps->stats[STAT_MATCH_MODE] = MATCH_DEATHMATCH;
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
	ps->gunframe = 5;
	assert(VR_FlashHand() == 1);
	predicting = true;
	assert(VR_FlashHand() == 2);
	predicting = false;
	for (int i = 0; i < 3; i++)
	{
		cl_explosions[i].type = ex_mflash_cone_h + i;
		cl_explosions[i].vr_hand = VR_FlashHand();
		cl_explosions[i].muzzle_view_gun = ps->gunindex;
	}
	cl_dlights[0] = (cdlight_t){.vr_hand = 1, .vr_gun = 1, .radius = 100};
	ps->gunframe = 11; /* Active flash stays on the original hand. */
	ps->rdflags = RDF_UNDERWATER;
	assert(draw(0) == 7);
	vec3_t f, r, u, point;
	const float *tip = CL_HeldMuzzlePoint("w_blaster.md2");
	AngleVectors(entities[3].angles, f, r, u);
	VectorMA(entities[3].origin, tip[0], f, point);
	VectorMA(point, -tip[1], r, point);
	VectorMA(point, tip[2], u, point);
	for (int i = 4; i < 7; ++i)
	{
		assert(VectorCompare(point, entities[i].origin) && VectorCompare(point, entities[i].oldorigin));
		assert(!(entities[i].flags & (RF_WEAPONMODEL | RF_DEPTHHACK)));
	}
	assert(VectorCompare(point, lights[0].origin) && lights[0].intensity == 100);
	assert(VectorCompare(point, CL_TrackedMuzzle(1, ps->gunindex)->point));
	assert(!CL_TrackedMuzzle(1, ps->gunindex + 1));
	cl.time += 80;
	assert(!CL_TrackedMuzzle(1, ps->gunindex));
	assert(entities[5].angles[ROLL] == entities[4].angles[ROLL] + 90);
	grips[0].position.x += .1f;
	assert(draw(0) == 7 && !VectorCompare(point, entities[4].origin));
	assert(draw(MAX_ENTITIES - 5) == MAX_ENTITIES);
	cl_explosions[0].muzzle_view_gun = 2;
	assert(draw(0) == 6);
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
