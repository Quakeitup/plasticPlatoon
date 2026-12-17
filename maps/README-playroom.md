# Toy Room — Pine Loop Playroom

Select **Multiplayer → Deathmatch → Toy Room** or run `exec toy_room_dm.cfg`.
The preset uses 20 frags, 10 minutes and farthest-spawn selection.
For a solo inspection, load `map pp_playroom` in single-player mode.

## Edit and rebuild

Open [pp_playroom.map](source/pp_playroom.map) with TrenchBroom's Quake 2 configuration.
The **Player starts and camera** layer contains 16 Deathmatch starts, a solo
start facing the train and the intermission camera. **Deathmatch pickups**
contains 143 individually movable items, including four train pickups.
Show or hide either layer independently of the furniture and room lighting.

Build both the engine and the game module with `make client game` after
pulling the railcar code. Use `make server` for a dedicated server.
The map uses standard Quake II brush models and the project's `func_railcar` spawn function.

From the project root, with Pillow and q2tools-220 installed, run

```sh
python3 tools/maps/build_toy_room.py
python3 tools/maps/verify_playroom.py
./release/play-portable.sh +exec toy_room_dm.cfg
```

Pass `--tool /path/to/q2tool` if the compiler is outside the default search path.
The builder compiles the saved MAP with full visibility and baked lighting,
updates `baseq2/operation-toy-room.pk3` and installs it into an existing
portable release. It keeps the [original Toy Room](README-toy-room.md)
available by map name and leaves its source and compiled BSP intact.

## Deathmatch layout

Standard Deathmatch starts players with the pistol and knife. The map has
21 weapons, each with two matching ammo boxes within 80 units. Every map
weapon appears twice except the mortar cannon in the blanket fort.
Look for sniper rifles on the dollhouse balcony and on top of the ceiling
light. The flamethrower is under the sofa and the shotgun is on the window seat.

Both bookcases have pickups on all six shelves and on top. The bottom
cubbies hold a double barrel in the north case and a Thunderhead in the
south case. The upper TV shelf holds a grenade launcher. Proximity mines
are tucked into the highest cubby of each bookcase and behind the linen box
on the closet shelf. Nine mixed ammo caches and six pairs of grenades
supply the routes between weapons.

Climb the dollhouse stairs to the attic for body armor or reach the third
shelf of the south bookcase for mega health. The four sprue packs sit on
the entry door frame, the top café shelf, the upper edge of the TV and the
curtain rod. Use Sticky Boots, grapple up or drop onto them from above.
Loose sprues come in threes by the basket, jeans and drumstick.
The room also has two helmets, three pairs of boots, 12 regular health
packs and nine large ones, including the one on the train.

## Place pickups on the train

Place ordinary map items just above a parked car's wooden deck. The game drops
them onto the surface below during the first half-second. Pickups that land
on a car follow it, even while hidden between collection and respawn.
No target or team key is needed on the pickup. Keep it clear of the side rails.

| Example placement | Entity | Origin (X Y Z) |
| --- | --- | --- |
| Flatbed, rear | `ammo_rockets` | `-76 -640 66` |
| Flatbed, center | `weapon_rocketlauncher` | `-32 -640 66` |
| Flatbed, front | `ammo_rockets` | `12 -640 66` |
| Brake van, center | `item_health_large` | `-192 -640 66` |

The deck of each freight car is at Z 46. Board from either side through
the gap over the gold step. The roof of the locomotive is also solid.
The train keeps moving through collisions. The locomotive's nose deals
crush damage on direct hits, subject to normal damage protection. The sides
and following cars push players aside when there is room. Any car crushes
trapped players and breaks up bodies in its path.

Jumping adds the velocity of the deck under your feet to your own movement.
On straight track a standing jump lands back in place. On bends you fly
along the tangent as the train keeps turning. Steer inward to stay aboard.

## Edit the railway

Open **Railway | Pine Loop** to reach the track and three grouped cars.
Each car has a small origin brush inside its chassis that sets its pivot.
Keep all three cars on the southern straight, facing +X, and leave their
`team` set to `pine_loop`. The initial distance between pivots sets their
spacing on the loop. The current spacing is 160 units. Keep the locomotive
at the largest starting X coordinate. Its forward-facing surfaces within
16 units of the front of the brush model form the impact zone.

The game follows a rounded rectangle defined by the car keys. If you move
or resize the track, update these coordinates on all three cars to match.
TrenchBroom moves the pivot brushes with the group, but the custom keys
are absolute coordinates.

| Key | Current value | Meaning |
| --- | --- | --- |
| `rail_min` | `-648 -640 0` | Minimum X and Y of the track centerline |
| `rail_max` | `504 640 0` | Maximum X and Y of the track centerline |
| `rail_radius` | `224` | Centerline bend radius in units |
| `speed` | `160` | Units per second, up to 200 |
| `dmg` | `1000` | Crush damage on a locomotive nose hit |

Allow space for the ends of the cars to swing outward on bends. Moving
brushes do not stop at scenery. Recompile after making changes.
