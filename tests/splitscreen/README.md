# Split-screen checks

Build the SDL2 release, then run the production-code regression suites.

```sh
make -j4 all
sh tests/input/run_event_tests.sh
sh tests/splitscreen/run_state_tests.sh
sh tests/splitscreen/run_sound_delivery_tests.sh
sh tests/sound/run_tests.sh
python3 tests/input/test_controller_migration.py
```

The real-client smoke test attaches SDL virtual controllers, navigates the
normal menus, checks assignment/readiness/hotplug/launch and independent
gameplay input, and saves screenshots plus a JSON report:

```sh
python3 tests/splitscreen/smoke_lobby.py --size 1280x720 --players 2 --output /tmp/platoon-lobby-check
```

Use `--check-back` to exercise controller-only back/reentry, `--launch f10`
for the keyboard launch shortcut, and `--from-match` to verify switching from
an active solo game (including manual controller swaps). `--players 3` and
`--players 4` cover the larger lobbies. `--menuscale 8` checks scale fitting.

Use `--deathmatch` to check the level selector and `--save-resume --rescue`
to save from Player 1's pause menu, restart the game and verify that both
players regain their position, loadout and Sprue balance. The rescue fixture
enters its test range from the campaign briefing via the host's left shoulder button.

Use `--profiles` to check simultaneous lobby and in-game options, continued
gameplay for the other player, live name and color changes, profile reload,
guest rejoining, hold-to-confirm Drop Out, and host-only match exit. Run at `--players 4 --size 240x240` to cover small quadrants.

Use `--gamebird-lan` to run the packaged host settings with real UDP
connections on 127.0.0.1. The test requests 16 seats, checks the advertised
occupancy, fills the available seats and checks that the ninth player is
refused. Without bots it also replaces a dropped local player with a LAN
guest. The team variant includes three bots in the count.

```sh
python3 tests/splitscreen/smoke_lobby.py --gamebird-lan --players 4 --size 240x240
python3 tests/splitscreen/smoke_lobby.py --gamebird-lan --team-deathmatch --players 4 --size 240x240
```

For SDL3, build the client and renderer with `make WITH_SDL3=yes` in a fresh
checkout, then run the same test against that release directory.

```sh
python3 tests/splitscreen/smoke_lobby.py --sdl 3 --release-dir /path/to/release \
  --profiles --players 4 --size 240x240 --output /tmp/platoon-sdl3-options
```

Use the SDL3 `pkg-config` search path and runtime library path if SDL3 is
installed in a custom prefix.

Use `--input-parity` with two controllers to compare travel, turn angle and
movement packet counts at 120 render FPS and 25 packet FPS. Both controllers
run by default. The test holds and releases each left-stick click independently
to verify walking and the return to running.

Use `--rescue` to start the Quartermaster test range in campaign co-op. The
test uses separate virtual pads to down and revive the host and checks that
the other viewports never show the active revive progress bar. The two-player
run also covers bleed-out, chase view, and checkpoint redeployment. The smoke
test shortens bleed-out to eight seconds. The server tests use the 25-second
default.

~~~sh
sh tests/coop_rescue/run_tests.sh
python3 tests/splitscreen/smoke_lobby.py --rescue --players 2 --size 640x360 --output /tmp/platoon-rescue-two
python3 tests/splitscreen/smoke_lobby.py --rescue --players 4 --size 240x240 --output /tmp/platoon-rescue-four
~~~

For a manual playtest, start a new co-op game and enter `gamemap pp_quartermaster_test`
in the host console.
Use `kill` in the host console after five seconds to down the host in the
staging area. An adjacent teammate can hold Use with E, controller West, or
Game Bird Modifier. Release partway through, then hold for a full revive.
Down the host again and let the timer expire. The remaining player can touch
the west wall just beyond the armor in the southwest staging area to redeploy
the host. Repeat the bleed-out and take the green Backyard Exit to test the
mission transition after the checkpoint has been spent.

| Server setting | Default |
| --- | --- |
| `pp_coop_bleedout_seconds` | 25 |
| `pp_coop_revive_seconds` | 2 |
| `pp_coop_revive_health_percent` | 30 |

Map authors can fire a `target_platoon_checkpoint` from a safe route or a
scripted encounter clear. Set its `target` to the shared `targetname` of
the `info_notnull` spawn pads. Space the pads like co-op starts and place
enough for the squad. The checkpoint is spent on first activation. Blocked
pads are skipped. Players still waiting when the mission ends return through
the existing transition.

The handheld escape regression loads Game Bird bindings at 240×240 with one
controller, covering ready cancellation, B/Select back, blocked Start before
everyone is ready, host-only cancellation back to match settings, and live
keyboard-host name editing alongside a gamepad guest's options:

```sh
python3 tests/splitscreen/smoke_single_pad.py --output /tmp/platoon-one-pad-check
```

Use `--client /path/to/quake2` to run the same inputs on another build with
the same split-screen state layout.

It needs SDL2 2.24 or newer, an unstripped client, the GL1 renderer and game
module in `release`, and the bundled asset archive. It runs with an isolated
portable configuration and an offscreen software GL driver. The test reads
state using the executable's own symbol table; rebuild after header changes
so the fixture and executable agree. It never changes game state directly.

Virtual controllers validate routing and flow. Physical controller drivers,
mappings, wireless connections, and rumble require hardware testing.
