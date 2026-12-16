/*
 * The route graph each map learns from play (header: bot_graph.h).
 *
 * Recording: every player who is not a spectator is followed at 10 Hz. Where
 * one stands on the ground, the nearest node on the same floor is reused, or a
 * new node is made once it has covered GRAPH_SPACING since the last. Walking
 * from one node to another adds a directed edge: a drop or a jump is never
 * assumed to work backwards. A move made while being hit (knockback), through
 * a teleporter, after a respawn or that takes too long teaches nothing.
 * Edges walked by a bot are proven; edges learned from people are unproven
 * until a bot walks them, cost more, and go at their first clean failure.
 * A proven edge that fails is rested for a while, and only removed after it
 * fails again in separate rest windows, so two bots meeting on a beam do not
 * delete a good route.
 *
 * The graph is saved per map at a level change or shutdown, into the write
 * directory, with the BSP checksum the engine publishes as sv_mapchecksum: an
 * edited map starts over instead of trusting paths through new walls.
 */
#include "header/local.h"
#include "header/bot_graph.h"
#include <ctype.h>

/* ------------------------------------------------------------------------
 * The graph
 * ---------------------------------------------------------------------- */

/* Keeps the `max` nearest in order: adds (index, d) unless it is farther than
 * all of a full list. Returns the new count. */
static int
Graph_Nearest(int *index, float *distance, int count, int max, int i, float d)
{
	if (count == max && d >= distance[max - 1])
		return count;
	int at = count < max ? count++ : max - 1;
	while (at > 0 && distance[at - 1] > d)
	{
		index[at] = index[at - 1];
		distance[at] = distance[at - 1];
		at--;
	}
	index[at] = i;
	distance[at] = d;
	return count;
}

void
Graph_Clear(bot_graph_t *g)
{
	g->node_count = g->edge_count = 0;
	for (int i = 0; i < GRAPH_MAX_NODES; i++)
		g->first_out[i] = -1;
	g->dirty = false;
}

/* The node a stand at p belongs to: within the merge box, then the nearest
 * one a player can walk to on the same floor. Only nodes inside the box are
 * swept, so the cost stays small however big the graph gets. */
int
Graph_FindNear(const bot_graph_t *g, const vec3_t p, graph_walkable_t walkable)
{
	int candidates[16], count = 0;
	float distances[16];

	for (int i = 0; i < g->node_count; i++)
	{
		const float *o = g->nodes[i].origin;
		float dx = o[0] - p[0], dy = o[1] - p[1], dz = o[2] - p[2];
		if (fabsf(dx) > GRAPH_MERGE_XY || fabsf(dy) > GRAPH_MERGE_XY || fabsf(dz) > GRAPH_MERGE_Z)
			continue;
		float d = dx * dx + dy * dy;
		if (d > GRAPH_MERGE_XY * GRAPH_MERGE_XY)
			continue;
		count = Graph_Nearest(candidates, distances, count, 16, i, d);
	}
	for (int i = 0; i < count; i++)
	{
		if (!walkable || walkable(g->nodes[candidates[i]].origin, p))
			return candidates[i];
	}
	return -1;
}

int
Graph_AddNode(bot_graph_t *g, const vec3_t p, qboolean seed)
{
	if (g->node_count >= GRAPH_MAX_NODES)
		return -1;
	graph_node_t *n = &g->nodes[g->node_count];
	VectorCopy(p, n->origin);
	n->seed = seed;
	g->first_out[g->node_count] = -1;
	g->dirty = true;
	return g->node_count++;
}

graph_edge_t *
Graph_FindEdge(bot_graph_t *g, int from, int to)
{
	if (from < 0 || from >= g->node_count)
		return NULL;
	for (int e = g->first_out[from]; e >= 0; e = g->next_out[e])
	{
		if (g->edges[e].from == from && g->edges[e].to == to)
			return &g->edges[e];
	}
	return NULL;
}

static graph_edge_t *
Graph_NewEdge(bot_graph_t *g, int from, int to)
{
	int index = -1;
	if (g->edge_count < GRAPH_MAX_EDGES)
		index = g->edge_count++;
	else
	{
		/* reuse a removed edge's slot */
		for (int i = 0; i < g->edge_count && index < 0; i++)
		{
			if (g->edges[i].from < 0)
				index = i;
		}
		if (index < 0)
			return NULL;
		/* unlink it from the list it was left in */
		for (int n = 0; n < g->node_count; n++)
		{
			short *link = &g->first_out[n];
			while (*link >= 0 && *link != index)
				link = &g->next_out[*link];
			if (*link == index)
			{
				*link = g->next_out[index];
				break;
			}
		}
	}
	graph_edge_t *e = &g->edges[index];
	memset(e, 0, sizeof(*e));
	e->from = (short)from;
	e->to = (short)to;
	g->next_out[index] = g->first_out[from];
	g->first_out[from] = (short)index;
	return e;
}

/* Someone walked from one node to the next. */
graph_edge_t *
Graph_Walked(bot_graph_t *g, int from, int to, int kind, float seconds, qboolean bot)
{
	if (from < 0 || to < 0 || from == to || from >= g->node_count || to >= g->node_count)
		return NULL;
	graph_edge_t *e = Graph_FindEdge(g, from, to);
	if (!e)
	{
		if (!(e = Graph_NewEdge(g, from, to)))
			return NULL;
		e->kind = (unsigned char)kind;
		e->cost = seconds;
	}
	else if (seconds < e->cost)
		e->cost = seconds;
	if (kind > e->kind)
		e->kind = (unsigned char)kind;
	if (bot)
	{
		e->flags |= GRAPH_PROVEN;
		e->fail_windows = 0;
		e->disabled_until = 0;
	}
	g->dirty = true;
	return e;
}

/* Links a node both ways to its nearest neighbours on the same open floor, as
 * unproven walks: separate trails across one room join up, and a link that
 * turns out wrong goes at its first clean failure. Drops, jumps and ladders
 * are never inferred; they need a real walk. Returns the links added. */
int
Graph_Link(bot_graph_t *g, int node, graph_walkable_t walkable)
{
	int near[8], count = 0, added = 0;
	float distance[8];
	const float *p = g->nodes[node].origin;

	for (int i = 0; i < g->node_count; i++)
	{
		const float *o = g->nodes[i].origin;
		float dx = o[0] - p[0], dy = o[1] - p[1];
		if (i == node || fabsf(dx) > GRAPH_LINK || fabsf(dy) > GRAPH_LINK || fabsf(o[2] - p[2]) > GRAPH_MERGE_Z)
			continue;
		float d = hypotf(dx, dy);
		if (d > GRAPH_LINK)
			continue;
		count = Graph_Nearest(near, distance, count, 8, i, d);
	}
	for (int i = 0; i < count; i++)
	{
		qboolean out = !Graph_FindEdge(g, node, near[i]), back = !Graph_FindEdge(g, near[i], node);
		if ((!out && !back) || !walkable(p, g->nodes[near[i]].origin) || !walkable(g->nodes[near[i]].origin, p))
			continue;
		float seconds = distance[i] / 300.0f;
		if (out && Graph_Walked(g, node, near[i], GRAPH_WALK, seconds, false))
			added++;
		if (back && Graph_Walked(g, near[i], node, GRAPH_WALK, seconds, false))
			added++;
	}
	return added;
}

static void
Graph_Remove(bot_graph_t *g, graph_edge_t *e)
{
	e->from = -1;
	g->dirty = true;
}

/* A bot could not get along an edge. Clean means nobody was in its way. */
void
Graph_Failed(bot_graph_t *g, graph_edge_t *e, float now, qboolean clean)
{
	if (!e || e->from < 0)
		return;
	if (!(e->flags & GRAPH_PROVEN))
	{
		/* a person's trick a bot cannot copy: gone at once */
		if (clean)
			Graph_Remove(g, e);
		else
			e->disabled_until = now + 10;
		return;
	}
	if (!e->last_fail || now - e->last_fail > 45)
		e->fail_windows++;
	e->last_fail = now;
	e->disabled_until = now + 30;
	if (e->fail_windows >= 3)
		Graph_Remove(g, e);
	g->dirty = true;
}

/* Shortest route from any start to any exit, each with its own extra cost.
 * Dijkstra: the graph is small enough that a full pass costs microseconds.
 * Returns the node count (start first) or 0. */
int
Graph_Path(const bot_graph_t *g, const int *starts, const float *start_costs, int start_count,
	const int *exits, const float *exit_costs, int exit_count, float now, int *path, int max,
	const vec3_t climb)
{
	static float cost[GRAPH_MAX_NODES];
	static short previous[GRAPH_MAX_NODES];
	static short heap[GRAPH_MAX_EDGES + GRAPH_MAX_NODES];
	static float heap_cost[GRAPH_MAX_EDGES + GRAPH_MAX_NODES];
	static unsigned char done[GRAPH_MAX_NODES];
	int heap_count = 0;

	for (int i = 0; i < g->node_count; i++)
	{
		cost[i] = 1e30f;
		previous[i] = -1;
		done[i] = 0;
	}
#define PUSH(node, c) do { \
		int at_ = heap_count++; \
		while (at_ > 0 && heap_cost[(at_ - 1) / 2] > (c)) { \
			heap[at_] = heap[(at_ - 1) / 2]; heap_cost[at_] = heap_cost[(at_ - 1) / 2]; at_ = (at_ - 1) / 2; } \
		heap[at_] = (short)(node); heap_cost[at_] = (c); } while (0)
	for (int i = 0; i < start_count; i++)
	{
		if (starts[i] >= 0 && start_costs[i] < cost[starts[i]])
		{
			cost[starts[i]] = start_costs[i];
			PUSH(starts[i], start_costs[i]);
		}
	}
	while (heap_count)
	{
		int node = heap[0];
		float c = heap_cost[0];
		/* pop */
		heap_count--;
		{
			short last = heap[heap_count];
			float last_cost = heap_cost[heap_count];
			int at = 0;
			for (;;)
			{
				int child = 2 * at + 1;
				if (child >= heap_count)
					break;
				if (child + 1 < heap_count && heap_cost[child + 1] < heap_cost[child])
					child++;
				if (heap_cost[child] >= last_cost)
					break;
				heap[at] = heap[child];
				heap_cost[at] = heap_cost[child];
				at = child;
			}
			heap[at] = last;
			heap_cost[at] = last_cost;
		}
		if (done[node] || c > cost[node])
			continue;
		done[node] = 1;
		for (int e = g->first_out[node]; e >= 0; e = g->next_out[e])
		{
			const graph_edge_t *edge = &g->edges[e];
			if (edge->from != node || edge->disabled_until > now)
				continue;
			float next = c + edge->cost * ((edge->flags & GRAPH_PROVEN) ? 1.0f : 1.5f) + 0.05f;
			if (next < cost[edge->to] && heap_count < (int)ARRLEN(heap))
			{
				cost[edge->to] = next;
				previous[edge->to] = (short)node;
				PUSH(edge->to, next);
			}
		}
	}
#undef PUSH
	int best = -1;
	float best_cost = 1e30f;
	for (int i = 0; i < exit_count; i++)
	{
		if (exits[i] >= 0 && cost[exits[i]] + exit_costs[i] < best_cost)
		{
			best = exits[i];
			best_cost = cost[exits[i]] + exit_costs[i];
		}
	}
	/* A map can have a known way down and only part of the way back up.
	 * Follow real, directed links to a higher floor, then let local movement
	 * search for the missing part. Never reverse a drop or invent a link. */
	if (best < 0 && climb && start_count && starts[0] >= 0)
	{
		float start_z = g->nodes[starts[0]].origin[2];
		for (int i = 0; i < g->node_count; ++i)
		{
			const float *p = g->nodes[i].origin;
			if (!done[i] || p[2] < start_z + 80 || p[2] > climb[2] + 40)
				continue;
			float remaining = hypotf(climb[0] - p[0], climb[1] - p[1]) +
				4 * fabsf(climb[2] - p[2]);
			float score = remaining + 20 * cost[i];
			if (score < best_cost)
			{
				best = i;
				best_cost = score;
			}
		}
	}
	if (best < 0)
		return 0;
	int length = 0;
	for (int n = best; n >= 0; n = previous[n])
		length++;
	if (length > max)
		return 0;
	for (int n = best, at = length - 1; n >= 0; n = previous[n], at--)
		path[at] = n;
	return length;
}

int
Graph_Live(const bot_graph_t *g, int *proven)
{
	int live = 0;
	*proven = 0;
	for (int i = 0; i < g->edge_count; i++)
	{
		if (g->edges[i].from >= 0)
		{
			live++;
			*proven += (g->edges[i].flags & GRAPH_PROVEN) != 0;
		}
	}
	return live;
}

/* File: header, then the nodes, then the live edges. Little-endian fields
 * written one by one, so the layout never depends on struct padding. */
#define GRAPH_MAGIC 0x564e5050 /* "PPNV" */
#define GRAPH_VERSION 1

static void
Put32(FILE *f, unsigned v)
{
	unsigned char b[4] = {v & 255, (v >> 8) & 255, (v >> 16) & 255, (v >> 24) & 255};
	fwrite(b, 1, 4, f);
}

static qboolean
Get32(FILE *f, unsigned *v)
{
	unsigned char b[4];
	if (fread(b, 1, 4, f) != 4)
		return false;
	*v = b[0] | (b[1] << 8) | ((unsigned)b[2] << 16) | ((unsigned)b[3] << 24);
	return true;
}

static void
PutFloat(FILE *f, float x)
{
	unsigned v;
	memcpy(&v, &x, 4);
	Put32(f, v);
}

static qboolean
GetFloat(FILE *f, float *x)
{
	unsigned v;
	if (!Get32(f, &v))
		return false;
	memcpy(x, &v, 4);
	return isfinite(*x);
}

qboolean
Graph_Save(const bot_graph_t *g, const char *file, const char *checksum)
{
	char temp[MAX_OSPATH + 8];
	int proven, live = Graph_Live(g, &proven);
	Com_sprintf(temp, sizeof(temp), "%s.tmp", file);
	FILE *f = fopen(temp, "wb");
	if (!f)
		return false;
	Put32(f, GRAPH_MAGIC);
	Put32(f, GRAPH_VERSION);
	Put32(f, (unsigned)strtoul(checksum, NULL, 10));
	Put32(f, (unsigned)g->node_count);
	Put32(f, (unsigned)live);
	for (int i = 0; i < g->node_count; i++)
	{
		for (int k = 0; k < 3; k++)
			PutFloat(f, g->nodes[i].origin[k]);
		Put32(f, g->nodes[i].seed);
	}
	for (int i = 0; i < g->edge_count; i++)
	{
		const graph_edge_t *e = &g->edges[i];
		if (e->from < 0)
			continue;
		Put32(f, (unsigned)e->from | ((unsigned)e->to << 16));
		Put32(f, e->kind | (e->flags << 8) | (e->fail_windows << 16));
		PutFloat(f, e->cost);
	}
	int failed = ferror(f);
	if (fclose(f) != 0 || failed || !Q_ReplaceFile(temp, file))
	{
		remove(temp);
		return false;
	}
	return true;
}

qboolean
Graph_Load(bot_graph_t *g, const char *file, const char *checksum)
{
	unsigned magic, version, sum, nodes, edges;
	FILE *f = fopen(file, "rb");
	Graph_Clear(g);
	if (!f)
		return false;
	qboolean ok = Get32(f, &magic) && magic == GRAPH_MAGIC && Get32(f, &version) && version == GRAPH_VERSION &&
		Get32(f, &sum) && sum == (unsigned)strtoul(checksum, NULL, 10) &&
		Get32(f, &nodes) && nodes <= GRAPH_MAX_NODES && Get32(f, &edges) && edges <= GRAPH_MAX_EDGES;
	for (unsigned i = 0; ok && i < nodes; i++)
	{
		vec3_t p;
		unsigned seed;
		ok = GetFloat(f, &p[0]) && GetFloat(f, &p[1]) && GetFloat(f, &p[2]) && Get32(f, &seed);
		if (ok)
			Graph_AddNode(g, p, seed != 0);
	}
	for (unsigned i = 0; ok && i < edges; i++)
	{
		unsigned ends, bits;
		float cost;
		if (!Get32(f, &ends) || !Get32(f, &bits) || !GetFloat(f, &cost))
		{
			ok = false;
			break;
		}
		int from = ends & 0xffff, to = ends >> 16;
		if (from >= g->node_count || to >= g->node_count || from == to || cost < 0)
		{
			ok = false;
			break;
		}
		graph_edge_t *e = Graph_NewEdge(g, from, to);
		if (!e)
		{
			ok = false;
			break;
		}
		e->kind = bits & 255;
		e->flags = (bits >> 8) & 255;
		e->fail_windows = (bits >> 16) & 255;
		e->cost = cost;
	}
	fclose(f);
	if (!ok)
		Graph_Clear(g);
	g->dirty = false;
	return ok;
}

/* ------------------------------------------------------------------------
 * The game's side: one graph for the current map, a recorder per player
 * ---------------------------------------------------------------------- */

typedef struct
{
	int last; /* node it last stood at, or -1 */
	float since; /* when it left that node */
	int kind; /* hardest move since */
	qboolean disturbed; /* hit, pushed or teleported since */
	vec3_t sample; /* origin at the previous sample */
	qboolean alive;
} graph_recorder_t;

static bot_graph_t graph;
static graph_recorder_t recorders[MAX_CLIENTS];
static char graph_map[MAX_QPATH], graph_sum[32];
static int seeded; /* 0 none, 1 map entities, 2 high ground too */
static cvar_t *bot_graph;
static int asked, no_start, no_exit, no_path, found;

static const vec3_t player_mins = {-16, -16, -24}, player_maxs = {16, 16, 32};
/* The map only: the graph is about the level's shape, and a player standing on
   a node would otherwise block every sweep that starts there. */
#define GRAPH_MASK (MASK_PLAYERSOLID & ~CONTENTS_MONSTER)

/* One floor from a to b: a player-sized box sweeps clear a step above both, and
 * the ground is under it all along (no gap or ledge between). */
static qboolean
Walkable(const vec3_t a, const vec3_t b)
{
	vec3_t start, end, mins, maxs;
	VectorCopy(player_mins, mins);
	VectorCopy(player_maxs, maxs);
	if (fabsf(a[2] - b[2]) > 24)
		return false;
	VectorCopy(a, start);
	VectorCopy(b, end);
	start[2] += 18;
	end[2] += 18;
	trace_t tr = gi.trace(start, mins, maxs, end, NULL, GRAPH_MASK);
	if (tr.startsolid || tr.allsolid || tr.fraction < 1)
		return false;
	float length = hypotf(b[0] - a[0], b[1] - a[1]);
	int samples = 1 + (int)(length / 48);
	for (int i = 1; i <= samples; i++)
	{
		float t = (float)i / (samples + 1);
		vec3_t point, below;
		for (int k = 0; k < 3; k++)
			point[k] = a[k] + t * (b[k] - a[k]);
		VectorCopy(point, below);
		point[2] += 18;
		below[2] -= 48; /* a step down is fine, a drop is not */
		vec3_t small_mins = {-8, -8, -24}, small_maxs = {8, 8, 32};
		trace_t floor = gi.trace(point, small_mins, small_maxs, below, NULL, GRAPH_MASK);
		if (floor.startsolid || floor.fraction == 1 || floor.plane.normal[2] < 0.7f)
			return false;
	}
	return true;
}

static const char *
Graph_File(char *path, size_t size, const char *map)
{
	cvar_t *dir = gi.cvar("fs_writedir", "", CVAR_NOSET);
	char safe[MAX_QPATH];
	Q_strlcpy(safe, map, sizeof(safe));
	for (char *c = safe; *c; c++)
	{
		if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-')
			*c = '_';
	}
	Com_sprintf(path, size, "%s%sbotnav-%s.dat", dir->string, *dir->string ? "/" : "", safe);
	return path;
}

static void
Graph_SaveCurrent(void)
{
	char path[MAX_OSPATH];
	if (!graph_map[0] || !graph_sum[0] || !graph.dirty || !bot_graph || !bot_graph->value)
		return;
	if (Graph_Save(&graph, Graph_File(path, sizeof(path), graph_map), graph_sum))
	{
		int proven, live = Graph_Live(&graph, &proven);
		gi.dprintf("bot_graph saved map=%s nodes=%d edges=%d proven=%d (routes asked %d: found %d, no start %d, "
			"no exit %d, no path %d)\n", graph_map, graph.node_count, live, proven, asked, found, no_start, no_exit, no_path);
		graph.dirty = false;
	}
	else
		gi.dprintf("bot_graph: could not save %s\n", path);
}

/* At each map start, before `level` is reset (so not from level.mapname):
 * keep what the last map learned, then load this one's. */
void
BotGraph_LevelStart(const char *map)
{
	char path[MAX_OSPATH];
	bot_graph = gi.cvar("bot_graph", "1", 0);
	Graph_SaveCurrent();
	Graph_Clear(&graph);
	memset(recorders, 0, sizeof(recorders));
	for (int i = 0; i < MAX_CLIENTS; i++)
		recorders[i].last = -1;
	seeded = 0;
	asked = no_start = no_exit = no_path = found = 0;
	Q_strlcpy(graph_map, map, sizeof(graph_map));
	/* An engine without sv_mapchecksum: learn this session, never save or load. */
	Q_strlcpy(graph_sum, gi.cvar("sv_mapchecksum", "", 0)->string, sizeof(graph_sum));
	if (!graph_sum[0] || !deathmatch->value)
		return;
	if (Graph_Load(&graph, Graph_File(path, sizeof(path), graph_map), graph_sum))
	{
		int proven, live = Graph_Live(&graph, &proven);
		gi.dprintf("bot_graph loaded map=%s nodes=%d edges=%d proven=%d\n", graph_map, graph.node_count, live, proven);
	}
}

void
BotGraph_Shutdown(void)
{
	Graph_SaveCurrent();
}

void
BotGraph_Disturbed(edict_t *ent)
{
	int slot = (int)(ent - g_edicts) - 1;
	if (slot >= 0 && slot < MAX_CLIENTS)
		recorders[slot].disturbed = true;
}

/* A stand on the floor under p, at player height, or false. */
static qboolean
Graph_Floor(const vec3_t p, vec3_t out)
{
	vec3_t start, end, mins, maxs;
	VectorCopy(player_mins, mins);
	VectorCopy(player_maxs, maxs);
	VectorCopy(p, start);
	start[2] += 8;
	VectorCopy(p, end);
	end[2] -= 96;
	trace_t tr = gi.trace(start, mins, maxs, end, NULL, GRAPH_MASK);
	if (tr.startsolid || tr.allsolid || tr.fraction == 1 || tr.plane.normal[2] < 0.7f)
		return false;
	VectorCopy(tr.endpos, out);
	return true;
}

static void
Graph_Seed(qboolean high_ground)
{
	for (int i = game.maxclients + 1; i < globals.num_edicts; i++)
	{
		edict_t *e = &g_edicts[i];
		vec3_t stand;
		if (!e->inuse || !e->classname)
			continue;
		qboolean wanted = high_ground ? !strcmp(e->classname, "bot_zone") :
			(e->item && e->solid == SOLID_TRIGGER) || !strcmp(e->classname, "info_player_deathmatch") ||
			!strcmp(e->classname, "misc_teleporter_dest") || !strcmp(e->classname, "info_bot_vantage");
		if (!wanted || !Graph_Floor(e->s.origin, stand))
			continue;
		if (Graph_FindNear(&graph, stand, Walkable) < 0)
		{
			int node = Graph_AddNode(&graph, stand, true);
			if (node >= 0)
				Graph_Link(&graph, node, Walkable);
		}
	}
}

static int
Graph_Kind(const edict_t *ent, const graph_recorder_t *r)
{
	if (ent->client->ps.pmove.pm_flags & PMF_ON_LADDER)
		return GRAPH_LADDER;
	if (ent->waterlevel >= 2)
		return GRAPH_SWIM;
	if (!ent->groundentity)
		return ent->s.origin[2] > r->sample[2] ? GRAPH_JUMP : (r->kind == GRAPH_JUMP ? GRAPH_JUMP : GRAPH_FALL);
	return GRAPH_WALK;
}

static void
Graph_Record(edict_t *ent, graph_recorder_t *r)
{
	qboolean bot = (ent->svflags & SVF_BOT) != 0;
	vec3_t moved;
	VectorSubtract(ent->s.origin, r->sample, moved);
	/* respawned or teleported: what came before is not a walk */
	if (!r->alive || VectorLength(moved) > 160 || ent->s.event == EV_PLAYER_TELEPORT)
	{
		r->last = -1;
		r->alive = true;
		r->disturbed = false;
	}
	VectorCopy(ent->s.origin, r->sample);
	int kind = Graph_Kind(ent, r);
	if (kind > r->kind)
		r->kind = kind;
	if (kind != GRAPH_WALK || ent->waterlevel >= 2 || !ent->groundentity || ent->groundentity->client)
		return;

	int here = Graph_FindNear(&graph, ent->s.origin, Walkable);
	if (here >= 0 && here == r->last)
		return;
	if (here < 0)
	{
		if (r->last >= 0)
		{
			const float *o = graph.nodes[r->last].origin;
			if (hypotf(o[0] - ent->s.origin[0], o[1] - ent->s.origin[1]) < GRAPH_SPACING &&
				fabsf(o[2] - ent->s.origin[2]) <= GRAPH_MERGE_Z)
				return;
		}
		/* a stand on real floor, not a wall someone with sticky boots is on */
		vec3_t floor;
		if (!Graph_Floor(ent->s.origin, floor) || fabsf(floor[2] - ent->s.origin[2]) > 4)
			return;
		here = Graph_AddNode(&graph, ent->s.origin, false);
		if (here < 0)
			return;
		Graph_Link(&graph, here, Walkable);
	}
	/* Hook, sticky boots and parachute reach places nobody else can: from a
	   player who has one, only plain walks are learned. */
	qboolean tricks = DM_HasPerk(ent, PERK_GRAPPLING_HOOK) || DM_HasPerk(ent, PERK_STICKY_BOOTS) ||
		DM_HasPerk(ent, PERK_PARACHUTE);
	if (r->last >= 0 && !r->disturbed && level.time - r->since <= 8 && !(tricks && r->kind != GRAPH_WALK))
		Graph_Walked(&graph, r->last, here, r->kind, level.time - r->since, bot);
	r->last = here;
	r->since = level.time;
	r->kind = GRAPH_WALK;
	r->disturbed = false;
}

void
BotGraph_Frame(void)
{
	if (!bot_graph || !bot_graph->value || !deathmatch->value || !g_step_frame || level.intermissiontime)
		return;
	if (seeded < 1 && level.time >= 0.5f)
	{
		Graph_Seed(false);
		seeded = 1;
	}
	if (seeded < 2 && level.time >= 12)
	{
		Graph_Seed(true);
		seeded = 2;
	}
	for (int i = 0; i < game.maxclients; i++)
	{
		edict_t *ent = &g_edicts[i + 1];
		graph_recorder_t *r = &recorders[i];
		if (!ent->inuse || !ent->client || ent->deadflag || ent->health <= 0 ||
			ent->movetype == MOVETYPE_NOCLIP || ent->client->resp.spectator || (ent->svflags & SVF_NOCLIENT))
		{
			r->alive = false;
			continue;
		}
		Graph_Record(ent, r);
	}
}

const float *
BotGraph_Node(int node)
{
	return node >= 0 && node < graph.node_count ? graph.nodes[node].origin : NULL;
}

/* Nodes a player at p can walk to (or, reverse, from), nearest first, with
 * the walk's cost in seconds. */
static int
Graph_Reach(const vec3_t p, qboolean to_p, int *nodes, float *costs, int max)
{
	int count = 0;
	float distance[64];
	int found[64], found_count = 0;
	for (int i = 0; i < graph.node_count; i++)
	{
		const float *o = graph.nodes[i].origin;
		float dx = o[0] - p[0], dy = o[1] - p[1];
		if (fabsf(dx) > GRAPH_REACH || fabsf(dy) > GRAPH_REACH || fabsf(o[2] - p[2]) > 24)
			continue;
		float d = hypotf(dx, dy);
		if (d > GRAPH_REACH)
			continue;
		found_count = Graph_Nearest(found, distance, found_count, 64, i, d);
	}
	/* sweep at most the 16 nearest */
	for (int i = 0; i < found_count && i < 16 && count < max; i++)
	{
		const float *o = graph.nodes[found[i]].origin;
		if (to_p ? Walkable(o, p) : Walkable(p, o))
		{
			nodes[count] = found[i];
			costs[count++] = distance[i] / 300.0f;
		}
	}
	return count;
}

/* A route of node indices from a player at `from` to a stand near `goal`, or 0. */
int
BotGraph_Route(const vec3_t from, const vec3_t goal, int *path, int max, qboolean objective)
{
	int starts[6], exits[6];
	float start_costs[6], exit_costs[6];
	if (!bot_graph || !bot_graph->value || graph.node_count < 4)
		return 0;
	asked++;
	int start_count = Graph_Reach(from, false, starts, start_costs, 6);
	if (!start_count)
	{
		no_start++;
		return 0;
	}
	int exit_count = Graph_Reach(goal, true, exits, exit_costs, 6);
	const float *climb = objective && goal[2] - from[2] >= 120 ? goal : NULL;
	if (!exit_count && !climb)
	{
		no_exit++;
		return 0;
	}
	int length = Graph_Path(&graph, starts, start_costs, start_count, exits, exit_costs, exit_count, level.time, path, max, climb);
	if (length)
		found++;
	else
		no_path++;
	return length;
}

void
BotGraph_HopFailed(int from, int to, qboolean clean)
{
	Graph_Failed(&graph, Graph_FindEdge(&graph, from, to), level.time, clean);
}

void
BotGraph_Report(void)
{
	int proven, live = Graph_Live(&graph, &proven), seeds = 0;
	for (int i = 0; i < graph.node_count; i++)
		seeds += graph.nodes[i].seed;
	gi.dprintf("bot_graph map=%s nodes=%d (seeds %d) edges=%d proven=%d unproven=%d checksum=%s\n",
		graph_map, graph.node_count, seeds, live, proven, live - proven, graph_sum[0] ? graph_sum : "(none: not saved)");
	gi.dprintf("bot_graph lookups this map: %d (routes %d, no start %d, no exit %d, no path %d)\n",
		asked, found, no_start, no_exit, no_path);
}
