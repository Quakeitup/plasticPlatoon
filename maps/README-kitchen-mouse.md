# Kitchen experiment 1 — Mouse Run

Load `map pp_kitchen_mouse` in single-player. The original [Kitchen](README-kitchen.md)
still loads with `map pp_kitchen`. Both maps share the Kitchen materials.

Walk up the loose boards at the left of the open sink cabinet. Go through
the arch, turn right and climb the two planks. At the top, turn right again
to reach the counter beside the fruit bowl. You can walk the route in both
directions without jumping or crouching.

| Landmark | Solo console command |
| --- | --- |
| Floor at the loose boards | `teleport -156 510 32` |
| Foot of the ramp | `teleport -156 1180 90` |
| Upper landing | `teleport 600 1180 462` |
| Counter | `teleport 600 786 462` |

## Editing the copy

Open [pp_kitchen_mouse.map](source/pp_kitchen_mouse.map) in TrenchBroom
with the Quake 2 configuration. The four layers beginning with **Passage**
contain the cut wall sections and their finishes, framing and ramps,
utilities and fixtures, and point lights. Keep the outer cavity shell and
the wall sections around the openings sealed. The pine, plank and insulation
materials live in `baseq2/textures/mouse`.

Run these commands from the project root to rebuild and check the copy.
Adjust the path to your q2tool build as needed.

```sh
python3 tools/maps/build_kitchen_mouse.py --tool ../q2tools-220/build/q2tool
python3 tools/maps/verify_kitchen_mouse.py
```

The builder writes `baseq2/maps/pp_kitchen_mouse.bsp` and
`baseq2/operation-kitchen-mouse.pk3`. It also copies the pack into an
existing `release/baseq2`. Restart the game to load the new pack.
