/* SPDX-License-Identifier: GPL-2.0-or-later
 * A tiny OpenXR runtime for run_smoke.py. SDL provides a real offscreen
 * GLES context. Only the Activity, tracking and compositor are simulated.
 */
#include <assert.h>
#include <jni.h>

static jint GetVM(JNIEnv *env, JavaVM **vm) { *vm = (JavaVM *)1; return JNI_OK; }
static jobject NewRef(JNIEnv *env, jobject obj) { return obj; }
static void DropRef(JNIEnv *env, jobject obj) {}
static void *SDL_AndroidGetActivity(void) { return (void *)1; }
static void *SDL_AndroidGetJNIEnv(void)
{
	static const struct JNINativeInterface api = {
		.GetJavaVM = GetVM, .NewGlobalRef = NewRef,
		.DeleteGlobalRef = DropRef, .DeleteLocalRef = DropRef
	};
	static JNIEnv env = &api;
	return &env;
}

/* Inspect the actual camera and scene at the renderer boundary. */
#define R_RenderFrame ObserveEye
#define SCR_DrawTankReticle ObserveTankReticle
#include "../../src/client/vr/vr.c"
#undef SCR_DrawTankReticle
#undef R_RenderFrame
void R_RenderFrame(refdef_t *fd);
void SCR_DrawTankReticle(const refdef_t *view, float dx, float dy);

#define EYE_SIZE 352
static unsigned frames, stereo, eye_count, scope_count;
static unsigned tank_sights;
static unsigned flash_eyes;
static float knife_offset;
static const char *pressed_path;
static bool ultimate_command;
static int expected_size = EYE_SIZE;
static float eye_yaw, magnification;
static float menu_yaw;
static XrSessionState next_session;
static unsigned sessions, startup_state, paths_used, actions_used;
static vec3_t left_origin;
static struct model_s *right_hand, *left_hand;
static enum { NO_ZOOM, EQUIPPING, ZOOM_2X, ZOOM_3X, RECENTER_STICK, ZOOM_5X, CLOSING, REOPEN, FAIL_SCOPE, CHECK_FALLBACK, RELEASING } zoom;

static const char *Vehicle(void) { return Cvar_VariableString("vr_test_vehicle"); }

void ObserveTankReticle(const refdef_t *eye, float dx, float dy)
{
	assert(VR_TankDriver(&cl.frame.playerstate) && !crosshair->value);
	assert(vr.eyes[0].acquired || vr.eyes[1].acquired);
	++tank_sights;
	SCR_DrawTankReticle(eye, dx, dy);
}

/* The head turns independently. Lose and recover right aim, then the
 * left grip alone. Neither change should affect the other hand. */
static float HeadYaw(void)
{
	if (*Vehicle()) return cl.frame.playerstate.pmove.pm_type == PM_NORMAL ? 0 : 8;
	return stereo >= 14 && stereo < 30 ? 8 : menu_yaw;
}
static float HandYaw(void) { return stereo < 22 ? -12 : 16; }
static bool LostAim(void) { return stereo >= 18 && stereo < 22; }
static bool LostGrip(void) { return stereo >= 26 && stereo < 29; }

static void CheckHands(const refdef_t *eye)
{
	int right = 0, left = 0;
	for (int i = 0; i < eye->num_entities; ++i)
	{
		const entity_t *ent = &eye->entities[i];
		if (ent->model == right_hand) ++right;
		else if (ent->model == left_hand)
		{
			++left;
			assert(fabsf(ent->angles[PITCH]) < .01f);
			assert(fabsf(remainderf(ent->angles[YAW] - eye->viewangles[YAW] +
				HeadYaw() - 25, 360)) < .01f);
		}
		else continue;
		float height = ent->origin[2] - eye->vieworg[2];
		assert(fabsf(height + .22f * VR_UNITS_PER_METER) < .001f);
	}
	if (vr.scope.acquired) assert(!right && !left);
	else assert(right == 1 && left == !LostGrip());
}

static void CheckCockpit(const refdef_t *eye)
{
	int id = CL_LocalHelicopter(&cl.frame, cl_parse_entities);
	int cabins = 0, needles = 0;
	assert(cl.helicopter_cockpit && cl.helicopter_needle);
	for (int i = 0; i < eye->num_entities; ++i)
	{
		const entity_t *ent = &eye->entities[i];
		if (ent->model == cl.helicopter_needle) ++needles;
		if (ent->model != cl.helicopter_cockpit) continue;
		++cabins;
		assert(id && !ent->angles[PITCH] && !ent->angles[ROLL]);
		const centity_t *body = &cl_entities[id];
		float yaw = LerpAngle(body->prev.angles[YAW], body->current.angles[YAW], cl.lerpfrac);
		assert(fabsf(remainderf(ent->angles[YAW] - yaw, 360)) < .01f);
		for (int i = 0; i < 3; ++i)
			assert(fabsf(ent->origin[i] - cl.refdef.vieworg[i]) < .1f);
	}
	assert(cabins == !!id && needles == 2 * !!id);
}

void ObserveEye(refdef_t *eye)
{
	CheckCockpit(eye);
	for (int i = 0; i < eye->num_entities; ++i)
	{
		if (!(eye->entities[i].flags & RF_SPRITE_ROLL)) continue;
		assert(!vr.scope.acquired && eye_count < 2);
		flash_eyes |= 1u << eye_count;
	}
	if (!vr.scope.acquired) assert(eye->width == expected_size && eye->height == expected_size);
	if (*Vehicle()) assert(fabsf(eye->viewangles[ROLL]) < .1f);
	else if (stereo > 8 && stereo < 40) CheckHands(eye);
	if (vr.scope.acquired)
	{
		assert((CL_ScopeAvailable() || zoom == CLOSING) && eye->width == 512 && eye->height == 512);
		assert(eye->fov_x > 0 && eye->fov_x < 40);
		assert(fabsf(remainderf(eye->viewangles[YAW] - eye_yaw - HandYaw() + HeadYaw(), 360)) < .1f);
		XrVector3f p = vr.scope_layer.pose.position;
		float distance = sqrtf(p.x*p.x + p.y*p.y + p.z*p.z);
		magnification = vr.scope_layer.size.width / (2 * distance * eye->vr_tangents[1]);
		++scope_count;
	}
	else if (eye_count++ == 0)
	{
		VectorCopy(eye->vieworg, left_origin);
		eye_yaw = eye->viewangles[YAW];
	}
	else
	{
		vec3_t distance;
		VectorSubtract(eye->vieworg, left_origin, distance);
		assert(fabsf(VectorLength(distance) - .064f * VR_UNITS_PER_METER) < .001f);
		assert(fabsf(eye_yaw - eye->viewangles[YAW]) < .001f);
	}
	R_RenderFrame(eye);
}

static XrResult InitLoader(const XrLoaderInitInfoBaseHeaderKHR *info) { return XR_SUCCESS; }
static XrResult Requirements(XrInstance i, XrSystemId id, XrGraphicsRequirementsOpenGLESKHR *out)
{
	out->minApiVersionSupported = XR_MAKE_VERSION(3, 0, 0);
	out->maxApiVersionSupported = XR_MAKE_VERSION(3, 2, 0);
	return XR_SUCCESS;
}

XrResult xrGetInstanceProcAddr(XrInstance i, const char *name, PFN_xrVoidFunction *fn)
{
	if (!strcmp(name, "xrInitializeLoaderKHR"))
		*fn = (PFN_xrVoidFunction)InitLoader;
	else if (!strcmp(name, "xrGetOpenGLESGraphicsRequirementsKHR"))
		*fn = (PFN_xrVoidFunction)Requirements;
	else return XR_ERROR_FUNCTION_UNSUPPORTED;
	return XR_SUCCESS;
}

XrResult xrCreateInstance(const XrInstanceCreateInfo *info, XrInstance *out)
{
	*out = (XrInstance)&vr;
	return XR_SUCCESS;
}
XrResult xrGetSystem(XrInstance i, const XrSystemGetInfo *info, XrSystemId *out)
{
	*out = 1;
	return XR_SUCCESS;
}
XrResult xrCreateSession(XrInstance i, const XrSessionCreateInfo *info, XrSession *out)
{
	++sessions;
	startup_state = paths_used = actions_used = 0;
	*out = (XrSession)&vr.session;
	return XR_SUCCESS;
}
XrResult xrBeginSession(XrSession s, const XrSessionBeginInfo *info) { return XR_SUCCESS; }
XrResult xrEndSession(XrSession s) { return XR_SUCCESS; }
XrResult xrDestroySession(XrSession s) { return XR_SUCCESS; }
XrResult xrDestroyInstance(XrInstance i) { return XR_SUCCESS; }

XrResult xrPollEvent(XrInstance i, XrEventDataBuffer *event)
{
	if (startup_state >= 2 && !next_session) return XR_EVENT_UNAVAILABLE;
	XrEventDataSessionStateChanged *change = (void *)event;
	change->type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED;
	change->session = vr.session;
	change->state = startup_state < 2 ? (startup_state++ ? XR_SESSION_STATE_FOCUSED : XR_SESSION_STATE_READY) : next_session;
	next_session = XR_SESSION_STATE_UNKNOWN;
	return XR_SUCCESS;
}

static void SetFocus(bool focused)
{
	/* Waking Android can restore the window without a focus-gained event. */
	SDL_Event event = {.type = SDL_WINDOWEVENT};
	event.window.event = focused ? SDL_WINDOWEVENT_RESTORED : SDL_WINDOWEVENT_FOCUS_LOST;
	int sent = SDL_PushEvent(&event);
	assert(sent == 1);
	next_session = focused ? XR_SESSION_STATE_FOCUSED : XR_SESSION_STATE_VISIBLE;
}

/* A single color texture per swapchain is enough to check ownership and
 * catch rendering into the window or reusing one eye for both layers. */
struct XrSwapchain_T { GLuint texture; enum { FREE, ACQUIRED, READY } state; };

XrResult xrEnumerateViewConfigurationViews(XrInstance i, XrSystemId id, XrViewConfigurationType type,
	uint32_t capacity, uint32_t *count, XrViewConfigurationView *views)
{
	assert(type == STEREO && capacity == 2);
	*count = 2;
	for (int j = 0; j < 2; j++)
		views[j].recommendedImageRectWidth = views[j].recommendedImageRectHeight = EYE_SIZE;
	return XR_SUCCESS;
}
XrResult xrCreateSwapchain(XrSession s, const XrSwapchainCreateInfo *info, XrSwapchain *out)
{
	*out = calloc(1, sizeof(**out));
	assert(*out);
	glGenTextures(1, &(*out)->texture);
	glBindTexture(GL_TEXTURE_2D, (*out)->texture);
	glTexStorage2D(GL_TEXTURE_2D, 1, info->format, info->width, info->height);
	glBindTexture(GL_TEXTURE_2D, 0);
	return XR_SUCCESS;
}
XrResult xrEnumerateSwapchainImages(XrSwapchain s, uint32_t capacity, uint32_t *n,
	XrSwapchainImageBaseHeader *images)
{
	*n = 1;
	if (capacity) ((XrSwapchainImageOpenGLESKHR *)images)->image = s->texture;
	return XR_SUCCESS;
}
XrResult xrAcquireSwapchainImage(XrSwapchain s, const XrSwapchainImageAcquireInfo *info, uint32_t *index)
{
	assert(s->state == FREE);
	s->state = ACQUIRED;
	*index = 0;
	return XR_SUCCESS;
}
XrResult xrWaitSwapchainImage(XrSwapchain s, const XrSwapchainImageWaitInfo *info)
{
	assert(s->state == ACQUIRED);
	s->state = READY;
	return XR_SUCCESS;
}
XrResult xrReleaseSwapchainImage(XrSwapchain s, const XrSwapchainImageReleaseInfo *info)
{
	assert(s->state == READY);
	s->state = FREE;
	if (s == vr.scope.handle && zoom == FAIL_SCOPE) return XR_ERROR_RUNTIME_FAILURE;
	return XR_SUCCESS;
}
XrResult xrDestroySwapchain(XrSwapchain s)
{
	assert(s->state == FREE);
	glDeleteTextures(1, &s->texture);
	free(s);
	return XR_SUCCESS;
}

/* Bind by the paths the game actually suggests, independent of action order. */
struct XrAction_T { char path[XR_MAX_PATH_LENGTH]; };
static struct XrAction_T actions[32];
static char paths[32][XR_MAX_PATH_LENGTH];

XrResult xrStringToPath(XrInstance i, const char *name, XrPath *out)
{
	assert(paths_used + 1 < ARRLEN(paths));
	*out = ++paths_used;
	Q_strlcpy(paths[*out], name, sizeof(paths[0]));
	return XR_SUCCESS;
}
XrResult xrCreateActionSet(XrInstance i, const XrActionSetCreateInfo *info, XrActionSet *out)
{
	*out = (XrActionSet)actions;
	return XR_SUCCESS;
}
XrResult xrCreateAction(XrActionSet set, const XrActionCreateInfo *info, XrAction *out)
{
	assert(actions_used < ARRLEN(actions));
	*out = &actions[actions_used++];
	return XR_SUCCESS;
}
XrResult xrSuggestInteractionProfileBindings(XrInstance i, const XrInteractionProfileSuggestedBinding *info)
{
	for (unsigned j = 0; j < info->countSuggestedBindings; j++)
	{
		const XrActionSuggestedBinding *binding = &info->suggestedBindings[j];
		Q_strlcpy(binding->action->path, paths[binding->binding], XR_MAX_PATH_LENGTH);
	}
	return XR_SUCCESS;
}
XrResult xrAttachSessionActionSets(XrSession s, const XrSessionActionSetsAttachInfo *info) { return XR_SUCCESS; }
XrResult xrDestroyActionSet(XrActionSet set) { return XR_SUCCESS; }
XrResult xrSyncActions(XrSession s, const XrActionsSyncInfo *info) { return XR_SUCCESS; }
XrResult xrGetActionStateBoolean(XrSession s, const XrActionStateGetInfo *get, XrActionStateBoolean *state)
{
	state->isActive = XR_TRUE;
	state->currentState = pressed_path && !strcmp(get->action->path, pressed_path);
	return XR_SUCCESS;
}
XrResult xrGetActionStateFloat(XrSession s, const XrActionStateGetInfo *get, XrActionStateFloat *state)
{
	state->isActive = XR_TRUE;
	state->currentState = ((zoom >= ZOOM_2X && zoom < RELEASING && zoom != CLOSING) &&
		!strcmp(get->action->path, "/user/hand/left/input/squeeze/value")) ||
		(pressed_path && !strcmp(get->action->path, pressed_path));
	return XR_SUCCESS;
}
XrResult xrGetActionStateVector2f(XrSession s, const XrActionStateGetInfo *get, XrActionStateVector2f *state)
{
	state->isActive = XR_TRUE;
	if (!*Vehicle() && stereo >= 10 && stereo < 40 && !strcmp(get->action->path, "/user/hand/left/input/thumbstick"))
		state->currentState.y = 1;
	if (((zoom == ZOOM_3X && CL_ScopeLevel() == 0) ||
		(zoom == ZOOM_5X && CL_ScopeLevel() == 1)) &&
		!strcmp(get->action->path, "/user/hand/right/input/thumbstick"))
		state->currentState.y = 1;
	return XR_SUCCESS;
}
XrResult xrGetActionStatePose(XrSession s, const XrActionStateGetInfo *get, XrActionStatePose *state)
{
	state->isActive = XR_TRUE;
	return XR_SUCCESS;
}
XrResult xrCreateReferenceSpace(XrSession s, const XrReferenceSpaceCreateInfo *info, XrSpace *out)
{
	*out = (XrSpace)(uintptr_t)info->referenceSpaceType;
	return XR_SUCCESS;
}
XrResult xrCreateActionSpace(XrSession s, const XrActionSpaceCreateInfo *info, XrSpace *out)
{
	*out = (XrSpace)info->action;
	return XR_SUCCESS;
}
XrResult xrDestroySpace(XrSpace space) { return XR_SUCCESS; }

static XrQuaternionf Yaw(float degrees)
{
	float half = degrees * .5f / VR_DEGREES;
	return (XrQuaternionf){.y = sinf(half), .w = cosf(half)};
}

XrResult xrLocateViews(XrSession s, const XrViewLocateInfo *info, XrViewState *state,
	uint32_t capacity, uint32_t *count, XrView *views)
{
	assert(capacity == 2 && info->space == vr.local);
	*count = 2;
	state->viewStateFlags = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
	for (int i = 0; i < 2; i++)
	{
		views[i].pose.orientation = Yaw(HeadYaw());
		views[i].pose.position = VR_Rotate(views[i].pose.orientation,
			(XrVector3f){.x = i ? .032f : -.032f});
		views[i].fov = (XrFovf){-.8f, .8f, .8f, -.8f};
	}
	return XR_SUCCESS;
}

XrResult xrLocateSpace(XrSpace space, XrSpace base, XrTime time, XrSpaceLocation *loc)
{
	assert(base == vr.local && time == vr.frame.predictedDisplayTime);
	loc->locationFlags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT |
		XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
	if (space == vr.view)
		loc->pose.orientation = Yaw(HeadYaw());
	else
	{
		const char *path = ((XrAction)space)->path;
		bool right = strstr(path, "/right/") != NULL;
		loc->pose.position = (XrVector3f){right ? .20f + knife_offset : -.20f, -.22f, right ? -.40f : -.38f};
		loc->pose.orientation = Yaw(right ? HandYaw() : 25);
		if (right && LostAim() && strstr(path, "/aim/")) loc->locationFlags = 0;
		/* A vertical grip must not rotate the left palm or its attachment. */
		if (!right && strstr(path, "/grip/"))
			loc->pose.orientation = (XrQuaternionf){.70710678f, 0, 0, .70710678f};
		if (!right && LostGrip() && strstr(path, "/grip/"))
			loc->locationFlags &= ~XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
	}
	return XR_SUCCESS;
}

XrResult xrWaitFrame(XrSession session, const XrFrameWaitInfo *info, XrFrameState *frame)
{
	SDL_Delay(15);
	frame->predictedDisplayTime = ++frames * 15000000LL;
	frame->shouldRender = frames % 9 != 0;
	return XR_SUCCESS;
}
XrResult xrBeginFrame(XrSession session, const XrFrameBeginInfo *info) { return XR_SUCCESS; }

static void Capture(const vr_target_t *target, const char *name)
{
	size_t pixels = target->size.width * target->size.height;
	unsigned char *rgba = malloc(pixels * 4);
	assert(rgba && target->handle->state == FREE);
	glBindFramebuffer(GL_FRAMEBUFFER, target->fbos[0]);
	glReadPixels(0, 0, target->size.width, target->size.height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	FILE *out = fopen(name, "wb");
	assert(out);
	fprintf(out, "%d %d\n", target->size.width, target->size.height);
	size_t written = fwrite(rgba, 4, pixels, out);
	fclose(out);
	assert(written == pixels);
	free(rgba);
}

#include "smoke_vehicles.h"

/* Exercise the real input bindings, network commands and server layouts.
 * Leave a neutral poll after each mode change before pressing another button. */
static void ShopFrame(void)
{
	static enum {
		SCORE_PRESS, SCORE_OPEN, SCORE_CLOSE_PRESS, SCORE_CLOSED,
		WAIT_DEATH, OPEN, TAB, BACK, REOPEN, SPAWN, ALIVE
	} step;
	static int next_kill;
	const int layouts = cl.frame.playerstate.stats[STAT_LAYOUTS];
	const bool dead = layouts & LAYOUT_RESPAWN_SHOP;
	const bool shopping = layouts & LAYOUT_QUARTERMASTER;
	const char *menu = "/user/hand/left/input/menu/click";
	const char *score = "/user/hand/left/input/y/click";
	switch (step)
	{
	case SCORE_PRESS:
		pressed_path = score;
		step = SCORE_OPEN;
		break;
	case SCORE_OPEN:
		if (!(layouts & 1)) break;
		assert(!dead && !shopping);
		step = SCORE_CLOSE_PRESS;
		break;
	case SCORE_CLOSE_PRESS:
		pressed_path = score;
		step = SCORE_CLOSED;
		break;
	case SCORE_CLOSED:
		if (layouts & 1) break;
		step = WAIT_DEATH;
		break;
	case WAIT_DEATH:
		if (dead)
			step = OPEN;
		else if (cls.realtime >= next_kill)
		{
			/* The server ignores this during the first five seconds. */
			Cbuf_AddText("cmd kill\n");
			next_kill = cls.realtime + 1000;
		}
		break;
	case OPEN:
		pressed_path = menu;
		step = TAB;
		break;
	case TAB:
		if (!shopping || !strstr(cl.layout, "qmperks")) break;
		assert(dead && strstr(cl.layout, "qmspawn"));
		Capture(&vr.hud, "shop.rgba");
		pressed_path = "/user/hand/right/input/squeeze/value";
		step = BACK;
		break;
	case BACK:
		if (!shopping || !strstr(cl.layout, "qmults")) break;
		pressed_path = "/user/hand/right/input/b/click";
		step = REOPEN;
		break;
	case REOPEN:
		if (shopping) break;
		assert(dead);
		pressed_path = menu;
		step = SPAWN;
		break;
	case SPAWN:
		if (!shopping || !strstr(cl.layout, "qmperks")) break;
		pressed_path = menu;
		step = ALIVE;
		break;
	case ALIVE:
		if (dead || shopping || cl.frame.playerstate.pmove.pm_type != PM_NORMAL) break;
		puts("Touch scores, respawn shop and VR smoke passed");
		Cbuf_AddText("quit\n");
		break;
	}
}

static void CombatControlsFrame(void)
{
	static enum {
		EQUIP_KNIFE, HOLD_TRIGGER, SWING, WAIT_SWING, RECOVER_KNIFE, IDLE_KNIFE,
		GIVE_AMMO, WAIT_AMMO, BURST, RECOVER, WAIT_CYCLE, WAIT_THROW, WAIT_ULTIMATE,
		OPEN_BINDINGS, CLEAR_BINDING, ASSIGN_BINDING, CAPTURE_TRIGGER, VERIFY_BINDING,
		TURN_IN_MENU, SLEEP_IN_MENU, WAKE_IN_MENU, BACK_IN_GAME, SLEEP_IN_GAME, WAKE_IN_GAME,
		SLEEP_BEFORE_RESET, RESTART_VIDEO, OPEN_NAME, SELECT_NAME, EDIT_NAME
	} step;
	static int attempts, icon, count, ticks, swing_sequence;
	const short *stats = cl.frame.playerstate.stats;
	assert(++attempts < 360);
	switch (step)
	{
	case EQUIP_KNIFE:
		Cbuf_AddText("use Knife\n");
		step = HOLD_TRIGGER;
		break;
	case HOLD_TRIGGER:
		if (!CL_IsKnifeEquipped(&cl.frame.playerstate)) break;
		assert(!cl.frame.playerstate.gunframe && !(cl.cmd.buttons & BUTTON_ATTACK));
		pressed_path = "/user/hand/right/input/trigger/value";
		if (++ticks == 18) step = SWING;
		break;
	case SWING:
		assert(!cl.frame.playerstate.gunframe && !(cl.cmd.buttons & BUTTON_ATTACK));
		knife_offset = -.035f;
		step = WAIT_SWING;
		break;
	case WAIT_SWING:
		if (knife_offset > -.14f) knife_offset -= .035f;
		if (cl.cmd.buttons & BUTTON_ATTACK) swing_sequence = cls.netchan.outgoing_sequence;
		if (!cl.frame.playerstate.gunframe) break;
		assert(swing_sequence);
		ticks = 0;
		step = RECOVER_KNIFE;
		break;
	case RECOVER_KNIFE:
		/* A second stroke before recovery must never queue another attack. */
		assert(cls.netchan.outgoing_sequence == swing_sequence || !(cl.cmd.buttons & BUTTON_ATTACK));
		if (++ticks >= 3 && knife_offset < 0) knife_offset += .035f;
		if (cl.frame.playerstate.gunframe) break;
		ticks = 0;
		step = IDLE_KNIFE;
		break;
	case IDLE_KNIFE:
		assert(!cl.frame.playerstate.gunframe && !(cl.cmd.buttons & BUTTON_ATTACK));
		if (++ticks < 12) break;
		puts("Touch knife trigger suppression, swing and recovery passed");
		step = GIVE_AMMO;
		break;
	case GIVE_AMMO:
		Cbuf_AddText("give SMG\ngive ammo\nuse SMG\n");
		step = WAIT_AMMO;
		break;
	case WAIT_AMMO:
		if (!stats[STAT_GRENADE_ICON] || !stats[STAT_GRENADES] ||
			!strstr(cl.configstrings[CS_MODELS + cl.frame.playerstate.gunindex], "v_smg") ||
			!stats[STAT_WEAPON_READY]) break;
		Cbuf_AddText("+attack\n");
		step = BURST;
		break;
	case BURST:
		if (stats[STAT_WEAPON_BLOOM] < 400 || flash_eyes != 3) break;
		Cbuf_AddText("-attack\n");
		Capture(&vr.eyes[0], "burst.rgba");
		step = RECOVER;
		break;
	case RECOVER:
		if (stats[STAT_WEAPON_BLOOM]) break;
		puts("Stereo flash, burst bloom and recovery passed");
		icon = stats[STAT_GRENADE_ICON];
		pressed_path = "/user/hand/left/input/trigger/value";
		step = WAIT_CYCLE;
		break;
	case WAIT_CYCLE:
		if (stats[STAT_GRENADE_ICON] == icon) break;
		assert(stats[STAT_GRENADE_ICON] && stats[STAT_GRENADES]);
		count = stats[STAT_GRENADES];
		pressed_path = "/user/hand/right/input/squeeze/value";
		step = WAIT_THROW;
		break;
	case WAIT_THROW:
		if (stats[STAT_GRENADES] == count) break;
		assert(stats[STAT_GRENADES] == count - 1);
		pressed_path = "/user/hand/right/input/thumbstick/click";
		step = WAIT_ULTIMATE;
		break;
	case WAIT_ULTIMATE:
		if (!ultimate_command) break;
		Cbuf_AddText("menu_buttons\n");
		step = OPEN_BINDINGS;
		break;
	case OPEN_BINDINGS:
		if (cls.key_dest != key_menu) break;
		for (int i = 0; i < 6; i++) M_Keydown(K_DOWNARROW); /* Cycle Throwables */
		step = CLEAR_BINDING;
		break;
	case CLEAR_BINDING:
		pressed_path = "/user/hand/left/input/y/click";
		step = ASSIGN_BINDING;
		break;
	case ASSIGN_BINDING:
		if (keybindings[K_STICK_RIGHT] && keybindings[K_STICK_RIGHT][0]) break;
		pressed_path = "/user/hand/right/input/a/click";
		step = CAPTURE_TRIGGER;
		break;
	case CAPTURE_TRIGGER:
		pressed_path = "/user/hand/left/input/trigger/value";
		step = VERIFY_BINDING;
		break;
	case VERIFY_BINDING:
		if (!keybindings[K_STICK_RIGHT] || strcmp(keybindings[K_STICK_RIGHT], "cyclegrenade")) break;
		menu_yaw = 30;
		step = TURN_IN_MENU;
		break;
	case TURN_IN_MENU:
		if (!vr.hud_drawn) break;
		assert(vr.menu_anchored && fabsf(vr.menu_pose.position.x) < .001f);
		assert(fabsf(vr.menu_pose.position.z + 1.5f) < .001f);
		SetFocus(false);
		step = SLEEP_IN_MENU;
		break;
	case SLEEP_IN_MENU:
		assert(!vr.focused && cl_paused->value && !vr_auto_paused);
		SetFocus(true);
		step = WAKE_IN_MENU;
		break;
	case WAKE_IN_MENU:
		if (!vr.hud_drawn) break;
		assert(vr.focused && cl_paused->value && cls.key_dest == key_menu);
		assert(fabsf(vr.menu_pose.position.x + .75f) < .001f);
		M_ForceMenuOff();
		step = BACK_IN_GAME;
		break;
	case BACK_IN_GAME:
		assert(!cl_paused->value && !vr.menu_anchored);
		SetFocus(false);
		step = SLEEP_IN_GAME;
		break;
	case SLEEP_IN_GAME:
		assert(!vr.focused && cl_paused->value && vr_auto_paused);
		SetFocus(true);
		step = WAKE_IN_GAME;
		break;
	case WAKE_IN_GAME:
		assert(vr.focused && !cl_paused->value && !vr_auto_paused);
		SetFocus(false);
		step = SLEEP_BEFORE_RESET;
		break;
	case SLEEP_BEFORE_RESET:
	{
		assert(!vr.focused && cl_paused->value && vr_auto_paused);
		SDL_Event event = {.type = SDL_RENDER_DEVICE_RESET};
		SDL_GLContext replacement = SDL_GL_CreateContext(SDL_GL_GetCurrentWindow());
		int sent = SDL_PushEvent(&event);
		assert(replacement && sent == 1);
		step = RESTART_VIDEO;
		break;
	}
	case RESTART_VIDEO:
		if (!vr.world_drawn) break;
		assert(sessions == 2 && vr.focused && !cl_paused->value && !vr_auto_paused);
		Cbuf_AddText("menu_playerconfig\n");
		step = OPEN_NAME;
		break;
	case OPEN_NAME:
		if (cls.key_dest != key_menu) break;
		step = SELECT_NAME;
		break;
	case SELECT_NAME:
		pressed_path = "/user/hand/right/input/a/click";
		step = EDIT_NAME;
		break;
	case EDIT_NAME:
		assert(M_TouchMenuKey(K_BTN_BACK, 0) == K_BACKSPACE);
		/* Clear, enter 1, delete with Y, enter 2 and save. */
		M_Keydown(K_UPARROW);
		M_Keydown(K_ENTER);
		M_Keydown(K_DOWNARROW);
		M_Keydown(K_ENTER);
		M_Keydown(M_TouchMenuKey(K_BTN_BACK, 0));
		M_Keydown(K_RIGHTARROW);
		M_Keydown(K_ENTER);
		M_Keydown(K_UPARROW);
		M_Keydown(K_ENTER);
		M_Keydown(K_ESCAPE);
		assert(!strcmp(Cvar_VariableString("name"), "2"));
		puts("Touch controls, keyboard, menu anchoring, sleep/resume, context reset and VR smoke passed");
		Cbuf_AddText("quit\n");
		break;
	}
}

/* Equip on the local map only. Hold aim with the left grip and step up
 * with the right stick. Wait for actual magnification rather than a timer. */
static void ZoomFrame(void)
{
	static unsigned attempts;
	assert(++attempts < 240);
	if (zoom == EQUIPPING && CL_IsSniperEquipped(&cl.frame.playerstate))
		zoom = ZOOM_2X;
	else if (zoom == ZOOM_2X && vr.scope_drawn && vr.lens_open == 1 && fabsf(magnification - 2) < .001f)
	{
		Capture(&vr.scope, "scope2x.rgba");
		zoom = ZOOM_3X;
	}
	else if (zoom == ZOOM_3X && vr.scope_drawn && fabsf(magnification - 3) < .001f)
	{
		Capture(&vr.scope, "scope3x.rgba");
		zoom = RECENTER_STICK;
	}
	else if (zoom == RECENTER_STICK)
	{
		/* A held stick must never step again until released. */
		zoom = ZOOM_5X;
	}
	else if (zoom == ZOOM_5X && vr.scope_drawn && fabsf(magnification - 5) < .001f)
	{
		Capture(&vr.scope, "scope5x.rgba");
		zoom = CLOSING;
	}
	else if (zoom == CLOSING && !vr.scope_drawn && !CL_IsADSHeld())
	{
		assert(vr.lens_open == 0);
		zoom = REOPEN;
	}
	else if (zoom == REOPEN && vr.scope_drawn)
	{
		assert(vr.lens_open > 0 && vr.lens_open < 1);
		zoom = FAIL_SCOPE;
	}
	else if (zoom == FAIL_SCOPE)
	{
		assert(vr.scope_disabled && !vr.scope_drawn && !vr.failed);
		zoom = CHECK_FALLBACK;
	}
	else if (zoom == CHECK_FALLBACK)
	{
		assert(CL_ScopeAvailable() && !vr.scope_drawn && !vr.failed);
		zoom = RELEASING;
	}
	else if (zoom == RELEASING && !vr.scope_drawn && !CL_IsADSHeld())
		zoom = NO_ZOOM;
}

XrResult xrEndFrame(XrSession session, const XrFrameEndInfo *info)
{
	static float spawn_yaw;
	static int start_x, start_y;
	pressed_path = NULL;
	if (stereo == 40 && (cl.cmd.buttons & BUTTON_ULTIMATE)) ultimate_command = true;
	if (stereo == 40 && !*Vehicle() && Com_ServerState()) CombatControlsFrame();
	flash_eyes = 0;
	assert(info->displayTime == vr.frame.predictedDisplayTime);
	if (!vr.frame.shouldRender) assert(!info->layerCount);
	if (info->layerCount < 2)
	{
		assert(!eye_count && !scope_count);
		return XR_SUCCESS;  /* Connecting, loading or a skipped frame. */
	}

	const XrCompositionLayerProjection *layer = (const void *)info->layers[0];
	assert(layer->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION && layer->viewCount == 2);
	assert(eye_count == 2);
	assert(scope_count == ((CL_ScopeAvailable() || (zoom == CLOSING && vr.lens_open > 0)) && (!vr.scope_disabled || zoom == FAIL_SCOPE)));
	assert(info->layerCount == 2 + vr.scope_drawn);
	for (int i = 0; i < 2; i++)
	{
		XrSwapchainSubImage eye = layer->views[i].subImage;
		assert(eye.swapchain == vr.eyes[i].handle);
		assert(eye.imageRect.extent.width == expected_size && eye.imageRect.extent.height == expected_size);
	}
	const XrCompositionLayerQuad *hud = (const void *)info->layers[1 + vr.scope_drawn];
	assert(hud->type == XR_TYPE_COMPOSITION_LAYER_QUAD && hud->subImage.swapchain == vr.hud.handle);
	assert(hud->space == (vr.menu_anchored ? vr.local : vr.view));
	if (vr.scope_drawn)
	{
		const XrCompositionLayerQuad *scope = (const void *)info->layers[1];
		assert(scope->type == XR_TYPE_COMPOSITION_LAYER_QUAD && scope->subImage.swapchain == vr.scope.handle);
		assert(scope->layerFlags & XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT);
		assert(scope->space == vr.local && scope->eyeVisibility == XR_EYE_VISIBILITY_BOTH);
	}
	eye_count = scope_count = 0;
	if (*Vehicle())
	{
		if (VR_TankDriver(&cl.frame.playerstate)) assert(tank_sights == 2);
		tank_sights = 0;
		VehicleFrame();
		++stereo;
		return XR_SUCCESS;
	}
	if (zoom != NO_ZOOM)
	{
		ZoomFrame();
		return XR_SUCCESS;
	}

	const pmove_state_t *pm = &cl.frame.playerstate.pmove;
	if (stereo == 40)
	{
		if (!Com_ServerState()) ShopFrame();
		return XR_SUCCESS;
	}
	if (stereo == 8)
	{
		Capture(&vr.eyes[0], "left.rgba");
		Capture(&vr.eyes[1], "right.rgba");
		Capture(&vr.hud, "hud.rgba");
		right_hand = R_RegisterModel("models/vr/hand_r.md2");
		left_hand = R_RegisterModel("models/vr/hand_l.md2");
		assert(right_hand && left_hand && right_hand != left_hand);
		spawn_yaw = eye_yaw;
		start_x = pm->origin[0];
		start_y = pm->origin[1];
		if (Com_ServerState())
		{
			assert(CL_ScopeLevel() == 0);
			Cbuf_AddText("give Sniper Rifle\nuse Sniper Rifle\n");
			zoom = EQUIPPING;
		}
	}
	if (stereo >= 12)
	{
		float command = SHORT2ANGLE(cl.cmd.angles[YAW] + pm->delta_angles[YAW]);
		float direction = command - atan2f(cl.cmd.sidemove, cl.cmd.forwardmove) * VR_DEGREES;
		float aim = LostAim() ? HeadYaw() : HandYaw();
		assert(fabsf(remainderf(eye_yaw - spawn_yaw - HeadYaw(), 360)) < .1f);
		assert(fabsf(remainderf(command - spawn_yaw - aim, 360)) < .1f);
		assert(fabsf(remainderf(direction - eye_yaw, 360)) < .2f);
		assert(cl.cmd.forwardmove > 0);
	}
	if (stereo == 31 || stereo == 35)
	{
		int percent = stereo == 31 ? 75 : 100;
		Cvar_SetValue("vr_render_scale", percent);
		expected_size = EYE_SIZE * percent / 100;
	}
	if (++stereo == 40)
	{
		assert(hypotf(pm->origin[0] - start_x, pm->origin[1] - start_y) > 8);
	}
	return XR_SUCCESS;
}
