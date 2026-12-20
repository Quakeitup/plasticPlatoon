#ifndef PP_BOT_COMBAT_H
#define PP_BOT_COMBAT_H

enum { BOT_HEARD_NONE, BOT_HEARD_NOISE, BOT_HEARD_HIT };

typedef struct
{
	int enemy;
	int difficulty, contact_frame, react_frame, aim_sample_frame, fire_frame;
	unsigned int random_state;
	float seen_until, switch_after, throw_after;
	float deploy_after, abandon_after;
	qboolean board_pending;
	float sighted; /* level.time the enemy was last in sight, 0 before */
	qboolean expected; /* this contact was where it turned toward a hit: half reaction */
	int throw_enemy;
	gitem_t *throw_item;
	vec3_t throw_angles, throw_target;
	qboolean visible, attacked;
	vec3_t last_seen, aim, tracked_aim;
	float aim_bias[2], aim_sample[2];
	float distance;
	/* Two nearest visible infected, sampled at the normal perception rate. */
	vec3_t danger[2];
	int dangers;
	float strafe_since, strafe_until;
	int strafe_dir, strafe_health;
	/* Where the bot thinks a sound or a hit came from, and until when. */
	unsigned int heard_seq;
	int heard_kind;
	float heard_at, heard_until;
	vec3_t heard;
	/* who last hurt it, seen or not, and when */
	int attacker;
	float attacked_at;
	unsigned char throw_pitch_idx;
} bot_combat_t;

#include "bot_brain.h"

const bot_personality_t *BotCombat_Personality(const edict_t *ent);
void BotCombat_CheckPersonality(const edict_t *ent);
float BotCombat_WeaponPreference(const edict_t *ent, const gitem_t *weapon);
float BotCombat_FightValue(const edict_t *ent, const gitem_t *weapon);
float BotCombat_ProfileValue(int weapmodel);
float BotCombat_ProfileRange(int weapmodel);
gitem_t *BotCombat_LongGun(const edict_t *ent);
int BotCombat_SkillOf(const edict_t *ent);
qboolean BotCombat_PrepareThrow(edict_t *ent, bot_combat_t *combat);
gitem_t *BotCombat_Sniper(const edict_t *ent);
void BotCombat_Observe(edict_t *ent, bot_combat_t *combat);
void BotCombat_UseUltimate(edict_t *ent, const bot_combat_t *combat);
qboolean BotCombat_InfectedMove(edict_t *ent, bot_combat_t *combat);
qboolean BotCombat_DeployAim(edict_t *ent, const bot_combat_t *combat, usercmd_t *cmd, vec3_t angles);
qboolean BotCombat_ClearBlast(edict_t *ent, const vec3_t landing, int radius);
qboolean Bot_DeployThink(edict_t *ent, bot_combat_t *combat);
gitem_t *BotCombat_Select(edict_t *ent, const bot_combat_t *combat);
void BotCombat_Equip(edict_t *ent, bot_combat_t *combat, gitem_t *weapon);
int BotCombat_Strafe(edict_t *ent, bot_combat_t *combat);
void BotCombat_OnDamage(edict_t *ent, bot_combat_t *combat, edict_t *attacker);
qboolean BotCombat_FaceHit(edict_t *ent, bot_combat_t *combat);
void BotCombat_Run(edict_t *ent, bot_combat_t *combat, edict_t *perch);
qboolean BotCombat_CanFire(edict_t *ent, const bot_combat_t *combat);
void BotCombat_RecordHitscan(edict_t *ent, int mod, const trace_t *trace);

#endif
