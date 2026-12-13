/* Exercise the GLES projection and CPU culling planes without a headset. */
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "../../src/client/refresh/gl3/gl3_main.c"

refdef_t r_newrefdef;

static void
TestEye(float left, float right)
{
	float *t = r_newrefdef.vr_tangents;
	t[0] = left;
	t[1] = right;
	t[2] = -0.9f;
	t[3] = 1.2f;
	assert(GL3_IsEyeView());

	GL3_SetEyeFrustum();
	hmm_mat4 projection = GL3_SetPerspective(75, false);
	for (int i = 0; i < 4; ++i)
	{
		const int axis = i / 2;
		const float edge = (i & 1) ? 1 : -1;
		/* At z=-1 the tangent is the distance along the eye axis. */
		const float ndc = t[i] * projection.Elements[axis][axis] -
			projection.Elements[2][axis];
		assert(fabsf(ndc - edge) < 1e-5f);

		/* A point one unit either side of the edge at a depth of 64. */
		for (int outside = 0; outside <= 1; ++outside)
		{
			vec3_t point;
			VectorMA(gl3_origin, 64, vpn, point);
			VectorMA(point, 64 * t[i] + (outside ? edge : -edge),
				axis == 0 ? vright : vup, point);
			assert(!!R_CullBox(point, point, frustum) == outside);
		}
	}
}

int main(void)
{
	cvar_t near_value = {.value = 4}, zero = {0};
	gl_znear = &near_value;
	r_farsee = &zero;
	r_newrefdef.width = 1320;
	r_newrefdef.height = 1440;
	assert(!GL3_IsEyeView());

	/* Translation, pitch, yaw and roll must move the culling planes too. */
	VectorSet(gl3_origin, 83, 45, -27);
	vec3_t angles = {-14, 70, 25};
	AngleVectors(angles, vpn, vright, vup);
	TestEye(-1.1f, 0.8f);
	TestEye(-0.8f, 1.1f);

	r_newrefdef.rdflags = RDF_NOWORLDMODEL;
	assert(!GL3_IsEyeView());
	hmm_mat4 menu = GL3_SetPerspective(75, false);
	assert(menu.Elements[2][0] == 0 && menu.Elements[2][1] == 0);
	puts("VR asymmetric projections, culling and menu fallback passed");
	return 0;
}
