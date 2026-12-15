/* Check the GL1 model loader, local-space marking and deferred atlas samples
 * together. No GL context or game assets needed. GPL-2.0-or-later. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/client/refresh/gl1/gl1_model.c"
#include "../../src/client/refresh/gl1/gl1_surf.c"
#include "../../src/client/refresh/gl1/gl1_light.c"

refdef_t r_newrefdef;
glconfig_t gl_config;
glstate_t gl_state;
model_t *r_worldmodel;
cplane_t frustum[4];
int r_framecount, pp_drawprofile_active;
unsigned char gammatable[256];
static cvar_t one = {.value = 1}, zero, optimization;
cvar_t *r_drawentities = &one, *r_cull = &zero, *gl1_flashblend = &zero,
	*r_gl1_lightmap_opt = &optimization, *r_modulate = &one;

void *Hunk_Alloc(int bytes) { return calloc(1, bytes); }
float Mod_RadiusFromBounds(const vec3_t mins, const vec3_t maxs)
{
	(void)mins; (void)maxs;
	return 64;
}
double PP_DPClock(void) { return 0; }
void PP_DPAddWorld(int metric, double value) { (void)metric; (void)value; }
void Com_Printf(const char *message, ...) { (void)message; }
void Com_Error(int code, const char *message, ...) { (void)code; (void)message; abort(); }

static void check_samples(msurface_t *face, int expected)
{
	byte pixels[3 * 2 * 4];
	assert(face->dlightframe == r_framecount && face->dlightbits == 1);
	R_BuildLightMap(face, pixels, 3 * 4);
	assert(abs((int)pixels[0] - expected) <= 1 && !pixels[1] && !pixels[2]);
}

int main(void)
{
	model_t world = {0};
	dmodel_t models[3] = {0};
	lump_t lump = {.filelen = sizeof(models)};
	mnode_t nodes[3] = {0}, leaf = {0};
	msurface_t faces[3] = {0};
	cplane_t plane = {.normal = {1, 0, 0}};
	mtexinfo_t tex = {.vecs = {{0, 1, 0, 0}, {0, 0, 1, 0}}};
	byte samples[3 * 2 * 3] = {0};
	entity_t entities[2] = {
		{.origin = {-256, -300, 0}},
		{.origin = {-256, -300, 0}, .angles = {0, 90, 0}}
	};
	dlight_t lights[2] = {
		{.origin = {-240, -292, 0}, .color = {1, 0, 0}, .intensity = 128},
		{.origin = {16, 0, 0}, .color = {0, 1, 0}, .intensity = 128}
	};

	Swap_Init();
	for (int i = 0; i < 256; ++i) gammatable[i] = i;
	world.numsurfaces = world.numnodes = 3;
	world.nodes = nodes;
	world.surfaces = faces;
	world.type = mod_brush;
	r_worldmodel = &world;
	for (int i = 0; i < 3; ++i)
	{
		models[i].headnode = models[i].firstface = LittleLong(i);
		models[i].numfaces = LittleLong(1);
		nodes[i] = (mnode_t){.contents = CONTENTS_NODE, .plane = &plane,
			.children = {&leaf, &leaf}, .firstsurface = i, .numsurfaces = 1};
		faces[i] = (msurface_t){.plane = &plane, .texinfo = &tex, .texturemins = {-16, 0},
			.extents = {32, 16}, .styles = {255}, .samples = samples, .lightmaptexturenum = 1};
	}
	Mod_LoadSubmodels(&world, (byte *)models, &lump);
	entities[0].model = &world.submodels[1];
	entities[1].model = &world.submodels[2];
	r_newrefdef = (refdef_t){.entities = entities, .num_entities = 2, .dlights = lights,
		.num_dlights = 2, .vieworg = {-218, -280, 64}};
	VectorCopy(r_newrefdef.vieworg, modelorg);

	for (int opt = 0; opt <= 1; ++opt)
	{
		optimization.value = opt;
		r_dlightframecount = ++r_framecount;
		gl_config.multitexture = true;
		gl_lms.lightmap_surfaces[1] = NULL;
		R_GetBrushesLighting();
		assert(gl_lms.lightmap_surfaces[1] == &faces[2] && faces[2].lightmapchain == &faces[1]);
		assert(!faces[0].brush_light_origins && !faces[0].dlightframe);
		assert(VectorCompare(modelorg, r_newrefdef.vieworg));
		/* First sample is at (0,-16,0). The light becomes (16,8,0) and
		 * (8,-16,0). Both positions must survive until the atlas pass. */
		check_samples(&faces[1], 88);
		check_samples(&faces[2], 120);
		assert(lights[0].origin[0] == -240 && lights[0].origin[1] == -292);

		gl_config.multitexture = false;
		r_dlightframecount = ++r_framecount;
		vec3_t eye;
		assert(R_PrepareBrush(&entities[1], entities[1].model, eye, true));
		assert(fabsf(eye[0] - 20) < 0.001f && fabsf(eye[1] + 38) < 0.001f);
		check_samples(&faces[2], 120);
	}

	free(world.submodels[1].brush_light_origins);
	free(world.submodels);
	puts("PASS moving and rotated GL1 brushes, light marking and atlas samples");
	return 0;
}
