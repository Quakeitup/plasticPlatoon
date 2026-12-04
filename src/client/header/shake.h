/*
 * Copyright (C) 2026 Plastic Platoon contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Camera shake from explosions (cl_shake.c).
 */

#ifndef CL_HEADER_SHAKE_H
#define CL_HEADER_SHAKE_H

void CL_Shake_Init(void);
void CL_Shake_Clear(void);
void CL_Shake_Explosion(const vec3_t origin, float degrees, float radius, int duration);
float CL_Shake_Amount(const vec3_t vieworg, int now);
void CL_Shake_Apply(int view_index, const vec3_t vieworg, vec3_t viewangles);

#endif
