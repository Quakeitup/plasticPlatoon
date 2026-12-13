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
	XrExtent2Di full = {1440, 1600};
	XrExtent2Di scaled = VR_EyeExtent(full, 75);
	assert(scaled.width == 1080 && scaled.height == 1200);
	assert(VR_EyeExtent(full, 0).width == 864);
	assert(VR_EyeExtent(full, 150).height == 1600);
	assert(VR_EyeExtent(full, NAN).width == 1440);
	check((XrQuaternionf){0, 0, 0, 1}, 0, 0, 0);
	check((XrQuaternionf){0, c, 0, c}, 0, 90, 0);
	check((XrQuaternionf){0, -c, 0, c}, 0, -90, 0);
	check((XrQuaternionf){c, 0, 0, c}, -90, 0, 0);
	check((XrQuaternionf){-c, 0, 0, c}, 90, 0, 0);
	check((XrQuaternionf){0, 0, .5f, sqrtf(.75f)}, 0, 0, -60);

	float left[3], right[3];
	XrVector3f center = {1, 1.5f, -2};
	XrPosef panel = VR_PanelPose(center, -30, 90, 1.5f);
	check(panel.orientation, -30, 90, 0);
	assert(fabsf(panel.position.x - (1 - 1.5f * sqrtf(.75f))) < .001f);
	assert(fabsf(panel.position.y - 2.25f) < .001f);
	assert(fabsf(panel.position.z - center.z) < .001f);
	float plain = VR_PanelTangent(.84f, 1.5f, 90, 90);
	assert(fabsf(plain - .28f) < .001f);
	for (int zoom = 2; zoom <= 5; zoom += 3)
	{
		float fov = 2 * atanf(1.0f / zoom) * VR_DEGREES;
		assert(fabsf(VR_PanelTangent(.84f, 1.5f, 90, fov) * zoom - plain) < .001f);
	}
	XrVector3f a = {.968f, 1.5f, -2}, b = {1.032f, 1.5f, -2};
	VR_Offset(a, center, 0, left);
	VR_Offset(b, center, 0, right);
	assert(left[1] > 0 && right[1] < 0);
	assert(fabsf(left[1] - right[1] - .064f * VR_UNITS_PER_METER) < .001f);
	VR_Offset(a, center, 90, left);
	VR_Offset(b, center, 90, right);
	assert(left[0] < 0 && right[0] > 0 && fabsf(left[1]) < .001f);
	const float tangents[4] = {-1.1f, .9f, -.8f, 1.2f};
	float x, y, x2, y2;
	assert(VR_Project(tangents, 10, 0, 0, &x, &y));
	assert(fabsf(x - .55f) < .0001f && fabsf(y - .6f) < .0001f);
	/* A nearby point is to the right of the left eye and vice versa. */
	assert(VR_Project(tangents, 10, 1, 3, &x, &y));
	assert(VR_Project(tangents, 10, -1, 3, &x2, &y2));
	assert(fabsf(x - x2 - .1f) < .0001f && y == y2 && y < .6f);
	assert(!VR_Project(tangents, -10, 0, 0, &x, &y));
	assert(!VR_Project(tangents, 0, 0, 0, &x, &y));
	assert(!VR_Project(tangents, 10, 10, 0, &x, &y));
	assert(!VR_Project(tangents, 10, 0, -9, &x, &y));
	puts("Head orientation, eye spacing, snap rotation, scope and stereo reticle passed");
}
