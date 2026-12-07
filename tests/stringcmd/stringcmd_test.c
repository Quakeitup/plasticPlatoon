/* A spawned client may send 60 string commands a second, 60 in a burst, at
 * any server frame rate. */
#include "../../src/server/header/sv_budget.h"
#include <assert.h>
#include <stdio.h>

/* Commands a client that sends one every frame gets through in `seconds`,
 * starting with an empty budget. */
static int
Accepted(int fps, int seconds)
{
	int tokens = 0, accepted = 0;

	for (int frame = 1; frame <= fps * seconds; frame++)
	{
		tokens = SV_StringCmdTokens(tokens, frame, fps);
		for (int sent = 0; sent < 100; sent++)
		{
			if (tokens > 0)
			{
				tokens--;
				accepted++;
			}
		}
	}

	return accepted;
}

int
main(void)
{
	static const int rates[] = {10, 20, 40};

	for (int i = 0; i < 3; i++)
	{
		int accepted = Accepted(rates[i], 10);

		printf("  %d Hz: %d commands accepted in 10 s of flooding\n", rates[i], accepted);
		assert(accepted == 600);
	}

	/* an idle client saves up a burst, no more */
	{
		int tokens = 0;

		for (int frame = 1; frame <= 400; frame++)
		{
			tokens = SV_StringCmdTokens(tokens, frame, 40);
		}
		assert(tokens == STRINGCMD_BURST);
	}

	puts("String commands: 60 a second at 10, 20 and 40 Hz");
	return 0;
}
