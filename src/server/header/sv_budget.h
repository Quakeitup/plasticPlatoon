/*
 * String-command budget of a spawned client (kill, weapon cycling, say, ...):
 * each one runs game code, so a client gets STRINGCMD_REFILL more every
 * 100 ms, up to STRINGCMD_BURST, whatever the server frame rate.
 *
 * GPL version 2 or later.
 */

#ifndef SV_BUDGET_H
#define SV_BUDGET_H

#define STRINGCMD_REFILL 6
#define STRINGCMD_BURST 60

/* The tokens after server frame `framenum` of a server running `fps` frames
 * a second: the refill comes once per 100 ms, not once per frame. */
static inline int
SV_StringCmdTokens(int tokens, int framenum, int fps)
{
	int frames_per_step = fps > 10 ? fps / 10 : 1;

	if (framenum % frames_per_step)
	{
		return tokens;
	}

	tokens += STRINGCMD_REFILL;
	return tokens > STRINGCMD_BURST ? STRINGCMD_BURST : tokens;
}

#endif
