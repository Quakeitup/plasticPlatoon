/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * API between the client and renderers.
 *
 * =======================================================================
 */

#include <assert.h>
#include <errno.h>

#include "../../client/header/client.h"
#include "../../client/header/keyboard.h"
#include "../../common/header/pp_localfile.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#endif
#ifdef PP_VR
#include "../vr/vr.h"
#endif

// --------

// Screenshots
// -----------

#include "../../common/unzip/miniz/miniz.h"

static unsigned char*
compress_for_stbiw(unsigned char *data, int data_len, int *out_len, int quality)
{
	uLongf bufSize = compressBound(data_len);
	unsigned char* buf = malloc(bufSize);

	if (buf == NULL)
	{
		return NULL;
	}

	if (compress2(buf, &bufSize, data, data_len, quality) != Z_OK)
	{
		free(buf);
		return NULL;
	}

	*out_len = bufSize;

	return buf;
}

#define STBIW_ZLIB_COMPRESS compress_for_stbiw
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "header/stb_image_write.h"

static cvar_t *screenshot_dir;

static qboolean
VID_MakeScreenshotDir(const char *path)
{
#ifdef _WIN32
	wchar_t wide[MAX_OSPATH];
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_OSPATH))
	{
		errno = EINVAL;
		return false;
	}
	return !_wmkdir(wide) || errno == EEXIST;
#else
	return PP_MakeDir(path);
#endif
}

/* FS_CreatePath uses fatal errors. A bad screenshot preference should only
 * cost the player this capture. Return the offset for appending a filename. */
static int
VID_ScreenshotDirectory(char *path, size_t size)
{
	const char *dir = screenshot_dir->string;
	const char *base = FS_Gamedir();
	int length;

	if (!dir[0])
	{
		dir = "scrnshot";
	}
	if (dir[0] == '~' && dir[1] == '/')
	{
#ifdef _WIN32
		base = getenv("USERPROFILE");
#else
		base = getenv("HOME");
#endif
		if (!base || !*base)
		{
			Com_Printf("Screenshot: no home directory for %s\n", dir);
			return 0;
		}
		dir += 2;
	}
	else if (dir[0] == '/'
#ifdef _WIN32
		|| dir[0] == '\\' || dir[1] == ':'
#endif
	)
	{
		base = NULL;
	}

	length = snprintf(path, size, "%s%s%s/", base ? base : "", base ? "/" : "", dir);
	if (length < 0 || (size_t)length + sizeof("q2_0000.png") > size)
	{
		Com_Printf("Screenshot: path too long\n");
		return 0;
	}
	char *p = path + 1;
#ifdef _WIN32
	Q_replacebackslash(path);
	if (path[1] == ':' && path[2] == '/')
	{
		p = path + 3;
	}
#endif
	for (; *p; ++p)
	{
		if (*p != '/' || p[-1] == '/')
		{
			continue;
		}
		*p = '\0';
		if (!Sys_IsDir(path) && !VID_MakeScreenshotDir(path))
		{
			Com_Printf("Screenshot: couldn't create %s (%s)\n", path, strerror(errno));
			return 0;
		}
		*p = '/';
	}
	return length;
}

/* Reserve the number before encoding so two clients can't overwrite a shot.
 * MinGW's msvcrt doesn't support the C11 exclusive fopen mode. */
static FILE *
VID_CreateScreenshot(const char *path)
{
#ifdef _WIN32
	wchar_t wide[MAX_OSPATH];
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_OSPATH))
	{
		errno = EINVAL;
		return NULL;
	}
	int fd = _wopen(wide, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
	if (fd < 0)
	{
		return NULL;
	}
	FILE *file = _fdopen(fd, "wb");
	if (!file)
	{
		_close(fd);
		_wremove(wide);
	}
	return file;
#else
	return fopen(path, "wbx");
#endif
}

static void
VID_WriteImageData(void *file, void *data, int size)
{
	fwrite(data, 1, size, file);
}

#ifdef PP_PLAYTEST
qboolean
VID_WritePlaytestPNG(FILE *file, int width, int height, int comp, const byte *data)
{
	stbi_write_png_compression_level = 1;
	return stbi_write_png_to_func(VID_WriteImageData, file, width, height, comp, data, 0);
}
#endif

/*
 * Writes a screenshot. This function is called with raw image data of
 * width*height pixels, each pixel has comp bytes. Must be 3 or 4, for
 * RGB or RGBA. The pixels must be given row-wise, stating at the top
 * left.
 */
void VID_WriteScreenshot(int width, int height, int comp, const void* data)
{
	char checkname[MAX_OSPATH];
	FILE *file = NULL;
	int i, success = 0;
	static const char* supportedFormats[] = { "tga", "bmp", "png", "jpg" };
	static const int numFormats = ARRLEN(supportedFormats);
	int format = 2; // 0=tga, 1=bmp, 2=png, 3=jpg
	int quality = 85;
	int argc = Cmd_Argc();

#ifdef PP_PLAYTEST
	if (Playtest_Capture(width, height, comp, data))
	{
		return;
	}
#endif

	if (argc > 1)
	{
		const char* maybeFormat = Cmd_Argv(1);

		for (i = 0; i < numFormats; ++i)
		{
			if (Q_stricmp(maybeFormat, supportedFormats[i]) == 0)
			{
				format = i;
				break;
			}
		}

		if (i == numFormats)
		{
			Com_Printf("the (optional) second argument to 'screenshot' is the format, one of \"tga\", \"bmp\", \"png\", \"jpg\"\n");
			return;
		}

		if (argc > 2)
		{
			const char* q = Cmd_Argv(2);
			size_t qualityStrLen = strlen(q);

			for (i = 0; i < qualityStrLen; ++i)
			{
				if (q[i] < '0' || q[i] > '9')
				{
					Com_Printf("The (optional!) third argument to 'screenshot' is jpg quality, a number between 1 and 100\n");
					Com_Printf("  or png compression level, between 0 and 9!\n");

					return;
				}
			}

			quality = atoi(q);

			if (format == 2) // png
			{
				if (quality < 0)
				{
					quality = 0;
				}
				else if (quality > 9)
				{
					quality = 9;
				}
			}
			else if(format == 3) // jpg
			{
				if (quality < 1)
				{
					quality = 1;
				}
				else if (quality > 100)
				{
					quality = 100;
				}
			}
		}
	}

	int offset = VID_ScreenshotDirectory(checkname, sizeof(checkname));
	if (!offset)
	{
		return;
	}

	for (i = 0; i <= 9999; i++)
	{
		Com_sprintf(checkname + offset, sizeof(checkname) - offset, "q2_%04d.%s", i, supportedFormats[format]);
		file = VID_CreateScreenshot(checkname);
		if (file)
		{
			break;
		}
		if (errno != EEXIST)
		{
			Com_Printf("Screenshot: couldn't create %s (%s)\n", checkname, strerror(errno));
			return;
		}
	}

	if (!file)
	{
		Com_Printf("Screenshot: all 10000 filenames in use. Change screenshot_dir.\n");
		return;
	}

	switch (format) // 0=tga, 1=bmp, 2=png, 3=jpg
	{
		case 0:
			success = stbi_write_tga_to_func(VID_WriteImageData, file, width, height, comp, data);
			break;
		case 1:
			success = stbi_write_bmp_to_func(VID_WriteImageData, file, width, height, comp, data);
			break;
		case 2:
			stbi_write_png_compression_level = (quality < 10) ? quality : 7;
			success = stbi_write_png_to_func(VID_WriteImageData, file, width, height, comp, data, 0);
			break;
		case 3:
			success = stbi_write_jpg_to_func(VID_WriteImageData, file, width, height, comp, data, quality);
			break;
	}

	success = success && !ferror(file);
	if (fclose(file) == 0 && success)
	{
		Com_Printf("Wrote %s\n", checkname);
	}
	else
	{
		Sys_Remove(checkname);
		Com_Printf("Screenshot: couldn't write %s\n", checkname);
	}
}

// --------

// Video mode array
// ----------------

typedef struct vidmode_s
{
	const char *description;
	int width, height;
	int mode;
} vidmode_t;

// This must be the same as VID_MenuInit()->resolutions[] in videomenu.c!
vidmode_t vid_modes[] = {
	{"Mode  0:  320x240", 320, 240, 0},
	{"Mode  1:  400x300", 400, 300, 1},
	{"Mode  2:  512x384", 512, 384, 2},
	{"Mode  3:  640x400", 640, 400, 3},
	{"Mode  4:  640x480", 640, 480, 4},
	{"Mode  5:  800x500", 800, 500, 5},
	{"Mode  6:  800x600", 800, 600, 6},
	{"Mode  7:  960x720", 960, 720, 7},
	{"Mode  8: 1024x480", 1024, 480, 8},
	{"Mode  9: 1024x640", 1024, 640, 9},
	{"Mode 10: 1024x768", 1024, 768, 10},
	{"Mode 11: 1152x768", 1152, 768, 11},
	{"Mode 12: 1152x864", 1152, 864, 12},
	{"Mode 13: 1280x800", 1280, 800, 13},
	{"Mode 14: 1280x720", 1280, 720, 14},
	{"Mode 15: 1280x960", 1280, 960, 15},
	{"Mode 16: 1280x1024", 1280, 1024, 16},
	{"Mode 17: 1366x768", 1366, 768, 17},
	{"Mode 18: 1440x900", 1440, 900, 18},
	{"Mode 19: 1600x1200", 1600, 1200, 19},
	{"Mode 20: 1680x1050", 1680, 1050, 20},
	{"Mode 21: 1920x1080", 1920, 1080, 21},
	{"Mode 22: 1920x1200", 1920, 1200, 22},
	{"Mode 23: 2048x1536", 2048, 1536, 23},
	{"Mode 24: 2560x1080", 2560, 1080, 24},
	{"Mode 25: 2560x1440", 2560, 1440, 25},
	{"Mode 26: 2560x1600", 2560, 1600, 26},
	{"Mode 27: 3440x1440", 3440, 1440, 27},
	{"Mode 28: 3840x1600", 3840, 1600, 28},
	{"Mode 29: 3840x2160", 3840, 2160, 29},
	{"Mode 30: 4096x2160", 4096, 2160, 30},
	{"Mode 31: 5120x2880", 5120, 2880, 31},
	{"Mode 32: 1600x900", 1600, 900, 32},
};

#define VID_NUM_MODES ARRLEN(vid_modes)

/*
 * Callback function for the 'vid_listmodes' cmd.
 */
static void
VID_ListModes_f(void)
{
	int i;

	Com_Printf("Supported video modes (r_mode):\n");

	for (i = 0; i < VID_NUM_MODES; ++i)
	{
		Com_Printf("  %s\n", vid_modes[i].description);
	}
	Com_Printf("  Mode -1: r_customwidth x r_customheight\n");
}

/*
 * Returns informations about the given mode.
 */
static qboolean
VID_GetModeInfo(int *width, int *height, int mode)
{
	if ((mode < 0) || (mode >= VID_NUM_MODES))
	{
		return false;
	}

	*width = vid_modes[mode].width;
	*height = vid_modes[mode].height;

	return true;
}

// --------

// Renderer load, restart and shutdown
// -----------------------------------

// Global console variables.
cvar_t *vid_gamma;
cvar_t *vid_fullscreen;
cvar_t *vid_renderer;

// Global video state, used throughout the client.
viddef_t viddef;

// Struct with the pointers exported by the renderer.
refexport_t	re;

// Handle / pointer the the loaded renderer DLL.
void *reflib_handle = NULL;
static void (*draw_ui_opacity)(float opacity);
static void (*draw_stretch_pic_blended)(int x, int y, int w, int h, const char *name);
static void (*draw_rotated_pic)(float x, float y, float size, float angle, const char *name);

// Is a renderer loaded and active?
qboolean ref_active = false;

// Renderer restart type requested.
ref_restart_t restart_state = RESTART_UNDEF;

// Renderer lib extension.
#ifdef __APPLE__
const char* lib_ext = "dylib";
#elif defined(_WIN32)
const char* lib_ext = "dll";
#else
const char* lib_ext = "so";
#endif

/*
 * Returns platform specific path to a renderer lib.
 */
static void
VID_GetRendererLibPath(const char *renderer, char *path, size_t len)
{
	if (!renderer || !renderer[0] ||
		strchr(renderer, '/') || strchr(renderer, '\\') ||
		strchr(renderer, ':') || strstr(renderer, ".."))
	{
		if (len > 0)
		{
			path[0] = '\0';
		}
		return;
	}
#ifdef __ANDROID__
	/* Android resolves native libraries by soname in the APK's namespace. */
	snprintf(path, len, "libref_%s.%s", renderer, lib_ext);
#else
	snprintf(path, len, "%sref_%s.%s", Sys_GetBinaryDir(), renderer, lib_ext);
#endif
}

/*
 * Checks if a renderer DLL is available.
 */
qboolean
VID_HasRenderer(const char *renderer)
{
#ifdef __ANDROID__
	/* The APK bundles a single renderer. It may be loaded straight from
	 * the APK rather than a regular file that stat() can discover. */
	return renderer && !strcmp(renderer, "gles3");
#else
	char reflib_path[MAX_OSPATH] = {0};
	VID_GetRendererLibPath(renderer, reflib_path, sizeof(reflib_path));

	if (Sys_IsFile(reflib_path))
	{
		return true;
	}

	return false;
#endif
}

/*
 * Called by the renderer to request a restart.
 */
static void
VID_RequestRestart(ref_restart_t rs)
{
	restart_state = rs;
}

/*
 * Restarts the renderer.
 */
static void
VID_Restart_f(void)
{
	if (restart_state == RESTART_UNDEF)
	{
		vid_fullscreen->modified = true;
	} else {
		restart_state = RESTART_FULL;
	}
}

/*
 * Shuts the renderer down and unloads it.
 */
static void
VID_ShutdownRenderer(void)
{
	if (ref_active)
	{
		/* Menu previews also cache generated skins without entering a map.
		 * Drop those pointers before destroying the renderer. */
		CL_ClearColorSkins();
#ifdef PP_VR
		/* OpenXR swapchain resources use the renderer's current GL context. */
		VR_Shutdown();
#endif
		/* Shut down the renderer */
		re.Shutdown();
		GLimp_ShutdownGraphics();
		Sys_FreeLibrary(reflib_handle);
		reflib_handle = NULL;
		draw_ui_opacity = NULL;
		draw_stretch_pic_blended = NULL;
		draw_rotated_pic = NULL;
		memset(&re, 0, sizeof(re));

		CL_ClearTEntModels();
	}

	// Declare the refresher as inactive
	ref_active = false;
}

/*
 * Loads and initializes a renderer.
 */
static qboolean
VID_LoadRenderer(void)
{
	refimport_t	ri;
	GetRefAPI_t	GetRefAPI;

	char reflib_name[64] = {0};
	char reflib_path[MAX_OSPATH] = {0};

	// If the refresher is already active we need
	// to shut it down before loading a new one
	VID_ShutdownRenderer();

	// Log what we're doing.
	Com_Printf("----- refresher initialization -----\n");

	snprintf(reflib_name, sizeof(reflib_name), "ref_%s.%s", vid_renderer->string, lib_ext);
	VID_GetRendererLibPath(vid_renderer->string, reflib_path, sizeof(reflib_path));
	Com_Printf("Loading library: %s\n", reflib_name);

	// Check if the renderer libs exists.
	if (!VID_HasRenderer(vid_renderer->string))
	{
        Com_Printf("Library %s cannot be found!\n", reflib_name);

		return false;
	}

	// Mkay, let's load the requested renderer.
	GetRefAPI = (GetRefAPI_t)Sys_LoadLibrary(reflib_path, "GetRefAPI", &reflib_handle);

	// Okay, we couldn't load it. It's up to the
	// caller to recover from this.
	if (GetRefAPI == NULL)
	{
		Com_Printf("Loading %s as renderer lib failed!\n", reflib_name);

		return false;
	}

	// Fill in the struct exported to the renderer.
	// FIXME: Do we really need all these?
	ri.Cmd_AddCommand = Cmd_AddCommand;
	ri.Cmd_Argc = Cmd_Argc;
	ri.Cmd_Argv = Cmd_Argv;
	ri.Cmd_ExecuteText = Cbuf_ExecuteText;
	ri.Cmd_RemoveCommand = Cmd_RemoveCommand;
	ri.Com_VPrintf = Com_VPrintf;
	ri.Cvar_Get = Cvar_Get;
	ri.Cvar_Set = Cvar_Set;
	ri.Cvar_SetValue = Cvar_SetValue;
	ri.FS_FreeFile = FS_FreeFile;
	ri.FS_Gamedir = FS_Gamedir;
	ri.FS_LoadFile = FS_LoadFile;
	ri.GLimp_InitGraphics = GLimp_InitGraphics;
	ri.GLimp_GetDesktopMode = GLimp_GetDesktopMode;
	ri.Sys_Error = Com_Error;
	ri.Vid_GetModeInfo = VID_GetModeInfo;
	ri.Vid_MenuInit = VID_MenuInit;
	ri.Vid_WriteScreenshot = VID_WriteScreenshot;
	ri.Vid_RequestRestart = VID_RequestRestart;

	// Exchange our export struct with the renderers import struct.
	re = GetRefAPI(ri);

	// Declare the refresher as active.
	ref_active = true;

	// Let's check if we've got a compatible renderer.
	if (re.api_version != API_VERSION)
	{
		Com_Printf("%s has incompatible api_version %d!\n", reflib_name, re.api_version);

		VID_ShutdownRenderer();

		return false;
	}
	else if (re.framework_version != GLimp_GetFrameworkVersion())
	{
		Com_Printf("%s has incompatible sdl_version %d!\n", reflib_name, re.framework_version);

		VID_ShutdownRenderer();

		return false;
	}

	// Everything seems okay, initialize it.
	if (!re.Init())
	{
		VID_ShutdownRenderer();

		Com_Printf("ERROR: Loading %s as rendering backend failed.\n", reflib_name);
		Com_Printf("------------------------------------\n\n");

		return false;
	}

	/* Older renderer modules can still draw the UI without its animated fade. */
	draw_ui_opacity = (void (*)(float))Sys_GetProcAddress(reflib_handle, "R_SetUIOpacity");
	draw_stretch_pic_blended = (void (*)(int, int, int, int, const char *))
		Sys_GetProcAddress(reflib_handle, "R_DrawStretchPicBlended");
	draw_rotated_pic = (void (*)(float, float, float, float, const char *))
		Sys_GetProcAddress(reflib_handle, "R_DrawRotatedPic");

	/* Ensure that all key states are cleared */
	Key_MarkAllUp();

	Com_Printf("Successfully loaded %s as rendering backend.\n", reflib_name);
	Com_Printf("------------------------------------\n\n");

	return true;
}

/*
 * Checks if a renderer changes was requested and executes it.
 * Inclusive fallback through all renderers. :)
 */
void
VID_CheckChanges(void)
{
	// Hack around renderers that still abuse vid_fullscreen
	// to communicate restart requests to the client.
	ref_restart_t rs;

	if (restart_state == RESTART_UNDEF)
	{
		if (vid_fullscreen->modified)
		{
			rs = RESTART_FULL;
			vid_fullscreen->modified = false;
		} else {
			rs = RESTART_NO;
		}
	} else {
		rs = restart_state;
		restart_state = RESTART_NO;
	}

	if (rs == RESTART_FULL)
	{
		// Stop sound, because the clients blocks while
		// we're reloading the renderer. The sound system
		// would screw up it's internal timings.
		S_StopAllSounds();

		// Reset the client side of the renderer state.
		cl.refresh_prepped = false;
		cl.cinematicpalette_active = false;

		// More or less blocks the client.
		cls.disable_screen = true;

		// Mkay, let's try our luck.
		while (!VID_LoadRenderer())
		{
#ifdef PP_VR
			Com_Error(ERR_FATAL, "Could not initialize the VR renderer.\n");
#else
			// We try: custom -> gl3 -> gles3 -> gl1 -> gles1 -> soft.
			if ((strcmp(vid_renderer->string, "gl3") != 0) &&
				(strcmp(vid_renderer->string, "gles3") != 0) &&
				(strcmp(vid_renderer->string, "gl1") != 0) &&
				(strcmp(vid_renderer->string, "gles1") != 0) &&
				(strcmp(vid_renderer->string, "soft") != 0))
			{
				Com_Printf("Retrying with gl3...\n");
				Cvar_Set("vid_renderer", "gl3");
			}
			else if (strcmp(vid_renderer->string, "gl3") == 0)
			{
				Com_Printf("Retrying with gles3...\n");
				Cvar_Set("vid_renderer", "gles3");
			}
			else if (strcmp(vid_renderer->string, "gles3") == 0)
			{
				Com_Printf("Retrying with gl1...\n");
				Cvar_Set("vid_renderer", "gl1");
			}
			else if (strcmp(vid_renderer->string, "gl1") == 0)
			{
				Com_Printf("Retrying with gles1...\n");
				Cvar_Set("vid_renderer", "gles1");
			}
			else if (strcmp(vid_renderer->string, "gles1") == 0)
			{
				Com_Printf("Retrying with soft...\n");
				Cvar_Set("vid_renderer", "soft");
			}
			else if (strcmp(vid_renderer->string, "soft") == 0)
			{
				// Sorry, no usable renderer found.
				Com_Error(ERR_FATAL, "No usable renderer found!\n");
			}
#endif
		}

		// Unblock the client.
		cls.disable_screen = false;
	}

	if (rs == RESTART_PARTIAL)
	{
		cl.refresh_prepped = false;
	}
}

/*
 * Initializes the video stuff.
 */
void
VID_Init(void)
{
	// Console variables
	vid_gamma = Cvar_Get("vid_gamma", "1.0", CVAR_ARCHIVE);
	screenshot_dir = Cvar_Get("screenshot_dir", "scrnshot", CVAR_ARCHIVE);
#ifdef PP_VR
	/* The SDL surface hosts the GL context. OpenXR sets the eye size and
	 * pacing independently of any desktop video settings copied over. */
	vid_fullscreen = Cvar_FullSet("vid_fullscreen", "0", CVAR_NOSET);
	vid_renderer = Cvar_FullSet("vid_renderer", "gles3", CVAR_NOSET);
	Cvar_FullSet("r_mode", "4", CVAR_NOSET);
	Cvar_FullSet("vid_highdpiaware", "0", CVAR_NOSET);
	Cvar_FullSet("r_msaa_samples", "0", CVAR_NOSET);
	Cvar_FullSet("gl1_stereo", "0", CVAR_NOSET);
#else
	vid_fullscreen = Cvar_Get("vid_fullscreen", "0", CVAR_ARCHIVE);
	vid_renderer = Cvar_Get("vid_renderer", "gl3", CVAR_ARCHIVE);
#endif

	// Commands
	Cmd_AddCommand("vid_restart", VID_Restart_f);
	Cmd_AddCommand("vid_listmodes", VID_ListModes_f);
	Cmd_AddCommand("r_listmodes", VID_ListModes_f); // more consistent with r_mode

	// Initializes the video backend. This is NOT the renderer
	// itself, just the client side support stuff!
	if (!GLimp_Init())
	{
		Com_Error(ERR_FATAL, "Couldn't initialize the graphics subsystem!\n");
	}

	// Load the renderer and get things going.
	VID_CheckChanges();
}

/*
 * Shuts the video stuff down.
 */
void
VID_Shutdown(void)
{
	VID_ShutdownRenderer();
	GLimp_Shutdown();
}

// ----

// Wrappers for the functions provided by the renderer libs.
// =========================================================

void
R_BeginRegistration(const char *map)
{
	if (ref_active)
	{
		re.BeginRegistration(map);
	}
}

struct model_s*
R_RegisterModel(const char *name)
{
	if (ref_active)
	{
		return re.RegisterModel(name);
	}

	return NULL;
}

struct image_s*
R_RegisterSkin(const char *name)
{
	if (ref_active)
	{
		return re.RegisterSkin(name);
	}

	return NULL;
}

void
R_SetSky(const char *name, float rotate, vec3_t axis)
{
	if (ref_active)
	{
		re.SetSky(name, rotate, axis);
	}
}

void
R_EndRegistration(void)
{
	if (ref_active)
	{
		re.EndRegistration();
	}
}

void
R_RenderFrame(refdef_t *fd)
{
	if (ref_active)
	{
		if (cl.refresh_prepped && !(fd->rdflags & RDF_NOWORLDMODEL))
		{
			CL_UpdateSkyForView(fd->vieworg);
		}
		re.RenderFrame(fd);
	}
}

struct image_s*
Draw_FindPic(const char *name)
{
	if (ref_active)
	{
		return re.DrawFindPic(name);
	}

	return NULL;
}


void
Draw_GetPicSize(int *w, int *h, const char *name)
{
	if (ref_active)
	{
		re.DrawGetPicSize(w, h, name);
	}
}

void
Draw_StretchPic(int x, int y, int w, int h, const char *name)
{
	if (ref_active)
	{
		re.DrawStretchPic(x, y, w, h, name);
	}
}

void
Draw_StretchPicBlended(int x, int y, int w, int h, const char *name)
{
	if (ref_active && draw_stretch_pic_blended)
	{
		draw_stretch_pic_blended(x, y, w, h, name);
	}
	else
	{
		Draw_StretchPic(x, y, w, h, name);
	}
}

void
Draw_RotatedPic(float x, float y, float size, float angle, const char *name)
{
	if (ref_active && draw_rotated_pic)
	{
		draw_rotated_pic(x, y, size, angle, name);
	}
	else
	{
		Draw_StretchPicBlended((int)(x - size / 2), (int)(y - size / 2),
			(int)size, (int)size, name);
	}
}

void
Draw_PicScaled(int x, int y, const char *pic, float factor)
{
	if (ref_active)
	{
		re.DrawPicScaled(x, y, pic, factor);
	}
}

void
Draw_CharScaled(int x, int y, int num, float scale)
{
	if (ref_active)
	{
		re.DrawCharScaled(x, y, num, scale);
	}
}

void
Draw_TileClear(int x, int y, int w, int h, const char *name)
{
	if (ref_active)
	{
		re.DrawTileClear(x, y, w, h, name);
	}
}

void
Draw_Fill(int x, int y, int w, int h, int c)
{
	if (ref_active)
	{
		re.DrawFill(x, y, w, h, c);
	}
}

void
Draw_FadeScreen(void)
{
	if (ref_active)
	{
		re.DrawFadeScreen();
	}
}

void
Draw_SetUIOpacity(float opacity)
{
	if (ref_active && draw_ui_opacity)
	{
		draw_ui_opacity(Q_clamp(opacity, 0.0f, 1.0f));
	}
}

void
Draw_StretchRaw(int x, int y, int w, int h, int cols, int rows, const byte *data, int bits)
{
	if (ref_active)
	{
		re.DrawStretchRaw(x, y, w, h, cols, rows, data, bits);
	}
}

void
R_SetPalette(const unsigned char *palette)
{
	if (ref_active)
	{
		re.SetPalette(palette);
	}
}

void
R_BeginFrame(float camera_separation)
{
	if (ref_active)
	{
		re.BeginFrame(camera_separation);
	}
}

qboolean
R_EndWorldRenderpass(void)
{
	if(ref_active)
	{
		return re.EndWorldRenderpass();
	}
	return false;
}

void
R_EndFrame(void)
{
	if(ref_active)
	{
		re.EndFrame();
	}
}

qboolean
R_IsVSyncActive(void)
{
	if (ref_active)
	{
		return re.IsVSyncActive();
	}

	return false;
}
