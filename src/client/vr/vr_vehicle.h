/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PP_VR_VEHICLE_H
#define PP_VR_VEHICLE_H

#include "../header/client.h"

typedef struct
{
	int jeep;
	float entry_yaw;
} vr_vehicle_state_t;

static inline bool
VR_TankDriver(const player_state_t *ps)
{
	return ps->pmove.pm_type == PM_VEHICLE && ps->stats[STAT_VEHICLE_ENTITY] > 0 &&
		!(ps->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER) && !ps->stats[STAT_SPECTATOR];
}

static inline bool
VR_HelicopterPilot(const player_state_t *ps)
{
	return ps->pmove.pm_type == PM_FREEZE && (ps->stats[STAT_LAYOUTS] & LAYOUT_HELICOPTER_PILOT) &&
		!ps->stats[STAT_SPECTATOR];
}

/* Jeep steering turns the seat. Head motion and snap turns remain relative
 * to the direction in which the driver boarded. In a tank the server sends
 * turret angles, not hull angles, so those never rotate the headset. */
static inline float
VR_VehicleYaw(vr_vehicle_state_t *state, const player_state_t *ps,
	const player_state_t *previous, float lerp, float head_yaw)
{
	int jeep = ps->stats[STAT_VEHICLE_ENTITY];
	if (ps->pmove.pm_type != PM_VEHICLE || !(ps->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER) ||
		jeep <= 0 || ps->stats[STAT_SPECTATOR])
	{
		state->jeep = 0;
		return head_yaw;
	}
	if (state->jeep != jeep)
	{
		state->jeep = jeep;
		state->entry_yaw = head_yaw;
	}
	if (previous->pmove.pm_type != PM_VEHICLE || !(previous->stats[STAT_LAYOUTS] & LAYOUT_JEEP_DRIVER) ||
		previous->stats[STAT_VEHICLE_ENTITY] != jeep)
		previous = ps;
	return LerpAngle(previous->viewangles[YAW], ps->viewangles[YAW], lerp) +
		remainderf(head_yaw - state->entry_yaw, 360.0f);
}

int VR_HelicopterEntity(const frame_t *frame, const entity_state_t *entities);
bool VR_HelicopterPart(const entity_state_t *state, int helicopter);
void VR_ApplyHelicopterView(refdef_t *view, const frame_t *frame,
	const entity_state_t *entities, float lerp);
void CL_TankReticleTarget(const frame_t *frame, const player_state_t *previous,
	const entity_state_t *entities, float lerp, const vec3_t input, vec3_t target);

#endif
