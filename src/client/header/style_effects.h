/* Cosmetic effects share the server-supplied client loadout. */
#ifndef PP_STYLE_EFFECTS_H
#define PP_STYLE_EFFECTS_H

#include "client.h"

extern cvar_t *cl_stylefx;

static inline const clientinfo_t *
CL_StyleOwner(int player, unsigned effect)
{
	if (!cl_stylefx || !cl_stylefx->value || player < 0 || player >= MAX_CLIENTS)
		return NULL;
	const clientinfo_t *ci = &cl.clientinfo[player];
	return (ci->style & effect) ? ci : NULL;
}

/* Bright inks in the game's 6x6x6 RGB palette, in collection order. */
static inline int
CL_FinishAccent(int finish)
{
#define INK(r, g, b) ((r) * 36 + (g) * 6 + (b))
	static const byte accents[BAG_PRESTIGE + 1] = {
		INK(2, 5, 4),
		INK(5, 4, 2), INK(0, 5, 5), INK(5, 2, 0), INK(3, 5, 5),
		INK(5, 2, 4), INK(3, 1, 5), INK(2, 5, 1), INK(5, 4, 1),
		INK(5, 4, 0), INK(1, 5, 4), INK(3, 5, 0), INK(5, 1, 0),
		INK(4, 4, 5), INK(5, 1, 5), INK(2, 5, 5), INK(5, 3, 1)
	};
#undef INK
	return accents[(finish >= 0 && finish <= BAG_PRESTIGE) ? finish : 0];
}

#endif
