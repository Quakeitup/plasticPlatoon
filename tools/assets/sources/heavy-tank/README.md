# H-07 heavy tank

Edit `hull.sculta` for the open tracks, wheels, fenders and deck, or
`turret.sculta` for the turret shell, cupola, sights and guns. The builder
prepends `common.sculta` to each scene. Keep the part names in sync with
`tools/assets/heavy_tank_finish.py`, which places the stencils, wheel faces,
grilles and track pads on the shared 256 × 256 atlas. The Sculta materials
give a rough preview of the paint.

## Rebuild

Run from the repository root with NumPy and Pillow installed. After changing
a scene, put Sculta 0.4.8-dev on PATH and run

```sh
python3 tools/assets/build_heavy_tank.py --export-sculta --review
```

The exporter evaluates both scenes in strict mode, runs `sculta inspect` and
leaves the assembled sources, previews and reports under `build/tank-export/`.
Keep both GLBs and `exports.json` here with the source changes. For a paint
edit or a rebuild without Sculta, omit `--export-sculta`. The builder rejects
out-of-date exports.

Review the textured, decoded MD2s in `tools/assets/review/heavy-tank.png`.
After an edit, [refresh the paints and both mission archives](../../README.md#sculta-vehicles)
and run the checks.

```sh
python3 tools/assets/build_heavy_tank.py --verify
python3 tests/assets/test_heavy_tank.py
python3 tools/assets/build_color_variants.py --verify
```

`tools/assets/build_heavy_tank.py` retains the original procedural mesh
helpers and palette for other asset builders. The active tank uses
`heavy_tank_sculta.py` for mesh import and normal seams.

## Game coordinates and cost

X points forward, Y left and Z up. The tracks touch Z = −24. The turret
pivots at (0, 0, 24) in hull space. The main and coaxial muzzle centers
are (80, 0, 8) and (50, −13, 8) in turret space. Leave room above the
headlamps and fenders for the driver's full 20° downward pitch at any yaw.

| Part | Triangles | Render vertices |
| --- | ---: | ---: |
| Hull | 1,224 | 2,070 |
| Turret | 512 | 897 |
| Total | 1,736 | 2,967 |

Both parts use one static `idle01` frame and share
`models/monsters/plastic_tank/tan.png`. See `tools/assets/heavy-tank-manifest.json`
for the packed bounds, input hashes and per-model statistics.
