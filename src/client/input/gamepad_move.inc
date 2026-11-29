/* Stick movement shared by the SDL2 and SDL3 input backends. */

#define FLICK_TIME 100.0f

typedef enum
{
	LAYOUT_NONE = -1,
	LAYOUT_DEFAULT,
	LAYOUT_SOUTHPAW,
	LAYOUT_LEGACY,
	LAYOUT_LEGACY_SOUTHPAW,
	LAYOUT_FLICK_STICK,
	LAYOUT_FLICK_STICK_SOUTHPAW
} sticklayout_t;

typedef struct
{
	float x;
	float y;
} thumbstick_t;

typedef struct
{
	thumbstick_t left;
	thumbstick_t right;
	float *forwardmove;
	float *sidemove;
	float *yaw;
	float *pitch;
} joystate_t;

/*
 * Joystick vector magnitude
 */
static float
IN_StickMagnitude(thumbstick_t stick)
{
	return sqrtf((stick.x * stick.x) + (stick.y * stick.y));
}

/*
 * Scales "v" from [deadzone, 1] range to [0, 1] range, then inherits sign
 */
static float
IN_MapRange(float v, float deadzone, float sign)
{
	return ((v - deadzone) / (1 - deadzone)) * sign;
}

/*
 * Radial deadzone based on github.com/jeremiah-sypult/Quakespasm-Rift
 */
static thumbstick_t
IN_RadialDeadzone(thumbstick_t stick, float deadzone, float threshold)
{
	thumbstick_t result = {0};
	float magnitude = Q_min(IN_StickMagnitude(stick), 1.0f);

	if (magnitude >= threshold)
	{
		result.x = stick.x / magnitude;
		result.y = stick.y / magnitude;
	}
	else if (magnitude > deadzone)
	{
		const float scale =
			((magnitude - deadzone) / (threshold - deadzone)) / magnitude;
		result.x = stick.x * scale;
		result.y = stick.y * scale;
	}

	return result;
}

/*
 * Sloped axial deadzone based on github.com/Minimuino/thumbstick-deadzones
 * Provides a "snap-to-axis" feeling, without losing precision near the center of the stick
 */
static thumbstick_t
IN_SlopedAxialDeadzone(thumbstick_t stick, float deadzone)
{
	thumbstick_t result = {0};
	float abs_x = fabsf(stick.x);
	float abs_y = fabsf(stick.y);
	float sign_x = copysignf(1.0f, stick.x);
	float sign_y = copysignf(1.0f, stick.y);
	float deadzone_x = deadzone * abs_y;	// deadzone of one axis depends...
	float deadzone_y = deadzone * abs_x;	// ...on the value of the other axis

	if (abs_x > deadzone_x)
	{
		result.x = IN_MapRange(abs_x, deadzone_x, sign_x);
	}
	if (abs_y > deadzone_y)
	{
		result.y = IN_MapRange(abs_y, deadzone_y, sign_y);
	}

	return result;
}

/*
 * Exponent applied on stick magnitude
 */
static thumbstick_t
IN_ApplyExpo(thumbstick_t stick, float exponent)
{
	thumbstick_t result = {0};
	float magnitude = IN_StickMagnitude(stick);
	if (magnitude == 0)
	{
		return result;
	}

	const float eased = powf(magnitude, exponent) / magnitude;
	result.x = stick.x * eased;
	result.y = stick.y * eased;
	return result;
}

/*
 * Delete flick stick's buffer of angle samples for smoothing
 */
static void
IN_ResetSmoothSamples(gamepad_motion_t *state)
{
	state->front_sample = 0;
	for (int i = 0; i < GAMEPAD_SMOOTH_SAMPLES; i++)
	{
		state->flick_samples[i] = 0.0f;
	}
}

/*
 * Soft tiered smoothing for angle rotations with Flick Stick
 * http://gyrowiki.jibbsmart.com/blog:tight-and-smooth:soft-tiered-smoothing
 */
static float
IN_SmoothedStickRotation(gamepad_motion_t *state, float value)
{
	float top_threshold = joy_flick_smoothed->value;
	float bottom_threshold = top_threshold / 2.0f;
	if (top_threshold == 0)
	{
		return value;
	}

	// sample in the circular smoothing buffer we want to write over
	state->front_sample = (state->front_sample + 1) % GAMEPAD_SMOOTH_SAMPLES;

	// if input > top threshold, it'll all be consumed immediately
	//				0 gets put into the smoothing buffer
	// if input < bottom threshold, it'll all be put in the smoothing buffer
	//				0 for immediate consumption
	float immediate_weight = (fabsf(value) - bottom_threshold)
					/ (top_threshold - bottom_threshold);
	immediate_weight = Q_min( Q_max(immediate_weight, 0.0f), 1.0f ); // clamp to [0, 1] range

	// now we can push the smooth sample
	float smooth_weight = 1.0f - immediate_weight;
	state->flick_samples[state->front_sample] = value * smooth_weight;

	// calculate smoothed result
	float average = 0;
	for (int i = 0; i < GAMEPAD_SMOOTH_SAMPLES; i++)
	{
		average += state->flick_samples[i];
	}
	average /= GAMEPAD_SMOOTH_SAMPLES;

	// finally, add immediate portion (original input)
	return average + value * immediate_weight;
}

/*
 * Flick Stick handling: detect if the player just started one, or return the
 * player rotation if stick was already flicked
 */
static float
IN_FlickStick(gamepad_motion_t *state, thumbstick_t stick, float axial_deadzone)
{
	thumbstick_t processed = stick;
	float angle_change = 0;

	if (IN_StickMagnitude(stick) > Q_min(joy_flick_threshold->value, 1.0f))	// flick!
	{
		// Snap-to-axis only if player just started to flick. With x < 0.4,
		// f(x)=1-(1-x)^2 → < 0.64; this might mean a "tap" to the stick, so
		// treat it as a possible attempt to turn 90º / 180º.
		if (!state->is_flicking || state->flick_progress < 0.64f)
		{
			processed = IN_SlopedAxialDeadzone(stick, axial_deadzone);
		}

		const float stick_angle = (180 / M_PI) * atan2f(-processed.x, -processed.y);

		if (!state->is_flicking)
		{
			// Flicking begins now, with a new target
			state->is_flicking = true;
			state->flick_progress = 0.0f;
			state->flick_elapsed = 0.0f;
			state->target_angle = stick_angle;
			IN_ResetSmoothSamples(state);
		}
		else
		{
			// Was already flicking, just turning now
			angle_change = stick_angle - state->last_stick_angle;

			// angle wrap: https://stackoverflow.com/a/11498248/1130520
			angle_change = fmod(angle_change + 180.0f, 360.0f);
			if (angle_change < 0)
			{
				angle_change += 360.0f;
			}
			angle_change -= 180.0f;
			angle_change = IN_SmoothedStickRotation(state, angle_change);
		}

		state->last_stick_angle = stick_angle;
	}
	else
	{
		state->is_flicking = false;
	}

	return angle_change;
}

static float
IN_AdvanceFlickStick(gamepad_motion_t *state, float seconds, float ads_scale)
{
	// Flick Stick: flick in progress, changing the yaw angle to the target
	// progressively
	if (state->flick_progress < 1.0f)
	{
		float cur_progress;
		float delta;
		/* Slow the scripted turn's clock, preserving its full 90/180 degree
		 * destination even if ADS is pressed or released during the turn. */
		state->flick_elapsed += seconds * 1000.0f * ads_scale;
		cur_progress = state->flick_elapsed / FLICK_TIME;

		if (cur_progress > 1.0f)
		{
			cur_progress = 1.0f;
		}
		else
		{
			// "Ease out" warp processing: f(x)=1-(1-x)^2 , 0 <= x <= 1
			// http://gyrowiki.jibbsmart.com/blog:good-gyro-controls-part-2:the-flick-stick#toc0
			cur_progress = 1.0f - cur_progress;
			cur_progress *= cur_progress;
			cur_progress = 1.0f - cur_progress;
		}

		delta = (cur_progress - state->flick_progress) * state->target_angle;
		state->flick_progress = cur_progress;
		return delta;
	}
	return 0.0f;
}

static void
IN_UpdateStickLayout(joystate_t *joy, int layout)
{
	switch (layout)
	{
		case LAYOUT_SOUTHPAW:
			joy->forwardmove = &joy->right.y;
			joy->sidemove = &joy->right.x;
			joy->yaw = &joy->left.x;
			joy->pitch = &joy->left.y;
			break;

		case LAYOUT_LEGACY:
			joy->forwardmove = &joy->left.y;
			joy->sidemove = &joy->right.x;
			joy->yaw = &joy->left.x;
			joy->pitch = &joy->right.y;
			break;

		case LAYOUT_LEGACY_SOUTHPAW:
			joy->forwardmove = &joy->right.y;
			joy->sidemove = &joy->left.x;
			joy->yaw = &joy->right.x;
			joy->pitch = &joy->left.y;
			break;

		case LAYOUT_FLICK_STICK:
			joy->forwardmove = &joy->left.y;
			joy->sidemove = &joy->left.x;
			joy->yaw = &joy->right.x;			// Unused, must be zero
			joy->pitch = &joy->right.y;			// Unused, must be zero
			break;

		case LAYOUT_FLICK_STICK_SOUTHPAW:
			joy->forwardmove = &joy->right.y;
			joy->sidemove = &joy->right.x;
			joy->yaw = &joy->left.x;			// Unused, must be zero
			joy->pitch = &joy->left.y;			// Unused, must be zero
			break;

		default: // LAYOUT_DEFAULT or LAYOUT_NONE
			joy->forwardmove = &joy->left.y;
			joy->sidemove = &joy->left.x;
			joy->yaw = &joy->right.x;
			joy->pitch = &joy->right.y;
			break;
	}
}

static qboolean
IN_CrossedThreshold(joystate_t *joy, float outer_threshold)
{
	const float magnitude = Q_magnitude(*joy->yaw, *joy->pitch);
	return (magnitude >= outer_threshold);
}

static void
IN_UpdateExtraSpeed(gamepad_motion_t *state, float delta_time, float outer_threshold, joystate_t *joy)
{
	if ((joy_extra_yawspeed->value > 0.0f || joy_extra_pitchspeed->value > 0.0f)
		&& state->layout < LAYOUT_FLICK_STICK
		&& IN_CrossedThreshold(joy, outer_threshold))
	{
		const float ramp_time = Q_clamp(joy_ramp_time->value, 0.0f, 1.0f);

		if (ramp_time > 1.0e-6f)
		{
			if (state->extra_active)
			{
				if (state->extra_elapsed < ramp_time)
				{
					// Continue ramp
					state->extra_elapsed += delta_time;
					state->extra_scale = state->extra_elapsed / ramp_time;
					state->extra_scale = Q_min(state->extra_scale, 1.0f);
				}
			}
			else
			{
				// Start ramp
				state->extra_elapsed = 0.0f;
				state->extra_scale = 0.0f;
				state->extra_active = true;
			}
		}
		else
		{
			// Instant ramp
			state->extra_scale = 1.0f;
			state->extra_active = true;
		}
	}
	else
	{
		// Reset ramp
		state->extra_scale = 0.0f;
		state->extra_active = false;
	}
}

float
IN_GamepadMove(gamepad_motion_t *state, const int axes[4], vec3_t angles,
	usercmd_t *cmd, float seconds, float ads_scale, qboolean walk, float pitch_speed,
	float turn_scale)
{
	joystate_t joy;
	float flick_yaw = 0.0f;
	float move_multiplier = walk ? 1.0f : 2.0f;

	// Factor used to transform from SDL joystick input ([-32768, 32767]) to
	// [-1, 1] range
	static const float normalize_sdl_axis = 1.0f / 32768.0f;

	// Left thumbstick settings
	const float left_expo = Q_clamp(joy_left_expo->value, 1.0f, 5.0f);
	const float left_snapaxis = Q_clamp(joy_left_snapaxis->value, 0.0f, 0.5f);
	const float left_deadzone = Q_clamp(joy_left_deadzone->value, 0.0f, 0.5f);

	// Right thumbstick settings
	const float right_expo = Q_clamp(joy_right_expo->value, 1.0f, 5.0f);
	const float right_snapaxis = Q_clamp(joy_right_snapaxis->value, 0.0f, 0.5f);
	const float right_deadzone = Q_clamp(joy_right_deadzone->value, 0.0f, 0.5f);

	// Shared settings
	const float outer_threshold =
		1.0f - Q_clamp(joy_outer_threshold->value, 0.0f, 0.3f);

	// Update stick layout
	const int layout = lroundf(Q_clamp(joy_layout->value, LAYOUT_DEFAULT,
									   LAYOUT_FLICK_STICK_SOUTHPAW));
	if (state->layout != layout)
	{
		memset(state, 0, sizeof(*state));
		state->layout = layout;
		state->flick_progress = 1.0f;
	}
	IN_UpdateStickLayout(&joy, layout);

	// Joystick reading and processing
	joy.left.x = axes[0] * normalize_sdl_axis;
	joy.left.y = axes[1] * normalize_sdl_axis;
	joy.right.x = axes[2] * normalize_sdl_axis;
	joy.right.y = axes[3] * normalize_sdl_axis;

	IN_UpdateExtraSpeed(state, seconds, outer_threshold, &joy);

	joy.left = IN_RadialDeadzone(joy.left, left_deadzone, outer_threshold);
	joy.right = IN_RadialDeadzone(joy.right, right_deadzone, outer_threshold);

	if (layout == LAYOUT_FLICK_STICK_SOUTHPAW)
	{
		angles[YAW] += IN_FlickStick(state, joy.left, left_snapaxis);
		joy.left = (thumbstick_t){0};
	}
	else
	{
		joy.left = IN_ApplyExpo(IN_SlopedAxialDeadzone(joy.left, left_snapaxis), left_expo);
	}

	if (layout == LAYOUT_FLICK_STICK)
	{
		angles[YAW] += IN_FlickStick(state, joy.right, right_snapaxis);
		joy.right = (thumbstick_t){0};
	}
	else
	{
		joy.right = IN_ApplyExpo(IN_SlopedAxialDeadzone(joy.right, right_snapaxis), right_expo);
	}
	if (layout >= LAYOUT_FLICK_STICK)
	{
		flick_yaw = IN_AdvanceFlickStick(state, seconds, ads_scale);
	}

	if (*joy.yaw)
	{
		const float speed =
			joy_yawspeed->value + state->extra_scale * joy_extra_yawspeed->value;
		angles[YAW] -= (*joy.yaw) * speed * seconds * turn_scale;
	}

	if (*joy.pitch)
	{
		const float speed = pitch_speed
							+ state->extra_scale * joy_extra_pitchspeed->value
								  * Q_signf(pitch_speed);
		angles[PITCH] += (*joy.pitch) * speed * seconds * turn_scale;
	}

	if (*joy.forwardmove)
	{
		cmd->forwardmove -= m_forward->value * joy_forwardsensitivity->value
							* cl_forwardspeed->value * move_multiplier
							* (*joy.forwardmove);
	}

	if (*joy.sidemove)
	{
		cmd->sidemove += m_side->value * joy_sidesensitivity->value
						 * cl_sidespeed->value * move_multiplier * (*joy.sidemove);
	}
	return flick_yaw;
}
