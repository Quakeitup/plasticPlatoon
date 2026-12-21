#ifndef PP_COLOR_PIC_CACHE_H
#define PP_COLOR_PIC_CACHE_H

#include <stdint.h>
#include <string.h>

/* Full-size ADS pictures are large. Four local players need four concurrent
 * variants; eight keeps those plus recent switches without unbounded growth.
 * Only picture names are retained by the client, so evicted images reload on
 * their next draw. Model/weapon skin pointers are never part of this cache. */
#define PP_COLOR_PIC_LIMIT 8
/* The complete wall and three independent Armory pages can be on screen
 * together. Give their thumbnails a separate budget from large portraits
 * and reveal cards so scrolling cannot displace the visible grid. */
#define PP_BAG_TILE_LIMIT 256
#define PP_BAG_PREVIEW_LIMIT 32
#define PP_PIC_SLOTS (PP_COLOR_PIC_LIMIT + PP_BAG_TILE_LIMIT + PP_BAG_PREVIEW_LIMIT)
typedef struct
{
	void *images[PP_PIC_SLOTS];
	uint64_t used[PP_PIC_SLOTS], clock;
} pp_color_pic_cache_t;

static inline int
PP_IsColorADSPicture(const char *name)
{
	return name && !strncmp(name, "pics/colors/ads_", 16);
}

static inline int
PP_IsCachedPicture(const char *name)
{
	return PP_IsColorADSPicture(name) || (name && !strncmp(name, "pics/bags/", 10));
}

static inline void
PP_TouchColorPicture(pp_color_pic_cache_t *cache, void *image,
	const char *name, void (*release)(void *))
{
	if (!image || !PP_IsCachedPicture(name)) return;
	int first = 0, end = PP_COLOR_PIC_LIMIT;
	if (!PP_IsColorADSPicture(name))
	{
		const char *file = name + 10;
		if (!strncmp(file, "tile", 4) || !strncmp(file, "armory/t", 8))
		{
			first = PP_COLOR_PIC_LIMIT;
			end = first + PP_BAG_TILE_LIMIT;
		}
		else
		{
			first = PP_COLOR_PIC_LIMIT + PP_BAG_TILE_LIMIT;
			end = PP_PIC_SLOTS;
		}
	}
	int oldest = first;
	for (int i = first; i < end; i++)
	{
		if (cache->images[i] == image)
		{
			cache->used[i] = ++cache->clock;
			return;
		}
		if (cache->used[i] < cache->used[oldest]) oldest = i;
	}
	if (cache->images[oldest]) release(cache->images[oldest]);
	cache->images[oldest] = image;
	cache->used[oldest] = ++cache->clock;
}

#endif
