/* Exercise software 2D pic clipping across negative, partial, scaled, and offscreen bounds. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/client/refresh/soft/sw_draw.c"

pixel_t *vid_buffer;
int vid_buffer_width = 64;
int vid_buffer_height = 48;
refimport_t ri;

static int bad_coord_prints;
static byte test_pixels[16 * 16];

void VID_DamageBuffer(int u, int v)
{
	assert(u >= 0 && u <= vid_buffer_width);
	assert(v >= 0 && v <= vid_buffer_height);
}

byte *Get_BestImageSize(const image_t *image, int *req_width, int *req_height)
{
	*req_width = image->width;
	*req_height = image->height;
	return image->pixels[0];
}

struct image_s *R_FindPic(const char *name, findimage_t find_image)
{
	(void)name;
	(void)find_image;
	return NULL;
}

image_t *R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;
	return NULL;
}

void Com_Printf(const char *fmt, ...)
{
	char msg[256];
	va_list args;

	va_start(args, fmt);
	vsnprintf(msg, sizeof(msg), fmt, args);
	va_end(args);
	if (strstr(msg, "bad coordinates"))
	{
		bad_coord_prints++;
	}
}

void Com_VPrintf(int print_level, const char *fmt, va_list argptr)
{
	(void)print_level;
	(void)fmt;
	(void)argptr;
}

void Sys_Error(const char *error, ...)
{
	(void)error;
	abort();
}

static void check_shop_text(void)
{
	static byte atlas[128 * 128];
	image_t font = {0};
	font.width = font.asset_width = font.height = font.asset_height = 128;
	font.pixels[0] = atlas;
	draw_chars = &font;
	ui_opacity = 16;
	/* Label the corners of a single accented glyph. At 1.75x the shop
	 * needs all 14 columns and must never read the glyph on the next row. */
	for (int y = 0; y < 8; ++y)
	for (int x = 0; x < 8; ++x)
		atlas[(96 + y) * 128 + 8 + x] = 1 + y * 8 + x;
	memset(vid_buffer, 0, vid_buffer_width * vid_buffer_height);
	RE_Draw_CharScaled(0, 0, 0xc1, 1.75f);
	for (int y = 0; y < 14; ++y)
	for (int x = 0; x < 14; ++x)
		assert(vid_buffer[y * vid_buffer_width + x] == 1 + (y * 8 / 14) * 8 + x * 8 / 14);
	RE_Draw_CharScaled(-2, -2, 0xc1, .75f);
	assert(vid_buffer[0] == 19);
	RE_Draw_CharScaled(63, 47, 0xc1, 1.5f);
	assert(vid_buffer[47 * vid_buffer_width + 63] == 1);
	draw_chars = NULL;
}

static void check_faded_scaling(image_t *pic)
{
	static const int widths[] = {1, 5, 9, 16, 18, 30, 47, 64, 119};
	for (size_t i = 0; i < sizeof(test_pixels); ++i)
		test_pixels[i] = (i % 11) ? (byte)i : TRANSPARENT_COLOR;

	for (int transparent = 0; transparent <= 1; ++transparent)
	for (int opacity = 0; opacity < 16; ++opacity)
	for (int x = -17; x <= 31; x += 12)
	for (size_t i = 0; i < sizeof(widths) / sizeof(widths[0]); ++i)
	{
		int w = widths[i], h = 51, y = -7;
		pic->transparent = transparent;
		ui_opacity = opacity;
		memset(vid_buffer, 23, vid_buffer_width * vid_buffer_height);
		RE_Draw_StretchPicImplementation(x, y, w, h, pic);
		for (int v = 0; v < vid_buffer_height; ++v)
		for (int u = 0; u < vid_buffer_width; ++u)
		{
			byte expected = 23;
			if (u >= x && u < x+w && v < y+h && Draw_UIPixelVisible(u, v))
			{
				int sx = (u - x) * pic->width / w, sy = (v - y) * pic->height / h;
				byte sample = test_pixels[sy * pic->width + sx];
				if (!transparent || sample != TRANSPARENT_COLOR)
					expected = sample;
			}
			assert(vid_buffer[v * vid_buffer_width + u] == expected);
		}
	}
}

int main(void)
{
	image_t pic = {0};

	vid_buffer = malloc((size_t)(vid_buffer_width * vid_buffer_height));
	assert(vid_buffer != NULL);
	check_shop_text();
	memset(test_pixels, 42, sizeof(test_pixels));
	test_pixels[0] = TRANSPARENT_COLOR;
	pic.width = pic.asset_width = 16;
	pic.height = pic.asset_height = 16;
	pic.pixels[0] = test_pixels;

	for (int transparent = 0; transparent <= 1; transparent++)
	{
		pic.transparent = transparent;
		for (int opacity = 8; opacity <= 16; opacity += 8)
		{
			ui_opacity = opacity;
			memset(vid_buffer, 0, (size_t)(vid_buffer_width * vid_buffer_height));

			/* Top-left negative overflow, 1:1 and scaled */
			RE_Draw_StretchPicImplementation(-8, -8, 16, 16, &pic);
			RE_Draw_StretchPicImplementation(-10, -6, 32, 24, &pic);

			/* Bottom-right overflow, 1:1 and scaled */
			RE_Draw_StretchPicImplementation(56, 40, 16, 16, &pic);
			RE_Draw_StretchPicImplementation(48, 32, 32, 32, &pic);

			/* Completely off-screen and degenerate sizes */
			RE_Draw_StretchPicImplementation(-32, 0, 16, 16, &pic);
			RE_Draw_StretchPicImplementation(64, 48, 16, 16, &pic);
			RE_Draw_StretchPicImplementation(0, 0, 0, 16, &pic);
			RE_Draw_StretchPicImplementation(0, 0, 16, -4, &pic);
			RE_Draw_StretchPicImplementation(0, 0, 16, 16, NULL);
		}
	}

	/* Verify bottom-right 1:1 clipped draw actually wrote inside visible pixels. */
	memset(vid_buffer, 0, (size_t)(vid_buffer_width * vid_buffer_height));
	pic.transparent = false;
	ui_opacity = 16;
	RE_Draw_StretchPicImplementation(56, 40, 16, 16, &pic);
	assert(vid_buffer[47 * vid_buffer_width + 63] == 42);
	check_faded_scaling(&pic);
	assert(bad_coord_prints == 0);

	free(vid_buffer);
	puts("ref_soft 2D clipping passed");
	return 0;
}
