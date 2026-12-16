/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PP_CLIENT_VR_H
#define PP_CLIENT_VR_H

#include <openxr/openxr.h>

#define VR_TURN_SPEED_MIN 30
#define VR_TURN_SPEED_MAX 240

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
char *VR_TouchButtonName(int key);
int M_TouchMenuKey(int game_key, int menu_key);
void VR_ApplyInput(usercmd_t *cmd, float seconds);
bool VR_MotionKnife(void);
bool VR_GrappleInReach(const usercmd_t *cmd);
void VR_ApplyAim(usercmd_t *cmd, bool use_tap, bool firing);
bool VR_ControllerAim(vec3_t angles);
bool VR_WeaponBraced(void);
int VR_AimHand(void);
bool VR_GripPose(int hand, XrPosef *pose, bool *squeezed);
void VR_RegisterHands(void);
const float *CL_HeldMuzzlePoint(const char *path);
int VR_FlashHand(void);
void CL_AddVRMuzzleFlashes(refdef_t *scene, int hand, const vec3_t origin, const vec3_t angles);
void VR_AddHands(refdef_t *scene, XrVector3f head, float yaw, const vec3_t center);

#endif
