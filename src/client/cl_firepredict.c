/*
 * Copyright (C) 2026 Plastic Platoon contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * =======================================================================
 *
 * Shows the local player's shot when the trigger is pressed instead of when
 * the server's muzzle flash arrives, which is a round trip plus up to one
 * 100 ms server frame later. A press is shown only when the last server
 * frame says the weapon will fire (STAT_WEAPON_READY) and the muzzle flash
 * this weapon sends is already known; the server's flash for that shot is
 * then not shown again.
 *
 * =======================================================================
 */

#include "header/client.h"
#include "cl_splitscreen.h"

static cvar_t *cl_predict_fire;

static struct
{
	qboolean pending;   /* shot shown, server flash not seen yet */
	int press_sequence; /* outgoing command that carried the press */
	int ack_frame;      /* server frame that acknowledged that command */
	int press_time;
	int weapon;         /* muzzle flash shown, one round */
	int confirm_frame;  /* server frame of the last local flash */
} fire;

/* One-round muzzle flash per view weapon model, plus one; 0 = not seen yet. */
static short learned_flash[MAX_MODELS];

static qboolean
IsWeaponFlash(int weapon)
{
	switch (weapon & ~MZ_SILENCED)
	{
		case MZ_BLASTER:
		case MZ_MACHINEGUN:
		case MZ_SMG:
		case MZ_SMG2:
		case MZ_CHAINGUN1:
		case MZ_CHAINGUN2:
		case MZ_CHAINGUN3:
		case MZ_SHOTGUN:
		case MZ_SSHOTGUN:
		case MZ_THUNDERHEAD:
		case MZ_ROCKET:
		case MZ_GRENADE:
		case MZ_HYPERBLASTER:
		case MZ_RAILGUN:
		case MZ_BFG:
		case MZ_ETF_RIFLE:
			return true;
		default:
			return false;
	}
}

/* Automatic weapons send several rounds per server frame in one flash. */
static int
OneRound(int weapon)
{
	int silenced = weapon & MZ_SILENCED;

	switch (weapon & ~MZ_SILENCED)
	{
		case MZ_SMG2:
			return MZ_SMG | silenced;
		case MZ_CHAINGUN2:
		case MZ_CHAINGUN3:
			return MZ_CHAINGUN1 | silenced;
		default:
			return weapon;
	}
}

/* The same flash minus the round already shown; -1 when nothing is left. */
static int
RoundsAfterFirst(int weapon)
{
	int silenced = weapon & MZ_SILENCED;

	switch (weapon & ~MZ_SILENCED)
	{
		case MZ_SMG2:
			return MZ_SMG | silenced;
		case MZ_CHAINGUN3:
			return MZ_CHAINGUN2 | silenced;
		case MZ_CHAINGUN2:
			return MZ_CHAINGUN1 | silenced;
		default:
			return -1;
	}
}

void
CL_FirePredict_Init(void)
{
	cl_predict_fire = Cvar_Get("cl_predict_fire", "1", CVAR_ARCHIVE);
	CL_FirePredict_Reset();
}

void
CL_FirePredict_Reset(void)
{
	memset(&fire, 0, sizeof(fire));
	memset(learned_flash, 0, sizeof(learned_flash));
}

/* Called after every server frame: gives up on a shot the server never
 * confirmed. The pistol fires one frame after the press, other weapons in
 * the frame that receives it, so two frames past the acknowledgement is
 * enough. */
void
CL_FirePredict_Frame(void)
{
	if (!fire.pending)
	{
		return;
	}

	if (!fire.ack_frame && cls.netchan.incoming_acknowledged >= fire.press_sequence)
	{
		fire.ack_frame = cl.frame.serverframe;
	}

	if ((fire.ack_frame && cl.frame.serverframe > fire.ack_frame + 2) ||
		(cls.realtime - fire.press_time > 1000))
	{
		fire.pending = false;
	}
}

void
CL_FirePredict_Press(void)
{
	const player_state_t *ps = &cl.frame.playerstate;
	int gun = ps->gunindex;

	if (!cl_predict_fire || !cl_predict_fire->value || cls.state != ca_active ||
		!cl.frame.valid || cls.key_dest != key_game || SS_IsSessionActive())
	{
		return;
	}

	/* One shot in flight at a time, and only on a frame newer than the last
	 * confirmed one, so its STAT_WEAPON_READY already counts that shot. */
	if (fire.pending || cl.frame.serverframe <= fire.confirm_frame ||
		!ps->stats[STAT_WEAPON_READY] || gun <= 0 || gun >= MAX_MODELS ||
		!learned_flash[gun])
	{
		return;
	}

	fire.pending = true;
	fire.press_sequence = cls.netchan.outgoing_sequence;
	fire.ack_frame = 0;
	fire.press_time = cls.realtime;
	fire.weapon = learned_flash[gun] - 1;
	CL_PlayMuzzleFlash(cl.playernum + 1, fire.weapon);
}

int
CL_FirePredict_Confirm(int entnum, int weapon)
{
	int gun = cl.frame.playerstate.gunindex;
	qboolean was_pending = fire.pending;

	if (entnum != cl.playernum + 1 || SS_IsSessionActive() || !IsWeaponFlash(weapon))
	{
		return weapon;
	}

	if (gun > 0 && gun < MAX_MODELS)
	{
		learned_flash[gun] = (short)(OneRound(weapon) + 1);
	}

	fire.pending = false;
	fire.confirm_frame = cl.frame.serverframe;

	if (!was_pending || OneRound(weapon) != fire.weapon)
	{
		return weapon;
	}

	return RoundsAfterFirst(weapon);
}
