/* Exercise the actual kill event with a controlled server-side loadout. */
#include "../../src/game/header/local.h"
#include "../../src/common/header/blind_bags.h"
#include <assert.h>

static edict_t entities[4];
edict_t *g_edicts = entities;
game_import_t gi;
static unsigned equipped;
static int bytes[4], count, sends;

unsigned
Progress_BagStyle(const edict_t *player)
{
	assert(player == &entities[2]);
	return equipped;
}

static void
write_byte(int value)
{
	assert(count < ARRLEN(bytes));
	bytes[count++] = value;
}

static void
position(vec3_t point)
{
	assert(point[0] == 10 && point[1] == 20 && point[2] == 34);
}

static void
direction(vec3_t dir)
{
	assert(dir[0] == 0 && dir[1] == 0 && dir[2] == 1);
}

static void
multicast(vec3_t point, multicast_t dest)
{
	position(point);
	assert(dest == MULTICAST_PVS && count == 4);
	assert(bytes[0] == svc_temp_entity && bytes[1] == TE_LASER_SPARKS);
	assert(!bytes[2] && bytes[3] == 1);
	count = 0;
	sends++;
}

int
main(void)
{
	static gclient_t clients[2];
	edict_t *attacker = &entities[2], *target = &entities[3];
	attacker->client = &clients[0];
	target->client = &clients[1];
	VectorSet(target->s.origin, 10, 20, 30);
	VectorSet(target->mins, -16, -16, -24);
	VectorSet(target->maxs, 16, 16, 32);
	gi.WriteByte = write_byte;
	gi.WritePosition = position;
	gi.WriteDir = direction;
	gi.multicast = multicast;

	PP_Feedback_Kill(attacker, target);
	assert(attacker->client->feedback.kill && !sends);
	equipped = BAG_KILLFX;
	PP_Feedback_Kill(attacker, attacker);
	target->s.renderfx = RF_PP_INVISIBLE;
	PP_Feedback_Kill(attacker, target);
	target->s.renderfx = 0;
	target->deadflag = DEAD_DEAD;
	PP_Feedback_Kill(attacker, target);
	assert(!sends);
	target->deadflag = DEAD_NO;
	PP_Feedback_Kill(attacker, target);
	assert(sends == 1);
	target->client = NULL;
	target->svflags = SVF_MONSTER;
	target->monsterinfo.aiflags = AI_GOOD_GUY;
	PP_Feedback_Kill(attacker, target);
	assert(sends == 1);
	target->monsterinfo.aiflags = 0;
	PP_Feedback_Kill(attacker, target);
	assert(sends == 2);
	puts("PASS killer style: validated attacker, player and NPC deaths, victim PVS, corpse and stealth exclusion");
	return 0;
}
