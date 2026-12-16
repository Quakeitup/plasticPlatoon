/* The bots' learned route graph: directed edges, merging stands on one floor,
 * failure handling for proven and unproven edges, routes, and the saved file.
 * The world is a flat floor with a wall along x = 100 and a ledge (another
 * floor) above z = 100. */
#include "../../src/game/header/local.h"
#include "../../src/game/header/bot_graph.h"
#include <assert.h>
#include <unistd.h>

void Com_DPrintf(const char *format, ...) {}

static bot_graph_t g;

/* Walkable unless it crosses the wall at x = 100 or changes floor. */
static qboolean
Walk(const vec3_t a, const vec3_t b)
{
	if (fabsf(a[2] - b[2]) > 24)
		return false;
	return (a[0] < 100) == (b[0] < 100);
}

static int
Node(float x, float y, float z)
{
	vec3_t p = {x, y, z};
	return Graph_AddNode(&g, p, false);
}

static void
CheckMerge(void)
{
	Graph_Clear(&g);
	int a = Node(0, 0, 24);
	Node(0, 0, 124); /* the ledge right above */
	vec3_t near = {40, 20, 24}, beyond_wall = {130, 0, 24}, above = {0, 10, 124}, far = {200, 0, 24};
	assert(Graph_FindNear(&g, near, Walk) == a);
	assert(Graph_FindNear(&g, above, Walk) == 1); /* the other floor's node, not the one below */
	Graph_Clear(&g);
	Node(80, 0, 24);
	assert(Graph_FindNear(&g, beyond_wall, Walk) < 0); /* within the box, but through the wall */
	assert(Graph_FindNear(&g, far, Walk) < 0);
}

/* Trails side by side across one floor join up both ways; never through a
 * wall, and never to the floor above. */
static void
CheckLink(void)
{
	Graph_Clear(&g);
	int a = Node(0, 0, 24), b = Node(0, 120, 24), c = Node(120, 0, 24), d = Node(20, 20, 124);
	Node(0, 400, 24); /* too far */
	int n = Node(60, 60, 24);
	assert(Graph_Link(&g, n, Walk) == 4);
	assert(Graph_FindEdge(&g, n, a) && Graph_FindEdge(&g, a, n) && Graph_FindEdge(&g, b, n));
	assert(!Graph_FindEdge(&g, n, c) && !Graph_FindEdge(&g, n, d));
	assert(!(Graph_FindEdge(&g, n, a)->flags & GRAPH_PROVEN));
	/* a walked edge keeps its own cost; linking again adds nothing */
	Graph_Walked(&g, a, b, GRAPH_WALK, 0.2f, true);
	assert(Graph_Link(&g, a, Walk) == 1); /* only b -> a was missing */
	assert(Graph_FindEdge(&g, a, b)->cost == 0.2f && Graph_Link(&g, a, Walk) == 0);
}

/* A crowded floor: more neighbours than a node links to, and more stands in
 * the merge box than are checked. Only real nodes, the nearest ones. */
static void
CheckCrowd(void)
{
	Graph_Clear(&g);
	for (int i = 0; i < 40; i++)
		Node(-60 + (i % 8) * 8, -60 + (i / 8) * 8, 24);
	int n = Node(-80, -80, 24);
	assert(Graph_Link(&g, n, Walk) == 16);
	for (int e = g.first_out[n]; e >= 0; e = g.next_out[e])
		assert(g.edges[e].to >= 0 && g.edges[e].to < 40 && g.edges[e].to % 8 < 3 && g.edges[e].to / 8 < 3);
	vec3_t p = {-30, -30, 24};
	int found = Graph_FindNear(&g, p, Walk);
	assert(found >= 0 && found < 40);
}

/* A drop works one way: walking it adds A->B only, and no route goes back up. */
static void
CheckDirected(void)
{
	Graph_Clear(&g);
	int top = Node(0, 0, 124), bottom = Node(150, 0, 24);
	assert(Graph_Walked(&g, top, bottom, GRAPH_FALL, 0.8f, true));
	assert(Graph_FindEdge(&g, top, bottom));
	assert(!Graph_FindEdge(&g, bottom, top));
	int path[8];
	int start[] = {bottom}, exit[] = {top};
	float zero[] = {0};
	assert(Graph_Path(&g, start, zero, 1, exit, zero, 1, 0, path, 8, NULL) == 0);
	assert(Graph_Path(&g, exit, zero, 1, start, zero, 1, 0, path, 8, NULL) == 2);
	assert(path[0] == top && path[1] == bottom);
	/* the faster walk is kept */
	Graph_Walked(&g, top, bottom, GRAPH_FALL, 0.5f, true);
	assert(Graph_FindEdge(&g, top, bottom)->cost == 0.5f);

	/* A higher objective with only a partial way up. Once a complete
	 * route exists it must take precedence over the intermediate floor. */
	int middle = Node(200, 0, 144), high = Node(200, 0, 360);
	int goal[] = {high};
	const float *climb = g.nodes[high].origin;
	Graph_Walked(&g, bottom, middle, GRAPH_LADDER, 1, true);
	assert(!Graph_Path(&g, start, zero, 1, goal, zero, 1, 0, path, 8, NULL));
	assert(Graph_Path(&g, start, zero, 1, goal, zero, 1, 0, path, 8, climb) == 2);
	assert(path[1] == middle);
	Graph_Walked(&g, middle, high, GRAPH_LADDER, 2, true);
	assert(Graph_Path(&g, start, zero, 1, goal, zero, 1, 0, path, 8, climb) == 3);
	assert(path[2] == high);
}

static void
CheckFailures(void)
{
	Graph_Clear(&g);
	int a = Node(0, 0, 24), b = Node(128, 0, 24), c = Node(256, 0, 24);

	/* a person's edge: rested when someone was in the way, gone at a clean failure */
	graph_edge_t *e = Graph_Walked(&g, a, b, GRAPH_JUMP, 1, false);
	assert(e && !(e->flags & GRAPH_PROVEN));
	Graph_Failed(&g, e, 10, false);
	assert(e->from >= 0 && e->disabled_until == 20);
	Graph_Failed(&g, e, 11, true);
	assert(!Graph_FindEdge(&g, a, b));

	/* a bot's edge: two bots bumping on a beam twice in a row only rest it */
	e = Graph_Walked(&g, b, c, GRAPH_WALK, 1, true);
	Graph_Failed(&g, e, 100, true);
	Graph_Failed(&g, e, 101, true);
	assert(Graph_FindEdge(&g, b, c) && e->fail_windows == 1 && e->disabled_until == 131);
	/* a route around it while it rests */
	int path[8], start[] = {b}, exit[] = {c};
	float zero[] = {0};
	assert(Graph_Path(&g, start, zero, 1, exit, zero, 1, 120, path, 8, NULL) == 0);
	assert(Graph_Path(&g, start, zero, 1, exit, zero, 1, 140, path, 8, NULL) == 2);
	/* failing in three separate windows removes it */
	Graph_Failed(&g, e, 200, true);
	assert(Graph_FindEdge(&g, b, c));
	Graph_Failed(&g, e, 300, true);
	assert(!Graph_FindEdge(&g, b, c));

	/* a bot walking it again clears the record */
	e = Graph_Walked(&g, b, c, GRAPH_WALK, 1, true);
	Graph_Failed(&g, e, 400, true);
	Graph_Walked(&g, b, c, GRAPH_WALK, 1, true);
	assert(e->fail_windows == 0 && e->disabled_until == 0);
	/* a removed slot is reused once the table is full */
	assert(g.edge_count < GRAPH_MAX_EDGES);
}

/* Several starts and exits; a proven way beats a slightly shorter unproven one. */
static void
CheckRoutes(void)
{
	Graph_Clear(&g);
	int s = Node(0, 0, 24), p1 = Node(200, 100, 24), u1 = Node(200, -100, 24), t = Node(400, 0, 24);
	Graph_Walked(&g, s, p1, GRAPH_WALK, 1.0f, true);
	Graph_Walked(&g, p1, t, GRAPH_WALK, 1.0f, true);
	Graph_Walked(&g, s, u1, GRAPH_WALK, 0.9f, false);
	Graph_Walked(&g, u1, t, GRAPH_WALK, 0.9f, false);
	int path[8], start[] = {s}, exit[] = {t};
	float zero[] = {0};
	assert(Graph_Path(&g, start, zero, 1, exit, zero, 1, 0, path, 8, NULL) == 3 && path[1] == p1);
	/* the cheaper exit wins once its walk-off is counted */
	int exits[] = {p1, t};
	float exit_costs[] = {0.2f, 5};
	assert(Graph_Path(&g, start, zero, 1, exits, exit_costs, 2, 0, path, 8, NULL) == 2 && path[1] == p1);
	/* too long for the caller's buffer: no route rather than a cut one */
	assert(Graph_Path(&g, start, zero, 1, exit, zero, 1, 0, path, 2, NULL) == 0);
}

static void
CheckFile(void)
{
	char file[] = "/tmp/pp-graph-test-XXXXXX";
	int fd = mkstemp(file);
	assert(fd >= 0);
	close(fd);
	Graph_Clear(&g);
	int a = Node(0, 0, 24), b = Node(128, 0, 24);
	Node(64, 64, 124);
	g.nodes[2].seed = 1;
	Graph_Walked(&g, a, b, GRAPH_JUMP, 0.75f, true);
	graph_edge_t *gone = Graph_Walked(&g, b, a, GRAPH_WALK, 1, false);
	Graph_Failed(&g, gone, 5, true); /* removed: not saved */
	graph_edge_t *rested = Graph_Walked(&g, b, 2, GRAPH_WALK, 2, true);
	Graph_Failed(&g, rested, 5, true);
	assert(Graph_Save(&g, file, "123456"));

	assert(Graph_Load(&g, file, "123456"));
	assert(g.node_count == 3 && g.nodes[2].seed && g.nodes[1].origin[0] == 128);
	int proven;
	assert(Graph_Live(&g, &proven) == 2 && proven == 2);
	graph_edge_t *e = Graph_FindEdge(&g, a, b);
	assert(e && e->kind == GRAPH_JUMP && e->cost == 0.75f);
	assert(!Graph_FindEdge(&g, b, a));
	e = Graph_FindEdge(&g, b, 2);
	assert(e && e->fail_windows == 1 && e->disabled_until == 0); /* rest times are per level */
	assert(!g.dirty);

	/* an edited map: the old graph is not trusted */
	assert(!Graph_Load(&g, file, "654321") && g.node_count == 0);
	/* a damaged file is ignored, never half-loaded */
	FILE *f = fopen(file, "r+b");
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fclose(f);
	assert(truncate(file, size - 6) == 0);
	assert(!Graph_Load(&g, file, "123456") && g.node_count == 0 && g.edge_count == 0);
	remove(file);
	assert(!Graph_Load(&g, file, "123456"));
}

int
main(void)
{
	CheckMerge();
	CheckLink();
	CheckCrowd();
	CheckDirected();
	CheckFailures();
	CheckRoutes();
	CheckFile();
	puts("graph tests passed");
	return 0;
}
