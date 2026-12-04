# Ladder Test Range

Build the current client, game module and assets, then launch the range:

```sh
make -j4 all
./release/play-portable.sh +exec ladder_test.cfg
```

In an existing single-player session, use `exec ladder_test.cfg` or
`map pp_ladder_test`. Three ladders stand in a closed toy box:

- **West:** a Quake II ladder, one solid brush with the ladder content flag,
  up to a green ledge.
- **Middle:** a ladder volume up a wall, through hatches in two blue floors.
- **East:** a ladder volume up to a high red ledge.

## Climbing

| Input | On a ladder |
| --- | --- |
| **E** or **X** (the west face button on a gamepad) | Grabs a ladder in reach. While climbing, steps onto a floor you look at that is level with your feet; otherwise lets go |
| **W/S** | Climb up or down. Past the top you climb onto the ledge in front; with your feet on the ground, **S** steps off |
| **A/D** | Turn, up to 120° either way from the ladder. No sideways movement |
| Mouse, right stick or gyro | Moves the crosshair on screen, and shots go where it points. Past the edge of a box in the middle of the view, the camera turns |
| Aim | Swings the camera onto the crosshair |
| Jump | Leaps off, away from the ladder, or toward where you aim if you look away from it |

Until you aim, climbing tilts the view toward the way you go, up to 60°, and
the view stays there when you stop. Once you move the crosshair or aim, the
view is yours until you let go. On Game Bird, **Modifier + Jump** grabs and
lets go, and the D-pad climbs and turns.

`cl_ladder_tilt` sets the tilt in degrees (0 never tilts) and
`cl_ladder_aim_box` the share of the view the crosshair moves in (0 keeps it
in the middle).

## Making ladders

Quake II ladders still work: a solid brush with the **Ladder** content flag.
Players grab one with Use from up to 24 units away while looking at it.
Walking into it no longer climbs.

A **ladder volume** lets the visible ladder be any shape:

1. Build the rungs and rails as ordinary detail brushes, without the Ladder
   flag.
2. Cover the climbable space with one brush with the **Ladder**, **Mist** and
   **Detail** content flags and the **Nodraw** surface flag. The range uses
   `e1u1/clip`. Mist keeps the compiler from making the brush solid.
3. Let it reach 32–48 units out from the rungs. Players can grab anywhere
   inside it and are pulled in toward the rungs, or to the edge of the volume
   if it stops short of them.
4. End it about 16 units above the floor it leads to. Climbing past its top
   steps the player onto that floor.

The climber faces the nearest solid surface within 48 units: rungs, rails or
the wall behind them, at any angle. Gaps between rungs don't matter. Where a
ladder passes through a floor, players step off with Use while looking at the
floor.

`tools/maps/build_ladder_test.py` generates, compiles and packages the range.
`maps/source/pp_ladder_test.map` is directly editable; compile an edited copy
with `--keep-source`.
