/* Combat feedback from T_Damage against players and NPCs, published through
 * the per-frame STAT_FB_* stats that each player's view reads. */
#include "../../src/game/header/local.h"
#include <assert.h>

static cvar_t zero, one = {.value = 1};
static int dies;

/* every game cvar reads 0: the match log and lag compensation stay off */
static cvar_t *cvar(const char *name, const char *value, int flags)
{
	(void)name; (void)value; (void)flags;
	return &zero;
}

static int image_index(char *name) { (void)name; return 1; }
static int sound_index(char *name) { (void)name; return 1; }
static void config_string(int index, char *value) { (void)index; (void)value; }
static void write_byte(int value) { (void)value; }
static void write_short(int value) { (void)value; }
static void write_position(vec3_t value) { (void)value; }
static void write_dir(vec3_t value) { (void)value; }
static void multicast(vec3_t origin, multicast_t to) { (void)origin; (void)to; }
static void sound(edict_t *ent, int channel, int index, float volume, float attenuation, float offset)
{
	(void)ent; (void)channel; (void)index; (void)volume; (void)attenuation; (void)offset;
}
static void pain(edict_t *self, edict_t *other, float kick, int damage)
{
	(void)self; (void)other; (void)kick; (void)damage;
}
static void die(edict_t *self, edict_t *inflictor, edict_t *attacker, int damage, vec3_t point)
{
	(void)inflictor; (void)attacker; (void)damage; (void)point;
	self->deadflag = DEAD_DEAD;
	dies++;
}

static void
Player(edict_t *ent, gclient_t *client, float x, float y)
{
	memset(ent, 0, sizeof(*ent));
	memset(client, 0, sizeof(*client));
	ent->client = client;
	ent->inuse = true;
	ent->takedamage = DAMAGE_AIM;
	ent->health = ent->max_health = 100;
	ent->pain = pain;
	ent->die = die;
	ent->s.origin[0] = x;
	ent->s.origin[1] = y;
	ent->movetype = MOVETYPE_WALK;
	client->pers.connected = true;
}

static void
Shoot(edict_t *attacker, edict_t *target, int damage)
{
	vec3_t dir = {1, 0, 0}, normal = {-1, 0, 0};

	T_Damage(target, attacker, attacker, dir, target->s.origin, normal, damage, 0,
		DAMAGE_NO_KNOCKBACK | DAMAGE_BULLET, MOD_MACHINEGUN);
}

int
main(void)
{
	static edict_t edicts[4];
	static gclient_t clients[3];
	edict_t *shooter = &edicts[1], *target = &edicts[2];
	short *shot, *hurt;
	int seq;

	g_edicts = edicts;
	deathmatch = &one;
	coop = dmflags = skill = &zero;
	gi.cvar = cvar;
	gi.imageindex = image_index;
	gi.soundindex = sound_index;
	gi.WriteByte = write_byte;
	gi.WriteShort = write_short;
	gi.WritePosition = write_position;
	gi.WriteDir = write_dir;
	gi.multicast = multicast;
	gi.sound = sound;
	gi.configstring = config_string;
	InitItems();
	SetItemNames();

	Player(shooter, &clients[1], 0, 0);
	Player(target, &clients[2], 0, 200);  /* north of the shooter: yaw 90 */
	shot = shooter->client->ps.stats;
	hurt = target->client->ps.stats;
	target->client->deathmatch_round.streak = 4;

	/* Nothing happened: no event, sequences stay 0 (never sent). */
	PP_Feedback_SetStats(shooter);
	assert(shot[STAT_FB_HIT_EVENT] == 0 && shot[STAT_FB_KILL_EVENT] == 0);

	/* Two hits in one frame are one event. */
	Shoot(shooter, target, 10);
	Shoot(shooter, target, 10);
	PP_Feedback_SetStats(shooter);
	assert(PP_FeedbackSeq(shot[STAT_FB_HIT_EVENT]) == 1);
	assert(PP_FeedbackData(shot[STAT_FB_HIT_EVENT]) == 0);
	assert(target->health == 80);

	/* The victim's damage points back at the shooter (to the south: 270). */
	assert(target->client->damage_blood == 20);
	PP_Feedback_Damage(target, 20);
	assert(PP_FeedbackSeq(hurt[STAT_FB_DAMAGE_EVENT]) == 1);
	assert(PP_FeedbackData(hurt[STAT_FB_DAMAGE_EVENT]) == 20);
	assert(hurt[STAT_FB_DAMAGE_YAW] == (short)ANGLE2SHORT(270));
	assert(hurt[STAT_FB_DAMAGE_ATTACKER] == 1);

	/* A quiet frame keeps the last values and the same sequence. */
	PP_Feedback_SetStats(shooter);
	assert(PP_FeedbackSeq(shot[STAT_FB_HIT_EVENT]) == 1);

	/* Armor that absorbs part of the shot marks the hit. */
	target->client->pers.inventory[ITEM_INDEX(FindItem("Body Armor"))] = 50;
	Shoot(shooter, target, 10);
	PP_Feedback_SetStats(shooter);
	assert(PP_FeedbackSeq(shot[STAT_FB_HIT_EVENT]) == 2);
	assert(PP_FeedbackData(shot[STAT_FB_HIT_EVENT]) & PP_FB_HIT_ARMOR);
	target->client->pers.inventory[ITEM_INDEX(FindItem("Body Armor"))] = 0;

	/* The kill: a kill-flagged hit plus a kill event naming the victim. */
	Shoot(shooter, target, 500);
	assert(dies == 1);
	PP_Feedback_SetStats(shooter);
	assert(PP_FeedbackData(shot[STAT_FB_HIT_EVENT]) & PP_FB_HIT_KILL);
	assert(PP_FeedbackSeq(shot[STAT_FB_KILL_EVENT]) == 1);
	assert(PP_FeedbackData(shot[STAT_FB_KILL_EVENT]) == PP_FB_KILL_GENERIC);
	assert(shot[STAT_FB_KILL_VICTIM] == 2);

	/* Shooting the corpse is not a hit. */
	seq = PP_FeedbackSeq(shot[STAT_FB_HIT_EVENT]);
	Shoot(shooter, target, 10);
	PP_Feedback_SetStats(shooter);
	assert(PP_FeedbackSeq(shot[STAT_FB_HIT_EVENT]) == seq);

	/* Sprue credits in one frame add up. */
	QM_CreditSprues(shooter, 5, false);
	QM_CreditSprues(shooter, 20, true);
	PP_Feedback_SetStats(shooter);
	assert(PP_FeedbackSeq(shot[STAT_FB_SPRUES_EVENT]) == 1 && shot[STAT_FB_SPRUES_AMOUNT] == 25);

	/* A shot straight behind the player still has a direction. */
	shooter->s.origin[0] = target->s.origin[0] - 200;
	shooter->s.origin[1] = target->s.origin[1];
	PP_Feedback_DamageSource(target, shooter, target->s.origin);
	PP_Feedback_Damage(target, 5);
	assert(hurt[STAT_FB_DAMAGE_YAW] == PP_FB_NO_DIRECTION + 1);
	assert(hurt[STAT_FB_DAMAGE_ATTACKER] == 1);

	/* Damage from the world (falling) has no direction or attacker to track. */
	PP_Feedback_DamageSource(target, &g_edicts[0], target->s.origin);
	PP_Feedback_Damage(target, 5);
	assert(hurt[STAT_FB_DAMAGE_YAW] == PP_FB_NO_DIRECTION);
	assert(hurt[STAT_FB_DAMAGE_ATTACKER] == 0);

	/* NPC kills identify the archetype, while player kills carry a slot. */
	const struct
	{
		char *classname;
		pp_fb_kill_kind_t kind;
	} npc_kills[] = {
		{"monster_soldier", PP_FB_KILL_SOLDIER},
		{"monster_soldier_light", PP_FB_KILL_SOLDIER},
		{"monster_soldier_ss", PP_FB_KILL_SOLDIER},
		{"monster_soldier_heavy", PP_FB_KILL_SOLDIER},
		{"monster_soldier_rocket", PP_FB_KILL_SOLDIER},
		{"monster_ant", PP_FB_KILL_ANT},
		{"monster_spider", PP_FB_KILL_SPIDER},
		{"monster_plastic_helicopter", PP_FB_KILL_GENERIC},
		{NULL, PP_FB_KILL_GENERIC}
	};
	deathmatch = &zero;
	for (size_t i = 0; i < sizeof(npc_kills) / sizeof(npc_kills[0]); i++)
	{
		Player(target, &clients[2], 0, 200);
		target->client = NULL;
		target->svflags = SVF_MONSTER;
		target->classname = npc_kills[i].classname;
		seq = PP_FeedbackSeq(shot[STAT_FB_KILL_EVENT]);
		Shoot(shooter, target, 500);
		PP_Feedback_SetStats(shooter);
		assert(PP_FeedbackSeq(shot[STAT_FB_KILL_EVENT]) == PP_FeedbackNextSeq(seq));
		assert(PP_FeedbackData(shot[STAT_FB_KILL_EVENT]) == npc_kills[i].kind);
		assert(shot[STAT_FB_KILL_VICTIM] == 0);
		assert(shot[STAT_FB_KILL_STREAK] == 0);
	}

	/* Sequences skip 0, which means "never sent". */
	assert(PP_FeedbackNextSeq(255) == 1 && PP_FeedbackNextSeq(0) == 1);
	assert(STAT_AMMO_MAX < MAX_STATS && STAT_FB_HIT_EVENT > STAT_ADS_MOVE_SCALE);

	puts("Combat feedback events passed");
	return 0;
}
