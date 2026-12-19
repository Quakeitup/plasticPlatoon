# H-17 pilot cabin

The two editable Sculta files define the pilot cabin and its live instrument
pointer. The seat origin is the pilot's unleaned eye position. Local +X faces
forward, +Y points left and +Z points up. The cockpit shares a 256 × 256 RGB
atlas with both instances of the pointer. The same cabin appears in the
regular first-person view and in VR.

| Draw | Triangles | Render vertices |
| --- | ---: | ---: |
| Cabin | 1,280 | 2,024 |
| Ground speed pointer | 40 | 66 |
| Climb rate pointer | 40 | 66 |
| Total per pilot view | 1,360 | 2,156 |

The earlier cabin and two pointers used 1,426 triangles and 2,428 render
vertices. The twin instrument pods keep the central windscreen clear down
through the chin window. The overhead H-17 plate, star-marked pillars, dial
faces and switches use the artwork in [cockpit_finish.py](../../cockpit_finish.py).

## Placement and movement

[CL_AddHelicopterCockpit](../../../../src/client/cl_entities.c) places two
copies of the needle at (21, 13, −12.5) for speed and (21, −13, −12.5) for
climb. The dial plane sits at X = 21.42 before MD2 quantization. Both needles
point along local +Z at rest in the model. Ground speed sweeps from −120° to
120° and climb rate sweeps from 10° to 170°, with level flight at 90°.
The raised brass hubs define the centers as the pilot leans.

## Reproduce

Run from the repository root with NumPy and Pillow. The original generator
and CLI are preserved in [build_vr_cockpit.py](../../build_vr_cockpit.py).
The Sculta builder checks `exports.json` before reading the pinned GLBs.
For an offline rebuild or a check of existing files, run

```sh
python3 tools/assets/build_vr_cockpit.py --write
python3 tools/assets/build_vr_cockpit.py --verify
python3 tests/assets/test_vr_cockpit.py
python3 tests/assets/test_viewmodel_depth.py
make -j4 all
```

After editing either scene, put Sculta 0.4.8-dev on PATH and replace the
first command with

```sh
python3 tools/assets/build_vr_cockpit.py --write --export-sculta
```

The generator stores assembled scenes, inspection reports and previews
under `build/helicopter-cockpit`. The equivalent commands there are

```sh
for name in cockpit needle; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

The packed-model tests check winding, closed parts, the original triangle
and vertex budgets, seat clearance, the chin window and both pointer sweeps.
Inspect the assembled cockpit from the pilot seat for the relative sizes
and brightness of the trim, scales and plate.
