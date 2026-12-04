#include "../../src/client/refresh/files/model_occluders.h"
#include <assert.h>
#include <stdio.h>

pp_occluder_box_t pp_map_occluders[PP_MAX_OCCLUDERS];
unsigned pp_map_occluder_count;

static unsigned seed = 1949;
static float random_unit(void)
{
	seed = 1664525u * seed + 1013904223u;
	return (seed >> 8) * (1.0f / 16777216.0f);
}

/* Independent double-precision line segment / original box intersection. */
static qboolean blocks_ray(const pp_occluder_box_t *box, const vec3_t eye, const vec3_t point)
{
	double enter = 0, leave = 1;
	for (int i = 0; i < 3; i++)
	{
		double ray = (double)point[i] - eye[i];
		if (!ray)
		{
			if (eye[i] < box->mins[i] || eye[i] > box->maxs[i]) return false;
			continue;
		}
		double a = (box->mins[i] - eye[i]) / ray;
		double b = (box->maxs[i] - eye[i]) / ray;
		enter = fmax(enter, fmin(a, b));
		leave = fmin(leave, fmax(a, b));
	}
	return enter <= leave && enter < 1;
}

int main(void)
{
	pp_occlusion_view_t view = {0};
	pp_alias_cache_t model = {.occlusion_radius = 2};
	entity_t entity = {.origin = {120, 0, 0}, .oldorigin = {120, 0, 0}};
	vec3_t eye = {0}, forward = {1, 0, 0};
	cplane_t planes[4] = {0};
	for (int i = 0; i < 4; i++)
	{
		planes[i].normal[0] = 1;
		planes[i].type = PLANE_X;
	}
	pp_map_occluders[0] = (pp_occluder_box_t){{40,-20,-20},{60,20,20}};
	pp_map_occluder_count = 1;
	PP_PrepareOcclusionView(&view, eye, forward, 4, planes, true);
	assert(view.count == 1 && PP_ModelOccluded(&view, &entity, &model));
	entity.origin[1] = entity.oldorigin[1] = 62; /* edge-grazing sphere */
	assert(!PP_ModelOccluded(&view, &entity, &model));
	entity.origin[1] = entity.oldorigin[1] = 0;
	entity.origin[0] = entity.oldorigin[0] = 42;
	assert(!PP_ModelOccluded(&view, &entity, &model));
	entity.origin[0] = entity.oldorigin[0] = 120;
	entity.oldorigin[1] = 1;
	assert(!PP_ModelOccluded(&view, &entity, &model));
	entity.oldorigin[1] = 0;
	entity.flags = RF_SHELL_RED;
	assert(!PP_ModelOccluded(&view, &entity, &model));
	entity.flags = RF_WEAPONMODEL;
	assert(!PP_ModelOccluded(&view, &entity, &model));
	entity.flags = 0;
	entity.angles[PITCH] = 10;
	assert(!PP_ModelOccluded(&view, &entity, &model));
	entity.angles[PITCH] = 0;
	assert(!PP_ModelOccluded(&view, &entity, NULL));
	PP_PrepareOcclusionView(&view, eye, forward, 4, planes, false);
	assert(!view.count);
	eye[0] = 39; /* the face is before the near clip */
	PP_PrepareOcclusionView(&view, eye, forward, 4, planes, true);
	assert(!view.count);
	eye[0] = 50; /* the second camera is inside the blocker */
	PP_PrepareOcclusionView(&view, eye, forward, 4, planes, true);
	assert(!view.count);
	eye[0] = 0;
	planes[0].dist = 100;
	PP_PrepareOcclusionView(&view, eye, forward, 4, planes, true);
	assert(!view.count);

	unsigned hidden = 0;
	for (int sample = 0; sample < 3000; sample++)
	{
		pp_occluder_box_t box;
		vec3_t center;
		for (int i = 0; i < 3; i++)
		{
			center[i] = random_unit() * 200 - 100;
			float half = 8 + 40 * random_unit();
			box.mins[i] = center[i] - half;
			box.maxs[i] = center[i] + half;
			eye[i] = center[i] + random_unit() * 600 - 300;
			entity.origin[i] = center[i] + (center[i] - eye[i]) * 2 + random_unit() * 100 - 50;
		}
		VectorCopy(entity.origin, entity.oldorigin);
		VectorCopy(eye, view.eye);
		VectorSubtract(center, eye, forward);
		VectorNormalize(forward);
		view.count = PP_OcclusionCone(&box, eye, forward, 4, view.cones);
		model.occlusion_radius = 0.1f + 20 * random_unit();
		if (!PP_ModelOccluded(&view, &entity, &model)) continue;
		hidden++;
		for (int n = 0; n < 100; n++)
		{
			vec3_t normal, point;
			for (int i = 0; i < 3; i++) normal[i] = random_unit() * 2 - 1;
			VectorNormalize(normal);
			VectorMA(entity.origin, model.occlusion_radius, normal, point);
			assert(blocks_ray(&box, eye, point));
		}
	}
	assert(hidden > 250);
	printf("PASS conservative face cones, view resets, bypasses and %u occluded spheres checked with 100 rays each\n", hidden);
}
