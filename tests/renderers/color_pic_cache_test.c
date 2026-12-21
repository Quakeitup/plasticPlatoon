#include "../../src/client/refresh/color_pic_cache.h"
#include <assert.h>
#include <stdio.h>

static int released[1500], frees;

static void release(void *ptr)
{
	int index = (int)((int *)ptr - released);
	assert(index >= 0 && index < 1500 && !released[index]);
	released[index] = 1;
	++frees;
}

int main(void)
{
	pp_color_pic_cache_t cache = {0};
	int i, player, live;
	assert(PP_IsColorADSPicture("pics/colors/ads_machinegun_blue.png"));
	assert(!PP_IsColorADSPicture("pics/ads_machinegun.png"));
	assert(!PP_IsColorADSPicture("models/weapons/v_machn/colors/tris_blue.png"));
	/* Four simultaneous players stay resident as many other variants cycle. */
	for (i = 0; i < 100; i++)
	{
		for (player = 0; player < 4; player++)
			PP_TouchColorPicture(&cache, &released[player], "pics/colors/ads_active.png", release);
		PP_TouchColorPicture(&cache, &released[i + 4], "pics/colors/ads_other.png", release);
		for (player = 0; player < 4; player++) assert(!released[player]);
		live = 0;
		for (player = 0; player < 128; player++)
			if (player <= i + 4 && !released[player]) live++;
		assert(live <= PP_COLOR_PIC_LIMIT);
	}
	assert(frees == 104 - PP_COLOR_PIC_LIMIT);
	i = frees;
	PP_TouchColorPicture(&cache, &released[120], "pics/unrelated.png", release);
	PP_TouchColorPicture(&cache, NULL, "pics/colors/ads_missing.png", release);
	assert(frees == i && !released[120]);
	/* Keep a whole wall and three Armory pages hot while touching a
	 * thousand other rewards. No gameplay texture pointers enter the LRU. */
	assert(!PP_IsCachedPicture("models/objects/soldier_style/skin.png"));
	for (int j = 0; j < 232; ++j)
		PP_TouchColorPicture(&cache, &released[128 + j],
			j < 112 ? "pics/bags/tile0_1.png" : "pics/bags/armory/t0_1.png", release);
	for (int j = 0; j < 1000; ++j)
		PP_TouchColorPicture(&cache, &released[400 + j],
			j % 2 ? "pics/bags/card3_10.jpg" : "pics/bags/armory/3_10.png", release);
	assert(frees == i + 1000 - PP_BAG_PREVIEW_LIMIT);
	for (int j = 0; j < 232; ++j) assert(!released[128 + j]);
	for (player = 0; player < 4; player++) assert(!released[player]);
	for (int j = 0; j < 50; ++j)
		PP_TouchColorPicture(&cache, &released[1400 + j], "pics/bags/armory/t3_10.png", release);
	assert(frees == i + 1000 - PP_BAG_PREVIEW_LIMIT + 282 - PP_BAG_TILE_LIMIT);
	assert(released[128] && !released[359] && !released[1399]);
	puts("Colored ADS, collection tiles and large previews stay independently bounded");
	return 0;
}
