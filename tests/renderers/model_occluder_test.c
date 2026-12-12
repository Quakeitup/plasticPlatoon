#include "../../src/client/refresh/files/model_occluders.h"
#include "../../src/client/refresh/gl1/header/world_occlusion.h"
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

	pp_world_occlusion_t world;
	PP_PrepareWorldOcclusion(&world, NULL);
	assert(!world.count);
	/* Select the widest blockers, even when smaller ones load first. */
	for (unsigned i = 0; i < PP_WORLD_CONES + 2; ++i)
	{
		float size = 2 + i * 2;
		pp_occluder_box_t b = {{40,-size,-size},{60,size,size}};
		assert(PP_OcclusionCone(&b, eye, forward, 4, view.cones+i));
	}
	view.count = PP_WORLD_CONES + 2;
	PP_PrepareWorldOcclusion(&world, &view);
	assert(world.count == PP_WORLD_CONES && world.cones[0] == view.cones + view.count - 1);
	vec3_t mins = {100, -2, -2}, maxs = {120, 25, 2};
	assert(PP_WorldBoxOccluded(&world, mins, maxs));
	maxs[1] = 30; /* far edge is visible */
	assert(!PP_WorldBoxOccluded(&world, mins, maxs));
	maxs[1] = 2;
	mins[0] = 40; /* touches the face */
	assert(!PP_WorldBoxOccluded(&world, mins, maxs));
	view.count = 0;
	PP_PrepareWorldOcclusion(&world, &view);
	assert(!world.count);

	unsigned hidden = 0, boxes = 0;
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
		PP_PrepareWorldOcclusion(&world, &view);
		for (int j = 0; j < 3; ++j)
		{
			mins[j] = entity.origin[j] - random_unit() * 24;
			maxs[j] = entity.origin[j] + random_unit() * 24;
		}
		if (PP_WorldBoxOccluded(&world, mins, maxs))
		{
			++boxes;
			for (int corner = 0; corner < 8; ++corner)
			{
				vec3_t point;
				for (int j = 0; j < 3; ++j)
					point[j] = (corner & (1 << j)) ? mins[j] : maxs[j];
				assert(blocks_ray(&box, eye, point));
			}
		}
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
	assert(hidden > 250 && boxes > 250);
	printf("PASS all corner rays of %u hidden world bounds, partial cover, ranking and resets\n", boxes);
	printf("PASS conservative face cones, view resets, bypasses and %u occluded spheres checked with 100 rays each\n", hidden);
}
