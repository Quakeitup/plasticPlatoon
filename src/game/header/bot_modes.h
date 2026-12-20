#ifndef PP_BOT_MODES_H
#define PP_BOT_MODES_H

/* Read-only objective state. The game still handles all touches and scores. */
typedef struct
{
	const float *hill;
	int controller;
	const float *base[PP_TEAM_COUNT], *flag[PP_TEAM_COUNT];
	edict_t *carrier[PP_TEAM_COUNT];
	qboolean dropped[PP_TEAM_COUNT];
} bot_match_t;

typedef enum
{
	BOT_FREE, BOT_HUNT, BOT_SWEEP, BOT_FLANK,
	BOT_STEAL, BOT_RETURN, BOT_RECOVER, BOT_INTERCEPT, BOT_ESCORT, BOT_DEFEND,
	BOT_TAKE_HILL, BOT_GUARD_HILL, BOT_REGROUP, BOT_COVER, BOT_ASSIST
} bot_role_t;

typedef struct
{
	bot_role_t role;
	vec3_t point;
	int focus; /* one-based opponent slot, only relevant after normal sight checks */
	int ally; /* survivor leader or nearby teammate asking for help */
	int threat; /* recent attacker, never used as a movement destination */
	int flank; /* signed sidemove on the visible approach to a shared quarry */
	int rally_until; /* game step to leave cover, even if backup is late */
	float radius;
	qboolean cautious;
} bot_order_t;

static inline qboolean
Bot_IsSurvivor(const edict_t *bot)
{
	return dm_match_mode == MATCH_ZOMBIES && bot->client->deathmatch_round.in_round &&
		!DM_IsZombie(bot);
}

qboolean DM_BotMatch(bot_match_t *state);
void BotOrders_Reset(void);
void BotOrders_Forget(edict_t *ent);
void BotOrders_Hit(edict_t *victim, edict_t *attacker);
void BotOrders_Frame(void);
void BotOrders_Sighting(edict_t *bot, int enemy);
const bot_order_t *BotOrders_Get(const edict_t *bot);

#endif
