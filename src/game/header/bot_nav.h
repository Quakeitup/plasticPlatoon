#ifndef PP_BOT_NAV_H
#define PP_BOT_NAV_H

#define BOT_MOVE_MSEC 25
/* Movement commands a bot sends per server frame: 4 at 10 Hz, 1 at 40 Hz,
   so it moves as far each 100 ms and as smoothly as the frames are sent. */
#define BOT_MOVES_PER_FRAME Bot_MovesPerFrame()
int Bot_MovesPerFrame(void);
#define BOT_ROUTE_LIMIT 1600
#define BOT_APPROACH_STEPS 24
/* Allow for a full-length Climbing Claw cast, windup, pull and landing. */
#define BOT_CLIMB_STEPS (8500 / BOT_MOVE_MSEC)
#define BOT_PATROL_STEPS 88
#define BOT_WAIT_LOOP_STEPS 32
#define BOT_JUMP_PROBE_STEPS 32
#define BOT_ESCAPE_STEPS 12
#define BOT_NAV_DEFERRED (-2)

typedef enum
{
	BOT_NAV_PICKUP,
	BOT_NAV_VANTAGE,
	BOT_NAV_PURSUIT,
	BOT_NAV_WAYPOINT /* a node of the learned route graph: same floor, close */
} bot_nav_goal_kind_t;

typedef struct
{
	vec3_t origin;
	vec3_t mins, maxs;
	bot_nav_goal_kind_t kind;
	float radius; /* optional pursuit arrival distance */
} bot_nav_goal_t;

typedef enum
{
	BOT_MOVE_WALK,
	BOT_MOVE_JUMP,
	BOT_MOVE_PAD,
	BOT_MOVE_LADDER,
	BOT_MOVE_SWIM,
	BOT_MOVE_CLIMB
} bot_move_kind_t;

typedef struct
{
	usercmd_t cmd;
	short end[3];
	bot_move_kind_t kind;
} bot_route_step_t;

typedef struct
{
	pmove_state_t state;
	int water;
} bot_nav_start_t;

typedef struct
{
	long long search_us, rebuild_us;
	int expanded, pmoves, traces, trace_hits;
} bot_nav_metrics_t;

long long BotNav_TimeUS(void);
void BotNav_Reset(void);
void BotNav_AddPad(edict_t *pad);
qboolean BotNav_PadApproach(const vec3_t from, const vec3_t goal, vec3_t pad);
void Bot_Launched(edict_t *ent);
qboolean BotNav_Searching(const edict_t *ent);
qboolean BotNav_CanSearch(const edict_t *ent);
int BotNav_Active(void);
void BotNav_Begin(edict_t *ent, const bot_nav_goal_t *goal, qboolean fine, const bot_nav_start_t *start);
qboolean BotNav_MatchesStart(edict_t *ent, const bot_nav_start_t *start);
int BotNav_Search(edict_t *ent, int budget, long long deadline, float age, float retry_time, bot_route_step_t *route,
		qboolean *partial, bot_nav_start_t *end, bot_nav_metrics_t *metrics);
int BotNav_DirectPickup(edict_t *ent, const edict_t *pickup, int *budget, bot_route_step_t *route);
void BotNav_CushionFall(const edict_t *ent, usercmd_t *cmd);
qboolean BotNav_Ledge(edict_t *ent, const vec3_t from, const vec3_t goal, vec3_t lip);
int BotNav_Climb(edict_t *ent, const vec3_t goal, int *budget,
		bot_route_step_t *route, bot_nav_start_t *end);
int BotNav_Approach(edict_t *ent, const vec3_t goal, int *budget,
		bot_route_step_t *route, bot_nav_start_t *end);
int BotNav_JumpClear(edict_t *ent, float yaw, int *budget, bot_route_step_t *route, bot_nav_start_t *end);
int BotNav_WaitLoop(edict_t *ent, const bot_route_step_t *incoming, const bot_nav_start_t *anchor,
		int *budget, bot_route_step_t *route);
int BotNav_Patrol(edict_t *ent, const vec3_t goal, const vec3_t previous, int *budget, bot_route_step_t *route, bot_nav_start_t *end);
int BotNav_Escape(edict_t *ent, const bot_route_step_t *blocked, bot_route_step_t *route);
void BotNav_Stop(edict_t *ent);

#endif
