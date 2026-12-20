/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * OpenXR Android integration adapted from Team Beef's Quake2Quest,
 * Projects/Android/jni/Quake2VR/Q2VR_SurfaceView.c at d4dac8b5.
 * SDL owns the Android activity, EGL context and game thread. Keep frame
 * ownership here, outside the renderer DLL and the network simulation.
 */
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <SDL.h>
#include <openxr/openxr_platform.h>

#include "../header/client.h"
#include "vr.h"
#include "vr_math.h"
#include "vr_vehicle.h"

#define STEREO XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO
#define HUD_WIDTH 1280
#define HUD_HEIGHT 960
#define SCOPE_SIZE 512

typedef struct
{
	XrSwapchain handle;
	XrExtent2Di size;
	uint32_t count, index;
	GLuint *fbos, depth;
	bool acquired;
} vr_target_t;

static struct
{
	JavaVM *vm;
	jobject activity;
	XrInstance instance;
	XrSystemId system;
	XrSession session;
	XrSpace local, view;
	vr_target_t eyes[2], hud, scope;
	XrExtent2Di eye_extent[2];
	cvar_t *render_scale;
	XrCompositionLayerQuad scope_layer;
	bool scope_drawn, scope_disabled;
	GLuint lens_program;
	GLint lens_radius;
	float lens_open;
	XrTime lens_time;
	XrView views[2];
	XrFrameState frame;
	XrTime recenter_time;
	XrPosef head, menu_pose;
	bool menu_anchored;
	vr_vehicle_state_t vehicle;
	XrVector3f origin;
	float last_yaw;
	bool running, focused, begun, tracked, anchored, world_drawn, hud_drawn, failed;
} vr;

/* A renderer restart replaces vr, but the game can still be paused from
 * losing headset focus before Android replaced the EGL context. */
static bool vr_auto_paused;

static bool
VR_Check(XrResult result, const char *call)
{
	if (XR_FAILED(result))
	{
		Com_Printf("OpenXR: %s failed (%d)\n", call, result);
		return false;
	}
	return true;
}

#define XR_TRY(call) do { if (!VR_Check((call), #call)) return false; } while (0)

static bool
VR_CreateTarget(vr_target_t *target, int width, int height)
{
	XrSwapchainCreateInfo info = {.type = XR_TYPE_SWAPCHAIN_CREATE_INFO};
	info.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
	info.format = GL_SRGB8_ALPHA8;
	info.sampleCount = info.faceCount = info.arraySize = info.mipCount = 1;
	info.width = width;
	info.height = height;
	target->size = (XrExtent2Di){width, height};
	XR_TRY(xrCreateSwapchain(vr.session, &info, &target->handle));
	XR_TRY(xrEnumerateSwapchainImages(target->handle, 0, &target->count, NULL));
	if (!target->count) return false;

	XrSwapchainImageOpenGLESKHR *images = calloc(target->count, sizeof(*images));
	target->fbos = calloc(target->count, sizeof(*target->fbos));
	if (!images || !target->fbos)
	{
		free(images);
		return false;
	}
	for (uint32_t i = 0; i < target->count; ++i)
		images[i].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;

	bool ok = VR_Check(xrEnumerateSwapchainImages(target->handle, target->count,
			&target->count, (XrSwapchainImageBaseHeader *)images), "enumerate images");
	if (ok)
	{
		/* Only color images go to the compositor. Reuse depth across frames. */
		glGenRenderbuffers(1, &target->depth);
		glBindRenderbuffer(GL_RENDERBUFFER, target->depth);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
		glBindRenderbuffer(GL_RENDERBUFFER, 0);
		glGenFramebuffers(target->count, target->fbos);
		for (uint32_t i = 0; i < target->count; ++i)
		{
			glBindFramebuffer(GL_FRAMEBUFFER, target->fbos[i]);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				GL_TEXTURE_2D, images[i].image, 0);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
				GL_RENDERBUFFER, target->depth);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			{
				Com_Printf("OpenXR: incomplete framebuffer at %dx%d\n", width, height);
				ok = false;
				break;
			}
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}
	free(images);
	return ok;
}

static void
VR_DestroyTarget(vr_target_t *target)
{
	if (target->fbos) glDeleteFramebuffers(target->count, target->fbos);
	if (target->depth) glDeleteRenderbuffers(1, &target->depth);
	if (target->handle) xrDestroySwapchain(target->handle);
	free(target->fbos);
}

static void
VR_Bind(const vr_target_t *target)
{
	glBindFramebuffer(GL_FRAMEBUFFER, target->fbos[target->index]);
	glViewport(0, 0, target->size.width, target->size.height);
}

/* An unsuccessful image operation can leave the runtime holding an image.
 * Never retry that swapchain. The optional zoom view can be retired alone. */
static bool
VR_ImageResult(vr_target_t *target, XrResult result, const char *operation)
{
	if (result == XR_SUCCESS) return true;
	Com_Printf("OpenXR: image %s failed (%d)\n", operation, result);
	if (target == &vr.scope && result != XR_SESSION_LOSS_PENDING &&
		result != XR_ERROR_SESSION_LOST && result != XR_ERROR_INSTANCE_LOST)
		vr.scope_disabled = true;
	else
		vr.failed = true;
	return false;
}

static bool
VR_Acquire(vr_target_t *target)
{
	XrSwapchainImageAcquireInfo acquire = {.type = XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
	XrSwapchainImageWaitInfo wait = {.type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO,
		.timeout = XR_INFINITE_DURATION};
	if (vr.failed ||
		!VR_ImageResult(target, xrAcquireSwapchainImage(target->handle, &acquire, &target->index), "acquire") ||
		!VR_ImageResult(target, xrWaitSwapchainImage(target->handle, &wait), "wait"))
		return false;
	target->acquired = true;
	VR_Bind(target);
	glDisable(GL_SCISSOR_TEST);
	glClearColor(0, 0, 0, target == &vr.hud ? 0 : 1);
	glClear(GL_COLOR_BUFFER_BIT);
	return true;
}

static bool
VR_Release(vr_target_t *target)
{
	if (!target->acquired) return false;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glFlush();
	XrSwapchainImageReleaseInfo release = {.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
	target->acquired = false;
	return VR_ImageResult(target, xrReleaseSwapchainImage(target->handle, &release), "release");
}

static bool
VR_CreateSession(void)
{
	JNIEnv *env = SDL_AndroidGetJNIEnv();
	if (!env || (*env)->GetJavaVM(env, &vr.vm) != JNI_OK) return false;
	jobject activity = SDL_AndroidGetActivity();
	if (!activity) return false;
	vr.activity = (*env)->NewGlobalRef(env, activity);
	(*env)->DeleteLocalRef(env, activity);
	if (!vr.activity) return false;

	PFN_xrInitializeLoaderKHR init = NULL;
	XR_TRY(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction *)&init));
	XrLoaderInitInfoAndroidKHR loader = {.type = XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR,
		.applicationVM = vr.vm, .applicationContext = vr.activity};
	XR_TRY(init((XrLoaderInitInfoBaseHeaderKHR *)&loader));

	const char *extensions[] = {XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,
		XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME};
	XrInstanceCreateInfoAndroidKHR android = {.type = XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR,
		.applicationVM = vr.vm, .applicationActivity = vr.activity};
	XrInstanceCreateInfo info = {.type = XR_TYPE_INSTANCE_CREATE_INFO, .next = &android,
		.enabledExtensionCount = 2, .enabledExtensionNames = extensions,
		.applicationInfo = {.applicationName = "Plastic Platoon VR",
			.applicationVersion = 1, .engineName = "Yamagi Quake II",
			.engineVersion = 1, .apiVersion = XR_MAKE_VERSION(1, 0, 0)}};
	XR_TRY(xrCreateInstance(&info, &vr.instance));

	XrSystemGetInfo system = {.type = XR_TYPE_SYSTEM_GET_INFO,
		.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY};
	XR_TRY(xrGetSystem(vr.instance, &system, &vr.system));
	PFN_xrGetOpenGLESGraphicsRequirementsKHR requirements = NULL;
	XR_TRY(xrGetInstanceProcAddr(vr.instance, "xrGetOpenGLESGraphicsRequirementsKHR",
		(PFN_xrVoidFunction *)&requirements));
	XrGraphicsRequirementsOpenGLESKHR limits = {.type = XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
	XR_TRY(requirements(vr.instance, vr.system, &limits));

	XrGraphicsBindingOpenGLESAndroidKHR binding = {.type = XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR,
		.display = eglGetCurrentDisplay(), .context = eglGetCurrentContext()};
	EGLint id, count;
	if (!eglQueryContext(binding.display, binding.context, EGL_CONFIG_ID, &id)) return false;
	const EGLint attrs[] = {EGL_CONFIG_ID, id, EGL_NONE};
	if (!eglChooseConfig(binding.display, attrs, &binding.config, 1, &count) || count != 1)
		return false;

	XrSessionCreateInfo session = {.type = XR_TYPE_SESSION_CREATE_INFO,
		.next = &binding, .systemId = vr.system};
	XR_TRY(xrCreateSession(vr.instance, &session, &vr.session));
	XrReferenceSpaceCreateInfo space = {.type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO,
		.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL,
		.poseInReferenceSpace.orientation.w = 1};
	XR_TRY(xrCreateReferenceSpace(vr.session, &space, &vr.local));
	space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
	XR_TRY(xrCreateReferenceSpace(vr.session, &space, &vr.view));

	uint32_t views;
	XrViewConfigurationView config[2] = {{.type = XR_TYPE_VIEW_CONFIGURATION_VIEW},
		{.type = XR_TYPE_VIEW_CONFIGURATION_VIEW}};
	XR_TRY(xrEnumerateViewConfigurationViews(vr.instance, vr.system, STEREO, 2, &views, config));
	if (views != 2) return false;
	for (int i = 0; i < 2; ++i)
	{
		vr.views[i].type = XR_TYPE_VIEW;
		if (!VR_CreateTarget(&vr.eyes[i], config[i].recommendedImageRectWidth,
				config[i].recommendedImageRectHeight)) return false;
	}
	return VR_CreateTarget(&vr.hud, HUD_WIDTH, HUD_HEIGHT) && VR_InputInit(vr.instance, vr.session);
}

bool
VR_Init(int *width, int *height)
{
	if (!VR_CreateSession())
	{
		VR_Shutdown();
		return false;
	}
	/* viddef is the flat UI canvas. Each eye gets its own runtime dimensions. */
	*width = HUD_WIDTH;
	*height = HUD_HEIGHT;
	vr.render_scale = Cvar_Get("vr_render_scale", "100", CVAR_ARCHIVE);
	Com_Printf("OpenXR: stereo, left eye %dx%d, HUD %dx%d\n",
		vr.eyes[0].size.width, vr.eyes[0].size.height, *width, *height);
	return true;
}

void
VR_Shutdown(void)
{
	if (vr.begun) VR_EndFrame();
	if (vr.session) VR_InputShutdown();
	for (int i = 0; i < 2; ++i) VR_DestroyTarget(&vr.eyes[i]);
	VR_DestroyTarget(&vr.hud);
	VR_DestroyTarget(&vr.scope);
	if (vr.lens_program) glDeleteProgram(vr.lens_program);
	if (vr.view) xrDestroySpace(vr.view);
	if (vr.local) xrDestroySpace(vr.local);
	if (vr.session) xrDestroySession(vr.session);
	if (vr.instance) xrDestroyInstance(vr.instance);
	if (vr.activity)
	{
		JNIEnv *env = SDL_AndroidGetJNIEnv();
		(*env)->DeleteGlobalRef(env, vr.activity);
	}
	memset(&vr, 0, sizeof(vr));
}

static bool
VR_ProcessEvents(void)
{
	for (;;)
	{
		XrEventDataBuffer event = {.type = XR_TYPE_EVENT_DATA_BUFFER};
		XrResult result = xrPollEvent(vr.instance, &event);
		if (result == XR_EVENT_UNAVAILABLE) return true;
		if (!VR_Check(result, "poll events")) return false;
		if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) return false;
		if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)
		{
			const XrEventDataReferenceSpaceChangePending *change = (const void *)&event;
			if (change->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL)
				vr.recenter_time = change->changeTime;
		}
		if (event.type != XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;

		const XrEventDataSessionStateChanged *change = (const void *)&event;
		if (!vr.focused && change->state == XR_SESSION_STATE_FOCUSED)
		{
			/* The player may have put the headset down between sessions. */
			vr.anchored = vr.menu_anchored = false;
		}
		vr.focused = change->state == XR_SESSION_STATE_FOCUSED;
		if (change->state == XR_SESSION_STATE_READY)
		{
			XrSessionBeginInfo begin = {.type = XR_TYPE_SESSION_BEGIN_INFO,
				.primaryViewConfigurationType = STEREO};
			XR_TRY(xrBeginSession(vr.session, &begin));
			vr.running = true;
		}
		else if (change->state == XR_SESSION_STATE_STOPPING)
		{
			XR_TRY(xrEndSession(vr.session));
			vr.running = false;
			vr.anchored = false;
		}
		else if (change->state == XR_SESSION_STATE_EXITING ||
		         change->state == XR_SESSION_STATE_LOSS_PENDING)
			return false;
	}
}

static bool
VR_Locate(void)
{
	XrSpaceLocation location = {.type = XR_TYPE_SPACE_LOCATION};
	XR_TRY(xrLocateSpace(vr.view, vr.local, vr.frame.predictedDisplayTime, &location));
	const XrSpaceLocationFlags valid = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
		XR_SPACE_LOCATION_POSITION_VALID_BIT;
	if ((location.locationFlags & valid) != valid) return false;
	vr.head = location.pose;

	XrViewLocateInfo locate = {.type = XR_TYPE_VIEW_LOCATE_INFO,
		.viewConfigurationType = STEREO, .displayTime = vr.frame.predictedDisplayTime,
		.space = vr.local};
	XrViewState state = {.type = XR_TYPE_VIEW_STATE};
	uint32_t count;
	XR_TRY(xrLocateViews(vr.session, &locate, &state, 2, &count, vr.views));
	const XrViewStateFlags flags = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
	return count == 2 && (state.viewStateFlags & flags) == flags;
}

/* Run the game once per compositor frame. Let SDL pump events and keep the
 * connection alive even while OpenXR is waiting for the session to start. */
void
VR_BeginFrame(void)
{
	vr.tracked = vr.world_drawn = vr.hud_drawn = vr.scope_drawn = false;
	if (!vr.instance || vr.failed || !VR_ProcessEvents())
		Com_Quit();
	if (!vr.running)
	{
		SDL_Delay(15);
		return;
	}
	XrFrameWaitInfo wait = {.type = XR_TYPE_FRAME_WAIT_INFO};
	XrFrameBeginInfo begin = {.type = XR_TYPE_FRAME_BEGIN_INFO};
	vr.frame = (XrFrameState){.type = XR_TYPE_FRAME_STATE};
	if (!VR_Check(xrWaitFrame(vr.session, &wait, &vr.frame), "wait frame") ||
		!VR_Check(xrBeginFrame(vr.session, &begin), "begin frame"))
		Com_Quit();
	vr.begun = true;
	/* A pending event can precede the first new-space pose by several frames. */
	if (vr.recenter_time && vr.frame.predictedDisplayTime >= vr.recenter_time)
	{
		vr.anchored = vr.menu_anchored = false;
		vr.recenter_time = 0;
	}
	vr.tracked = VR_Locate();
}

void
VR_PollInput(void)
{
	/* SDL window focus and headset focus can change in either order. Use
	 * OpenXR alone for pausing and only undo pauses we started ourselves. */
	if (!vr.focused && cls.state == ca_active && cls.key_dest == key_game &&
		!cl_paused->value && Com_ServerState() && Cvar_VariableValue("maxclients") == 1 &&
		Cvar_VariableValue("vid_pauseonfocuslost") != 1)
	{
		vr_auto_paused = true;
		Cvar_SetValue("paused", 1);
		if (Cvar_VariableValue("ogg_pausewithgame") == 1 && OGG_Status() == PLAY)
			Cbuf_AddText("ogg toggle\n");
	}
	else if (vr.focused && vr_auto_paused)
	{
		vr_auto_paused = false;
		if (cls.key_dest != key_menu && cls.key_dest != key_console && cl_paused->value)
		{
			Cvar_SetValue("paused", 0);
			if (Cvar_VariableValue("ogg_pausewithgame") == 1 && OGG_Status() == PAUSE)
				Cbuf_AddText("ogg toggle\n");
		}
	}
	/* Touch uses the gamepad bindings even before the first button press.
	 * OpenXR stick movement alone doesn't generate a Key_Event. */
	if (vr.begun && vr.focused) Key_SetInputGamepad(0);
	VR_InputUpdate(vr.begun && vr.focused && vr.tracked, vr.local,
		vr.frame.predictedDisplayTime, vr.head.orientation);
}

void
VR_ApplyHeadAngles(void)
{
	if (!vr.tracked) return;
	vec3_t angles;
	VR_Angles(vr.head.orientation, angles);
	/* Preserve server spawn/teleport yaw and stick snap turns. Never send
	 * tracking coordinates, IPD or head tilt in a player command. */
	if (!vr.anchored)
	{
		vr.origin = vr.head.position;
		vr.anchored = true;
	}
	else
		cl.viewangles[YAW] += remainderf(angles[YAW] - vr.last_yaw, 360.0f);
	vr.last_yaw = angles[YAW];
	cl.viewangles[PITCH] = angles[PITCH] - SHORT2ANGLE(cl.frame.playerstate.pmove.delta_angles[PITCH]);
	cl.viewangles[ROLL] = 0;
}

bool
VR_BeginScreen(void)
{
	/* Loading and console paths may also flush outside a frame or recursively. */
	if (!vr.begun || !vr.frame.shouldRender || vr.hud_drawn || vr.hud.acquired)
		return false;
	return VR_Acquire(&vr.hud);
}

void
VR_EndScreen(void)
{
	vr.hud_drawn = VR_Release(&vr.hud);
}

static void
VR_EyeOrigins(vec3_t start, float yaw, vec3_t origins[2], vec3_t center)
{
	/* Clip one head-sized box. Clipping individual eyes next to a wall
	 * changes the player's eye separation and distorts stereo depth. */
	vec3_t lean, end, mins, maxs = {1, 1, 1};
	VR_Offset(vr.head.position, vr.origin, yaw, lean);
	float length = VectorLength(lean);
	if (length > 12.0f) VectorScale(lean, 12.0f / length, lean);
	VectorAdd(start, lean, end);
	for (int i = 0; i < 2; ++i)
	{
		VR_Offset(vr.views[i].pose.position, vr.head.position, yaw, origins[i]);
		for (int j = 0; j < 3; ++j)
			maxs[j] = fmaxf(maxs[j], 1.0f + fabsf(origins[i][j]));
	}
	VectorNegate(maxs, mins);
	const player_state_t *ps = &cl.frame.playerstate;
	int vehicle = ps->pmove.pm_type == PM_VEHICLE ? ps->stats[STAT_VEHICLE_ENTITY] :
		CL_LocalHelicopter(&cl.frame, cl_parse_entities);
	trace_t trace = vehicle > 0 ? CL_TraceSnapshot(&cl.frame, cl_parse_entities, vehicle,
		MASK_SOLID, start, mins, maxs, end) : CL_PMTrace(start, mins, maxs, end);
	VectorCopy((trace.startsolid || trace.allsolid ? start : trace.endpos), center);
	for (int i = 0; i < 2; ++i)
		VectorAdd(center, origins[i], origins[i]);
}

static void
VR_EyeView(refdef_t *eye, int index, float yaw, const vec3_t origin)
{
	const XrView *view = &vr.views[index];
	const XrFovf fov = view->fov;
	eye->x = eye->y = 0;
	eye->width = vr.eye_extent[index].width;
	eye->height = vr.eye_extent[index].height;
	eye->vr_tangents[0] = tanf(fov.angleLeft);
	eye->vr_tangents[1] = tanf(fov.angleRight);
	eye->vr_tangents[2] = tanf(fov.angleDown);
	eye->vr_tangents[3] = tanf(fov.angleUp);
	eye->fov_x = (fov.angleRight - fov.angleLeft) * VR_DEGREES;
	eye->fov_y = (fov.angleUp - fov.angleDown) * VR_DEGREES;

	VectorCopy(origin, eye->vieworg);
	VR_Angles(view->pose.orientation, eye->viewangles);
	eye->viewangles[YAW] += yaw;
}

static void
VR_DrawReticle(const refdef_t *eye, const vec3_t target, bool tank)
{
	vec3_t delta, forward, right, up;
	float x, y;
	VectorSubtract(target, eye->vieworg, delta);
	AngleVectors(eye->viewangles, forward, right, up);
	if (VR_Project(eye->vr_tangents, DotProduct(delta, forward), DotProduct(delta, right),
			DotProduct(delta, up), &x, &y))
	{
		if (tank)
			SCR_DrawTankReticle(eye, x * eye->width - eye->width / 2,
				y * eye->height - eye->height / 2);
		else
			SCR_DrawEyeCrosshair(x * eye->width, y * eye->height, eye->width);
	}
}

bool
VR_ScopeVisible(void)
{
	return vr.scope_drawn;
}

/* One full-screen triangle masks both the rendered scene and reticle.
 * RGB scales the existing image while alpha replaces its opacity. */
static bool
VR_CreateLens(void)
{
	static const char *sources[] = {
		"#version 300 es\n"
		"out highp vec2 uv;\n"
		"void main() {\n"
		"  uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;\n"
		"  gl_Position = vec4(uv, 0.0, 1.0);\n"
		"}\n",
		"#version 300 es\n"
		"precision highp float;\n"
		"in vec2 uv; uniform float radius; out vec4 mask;\n"
		"void main() {\n"
		"  float edge = radius - length(uv);\n"
		"  float inside = smoothstep(0.024, 0.030, edge);\n"
		"  mask = vec4(vec3(inside), smoothstep(0.0, 0.006, edge));\n"
		"}\n"
	};
	GLuint program = glCreateProgram();
	for (int i = 0; i < 2; i++)
	{
		GLuint shader = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
		glShaderSource(shader, 1, &sources[i], NULL);
		glCompileShader(shader);
		glAttachShader(program, shader);
		glDeleteShader(shader);
	}
	glLinkProgram(program);
	GLint linked;
	glGetProgramiv(program, GL_LINK_STATUS, &linked);
	if (!linked)
	{
		char log[512] = {0};
		glGetProgramInfoLog(program, sizeof(log), NULL, log);
		Com_Printf("OpenXR: lens mask failed: %s\n", log);
		glDeleteProgram(program);
		return false;
	}
	vr.lens_program = program;
	vr.lens_radius = glGetUniformLocation(program, "radius");
	return true;
}

static void
VR_MaskLens(void)
{
	/* Restore renderer-owned state, including its cached program and VAO. */
	GLint program, vao, src, dst, src_alpha, dst_alpha;
	glGetIntegerv(GL_CURRENT_PROGRAM, &program);
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
	glGetIntegerv(GL_BLEND_SRC_RGB, &src);
	glGetIntegerv(GL_BLEND_DST_RGB, &dst);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_alpha);
	glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_alpha);
	GLboolean blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST);
	GLboolean cull = glIsEnabled(GL_CULL_FACE);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ONE, GL_ZERO);
	glBindVertexArray(0);
	glUseProgram(vr.lens_program);
	float t = vr.lens_open;
	glUniform1f(vr.lens_radius, t * t * (3 - 2 * t));
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glUseProgram(program);
	glBindVertexArray(vao);
	glBlendFuncSeparate(src, dst, src_alpha, dst_alpha);
	if (!blend) glDisable(GL_BLEND);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (cull) glEnable(GL_CULL_FACE);
}

/* Render the magnified picture once. Both eyes see the same small panel
 * through the compositor, with their normal field of view all around it. */
static void
VR_DrawScope(const refdef_t *view, float yaw)
{
	if (vr.scope_disabled || !vr.focused || cl_paused->value || cls.key_dest != key_game ||
		!CL_IsSniperEquipped(&cl.frame.playerstate) ||
		cl.frame.playerstate.stats[STAT_SPECTATOR] ||
		(cl.frame.playerstate.stats[STAT_LAYOUTS] & LAYOUT_QUARTERMASTER))
	{
		vr.lens_open = 0;
		vr.lens_time = 0;
		return;
	}
	/* Animate just the aperture. Changing the panel size would distort zoom. */
	XrTime now = vr.frame.predictedDisplayTime;
	float dt = vr.lens_time ? (now - vr.lens_time) * 1e-9f : cls.rframetime;
	vr.lens_time = now;
	float step = Q_clamp(dt, 0.0f, 0.05f) / 0.11f;
	vr.lens_open = Q_clamp(vr.lens_open + (CL_ScopeAvailable() ? step : -step), 0.0f, 1.0f);
	if (vr.lens_open <= 0) return;
	if (!vr.scope.handle && (!VR_CreateTarget(&vr.scope, SCOPE_SIZE, SCOPE_SIZE) ||
		!VR_CreateLens()))
	{
		vr.scope_disabled = true;
		Com_Printf("OpenXR: extra view unavailable, continuing without zoom\n");
		return;
	}
	if (!VR_Acquire(&vr.scope)) return;

	const float width = 1.0f, distance = 1.5f;
	const float t = VR_PanelTangent(width, distance, CL_PlainFov(), CL_ScopedFov());
	refdef_t scope = *view; /* Original scene, without the local hands. */
	scope.x = scope.y = 0;
	scope.width = scope.height = SCOPE_SIZE;
	scope.vr_tangents[0] = scope.vr_tangents[2] = -t;
	scope.vr_tangents[1] = scope.vr_tangents[3] = t;
	scope.fov_x = scope.fov_y = 2.0f * atanf(t) * VR_DEGREES;
	VR_ControllerAim(scope.viewangles);
	scope.viewangles[ROLL] = 0;
	vr.scope_layer = (XrCompositionLayerQuad){
		.type = XR_TYPE_COMPOSITION_LAYER_QUAD, .space = vr.local,
		.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT,
		.eyeVisibility = XR_EYE_VISIBILITY_BOTH, .size = {width, width},
		.pose = VR_PanelPose(vr.head.position, scope.viewangles[PITCH], scope.viewangles[YAW] - yaw, distance),
		.subImage = {.swapchain = vr.scope.handle, .imageRect.extent = vr.scope.size}
	};
	R_BeginFrame(0);
	R_RenderFrame(&scope);
	/* Compact viewfinder with high-contrast marks against light or dark maps. */
	const int n = SCOPE_SIZE, mid = n / 2;
	for (int i = 0; i <= 1; i++)
	{
		int start = i ? mid + 6 : mid - 86;
		Draw_Fill(start, mid - 2, 80, 4, 0);
		Draw_Fill(mid - 2, start, 4, 80, 0);
		Draw_Fill(start, mid - 1, 80, 2, 15);
		Draw_Fill(mid - 1, start, 2, 80, 15);
	}
	if (crosshair->value)
		SCR_DrawBloom(mid, mid, 2, &cl.frame.playerstate,
			CL_PreviousPlayerState(&cl.frame, cl.frames), cl.lerpfrac);
	R_EndFrame();
	VR_MaskLens();
	vr.scope_drawn = VR_Release(&vr.scope);
}

bool
VR_GrappleInReach(const usercmd_t *cmd)
{
	const player_state_t *ps = &cl.frame.playerstate;
	vec3_t angles, forward, end;
	for (int i = 0; i < 3; i++)
		angles[i] = SHORT2ANGLE((short)(cmd->angles[i] + ps->pmove.delta_angles[i]));
	AngleVectors(angles, forward, NULL, NULL);
	VectorMA(cl.refdef.vieworg, PP_GRAPPLE_RANGE, forward, end);
	bool tentacles = PP_InfectedView(ps->stats) && (ps->stats[STAT_DM_PERKS] & (1 << MUT_TENTACLES));
	trace_t hit = CL_TraceSnapshot(&cl.frame, cl_parse_entities, cl.playernum + 1,
		tentacles ? MASK_SHOT : MASK_SOLID, cl.refdef.vieworg, vec3_origin, vec3_origin, end);
	return hit.fraction < 1 && !hit.startsolid && !hit.allsolid &&
		(!hit.surface || !(hit.surface->flags & SURF_SKY));
}

void
VR_RenderWorld(refdef_t *view)
{
	if (!vr.tracked || !vr.anchored) return;
	const player_state_t *ps = &cl.frame.playerstate;
	const player_state_t *previous = CL_PreviousPlayerState(&cl.frame, cl.frames);
	const float lerp = cl_paused->value ? 1.0f : cl.lerpfrac;
	/* Prediction follows the command direction. Restore the headset basis
	 * for positional sound and directional HUD cues after building the scene. */
	VR_Angles(vr.head.orientation, view->viewangles);
	view->viewangles[YAW] = VR_VehicleYaw(&vr.vehicle, ps, previous, lerp,
		cl.viewangles[YAW] + SHORT2ANGLE(ps->pmove.delta_angles[YAW]));
	AngleVectors(view->viewangles, cl.v_forward, cl.v_right, cl.v_up);
	if (!vr.hud.acquired) return;
	vec3_t origins[2], center;
	const float yaw = view->viewangles[YAW] - vr.last_yaw;
	VR_EyeOrigins(view->vieworg, yaw, origins, center);
	refdef_t scene = *view;
	VR_AddHands(&scene, vr.head.position, yaw, center);
	if (ps->stats[STAT_GRAPPLE_FLIGHT] || (ps->pmove.pm_flags & PMF_GRAPPLING))
	{
		XrPosef pose;
		bool squeezed;
		vec3_t start;
		if (VR_GripPose(VR_AimHand(), &pose, &squeezed))
		{
			VR_Offset(pose.position, vr.head.position, yaw, start);
			VectorAdd(center, start, start);
		}
		else
		{
			VectorMA(center, 8, cl.v_right, start);
			start[2] -= 9;
		}
		CL_AddLocalGrapple(&scene, start);
	}

	/* Trace once from the shared player origin. Projecting the same point per
	 * eye preserves depth when leaning or pointing away from the headset. */
	vec3_t aim, target;
	bool tank = VR_TankDriver(ps);
	int helicopter = CL_LocalHelicopter(&cl.frame, cl_parse_entities);
	bool reticle = tank || (crosshair->value && (helicopter || VR_ControllerAim(aim)));
	if (tank)
	{
		CL_TankReticleTarget(&cl.frame, previous, cl_parse_entities, lerp, NULL, target);
	}
	else if (reticle)
	{
		vec3_t forward, end;
		if (helicopter)
		{
			VectorCopy(view->viewangles, aim);
			aim[PITCH] = Q_clamp(aim[PITCH], -PP_HELICOPTER_PITCH_LIMIT, PP_HELICOPTER_PITCH_LIMIT);
		}
		AngleVectors(aim, forward, NULL, NULL);
		VectorMA(view->vieworg, 8192, forward, end);
		trace_t trace = CL_TraceSnapshot(&cl.frame, cl_parse_entities,
			helicopter ? helicopter : cl.playernum + 1, MASK_SHOT, view->vieworg, vec3_origin, vec3_origin, end);
		VectorCopy(trace.endpos, target);
	}
	R_EndFrame(); /* Flush any queued UI before changing the framebuffer. */
	/* CL_AddEntities and gameplay effects have already run once. Render
	 * independent copies so prediction and audio retain the center pose. */
	for (int i = 0; i < 2; ++i)
	{
		if (!VR_Acquire(&vr.eyes[i])) break;
		vr.eye_extent[i] = VR_EyeExtent(vr.eyes[i].size, vr.render_scale->value);
		refdef_t eye = scene;
		VR_EyeView(&eye, i, yaw, origins[i]);
		glViewport(0, 0, eye.width, eye.height);
		R_BeginFrame(0);
		R_RenderFrame(&eye);
		if (reticle) VR_DrawReticle(&eye, target, tank);
		R_EndFrame();
		if (!VR_Release(&vr.eyes[i])) break;
		if (i == 1) vr.world_drawn = true;
	}
	if (vr.world_drawn) VR_DrawScope(view, yaw);
	VR_Bind(&vr.hud);
	R_BeginFrame(0);
	R_EndWorldRenderpass();
}

void
VR_EndFrame(void)
{
	if (!vr.begun) return;
	/* ERR_DROP can unwind past the renderer via longjmp. Never leak a
	 * swapchain image or submit an incomplete pair after a dropped frame. */
	VR_Release(&vr.hud);
	VR_Release(&vr.scope);
	for (int i = 0; i < 2; ++i) VR_Release(&vr.eyes[i]);

	const XrCompositionLayerBaseHeader *layers[3];
	XrCompositionLayerProjectionView views[2];
	XrCompositionLayerProjection projection = {.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION,
		.space = vr.local, .viewCount = 2, .views = views};
	XrCompositionLayerQuad quad = {.type = XR_TYPE_COMPOSITION_LAYER_QUAD,
		.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT,
		.space = vr.view, .eyeVisibility = XR_EYE_VISIBILITY_BOTH,
		.pose = {.orientation.w = 1, .position.z = -1.5f}, .size = {1.6f, 1.2f},
		.subImage = {.swapchain = vr.hud.handle, .imageRect.extent = vr.hud.size}};
	/* Keep one level panel through nested screens. Gameplay indicators still
	 * travel with the headset once the menu or scoreboard closes. */
	bool menu = cls.key_dest != key_game || (cl.frame.playerstate.stats[STAT_LAYOUTS] &
		(1 | 2 | LAYOUT_QUARTERMASTER | LAYOUT_DM_AWARDS));
	if (!menu)
		vr.menu_anchored = false;
	else if (vr.hud_drawn)
	{
		if (!vr.menu_anchored && vr.tracked)
		{
			vec3_t angles;
			VR_Angles(vr.head.orientation, angles);
			vr.menu_pose = VR_PanelPose(vr.head.position, 0, angles[YAW], 1.5f);
			vr.menu_anchored = true;
		}
		if (vr.menu_anchored)
		{
			quad.space = vr.local;
			quad.pose = vr.menu_pose;
		}
	}
	XrFrameEndInfo end = {.type = XR_TYPE_FRAME_END_INFO,
		.displayTime = vr.frame.predictedDisplayTime,
		.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE, .layers = layers};
	if (vr.world_drawn && vr.hud_drawn && !vr.failed)
	{
		for (int i = 0; i < 2; ++i)
		{
			views[i] = (XrCompositionLayerProjectionView){
				.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW,
				.pose = vr.views[i].pose, .fov = vr.views[i].fov,
				.subImage = {.swapchain = vr.eyes[i].handle,
					.imageRect.extent = vr.eye_extent[i]}};
		}
		layers[end.layerCount++] = (const void *)&projection;
		if (vr.scope_drawn) layers[end.layerCount++] = (const void *)&vr.scope_layer;
	}
	if (vr.hud_drawn && !vr.failed) layers[end.layerCount++] = (const void *)&quad;
	vr.begun = false;
	if (!VR_Check(xrEndFrame(vr.session, &end), "end frame")) vr.failed = true;
}
