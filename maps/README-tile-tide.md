# Tile Tide

Tile Tide is a Plastic Platoon deathmatch arena set in an oversized bathroom.
Choose **Tile Tide** from the **Level** list in **Multiplayer → Deathmatch**, or
run `exec tile_tide_dm.cfg` in the console. The preset starts deathmatch with
a 20-frag limit and a 10-minute timer.

```sh
./release/play-portable.sh +exec tile_tide_dm.cfg
```

## Routes

- The tub's front opening and east opening both slope gently into the dry
  basin. The grenade launcher and jacket armor give players a reason to
  cross the basin, and either opening works as an exit.
- The open floor runs past the toilet and hamper, around either side of
  the folded towels, and beneath the floating vanity. The floor routes
  connect to both tub openings. The vanity overhang and bath apron break
  sightlines between the ends of the room.
- Ramps, steps, and tracks connect the floor to elevated pickups. There are
  20 deathmatch starts across the arena.

## Editing and building

Open [pp_tile_tide.map](source/pp_tile_tide.map) in TrenchBroom with the Quake II
game configuration and the repository as the game path. The room sits on
**Z 0**, the bath floor is at **Z 48**, the bath rim is at **Z 320**, and
the vanity counter is at **Z 520**.

| Space for future toys | Floor footprint in map units | Landing |
| --- | --- | --- |
| Along the middle of the tub apron | X −630 to −64, Y 121 to 250 | Tub rim at Z 320 |
| Along the face of the vanity | X 552 to 688, Y −360 to 176 | Counter at Z 520 |
| Outside the north end of the vanity | X 752 to 1090, Y 248 to 450 | Counter at Z 520 |

A continuous staircase can use risers up to 16 units. Keep the tub openings
at **X −920 to −736** on the south edge and **Y 488 to 648** on the east
edge clear if you want to preserve the deathmatch circuit. The wood door
on the south wall is a landmark and a potential mission entrance for a
single-player pass.

Rebuild the edited MAP with Python 3, Pillow and the
[patched map compiler](../tools/maps/patches/README.md). The builder
stages compiler materials and runs full BSP, VIS and RAD. The release bake
uses four light bounces, 48-unit patches, ambient 16, 80° smoothing and a
peak light level of 192.
The builder packages the map and its `pp_window_yard` skybox in
`baseq2/operation-tile-tide.pk3` and installs the pack into the portable
build if `release/baseq2` exists.

```sh
python3 tools/maps/build_bathroom.py
python3 tools/maps/audit_edges.py baseq2/maps/pp_tile_tide.bsp --csv build/tile-tide-edges.csv
```

Check the pink fan shell at (244, 743, 1088) and the striped conch at
(1048, 182, 1088) on the high shelves. Their angled faces should meet
without gaps. Both use the normal 4096-unit map bounds.

Pass `--tool /path/to/q2tool` if the compiler is installed elsewhere. The
original textures ship as PNGs and WALs. To regenerate just the textures
with the repo's asset dependencies installed, run
`python3 tools/maps/generate_bathroom.py --materials-only`. Running the
generator without this flag replaces the MAP. Use the build script when
compiling hand edits.

The first build was checked in four-player local deathmatch. The packaged
arena loaded and all four views rendered. Both tub ramps were walked in
both directions, and the vanity underpass was walked from south to north.

### Visibility

The 27 hint brushes at the end of worldspawn split visibility at the
shower partition, shelf openings, vanity and tank. Each uses `common/caulk`
with surface flag 256 (hint) on the cut plane and 512 (skip) on the other
five faces. The last two shower cuts line up with the divider seam at
Y −208. The tank cut extends from the north edge of the tank body at Y 750
to the east wall. Keep the tank body, lid and teal vanity side structural
so full VIS can exclude geometry behind them. Moving fixtures may require
adjusting the cuts and rebuilding with full VIS.

The 25 `func_occluder` boxes at the end of the MAP let each camera skip
fully hidden stationary models and, in GL1, opaque world surfaces.
Two overlapping boxes cover the tank body while keeping its beveled
corners clear. The lid, shelves and backing panels have separate boxes.
Keep each box inside opaque solid cover, clear of water, gaps and
passageways. The renderer shrinks each box by one unit on each face.
After rebuilding, check the renderer log for
`Loaded 25 of 25 authored model occluders`. Compare the same view
with `r_occluders 0` and `r_occluders 1`. To isolate world culling in GL1,
leave `r_occluders 1` and toggle `r_gl1_world_occlusion` between 0 and 1.

### Indoor mortars

Tile Tide uses two `func_mortar_sky` brush entities to cover the L-shaped
ceiling. To add one to another map, copy the [mortar sky prefab](prefabs/mortar_sky.map)
in TrenchBroom, resize it to cover the desired area, and place it just below
the solid ceiling. Use one axis-aligned box per entity, with solid contents
and the nodraw surface flag on all six faces.

The box counts as sky for both the rising shot and the returning strike. The
strike drops in below the box, and solid cover lower down still intercepts
mortars. The box is invisible and has no collision for players or other
weapons. Rebuild the map to use it in-game.

## N64 reference

The original *Army Men: Sarge's Heroes* campaign uses the bathtub as the
anchor for its Bathroom mission. The N64 manual also describes fighting
over the sink and reaching the commode in the final bathroom sequence.
Producer Michael Mendheim singled out the bathroom as a setting for
four-player battles. Tile Tide uses the oversized fixtures and floor-level
cover as the starting point for its own room layout and traversal.
[N64 manual](https://nintendo64.pl/wp-content/uploads/Army-Men-Sarges-Heroes-USA.pdf),
[N64 Bathroom gameplay](https://www.youtube.com/watch?v=Gh2gpSrn9Dk&t=3582s),
[Michael Mendheim interview](https://www.oocities.org/timessquare/bunker/2005/news_interviewmike.html)
