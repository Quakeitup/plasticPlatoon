/* Test ordinary world faces against the largest authored occluders in this view. */
#ifndef PP_GL1_WORLD_OCCLUSION_H
#define PP_GL1_WORLD_OCCLUSION_H

#include "../../files/model_occluders.h"

/* Limit the extra work per visible surface even on maps with many markers. */
enum { PP_WORLD_CONES = 4 };
typedef struct
{
	unsigned count;
	const pp_occlusion_cone_t *cones[PP_WORLD_CONES];
	vec3_t eye;
} pp_world_occlusion_t;

static inline void
PP_PrepareWorldOcclusion(pp_world_occlusion_t *world, const pp_occlusion_view_t *view)
{
	float scores[PP_WORLD_CONES];
	world->count = 0;
	if (!view || !view->count) return;
	VectorCopy(view->eye, world->eye);
	for (unsigned i = 0; i < view->count; ++i)
	{
		const pp_occlusion_cone_t *cone = view->cones + i;
		/* Rank by angular span on both axes. Dropping a cone only draws more. */
		float score = (1 + DotProduct(cone->sides[0], cone->sides[1])) *
			(1 + DotProduct(cone->sides[2], cone->sides[3]));
		unsigned j = world->count;
		while (j && scores[j-1] < score)
		{
			if (j < PP_WORLD_CONES)
			{
				scores[j] = scores[j-1];
				world->cones[j] = world->cones[j-1];
			}
			--j;
		}
		if (j == PP_WORLD_CONES) continue;
		scores[j] = score;
		world->cones[j] = cone;
		if (world->count < PP_WORLD_CONES) ++world->count;
	}
}

/* A side normal only has two components. Evaluate its minimum over the
 * entire padded face AABB, including the corner nearest this plane. */
static inline qboolean
PP_WorldBoxOccluded(const pp_world_occlusion_t *world, const vec3_t mins, const vec3_t maxs)
{
	for (unsigned i = 0; i < world->count; ++i)
	{
		const pp_occlusion_cone_t *cone = world->cones[i];
		int a = cone->axis;
		float lo = mins[a] - world->eye[a], hi = maxs[a] - world->eye[a];
		if (!((cone->sign > 0 ? lo : -hi) > cone->front_depth)) continue;
		int tangent = (a + 1) % 3;
		int side;
		for (side = 0; side < 4; side += 2)
		{
			const vec_t *left = cone->sides[side], *right = cone->sides[side+1];
			if (!(left[a] * (left[a] > 0 ? lo : hi) +
				left[tangent] * (mins[tangent] - world->eye[tangent]) > 0.125f) ||
				!(right[a] * (right[a] > 0 ? lo : hi) +
				right[tangent] * (maxs[tangent] - world->eye[tangent]) > 0.125f)) break;
			tangent = (tangent + 1) % 3;
		}
		if (side == 4) return true;
	}
	return false;
}
#endif
