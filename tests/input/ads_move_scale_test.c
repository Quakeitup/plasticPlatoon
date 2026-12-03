/* PM_ScaleADSMove is the one place where aiming down sights slows movement.
 * The server applies it before Pmove and client prediction applies it to every
 * replayed command, with the scale from STAT_ADS_MOVE_SCALE. */
#include <assert.h>
#include <stdio.h>
#include "../../src/common/header/shared.h"

static usercmd_t
Cmd(int buttons, short forward, short side)
{
	usercmd_t cmd = {0};

	cmd.buttons = buttons;
	cmd.forwardmove = forward;
	cmd.sidemove = side;
	cmd.upmove = 200;
	return cmd;
}

int
main(void)
{
	usercmd_t cmd;

	/* Aiming scales forward and side movement, never jumping. */
	cmd = Cmd(BUTTON_ADS, 400, -400);
	PM_ScaleADSMove(&cmd, 0, 550);
	assert(cmd.forwardmove == 220 && cmd.sidemove == -220 && cmd.upmove == 200);

	/* Integer math truncates toward zero on both sides of the connection. */
	cmd = Cmd(BUTTON_ADS | BUTTON_ATTACK, 333, -333);
	PM_ScaleADSMove(&cmd, PMF_ON_GROUND | PMF_DUCKED, 450);
	assert(cmd.forwardmove == 149 && cmd.sidemove == -149);

	/* Not aiming, downed, or a weapon that does not slow: unchanged. */
	cmd = Cmd(BUTTON_ATTACK, 400, 400);
	PM_ScaleADSMove(&cmd, 0, 500);
	assert(cmd.forwardmove == 400 && cmd.sidemove == 400);
	cmd = Cmd(BUTTON_ADS, 400, 400);
	PM_ScaleADSMove(&cmd, PMF_COOP_DOWNED, 500);
	assert(cmd.forwardmove == 400 && cmd.sidemove == 400);
	cmd = Cmd(BUTTON_ADS, 400, 400);
	PM_ScaleADSMove(&cmd, 0, 1000);
	assert(cmd.forwardmove == 400);

	/* A stat that has not arrived yet (0) must not stop the player. */
	cmd = Cmd(BUTTON_ADS, 400, 400);
	PM_ScaleADSMove(&cmd, 0, 0);
	assert(cmd.forwardmove == 400);

	/* The stat lives above the old 32 stat limit. */
	assert(STAT_ADS_MOVE_SCALE >= 32 && STAT_ADS_MOVE_SCALE < MAX_STATS);

	puts("ADS movement scale passed");
	return 0;
}
