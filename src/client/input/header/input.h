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
 * Header file for the generic input backend.
 *
 * =======================================================================
 */

#ifndef GEN_INPUT_H
#define GEN_INPUT_H

#include "../../../common/header/shared.h"

/*
 * Saves the time of the last input event.
 */
extern int sys_frame_time;

/*
 * Initializes the input backend
 */
void IN_Init(void);

/*
 * Move handling
 */
void IN_Move(usercmd_t *cmd);

#define GAMEPAD_SMOOTH_SAMPLES 8
typedef struct
{
	int layout;
	float extra_scale, extra_elapsed;
	qboolean extra_active, is_flicking;
	float target_angle, last_stick_angle, flick_progress, flick_elapsed;
	unsigned int front_sample;
	float flick_samples[GAMEPAD_SMOOTH_SAMPLES];
} gamepad_motion_t;

/* Applies ordinary stick look and movement, returning the separately timed flick yaw. */
float IN_GamepadMove(gamepad_motion_t *state, const int axes[4], vec3_t angles,
	usercmd_t *cmd, float seconds, float ads_scale, qboolean walk, float pitch_speed,
	float turn_scale);

/*
 * Shuts the backend down
 */
void IN_Shutdown(void);

/*
 * Updates the state of the input queue
 */
void IN_Update(void);

/*
 * Removes all pending events from SDLs queue.
 */
void In_FlushQueue(void);

/* Clipboard get/set */

/* Copy clipboard to buffer of size n */
void IN_GetClipboardText(char *out, size_t n);

/* Copy text to clipboard */
int IN_SetClipboardText(const char *s);

/* Registry span; disconnected indices within this range may be empty. */
int IN_GetDetectedGamepadCount(void);
qboolean IN_IsGamepadConnected(int index);
int IN_GetDetectedGamepadId(int index);
const char *IN_GetDetectedGamepadName(int index);

#endif
