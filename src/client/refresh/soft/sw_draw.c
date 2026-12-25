/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

// draw.c

#include "header/local.h"


static image_t	*draw_chars;	// 8*8 graphic characters

//=============================================================================

/*
================
RE_Draw_FindPic
================
*/
image_t *
RE_Draw_FindPic (const char *name)
{
	return R_FindPic(name, (findimage_t)R_FindImage);
}



/*
===============
Draw_InitLocal
===============
*/
void
Draw_InitLocal (void)
{
	draw_chars = R_FindPic ("conchars", (findimage_t)R_FindImage);
	if (!draw_chars)
	{
		Com_Error(ERR_FATAL, "%s: Couldn't load pics/conchars.pcx", __func__);
	}
}

/*
================
Draw_Char

Draws one 8*8 graphics character
It can be clipped to the top of the screen to allow the console to be
smoothly scrolled off.
================
*/
static int ui_opacity = 16;

Q2_DLL_EXPORTED void
R_SetUIOpacity(float opacity)
{
	ui_opacity = (int)(opacity * 16 + 0.5f);
}

static qboolean
Draw_UIPixelVisible(int x, int y)
{
	static const byte bayer[4][4] = {
		{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
	};

	return ui_opacity > bayer[y & 3][x & 3];
}

Q2_DLL_EXPORTED void
R_DrawRotatedPic(float x, float y, float size, float angle, const char *name)
{
	const image_t *image = RE_Draw_FindPic(name);
	int width, height, left, right, top, bottom;
	float cosine, sine, extent;
	const byte *pixels;

	if (!image || size <= 0.0f || !ui_opacity)
	{
		return;
	}

	cosine = cosf(angle);
	sine = sinf(angle);
	extent = (fabsf(cosine) + fabsf(sine)) * size * 0.5f;
	left = Q_max(0, (int)floorf(x - extent));
	right = Q_min(vid_buffer_width, (int)ceilf(x + extent));
	top = Q_max(0, (int)floorf(y - extent));
	bottom = Q_min(vid_buffer_height, (int)ceilf(y + extent));
	if (left >= right || top >= bottom)
	{
		return;
	}

	width = height = Q_max(1, (int)size);
	pixels = Get_BestImageSize(image, &width, &height);
	cosine /= size;
	sine /= size;
	VID_DamageBuffer(left, top);
	VID_DamageBuffer(right, bottom);

	for (int row = top; row < bottom; row++)
	{
		float dy = row + 0.5f - y;
		pixel_t *dest = vid_buffer + row * vid_buffer_width;

		for (int col = left; col < right; col++)
		{
			float dx = col + 0.5f - x;
			float u = 0.5f + dx * cosine + dy * sine;
			float v = 0.5f - dx * sine + dy * cosine;

			if (u >= 0.0f && u < 1.0f && v >= 0.0f && v < 1.0f &&
				Draw_UIPixelVisible(col, row))
			{
				byte pixel = pixels[(int)(v * height) * width + (int)(u * width)];

				if (!image->transparent || pixel != TRANSPARENT_COLOR)
				{
					dest[col] = pixel;
				}
			}
		}
	}
}

void
RE_Draw_CharScaled(int x, int y, int c, float scale)
{
	/* The shop and other HUDs use fractional scales. Sample exactly one
	 * cell of the 16x16 font atlas at the same output size on both axes. */
	int side = (int)(8 * scale);
	if (side < 1 || (c & 127) == 32 || x >= vid_buffer_width || y >= vid_buffer_height ||
		x <= -side || y <= -side)
		return;

	int left = Q_max(0, x), right = Q_min(vid_buffer_width, x + side);
	int top = Q_max(0, y), bottom = Q_min(vid_buffer_height, y + side);
	int width = 16 * side, height = width;
	const byte *pixels = Get_BestImageSize(draw_chars, &width, &height);
	int cell_w = width / 16, cell_h = height / 16;
	pixels += ((c & 255) >> 4) * cell_h * width + (c & 15) * cell_w;

	VID_DamageBuffer(left, top);
	VID_DamageBuffer(right, bottom);
	for (int v = top; v < bottom; ++v)
	{
		const byte *source = pixels + ((v - y) * cell_h / side) * width;
		pixel_t *dest = vid_buffer + v * vid_buffer_width;
		for (int u = left; u < right; ++u)
		{
			byte pixel = source[(u - x) * cell_w / side];
			if (pixel != TRANSPARENT_COLOR && (ui_opacity == 16 || Draw_UIPixelVisible(u, v)))
				dest[u] = pixel;
		}
	}
}

/*
=============
RE_Draw_GetPicSize
=============
*/
void
RE_Draw_GetPicSize (int *w, int *h, const char *name)
{
	image_t *image;

	image = R_FindPic (name, (findimage_t)R_FindImage);
	if (!image)
	{
		*w = *h = -1;
		return;
	}
	*w = image->asset_width;
	*h = image->asset_height;
}

/*
=============
RE_Draw_StretchPicImplementation
=============
*/
static void
RE_Draw_StretchPicImplementation (int x, int y, int w, int h, const image_t *pic)
{
	pixel_t	*dest;
	byte	*source;
	int		height, width;
	int		skip_y = 0, skip_x = 0;
	int		pic_height, pic_width;
	byte	*pic_pixels;

	if (!pic || w <= 0 || h <= 0)
	{
		return;
	}

	if (x >= vid_buffer_width || y >= vid_buffer_height ||
		x + w <= 0 || y + h <= 0)
	{
		return;
	}

	width = w;
	if (x < 0)
	{
		skip_x = -x;
		width += x;
		x = 0;
	}
	if (x + width > vid_buffer_width)
	{
		width = vid_buffer_width - x;
	}

	height = h;
	if (y < 0)
	{
		skip_y = -y;
		height += y;
		y = 0;
	}
	if (y + height > vid_buffer_height)
	{
		height = vid_buffer_height - y;
	}

	if (width <= 0 || height <= 0)
	{
		return;
	}

	VID_DamageBuffer(x, y);
	VID_DamageBuffer(x + width, y + height);

	dest = vid_buffer + y * vid_buffer_width + x;

	pic_height = h;
	pic_width = w;
	pic_pixels = Get_BestImageSize(pic, &pic_width, &pic_height);

	if (ui_opacity < 16)
	{
		/* Step by the exact ratio so faded images keep their original
		 * nearest-neighbour samples, even on clipped, noninteger scales. */
		const unsigned step = pic_width / w, remainder = pic_width % w;
		const uint64_t first = (uint64_t)skip_x * pic_width;
		const unsigned start = first / w, fraction = first % w;

		for (int v = 0; v < height; v++, dest += vid_buffer_width)
		{
			unsigned sx = start, error = fraction;
			source = pic_pixels + (uint64_t)(skip_y + v) * pic_height / h * pic_width;
			for (int u = 0; u < width; u++)
			{
				if (Draw_UIPixelVisible(x + u, y + v))
				{
					byte pixel = source[sx];
					if (!pic->transparent || pixel != TRANSPARENT_COLOR)
						dest[u] = pixel;
				}
				sx += step;
				error += remainder;
				if (error >= (unsigned)w)
				{
					error -= w;
					++sx;
				}
			}
		}
	}
	else if (!pic->transparent)
	{
		if (w == pic_width)
		{
			int v;

			for (v=0 ; v<height ; v++, dest += vid_buffer_width)
			{
				int sv = (skip_y + v) * pic_height / h;
				memcpy (dest, pic_pixels + sv*pic_width + skip_x, width);
			}
		}
		else
		{
			int v;

			// size of screen tile to pic pixel
			int picupscale = h / pic_height;

			for (v=0 ; v<height ; v++, dest += vid_buffer_width)
			{
				unsigned int f, fstep;
				int u;
				int sv = (skip_y + v) * pic_height/h;
				source = pic_pixels + sv*pic_width;
				fstep = (unsigned int)((pic_width << SHIFT16XYZ) / w);
				f = (unsigned int)skip_x * fstep;
				for (u=0 ; u<width ; u++)
				{
					dest[u] = source[f>>16];
					f += fstep;
				}
				if (picupscale > 1)
				{
					int i;
					int pu = Q_min(height-v, picupscale);
					pixel_t	*dest_orig = dest;

					// copy first line to fill whole sector
					for (i=1; i < pu; i++)
					{
						// go to next line
						dest += vid_buffer_width;
						memcpy (dest, dest_orig, width);
					}
					// skip updated lines
					v += (picupscale - 1);
				}
			}
		}
	}
	else
	{
		if (h == pic_height && w == pic_width)
		{
			int v;

			source = pic_pixels + skip_y * pic_width + skip_x;
			for (v = 0; v < height; v++)
			{
				int u;

				for (u = 0; u < width; u++)
				{
					if (source[u] != TRANSPARENT_COLOR)
						dest[u] = source[u];
				}
				dest += vid_buffer_width;
				source += pic_width;
			}
		}
		else
		{
			int v;

			for (v=0 ; v<height ; v++, dest += vid_buffer_width)
			{
				unsigned int f, fstep;
				int u;
				int sv = (skip_y + v) * pic_height/h;
				source = pic_pixels + sv*pic_width;
				fstep = (unsigned int)((pic_width << SHIFT16XYZ) / w);
				f = (unsigned int)skip_x * fstep;
				for (u=0 ; u<width ; u++)
				{
					if (source[f>>16] != TRANSPARENT_COLOR)
					{
						dest[u] = source[f>>16];
					}
					f += fstep;
				}
			}
		}
	}
}

/*
=============
RE_Draw_StretchPic
=============
*/
void
RE_Draw_StretchPic (int x, int y, int w, int h, const char *name)
{
	image_t	*pic;

	pic = R_FindPic (name, (findimage_t)R_FindImage);
	if (!pic)
	{
		Com_Printf("Can't find pic: %s\n", name);
		return;
	}
	RE_Draw_StretchPicImplementation (x, y, w, h, pic);
}

/*
=============
RE_Draw_StretchRaw
=============
*/
void
RE_Draw_StretchRaw(int x, int y, int w, int h, int cols, int rows, const byte *data, int bits)
{
	byte *image_scaled;
	image_t pic = {0};

	// we have only one image size
	pic.mip_levels = 1;

	if (bits == 32)
	{
		image_scaled = malloc(cols * rows);
		R_Convert32To8bit(data, image_scaled, cols * rows, false);
	}
	else if (r_retexturing->value)
	{
		if (cols < (w / 3) || rows < (h / 3))
		{
			image_scaled = malloc(cols * rows * 9);

			scale3x(data, image_scaled, cols, rows);

			cols = cols * 3;
			rows = rows * 3;
		}
		else
		{
			image_scaled = malloc(cols * rows * 4);

			scale2x(data, image_scaled, cols, rows);

			cols = cols * 2;
			rows = rows * 2;
		}
	}
	else
	{
		image_scaled = (byte *)data;
	}

	pic.pixels[0] = image_scaled;
	pic.width = cols;
	pic.height = rows;
	pic.asset_width = cols;
	pic.asset_height = rows;

	RE_Draw_StretchPicImplementation (x, y, w, h, &pic);

	if (image_scaled != data)
	{
		free(image_scaled);
	}
}

/*
=============
Draw_Pic
=============
*/
void
RE_Draw_PicScaled(int x, int y, const char *name, float scale)
{
	const image_t *pic;

	pic = R_FindPic (name, (findimage_t)R_FindImage);
	if (!pic)
	{
		Com_Printf("Can't find pic: %s\n", name);
		return;
	}

	RE_Draw_StretchPicImplementation (
		x, y,
		scale * pic->asset_width, scale * pic->asset_height,
		pic);
}

/*
=============
RE_Draw_TileClear

This repeats a 64*64 tile graphic to fill the screen around a sized down
refresh window.
=============
*/
void
RE_Draw_TileClear (int x, int y, int w, int h, const char *name)
{
	int			i, j;
	byte		*psrc;
	pixel_t		*pdest;
	image_t		*pic;
	int			x2;

	if (x < 0)
	{
		w += x;
		x = 0;
	}
	if (y < 0)
	{
		h += y;
		y = 0;
	}
	if (x + w > vid_buffer_width)
		w = vid_buffer_width - x;
	if (y + h > vid_buffer_height)
		h = vid_buffer_height - y;
	if (w <= 0 || h <= 0)
		return;

	VID_DamageBuffer(x, y);
	VID_DamageBuffer(x + w, y + h);

	pic = R_FindPic (name, (findimage_t)R_FindImage);
	if (!pic)
	{
		Com_Printf("Can't find pic: %s\n", name);
		return;
	}
	x2 = x + w;
	pdest = vid_buffer + y * vid_buffer_width;
	for (i=0 ; i<h ; i++, pdest += vid_buffer_width)
	{
		psrc = pic->pixels[0] + pic->width * ((i+y) % pic->height);
		for (j=x ; j<x2 ; j++)
			pdest[j] = psrc[j % pic->width];
	}
}


/*
=============
RE_Draw_Fill

Fills a box of pixels with a single color
=============
*/
void
RE_Draw_Fill (int x, int y, int w, int h, int c)
{
	pixel_t	*dest;
	int	v;

	if (x+w > vid_buffer_width)
		w = vid_buffer_width - x;
	if (y+h > vid_buffer_height)
		h = vid_buffer_height - y;

	if (x < 0)
	{
		w += x;
		x = 0;
	}
	if (y < 0)
	{
		h += y;
		y = 0;
	}

	if (w < 0 || h < 0)
		return;

	VID_DamageBuffer(x, y);
	VID_DamageBuffer(x + w, y + h);

	dest = vid_buffer + y * vid_buffer_width + x;
	for (v=0 ; v<h ; v++, dest += vid_buffer_width)
	{
		if (ui_opacity == 16)
		{
			memset(dest, c, w);
		}
		else
		{
			for (int u = 0; u < w; u++)
			{
				if (Draw_UIPixelVisible(x + u, y + v))
				{
					dest[u] = c;
				}
			}
		}
	}
}
//=============================================================================

/*
================
RE_Draw_FadeScreen

================
*/
void
RE_Draw_FadeScreen (void)
{
	int x,y;

	VID_DamageBuffer(0, 0);
	VID_DamageBuffer(vid_buffer_width, vid_buffer_height);

	for (y=0 ; y<vid_buffer_height ; y++)
	{
		int t;
		pixel_t *pbuf;

		pbuf = vid_buffer + vid_buffer_width * y;
		t = (y & 1) << 1;

		for (x=0 ; x<vid_buffer_width ; x++)
		{
			if ((x & 3) != t)
				pbuf[x] = 0;
		}
	}
}
