# Visibility in pp_sandbox2

The submerged tunnel, castle openings, rampart and catwalk use hint planes for baked visibility. The sand and wood materials with the `_lm32` suffix keep the original diffuse texture repeat and give the lightmap compiler fewer reasons to split large surfaces.

## Release build

The shipped map uses large bounds and full VIS. Apply the [lightmap sampling patch](../tools/maps/patches/q2tools-lightmap-anchor.patch) to q2tools-220 and select that executable with `Q2TOOL`. The patch gives a face an interior sampling point when its texture bounds midpoint falls inside solid geometry. RAD uses four bounces, ambient 16, a 256-unit patch subdivision and 60° smoothing.

Use the [map compiler](../tools/maps/map_compiler.py) to stage materials for a full rebuild. It converts private copies of RGB PNGs to opaque RGBA because some q2tools-220 builds misread the green and blue channels during RAD. Sandbox 2 uses neutral `sandkeep/sky` surfaces for daylight and the `pp_backyard` skybox for the backdrop.

To reproduce the daylight after a rebuild, run the final RAD pass on a copy of the compiled BSP using q2tools-220 revision `e869679` with the sampling patch above. Use the staged WAL/TGA materials and `-subdiv 256 -ambient 16 -smooth 60 -direct 0.55`. Adjust individual indoor lights in the map source to preserve outdoor brightness.

The current entity lump selects `pp_sandbox2@12e4.ent`. Keep the SMG and two light bullet pickups in the east cave in both the source and the matching override. The override also corrects two grenade ammo classnames, raises a shell pickup, and adds the bot sniper perch. After publishing the BSP to `baseq2/maps`, run `python3 tools/assets/build_overlay.py` to package it with the matching entity override and both lightmap texture aliases.

The previous 41-occluder layout averaged 25.5 FPS from the four side viewpoints and 20.3 FPS from the four corners on the Game Bird’s 240 × 240 display. A 60-second free-for-all with four scripted local players moving and firing and four normal bots averaged 31.3 FPS, with a 44.4 ms 95th-percentile frame time. Deaths, respawns and changing sightlines make the combat capture a separate workload.

## Placing a model occluder

In TrenchBroom, duplicate one of the `func_occluder` brush entities at the end of the map, or assign that classname to a new brush entity. Use one axis-aligned box per entity with solid contents and the nodraw surface flag on all six faces. Put the entire box inside a permanent opaque wall, crate, or floor. Leave clearance to the outside of the solid, including around each door, window and step. The stepped pyramid uses a separate box for each tier.

Recompile BSP, VIS and lighting. On map load, GL1 and GL3 report how many authored occluders they accepted. Each marker needs a solid interior and solid world geometry behind its faces. Inset or split a rejected marker. The brush adds no player collision and occupies no draw surfaces when compiled with nodraw.

Compare the same camera with `r_occluders 0` and `r_occluders 1` in the console. The default is 1. Each split-screen camera tests its own view. The renderer skips a stationary single-frame model only when one marker fully covers its bounding sphere. Views with projected model shadows enabled use the original draw path.
