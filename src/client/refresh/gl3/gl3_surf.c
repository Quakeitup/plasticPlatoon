/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 * Copyright (C) 2016-2017 Daniel Gibson
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * Surface generation and drawing
 *
 * =======================================================================
 */

#include <stddef.h> // ofsetof()

#include "header/local.h"
#include "../files/visibility_cache.h"

int c_visible_lightmaps;
int c_visible_textures;
static pp_visibility_cache_t visibility_cache;
static cvar_t *r_viscache;
static qboolean previous_allvisible;
void GL3_ClearVisibilityCache(void) { PP_ClearVisibilityCache(&visibility_cache); previous_allvisible = true; }

static vec3_t modelorg; /* relative to viewpoint */
static msurface_t *gl3_alpha_surfaces;
static GLuint world_vao, world_vbo;
static gl3model_t *world_buffer_owner;
static cvar_t *gl3_static_world, *gl3_batch_world;

enum { WORLD_BATCH_FANS = 2048 };

void GL3_FreeWorldBuffers(gl3model_t *model)
{
	if (model != world_buffer_owner) return;
	GL3_BindVAO(gl3state.vao3D);
	GL3_BindVBO(gl3state.vbo3D);
	glDeleteBuffers(1, &world_vbo);
	glDeleteVertexArrays(1, &world_vao);
	world_vbo = world_vao = 0;
	world_buffer_owner = NULL;
}

void GL3_BuildWorldBuffers(gl3model_t *model)
{
	size_t count = 0, offset = 0;
	if (!gl3_static_world) gl3_static_world = ri.Cvar_Get("gl3_static_world", "1", 0);
	if (!gl3_batch_world) gl3_batch_world = ri.Cvar_Get("gl3_batch_world", "1", 0);
	for (int i = 0; i < model->numsurfaces; ++i)
	{
		msurface_t *surface = model->surfaces+i;
		if (!(surface->texinfo->flags & SURF_SKY) && surface->polys)
			count += surface->polys->numverts;
	}
	if (!count || count > INT_MAX / sizeof(gl3_3D_vtx_t)) return;
	gl3_3D_vtx_t *vertices = malloc(count * sizeof(*vertices));
	if (!vertices) return;
	for (int i = 0; i < model->numsurfaces; ++i)
	{
		msurface_t *surface = model->surfaces+i;
		glpoly_t *p = surface->polys;
		if ((surface->texinfo->flags & SURF_SKY) || !p) continue;
		p->static_first = offset;
		memcpy(vertices + offset, p->vertices, p->numverts * sizeof(*vertices));
		offset += p->numverts;
	}
	glGenVertexArrays(1, &world_vao);
	GL3_BindVAO(world_vao);
	glGenBuffers(1, &world_vbo);
	GL3_BindVBO(world_vbo);
	glBufferData(GL_ARRAY_BUFFER, count * sizeof(*vertices), vertices, GL_STATIC_DRAW);
	free(vertices);
	world_buffer_owner = model;
	if (glGetError() != GL_NO_ERROR)
	{
		Com_Printf("Persistent world buffer unavailable; using streaming fallback.\n");
		GL3_FreeWorldBuffers(model);
		return;
	}
	glEnableVertexAttribArray(GL3_ATTRIB_POSITION);
	qglVertexAttribPointer(GL3_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(*vertices), 0);
	glEnableVertexAttribArray(GL3_ATTRIB_TEXCOORD);
	qglVertexAttribPointer(GL3_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, sizeof(*vertices), offsetof(gl3_3D_vtx_t, texCoord));
	glEnableVertexAttribArray(GL3_ATTRIB_LMTEXCOORD);
	qglVertexAttribPointer(GL3_ATTRIB_LMTEXCOORD, 2, GL_FLOAT, GL_FALSE, sizeof(*vertices), offsetof(gl3_3D_vtx_t, lmTexCoord));
	glEnableVertexAttribArray(GL3_ATTRIB_NORMAL);
	qglVertexAttribPointer(GL3_ATTRIB_NORMAL, 3, GL_FLOAT, GL_FALSE, sizeof(*vertices), offsetof(gl3_3D_vtx_t, normal));
	/* Per-surface light identities change each view, geometry never changes. */
	glDisableVertexAttribArray(GL3_ATTRIB_LIGHTFLAGS);
	for (int i = 0; i < model->numsurfaces; ++i)
	{
		msurface_t *surface = model->surfaces+i;
		if (!(surface->texinfo->flags & SURF_SKY) && surface->polys)
			surface->polys->static_cached = true;
	}
	pp_static_vertex_total += count * sizeof(*vertices);
	GL3_BindVAO(gl3state.vao3D);
	GL3_BindVBO(gl3state.vbo3D);
}

static qboolean DrawStaticPoly(glpoly_t *p)
{
	if (!p->static_cached || !world_vbo || !gl3_static_world->value) return false;
	GL3_BindVAO(world_vao);
	glVertexAttribI4ui(GL3_ATTRIB_LIGHTFLAGS, p->light_flags, 0, 0, 0);
	PP_DrawArrays(GL_TRIANGLE_FAN, p->static_first, p->numverts);
	PP_RENDER_COUNT(world_triangles, p->numverts-2);
	return true;
}

gl3lightmapstate_t gl3_lms;

#define BACKFACE_EPSILON 0.01

extern gl3image_t gl3textures[MAX_GL3TEXTURES];
extern int numgl3textures;

void GL3_SurfInit(void)
{
	// init the VAO and VBO for the standard vertexdata: 10 floats and 1 uint
	// (X, Y, Z), (S, T), (LMS, LMT), (normX, normY, normZ) ; lightFlags - last two groups for lightmap/dynlights

	glGenVertexArrays(1, &gl3state.vao3D);
	GL3_BindVAO(gl3state.vao3D);

	glGenBuffers(1, &gl3state.vbo3D);
	GL3_BindVBO(gl3state.vbo3D);

	if(gl3config.useBigVBO)
	{
		gl3state.vbo3Dsize = 5*1024*1024; // a 5MB buffer seems to work well?
		gl3state.vbo3DcurOffset = 0;
		glBufferData(GL_ARRAY_BUFFER, gl3state.vbo3Dsize, NULL, GL_STREAM_DRAW); // allocate/reserve that data
	}

	glEnableVertexAttribArray(GL3_ATTRIB_POSITION);
	qglVertexAttribPointer(GL3_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(gl3_3D_vtx_t), 0);

	glEnableVertexAttribArray(GL3_ATTRIB_TEXCOORD);
	qglVertexAttribPointer(GL3_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, sizeof(gl3_3D_vtx_t), offsetof(gl3_3D_vtx_t, texCoord));

	glEnableVertexAttribArray(GL3_ATTRIB_LMTEXCOORD);
	qglVertexAttribPointer(GL3_ATTRIB_LMTEXCOORD, 2, GL_FLOAT, GL_FALSE, sizeof(gl3_3D_vtx_t), offsetof(gl3_3D_vtx_t, lmTexCoord));

	glEnableVertexAttribArray(GL3_ATTRIB_NORMAL);
	qglVertexAttribPointer(GL3_ATTRIB_NORMAL, 3, GL_FLOAT, GL_FALSE, sizeof(gl3_3D_vtx_t), offsetof(gl3_3D_vtx_t, normal));

	glEnableVertexAttribArray(GL3_ATTRIB_LIGHTFLAGS);
	qglVertexAttribIPointer(GL3_ATTRIB_LIGHTFLAGS, 1, GL_UNSIGNED_INT, sizeof(gl3_3D_vtx_t), offsetof(gl3_3D_vtx_t, lightFlags));



	// init VAO and VBO for model vertexdata: 9 floats
	// (X,Y,Z), (S,T), (R,G,B,A)

	glGenVertexArrays(1, &gl3state.vaoAlias);
	GL3_BindVAO(gl3state.vaoAlias);

	glGenBuffers(1, &gl3state.vboAlias);
	GL3_BindVBO(gl3state.vboAlias);

	glEnableVertexAttribArray(GL3_ATTRIB_POSITION);
	qglVertexAttribPointer(GL3_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, 9*sizeof(GLfloat), 0);

	glEnableVertexAttribArray(GL3_ATTRIB_TEXCOORD);
	qglVertexAttribPointer(GL3_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, 9*sizeof(GLfloat), 3*sizeof(GLfloat));

	glEnableVertexAttribArray(GL3_ATTRIB_COLOR);
	qglVertexAttribPointer(GL3_ATTRIB_COLOR, 4, GL_FLOAT, GL_FALSE, 9*sizeof(GLfloat), 5*sizeof(GLfloat));

	glGenBuffers(1, &gl3state.eboAlias);

	// init VAO and VBO for particle vertexdata: 9 floats
	// (X,Y,Z), (point_size,distace_to_camera), (R,G,B,A)

	glGenVertexArrays(1, &gl3state.vaoParticle);
	GL3_BindVAO(gl3state.vaoParticle);

	glGenBuffers(1, &gl3state.vboParticle);
	GL3_BindVBO(gl3state.vboParticle);

	glEnableVertexAttribArray(GL3_ATTRIB_POSITION);
	qglVertexAttribPointer(GL3_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, 9*sizeof(GLfloat), 0);

	// TODO: maybe move point size and camera origin to UBO and calculate distance in vertex shader
	glEnableVertexAttribArray(GL3_ATTRIB_TEXCOORD); // it's abused for (point_size, distance) here..
	qglVertexAttribPointer(GL3_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, 9*sizeof(GLfloat), 3*sizeof(GLfloat));

	glEnableVertexAttribArray(GL3_ATTRIB_COLOR);
	qglVertexAttribPointer(GL3_ATTRIB_COLOR, 4, GL_FLOAT, GL_FALSE, 9*sizeof(GLfloat), 5*sizeof(GLfloat));
}

void GL3_SurfShutdown(void)
{
	glDeleteBuffers(1, &gl3state.vbo3D);
	gl3state.vbo3D = 0;
	glDeleteVertexArrays(1, &gl3state.vao3D);
	gl3state.vao3D = 0;

	glDeleteBuffers(1, &gl3state.eboAlias);
	gl3state.eboAlias = 0;
	glDeleteBuffers(1, &gl3state.vboAlias);
	gl3state.vboAlias = 0;
	glDeleteVertexArrays(1, &gl3state.vaoAlias);
	gl3state.vaoAlias = 0;
}

static GLuint
WorldLightFlags(const msurface_t *surf)
{
	return surf->dlightframe == gl3_framecount ? surf->dlightbits : 0;
}

static void
SetLightFlags(msurface_t *surf, GLuint lightFlags)
{
	glpoly_t *p = surf->polys;
	p->light_flags = lightFlags;
	if (p->static_cached && gl3_static_world->value) return;
	for (int i = 0; i < p->numverts; ++i)
		p->vertices[i].lightFlags = lightFlags;
}

void
GL3_DrawGLPoly(msurface_t *fa)
{
	glpoly_t *p = fa->polys;
	if (DrawStaticPoly(p)) return;
	PP_RENDER_COUNT(world_triangles, p->numverts-2);

	GL3_BindVAO(gl3state.vao3D);
	GL3_BindVBO(gl3state.vbo3D);

	GL3_BufferAndDraw3D(p->vertices, p->numverts, GL_TRIANGLE_FAN);
}

void
GL3_DrawGLFlowingPoly(msurface_t *fa)
{
	glpoly_t *p;
	float scroll;

	p = fa->polys;

	scroll = -64.0f * ((r_newrefdef.time / 40.0f) - (int)(r_newrefdef.time / 40.0f));

	if (scroll == 0.0f)
	{
		scroll = -64.0f;
	}

	if(gl3state.uni3DData.scroll != scroll)
	{
		gl3state.uni3DData.scroll = scroll;
		GL3_UpdateUBO3D();
	}

	if (DrawStaticPoly(p)) return;
	PP_RENDER_COUNT(world_triangles, p->numverts-2);
	GL3_BindVAO(gl3state.vao3D);
	GL3_BindVBO(gl3state.vbo3D);

	GL3_BufferAndDraw3D(p->vertices, p->numverts, GL_TRIANGLE_FAN);
}

static void
DrawTriangleOutlines(void)
{
	STUB_ONCE("TODO: Implement for gl_showtris support!");
#if 0
	int i, j;
	glpoly_t *p;

	if (!gl_showtris->value)
	{
		return;
	}

	glDisable(GL_TEXTURE_2D);
	glDisable(GL_DEPTH_TEST);
	glColor4f(1, 1, 1, 1);

	for (i = 0; i < MAX_LIGHTMAPS; i++)
	{
		msurface_t *surf;

		for (surf = gl3_lms.lightmap_surfaces[i];
				surf != 0;
				surf = surf->lightmapchain)
		{
			p = surf->polys;

			for ( ; p; p = p->chain)
			{
				for (j = 2; j < p->numverts; j++)
				{
					GLfloat vtx[12];
					unsigned int k;

					for (k=0; k<3; k++)
					{
						vtx[0+k] = p->vertices [ 0 ][ k ];
						vtx[3+k] = p->vertices [ j - 1 ][ k ];
						vtx[6+k] = p->vertices [ j ][ k ];
						vtx[9+k] = p->vertices [ 0 ][ k ];
					}

					glEnableClientState( GL_VERTEX_ARRAY );

					glVertexPointer( 3, GL_FLOAT, 0, vtx );
					PP_DrawArrays( GL_LINE_STRIP, 0, 4 );

					glDisableClientState( GL_VERTEX_ARRAY );
				}
			}
		}
	}

	glEnable(GL_DEPTH_TEST);
	glEnable(GL_TEXTURE_2D);
#endif // 0
}

static void
UpdateLMscales(const hmm_vec4 lmScales[MAX_LIGHTMAPS_PER_SURFACE], gl3ShaderInfo_t* si)
{
	int i;
	qboolean hasChanged = false;

	for(i=0; i<MAX_LIGHTMAPS_PER_SURFACE; ++i)
	{
		if(hasChanged)
		{
			si->lmScales[i] = lmScales[i];
		}
		else if(   si->lmScales[i].R != lmScales[i].R
		        || si->lmScales[i].G != lmScales[i].G
		        || si->lmScales[i].B != lmScales[i].B
		        || si->lmScales[i].A != lmScales[i].A )
		{
			si->lmScales[i] = lmScales[i];
			hasChanged = true;
		}
	}

	if(hasChanged)
	{
		glUniform4fv(si->uniLmScalesOrTime, MAX_LIGHTMAPS_PER_SURFACE, si->lmScales[0].Elements);
	}
}

static void
BindLightmappedSurface(const msurface_t *surf, gl3ShaderInfo_t *shader)
{
	hmm_vec4 scales[MAX_LIGHTMAPS_PER_SURFACE] = {0};
	scales[0] = HMM_Vec4(1.0f, 1.0f, 1.0f, 1.0f);
	for (int i = 0; i < MAX_LIGHTMAPS_PER_SURFACE && surf->styles[i] != 255; ++i)
	{
		const float *rgb = r_newrefdef.lightstyles[surf->styles[i]].rgb;
		scales[i] = HMM_Vec4(rgb[0], rgb[1], rgb[2], 1.0f);
	}

	GL3_BindLightmap(surf->lightmaptexturenum);
	GL3_UseProgram(shader->shaderProgram);
	UpdateLMscales(scales, shader);
}

static void
RenderBrushPoly(entity_t *currententity, msurface_t *surf)
{
	gl3image_t *image = R_TextureAnimation(currententity, surf->texinfo);
	c_brush_polys++;
	GL3_Bind(image->texnum);

	if (surf->flags & SURF_DRAWTURB)
	{
		GL3_EmitWaterPolys(surf);
	}
	else if (surf->texinfo->flags & SURF_FLOWING)
	{
		BindLightmappedSurface(surf, &gl3state.si3DlmFlow);
		GL3_DrawGLFlowingPoly(surf);
	}
	else
	{
		BindLightmappedSurface(surf, &gl3state.si3Dlm);
		GL3_DrawGLPoly(surf);
	}
}

/* Each texture chain or inline model is consumed in its original order.
 * Keep only the ranges of consecutive visible fans with identical draw state. */
typedef struct
{
	const msurface_t *first;
	GLuint lights;
	int count, triangles;
	GLint offsets[WORLD_BATCH_FANS];
	GLsizei counts[WORLD_BATCH_FANS];
} world_batch_t;

static world_batch_t *
BeginWorldBatch(void)
{
	/* World chains and inline models are drawn serially. No allocation or
	 * clearing of the range arrays is needed between models or views. */
	static world_batch_t batch;
	if (!world_vbo || !gl3config.multiDrawArrays ||
		!gl3_static_world->value || !gl3_batch_world->value)
		return NULL;
	batch.count = 0;
	return &batch;
}

static void
FlushWorldBatch(world_batch_t *batch)
{
	if (!batch || !batch->count) return;
	GL3_Bind(batch->first->texinfo->image->texnum);
	BindLightmappedSurface(batch->first, &gl3state.si3Dlm);
	GL3_BindVAO(world_vao);
	glVertexAttribI4ui(GL3_ATTRIB_LIGHTFLAGS, batch->lights, 0, 0, 0);
	if (batch->count == 1)
	{
		PP_DrawArrays(GL_TRIANGLE_FAN, batch->offsets[0], batch->counts[0]);
	}
	else
	{
		gl3config.multiDrawArrays(GL_TRIANGLE_FAN, batch->offsets, batch->counts, batch->count);
		PP_RENDER_COUNT(draws, 1); /* One GL submission, still one fan per surface. */
	}
	PP_RENDER_COUNT(world_triangles, batch->triangles);
	c_brush_polys += batch->count;
	batch->count = 0;
}

static void
SubmitBrushSurface(world_batch_t *batch, entity_t *entity, msurface_t *surf, GLuint lights)
{
	const glpoly_t *poly = surf->polys;
	const mtexinfo_t *tex = surf->texinfo;
	if (!batch || !poly->static_cached || poly->numverts < 3 || tex->next ||
		(surf->flags & (SURF_DRAWTURB | SURF_DRAWSKY)) ||
		(tex->flags & (SURF_FLOWING | SURF_WARP | SURF_SKY | SURF_TRANS33 | SURF_TRANS66)))
	{
		FlushWorldBatch(batch);
		SetLightFlags(surf, lights);
		RenderBrushPoly(entity, surf);
		return;
	}

	if (batch->count && (batch->count == WORLD_BATCH_FANS || batch->lights != lights ||
		batch->first->texinfo->image != tex->image ||
		batch->first->lightmaptexturenum != surf->lightmaptexturenum ||
		memcmp(batch->first->styles, surf->styles, sizeof(surf->styles))))
		FlushWorldBatch(batch);

	if (!batch->count)
	{
		batch->first = surf;
		batch->lights = lights;
		batch->triangles = 0;
	}
	batch->offsets[batch->count] = poly->static_first;
	batch->counts[batch->count] = poly->numverts;
	batch->triangles += poly->numverts - 2;
	++batch->count;
}

/*
 * Draw water surfaces and windows.
 * The BSP tree is waled front to back, so unwinding the chain
 * of alpha_surfaces will draw back to front, giving proper ordering.
 */
void
GL3_DrawAlphaSurfaces(void)
{
	msurface_t *s;

	/* go back to the world matrix */
	gl3state.uni3DData.transModelMat4 = gl3_identityMat4;
	GL3_UpdateUBO3D();

	glEnable(GL_BLEND);

	for (s = gl3_alpha_surfaces; s != NULL; s = s->texturechain)
	{
		GL3_Bind(s->texinfo->image->texnum);
		c_brush_polys++;
		float alpha = 1.0f;
		if (s->texinfo->flags & SURF_TRANS33)
		{
			alpha = 0.333f;
		}
		else if (s->texinfo->flags & SURF_TRANS66)
		{
			alpha = 0.666f;
		}
		if(alpha != gl3state.uni3DData.alpha)
		{
			gl3state.uni3DData.alpha = alpha;
			GL3_UpdateUBO3D();
		}

		if (s->flags & SURF_DRAWTURB)
		{
			GL3_EmitWaterPolys(s);
		}
		else if (s->texinfo->flags & SURF_FLOWING)
		{
			GL3_UseProgram(gl3state.si3DtransFlow.shaderProgram);
			GL3_DrawGLFlowingPoly(s);
		}
		else
		{
			GL3_UseProgram(gl3state.si3Dtrans.shaderProgram);
			GL3_DrawGLPoly(s);
		}
	}

	gl3state.uni3DData.alpha = 1.0f;
	GL3_UpdateUBO3D();

	glDisable(GL_BLEND);

	gl3_alpha_surfaces = NULL;
}

static void
DrawTextureChains(entity_t *currententity)
{
	int i;
	msurface_t *s;
	gl3image_t *image;

	world_batch_t *batch = BeginWorldBatch();
	c_visible_textures = 0;

	for (i = 0, image = gl3textures; i < numgl3textures; i++, image++)
	{
		if (!image->registration_sequence)
		{
			continue;
		}

		s = image->texturechain;

		if (!s)
		{
			continue;
		}

		c_visible_textures++;

		for (; s; s = s->texturechain)
			SubmitBrushSurface(batch, currententity, s, WorldLightFlags(s));
		FlushWorldBatch(batch);
		image->texturechain = NULL;
	}
}

static void
DrawInlineBModel(entity_t *currententity, gl3model_t *currentmodel)
{
	int i, k;
	cplane_t *pplane;
	float dot;
	msurface_t *psurf;
	dlight_t *lt;

	/* Never carry queued draws across transforms or the blending pass. */
	world_batch_t *batch = (currententity->flags & RF_TRANSLUCENT) ? NULL : BeginWorldBatch();

	/* calculate dynamic lighting for bmodel */
	lt = r_newrefdef.dlights;

	for (k = 0; k < r_newrefdef.num_dlights; k++, lt++)
	{
		R_MarkLights(lt, 1 << k, currentmodel->nodes + currentmodel->firstnode,
			r_dlightframecount, GL3_MarkSurfaceLights);
	}

	psurf = &currentmodel->surfaces[currentmodel->firstmodelsurface];

	if (currententity->flags & RF_TRANSLUCENT)
	{
		glEnable(GL_BLEND);
		/* TODO: should I care about the 0.25 part? we'll just set alpha to 0.33 or 0.66 depending on surface flag..
		glColor4f(1, 1, 1, 0.25);
		R_TexEnv(GL_MODULATE);
		*/
	}

	/* draw texture */
	for (i = 0; i < currentmodel->nummodelsurfaces; i++, psurf++)
	{
		/* find which side of the node we are on */
		pplane = psurf->plane;

		dot = DotProduct(modelorg, pplane->normal) - pplane->dist;

		/* draw the polygon */
		if (((psurf->flags & SURF_PLANEBACK) && (dot < -BACKFACE_EPSILON)) ||
			(!(psurf->flags & SURF_PLANEBACK) && (dot > BACKFACE_EPSILON)))
		{
			if (psurf->texinfo->flags & (SURF_TRANS33 | SURF_TRANS66))
			{
				/* add to the translucent chain */
				psurf->texturechain = gl3_alpha_surfaces;
				gl3_alpha_surfaces = psurf;
			}
			else
			{
				/* Inline surfaces use the full light mask in this pass. */
				SubmitBrushSurface(batch, currententity, psurf, ~0u);
			}
		}
	}

	FlushWorldBatch(batch);
	if (currententity->flags & RF_TRANSLUCENT)
	{
		glDisable(GL_BLEND);
	}
}

void
GL3_DrawBrushModel(entity_t *e, gl3model_t *currentmodel)
{
	vec3_t mins, maxs;
	int i;
	qboolean rotated;

	if (currentmodel->nummodelsurfaces == 0)
	{
		return;
	}

	gl3state.currenttexture = -1;

	if (e->angles[0] || e->angles[1] || e->angles[2])
	{
		rotated = true;

		for (i = 0; i < 3; i++)
		{
			mins[i] = e->origin[i] - currentmodel->radius;
			maxs[i] = e->origin[i] + currentmodel->radius;
		}
	}
	else
	{
		rotated = false;
		VectorAdd(e->origin, currentmodel->mins, mins);
		VectorAdd(e->origin, currentmodel->maxs, maxs);
	}

	if (r_cull->value && R_CullBox(mins, maxs, frustum))
	{
		return;
	}

	if (gl_zfix->value)
	{
		glEnable(GL_POLYGON_OFFSET_FILL);
	}

	VectorSubtract(r_newrefdef.vieworg, e->origin, modelorg);

	if (rotated)
	{
		vec3_t temp;
		vec3_t forward, right, up;

		VectorCopy(modelorg, temp);
		AngleVectors(e->angles, forward, right, up);
		modelorg[0] = DotProduct(temp, forward);
		modelorg[1] = -DotProduct(temp, right);
		modelorg[2] = DotProduct(temp, up);
	}



	//glPushMatrix();
	hmm_mat4 oldMat = gl3state.uni3DData.transModelMat4;

	e->angles[0] = -e->angles[0];
	e->angles[2] = -e->angles[2];
	GL3_RotateForEntity(e);
	e->angles[0] = -e->angles[0];
	e->angles[2] = -e->angles[2];

	DrawInlineBModel(e, currentmodel);

	// glPopMatrix();
	gl3state.uni3DData.transModelMat4 = oldMat;
	GL3_UpdateUBO3D();

	if (gl_zfix->value)
	{
		glDisable(GL_POLYGON_OFFSET_FILL);
	}
}

static void
RecursiveWorldNode(entity_t *currententity, mnode_t *node)
{
	int c, side, sidebit;
	cplane_t *plane;
	msurface_t *surf, **mark;
	mleaf_t *pleaf;
	float dot;
	gl3image_t *image;

	if (node->contents == CONTENTS_SOLID)
	{
		return; /* solid */
	}

	if (node->visframe != gl3_visframecount)
	{
		return;
	}

	if (r_cull->value && R_CullBox(node->minmaxs, node->minmaxs + 3, frustum))
	{
		return;
	}

	/* if a leaf node, draw stuff */
	if (node->contents != CONTENTS_NODE)
	{
		pleaf = (mleaf_t *)node;

		/* check for door connected areas */
		// check for door connected areas
		if (!R_AreaVisible(r_newrefdef.areabits, pleaf))
			return;	// not visible

		mark = pleaf->firstmarksurface;
		c = pleaf->nummarksurfaces;

		if (c)
		{
			do
			{
				(*mark)->visframe = gl3_framecount;
				mark++;
			}
			while (--c);
		}

		return;
	}

	/* node is just a decision point, so go down the apropriate
	   sides find which side of the node we are on */
	plane = node->plane;

	switch (plane->type)
	{
		case PLANE_X:
			dot = modelorg[0] - plane->dist;
			break;
		case PLANE_Y:
			dot = modelorg[1] - plane->dist;
			break;
		case PLANE_Z:
			dot = modelorg[2] - plane->dist;
			break;
		default:
			dot = DotProduct(modelorg, plane->normal) - plane->dist;
			break;
	}

	if (dot >= 0)
	{
		side = 0;
		sidebit = 0;
	}
	else
	{
		side = 1;
		sidebit = SURF_PLANEBACK;
	}

	/* recurse down the children, front side first */
	RecursiveWorldNode(currententity, node->children[side]);

	/* draw stuff */
	for (c = node->numsurfaces,
		 surf = gl3_worldmodel->surfaces + node->firstsurface;
		 c; c--, surf++)
	{
		if (surf->visframe != gl3_framecount)
		{
			continue;
		}

		if ((surf->flags & SURF_PLANEBACK) != sidebit)
		{
			continue; /* wrong side */
		}

		if (r_cull->value && !(surf->texinfo->flags & SURF_SKY) &&
		    R_CullBox(surf->mins, surf->maxs, frustum))
		{
			continue;
		}

		if (surf->texinfo->flags & SURF_SKY)
		{
			/* just adds to visible sky bounds */
			GL3_AddSkySurface(surf);
		}
		else if (surf->texinfo->flags & (SURF_TRANS33 | SURF_TRANS66))
		{
			/* add to the translucent chain */
			surf->texturechain = gl3_alpha_surfaces;
			gl3_alpha_surfaces = surf;
			gl3_alpha_surfaces->texinfo->image = R_TextureAnimation(currententity, surf->texinfo);
		}
		else
		{
			/* Add visible polygons to the texture sorted chain. */
			image = R_TextureAnimation(currententity, surf->texinfo);
			surf->texturechain = image->texturechain;
			image->texturechain = surf;
		}
	}

	/* recurse down the back side */
	RecursiveWorldNode(currententity, node->children[!side]);
}

void
GL3_DrawWorld(void)
{
	entity_t ent;

	if (!r_drawworld->value)
	{
		return;
	}

	if (r_newrefdef.rdflags & RDF_NOWORLDMODEL)
	{
		return;
	}

	VectorCopy(r_newrefdef.vieworg, modelorg);

	/* auto cycle the world frame for texture animation */
	memset(&ent, 0, sizeof(ent));
	ent.frame = (int)(r_newrefdef.time * 2);

	gl3state.currenttexture = -1;

	GL3_ClearSkyBox();
	RecursiveWorldNode(&ent, gl3_worldmodel->nodes);
	DrawTextureChains(&ent);
	GL3_DrawSkyBox();
	DrawTriangleOutlines();
}

/*
 * Mark the leaves and nodes that are
 * in the PVS for the current cluster
 */
void
GL3_MarkLeaves(void)
{
	const byte *vis;
	YQ2_ALIGNAS_TYPE(int) byte fatvis[MAX_MAP_LEAFS / 8];
	mnode_t *node;
	int i, c;
	mleaf_t *leaf;
	int cluster;
	if (!r_viscache) r_viscache = ri.Cvar_Get("r_viscache", "1", 0);

	if ((gl3_oldviewcluster == gl3_viewcluster) &&
		(gl3_oldviewcluster2 == gl3_viewcluster2) &&
		!r_novis->value && !previous_allvisible &&
		(gl3_viewcluster != -1))
	{
		PP_PERF(pvs_hits, 1);
		return;
	}

	/* development aid to let you run around
	   and see exactly where the pvs ends */
	if (r_lockpvs->value)
	{
		return;
	}

	gl3_visframecount++;
	gl3_oldviewcluster = gl3_viewcluster;
	gl3_oldviewcluster2 = gl3_viewcluster2;
	previous_allvisible = r_novis->value || (gl3_viewcluster == -1) || !gl3_worldmodel->vis;
	if (!previous_allvisible && r_viscache->value &&
		PP_RestoreVisibility(&visibility_cache, gl3_viewcluster, gl3_viewcluster2, gl3_visframecount))
	{
		PP_PERF(pvs_hits, 1);
		return;
	}
	PP_PERF(pvs_builds, 1);

	if (r_novis->value || (gl3_viewcluster == -1) || !gl3_worldmodel->vis)
	{
		/* mark everything */
		for (i = 0; i < gl3_worldmodel->numleafs; i++)
		{
			gl3_worldmodel->leafs[i].visframe = gl3_visframecount;
		}

		for (i = 0; i < gl3_worldmodel->numnodes; i++)
		{
			gl3_worldmodel->nodes[i].visframe = gl3_visframecount;
		}

		return;
	}

	vis = GL3_Mod_ClusterPVS(gl3_viewcluster, gl3_worldmodel);

	/* may have to combine two clusters because of solid water boundaries */
	if (gl3_viewcluster2 != gl3_viewcluster)
	{
		memcpy(fatvis, vis, (gl3_worldmodel->numleafs + 7) / 8);
		vis = GL3_Mod_ClusterPVS(gl3_viewcluster2, gl3_worldmodel);
		c = (gl3_worldmodel->numleafs + 31) / 32;

		for (i = 0; i < c; i++)
		{
			((int *)fatvis)[i] |= ((int *)vis)[i];
		}

		vis = fatvis;
	}

	for (i = 0, leaf = gl3_worldmodel->leafs;
		 i < gl3_worldmodel->numleafs;
		 i++, leaf++)
	{
		cluster = leaf->cluster;

		if (cluster == -1)
		{
			continue;
		}

		if (vis[cluster >> 3] & (1 << (cluster & 7)))
		{
			node = (mnode_t *)leaf;

			do
			{
				if (node->visframe == gl3_visframecount)
				{
					break;
				}

				node->visframe = gl3_visframecount;
				node = node->parent;
			}
			while (node);
		}
	}
	if (r_viscache->value)
		PP_SaveVisibility(&visibility_cache, gl3_viewcluster, gl3_viewcluster2,
			gl3_worldmodel->nodes, gl3_worldmodel->numnodes, gl3_worldmodel->leafs, gl3_worldmodel->numleafs, gl3_visframecount);
}

