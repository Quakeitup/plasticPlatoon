/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../../src/client/vr/vr_math.h"

static void
check(XrQuaternionf q, float pitch, float yaw, float roll)
{
	float angles[3];
	VR_Angles(q, angles);
	assert(fabsf(angles[0] - pitch) < .001f);
	assert(fabsf(angles[1] - yaw) < .001f);
	assert(fabsf(angles[2] - roll) < .001f);
}

int main(void)
{
	float c = sqrtf(.5f);
	check((XrQuaternionf){0, 0, 0, 1}, 0, 0, 0);
	check((XrQuaternionf){0, c, 0, c}, 0, 90, 0);
	check((XrQuaternionf){0, -c, 0, c}, 0, -90, 0);
	check((XrQuaternionf){c, 0, 0, c}, -90, 0, 0);
	check((XrQuaternionf){-c, 0, 0, c}, 90, 0, 0);
	check((XrQuaternionf){0, 0, .5f, sqrtf(.75f)}, 0, 0, -60);

	float left[3], right[3];
	XrVector3f center = {1, 1.5f, -2};
	XrVector3f a = {.968f, 1.5f, -2}, b = {1.032f, 1.5f, -2};
	VR_Offset(a, center, 0, left);
	VR_Offset(b, center, 0, right);
	assert(left[1] > 0 && right[1] < 0);
	assert(fabsf(left[1] - right[1] - .064f * VR_UNITS_PER_METER) < .001f);
	VR_Offset(a, center, 90, left);
	VR_Offset(b, center, 90, right);
	assert(left[0] < 0 && right[0] > 0 && fabsf(left[1]) < .001f);
	puts("Head orientation, eye spacing and snap rotation passed");
}
