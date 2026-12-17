# Original Toy Room (archived)

The menu and `toy_room_dm.cfg` now load [Pine Loop Playroom](README-playroom.md).
The rest of this guide covers the original map.
For a solo inspection from the fixed start beside the door, load
`map pp_toy_room` in single-player mode.

The arena has 16 deathmatch starts, 36 pickup locations, one exploration
start and an intermission camera. The room, fort and furniture are editable
world brushes with baked lighting. A toy locomotive and freight car run
along the top of the west shelves.

## Race through the room

At the top of the storybooks, turn right onto the raceway. The checkered
gate leads straight into the dollhouse attic. The railgun sits on the narrow
approach, and combat armor waits inside the attic. Use the two flights of
stairs to escape through the front door or drop from the open side.

By the window, the blue **1** garage stands beside the wedge and the red
**2** garage beside the slide. Both have a sheltered drive-through health
pickup. Climb the six colored steps to find a smaller health pickup and
join the adjacent ramp halfway up. The inside rail of the slide has a gap
here. The garage entrances and both upper connections work in either direction.

## Follow the train

Climb the west wall ramp and step through the upper arch. Turn left inside
the shelf and walk through the opening in the divider. The wooden track
curves out of the center cubby and up through the block tunnel under the
robot. Pick up the SMG on the span above the floor crossing. Follow the
bend to the switch. Go straight to land on the play table, or turn left
under the rabbit and enter the fort at the top of the books.

At the first bend, take the striped [crossing](../tools/maps/toy_room_crossing.py)
to the foam wedge. Follow the slope up to the window seat or down to garage
**1**. The landing holds a second SMG. Step on the red bell plate to ring
the bell, flash the lamps and lower the striped arms. Even with both arms
down there's room to walk through the middle.

The [railway](../tools/maps/toy_room_train.py) has a separate powered line
on the top shelf. The engine and wagon pause for a second at each end.
The train trips the same crossing signal when it arrives above the bend.

## Toy box

On the eighth storybook, turn left onto the mint-edged planks. Follow them
toward the door and step across the brass hinge onto the planet-painted
lid of the [toy box](../tools/maps/toy_room_chest.py). Walk uphill to
the play table. One deathmatch start faces up this slope.

On the floor, enter through either handle or walk under the big brass clasp
on the table side. A wooden robot and a spaceship mark the large health
pickup. All three exits and the lane under the planks are open at full height.

## Mouse holes and shelf routes

Nine lit arches connect the room to passages between the wall studs.
Each wall has a floor entrance, a lower shelf entrance and an upper exit.
Follow the copper pipes to the paired boards. The boards rise to the
upper shelf, where a school ruler bridges the gap to the next piece of
furniture. Every connection can be walked in either direction without jumping.

| Wall | Floor entrance | Through the shelf | Where the ramp leads |
| --- | --- | --- | --- |
| West, blue trim | Between the couch and the train shelves | Center bottom cubby beside the letter blocks | A large health pickup, the ruler to the window seat and the railway |
| South, gold trim | Between the white door and the bookcase | Bottom bay nearest the door | Shells on the landing and a ruler into the attic's south wall |
| East, mint trim | Between the TV cabinet and the slide | Center bottom bay of the TV cabinet | The cabinet top, past the stuffed animals to the attic's east door |

The two attic routes also meet inside the southeast corner of the walls.
At the top of either ramp, continue past the opening to the red cap with
a sleeping mouse. Walk through either arch beside the cap to find the
[mouse nest](../tools/maps/toy_room_nest.py). Combat armor lies on the
shredded paper between two pieces of cheese. Leave by the other arch to
continue toward the opposite landing. The west wall runs separately. The
[wall generator](../tools/maps/toy_room_walls.py) defines the openings
and stud bays. The arch profile follows Tile Tide's six facets, widened
from 48 to 72 units for easier turns.

## Furniture

The three-seat charcoal couch faces the wall-mounted TV across the south half
of the room. The west wall keeps the couch clear of the window seat. A
white play table stands between the couch and the storybook stairs. Players can
pass under the couch with 80 units of clearance, cross under the table in either
direction or take the aisle between them.

Look under the arm nearest the train for an orange strap leading into the
[couch](../tools/maps/toy_room_couch.py). Climb it for combat armor,
follow the lost coins past the springs, then turn left up a second strap
between the cushions. Cross the plywood ramp to the play table or drop
down to the floor.

The low west cubbies sit beside the folding foam wedge. A tall two-column bookcase
flanks the door on the south wall. The east media cabinet has three open bays
and drawers under a dark TV screen. Each bottom shelf is a 16-unit step.

The wooden train marks the west cubbies. The tall bookcase holds picture
books, stacking rings, alphabet blocks, a robot and stuffed animals. A row
of plush toys sits below the TV, with a toy car and bus in the bays below.
Players can still step into the center bay on the west and east walls and
the bay nearest the door in the south bookcase. The cutouts use printed faces
on solid silhouettes to keep small details visible. The toys are built into the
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
TV is east. The fort has crossings at floor and deck height.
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
and the furniture crossing work without jumping. Six starts are on the room
floor, two in the lower wall passages, four on the window seat, one in the
railway cubby, one on the couch, one on the toy box lid and one at the fort
entrance.

## Pickups and bots

The center floor crossing holds jacket armor. Head under the window seat
for the rocket launcher, then follow the low route toward the fort for
rockets. The grenade launcher is on the book stairs and its ammunition
is on the exposed bench bridge. The west railway crossing and the east
end of the window seat hold the SMG and super shotgun respectively.

Look just through the backs of the center west and east cubbies for
shotguns. The south bookcase passage and the dollhouse ground floor
hold machine guns. Cross the tabletop for mega health or go inside the
couch for combat armor. The [play layout](../tools/maps/toy_room_play.py) lists
all item positions and the west garage bot lookout.

To check bot navigation, start a local deathmatch with one normal bot,
wait for the items to settle, and run `sv bot_verify` on the server.
The bot should touch all 36 item locations and finish on garage 1. Some
items stay in place when the bot has full health or supplies. With
several bots, `sv bot_vantage` directs a bot to the lookout.

## Playtest results

Eight normal bots played three simulated 180-second matches per layout.
With the toy box and crossing they made 328 collections across all 36
pickup locations, including ten inside the box and eleven at the crossing.
A separate bot reached all 36 and the garage lookout without dying.

| Share of live bot time at 10 Hz | Original | With garages | With wall routes | With railway, couch and nest | With toy box and crossing |
| --- | ---: | ---: | ---: | ---: | ---: |
| Raised routes (player origin at Z 100 or above) | 15.8% | 25.0% | 22.5% | 26.8% | 32.9% |
| Dollhouse, all floors | 4.2% | 11.8% | 8.7% | 9.5% | 7.9% |
| Fighting | 51.9% | 35.1% | 32.8% | 29.0% | 30.7% |

These measures overlap. The sheltered routes give players a way to
regroup. Playtest the time between encounters with human players.

Bots went through the toy box on ten of twelve visits. They crossed between
the railway and wedge on five of seventeen visits, four close to deck height.
Of 23 lives starting on the lid, 15 reached its table end within six seconds.
Bots also reached the table from the books and vice versa in directed tests.
There were no uninterrupted plank-to-table trips across the lid in free play.
Visits require three consecutive samples inside a route. Crossings require
entering and leaving at distinct ends, so jumps can split a trip.

An earlier run exposed a trap between the cheese and the raised edge of the
nest. Moving the cheese inward opened a lane beside the bedding. A bot placed
in the old gap escaped through the arch, and the three matches recorded no
stalls inside the nest.

Gamebird ran four local 120×120 views on a 240×240 display with four
normal bots, GL1 and a 10 Hz server. The first phase left local controls
idle for 15 seconds. In the second, all four players moved, turned and
fired for 60 seconds.

| Gamebird layout | Opening FPS | Moving FPS | Opening p95 frame | Moving p95 frame |
| --- | ---: | ---: | ---: | ---: |
| Original | 7.4 | 21.3 | 194.3 ms | 70.9 ms |
| With garages | 18.0 | 26.6 | 66.7 ms | 52.0 ms |
| With wall routes, repeat | 19.6 | 25.8 | 62.3 ms | 56.1 ms |
| Added nest | 18.5 | 24.5 | 69.4 ms | 57.6 ms |
| Added couch interior | 17.9 | 24.7 | 66.4 ms | 60.9 ms |
| First railway | 22.1 | 24.3 | 59.8 ms | 65.8 ms |
| Railway, couch and nest | 19.5 | 25.0 | 68.6 ms | 59.6 ms |
| Railway link to wedge | 17.5 | 24.9 | 71.9 ms | 57.1 ms |
| First toy box and working crossing | 17.2 | 24.7 | 71.3 ms | 62.7 ms |
| Lid start, crossing pickup and wider nest path | 15.2 | 24.7 | 84.0 ms | 63.7 ms |

These were live matches. The opening is the slowest part of the latest
run. Players can respawn even when controls are idle. The four views
averaged 27,917 world triangles per frame during the opening and 9,710
while moving. Gamebird reported no throttling or process swap.

A separate desktop GL1 check held all four cameras in identical positions.
The renderer submitted
81,880 world triangles per frame on the original map, 24,390 with the
garages, 26,983 with the wall routes, 28,513 with the railway, couch and
nest and 30,378 with the toy box and crossing. The rail hardware, block
lettering and upholstery springs use printed textures. The signal lamps
use four texture frames triggered by a single button entity.

## Archived files

The [original editable map](source/pp_toy_room.map) and its last built BSP
are preserved separately. The current Toy Room builder packages that BSP
unchanged. The original map can still be loaded by its explicit name.

```sh
./release/play-portable.sh +map pp_toy_room
```

The legacy verifier (`tools/maps/verify_toy_room.py`) expects the 31 occluders
in the original BSP. The later editable copy has 28, so it differs from that
baseline. Use [the playroom checks](README-playroom.md) for the active level.

The legacy verifier checks 48 walks in both directions, all 11 arches, the shuttle
path, both crossing triggers, lamp animation, arm clearance, bell format,
spawn and pickup clearance, the lookout, VIS, lightmaps, occluder
containment and package contents. Each of the nine room openings has a hint
plane at the throat and one on each side in the passage. Each nest entrance
has a hint plane. The [visibility helper](../tools/maps/toy_room_visibility.py)
adds six room hint planes and 31 occluders inside opaque furniture. Major
supports are structural. Toys and trim are detail brushes.

Use `python3 tools/maps/generate_toy_room.py --materials-only` to recreate
the PNG and WAL materials with Pillow. Omitting that flag also synthesizes
the bell and regenerates the entire level, overwriting hand edits to the MAP.
