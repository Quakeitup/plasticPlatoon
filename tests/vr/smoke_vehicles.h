/* SPDX-License-Identifier: GPL-2.0-or-later
 * Optional single-player runs on the packaged vehicle test maps. Wait for
 * actual server transitions so the test works at different rendering rates.
 */
static void
VehicleFrame(void)
{
	static enum { APPROACH, BOARD, DRIVE, LAND, DISMOUNT } stage;
	static vec3_t start;
	static float heading;
	const player_state_t *ps = &cl.frame.playerstate;
	int layout = ps->stats[STAT_LAYOUTS];
	bool helicopter = !strcmp(Vehicle(), "helicopter"), jeep = !strcmp(Vehicle(), "jeep");
	int hint = helicopter ? LAYOUT_HELICOPTER_BOARD : jeep ? LAYOUT_JEEP_BOARD : LAYOUT_TANK_BOARD;

	assert(stereo < 240);
	if (stereo == 2)
		Cbuf_AddText(helicopter ? "cmd teleport 744 -1370 24\n" :
			jeep ? "cmd teleport 112 -1390 24\n" : "cmd teleport 0 -1380 24\n");
	if (stage == APPROACH && (layout & hint) && !(ps->pmove.pm_flags & PMF_TIME_TELEPORT))
	{
		Cbuf_AddText("+use\n");
		stage = BOARD;
	}
	if (ps->pmove.pm_type == PM_NORMAL)
	{
		if (stage == DISMOUNT)
		{
			puts("VR smoke passed");
			Cbuf_AddText("-use\nquit\n");
		}
		return;
	}
	if (stage == APPROACH || stage == DISMOUNT) return;
	if (helicopter)
	{
		int id = VR_HelicopterEntity(&cl.frame, cl_parse_entities);
		assert(id > 0 && VR_HelicopterPilot(ps));
		/* The range aircraft faces 90 degrees even with Touch pointing aside. */
		assert(fabsf(SHORT2ANGLE(ps->pmove.delta_angles[YAW]) - 90) < .1f);
		const centity_t *body = &cl_entities[id];
		float z = body->prev.origin[2] + cl.lerpfrac * (body->current.origin[2] - body->prev.origin[2]);
		assert(fabsf(left_origin[2] - z - 16) < .1f);
	}
	else
	{
		assert(ps->pmove.pm_type == PM_VEHICLE && VR_TankDriver(ps) == !jeep);
		assert(fabsf(left_origin[2] - ps->pmove.origin[2] * .125f - (jeep ? 44 : 68)) < 1);
	}
	if (stage == BOARD)
	{
		/* Even with no button presses yet, hints must use Touch bindings. */
		assert(Key_UsingGamepad());
		VectorCopy(left_origin, start);
		heading = eye_yaw;
		Cbuf_AddText(helicopter ? "-use\n+moveup\n" : "-use\n+forward\n+moveright\n");
		stage = DRIVE;
	}
	else if (stage == DRIVE)
	{
		if (helicopter ? (layout & LAYOUT_HELICOPTER_LANDED) || left_origin[2] < start[2] + 16 :
			hypotf(left_origin[0] - start[0], left_origin[1] - start[1]) < 16) return;
		if (jeep) assert(fabsf(remainderf(eye_yaw - heading, 360)) > 1);
		else assert(fabsf(remainderf(eye_yaw - 90 - HeadYaw(), 360)) < .1f);
		Capture(&vr.eyes[0], "left.rgba");
		Capture(&vr.eyes[1], "right.rgba");
		Capture(&vr.hud, "hud.rgba");
		Cbuf_AddText(helicopter ? "-moveup\n+movedown\n" : "-forward\n-moveright\n+use\n");
		stage = helicopter ? LAND : DISMOUNT;
	}
	else if (stage == LAND && (layout & LAYOUT_HELICOPTER_LANDED))
	{
		Cbuf_AddText("-movedown\n+use\n");
		stage = DISMOUNT;
	}
}
