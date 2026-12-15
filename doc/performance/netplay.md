# Netplay timing tests

## What caused the stutter

On a 60 fps listen host, waiting for the next local input packet turned a
25 ms simulation interval into alternating 17 and 33 ms intervals. A fast
server now checks its own deadline between local frames. When a blocking
display swap spans two deadlines, the loop can run one extra tick. Longer
stalls discard excess time to bound the work per frame.

Even a perfectly paced server can receive one input command before one tick
and two before the next. The original jitter buffer smoothed the arrival
times of snapshots but reproduced these uneven steps in the positions
inside them. The host bypassed that buffer entirely. Both views now blend
the player poses at two playback times, at most 25 ms apart. On a steady
40 Hz stream, this averages out the alternating steps at a cost of 12.5 ms
of extra visual delay. The two times converge if the buffer runs dry.
Body animation and attached effects follow the displayed pose.

Local prediction replays input after the command acknowledged by the
snapshot. A separate reliable message can acknowledge newer input while
the displayed movement state is still older. Using the message's
acknowledgement could briefly omit movement from the replay.

The server sends many first-person animation values only once per 100 ms
game step. Blending them for 25 ms and holding them for the next 75 ms
caused visible stepping even on the host. Local sway now follows predicted
motion each draw. Camera offsets and authored model transitions blend on
the render clock. A new recoil impulse is visible even when a display
frame outlasts its decay. The first shot still needs server confirmation
before prediction can learn that model's flash and animation.

Flight, rotor motion and the pilot's position now advance together at the
server tick rate. Camera turns respond to local input and use a collision
trace from the displayed hull. Flight stays server-authoritative. Smaller
steps can change the path slightly during acceleration. The tick tests
check speed and turn limits at all three supported rates.

## Local UDP measurements

These are observations from one before and one after run per setup on
Linux, using separate game processes and the Toy Room map. The comparison
builds logged the other player's rendered position and yaw before scene
submission. Both players held forward and turn at a configured 95 degrees
per second. An IPv4 loopback relay applied a seeded, independently sampled
21–55 ms one-way delay in each direction and randomly dropped 2% of packets
over 20 bytes after connection setup. The clients used offscreen software
OpenGL at 320 × 240 without VSync. A dedicated server had two 120 fps
clients. A 60 fps listen host had one 120 fps joining client.

The table counts consecutive draws with unchanged yaw during the continuous
turn. It excludes the first 120 visible samples, gaps over 20 ms and changes
of observed player. The angular speed standard deviation measures how much
the turn sped up and slowed down. Positions also depended on spawning,
wall contact and collisions, so yaw gives the cleaner comparison.

| View | Unchanged yaw before | After | Angular speed SD before | After |
| --- | ---: | ---: | ---: | ---: |
| Listen host watching guest | 11.06% | 0.00% | 56.7°/s | 29.2°/s |
| Guest watching host | 0.36% | 0.00% | 33.0°/s | 15.3°/s |
| Dedicated server, client 1 | 8.87% | 0.16% | 55.2°/s | 30.9°/s |
| Dedicated server, client 2 | 7.66% | 0.00% | 52.5°/s | 31.0°/s |

The listen server's 5th–95th percentile tick intervals went from
16.67–33.35 ms to 24.99–25.01 ms after excluding 60 startup ticks.
The average was close to 40 Hz in both runs. A blocked renderer can still
delay a tick because simulation and drawing share a thread. Real Internet
routes, long outages, hardware VSync and headset feel were outside this test.

In a separate check of the release binaries, four 60 fps clients moved,
turned and fired on the dedicated server. Each connection had its own
random delay and loss sequence. All four completed 720 frames. Each logged
one prediction correction just after joining. No client reported a missing
delta frame or command history overrun, and the server averaged 40 Hz.

## Bandwidth and loss

In a separate synthetic test at 40 Hz and 40,000 bytes/s, each scheduled
send offered 1,450 bytes of events plus a snapshot. Across 600 ticks the
longest gap went from 375 ms to 50 ms, with 600,763 and 600,744 total
payload bytes respectively. The server now spreads skips across time,
omits unchanged wide entity IDs, and compares positions and angles at wire
precision. A large reliable message can travel separately. If an unreliable
effects batch still cannot fit, the movement snapshot takes priority.
The existing protocol versions and packet size limit are unchanged.

## Repeating the checks

Run these from the repository root. The tests exercise production code
with controlled timing, packet contents, local inputs and rendering stubs.
They do not require a public server.

```sh
sh tests/rate/run_tests.sh
sh tests/performance/run_frame_pacing_tests.sh
sh tests/fire_predict/run_tests.sh
sh tests/tickrate/run_tests.sh
sh tests/helicopter/run_tests.sh
sh tests/performance/run_effects_tests.sh
sh tests/lagcomp/run_tests.sh
```

For a live comparison, use the [multiplayer diagnostics](../060_multiplayer.md#network-movement)
on both machines. Compare a constant turn and a straight run before testing
starts, stops, respawns and helicopter turns near walls. Keep the same map,
frame cap and server settings across runs.
