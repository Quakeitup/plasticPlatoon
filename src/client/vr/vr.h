/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PP_CLIENT_VR_H
#define PP_CLIENT_VR_H

#include <openxr/openxr.h>

bool VR_Init(int *width, int *height);
void VR_Shutdown(void);
void VR_BeginFrame(void);
void VR_PollInput(void);
void VR_EndFrame(void);
bool VR_BeginScreen(void);
void VR_EndScreen(void);
void VR_RenderWorld(refdef_t *view);
bool VR_ScopeVisible(void);
void VR_ApplyHeadAngles(void);

bool VR_InputInit(XrInstance instance, XrSession session);
void VR_InputShutdown(void);
void VR_InputUpdate(bool focused, XrSpace local, XrTime time, XrQuaternionf head);
void VR_ApplyInput(usercmd_t *cmd);
void VR_ApplyAim(usercmd_t *cmd);
bool VR_ControllerAim(vec3_t angles);
int VR_AimHand(void);
bool VR_GripPose(int hand, XrPosef *pose, bool *squeezed);
void VR_RegisterHands(void);
void VR_AddHands(refdef_t *scene, XrVector3f head, float yaw, const vec3_t center);

#endif
