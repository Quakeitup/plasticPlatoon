/* Exercise the actual VR client state machine without a headset or a server. */
#include "../../src/client/cl_splitscreen.h"
#include <assert.h>

cvar_t *Cvar_Get(const char *name, const char *value, int flags) { return NULL; }
void Cvar_SetValue(const char *name, float value) { assert(value == 0); }
void Z_Free(void *ptr) { free(ptr); }

int main(void)
{
	ss_match_config_t match = {0};
	ss_viewport_t views[SS_MAX_LOCAL_PLAYERS];

	assert(SS_GetTransport() == SS_TRANSPORT_LOCAL);
	assert(SS_GetPlayerCount() == 1);
	SS_SetTransport(SS_TRANSPORT_INTERNET);
	assert(SS_GetTransport() == SS_TRANSPORT_INTERNET);
	SS_SetTransport(SS_TRANSPORT_SPLITSCREEN);
	assert(!SS_IsSplitScreenSelected());
	assert(SS_GetTransport() == SS_TRANSPORT_LOCAL);

	SS_SetPlayerCount(4);
	SS_SetPendingMatch(&match);
	SS_BeginJoinLobby(1);
	SS_BeginLobby();
	SS_BeginSession(true);
	assert(SS_GetPlayerCount() == 1);
	assert(!SS_HasPendingMatch());
	assert(!SS_IsLobbyActive());
	assert(!SS_IsSessionActive());
	assert(!SS_GetState()->enabled);

	SS_CalcViewports(4, 1024, 900, views);
	assert(views[0].active && views[0].w == 1024 && views[0].h == 900);
	for (int i = 1; i < SS_MAX_LOCAL_PLAYERS; i++)
	{
		assert(!views[i].active && !views[i].black_fill);
	}

	SS_SetTransport(SS_TRANSPORT_INTERNET);
	SS_ResetState();
	assert(SS_GetTransport() == SS_TRANSPORT_LOCAL);
	assert(SS_GetPlayerCount() == 1);
	puts("VR state passed with one local player and LAN/Internet transports");
	return 0;
}
