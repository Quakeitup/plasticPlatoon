/* Bot personalities, high ground and what bots learn while they play. */
#ifndef PP_BOT_BRAIN_H
#define PP_BOT_BRAIN_H

/* Weapons a personality ranks: every weapon with a bot combat profile. */
#define BOT_RANKED_WEAPONS 13
#define BOT_MAX_PERSONALITIES 16
#define BOT_MAX_ZONES 8

/* A specialist saves for and keeps this pair and ultimate. ULT_NONE
 * selects the regular bot's slot-based preferences. */
typedef struct
{
	int perks[DM_MAX_PERKS];
	int ultimate;
	int upgrades[QM_UPGRADE_COUNT]; /* highest priority first */
	int mutations[QM_MUTATION_SLOTS]; /* movement, then support */
	int zombie_ultimate; /* ZULT_NONE uses stable slot preferences */
} bot_shop_t;

/* How one bot plays. Skill (reaction, aim, turning) is separate: bot_difficulty
   or the bot's own skill from addbot. "regular" is the default. */
typedef struct
{
	char name[16];
	char description[80];
	/* perception */
	float view;    /* cosine of the half-angle in which it notices opponents */
	float memory;  /* seconds it remembers an opponent out of sight */
	float hearing; /* scales how far it hears */
	/* fighting */
	float range;   /* scales the distance it keeps in a fight */
	float strafe;  /* how far it sidesteps */
	float throws;  /* how often it throws grenades and mines, 0 never */
	float hurt;    /* health fraction at which it breaks off to heal */
	qboolean chases;      /* goes to where it last saw an opponent */
	qboolean investigates; /* goes to sounds and hits it could not see */
	/* supplies */
	int ranking[BOT_RANKED_WEAPONS]; /* weapmodels, the one it wants most first */
	float health, armor, weapons, ammo; /* how much it wants each kind of pickup */
	/* positioning */
	float high_ground; /* how much it wants high ground, 0 never */
	float dwell;       /* seconds it holds high ground */
	float patience;    /* seconds without a target before it leaves high ground */
	qboolean perches;  /* climbs to a mapper's sniper perch while it holds the rifle */
	/* learning */
	float danger_rate;   /* how strongly deaths and kills mark places */
	float danger_memory; /* seconds for that to fade by half */
	float opponent_rate; /* how strongly it learns about opponents */
	float grudge;        /* how much grudges drive it */
	float respect;       /* how much respect for a dangerous opponent holds it back */
	float contest;       /* 0 avoids where it was shot from, 1 goes to contest it */
	float variation;     /* how far each bot differs from its personality, 0..0.3 */
	float skill;         /* difficulty steps for a bot outside the roster (hunter +1, recruit -1) */
	bot_shop_t shop;
	char base[16]; /* custom styles inherit skill and shop from this personality */
} bot_personality_t;

typedef struct
{
	vec3_t origin;
	float quality, height, overlook, cover, items;
	int entity;    /* the bot_zone or info_bot_vantage edict */
	int weapons[4]; /* weapon pickups that belong to it */
	int failures;
	float disabled_until, activity;
	qboolean mapper;
} bot_zone_t;

/* personalities */
void Brain_Init(void);
void Brain_LevelReset(void);
qboolean Brain_LoadPersonalities(qboolean report);
qboolean Brain_SavePersonalities(char *message, size_t size);
int Brain_PersonalityCount(void);
const bot_personality_t *Brain_PersonalityAt(int index);
const bot_personality_t *Brain_FindPersonality(const char *name);
const bot_personality_t *Brain_Style(const edict_t *ent);
const char *Brain_StyleName(const edict_t *ent);
qboolean Brain_SetTrait(const char *personality, const char *field, const char *value, char *message, size_t size);
qboolean Brain_MoveRank(const char *personality, const char *weapon, int direction, char *message, size_t size);
qboolean Brain_ResetPersonality(const char *personality, char *message, size_t size);
int Brain_TraitCount(void);
const char *Brain_TraitInfo(int index, const bot_personality_t *style, char *value, size_t size);
const char *Brain_WeaponId(int weapmodel);
const char *Brain_WeaponName(int weapmodel);
int Brain_WeaponFromId(const char *id);
int Brain_Rank(const edict_t *ent, int weapmodel);
float Brain_RankWeight(int rank);
float Brain_ProfileValue(int weapmodel);

/* the roster: the bots this server fields, by name, kept across maps */
int Brain_RosterCount(void);
const char *Brain_RosterField(int index, const char *key);
int Brain_RosterIndex(const char *name);
qboolean Brain_RosterSet(const char *name, const char *key, const char *value, char *message, size_t size);
qboolean Brain_RosterRemove(const char *name);
qboolean Brain_RosterMove(const char *name, int direction);
int Brain_SkillFor(const edict_t *ent, int match_skill, int levels);

/* learning */
void Brain_Frame(void);
void Brain_Damage(edict_t *targ, edict_t *attacker, int take);
void Brain_Death(edict_t *victim, edict_t *attacker, int mod);
void Brain_Spawned(edict_t *ent);
void Brain_Alive(edict_t *ent);
void Brain_Saw(edict_t *bot, edict_t *other, qboolean new_contact);
float Brain_AreaFactor(const edict_t *bot, const vec3_t origin);
float Brain_TargetBias(const edict_t *bot, const edict_t *other);
float Brain_MemoryBonus(const edict_t *bot, const edict_t *other);
qboolean Brain_WantsChase(const edict_t *bot, const edict_t *other);
qboolean Brain_HuntTarget(const edict_t *bot, vec3_t where);
float Brain_RetreatShift(const edict_t *bot);
float Brain_WeaponLearned(const edict_t *bot, int weapmodel);
float Brain_Leader(const edict_t *other);
void Brain_Report(const char *bot, void (*line)(void *context, const char *text), void *context, qboolean menu);

/* g_bot_roster.c: bot_fill keeps the roster playing */
edict_t *Roster_FindPlayer(const char *name);
void Roster_FillSoon(void);
void Roster_ApplyColor(const char *name);
void Brain_Forget(const char *bot);

/* high ground */
qboolean Brain_IsZone(const edict_t *ent);
const bot_zone_t *Brain_ZoneFor(const edict_t *ent);
int Brain_ZoneCount(void);
float Brain_ZoneValue(edict_t *bot, const edict_t *zone_ent, float best_gun, qboolean hurt);
float Brain_ZoneWeaponBonus(edict_t *bot, const edict_t *item);
qboolean Brain_ZoneUsable(edict_t *bot);
void Brain_ZoneFailed(const edict_t *zone_ent);
void Brain_ZoneReached(const edict_t *zone_ent);

#endif
