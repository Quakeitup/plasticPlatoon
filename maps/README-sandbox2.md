# Visibility in pp_sandbox2

The submerged tunnel, castle openings, rampart and catwalk use hint planes for baked visibility. The sand and wood materials with the `_lm32` suffix keep the original diffuse texture repeat and give the lightmap compiler fewer reasons to split large surfaces.

## Release build

The shipped map was compiled with q2tools-220 using large bounds, full VIS and RAD. Apply the [lightmap sampling patch](../tools/maps/patches/q2tools-lightmap-anchor.patch) to q2tools before building it, then select that executable with Q2TOOL. The patch gives a face an interior sampling point when its texture bounds midpoint falls inside solid geometry. Lighting uses four bounces, ambient 16, a 256-unit patch subdivision and 60° smoothing. The matching `pp_sandbox2@0010.ent` preserves the gameplay fixes and is included with the BSP and both lightmap texture aliases in the normal package.

The previous 41-occluder layout averaged 25.5 FPS from the four side viewpoints and 20.3 FPS from the four corners on the Game Bird’s 240 × 240 display. A 60-second free-for-all with four scripted local players moving and firing and four normal bots averaged 31.3 FPS, with a 44.4 ms 95th-percentile frame time. Deaths, respawns and changing sightlines make the combat capture a separate workload.

## Placing a model occluder

In TrenchBroom, duplicate one of the `func_occluder` brush entities at the end of the map, or assign that classname to a new brush entity. Use one axis-aligned box per entity with solid contents and the nodraw surface flag on all six faces. Put the entire box inside a permanent opaque wall, crate, or floor. Leave clearance to the outside of the solid, including around each door, window and step. The stepped pyramid uses a separate box for each tier.

Recompile BSP, VIS and lighting. On map load, GL1 and GL3 report how many authored occluders they accepted. Each marker needs a solid interior and solid world geometry behind its faces. Inset or split a rejected marker. The brush adds no player collision and occupies no draw surfaces when compiled with nodraw.

Compare the same camera with `r_occluders 0` and `r_occluders 1` in the console. The default is 1. Each split-screen camera tests its own view. The renderer skips a stationary single-frame model only when one marker fully covers its bounding sphere. Views with projected model shadows enabled use the original draw path.
