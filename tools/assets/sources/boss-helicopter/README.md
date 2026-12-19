# B-01 Sandkeep boss helicopter

The twin fins, six-blade rotor, skull crest and double chevrons identify the
boss from a distance. The game switches the body to the second skin below
half health. Chips, scorched panels, a failed light and cracked glazing use
the existing skin slot. The main rotor keeps the original red slot.

| Part | Triangles | Position vertices | Render vertices |
| --- | ---: | ---: | ---: |
| Body | 884 | 1,238 | 1,429 |
| Main rotor | 104 | 174 | 196 |
| Total | 988 | 1,412 | 1,625 |
| Previous boss | 992 | 1,680 | 1,864 |

## Rebuild

Edit `body.sculta` and `main_rotor.sculta` in mission coordinates with X
forward, Y left and Z up. The builder prepends `common.sculta` to each.
Keep the named parts in sync with [boss_sculta.py](../../boss_sculta.py)
and [boss_finish.py](../../boss_finish.py). The former controls normal
seams and the latter maps both 256 × 256 paint schemes. The six blades
have separate material names in Sculta to preserve their explicit rotations
in the flattened scene.

Run from the repository root with NumPy, Pillow and Sculta 0.4.8-dev on PATH.

```sh
python3 tools/assets/build_boss_helicopter.py --export-sculta
python3 tools/assets/build_boss_helicopter.py --verify
python3 tests/assets/test_boss_helicopter.py
python3 -S tools/assets/verify_boss_helicopter_runtime.py
make -j4 all
```

The exporter assembles each scene under `build/boss-export`, generates
a four-view preview, and runs the equivalent of the following commands
in that directory.

```sh
for name in body main_rotor; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

Keep the two GLBs and `exports.json` alongside the editable sources.
Omit `--export-sculta` for an offline rebuild or a paint change. The builder
checks the sources against the pinned exports. The earlier mesh and atlas
recipes remain in [boss_helicopter_geometry.py](../../boss_helicopter_geometry.py)
and [build_boss_helicopter.py](../../build_boss_helicopter.py). See the
[comparison workflow](../../README.md#boss-helicopter-and-friendly-transport)
for the textured models and in-game views.

## Compatibility

Both meshes carry a single `stand02` frame. The client maps the rotor axle
(0, 0.25, 81.3) to the body's socket (−3.9, 0.5, 81.3). The two cannon
openings are at (60, ±15, 50) and the four rocket openings are at
(0, ±40, 45) and (0, ±45, 45). Tests check the quantized lips and recesses,
clearance through the full rotor sweep, winding, bounds and skin paths.
The standard package build regenerates the boss's three enemy-color images.
