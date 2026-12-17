# Kitchen

Run `map pp_kitchen` in single-player or launch from the repository root with
`./release/play-portable.sh +map pp_kitchen`. You start by the hall door facing
the sink. The room has a solo start and an intermission camera. The doors,
drawers and appliances are static. There are no encounters or scripted routes.

## Inspect the room

The kitchen represents an 18 × 14 foot room with a 9-foot ceiling at 12 map
units per inch. The floor is at Z 0. The breakfast table is at Z 360, the
counters at Z 432 and the ceiling at Z 1296. A standing soldier is 56 units tall.

Use `noclip` to fly around in solo play. Toggle it off before using these
console commands to land on the corresponding surfaces.

| Destination | Command |
| --- | --- |
| Chandelier ring | `teleport 190 0 990` |
| Shelf above the sink | `teleport 710 896 1132` |
| Inside the sink | `teleport 93 860 372` |
| Under the sink | `teleport -70 825 96` |
| Back at the hall door | `teleport -516 -764 32` |

## Edit and rebuild

Open [pp_kitchen.map](source/pp_kitchen.map) in TrenchBroom with the Quake 2
configuration and Plastic Platoon assets. The **Architecture** layer seals the
room. Hide **Chandelier** and **High shelf** for an unobstructed overhead view.
The sink base and plumbing have their own layer. Each drawer, cabinet door,
chair and pantry product is a separate group. Use texture lock when moving
labels, prints or the runner. The point lights live on **Lighting**, so move
them with the fixtures if you change the layout.

Save the MAP, then run these commands from the project root with Pillow
installed. This example assumes q2tools-220 is built beside the project.
Omit `--tool` if `q2tool` is on your PATH or you set `Q2TOOL`.

```sh
python3 tools/maps/build_kitchen.py --tool ../q2tools-220/build/q2tool
python3 tools/maps/verify_kitchen.py
```

The builder compiles the saved brushes with full visibility and baked lighting.
It updates `baseq2/maps/pp_kitchen.bsp`, packages the map, materials and sky
in `baseq2/operation-kitchen.pk3` and copies the pack into an existing portable
release. Restart the game to pick up the new pack. If you relocate the high
walks or sink, update their coordinates in the verification script.
