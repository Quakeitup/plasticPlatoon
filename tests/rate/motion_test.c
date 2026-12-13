/* Deterministic packet arrival and remote player playback regressions. */
#include "../../src/client/header/remote_motion.h"
#include "../../src/server/header/server.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static remote_motion_t motion;
static entity_state_t player = {.number = 2, .modelindex = 255};

static void
Sample(int time, unsigned now, float x)
{
	CL_RemoteSnapshot(&motion, time, 25, now);
	player.origin[0] = x;
	CL_RecordRemotePlayer(&motion, &player);
}

static float
Position(unsigned now)
{
	vec3_t origin;
	CL_AdvanceRemoteMotion(&motion, now);
	assert(CL_RemotePose(&motion, 2, origin, NULL));
	return origin[0];
}

static void
TestContinuity(void)
{
	vec3_t pos, angles;
	player.angles[YAW] = 350;
	Sample(100, 10, 0);
	player.angles[YAW] = 10;
	Sample(125, 35, 25);
	CL_AdvanceRemoteMotion(&motion, 45);
	assert(CL_RemotePose(&motion, 2, pos, angles));
	assert(pos[0] == 10 && angles[YAW] == 358);
	/* A batch must not skip the first segment or jump to the latest pose. */
	Sample(150, 45, 50);
	assert(Position(45) == 10);

	/* Bridge a lost snapshot, but not a genuine visibility gap. */
	Sample(200, 95, 100);
	assert(Position(95) > 50 && Position(95) < 100);
	CL_RemoteSnapshot(&motion, 225, 25, 120);
	assert(!CL_RemotePose(&motion, 2, pos, NULL));
	Sample(250, 145, 125);
	assert(Position(145) == 125);
	player.event = EV_PLAYER_TELEPORT;
	Sample(275, 170, 5);
	assert(Position(170) == 5);
	player.event = 0;
	Sample(300, 195, 500);
	assert(Position(195) == 500);
	assert(Position(500) == 500); /* do not extrapolate on stall */
	Sample(325, 700, 525);
	assert(Position(700) == 525);
	Sample(25, 725, 500);
	assert(Position(725) == 500);
	assert(!CL_RemotePose(&motion, MAX_CLIENTS + 1, pos, NULL));
	assert(!CL_RemotePose(&motion, 1, pos, NULL));
}

static void
TestJitter(int tick)
{
	/* A player moving at 200 units/sec. Simulate variable delivery times,
	 * occasional drops, a 100 Hz display and wrapping local milliseconds. */
	static const int delay[] = {36, 40, 54, 35, 40, 30, 49, 33};
	unsigned start = UINT_MAX - 400;
	int next = 0, stalls = 0;
	float previous = 0;
	memset(&motion, 0, sizeof(motion));
	for (int now = 0; now < 10000; now += 10)
	{
		while (next * tick + delay[next % ARRLEN(delay)] <= now)
		{
			int time = next++ * tick;
			if (next % 37 == 0)
				continue;
			CL_RemoteSnapshot(&motion, time, tick, start + now);
			player.origin[0] = time * 0.2f;
			CL_RecordRemotePlayer(&motion, &player);
		}
		if (!motion.interval)
			continue;
		float x = Position(start + now);
		assert(x >= previous && x <= player.origin[0]);
		if (now >= 500)
		{
			/* A missing 10 Hz packet can make the newest available pose
			 * 250 ms old. Hold it instead of extrapolating, then catch up. */
			assert(now - x * 5 <= tick + 160);
			assert(x - previous <= 2.17f); /* at most 8% above normal speed */
			stalls += x == previous;
		}
		previous = x;
	}
	assert(stalls < 40);
}

int main(void)
{
	static server_static_t server;
	for (int i = 0; i < 1000; i++)
		SV_AdvanceClock(&server, 937);
	assert(server.realtime == 937 && server.realtime_remainder == 0);

	TestContinuity();
	TestJitter(25);
	TestJitter(50);
	TestJitter(100);
	puts("Remote motion: jitter, drops, batches, teleports and server timing passed");
	return 0;
}
