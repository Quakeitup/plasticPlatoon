/* Run the production viewmodel path without a renderer. */
#include "../../src/client/cl_entities.c"
#include <assert.h>

client_state_t cl;
client_static_t cls;
centity_t *cl_entities;
int cl_numentities;
static cvar_t enabled = {.value = 1}, disabled;
cvar_t *cl_gun = &enabled, *cl_predict = &enabled, *cl_paused = &disabled;
cvar_t *cl_mflash_tune_mode, *cl_mflash_tune_show_viewmodel;
qboolean cl_skip_view_weapon;
int pp_viewmodel_muzzle_seq, pp_viewmodel_muzzle_rounds;
struct model_s *gun_model;

qboolean SS_IsSessionActive(void) { return false; }
qboolean CL_FirePredict_Pending(void) { return false; }
qboolean CL_FirePredict_GunFrame(int index, int *frame, int *old, float *lerp)
{
	(void)index; (void)frame; (void)old; (void)lerp;
	return false;
}
const pp_ladder_aim_t *CL_LadderAim(void) { return NULL; }
const clientinfo_t *CL_ColorClientinfo(int playernum) { (void)playernum; return NULL; }
struct image_s *CL_ZombieGear(const clientinfo_t *ci) { (void)ci; return NULL; }
struct image_s *CL_ZombiePaint(const clientinfo_t *owner) { (void)owner; return NULL; }
struct image_s *CL_PlayerWeaponSkin(const clientinfo_t *owner, const char *model)
{
	(void)owner; (void)model;
	return NULL;
}
void V_AddEntity(entity_t *ent) { assert(ent->flags & RF_WEAPONMODEL); }

static void
CheckCamera(void)
{
	for (int interval = 25; interval <= 100; interval *= 2)
	{
		view_offsets_t view = {0};
		player_state_t ps = {0};
		vec3_t offset, kick;
		ps.viewoffset[2] = 22;
		CL_RecordViewOffsets(&view, &ps, 1000, interval);
		ps.viewoffset[2] = 24;
		ps.kick_angles[PITCH] = -4;
		for (int t = 0; t <= 100; t += 5)
		{
			if (t % interval == 0)
				CL_RecordViewOffsets(&view, &ps, 1100 + t, interval);
			CL_ViewOffsets(&view, 1100 + t, offset, kick);
			assert(fabsf(offset[2] - (22 + t * 0.02f)) < 0.001f);
			assert(fabsf(kick[PITCH] + t * 0.04f) < 0.001f);
		}
		/* Early arrivals begin at the pose already on screen. */
		ps.viewoffset[2] = 22;
		CL_RecordViewOffsets(&view, &ps, 1300, interval);
		ps.viewoffset[2] = 26;
		CL_RecordViewOffsets(&view, &ps, 1350, interval);
		CL_ViewOffsets(&view, 1350, offset, kick);
		assert(offset[2] == 23);
		CL_ViewOffsets(&view, 1400, offset, kick);
		assert(offset[2] == 24.5f);
		ps.viewoffset[2] = 4;
		CL_RecordViewOffsets(&view, &ps, 1450, interval);
		CL_ViewOffsets(&view, 1450 + interval, offset, kick);
		assert(offset[2] == 4);
		ps.pmove.origin[0] = 500 * 8;
		ps.viewoffset[2] = 22;
		CL_RecordViewOffsets(&view, &ps, 1600, interval);
		CL_ViewOffsets(&view, 1600, offset, kick);
		assert(offset[2] == 22);
		ps.pmove.pm_type = PM_VEHICLE;
		CL_RecordViewOffsets(&view, &ps, 1625, interval);
		assert(!view.valid);
	}
	puts("Camera motion spans the full game step at 10/20/40 Hz and resets on teleports");
}

static void
CheckSway(void)
{
	vec3_t angles = {0, 359, 0}, result;
	view_sway_t sway = {0};
	CL_ViewSway(&sway, 0, angles, 0, 0, result);
	angles[YAW] = 1;
	CL_ViewSway(&sway, 10, angles, 0, 0, result);
	assert(result[YAW] < -0.8f && result[YAW] > -1.0f);
	for (unsigned t = 20; t <= 250; t += 10)
		CL_ViewSway(&sway, t, angles, 0, 0, result);
	assert(fabsf(result[YAW]) < 0.01f);

	for (int step = 5; step <= 20; step *= 2)
	{
		sway.valid = false;
		CL_ViewSway(&sway, 0, angles, 300, PMF_ON_GROUND, result);
		for (int t = step; t <= 200; t += step)
			CL_ViewSway(&sway, t, angles, 300, PMF_ON_GROUND, result);
		assert(fabsf(result[YAW] - 2.98f) < 0.01f);
	}
	puts("Local sway responds before another snapshot and follows movement at 50/100/200 fps");
}

static entity_t
Draw(unsigned msec)
{
	entity_t gun;
	player_state_t *ps = &cl.frame.playerstate;
	cls.rframetime = msec * 0.001f;
	cls.realtime += msec;
	CL_AddViewWeapon(ps, ps, &gun);
	return gun;
}

static void
CheckAnimation(void)
{
	cl.frame.playerstate.gunindex = cl.gun_anim_index = 1;
	cl.frame.playerstate.gunframe = cl.gun_anim_frame = 5;
	cl.gun_anim_from = 4;
	cl.model_draw[1] = (struct model_s *)(uintptr_t)1;
	strcpy(cl.configstrings[CS_MODELS + 1], "models/weapons/v_smg/tris.md2");
	cl.serverframetime = 25;
	cl.lerpfrac = 1;
	AngleVectors(cl.refdef.viewangles, cl.v_forward, cl.v_right, cl.v_up);
	for (int i = 0; i < 10; ++i)
		Draw(33);

	/* Simulate a stalled snapshot clock during a frame transition. */
	cl.gun_anim_time = cls.realtime;
	for (int t = 10; t <= 100; t += 10)
	{
		entity_t gun = Draw(10);
		assert(gun.oldframe == 4 && gun.frame == 5);
		assert(fabsf(gun.backlerp - (1 - t * 0.01f)) < 0.001f);
	}
	/* A 33 ms render used to erase the entire 22 ms recoil impulse.
	 * Bundled rounds must also leave the next event eligible. */
	pp_viewmodel_muzzle_rounds = 2;
	for (int i = 0; i < 3; ++i)
	{
		++pp_viewmodel_muzzle_seq;
		entity_t gun = Draw(33);
		assert(pp_viewmodel_recoil > 0 && gun.angles[PITCH] < 0);
		Draw(33);
		assert(pp_viewmodel_recoil == 0);
		Draw(34);
		assert(pp_viewmodel_recoil > 0);
	}
	puts("Authored poses continue through packet gaps and every 30 fps burst is visible");

	/* The sight remains on the camera axis even while turning and moving. */
	cls.state = ca_active;
	cls.key_dest = key_game;
	cl.cmd.buttons = BUTTON_ADS;
	cl.view_offsets.valid = true;
	cl.predicted_pm_flags = PMF_ON_GROUND;
	cl.predicted_speed = 300;
	for (int i = 0; i < 10; ++i)
	{
		cl.predicted_angles[YAW] = cl.refdef.viewangles[YAW] = i * 3;
		AngleVectors(cl.refdef.viewangles, cl.v_forward, cl.v_right, cl.v_up);
		entity_t gun = Draw(33);
		if (i >= 6)
			assert(VectorCompare(gun.angles, cl.refdef.viewangles));
	}
	cl.attractloop = true;
	cl.serverframetime = 100;
	cl.gun_anim_time = 1000;
	cl.time = 1050;
	assert(Draw(33).backlerp == 0.5f);
	assert(Draw(33).backlerp == 0.5f);
	assert(!cl.view_sway.valid);
	puts("ADS remains aligned during motion and 10 Hz demos follow the recorded clock");
}

int main(void)
{
	CheckCamera();
	CheckSway();
	CheckAnimation();
	return 0;
}
