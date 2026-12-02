/* Rules for showing the local player's shot at the trigger press
 * (src/client/cl_firepredict.c). */
#include "../../src/client/cl_firepredict.c"
#include <assert.h>

client_state_t cl;
client_static_t cls;
static cvar_t predict_cvar = {.value = 1};
static int played, played_weapon;

cvar_t *Cvar_Get(const char *name, const char *value, int flags)
{
	(void)name; (void)value; (void)flags;
	return &predict_cvar;
}

qboolean SS_IsSessionActive(void) { return false; }

void CL_PlayMuzzleFlash(int entnum, int weapon)
{
	assert(entnum == cl.playernum + 1);
	played++;
	played_weapon = weapon;
}

/* A server frame arrives; the server has seen every command sent so far. */
static void
Frame(qboolean ready)
{
	cl.frame.serverframe++;
	cl.frame.playerstate.stats[STAT_WEAPON_READY] = ready;
	cls.netchan.incoming_acknowledged = cls.netchan.outgoing_sequence;
	cls.realtime += 100;
	CL_FirePredict_Frame();
}

static void
Press(void)
{
	CL_FirePredict_Press();
	cls.netchan.outgoing_sequence++;
}

int
main(void)
{
	const int local = 1, other = 2;

	cls.state = ca_active;
	cls.key_dest = key_game;
	cl.frame.valid = true;
	cl.playernum = 0;
	cl.frame.playerstate.gunindex = 7;
	CL_FirePredict_Init();

	/* Nothing is shown before this weapon's flash has been seen once. */
	Frame(true);
	Press();
	assert(played == 0);
	assert(CL_FirePredict_Confirm(local, MZ_MACHINEGUN) == MZ_MACHINEGUN);

	/* Ready on a newer frame: shown at the press, the server's copy is not. */
	Frame(true);
	Press();
	assert(played == 1 && played_weapon == MZ_MACHINEGUN);
	Press(); /* a second press while the first is in flight */
	assert(played == 1);
	Frame(false);
	assert(CL_FirePredict_Confirm(local, MZ_MACHINEGUN) == -1);
	Press(); /* the confirming frame itself predates the shot */
	assert(played == 1);
	Frame(false); /* weapon still cycling */
	Press();
	assert(played == 1);
	puts("Press shown once, server flash skipped, weapon cycle respected");

	/* Other players' flashes pass through untouched. */
	assert(CL_FirePredict_Confirm(other, MZ_ROCKET) == MZ_ROCKET);
	assert(CL_FirePredict_Confirm(local, MZ_LOGIN) == MZ_LOGIN);

	/* Automatic fire: one round shown at the press, the rest by the server. */
	cl.frame.playerstate.gunindex = 9;
	assert(CL_FirePredict_Confirm(local, MZ_SMG2) == MZ_SMG2);
	Frame(true);
	Press();
	assert(played == 2 && played_weapon == MZ_SMG);
	Frame(false);
	assert(CL_FirePredict_Confirm(local, MZ_SMG2) == MZ_SMG);
	cl.frame.playerstate.gunindex = 11;
	assert(CL_FirePredict_Confirm(local, MZ_CHAINGUN3) == MZ_CHAINGUN3);
	Frame(true);
	Press();
	assert(played == 3 && played_weapon == MZ_CHAINGUN1);
	Frame(false);
	assert(CL_FirePredict_Confirm(local, MZ_CHAINGUN3) == MZ_CHAINGUN2);
	puts("Automatic weapons show one round early and the rest on time");

	/* A shot the server never fired is given up after two frames. */
	cl.frame.playerstate.gunindex = 7;
	Frame(true);
	Press();
	assert(played == 4);
	Frame(true);
	Frame(true);
	Frame(true);
	Frame(true);
	assert(CL_FirePredict_Confirm(local, MZ_MACHINEGUN) == MZ_MACHINEGUN);
	puts("Unconfirmed shots expire");

	/* Turned off, and after a reset (new map), nothing is predicted. */
	predict_cvar.value = 0;
	Frame(true);
	Press();
	assert(played == 4);
	predict_cvar.value = 1;
	CL_FirePredict_Reset();
	Frame(true);
	Press();
	assert(played == 4);
	puts("cl_predict_fire 0 and a reset stop prediction");
	return 0;
}
