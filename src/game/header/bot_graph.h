/*
 * A route graph each map learns from play: nodes where players stood, directed
 * edges for the moves they really made between them. Bots look routes up in it
 * and walk them one short, simulated hop at a time; anything the graph does not
 * know falls back to the full search.
 */
#ifndef PP_BOT_GRAPH_H
#define PP_BOT_GRAPH_H

#define GRAPH_MAX_NODES 1024
#define GRAPH_MAX_EDGES 8192
#define GRAPH_MAX_PATH 64
/* Two stands are one node when they are this close on the same floor. */
#define GRAPH_MERGE_XY 64
#define GRAPH_MERGE_Z 18
/* A new node after this much ground covered from the last one. */
#define GRAPH_SPACING 128
/* How far from a node a route may start or end (checked by a box sweep). */
#define GRAPH_REACH 192
/* Nodes this close on one open floor are linked both ways without a walk. */
#define GRAPH_LINK 176

typedef enum
{
	GRAPH_WALK,
	GRAPH_JUMP,
	GRAPH_FALL,
	GRAPH_LADDER,
	GRAPH_SWIM
} graph_move_t;

/* walked by a bot (else learned from a person and unproven) */
#define GRAPH_PROVEN 1

typedef struct
{
	float origin[3]; /* player origin standing there */
	unsigned char seed; /* placed at an item, spawn or lookout at map start */
} graph_node_t;

typedef struct
{
	short from, to; /* from < 0: removed */
	unsigned char kind, flags;
	unsigned char fail_windows; /* separate cooldowns that failed, for proven edges */
	float cost; /* fastest walk seen, seconds */
	float disabled_until, last_fail; /* level time, not saved */
} graph_edge_t;

typedef struct
{
	graph_node_t nodes[GRAPH_MAX_NODES];
	graph_edge_t edges[GRAPH_MAX_EDGES];
	int node_count, edge_count;
	short first_out[GRAPH_MAX_NODES], next_out[GRAPH_MAX_EDGES];
	qboolean dirty;
} bot_graph_t;

/* Whether a player can walk from a to b on one floor: a clear box sweep and
 * floor all the way. The game traces; the test uses its own boxes. */
typedef qboolean (*graph_walkable_t)(const vec3_t a, const vec3_t b);

void Graph_Clear(bot_graph_t *g);
int Graph_FindNear(const bot_graph_t *g, const vec3_t p, graph_walkable_t walkable);
int Graph_AddNode(bot_graph_t *g, const vec3_t p, qboolean seed);
graph_edge_t *Graph_FindEdge(bot_graph_t *g, int from, int to);
int Graph_Link(bot_graph_t *g, int node, graph_walkable_t walkable);
graph_edge_t *Graph_Walked(bot_graph_t *g, int from, int to, int kind, float seconds, qboolean bot);
void Graph_Failed(bot_graph_t *g, graph_edge_t *e, float now, qboolean clean);
int Graph_Path(const bot_graph_t *g, const int *starts, const float *start_costs, int start_count,
	const int *exits, const float *exit_costs, int exit_count, float now, int *path, int max,
	const vec3_t climb);
int Graph_Live(const bot_graph_t *g, int *proven);
qboolean Graph_Save(const bot_graph_t *g, const char *file, const char *checksum);
qboolean Graph_Load(bot_graph_t *g, const char *file, const char *checksum);

/* the game's side */
void BotGraph_LevelStart(const char *map);
void BotGraph_Shutdown(void);
void BotGraph_Frame(void);
void BotGraph_Disturbed(edict_t *ent);
int BotGraph_Route(const vec3_t from, const vec3_t goal, int *path, int max, qboolean objective);
const float *BotGraph_Node(int node);
void BotGraph_HopFailed(int from, int to, qboolean clean);
void BotGraph_Report(void);

#endif
