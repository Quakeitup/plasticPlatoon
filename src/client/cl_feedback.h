/*
 * Copyright (C) 2026 Plastic Platoon contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Per-view combat feedback (cl_feedback.c).
 */

#ifndef CL_FEEDBACK_H
#define CL_FEEDBACK_H

void CL_Feedback_Init(void);
void CL_Feedback_Reset(void);
/* view_index: 0 for the main view, else the split-screen slot. (x, y, w, h)
 * is the view rectangle and (cx, cy) the crosshair centre in it. */
void CL_Feedback_Draw(int view_index, const player_state_t *ps, float view_yaw,
	int x, int y, int w, int h, int cx, int cy, float scale);

#endif
