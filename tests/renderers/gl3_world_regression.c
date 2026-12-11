/* Production GL3 world chains and lightmap staging with a recording GL backend.
 * GPL-2.0-or-later. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../src/client/refresh/gl3/gl3_surf.c"

gl3config_t gl3config;
gl3state_t gl3state;
gl3model_t *gl3_worldmodel;
gl3image_t gl3textures[MAX_GL3TEXTURES];
int numgl3textures = 1, gl3_framecount = 1, c_brush_polys;
refdef_t r_newrefdef;
pp_refperf_t pp_refperf;
static cvar_t enabled = {.value = 1}, batching = {.value = 1};
cvar_t *r_perf = &enabled;

enum { FACES = WORLD_BATCH_FANS + 3 };
static msurface_t faces[FACES];
static glpoly_t polys[FACES];
static mtexinfo_t textures[FACES];
static lightstyle_t styles[MAX_LIGHTSTYLES];
static GLuint lights, bound_texture;
static qboolean inline_model, blending;
static int atlas, submitted, calls, uploads, expected_layers;

void Com_Error(int code, const char *format, ...) { (void)code; (void)format; abort(); }
void GL3_Bind(GLuint texture) { bound_texture = texture; }
void GL3_BindLightmap(int index) { atlas = index; }
void GL3_UpdateUBO3D(void) {}
void GL3_EmitWaterPolys(msurface_t *surf) { GL3_DrawGLPoly(surf); }
void GL3_BufferAndDraw3D(const gl3_3D_vtx_t *v, int n, GLenum mode)
{
	assert(mode == GL_TRIANGLE_FAN && v == polys[submitted].vertices);
	assert(n == polys[submitted].numverts);
	assert(v[0].lightFlags == WorldLightFlags(&faces[submitted]));
	++submitted;
	++calls;
}

static void APIENTRY set_lights(GLuint slot, GLuint mask, GLuint y, GLuint z, GLuint w)
{
	assert(slot == GL3_ATTRIB_LIGHTFLAGS && !y && !z && !w);
	lights = mask;
}

static void check_fan(GLenum mode, GLint first, GLsizei count)
{
	assert(submitted < FACES && mode == GL_TRIANGLE_FAN);
	const msurface_t *s = &faces[submitted++];
	assert(first == s->polys->static_first && count == s->polys->numverts);
	assert(bound_texture == s->texinfo->image->texnum);
	GLuint mask = s->dlightframe == gl3_framecount ? (GLuint)s->dlightbits : 0;
	assert(lights == (inline_model ? ~0u : mask));
	if (s->flags & SURF_DRAWTURB) return;
	assert(atlas == s->lightmaptexturenum);
	const gl3ShaderInfo_t *shader = (s->texinfo->flags & SURF_FLOWING)
		? &gl3state.si3DlmFlow : &gl3state.si3Dlm;
	for (int i = 0; i < MAXLIGHTMAPS; ++i)
	{
		qboolean used = s->styles[i] != 255;
		assert(shader->lmScales[i].A == (used ? 1 : 0));
		assert(shader->lmScales[i].R == (used ? styles[s->styles[i]].rgb[0] : 0));
	}
}

static void APIENTRY draw(GLenum mode, GLint first, GLsizei count)
{
	++calls;
	check_fan(mode, first, count);
}

static void APIENTRY multi_draw(GLenum mode, const GLint *first, const GLsizei *counts, GLsizei n)
{
	assert(!blending && n >= 2 && n <= WORLD_BATCH_FANS);
	++calls;
	for (int i = 0; i < n; ++i)
	{
		assert(!(faces[submitted].flags & SURF_DRAWTURB));
		assert(!(textures[submitted].flags & SURF_FLOWING) && !textures[submitted].next);
		check_fan(mode, first[i], counts[i]);
	}
}

static void APIENTRY scales(GLint slot, GLsizei n, const GLfloat *data)
{
	assert(!slot && n == MAXLIGHTMAPS && data);
}

static void APIENTRY active(GLenum unit) { assert(unit >= GL_TEXTURE1 && unit <= GL_TEXTURE4); }
static void APIENTRY enable(GLenum cap) { assert(cap == GL_BLEND && !blending); blending = true; }
static void APIENTRY disable(GLenum cap) { assert(cap == GL_BLEND && blending); blending = false; }
static void APIENTRY param(GLenum target, GLenum name, GLint value)
{
	assert(target == GL_TEXTURE_2D && value == GL_LINEAR);
	assert(name == GL_TEXTURE_MIN_FILTER || name == GL_TEXTURE_MAG_FILTER);
}

static void APIENTRY upload(GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h,
	GLint border, GLenum format, GLenum type, const void *pixels)
{
	assert(target == GL_TEXTURE_2D && !level && !border && internal == GL_RGBA);
	assert(format == GL_RGBA && type == GL_UNSIGNED_BYTE);
	assert(gl3state.currenttmu == GL_TEXTURE1 + (GLuint)uploads);
	if (uploads < expected_layers)
	{
		assert(w == BLOCK_WIDTH && h == BLOCK_HEIGHT);
		assert(pixels == gl3_lms.lightmap_buffers[uploads]);
	}
	else
	{
		assert(w == 1 && h == 1 && !memcmp(pixels, (byte[4]){0}, 4));
	}
	++uploads;
}

PFNGLDRAWARRAYSPROC glad_glDrawArrays = draw;
PFNGLVERTEXATTRIBI4UIPROC glad_glVertexAttribI4ui = set_lights;
PFNGLUNIFORM4FVPROC glad_glUniform4fv = scales;
PFNGLACTIVETEXTUREPROC glad_glActiveTexture = active;
PFNGLTEXPARAMETERIPROC glad_glTexParameteri = param;
PFNGLTEXIMAGE2DPROC glad_glTexImage2D = upload;
PFNGLENABLEPROC glad_glEnable = enable;
PFNGLDISABLEPROC glad_glDisable = disable;

/* These bindings are already current in this fixture. */
PFNGLUSEPROGRAMPROC glad_glUseProgram;
PFNGLBINDVERTEXARRAYPROC glad_glBindVertexArray;
PFNGLBINDBUFFERPROC glad_glBindBuffer;

static void render(int n, int expected_calls)
{
	entity_t entity = {0};
	calls = submitted = c_brush_polys = 0;
	memset(&pp_refperf, 0, sizeof(pp_refperf));
	gl3textures[0].texturechain = faces;
	int triangles = 0;
	for (int i = 0; i < n; ++i)
	{
		faces[i].texturechain = i + 1 < n ? &faces[i + 1] : NULL;
		triangles += polys[i].numverts - 2;
	}
	DrawTextureChains(&entity);
	assert(!gl3textures[0].texturechain && c_brush_polys == n && submitted == n);
	assert(calls == expected_calls);
	assert(pp_refperf.world_triangles == (unsigned)triangles && !pp_refperf.dynamic_index_bytes);
	if (gl3_static_world->value) assert(pp_refperf.draws == (unsigned)calls);
}

static void test_chains(void)
{
	gl3_static_world = &enabled;
	gl3_batch_world = &batching;
	gl3config.multiDrawArrays = multi_draw;
	world_vbo = 1;
	gl3textures[0].registration_sequence = 1;
	gl3textures[0].texnum = 77;
	r_newrefdef.lightstyles = styles;
	styles[0].rgb[0] = 1;
	styles[6].rgb[0] = 0.75f;
	for (int i = 0; i < FACES; ++i)
	{
		textures[i].image = gl3textures;
		faces[i].texinfo = &textures[i];
		faces[i].polys = &polys[i];
		memset(faces[i].styles, 255, sizeof(faces[i].styles));
		faces[i].styles[0] = 0;
		polys[i].static_cached = true;
		polys[i].static_first = (FACES - i) * 4;
		polys[i].numverts = 3 + i % 2;
	}
	render(FACES, 2);
	render(1, 1);
	for (int i = 2; i < 4; ++i)
	{
		faces[i].dlightbits = 5;
		faces[i].dlightframe = gl3_framecount;
		faces[i+2].lightmaptexturenum = 1;
		faces[i+4].styles[1] = 6;
	}
	render(8, 4);
	++gl3_framecount; /* Old light bits must not affect a new view. */
	styles[6].rgb[0] = 0.25f;
	render(8, 3);
	textures[8].flags = SURF_FLOWING;
	faces[9].flags = SURF_DRAWTURB;
	textures[10].next = textures;
	textures[10].numframes = 2;
	render(13, 7);
	batching.value = 0;
	render(8, 8);
	batching.value = 1;
	gl3config.multiDrawArrays = NULL;
	render(8, 8);
	gl3config.multiDrawArrays = multi_draw;
	cvar_t off = {0};
	gl3_static_world = &off;
	render(8, 8);
	gl3_static_world = &enabled;
}

static void test_inline(void)
{
	static cplane_t plane = {.dist = -1};
	gl3model_t model = {.surfaces = faces, .nummodelsurfaces = 6};
	entity_t entity = {0};
	inline_model = true;
	for (int i = 0; i < 6; ++i) faces[i].plane = &plane;
	gl3textures[1].texnum = 78;
	textures[2].image = textures[3].image = &gl3textures[1];
	textures[4].flags = SURF_TRANS33;
	faces[5].flags = SURF_PLANEBACK;
	for (int pass = 0; pass < 2; ++pass)
	{
		calls = submitted = c_brush_polys = 0;
		entity.flags = pass ? RF_TRANSLUCENT : 0;
		DrawInlineBModel(&entity, &model);
		assert(!blending && calls == (pass ? 4 : 2));
		assert(submitted == 4 && c_brush_polys == 4);
		assert(gl3_alpha_surfaces == &faces[4] && !faces[4].texturechain);
		gl3_alpha_surfaces = NULL;
	}
	inline_model = false;
}

static void check_upload(int layers)
{
	uploads = 0;
	expected_layers = layers;
	GL3_LM_UploadBlock();
	assert(uploads == MAXLIGHTMAPS);
}

static void test_lightmaps(void)
{
	byte samples[] = {1,2,3, 7,5,4, 9,6,2, 4,7,3};
	msurface_t s = {.styles = {0,255,255,255}, .texinfo = textures, .samples = samples};
	memset(gl3_lms.lightmap_buffers, 99, sizeof(gl3_lms.lightmap_buffers));
	GL3_LM_BeginBuildingLightmaps(NULL);
	GL3_BuildLightMap(&s, 0, BLOCK_WIDTH * 4);
	assert(!memcmp(gl3_lms.lightmap_buffers[0], (byte[]){1,2,3,3}, 4));
	assert(gl3_lms.lightmap_buffers[1][0] == 99);
	s.styles[1] = 6; s.styles[2] = 7; s.styles[3] = 8;
	GL3_BuildLightMap(&s, 4, BLOCK_WIDTH * 4);
	assert(gl3_lms.lightmap_buffers[0][0] == 1);
	assert(!gl3_lms.lightmap_buffers[1][0]);
	assert(!memcmp(gl3_lms.lightmap_buffers[3]+4, (byte[]){4,7,3,7}, 4));
	check_upload(4);

	GL3_LM_InitBlock();
	s.samples = NULL;
	memset(s.styles, 255, sizeof(s.styles));
	GL3_BuildLightMap(&s, 0, BLOCK_WIDTH * 4);
	assert(!memcmp(gl3_lms.lightmap_buffers[0], (byte[]){255,255,255,255}, 4));
	check_upload(1);

	GL3_LM_BeginBuildingLightmaps(NULL);
	s.styles[0] = 0;
	s.styles[1] = 1;
	GL3_BuildLightMap(&s, 8, BLOCK_WIDTH * 4);
	assert(!gl3_lms.lightmap_buffers[0][0] && gl3_lms.lightmap_buffers[1][8] == 255);
	check_upload(2);
}

int main(void)
{
	test_chains();
	test_inline();
	test_lightmaps();
	puts("PASS GL3 world and inline batches, light masks, fallback paths and lightmap layers");
	return 0;
}
