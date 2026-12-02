/*
 * Copyright (C) 2026 Plastic Platoon contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * Camera shake from nearby explosions. Each explosion is remembered with its
 * position, and every view (the main view or a split-screen slot) shakes by
 * its own distance to it, so the player next to a rocket feels it and the one
 * across the map does not. Only the rendered camera moves: aim and the
 * angles sent to the server are untouched. cl_shake scales it (0 = off).
 */

#include "header/client.h"
#include "header/shake.h"

#define SHAKE_EVENTS 8
#define SHAKE_MAX_DEGREES 4.0f

typedef struct
{
	vec3_t origin;
	float degrees;
	float radius;
	int start;
	int duration;
} shake_event_t;

static shake_event_t shake_events[SHAKE_EVENTS];
static int shake_next;
static cvar_t *cl_shake;

void
CL_Shake_Init(void)
{
	cl_shake = Cvar_Get("cl_shake", "1", CVAR_ARCHIVE);
}

void
CL_Shake_Clear(void)
{
	memset(shake_events, 0, sizeof(shake_events));
}

void
CL_Shake_Explosion(const vec3_t origin, float degrees, float radius, int duration)
{
	shake_event_t *event;
	int i;

	if (!origin || degrees <= 0.0f || radius <= 0.0f || duration <= 0)
	{
		return;
	}

	/* Split-screen streams each deliver the same explosion; keep one. */
	for (i = 0; i < SHAKE_EVENTS; i++)
	{
		vec3_t delta;

		event = &shake_events[i];
		VectorSubtract(event->origin, origin, delta);
		if (event->start && cls.realtime - event->start < 100 && VectorLength(delta) < 8.0f)
		{
			return;
		}
	}

	event = &shake_events[shake_next++ % SHAKE_EVENTS];
	VectorCopy(origin, event->origin);
	event->degrees = degrees;
	event->radius = radius;
	event->start = cls.realtime;
	event->duration = duration;
}

/* Strength at a view origin: falls off with the square of the distance and
 * fades out over the event's duration. */
float
CL_Shake_Amount(const vec3_t vieworg, int now)
{
	float total = 0.0f;
	int i;

	for (i = 0; i < SHAKE_EVENTS; i++)
	{
		const shake_event_t *event = &shake_events[i];
		vec3_t delta;
		float closeness, left;
		int age = now - event->start;

		if (!event->start || age < 0 || age >= event->duration)
		{
			continue;
		}

		VectorSubtract(event->origin, vieworg, delta);
		closeness = 1.0f - VectorLength(delta) / event->radius;
		if (closeness <= 0.0f)
		{
			continue;
		}

		left = 1.0f - (float)age / event->duration;
		total += event->degrees * closeness * closeness * left * left;
	}

	return Q_min(total, SHAKE_MAX_DEGREES);
}

void
CL_Shake_Apply(int view_index, const vec3_t vieworg, vec3_t viewangles)
{
	float amount, t;

	if (!cl_shake || cl_shake->value <= 0.0f || cl_paused->value)
	{
		return;
	}

	amount = CL_Shake_Amount(vieworg, cls.realtime) * Q_min(cl_shake->value, 2.0f);
	if (amount <= 0.0f)
	{
		return;
	}

	/* Unrelated frequencies per axis and per view read as a rough jolt
	 * rather than a wobble. */
	t = cls.realtime * 0.001f + view_index * 1.7f;
	viewangles[PITCH] += amount * sinf(t * 47.0f);
	viewangles[YAW] += amount * 0.6f * sinf(t * 61.0f + 1.3f);
	viewangles[ROLL] += amount * 0.4f * sinf(t * 37.0f + 2.1f);
}
