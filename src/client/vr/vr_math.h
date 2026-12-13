/* SPDX-License-Identifier: GPL-2.0-or-later
 * Adapted from Team Beef's Quake2Quest Q2VR_SurfaceView.c (see android/README.md).
 */
#ifndef PP_VR_MATH_H
#define PP_VR_MATH_H

#include <math.h>
#include <stdbool.h>
#include <openxr/openxr.h>

#define VR_DEGREES (180.0f / 3.14159265358979323846f)
/* Quake's standing player is 56 units tall. */
#define VR_UNITS_PER_METER 32.0f

/* Only the submitted part of each eye changes. Keep the compositor image
 * allocation intact when switching the slider mid-session. */
static inline XrExtent2Di
VR_EyeExtent(XrExtent2Di size, float percent)
{
	if (!isfinite(percent) || percent >= 100) return size;
	const float scale = fmaxf(60, percent) * 0.01f;
	return (XrExtent2Di){lroundf(size.width * scale), lroundf(size.height * scale)};
}

static XrVector3f VR_Rotate(XrQuaternionf q, XrVector3f v)
{
    XrVector3f u = {q.x, q.y, q.z};
    XrVector3f uv = {
        u.y * v.z - u.z * v.y,
        u.z * v.x - u.x * v.z,
        u.x * v.y - u.y * v.x
    };
    XrVector3f uuv = {
        u.y * uv.z - u.z * uv.y,
        u.z * uv.x - u.x * uv.z,
        u.x * uv.y - u.y * uv.x
    };
    return (XrVector3f){
        v.x + ((uv.x * q.w) + uuv.x) * 2.0f,
        v.y + ((uv.y * q.w) + uuv.y) * 2.0f,
        v.z + ((uv.z * q.w) + uuv.z) * 2.0f
    };
}

/* OpenXR right/up/back -> Quake forward/left/up. No pitch wrap at the poles. */
static inline void
VR_Angles(XrQuaternionf q, float angles[3])
{
	const XrVector3f forward = VR_Rotate(q, (XrVector3f){0, 0, -1});
	const XrVector3f right = VR_Rotate(q, (XrVector3f){1, 0, 0});
	const XrVector3f up = VR_Rotate(q, (XrVector3f){0, 1, 0});
	const float horizontal = hypotf(forward.x, forward.z);

	angles[0] = atan2f(-forward.y, horizontal) * VR_DEGREES;
	if (horizontal < 0.00001f)
	{
		angles[1] = atan2f(-right.z, right.x) * VR_DEGREES;
		angles[2] = 0;
	}
	else
	{
		angles[1] = atan2f(-forward.x, -forward.z) * VR_DEGREES;
		angles[2] = atan2f(-right.y, up.y) * VR_DEGREES;
	}
}

static inline void
VR_Offset(XrVector3f pos, XrVector3f origin, float yaw, float out[3])
{
	const float c = cosf(yaw / VR_DEGREES);
	const float s = sinf(yaw / VR_DEGREES);
	const float x = (origin.z - pos.z) * VR_UNITS_PER_METER;
	const float y = (origin.x - pos.x) * VR_UNITS_PER_METER;
	out[0] = x * c - y * s;
	out[1] = x * s + y * c;
	out[2] = (pos.y - origin.y) * VR_UNITS_PER_METER;
}

/* A level panel facing the viewer, directly along the local aim direction.
 * Keep it at a fixed reading distance as the player leans or snap turns. */
static inline XrPosef
VR_PanelPose(XrVector3f head, float pitch, float yaw, float distance)
{
	const float p = -pitch * 0.5f / VR_DEGREES, y = yaw * 0.5f / VR_DEGREES;
	XrQuaternionf q = {cosf(y) * sinf(p), sinf(y) * cosf(p),
		-sinf(y) * sinf(p), cosf(y) * cosf(p)};
	XrVector3f delta = VR_Rotate(q, (XrVector3f){0, 0, -distance});
	return (XrPosef){q, {head.x + delta.x, head.y + delta.y, head.z + delta.z}};
}

/* Apply the game's magnification to the panel's apparent angular width.
 * Using the whole desktop FOV here would shrink the image inside the lens. */
static inline float
VR_PanelTangent(float width, float distance, float plain, float scoped)
{
	float t = width * 0.5f / distance;
	if (scoped > 0 && scoped < plain && plain < 180)
		t *= tanf(scoped * 0.5f / VR_DEGREES) / tanf(plain * 0.5f / VR_DEGREES);
	return t;
}

/* Eye-space point to top-left normalized pixels. The two optical centers
 * need not be at the center of their respective images. */
static inline bool
VR_Project(const float tangents[4], float depth, float right, float up, float *x, float *y)
{
	if (depth <= 0 || tangents[1] <= tangents[0] || tangents[3] <= tangents[2]) return false;
	*x = (right / depth - tangents[0]) / (tangents[1] - tangents[0]);
	*y = (tangents[3] - up / depth) / (tangents[3] - tangents[2]);
	return *x >= 0 && *x <= 1 && *y >= 0 && *y <= 1;
}

#endif
