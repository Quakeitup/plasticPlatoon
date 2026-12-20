# Deathmatch item placement

**Give players a reason to take each route.** A new spawn should be able to
find a useful weapon without a perk. A player who learns the room should know
where to refill, where to recover and which climbs are worth the effort.

This guide records the final [Pine Loop Playroom](README-playroom.md) layout.
Use its counts and distances as a reference for a similarly sized arena.
For a different level, keep the relationships between items and routes and
adjust the numbers to its size, movement options and match rules.

## Survey before placing anything

1. **Identify the live map.** Follow the menu entry and match preset to the
   loaded BSP, then find its editable source and build script. Toy Room's
   [deathmatch preset](../baseq2/toy_room_dm.cfg) loads `pp_playroom.bsp`,
   built from [pp_playroom.map](source/pp_playroom.map).
   The older `pp_toy_room` source and generator describe a different layout.
2. **Hide pickups and trace the routes.** Walk the perimeter, cross the center
   and inspect the room from above and below. Mark cover, exposed crossings,
   exits, sightlines, moving hazards and every usable shelf height. Trace where
   a player can go with the starting loadout before trying mobility perks.
3. **Record candidate spots by landmark.** For each, note the support surface
   and Z, approach, exit, available width and headroom, what a player can see
   from the approach and what makes the detour worthwhile. Mark space for the
   entire pickup group. Reserve rare perches and moving platforms first.
4. **Reject false openings.** A center point can be clear while the approach
   is blocked. The rightmost window cubby has space behind its bin, but a
   standing player cannot pass it. An open cubby farther along fits a rifle,
   two boxes and a way out.

## Match the reward to the effort

| Access | What to place | Toy Room decision |
| --- | --- | --- |
| Walk through or make a small detour | Common weapons, regular health, loose sprues | Three easy sprue trails by the basket, jeans and drumstick draw players to different parts of the floor. |
| Look behind cover or enter a recess | A useful weapon or a small mixed ammo cache | We swapped the sofa shotgun with the window-seat flamethrower to give players a stronger reason to explore under the sofa. |
| Take stairs, jump between props or climb | Stronger rewards and large health | Body armor is in the dollhouse attic. Mega health is on the south bookcase. Separate routes keep one climb from awarding both. |
| Reach a high shelf or a narrow top | Rare supplies and optional movement rewards | The highest cubbies and closet shelf hold mines. The ceiling light holds the second sniper. |
| Board a moving landmark | A complete pickup group that justifies the risk | The train carries the rocket launcher between two boxes on the flatbed. A 25-health pickup on the brake van gives riders a reason to cross cars. |

**Sprue packs have a stricter rule.** Put each on top of a recognizable
object where collection takes a drop from above, Sticky Boots or the grappling
hook. Try the easiest approach first. If ordinary stairs, a nearby prop or a
jump from below allows collection, move the pack. Keep the nine loose sprues
easy to collect without perks.

To repeat the grapple tests, use the `hooked` preset in a private session.
The starting coordinates below are at the player's feet. Aim from standing
eye height at the wall or ceiling above the landing, then tap Use. These
tests used assisted starts and normal grapple movement after launch.

| Final pack location | MAP origin | Start (feet) | Aim point |
| --- | --- | --- | --- |
| Entry door frame | `-900 -942 930` | `-900 -405 263` | `-900 -960 1060` |
| Upper café shelf, near the front edge | `-110 -832 799` | `-110 -280 6` | `-110 -839 1152` |
| High corner of the TV | `1104 313 767` | `808 308 0` | `1104 308 1152` |
| Curtain rod | `-152 865 1054` | `-152 522 6` | `-152 868 1152` |

## Place complete groups, then spread them around the level

1. **Choose independent routes for duplicates.** Put one copy on each side
   of the arena where possible. If one player can collect both in a single
   short pass, move one. The balcony and ceiling light work as separate sniper
   routes because of the climb between them. Toy Room checks at least 1,000
   units between matching weapons in 3D, measured with the train parked.
2. **Give every weapon two matching boxes.** Keep all three on the same
   accessible surface. Use a line on a narrow ledge or a shallow arc in a
   cubby. On the north bookcase the double barrel sits at `1000 505 74` with
   shells at `1036 442 74` and `1036 568 74`. The gun is visible first and
   each box is about 73 units away. Most groups allow 65–80 units per side.
   The flatbed uses 44 to keep both boxes aboard.
3. **Give other routes independent supplies.** Tuck two or three different
   ammo types into recesses between weapon stops. Cover every ammo type away
   from its weapon. Keep hand grenades in pairs. Separate mines from the easy
   caches so players have to climb for them.
4. **Review the whole room in elevation.** Move existing groups up before
   adding more items. Stock every usable shelf level, including cabinet tops.
   Alternate weapons, health, armor and supplies. Leave room to land, turn
   and exit. Keep ordinary recovery options on the floor.
5. **Check starts in both directions.** Place `info_player_deathmatch` in
   corners, behind props and in open cubbies. Face the player toward a clear
   exit. Check what they see and whether a popular perch sees them immediately.
   A weapon can be nearby. Keep starts off pickup triggers and outside the
   full swept path of moving scenery. Preserve the solo start and camera.

### Adapt the layout to another arena

Sketch a route from each spawn to a first weapon, a refill and a recovery
spot. If most paths run through the same doorway, move a complete group to
an alternate approach. On a small map, reduce the number of repeated groups
before squeezing their boxes together. On a large map, use mixed caches and
health to break up long empty stretches. Keep the spacing within each group
close to player scale even when the room gets bigger.

For example, in a warehouse, a pallet recess could play the role of the
sofa, a stair landing could hold body armor and a crane beam could hold a
sprue pack. Check the beam from the tallest nearby crate. If a regular jump
collects the pack, move it farther along the beam and retest the grapple.

## Toy Room inventory

The final layout has **143 pickup entities and 16 deathmatch starts**. Count
boxes and individual sprues separately. The [standard rules](../src/common/pp_rules.c)
give players a pistol and knife at spawn. Ten weapon types appear twice,
including the second sniper added during playtesting. The mortar cannon
appears once. The brief called for at least ten regular and six large health
packs. The table below records the final counts.

| In-game pickup | MAP classname | Matching box | Locations |
| --- | --- | --- | --- |
| SMG | `weapon_smg` | `ammo_light_bullets` | Entry, bunny |
| Rifle | `weapon_machinegun` | `ammo_bullets` | Window cubby, under the activity table |
| Shotgun | `weapon_shotgun` | `ammo_shells` | Closet, window seat |
| Double barrel | `weapon_supershotgun` | `ammo_shells` | Wooden walls, north cubby |
| Thunderhead | `weapon_thunderhead` | `ammo_shells` | Floor lamp, south cubby |
| Heavy machinegun | `weapon_chaingun` | `ammo_bullets` | Sofa seat, tabletop books |
| Grenade launcher | `weapon_grenadelauncher` | `ammo_gl_rounds` | Dollhouse, upper TV shelf |
| Rocket launcher | `weapon_rocketlauncher` | `ammo_rockets` | Train, high north shelf |
| Flamethrower | `weapon_hyperblaster` | `ammo_cells` | Under the sofa, café sink |
| Sniper rifle | `weapon_railgun` | `ammo_slugs` | Dollhouse balcony, ceiling light |
| Mortar cannon | `weapon_bfg` | `ammo_mortar_rounds` | Blanket fort |

The mortar rounds use `"model" "models/items/ammo/gl_ammo/medium/tris.md2"`
in the MAP. Keep the mortar classname so the box gives the right ammunition.

| Group | Count | Details |
| --- | ---: | --- |
| Weapons and their boxes | 63 | 21 weapons and 42 matching boxes |
| Independent ammo | 24 | Nine mixed caches, six triples and three pairs |
| Throwables | 15 | Six pairs of `ammo_grenades` and three `ammo_prox_mines` pickups |
| Sprues | 13 | Three trios of `item_sprue` and four `item_sprue_pack` |
| Armor | 6 | Three pairs of boots (`item_armor_jacket`), two helmets (`item_armor_combat`), one vest (`item_armor_body`) |
| Health | 22 | 12 `item_health` (+10), nine `item_health_large` (+25), one `item_health_mega` (+100) |

## Verify the layout

**Check the compiled geometry.** On flat surfaces, Toy Room places ordinary
pickups and packs 20 units above support, loose sprues 12 and deathmatch
starts 28. [droptofloor](../src/game/g_items.c) traces down 128 units with a
30-unit cube for most pickups and a 12-unit cube for loose sprues. An item
that starts in solid space disappears. Check the settled position and allow a
32 × 32 × 56 standing player, extra headroom for the spawn lift and clearance
on the way in. Recheck sloped, narrow and moving surfaces in-game.

**Adapt the checks.** [verify_playroom.py](../tools/maps/verify_playroom.py)
uses [compiled BSP collision helpers](../tools/maps/verify_sandkeep.py).
It checks for exactly two matching boxes within 80 units of each weapon and
at least one pickup of each matching ammo type and mines more than 96 units
from every weapon. It checks grenade pairs and sprue trios within 80 units.
For this room it checks shelf coverage, support at Z 700 or higher for mines
and packs, and 48 extra units of drop clearance for packs. Replace the room
bounds, heights and counts when adapting these checks. A distance check can
pass through a wall, and height alone cannot prove a difficult approach.

From the repository root, use the level's own builder and verifier. For Toy
Room, the builder compiles the hand-edited MAP and updates the operation pack.

```sh
python3 tools/maps/build_toy_room.py
python3 tools/maps/verify_playroom.py
./release/play-portable.sh +exec toy_room_dm.cfg
```

**Test the installed game.** Use standard deathmatch to see the actual pickups.
In an isolated local session with cheats enabled, `listentities weapons ammo items`
reports positions after settling. Check for `droptofloor` warnings and compare
counts with the source. Ride through a bend and check cargo after pickup and
respawn. For each difficult reward, test a real approach and a way back down.
Starting a test directly above a pack proves the landing only. In Toy Room,
all four drop tests together awarded 80 sprues under standard rules. A separate
run with the `hooked` preset confirmed four grappling routes from lower surfaces.

For the next map, leave the inventory, landmark choices, intentional exceptions
and tested routes in its README. Record any approaches that still need a playtest.
