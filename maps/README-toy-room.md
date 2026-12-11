# Toy Room

Choose **Multiplayer → Deathmatch → Toy Room** or run `exec toy_room_dm.cfg`.
The preset uses 20 frags, 10 minutes and farthest-spawn selection like Tile Tide.
For a solo inspection from the fixed start beside the door, load
`map pp_toy_room` in single-player mode.

This alpha has 16 deathmatch starts, one exploration start and an intermission
camera. The room, fort and furniture are editable world brushes with baked
lighting. The shelf toys are solid scenery. Pickups and freestanding prefabs
are deferred.

## Furniture

The three-seat charcoal couch faces the wall-mounted TV across the south half
of the room. The west wall keeps the couch clear of the window seat. A
white play table stands between the couch and the storybook stairs. Players can
pass under the couch with 80 units of clearance, cross under the table in either
direction or take the aisle between them.

The low west cubbies sit beside the folding foam wedge. A tall two-column bookcase
flanks the door on the south wall. The east media cabinet has three open bays
and drawers under a dark TV screen. Each bottom shelf is a 16-unit step.

The wooden train marks the west cubbies. The tall bookcase holds picture
books, stacking rings, alphabet blocks, a robot and stuffed animals. A row
of plush toys sits below the TV, with a toy car and bus in the bays below.
Players can still step into the center bay on the west and east walls and
the bay nearest the door in the south bookcase. The toys are built into the
map by [the shelf generator](../tools/maps/toy_room_shelves.py).

## Dollhouse

The dollhouse sits between the blanket fort and the TV. Its entire west side
opens toward the storybook stairs. The three floors are at Z 12, 124 and 236.
Rose flowers, aqua stripes and yellow stars distinguish the unfurnished rooms.

Enter through the open green door beneath the balcony. Turn toward the TV
wall to find the first flight of stairs. Upstairs, double back through the wide
interior doorway. Walk straight out to the balcony overlooking the slide, or
turn toward the TV wall again for the second flight up to the attic. Both
flights use 16-unit steps and can be walked without jumping. The floor route
under the balcony stays open in both directions.

## Traversal

The star-print blanket fort marks the middle of the room. The curtained
window is north (+Y), the white door is south, the couch is west and the
TV is east. The fort replaces the rainbow arch and keeps its two crossings.
The plain blue walls make the sloping roof and book spines easier to pick
out from the floor.

| Route | How to walk it | What to watch during testing |
| --- | --- | --- |
| Outer loop | Go between the couch and table, outside the foam wedge, under the window seat and around the slide. | Check the turn between the media console and bookcase. |
| Low crossing | Pass between the cushion stacks, then turn north under the bridge. | Check whether two players can pass at the junction. |
| Slide shortcut | Cross beneath the high end of the slide to cut in from the east wall. | Check how quickly you can spot this opening from each side. |
| High loop | Walk up the west wedge, across the window seat and down the east slide. Return through the low crossing. | Watch the lines of sight across the seat. |
| Center fork | Climb the books and go through the tent onto the plywood bridge. Turn either way at the seat. | Check visibility through the tent from both approaches. |
| Furniture crossing | Turn left at the top of the books. Cross the short board to the table, then follow the slope to the middle couch cushion. | Check the return turn from the tabletop to the fort. |

The floor is at Z 0, the couch seat at 174, the play table at 220 and the fort
and window seat at 224. Fourteen 16-unit book spines form the central climb.
The wedge and slide are 192 units wide and run 448 units. All three climbs
and the furniture crossing work without jumping. Ten starts are on the floor,
four on the window seat, one on the couch and one at the fort entrance.

## Later item pass

These are candidate floor points in (X, Y, Z). Test each change separately.

| Point | Idea | Reason |
| --- | --- | --- |
| (48, 328, 228) | Armor | Give players a reason to cross the exposed bridge. |
| (0, 16, 0) | Health | Provide an alternative below the bridge for players leaving either ramp. |
| (±320, −200, 0) | Matching basic supplies | Give each approach a comparable detour away from the stairs. |
| (0, 744, 0) | Sprues | Encourage a full circuit through the sheltered rear lane. |

## Separate prefab pass

Keep the aisle at X −728, the crossing at Y 16 and the lanes outside both
ramps open. Recheck the starts after placement.

| X range | Y range | Idea |
| --- | --- | --- |
| −584 to −464 | −592 to −504 | Low alphabet blocks on the table at Z 220. Keep the crossing between boards clear. |
| −560 to −432 and 432 to 560 | 128 to 272 | Small toy garages beside the ramps, with their openings facing the floor loop. |

## Build and verify

Open [the editable map](source/pp_toy_room.map) in TrenchBroom with the
Quake II configuration. The build script compiles the current MAP with
q2tools-220 and packages the BSP, textures, sky and preset. It also installs
`operation-toy-room.pk3` into an existing portable release.

```sh
python3 tools/maps/build_toy_room.py
python3 tools/maps/verify_toy_room.py
./release/play-portable.sh +exec toy_room_dm.cfg
```

The verifier samples the compiled floor and standing hull in both directions
on 27 paths. It also checks spawn clearance, entity types, VIS, lightmaps
and package integrity. The alpha was loaded with four local deathmatch views.
Spawn balance still needs live matches.

Use `python3 tools/maps/generate_toy_room.py --materials-only` to recreate
the PNG and WAL materials with Pillow. Omitting that flag regenerates the
furnished alpha and overwrites hand edits to the MAP.
