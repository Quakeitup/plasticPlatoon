/* Compiled brush-marker loading and solid-world containment. GPL-2.0-or-later. */
#include "../../src/client/refresh/ref_shared.h"
#include <assert.h>
#include <stddef.h>

void Com_Printf(const char *fmt, ...) { (void)fmt; }

typedef struct
{
	dheader_t header;
	dmodel_t models[2];
	char entities[256];
} fixture_t;

static void
Load(fixture_t *file, const char *entities, const mnode_t *nodes)
{
	Q_strlcpy(file->entities, entities, sizeof(file->entities));
	file->header.lumps[LUMP_ENTITIES] = (lump_t){offsetof(fixture_t, entities), (int)strlen(entities) + 1};
	Mod_LoadOccluders((const byte *)file, &file->header, sizeof(*file), nodes, 2);
}

int main(void)
{
	Swap_Init();
	fixture_t file = {0};
	const char marker[] = "{\n\"classname\" \"func_occluder\"\n\"model\" \"*1\"\n}\n";
	const char offset[] = "{\n\"origin\" \"30 0 0\"\n\"model\" \"*1\"\n\"classname\" \"func_occluder\"\n}\n";
	file.header.lumps[LUMP_MODELS] = (lump_t){offsetof(fixture_t, models), sizeof(file.models)};
	file.models[1].headnode = LittleLong(1);
	for (unsigned i = 0; i < 3; ++i)
	{
		file.models[1].mins[i] = LittleFloat(11);
		file.models[1].maxs[i] = LittleFloat(25);
	}
	mnode_t solid = {.contents = CONTENTS_SOLID}, empty = {.contents = 0};
	cplane_t split = {.normal = {1, 0, 0}, .dist = 10, .type = 0};
	mnode_t nodes[2] = {
		{.contents = CONTENTS_NODE, .plane = &split, .children = {&solid, &empty}},
		{.contents = CONTENTS_NODE, .plane = &split, .children = {&solid, &empty}}
	};
	Load(&file, marker, nodes);
	assert(pp_map_occluder_count == 1 && pp_map_occluders[0].mins[0] == 12);
	Load(&file, offset, nodes);
	assert(pp_map_occluder_count == 1 && pp_map_occluders[0].maxs[0] == 54);
	Load(&file, "{ \"model\" \"*123\" \"classname\" \"func_occluder\" }", nodes);
	assert(!pp_map_occluder_count);
	Load(&file, "{ \"model\" \"*1\" \"classname\" \"func_wall\" }", nodes);
	assert(!pp_map_occluder_count);
	/* Reject a marker which spans world air, or whose own hull has a hole. */
	cplane_t crossing = {.normal = {1, 0, 0}, .dist = 20, .type = 0};
	nodes[0].plane = &crossing;
	Load(&file, marker, nodes);
	assert(!pp_map_occluder_count);
	nodes[0].plane = &split;
	nodes[1].plane = &crossing;
	Load(&file, marker, nodes);
	assert(!pp_map_occluder_count);
	nodes[1].plane = &split;
	solid.contents = CONTENTS_SOLID | CONTENTS_TRANSLUCENT;
	Load(&file, marker, nodes);
	assert(!pp_map_occluder_count);
	solid.contents = CONTENTS_SOLID;
	Load(&file, marker, nodes);
	assert(pp_map_occluder_count == 1);
	Mod_LoadOccluders((const byte *)&file, &file.header, sizeof(file.header), nodes, 2);
	assert(!pp_map_occluder_count);
	puts("PASS model occluder loading, map changes, origins, malformed indices, partial and transparent cover");
}
