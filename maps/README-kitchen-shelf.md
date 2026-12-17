# Kitchen — Shelf Run

Run `map pp_kitchen_shelf` in single-player. This copy extends
[the small mouse holes experiment](README-kitchen-mouse-half.md).
The original Kitchen and both earlier passages remain separate maps.

## Walk to the shelf

Enter under the sink, turn right and walk up the planks. At the fruit bowl
opening, stay inside the wall and keep walking uphill. If you enter from
the counter, turn right inside the opening. Turn right at the blue valve
and climb the second ramp. Turn right again at the top to reach the shelf
above the range. The openings are 56 units wide and 64 units high.
The shelf is 144 units deep. Watch the open edge as you come out.

| Stand here | Solo console command |
| --- | --- |
| Under the sink | `teleport -156 810 90` |
| Counter landing | `teleport 600 1180 462` |
| Corner by the valve | `teleport 1468 1180 800` |
| Inside the shelf opening | `teleport 1468 368 1134` |
| On the high shelf | `teleport 1200 368 1134` |

## Edit and rebuild

Open [pp_kitchen_shelf.map](source/pp_kitchen_shelf.map) in TrenchBroom
using Quake 2 and the project assets. The four **Shelf run** layers contain
the extension. Keep the exterior shell sealed when changing the ramps.
The older **Passage** layers contain the route below the counter.

The BSP uses surface indices above 32767. Use the updated renderers from
this project, which read those indices as unsigned 16-bit values. Older
renderer builds can fail to load the map with a bad surface number error.

From the project root, substitute your q2tool location as needed.

```sh
make -j2 ref_gl3 ref_gl1 ref_gles3 ref_soft
python3 tools/maps/build_kitchen_shelf.py --tool ../q2tools-220/build/q2tool
python3 tools/maps/verify_kitchen_shelf.py
```

The builder writes `baseq2/maps/pp_kitchen_shelf.bsp` and packages the
map and materials in `baseq2/operation-kitchen-shelf.pk3`. It also copies
the pack into an existing portable release. Restart the game after rebuilding.
