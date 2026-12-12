/*
 * Copyright (C) 1997-2001 Id Software, Inc.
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
 * The models file format
 *
 * =======================================================================
 */

#include "../ref_shared.h"

/*
=================
Mod_LoadAliasModel/Mod_LoadMD2
=================
*/
void *
Mod_LoadMD2 (const char *mod_name, const void *buffer, int modfilelen,
	vec3_t mins, vec3_t maxs, struct image_s **skins, findimage_t find_image,
	modtype_t *type)
{
	dmdl_t		*pinmodel, *pheader;
	dtriangle_t	*pintri, *pouttri;
	dstvert_t	*pinst, *poutst;
	int		*pincmd, *poutcmd;
	void	*extradata;
	int		version;
	int		ofs_end;
	int		i, j;

	pinmodel = (dmdl_t *)buffer;

	version = LittleLong (pinmodel->version);
	if (version != ALIAS_VERSION)
	{
		Com_Printf("%s: %s has wrong version number (%i should be %i)",
				__func__, mod_name, version, ALIAS_VERSION);
		return NULL;
	}

	ofs_end = LittleLong(pinmodel->ofs_end);
	if (ofs_end < 0 || ofs_end > modfilelen)
	{
		Com_Printf("%s: model %s file size(%d) too small, should be %d",
				__func__, mod_name, modfilelen, ofs_end);
		return NULL;
	}

	extradata = Hunk_Begin(modfilelen);
	pheader = Hunk_Alloc(ofs_end);

	// byte swap the header fields and sanity check
	for (i=0 ; i<sizeof(dmdl_t)/sizeof(int) ; i++)
		((int *)pheader)[i] = LittleLong (((int *)buffer)[i]);

	if (pheader->skinheight > MAX_LBM_HEIGHT)
	{
		Com_Printf("%s: model %s has a skin taller than %d",
				__func__, mod_name, MAX_LBM_HEIGHT);
		return NULL;
	}

	if (pheader->num_xyz <= 0)
	{
		Com_Printf("%s: model %s has no vertices",
				__func__, mod_name);
		return NULL;
	}

	if (pheader->num_xyz > MAX_VERTS)
	{
		Com_Printf("%s: model %s has too many vertices",
				__func__, mod_name);
		return NULL;
	}

	if (pheader->num_st <= 0)
	{
		Com_Printf("%s: model %s has no st vertices",
				__func__, mod_name);
		return NULL;
	}

	if (pheader->num_tris <= 0)
	{
		Com_Printf("%s: model %s has no triangles",
				__func__, mod_name);
		return NULL;
	}

	if (pheader->num_frames <= 0)
	{
		Com_Printf("%s: model %s has no frames",
				__func__, mod_name);
		return NULL;
	}

	if (pheader->num_skins > MAX_MD2SKINS)
	{
		Com_Printf("%s has too many skins (%i > %i), "
				"extra sprites will be ignored\n",
				mod_name, pheader->num_skins, MAX_MD2SKINS);
		pheader->num_skins = MAX_MD2SKINS;
	}

	//
	// load base s and t vertices (not used in gl version)
	//
	pinst = (dstvert_t *) ((byte *)pinmodel + pheader->ofs_st);
	poutst = (dstvert_t *) ((byte *)pheader + pheader->ofs_st);

	for (i=0 ; i<pheader->num_st ; i++)
	{
		poutst[i].s = LittleShort (pinst[i].s);
		poutst[i].t = LittleShort (pinst[i].t);
	}

	//
	// load triangle lists
	//
	pintri = (dtriangle_t *) ((byte *)pinmodel + pheader->ofs_tris);
	pouttri = (dtriangle_t *) ((byte *)pheader + pheader->ofs_tris);

	for (i=0 ; i<pheader->num_tris ; i++)
	{
		for (j=0 ; j<3 ; j++)
		{
			pouttri[i].index_xyz[j] = LittleShort (pintri[i].index_xyz[j]);
			pouttri[i].index_st[j] = LittleShort (pintri[i].index_st[j]);
		}
	}

	//
	// load the frames
	//
	for (i=0 ; i<pheader->num_frames ; i++)
	{
		daliasframe_t		*pinframe, *poutframe;

		pinframe = (daliasframe_t *) ((byte *)pinmodel
			+ pheader->ofs_frames + i * pheader->framesize);
		poutframe = (daliasframe_t *) ((byte *)pheader
			+ pheader->ofs_frames + i * pheader->framesize);

		memcpy (poutframe->name, pinframe->name, sizeof(poutframe->name));
		for (j=0 ; j<3 ; j++)
		{
			poutframe->scale[j] = LittleFloat (pinframe->scale[j]);
			poutframe->translate[j] = LittleFloat (pinframe->translate[j]);
		}
		// verts are all 8 bit, so no swapping needed
		memcpy (poutframe->verts, pinframe->verts,
			pheader->num_xyz*sizeof(dtrivertx_t));
	}

	//
	// load the glcmds
	//
	pincmd = (int *) ((byte *)pinmodel + pheader->ofs_glcmds);
	poutcmd = (int *) ((byte *)pheader + pheader->ofs_glcmds);
	for (i=0; i < pheader->num_glcmds; i++)
	{
		poutcmd[i] = LittleLong (pincmd[i]);
	}

	if (poutcmd[pheader->num_glcmds-1] != 0)
	{
		Com_Printf("%s: Entity %s has possible last element issues with %d verts.\n",
			__func__, mod_name, poutcmd[pheader->num_glcmds-1]);
	}

	// register all skins
	memcpy ((char *)pheader + pheader->ofs_skins, (char *)pinmodel + pheader->ofs_skins,
		pheader->num_skins*MAX_SKINNAME);
	for (i=0 ; i<pheader->num_skins ; i++)
	{
		skins[i] = find_image((char *)pheader + pheader->ofs_skins + i*MAX_SKINNAME,
			it_skin);
	}

	*type = mod_alias;

	mins[0] = -32;
	mins[1] = -32;
	mins[2] = -32;
	maxs[0] = 32;
	maxs[1] = 32;
	maxs[2] = 32;

	return extradata;
}

/*
==============================================================================

SPRITE MODELS

==============================================================================
*/

/*
=================
Mod_GenerateSP2FromImage

Auto-generate SP2 sprite data from a PNG/TGA/PCX image file.
This allows using image files directly as sprites without manually creating .sp2 files.
The caller must provide image dimensions since image_s is opaque here.
=================
*/
void *
Mod_GenerateSP2FromImage(const char *mod_name, struct image_s **skins,
	findimage_t find_image, modtype_t *type, int *out_size,
	int img_width, int img_height)
{
	dsprite_t *sprout;
	void *extradata;
	struct image_s *img;
	int sprite_size;

	/* Load the image */
	img = find_image(mod_name, it_sprite);
	if (!img)
	{
		Com_Printf("Mod_GenerateSP2FromImage: Could not load image %s\n", mod_name);
		return NULL;
	}

	/* Allocate SP2 structure for single frame */
	sprite_size = sizeof(dsprite_t);
	extradata = Hunk_Begin(sprite_size + 64);
	sprout = Hunk_Alloc(sprite_size);

	/* Fill in SP2 header */
	sprout->ident = IDSPRITEHEADER;
	sprout->version = SPRITE_VERSION;
	sprout->numframes = 1;

	/* Fill in frame data - use provided dimensions or defaults */
	sprout->frames[0].width = img_width > 0 ? img_width : 64;
	sprout->frames[0].height = img_height > 0 ? img_height : 64;
	sprout->frames[0].origin_x = sprout->frames[0].width / 2;  /* Center origin */
	sprout->frames[0].origin_y = sprout->frames[0].height / 2;
	Q_strlcpy(sprout->frames[0].name, mod_name, MAX_SKINNAME);

	/* Store the loaded image */
	skins[0] = img;

	*type = mod_sprite;
	*out_size = sprite_size;

	return extradata;
}

/*
=================
Mod_LoadSP2

support for .sp2 sprites
=================
*/
void *
Mod_LoadSP2 (const char *mod_name, const void *buffer, int modfilelen,
	struct image_s **skins, findimage_t find_image, modtype_t *type)
{
	dsprite_t *sprin, *sprout;
	void	*extradata;
	int i;

	sprin = (dsprite_t *)buffer;
	extradata = Hunk_Begin(modfilelen);
	sprout = Hunk_Alloc(modfilelen);

	sprout->ident = LittleLong(sprin->ident);
	sprout->version = LittleLong(sprin->version);
	sprout->numframes = LittleLong(sprin->numframes);

	if (sprout->version != SPRITE_VERSION)
	{
		Com_Printf("%s has wrong version number (%i should be %i)",
				mod_name, sprout->version, SPRITE_VERSION);
		return NULL;
	}

	if (sprout->numframes > MAX_MD2SKINS)
	{
		Com_Printf("%s has too many frames (%i > %i), "
				"extra frames will be ignored\n",
				mod_name, sprout->numframes, MAX_MD2SKINS);
		sprout->numframes = MAX_MD2SKINS;
	}

	/* byte swap everything */
	for (i = 0; i < sprout->numframes; i++)
	{
		sprout->frames[i].width = LittleLong(sprin->frames[i].width);
		sprout->frames[i].height = LittleLong(sprin->frames[i].height);
		sprout->frames[i].origin_x = LittleLong(sprin->frames[i].origin_x);
		sprout->frames[i].origin_y = LittleLong(sprin->frames[i].origin_y);
		memcpy(sprout->frames[i].name, sprin->frames[i].name, MAX_SKINNAME);

		skins[i] = find_image((char *)sprout->frames[i].name, it_sprite);
	}

	*type = mod_sprite;

	return extradata;
}

/*
=================
Mod_ReLoad

Reload images in SP2/MD2 (mark registration_sequence)
=================
*/
int
Mod_ReLoadSkins(struct image_s **skins, findimage_t find_image, void *extradata,
	modtype_t type)
{
	if (type == mod_sprite)
	{
		dsprite_t	*sprout;
		int	i;

		sprout = (dsprite_t *)extradata;
		for (i=0; i < sprout->numframes; i++)
		{
			skins[i] = find_image(sprout->frames[i].name, it_sprite);
		}
		return sprout->numframes;
	}
	else if (type == mod_alias)
	{
		dmdl_t *pheader;
		int	i;

		pheader = (dmdl_t *)extradata;
		for (i=0; i < pheader->num_skins; i++)
		{
			skins[i] = find_image ((char *)pheader + pheader->ofs_skins + i*MAX_SKINNAME, it_skin);
		}
		return  pheader->num_frames;
	}
	/* Unknow format, no images associated with it */
	return 0;
}

/*
=================
Mod_SetParent
=================
*/
static void
Mod_SetParent(mnode_t *node, mnode_t *parent)
{
	node->parent = parent;
	if (node->contents != CONTENTS_NODE)
	{
		return;
	}

	Mod_SetParent (node->children[0], node);
	Mod_SetParent (node->children[1], node);
}

/*
=================
Mod_NumberLeafs
=================
*/
static void
Mod_NumberLeafs(mleaf_t *leafs, mnode_t *node, int *r_leaftovis, int *r_vistoleaf,
	int *numvisleafs)
{
	if (node->contents != CONTENTS_NODE)
	{
		mleaf_t *leaf;
		int leafnum;

		leaf = (mleaf_t *)node;
		leafnum = leaf - leafs;
		if (leaf->contents & CONTENTS_SOLID)
		{
			return;
		}

		r_leaftovis[leafnum] = *numvisleafs;
		r_vistoleaf[*numvisleafs] = leafnum;
		(*numvisleafs) ++;
		return;
	}

	Mod_NumberLeafs(leafs, node->children[0], r_leaftovis, r_vistoleaf,
		numvisleafs);
	Mod_NumberLeafs(leafs, node->children[1], r_leaftovis, r_vistoleaf,
		numvisleafs);
}

/*
=================
Mod_LoadNodes
=================
*/
void
Mod_LoadNodes(const char *name, cplane_t *planes, int numplanes, mleaf_t *leafs,
	int numleafs, mnode_t **nodes, int *numnodes, const byte *mod_base,
	const lump_t *l)
{
	int	r_leaftovis[MAX_MAP_LEAFS], r_vistoleaf[MAX_MAP_LEAFS];
	int	i, count, numvisleafs;
	dnode_t	*in;
	mnode_t	*out;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc(count * sizeof(*out));

	*nodes = out;
	*numnodes = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		int j, planenum;

		for (j = 0; j < 3; j++)
		{
			out->minmaxs[j] = LittleShort(in->mins[j]);
			out->minmaxs[3 + j] = LittleShort(in->maxs[j]);
		}

		planenum = LittleLong(in->planenum);
		if (planenum  < 0 || planenum >= numplanes)
		{
			Com_Error(ERR_DROP, "%s: Incorrect %d < %d planenum.",
					__func__, planenum, numplanes);
		}
		out->plane = planes + planenum;

		out->firstsurface = LittleShort(in->firstface);
		out->numsurfaces = LittleShort(in->numfaces);
		out->contents = CONTENTS_NODE; /* differentiate from leafs */

		for (j = 0; j < 2; j++)
		{
			int leafnum;

			leafnum = LittleLong(in->children[j]);

			if (leafnum >= 0)
			{
				if (leafnum  < 0 || leafnum >= *numnodes)
				{
					Com_Error(ERR_DROP, "%s: Incorrect %d nodenum as leaf.",
							__func__, leafnum);
				}

				out->children[j] = *nodes + leafnum;
			}
			else
			{
				leafnum = -1 - leafnum;
				if (leafnum  < 0 || leafnum >= numleafs)
				{
					Com_Error(ERR_DROP, "%s: Incorrect %d leafnum.",
							__func__, leafnum);
				}

				out->children[j] = (mnode_t *)(leafs + leafnum);
			}
		}
	}

	Mod_SetParent(*nodes, NULL); /* sets nodes and leafs */

	numvisleafs = 0;
	Mod_NumberLeafs (leafs, *nodes, r_leaftovis, r_vistoleaf, &numvisleafs);
}

/*
=================
Mod_LoadVisibility
=================
*/
void
Mod_LoadVisibility (dvis_t **vis, const byte *mod_base, const lump_t *l)
{
	dvis_t	*out;
	int	i;

	if (!l->filelen)
	{
		*vis = NULL;
		return;
	}

	out = Hunk_Alloc(l->filelen);
	*vis = out;
	memcpy(out, mod_base + l->fileofs, l->filelen);

	out->numclusters = LittleLong(out->numclusters);

	for (i = 0; i < out->numclusters; i++)
	{
		out->bitofs[i][0] = LittleLong(out->bitofs[i][0]);
		out->bitofs[i][1] = LittleLong(out->bitofs[i][1]);
	}
}

/*
=================
Mod_LoadVertexes

extra for skybox
=================
*/
void
Mod_LoadVertexes(const char *name, mvertex_t **vertexes, int *numvertexes,
	const byte *mod_base, const lump_t *l, int extra)
{
	dvertex_t	*in;
	mvertex_t	*out;
	int	i, count;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra)*sizeof(*out));

	/*
	 * FIXME: Recheck with soft render
	 * Fix for the problem where the games dumped core
	 * when changing levels.
	 */
	memset(out, 0, (count + extra) * sizeof(*out));

	*vertexes = out;
	*numvertexes = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->position[0] = LittleFloat(in->point[0]);
		out->position[1] = LittleFloat(in->point[1]);
		out->position[2] = LittleFloat(in->point[2]);
	}
}

/*
=================
Mod_LoadLighting
=================
*/
void
Mod_LoadLighting(byte **lightdata, const byte *mod_base, const lump_t *l)
{
	int	size;

	if (!l->filelen)
	{
		*lightdata = NULL;
		return;
	}

	size = l->filelen;
	*lightdata = Hunk_Alloc(size);
	memcpy(*lightdata, mod_base + l->fileofs, size);
}

/*
=================
Mod_LoadTexinfo

extra for skybox in soft render
=================
*/
void
Mod_LoadTexinfo(const char *name, mtexinfo_t **texinfo, int *numtexinfo,
	const byte *mod_base, const lump_t *l, findimage_t find_image,
	struct image_s *notexture, int extra)
{
	texinfo_t *in;
	mtexinfo_t *out, *step;
	int 	i, count;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra)*sizeof(*out));

	*texinfo = out;
	*numtexinfo = count;

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		struct image_s *image;
		int j, next;

		for (j = 0; j < 4; j++)
		{
			out->vecs[0][j] = LittleFloat(in->vecs[0][j]);
			out->vecs[1][j] = LittleFloat(in->vecs[1][j]);
		}

		out->flags = LittleLong (in->flags);

		next = LittleLong (in->nexttexinfo);
		if (next > 0)
		{
			out->next = *texinfo + next;
		}
		else
		{
			/*
			 * Fix for the problem where the game
			 * domed core when loading a new level.
			 */
			out->next = NULL;
		}

		image = GetTexImage(in->texture, find_image);
		if (!image)
		{
			Com_Printf("%s: Couldn't load %s\n",
				__func__, in->texture);
			image = notexture;
		}

		out->image = image;
	}

	// count animation frames
	for (i=0 ; i<count ; i++)
	{
		out = (*texinfo) + i;
		out->numframes = 1;
		for (step = out->next ; step && step != out ; step=step->next)
		{
			out->numframes++;
		}
	}
}

/*
=================
Mod_LoadEdges

extra is used for skybox, which adds 6 surfaces
=================
*/
void
Mod_LoadEdges(const char *name, medge_t **edges, int *numedges,
	const byte *mod_base, const lump_t *l, int extra)
{
	dedge_t *in;
	medge_t *out;
	int 	i, count;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra) * sizeof(*out));

	*edges = out;
	*numedges = count;

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		out->v[0] = (unsigned short)LittleShort(in->v[0]);
		out->v[1] = (unsigned short)LittleShort(in->v[1]);
	}
}

/*
=================
Mod_LoadPlanes

extra is used for skybox, which adds 6 surfaces
=================
*/
void
Mod_LoadPlanes(const char *name, cplane_t **planes, int *numplanes,
	const byte *mod_base, const lump_t *l, int extra)
{
	int i;
	cplane_t	*out;
	dplane_t 	*in;
	int			count;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	// FIXME: why double of count
	out = Hunk_Alloc((count * 2 + extra) * sizeof(*out));

	*planes = out;
	*numplanes = count;

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		int bits, j;

		bits = 0;
		for (j=0 ; j<3 ; j++)
		{
			out->normal[j] = LittleFloat (in->normal[j]);
			if (out->normal[j] < 0)
				bits |= 1<<j;
		}

		out->dist = LittleFloat (in->dist);
		out->type = LittleLong (in->type);
		out->signbits = bits;
	}
}

/*
=================
Mod_LoadSurfedges
=================
*/
void
Mod_LoadSurfedges(const char *name, int **surfedges, int *numsurfedges,
	const byte *mod_base, const lump_t *l, int extra)
{
	int		i, count;
	int		*in, *out;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra)*sizeof(*out));	// extra for skybox

	*surfedges = out;
	*numsurfedges = count;

	for ( i=0 ; i<count ; i++)
		out[i] = LittleLong (in[i]);
}

/*
=================
Mod_LoadSurfedges

calculate the size that Hunk_Alloc(), called by Mod_Load*() from Mod_LoadBrushModel(),
will use (=> includes its padding), so we'll know how big the hunk needs to be
extra is used for skybox, which adds 6 surfaces
=================
*/
int
Mod_CalcLumpHunkSize(const lump_t *l, int inSize, int outSize, int extra)
{
	if (l->filelen % inSize)
	{
		// Mod_Load*() will error out on this because of "funny size"
		// don't error out here because in Mod_Load*() it can print the functionname
		// (=> tells us what kind of lump) before shutting down the game
		return 0;
	}

	int count = l->filelen / inSize + extra;
	int size = count * outSize;

	// round to cacheline, like Hunk_Alloc() does
	size = (size + 31) & ~31;
	return size;
}

/*
===============
Mod_PointInLeaf
===============
*/
mleaf_t *
Mod_PointInLeaf(const vec3_t p, mnode_t *node)
{
	if (!node)
	{
		Com_Error(ERR_DROP, "%s: bad node.", __func__);
		return NULL;
	}

	while (1)
	{
		float d;
		cplane_t *plane;

		if (node->contents != CONTENTS_NODE)
		{
			return (mleaf_t *)node;
		}

		plane = node->plane;
		d = DotProduct(p, plane->normal) - plane->dist;

		if (d > 0)
		{
			node = node->children[0];
		}
		else
		{
			node = node->children[1];
		}
	}

	return NULL; /* never reached */
}

pp_occluder_box_t pp_map_occluders[PP_MAX_OCCLUDERS];
unsigned pp_map_occluder_count;

/* Run only at map load. Reject a box that crosses into any non-solid leaf.
 * Split the bounds at axial nodes to avoid testing irrelevant sibling leaves. */
static qboolean
Mod_SolidOccluderBox(const mnode_t *node, pp_occluder_box_t box, unsigned depth)
{
	if (node->contents != CONTENTS_NODE)
		return (node->contents & (CONTENTS_SOLID | CONTENTS_WINDOW | CONTENTS_TRANSLUCENT)) == CONTENTS_SOLID;
	if (depth >= 128) return false;
	const cplane_t *plane = node->plane;
	int sides = BOX_ON_PLANE_SIDE(box.mins, box.maxs, plane);
	if (sides & 1)
	{
		pp_occluder_box_t front = box;
		if (sides == 3 && plane->type < 3) front.mins[plane->type] = plane->dist;
		if (!Mod_SolidOccluderBox(node->children[0], front, depth + 1)) return false;
	}
	if (sides & 2)
	{
		if (sides == 3 && plane->type < 3) box.maxs[plane->type] = plane->dist;
		return Mod_SolidOccluderBox(node->children[1], box, depth + 1);
	}
	return sides == 1;
}

static void
Mod_AddOccluder(const dmodel_t *model, const vec3_t origin, const mnode_t *nodes, int num_nodes, int world_head)
{
	int head = LittleLong(model->headnode);
	if (head < 0 || head >= num_nodes) return;
	pp_occluder_box_t box;
	for (int i = 0; i < 3; ++i)
	{
		box.mins[i] = LittleFloat(model->mins[i]) + 1;
		box.maxs[i] = LittleFloat(model->maxs[i]) - 1;
		if (!isfinite(box.mins[i]) || !isfinite(box.maxs[i]) || box.mins[i] >= box.maxs[i]) return;
	}
	/* Never fill the empty parts of a sloped brush, compound wall or doorway
	 * with its bounding box. Also require real fixed world cover at the marker. */
	if (!Mod_SolidOccluderBox(nodes + head, box, 0)) return;
	VectorAdd(box.mins, origin, box.mins);
	VectorAdd(box.maxs, origin, box.maxs);
	if (Mod_SolidOccluderBox(nodes + world_head, box, 0))
		pp_map_occluders[pp_map_occluder_count++] = box;
}

void
Mod_LoadOccluders(const byte *file, const dheader_t *header, int length, const mnode_t *nodes, int num_nodes)
{
	const lump_t *ents = &header->lumps[LUMP_ENTITIES], *models = &header->lumps[LUMP_MODELS];
	pp_map_occluder_count = 0;
	if (ents->filelen < 1 || ents->filelen > MAX_MAP_ENTSTRING || ents->fileofs < 0 ||
		ents->fileofs > length - ents->filelen || models->filelen <= (int)sizeof(dmodel_t) ||
		models->filelen % sizeof(dmodel_t) || models->fileofs < 0 ||
		models->fileofs > length - models->filelen) return;
	const dmodel_t *submodels = (const dmodel_t *)(file + models->fileofs);
	int world_head = LittleLong(submodels[0].headnode);
	if (world_head < 0 || world_head >= num_nodes) return;
	char *cursor = (char *)file + ents->fileofs;
	const char *end = memchr(cursor, 0, ents->filelen);
	if (!end || !strstr(cursor, "func_occluder")) return;
	unsigned authored = 0;
	while (cursor && cursor < end && !strcmp(COM_Parse(&cursor), "{"))
	{
		long model = 0;
		qboolean marker = false, valid = true;
		vec3_t origin = {0};
		while (cursor && cursor < end)
		{
			char key[MAX_KEY];
			Q_strlcpy(key, COM_Parse(&cursor), sizeof(key));
			if (!strcmp(key, "}")) break;
			if (!cursor || cursor >= end) return;
			const char *value = COM_Parse(&cursor);
			if (!strcmp(key, "classname")) marker = !strcmp(value, "func_occluder");
			else if (!strcmp(key, "model") && value[0] == '*' && value[1] >= '0' && value[1] <= '9')
			{
				char *tail;
				model = strtol(value + 1, &tail, 10);
				if (*tail) model = 0;
			}
			else if (!strcmp(key, "origin") || !strcmp(key, "angles"))
			{
				vec3_t v;
				if (sscanf(value, "%f %f %f", &v[0], &v[1], &v[2]) != 3 ||
					!isfinite(v[0]) || !isfinite(v[1]) || !isfinite(v[2])) valid = false;
				else if (!strcmp(key, "origin")) VectorCopy(v, origin);
				else if (v[0] || v[1] || v[2]) valid = false;
			}
			else if (!strcmp(key, "angle") && atof(value) != 0) valid = false;
		}
		if (!marker) continue;
		++authored;
		if (valid && model > 0 && (size_t)model < models->filelen / sizeof(*submodels) &&
			pp_map_occluder_count < PP_MAX_OCCLUDERS)
			Mod_AddOccluder(submodels + model, origin, nodes, num_nodes, world_head);
	}
	if (authored)
		Com_Printf("Loaded %u of %u authored model occluders.\n", pp_map_occluder_count, authored);
}

/* Build once per model registration, independent of entity and camera state. */
pp_alias_cache_t *
Mod_BuildAliasCache(const dmdl_t *header)
{
	pp_alias_cache_t *cache = calloc(1, sizeof(*cache));
	if (!cache) return NULL;
	cache->num_positions = header->num_xyz;
	cache->topology = PP_BuildAliasTopology((const int *)((const byte *)header + header->ofs_glcmds),
		header->num_glcmds, header->num_xyz);
	if (!cache->topology) { free(cache); return NULL; }
	if (header->num_frames == 1)
	{
		const daliasframe_t *frame = (const daliasframe_t *)((const byte *)header + header->ofs_frames);
		cache->static_xyz = malloc(cache->topology->num_vertices * 3 * sizeof(float));
		if (!cache->static_xyz) { Mod_FreeAliasCache(cache); return NULL; }
		float radius2 = 0;
		for (unsigned i = 0; i < cache->topology->num_vertices; ++i)
		{
			int source = cache->topology->source[i];
			for (int j = 0; j < 3; ++j)
				cache->static_xyz[i*3+j] = frame->translate[j] + frame->scale[j] * frame->verts[source].v[j];
			const float *point = &cache->static_xyz[3*i];
			float distance2 = DotProduct(point, point);
			if (!isfinite(distance2)) radius2 = INFINITY;
			else if (distance2 > radius2) radius2 = distance2;
		}
		if (isfinite(radius2)) cache->occlusion_radius = sqrtf(radius2);
	}
	return cache;
}

/* A pickup seen from a given direction always presents some triangles back to
 * the eye. Keep the original draw order in each subset and all indices at
 * offset zero for shadows, moving meshes and the ordinary fallback. */
static const float pickup_directions[PICKUP_VIEW_SECTORS][2] = {
	{1, 0}, {.70710678f, .70710678f}, {0, 1}, {-.70710678f, .70710678f},
	{-1, 0}, {-.70710678f, -.70710678f}, {0, -1}, {.70710678f, -.70710678f}
};

unsigned short *
Mod_BuildPickupIndices(pp_alias_cache_t *cache, const char *name, unsigned *count, qboolean octants)
{
	const pp_alias_topology_t *mesh = cache->topology;
	*count = mesh->num_indices;
	if (!cache->static_xyz || (strncmp(name, "models/items/", 13) &&
		strncmp(name, "models/weapons/g_", 17))) return NULL;

	if (cache->occlusion_radius <= 0) return NULL;
	unsigned sectors = PICKUP_VIEW_SECTORS + (octants ? PICKUP_VIEW_OCTANTS : 0);
	unsigned short *indices = malloc((sectors + 1) * mesh->num_indices * sizeof(*indices));
	if (!indices) return NULL;
	memcpy(indices, mesh->indices, mesh->num_indices * sizeof(*indices));
	for (unsigned sector = 0; sector < sectors; ++sector)
	{
		pp_alias_range_t *range = &cache->pickup_sectors[sector];
		range->first = *count;
		for (unsigned i = 0; i < mesh->num_indices; i += 3)
		{
			const unsigned short *tri = mesh->indices + i;
			const float *a = cache->static_xyz + 3*tri[0];
			const float *b = cache->static_xyz + 3*tri[1];
			const float *c = cache->static_xyz + 3*tri[2];
			vec3_t ab, ac, normal;
			VectorSubtract(b, a, ab);
			VectorSubtract(c, a, ac);
			CrossProduct(ab, ac, normal);
			/* GL_FRONT is culled. A CCW normal pointing toward the eye
			 * therefore describes a triangle the driver will discard. */
			if (sector < PICKUP_VIEW_SECTORS)
			{
				const float *dir = pickup_directions[sector];
				float dot = normal[0]*dir[0] + normal[1]*dir[1];
				if (dot > 0 && dot*dot > (.61f*.61f)*DotProduct(normal, normal)) continue;
			}
			else
			{
				/* Outside the model on all three axes, every vertex-to-eye
				 * vector has the same signs. If every nonzero component of
				 * the normal agrees, its dot product is strictly positive. */
				unsigned octant = sector - PICKUP_VIEW_SECTORS;
				float x = octant & 1 ? normal[0] : -normal[0];
				float y = octant & 2 ? normal[1] : -normal[1];
				float z = octant & 4 ? normal[2] : -normal[2];
				if (x >= 0 && y >= 0 && z >= 0 && x + y + z > 0) continue;
			}
			memcpy(indices + *count, tri, 3 * sizeof(*indices));
			*count += 3;
		}
		range->count = *count - range->first;
	}
	cache->pickup_min_distance2 = 64 * cache->occlusion_radius * cache->occlusion_radius;
	return indices;
}

pp_alias_range_t
Mod_PickupIndexRange(const pp_alias_cache_t *cache, const entity_t *entity, const vec3_t eye, qboolean octants)
{
	pp_alias_range_t full = {0, cache->topology->num_indices};
	if (!cache->pickup_min_distance2 || entity->angles[PITCH] || entity->angles[ROLL] ||
		(entity->flags & (RF_WEAPONMODEL | RF_DEPTHHACK | RF_TRANSLUCENT | RF_VIEWERMODEL)))
		return full;
	vec3_t delta;
	VectorSubtract(eye, entity->origin, delta);
	float d2 = DotProduct(delta, delta);
	if (!isfinite(d2) || d2 < cache->pickup_min_distance2) return full;
	float yaw = entity->angles[YAW] * (float)(M_PI / 180.0);
	float cs = cosf(yaw), sn = sinf(yaw);
	float x = cs*delta[0] + sn*delta[1], y = cs*delta[1] - sn*delta[0];
	unsigned best = 0;
	float best_dot = x;
	for (unsigned i = 1; i < PICKUP_VIEW_SECTORS; ++i)
	{
		float dot = x*pickup_directions[i][0] + y*pickup_directions[i][1];
		if (dot > best_dot) { best = i; best_dot = dot; }
	}
	/* Within 30 degrees of the sector and at least eight radii away, the
	 * eye direction from any vertex deviates by at most 30 + asin(1/8)
	 * degrees. Its sine is below the conservative .61 threshold above. */
	pp_alias_range_t range = full;
	if (best_dot*best_dot > .75f*d2 && cache->pickup_sectors[best].count)
		range = cache->pickup_sectors[best];
	if (octants)
	{
		/* Keep a one-unit margin for yaw-transform rounding. Empty ranges
		 * also cover models registered without the optional octants. */
		float limit = cache->occlusion_radius + 1.0f;
		if (fabsf(x) > limit && fabsf(y) > limit && fabsf(delta[2]) > limit)
		{
			unsigned octant = (x > 0) | ((y > 0) << 1) | ((delta[2] > 0) << 2);
			pp_alias_range_t candidate = cache->pickup_sectors[PICKUP_VIEW_SECTORS + octant];
			if (candidate.count && candidate.count < range.count) range = candidate;
		}
	}
	return range;
}

void
Mod_FreeAliasCache(pp_alias_cache_t *cache)
{
	if (!cache) return;
	PP_FreeAliasTopology(cache->topology);
	free(cache->static_xyz);
	free(cache->poses[0]); free(cache->poses[1]);
	free(cache);
}

const float *
Mod_FindAliasPose(const pp_alias_cache_t *cache, const pp_alias_pose_key_t *key)
{
	if (!cache) return NULL;
	for (unsigned i = 0; i < 2; ++i)
		if (cache->poses[i] && !memcmp(cache->pose_keys+i, key, sizeof(*key))) return cache->poses[i];
	return NULL;
}

void
Mod_SaveAliasPose(pp_alias_cache_t *cache, const pp_alias_pose_key_t *key, const float *pose)
{
	if (!cache) return;
	unsigned slot = cache->next_pose++ & 1;
	size_t bytes = cache->num_positions * 4 * sizeof(float);
	if (!cache->poses[slot]) cache->poses[slot] = malloc(bytes);
	if (!cache->poses[slot]) return;
	cache->pose_keys[slot] = *key;
	memcpy(cache->poses[slot], pose, bytes);
}
