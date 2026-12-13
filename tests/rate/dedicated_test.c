/* Dedicated servers must poll independently of the client's saved FPS cap. */
#include "../../src/common/frame.c"
#include "../../src/server/header/server.h"
#include <assert.h>

jmp_buf abortframe;
static server_static_t clock_state;
static int frames;

void Cbuf_AddText(char *text) {}
void Cbuf_Execute(void) {}
char *Sys_ConsoleInput(void) { return NULL; }
int SV_FPS(void) { return 40; }

void SV_Frame(int usec)
{
	SV_AdvanceClock(&clock_state, usec);
	if (clock_state.realtime >= (frames + 1) * 25)
	{
		assert(clock_state.realtime == (frames + 1) * 25);
		++frames;
	}
}

int main(void)
{
	cvar_t zero = {0}, rate = {.value = 60};
	fixedtime = timescale = &zero;
	cl_maxfps = &rate;
	for (int i = 0; i < 2000; ++i)
		Qcommon_Frame(500);
	assert(frames == 40);
	return 0;
}
