/* Match rules on the real game code (deathmatch.c, quartermaster.c, g_combat.c,
 * mission_log.c), one test function per rule. */
#include "../../src/game/header/local.h"
#include <assert.h>

static cvar_t zero, one = {.value = 1}, empty = {.string = ""};
static cvar_t *Cvar(const char *name, const char *value, int flags)
{
	static cvar_t vars[16];
	static char names[16][32];
	(void)flags;
	for (int i = 0; i < 16; i++)
	{
		if (!names[i][0])
		{
			Q_strlcpy(names[i], name, sizeof(names[i]));
			vars[i].name = names[i];
			vars[i].string = (char *)value;
			vars[i].value = (float)atof(value);
			return &vars[i];
		}
		if (!strcmp(names[i], name)) return &vars[i];
	}
	return &zero;
}
static int image_index(char *name) { (void)name; return 1; }
static int sound_index(char *name) { (void)name; return 1; }
static void config_string(int index, char *value) { (void)index; (void)value; }
static void write_byte(int value) { (void)value; }
static void write_short(int value) { (void)value; }
static void write_string(char *value) { (void)value; }
static void write_position(vec3_t value) { (void)value; }
static void write_dir(vec3_t value) { (void)value; }
static void multicast(vec3_t origin, multicast_t to) { (void)origin; (void)to; }
static void unicast(edict_t *ent, qboolean reliable) { (void)ent; (void)reliable; }
static void sound(edict_t *ent, int channel, int index, float volume, float attenuation, float offset)
{
	(void)ent; (void)channel; (void)index; (void)volume; (void)attenuation; (void)offset;
}
static void cprintf(edict_t *ent, int level, const char *fmt, ...) { (void)ent; (void)level; (void)fmt; }
static void dprintf_stub(const char *fmt, ...) { (void)fmt; }
static void pain(edict_t *self, edict_t *other, float kick, int damage)
{
	(void)self; (void)other; (void)kick; (void)damage;
}

static void
Player(edict_t *ent, gclient_t *client)
{
	memset(ent, 0, sizeof(*ent));
	memset(client, 0, sizeof(*client));
	ent->client = client;
	ent->inuse = true;
	ent->takedamage = DAMAGE_AIM;
	ent->health = ent->max_health = 100;
	ent->pain = pain;
	client->pers.connected = true;
}

static void
Shoot(edict_t *attacker, edict_t *target, int damage)
{
	vec3_t dir = {1, 0, 0}, normal = {-1, 0, 0};

	T_Damage(target, attacker, attacker, dir, target->s.origin, normal, damage, 0,
		DAMAGE_NO_KNOCKBACK | DAMAGE_BULLET, MOD_MACHINEGUN);
}

static void
TestSpawnProtection(edict_t *shooter, edict_t *target)
{
	level.framenum = 100;
	target->health = 100;
	target->client->spawn_protect_framenum = 115;
	assert(DM_SpawnProtected(target));
	Shoot(shooter, target, 30);
	assert(target->health == 100);
	Shoot(target, target, 10); /* own splash still hurts */
	assert(target->health == 90);
	level.framenum = 115;
	Shoot(shooter, target, 30);
	assert(target->health == 60);
	puts("Spawn protection passed");
}

int
main(void)
{
	static edict_t edicts[4];
	static gclient_t clients[3];

	g_edicts = edicts;
	deathmatch = &one;
	coop = dmflags = skill = &zero;
	maxclients = &zero;
	(void)empty;
	gi.cvar = Cvar;
	gi.imageindex = image_index;
	gi.soundindex = sound_index;
	gi.configstring = config_string;
	gi.WriteByte = write_byte;
	gi.WriteShort = write_short;
	gi.WriteString = write_string;
	gi.WritePosition = write_position;
	gi.WriteDir = write_dir;
	gi.multicast = multicast;
	gi.unicast = unicast;
	gi.sound = sound;
	gi.cprintf = cprintf;
	gi.dprintf = dprintf_stub;
	InitItems();
	SetItemNames();
	Cvar("sv_streak_bounty", "2", 0);

	Player(&edicts[1], &clients[1]);
	Player(&edicts[2], &clients[2]);
	TestSpawnProtection(&edicts[1], &edicts[2]);
	return 0;
}
