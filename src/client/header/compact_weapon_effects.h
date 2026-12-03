#ifndef PP_COMPACT_WEAPON_EFFECTS_H
#define PP_COMPACT_WEAPON_EFFECTS_H

#include "../cl_splitscreen.h"

/* Four small views share the cost of every automatic-fire impact and flash. */
static inline qboolean
CL_UseCompactWeaponEffects(void)
{
	return SS_IsSessionActive() && SS_GetPlayerCount() == 4 &&
		viddef.width > 0 && viddef.width <= 320 &&
		viddef.height > 0 && viddef.height <= 240;
}

#endif
