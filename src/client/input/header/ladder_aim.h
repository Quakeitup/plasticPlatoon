#ifndef PP_CLIENT_LADDER_AIM_H
#define PP_CLIENT_LADDER_AIM_H

/* Aiming while climbing a ladder (PMF_ON_LADDER).
 *
 * The crosshair moves freely on screen. The mouse, the right stick and the
 * gyro move the aim as always, but the camera stays put until the crosshair
 * is pushed past the edge of a box around the middle of the view; then the
 * camera turns. The sent command angles are the aim, so the server fires
 * where the crosshair points and never needs to know about the camera.
 *
 * Sideways movement (A and D, the left stick) turns the camera and the aim
 * together instead, and forward and back climb. Until the player aims during
 * a climb, climbing tilts the camera toward the way they go, up to a limit.
 *
 * Angles here are input angles, without delta_angles, unless they are called
 * world angles. */

typedef struct
{
	qboolean active;  /* on a ladder at the last update */
	qboolean manual;  /* the player aimed during this climb: no more tilting */
	float aimed;      /* degrees the player has aimed during this climb */
	float offset[2];  /* aim minus camera, PITCH and YAW */
} pp_ladder_aim_t;

typedef struct
{
	qboolean on_ladder;
	float ladder_yaw;   /* world yaw that faces the ladder */
	float delta_pitch;  /* delta_angles, input to world */
	float delta_yaw;
	float seconds;
	float fov_x;        /* the camera's field of view */
	float fov_y;
	float box;          /* free-aim box, a fraction of half the view; 0 keeps the crosshair centred */
	float tilt;         /* furthest climbing tilts the camera, degrees; 0 never */
	float yaw_speed;    /* degrees per second at full sideways input */
	float pitch_speed;  /* degrees per second the camera tilts */
	float side_speed;   /* sidemove of a full-speed turn */
	qboolean ads;       /* aiming down sights swings the camera onto the aim */
} pp_ladder_aim_input_t;

#define PP_LADDER_AIM_MANUAL 1.5f /* degrees of aiming that stop the tilt */

static inline float
PP_LadderAimNormalize(float angle)
{
	return PM_LadderAngleDelta(angle, 0);
}

/* Half the box in degrees, for a field of view. */
static inline float
PP_LadderAimLimit(float box, float fov)
{
	if ((box <= 0) || !(fov > 1) || (fov >= 179))
	{
		return 0;
	}

	return atanf(Q_clamp(box, 0.0f, 1.0f) * tanf(fov * (float)(M_PI / 360.0))) *
		(float)(180.0 / M_PI);
}

/* Run once per input frame, after every look input has changed `angles`.
 * `devices_from` is `angles` before the mouse, sticks and gyro ran: what
 * they added moves the crosshair. Sideways movement in `cmd` becomes
 * turning. */
static inline void
PP_LadderAimUpdate(pp_ladder_aim_t *state, vec3_t angles,
	const vec3_t devices_from, usercmd_t *cmd, const pp_ladder_aim_input_t *in)
{
	float delta[2], limit[2], aim_pitch, aim_yaw, camera, clamped;

	if (!in->on_ladder)
	{
		if (state->active)
		{
			/* off the ladder the aim is the camera again: the crosshair goes
			 * back to the middle and the view stays where it was */
			angles[PITCH] -= state->offset[0];
			angles[YAW] -= state->offset[1];
		}

		memset(state, 0, sizeof(*state));
		return;
	}

	if (!state->active)
	{
		memset(state, 0, sizeof(*state));
		state->active = true;
	}

	/* the aim devices moved the crosshair */
	delta[0] = angles[PITCH] - devices_from[PITCH];
	delta[1] = PP_LadderAimNormalize(angles[YAW] - devices_from[YAW]);
	state->offset[0] += delta[0];
	state->offset[1] += delta[1];
	state->aimed += fabsf(delta[0]) + fabsf(delta[1]);

	if (in->ads || (state->aimed > PP_LADDER_AIM_MANUAL))
	{
		state->manual = true;
	}

	/* sideways input turns the camera and the aim together */
	if (cmd->sidemove && (in->side_speed > 0))
	{
		float turn = Q_clamp(cmd->sidemove / in->side_speed, -1.0f, 1.0f);

		angles[YAW] -= turn * in->yaw_speed * in->seconds;
		cmd->sidemove = 0;
	}

	/* aiming down sights swings the camera onto the aim */
	if (in->ads)
	{
		float keep = 1.0f - Q_clamp(in->seconds * 12.0f, 0.0f, 1.0f);

		state->offset[0] *= keep;
		state->offset[1] *= keep;
	}

	/* climbing tilts the camera toward the way the player goes, until they aim */
	if (!state->manual && (in->tilt > 0) && cmd->forwardmove)
	{
		float target = cmd->forwardmove > 0 ? -in->tilt : in->tilt;
		float step = in->pitch_speed * in->seconds;

		camera = PP_LadderAimNormalize(angles[PITCH] + in->delta_pitch) - state->offset[0];
		angles[PITCH] += Q_clamp(target - camera, -step, step);
	}

	/* the aim can't turn its back on the ladder; what it would have turned
	 * past the limit moves nothing, the camera included */
	aim_yaw = angles[YAW] + in->delta_yaw;
	clamped = PM_LadderClampYaw(aim_yaw, in->ladder_yaw);
	angles[YAW] += clamped - aim_yaw;
	state->offset[1] += clamped - aim_yaw;
	aim_yaw = clamped;

	/* the crosshair stays in its box: pushing past the edge turns the camera */
	limit[0] = PP_LadderAimLimit(in->box, in->fov_y);
	limit[1] = PP_LadderAimLimit(in->box, in->fov_x);
	state->offset[0] = Q_clamp(state->offset[0], -limit[0], limit[0]);
	state->offset[1] = Q_clamp(state->offset[1], -limit[1], limit[1]);

	/* nor can the camera */
	camera = aim_yaw - state->offset[1];
	state->offset[1] = aim_yaw - PM_LadderClampYaw(camera, in->ladder_yaw);

	/* and the camera keeps the usual pitch limits */
	aim_pitch = PP_LadderAimNormalize(angles[PITCH] + in->delta_pitch);
	camera = Q_clamp(aim_pitch - state->offset[0], -89.0f, 89.0f);
	state->offset[0] = aim_pitch - camera;
}

/* Turns aim angles into camera angles. */
static inline void
PP_LadderAimCamera(const pp_ladder_aim_t *state, vec3_t angles)
{
	if (state && state->active)
	{
		angles[PITCH] -= state->offset[0];
		angles[YAW] -= state->offset[1];
	}
}

/* Turns camera angles into aim angles. */
static inline void
PP_LadderAimAim(const pp_ladder_aim_t *state, const vec3_t camera, vec3_t aim)
{
	VectorCopy(camera, aim);

	if (state && state->active)
	{
		aim[PITCH] += state->offset[0];
		aim[YAW] += state->offset[1];
	}
}

/* Where the crosshair goes, in pixels from the middle of a view with these
 * camera angles. */
static inline void
PP_LadderAimReticle(const pp_ladder_aim_t *state, const vec3_t camera_angles,
	int width, int height, float fov_x, float fov_y, float *x, float *y)
{
	vec3_t aim, forward, right, up, direction;
	float depth;

	*x = *y = 0;

	if (!state || !state->active || (width <= 0) || (height <= 0) ||
		!(fov_x > 1) || (fov_x >= 179) || !(fov_y > 1) || (fov_y >= 179))
	{
		return;
	}

	VectorCopy(camera_angles, aim);
	aim[PITCH] += state->offset[0];
	aim[YAW] += state->offset[1];
	AngleVectors(camera_angles, forward, right, up);
	AngleVectors(aim, direction, NULL, NULL);
	depth = DotProduct(direction, forward);

	if (!(depth > 0.01f))
	{
		return;
	}

	*x = DotProduct(direction, right) / depth *
		width / (2 * tanf(fov_x * (float)(M_PI / 360.0)));
	*y = -DotProduct(direction, up) / depth *
		height / (2 * tanf(fov_y * (float)(M_PI / 360.0)));
	*x = Q_clamp(*x, -width * 0.5f, width * 0.5f);
	*y = Q_clamp(*y, -height * 0.5f, height * 0.5f);
}

#endif
