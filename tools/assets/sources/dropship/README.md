# T-07 friendly troop transport

This olive transport has a tall cabin, twin turbines, star-marked sliding
doors, a long boarding step on each side and an open tail shroud. Both
models use the same 256 × 256 green skin. The fan in the shroud stays
fixed. The client spins the four main blades and hub as one assembly.

| Part | Triangles | Position vertices | Render vertices |
| --- | ---: | ---: | ---: |
| Body | 660 | 956 | 1,076 |
| Main rotor | 80 | 126 | 148 |
| Total | 740 | 1,082 | 1,224 |
| Previous transport | 760 | 1,130 | 1,313 |

## Editing

Edit `body.sculta` and `main_rotor.sculta` in mission coordinates.
The exporter prepends `common.sculta` to each of them. X points forward
and Z points up. Keep the rotor axle at (0, 0.25, 81.3) in the rotor scene
and the mast socket at (−3.9, 0.5, 81.3) in the body scene. The client
places the rotor axle on that socket. The complete rotating assembly must
stay inside (−114, −68, 36) through (68, 68, 96). Each model uses one
`stand02` frame.

Keep the named parts in sync with the lighting seams in
[dropship_sculta.py](../../dropship_sculta.py) and the paint projections in
[dropship_finish.py](../../dropship_finish.py). The cabin loft has a sill
between the window and the lower panel. The door spans the two adjacent
side facets on each side. The windshield and door artwork are in the
game atlas. Sculta shows the underlying solid shapes.

## Rebuild

Use NumPy and Pillow from the [asset requirements](../../requirements.txt).
After editing the scenes, put Sculta 0.4.8-dev on PATH and run this from
the repository root.

```sh
python3 tools/assets/build_dropship.py --export-sculta
```

The exporter assembles the sources in `build/dropship-export/`, generates
the previews and saves the inspection reports there. The corresponding
Sculta commands in that directory are

```sh
for name in body main_rotor; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

Keep the editable scenes, pinned GLBs and `exports.json` together.
For an offline rebuild or paint edit, omit `--export-sculta`. The builder
checks the source and export hashes. The earlier geometry and atlas
recipes remain in [dropship_geometry.py](../../dropship_geometry.py)
and [build_dropship.py](../../build_dropship.py).

Run these checks after building. The asset tests sample the five existing
insertion and extraction routes in Endline, Garden Infiltration and
Sandstorm. The regular release build also synchronizes the three files in
each of the corresponding mission archives.

```sh
python3 tools/assets/build_dropship.py --verify
python3 -S tools/assets/verify_dropship_runtime.py
python3 tests/assets/test_dropship.py
make -j4 all
python3 -S tools/assets/build_dropship_overlays.py --verify
```
