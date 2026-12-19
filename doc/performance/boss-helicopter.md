# Sandkeep armored boss helicopter

The [Sculta B-01](../../tools/assets/sources/boss-helicopter/README.md)
uses the dedicated `models/monsters/plastic_boss/` paths. Its twin canted
fins, six-blade rotor, engine shields and rank chevrons distinguish the
boss from the H-17 and the T-07. The two body skins show intact and
battle-damaged armor. The same three enemy-color overrides remain in use.

| Assembly | Triangles | Render vertices |
| --- | ---: | ---: |
| Previous dedicated boss | 992 | 1,864 |
| B-01 body | 884 | 1,429 |
| B-01 rotor | 104 | 196 |
| B-01 combined | 988 | 1,625 |

The original shared aircraft had 2,991 triangles. Its compatibility files
remain intact. The B-01 retains pose zero, client rotor spin, gun and rocket
offsets, the gameplay collision box and the original mission envelope.
The two recessed cannons and four launcher lips are checked on the packed
model. Geometry counts exclude effects and do not measure device frame rate.

## Combat

Fresh bosses default to 4,000 health (regular attack helicopter: 500), twice the
previous boss health. Explicit map health values are respected. Twin cannons
deal 8 damage per bullet instead of 6; rockets deal 65 damage at speed 650
instead of 50 at speed 500. The old attack wind-up is retained. At half health
the rocket animation adds another four-rocket salvo six ticks after the first,
followed by a 1.2-second recovery. Machinegun attacks have at most three short
bursts before their recovery, and phase two chooses rockets more frequently.

Hits below 25 damage still hurt and update damaged paint but do not interrupt
the attack. Larger hits retain the existing pain response/cooldown. Shots
recheck a live visible target and trace from their actual muzzle to the target;
blocked bores, a lost target or targets within 280 horizontal units suppress
rocket fire. Damage, cadence, wind-up and cover behavior are verified in the
production game harness. Final difficulty balance still requires playtesting.

The existing death-target sequence opens the objective route. The crashing
boss loses its flying flag and falls with normal toss physics before its
explosion burst and cleanup. Crash callbacks are registered for saving. Loading
an existing boss refreshes only model indices, preserving health, AI/animation,
fight progress and a rotor already detached during the terminal crash burst.

## Build and verification

```sh
python3 tools/assets/build_boss_helicopter.py
python3 tools/assets/build_boss_helicopter.py --verify
python3 tests/assets/test_boss_helicopter.py
python3 -S tools/assets/verify_boss_helicopter_runtime.py
tests/helicopter/run_tests.sh
tests/sandstorm/run_tests.sh
tests/performance/run_effects_tests.sh
make -j4 all
python3 tools/performance/capture_boss_helicopter.py --output build/boss-helicopter-qa-gl3 --renderer gl3
```

The authored-owner entry excludes these assets from legacy conversion. Both
Make and CMake verify them. Asset tests cover deterministic outputs, skins,
path limits, closed components, normals/winding, quantization, budgets, bounds,
muzzle anchors and pigment exclusions. Game tests cover both phases, timed
follow-up, bounded gun bursts, cover/target/range safety, pain responses, old
save media migration, saves during attack/crash, death objectives and cleanup.
The regular helicopter suite passes too. Render regressions compare all three
legacy/dropship/boss body/rotor pairs in four views on GL1, GL3 and software.

### Historical checks for the previous dedicated boss

`build/boss-helicopter-qa-gl3-final/report.json` passes eight native views, exact
registered red body/rotor/damaged skins, spinning rotor, wind-up, eight observed
phase-two rockets and crash cleanup. It also loads the unchanged packaged
Sandkeep BSP, wakes its actual boss and verifies 4,000 health, the new rendered
models and its `boss_down` death-target wiring. The mission scene bypasses
earlier objective gates for inspection; it is not a complete level playthrough.
The gallery uses native entity lighting; the synthetic room is very brightly
lit. `build/boss-helicopter-mesh-review.png` is an offline actual-MD2 review,
not an in-game lighting capture.

`build/boss-helicopter-qa-gl1-final/report.json` and
`build/boss-helicopter-qa-soft-final/report.json` pass four-view smoke checks,
including both skin indices, rotor spin, eight rockets and crash cleanup. All
three final captures exit zero and explicitly verify pose-zero presentation;
their console logs contain no invalid-frame warnings.

Source/release core packages match SHA256
`c075b911799026bcdc114f6decc8dc1b8bc65a84dc26ef426efc2cd61f1c0a58`;
both verify 984 assets and 129 image references. No Sandkeep map or mission
archive was regenerated or edited.
