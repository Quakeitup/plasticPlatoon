# Map seams and lighting

[Edge inventory](edge-audit.csv) lists all remaining candidates on the three
menu arenas and three campaign missions. Model 0 uses world coordinates.
Higher numbers identify brush models and use their local coordinates.
Search for the texture and inspect the segment between the two endpoints.

| Map | World edges before | World edges now | Other model edges now | Peak light before → now |
| --- | ---: | ---: | ---: | ---: |
| Sandbox | 0 | 0 | 0 | 255 → 255 |
| Toy Room | 61 | 9 | 2 | 255 → 192 |
| Tile Tide | 222 | 40 | 0 | 255 → 192 |
| Garden Infiltration | 45 | 7 | 0 | 255 → 192 |
| Sandbox Assault | 134 | 134 | 17 | 255 → 255 |
| Swing Extraction | 199 | 7 | 0 | 255 → 192 |

A candidate is a directed edge with no matching reverse segment on the
same model. One crack can produce several edges. T-junctions, openings,
and overlapping geometry can also produce candidates. The check skips
liquid surfaces. It cannot catch a texture seam on perfectly joined geometry.
Peak light is the largest RGB channel in the baked light samples. It does
not measure the final image after renderer settings.

The shelf conch in Tile Tide and the lamp top in Toy Room were inspected
in the running client after the builds. Both gaps closed. In Toy Room the
two side fins also leave clearance beside the wooden legs. The route test
checks a standing player at both sides of the rocket.

Sandbox had no unmatched world edges. Sandbox Assault has a separate
source issue. Recompiling the current MAP with the installed translation
changes the entity count from 485 to 480, including different player starts
and ammunition locations. The inventory covers the unchanged shipping BSP
so the existing mission layout remains playable.

## Repeat the checks

Run these commands from the project root. The second scan includes archived
layouts and test levels.

```sh
python3 tools/maps/audit_edges.py --csv maps/edge-audit.csv
python3 tools/maps/audit_edges.py --csv build/map-edge-qa/all-edges.csv baseq2/maps/*.bsp
python3 tools/maps/verify_playroom.py
python3 tests/bots/verify_playroom.py
python3 tests/bots/verify_tile_tide.py
```

## Build settings

Use the [patched compiler](../tools/maps/patches/README.md) and full BSP,
VIS and RAD. [Toy Room](README-playroom.md) and [Tile Tide](README-tile-tide.md)
have dedicated builders. For the campaign maps, stage their textures and
use the release profile of `tools/performance/compile_map.py` with these
additional options.

| Mission | Compiler input | Options |
| --- | --- | --- |
| Garden Infiltration | Translated `maps/pp_garden_infiltration_runtime.map` in the operation pack | `--rad-subdiv 64 --rad-ambient 16 --rad-smooth 60 --rad-scale 0.87 --rad-maxlight 192` |
| Swing Extraction | `maps/source/pp_swing_extraction.map` | `--large-bounds --rad-subdiv 256 --rad-ambient 16 --rad-maxlight 192` |

Both campaign rebuilds preserved the original entity data byte for byte.
Check the loose BSP against its operation archive before staging a release.
The Garden archive also contains the build receipt, and its content is
pinned by `tools/assets/dropship-overlays.json`.
