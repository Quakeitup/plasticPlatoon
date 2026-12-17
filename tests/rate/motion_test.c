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
	assert(CL_RemoteTrackPose(&motion, &motion.players[1], motion.cursor, pos, angles));
	assert(pos[0] == 10 && angles[YAW] == 358);
	assert(CL_RemotePose(&motion, 2, pos, angles));
	assert(pos[0] == 5 && angles[YAW] == 354);
	/* A batch must not skip the first segment or jump to the latest pose. */
	Sample(150, 45, 50);
	assert(Position(45) == 5);

	/* Bridge a lost snapshot, but not a genuine visibility gap. */
	Sample(200, 95, 100);
	float x = Position(95);
	assert(x > 45 && x < 50);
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
TestCommandBatches(void)
{
	/* A listen server can receive zero, one or several movement commands
	 * before a tick. Delivery to the host is otherwise perfectly regular. */
	static const int command_time[] = {0, 16, 50, 50, 100, 116, 150, 183};
	float last = 0, last_raw = 0, error = 0, raw_error = 0;
	int samples = 0;
	memset(&motion, 0, sizeof(motion));
	for (int t = 0; t < 5000; t += 5)
	{
		if (!(t % 25))
			Sample(t, t, (t / 200 * 200 + command_time[t / 25 % 8]) * 0.2f);
		float x = Position(t);
		vec3_t raw;
		assert(CL_RemoteTrackPose(&motion, &motion.players[1], motion.cursor, raw, NULL));
		if (t > 200)
		{
			assert(x > last && x <= raw[0]);
			error += fabsf(x - last - 1);
			raw_error += fabsf(raw[0] - last_raw - 1);
			++samples;
		}
		last = x;
		last_raw = raw[0];
	}
	assert(error < raw_error * 0.55f);
	assert(Position(5200) == player.origin[0]);
	printf("Bunched usercmds: mean speed error %.1f -> %.1f units/s\n",
		raw_error / samples * 200, error / samples * 200);
}

static void
TestAnimation(void)
{
	int frame, old;
	float blend;
	memset(&motion, 0, sizeof(motion));
	player.frame = 7;
	Sample(100, 0, 0);
	player.frame = 8;
	Sample(125, 25, 1);
	/* Skip a snapshot and deliver the next animation step in a burst. */
	Sample(175, 75, 3);
	Sample(200, 100, 4);
	player.frame = 9;
	Sample(225, 100, 5);
	CL_AdvanceRemoteMotion(&motion, 100);
	assert(CL_RemoteAnimation(&motion, 2, &frame, &old, &blend));
	assert(frame == 8 && old == 7 && blend > 0.5f && blend < 0.8f);
	CL_AdvanceRemoteMotion(&motion, 145);
	assert(CL_RemoteAnimation(&motion, 2, &frame, &old, &blend));
	assert(frame == 9 && old == 8 && blend > 0 && blend < 0.25f);
	player.event = EV_PLAYER_TELEPORT;
	Sample(250, 175, 6);
	assert(CL_RemoteAnimation(&motion, 2, &frame, &old, &blend));
	assert(frame == 9 && old == 9);
	player.event = 0;
}

static void
TestAircraft(void)
{
	entity_state_t body = {.number = 501, .skinnum = 3};
	vec3_t origin, angles;
	memset(&motion, 0, sizeof(motion));
	for (int i = 0; i < 3; ++i)
	{
		CL_RemoteSnapshot(&motion, 100 + i * 25, 25, i * 25);
		body.origin[0] = i * 10;
		body.angles[YAW] = i ? 2 : 358;
		remote_pose_t *pose = CL_RecordRemoteAircraft(&motion, &body);
		pose->rotor_phase[0] = (330 + i * 20) % 360;
		pose->rotor_phase[1] = (180 + i * 28) % 360;
	}
	CL_AdvanceRemoteMotion(&motion, 60);
	assert(CL_RemoteAircraftPose(&motion, &body, origin, angles) && origin[0] == 14);
	assert(CL_RemoteRotorPhase(&motion, &body, 0, 0) == 358);
	assert(fabsf(CL_RemoteRotorPhase(&motion, &body, 1, 0) - 219.2f) < .01f);
	/* Switching to another aircraft must not bridge the boarding gap. */
	body.number++;
	assert(!CL_RemoteAircraftPose(&motion, &body, origin, angles));
	CL_RemoteSnapshot(&motion, 175, 25, 75);
	CL_RecordRemoteAircraft(&motion, &body);
	assert(CL_RemoteAircraftPose(&motion, &body, origin, angles) && origin[0] == 20);
	assert(CL_RemoteRotorPhase(&motion, &body, 0, 83) == 83);
	CL_RemoteSnapshot(&motion, 200, 25, 100);
	assert(!CL_RemoteAircraftPose(&motion, &body, origin, angles));
	body.skinnum = MAX_CLIENTS;
	CL_RecordRemoteAircraft(&motion, &body);
	assert(!CL_RemoteAircraftPose(&motion, &body, origin, angles));
}

static void
TestRail(int tick)
{
	entity_state_t car = {.number = 501, .solid = 31, .skinnum = PP_RailMotion(160, 0)};
	entity_state_t item = {.number = 502, .renderfx = RF_PP_RAIL};
	vec3_t origin, angles, cargo, rider;
	assert(CL_IsRailEntity(&car) && CL_IsRailEntity(&item));
	memset(&motion, 0, sizeof(motion));
	/* One lost snapshot followed by a batch, crossing the yaw seam. */
	for (int i = 0; i <= 3; ++i)
	{
		if (i == 1)
			continue;
		CL_RemoteSnapshot(&motion, 100 + i * tick, tick, i ? 2 * tick : 0);
		car.origin[0] = i * tick * 0.16f;
		car.angles[YAW] = i ? 2 : 358;
		item.origin[0] = car.origin[0] - 24;
		CL_RecordRemoteRail(&motion, &item);
		CL_RecordRemoteRail(&motion, &car);
	}
	motion.deck = car.number;
	CL_AdvanceRemoteMotion(&motion, 2 * tick);
	assert(CL_RemoteRailPose(&motion, car.number, origin, angles));
	assert(origin[0] > 0 && origin[0] < 2 * tick * 0.16f);
	assert(fabsf(remainderf(angles[YAW], 360)) < 2);
	assert(CL_RemoteRailPose(&motion, item.number, cargo, NULL));
	assert(fabsf(cargo[0] - origin[0] + 24) < 0.001f);
	/* Pending walk input remains deck-relative even during a bend. */
	VectorSet(rider, car.origin[0] + 10, 0, 70);
	assert(CL_RemoteDeckView(&motion, rider));
	assert(fabsf(hypotf(rider[0] - origin[0], rider[1]) - 10) < 0.001f);
	assert(rider[1] < 0 && rider[2] == 70);
	CL_AdvanceRemoteMotion(&motion, 10 * tick);
	assert(CL_RemoteRailPose(&motion, car.number, origin, angles));
	assert(origin[0] == car.origin[0]);
	CL_RemoteSnapshot(&motion, 100 + 4 * tick, tick, 10 * tick);
	assert(!CL_RemoteRailPose(&motion, item.number, cargo, NULL));
	assert(!CL_RemoteDeckView(&motion, rider));
}

static void
TestDeckTransition(void)
{
	vec3_t view = {0, 0, 70};
	memset(&motion, 0, sizeof(motion));
	CL_DeckTransition(&motion, 100, true, view);
	view[0] = 4;
	CL_DeckTransition(&motion, 125, true, view);
	VectorSet(view, 18, 0, 90);
	CL_DeckTransition(&motion, 150, false, view);
	assert(view[0] == 8 && view[2] == 90);
	for (int i = 1; i <= 7; ++i)
	{
		float last = view[0];
		view[0] = 18 + 4 * i;
		CL_DeckTransition(&motion, 150 + i * 25, false, view);
		assert(view[0] > last);
	}
	assert(view[0] == 46);
	VectorSet(view, 40, 0, 70);
	CL_DeckTransition(&motion, 350, true, view);
	assert(view[0] == 50 && view[2] == 70);
	view[0] = 512;
	CL_DeckTransition(&motion, 375, false, view);
	assert(view[0] == 512);
}

static void
TestJitter(int tick)
{
	/* A player moving at 200 units/sec. Simulate variable delivery times,
	 * occasional drops, a 100 Hz display and wrapping local milliseconds. */
	static const int delay[] = {36, 40, 54, 35, 40, 30, 49, 33};
	entity_state_t car = {.number = 501, .solid = 31, .renderfx = RF_PP_RAIL};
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
			car.origin[0] = time * 0.16f;
			CL_RecordRemoteRail(&motion, &car);
			motion.deck = car.number;
		}
		if (!motion.interval)
			continue;
		float x = Position(start + now);
		vec3_t train, rider = {car.origin[0] + 10, 0, 70};
		assert(CL_RemoteRailPose(&motion, car.number, train, NULL));
		assert(CL_RemoteDeckView(&motion, rider));
		assert(fabsf(rider[0] - train[0] - 10) < 0.001f);
		if (now >= 500)
			assert(fabsf(train[0] - x * 0.8f) < 0.001f);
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
	TestCommandBatches();
	TestAnimation();
	TestAircraft();
	TestRail(25);
	TestRail(50);
	TestRail(100);
	TestDeckTransition();
	TestJitter(25);
	TestJitter(50);
	TestJitter(100);
	puts("Remote motion: jitter, drops, batches, teleports and server timing passed");
	return 0;
}
