# Plastic Tank Battle Range

Build the client, game module, and runtime packages before launching the range.

```sh
make -j4 DEBUG= client game ref_gl1 ref_gl3 assets
./release/quake2 +exec tank_test.cfg
```

The `assets` target copies the committed test-range PK3s (including their launch
configs) into `release/baseq2`, alongside the main asset pack.

From a running game, open the console and run `exec tank_test.cfg`. In an
existing single-player session you can also run `map pp_tank_test`. The range
requires the updated game module and client and the main Plastic Platoon asset
pack. Restart the game after installing the updated PK3.

The tank is straight ahead in the protected supply bay. The jeep is parked to
its right. Walk up to either vehicle and press **E** to board it in third-person
view. Both vehicles take on your soldier's color and have their own health.
When a vehicle explodes, its driver is killed.

| Action | Default keyboard and mouse | Default gamepad |
| --- | --- | --- |
| Board or exit | E | West face button |
| Drive forward or reverse | W or S | Left stick up or down |
| Steer | A or D | Left stick left or right |
| Jeep handbrake | Space | South face button |
| Aim the tank turret | Mouse | Right stick |
| Fire the tank cannon | Left mouse button | Right trigger |
| Fire the tank machine gun | Right mouse button | Left trigger |

The gold arrow points in the hull's forward direction relative to your view.
Try releasing the throttle and turning in place while keeping the turret
pointed at the supply bay. Push forward when the arrow points down your lane.

Either side door leads to an arena with three tan tanks in the center, west
rear lane, and northeast lane. They pursue and fire rockets on every difficulty.
Use the barricades for cover and the wide lanes to turn and flank them. The
supply bay and flanks also have infantry supplies, including a rocket launcher,
M60, armor, health, and ammunition. Defeating all three enemies displays
“ARMOR RANGE CLEAR.” Run `map pp_tank_test` to reset. In co-op, players can drive
the tank and jeep at the same time.

The ready-to-use `operation-tank-test.pk3` includes the compiled map, editable
source, launch config, Sandkeep materials used by the range, both vehicles and
their paint variants, the green rocket model and skin, and M60 audio.

The source can be regenerated with standard Python 3, without third-party
packages. Regeneration overwrites manual edits to the generated MAP.

```sh
python3 tools/maps/generate_tank_test.py
./compile_map.sh --source maps/source/pp_tank_test.map \
  --basedir baseq2 \
  --tool "$Q2TOOL" \
  --profile release --threads 4 --output-dir baseq2/maps
python3 tools/maps/generate_tank_test.py --verify
python3 tools/assets/build_color_variants.py
python3 tools/assets/build_jeep.py
python3 tools/maps/package_tank_test.py
```

Set `Q2TOOL` to your installed q2tool executable. The compiler's asset directory must contain the existing Sandkeep WALs and an
authentic `pics/colormap.pcx`. The source uses those materials without changing
their artwork. Release compilation runs BSP, full VIS and RAD and rejects leaks
or missing compile textures. The compiled level is `baseq2/maps/pp_tank_test.bsp`;
compiler logs and the build manifest are in `build/maps/pp_tank_test`.

Verification reads the compiled BSP independently of the brush writer. It
checks source and BSP entity agreement, boarding approaches, both vehicle exits,
spawn and pickup clearance, flank and pursuit routes, and 648 enemy muzzle
checks across the full turret sweep at -10, 0 and +10 degrees pitch. It also
checks that the supply bay shields all player starts from initial rocket fire,
and verifies skill settings, target wiring, visibility, and lightmaps. Results
and exact source and BSP hashes are saved to
`build/maps/pp_tank_test/verification.json`.

Packaging requires passing verification for the exact source and BSP. It bundles
the skins from the MD2 skin tables and the player paint variants, writes identical
archives to `baseq2` and `release/baseq2`, and records the file hashes in
`build/maps/pp_tank_test/package.json`. Add `--install-user` to install the same
archive into `~/.yq2/baseq2`.

For close-up renderer checks after building the client, renderer and game module:

```sh
python3 tools/maps/capture_sandkeep.py --source release --map-name pp_tank_test \
  --map baseq2/maps/pp_tank_test.bsp --materials baseq2 \
  --label tank-gl3 --views tools/maps/tank_test_views.json
```

Repeat with `--renderer gl1` and a fresh `--label` for GL1. This optional check
uses Xvfb and local loopback sockets; Pillow adds a contact sheet.
