/*
 * The rate (bytes a second) a server holds a client to: what the client
 * asked for, at least sv_minrate and at most sv_maxrate. Old configs still
 * carry the 8000 default from dial-up days, so the floor matters.
 *
 * GPL version 2 or later.
 */

#ifndef SV_RATE_H
#define SV_RATE_H

#include <stdlib.h>

/* `requested` is the userinfo "rate" value ("" when the client sent none);
 * a maxrate below 100 means no ceiling. */
static inline int
SV_ClientRate(const char *requested, int minrate, int maxrate)
{
	int rate = (requested && requested[0]) ? (int)strtol(requested, NULL, 10) : 5000;

	if (minrate < 100)
	{
		minrate = 100;
	}

	if (rate < minrate)
	{
		rate = minrate;
	}

	if (maxrate >= 100 && rate > maxrate)
	{
		rate = maxrate;
	}

	return rate;
}

#endif
