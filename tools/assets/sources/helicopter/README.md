# H-17 attack helicopter

The gunship uses a fixed fuselage, four swept main blades and a separate
tail rotor. The landing rails meet the ground at Z = −32. X points forward,
Y points to port and Z points up. The [pilot cabin](../helicopter-cockpit/README.md)
uses the same H-17 identifier and a separate cockpit skin.

| Part | Pivot in body space | Spin axis | Triangles | Render vertices |
| --- | --- | --- | ---: | ---: |
| Body | (0, 0, 0) | Fixed | 1,148 | 1,874 |
| Main rotor | (0, 0, 48) | Z | 140 | 224 |
| Tail rotor | (−88, 8, 16) | Y | 76 | 136 |
| Total | | | 1,364 | 2,234 |

The earlier three models used 1,376 triangles and 2,472 render vertices.
The body repeats its pose across the original 32 flight frames. Each rotor
spins around its own origin. The gameplay muzzle centers remain at
(64, ±24, −10) for the guns and (30, ±46, −2) for the seven-tube pods.

## Editing and rebuilding

Edit `body.sculta`, `main_rotor.sculta` and `tail_rotor.sculta` in local
coordinates. The exporter prepends `common.sculta` to each scene. Keep the
names of the parts in sync with [helicopter_finish.py](../../helicopter_finish.py)
and [helicopter_sculta.py](../../helicopter_sculta.py). They control the
shared 256 × 256 skin, decals, glass reflections and lighting seams.
The previous mesh recipes remain in [build_helicopter.py](../../build_helicopter.py).

Run from the repository root with Sculta 0.4.8-dev on PATH and a Python
environment with NumPy and Pillow.

```sh
python3 tools/assets/build_helicopter.py --export-sculta --review
python3 tools/assets/build_helicopter.py --verify
python3 tests/assets/test_helicopter.py
```

The first command assembles the scenes in `build/helicopter-export/`,
runs the following commands there for each part, and refreshes the GLBs
and their hashes in this folder.

```sh
for name in body main_rotor tail_rotor; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

Keep the GLBs, editable scenes and `exports.json` together. Omit
`--export-sculta` for an offline rebuild or a paint change. The builder
checks the input hashes before encoding the MD2s. Inspect the textured,
decoded views in [helicopter.png](../../review/helicopter.png), then
[refresh the color variants and mission archives](../../README.md#sculta-vehicles).
