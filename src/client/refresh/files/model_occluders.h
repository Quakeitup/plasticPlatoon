/* Conservative model occlusion by convex, opaque volumes authored in the BSP. */
#ifndef PP_MODEL_OCCLUDERS_H
#define PP_MODEL_OCCLUDERS_H

#include "../ref_shared.h"

typedef struct
{
	vec3_t sides[4]; /* inward-facing unit normals through the eye */
	float front_depth;
	int axis;
	float sign;
} pp_occlusion_cone_t;

typedef struct pp_occlusion_view_s
{
	vec3_t eye;
	unsigned count;
	pp_occlusion_cone_t cones[PP_MAX_OCCLUDERS];
} pp_occlusion_view_t;

/* A ray crossing this face before reaching a model hits the opaque box.
 * Pick the eye-facing face with the largest projected area, then inset it. */
static inline qboolean
PP_OcclusionCone(const pp_occluder_box_t *box, const vec3_t eye,
	const vec3_t forward, float nearclip, pp_occlusion_cone_t *cone)
{
	vec3_t center, half;
	int axis = -1;
	float best = 1;
	for (int i = 0; i < 3; i++)
	{
		half[i] = (box->maxs[i] - box->mins[i]) * 0.5f;
		center[i] = box->mins[i] + half[i] - eye[i];
		if (!(half[i] > 0) || !isfinite(half[i]) || !isfinite(center[i])) return false;
		float ratio = fabsf(center[i]) / half[i];
		if (ratio > best) { best = ratio; axis = i; }
	}
	if (axis < 0) return false;
	float sign = center[axis] > 0 ? 1 : -1;
	center[axis] -= sign * half[axis];
	int u = (axis + 1) % 3, v = (axis + 2) % 3;
	half[u] -= 0.5f;
	half[v] -= 0.5f;
	if (half[u] <= 0 || half[v] <= 0) return false;
	/* Near-clipped opaque faces cannot guarantee depth coverage. */
	if (!(DotProduct(center, forward) - half[u] * fabsf(forward[u]) -
		half[v] * fabsf(forward[v]) > nearclip + 1)) return false;

	cone->axis = axis;
	cone->sign = sign;
	cone->front_depth = center[axis] * sign;
	/* At front_depth a ray must lie between both edges on each face axis.
	 * Build these planes directly to retain precision for distant thin boxes. */
	for (int i = 0; i < 4; i++)
	{
		int tangent = i < 2 ? u : v;
		float inward = (i & 1) ? -1 : 1;
		float edge = center[tangent] - inward * half[tangent];
		vec_t *normal = cone->sides[i];
		VectorClear(normal);
		normal[axis] = -inward * sign * edge;
		normal[tangent] = inward * cone->front_depth;
		float length = VectorNormalize(normal);
		if (!(length > 0) || !isfinite(length)) return false;
	}
	return true;
}

static inline void
PP_PrepareOcclusionView(pp_occlusion_view_t *view, const vec3_t eye,
	const vec3_t forward, float nearclip, cplane_t *frustum, qboolean enabled)
{
	view->count = 0;
	if (!enabled) return;
	VectorCopy(eye, view->eye);
	for (unsigned i = 0; i < pp_map_occluder_count && i < PP_MAX_OCCLUDERS; i++)
	{
		pp_occluder_box_t *box = &pp_map_occluders[i];
		if (!R_CullBox(box->mins, box->maxs, frustum) &&
			PP_OcclusionCone(box, eye, forward, nearclip, &view->cones[view->count]))
			view->count++;
	}
}

static inline qboolean
PP_ModelOccluded(const pp_occlusion_view_t *view, const entity_t *entity, const pp_alias_cache_t *cache)
{
	if (!view->count || !cache || !(cache->occlusion_radius > 0) ||
		entity->frame || entity->oldframe || entity->angles[PITCH] || entity->angles[ROLL] ||
		!VectorCompare(entity->origin, entity->oldorigin) ||
		(entity->flags & (RF_VIEWERMODEL | RF_WEAPONMODEL | RF_DEPTHHACK | RF_TRANSLUCENT |
			RF_BEAM | RF_SHELL_RED | RF_SHELL_GREEN | RF_SHELL_BLUE | RF_SHELL_DOUBLE | RF_SHELL_HALF_DAM)))
		return false;

	vec3_t delta;
	VectorSubtract(entity->origin, view->eye, delta);
	float radius = cache->occlusion_radius + 1.0f;
	for (unsigned i = 0; i < view->count; i++)
	{
		const pp_occlusion_cone_t *cone = &view->cones[i];
		if (!(delta[cone->axis] * cone->sign > cone->front_depth + radius)) continue;
		int side;
		for (side = 0; side < 4; side++)
			if (!(DotProduct(cone->sides[side], delta) > radius)) break;
		if (side == 4) return true;
	}
	return false;
}

#endif
