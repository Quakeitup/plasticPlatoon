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
void CL_Feedback_RegisterPics(void);
void CL_Feedback_RegisterSounds(void);
/* view_index is 0 for the main view, otherwise the split-screen slot. */
void CL_Feedback_Draw(int view_index, const frame_t *frame, const refdef_t *camera,
	const centity_t *entities, int entity_count, float lerp, float scale);

#endif
