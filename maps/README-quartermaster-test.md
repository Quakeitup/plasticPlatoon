# Quartermaster test range

Use `exec quartermaster_test.cfg` for solo play or
`exec quartermaster_test_coop.cfg` to host. For local co-op, choose the
`pp_quartermaster_test` map. The green Backyard Exit takes the squad to the
Quartermaster and then into Garden Infiltration. The west wall near the
starting supplies still contains the [co-op checkpoint](../tests/splitscreen/README.md).

## Try the grappling hook

Go through the blue arch and clear the soldiers. Stand on the **A** tile
at the far end of the range. Turn west toward the matching **A** on the
wall above the rockets and armor. Aim at the wall marker and tap **Use**
(E, gamepad West, or Modifier + B on Game Bird). Tap again to release early.
The hook releases automatically at the marker. Walk off the shelf to return.

Each player can use the lane independently. Reviving a downed teammate takes
priority. A missed shot costs nothing. The five-second cooldown starts when
the hook catches. The lane grants no inventory item and requires no purchases.

## Add a lane to a campaign map

1. Build a stationary brush with a visible marker. Give it classname
   `func_platoon_anchor` and a unique `targetname`, such as `range_hook_a`.
   The actual brush is the solid catch surface. Keep it clear of the landing
   area and avoid hiding it inside world geometry.
2. Add a single axis-aligned box brush with classname `trigger_platoon_grapple`
   over a marked floor tile. Set `target` to the anchor name. Cover the
   player's origin when standing or crouching on the tile. The invisible
   box controls where players can launch.
3. To unlock the lane with an objective, set `spawnflags` to `1` on the
   launch box, give it its own `targetname` and fire that name from the
   objective relay. A later relay can `killtarget` the box to close the lane.
   Closing blocks further shots. Players who have already caught the anchor
   can finish their pulls.
4. Keep the marker within 1,344 units and provide a clear shot from the pad.
   Check the full player hull along the approach. Leave room above the catch
   point and a safe landing beneath the route. Test early releases and saves
   in flight. Verify that the player cannot bypass objectives with retained
   momentum.

See the [editable range](source/pp_quartermaster_test.map) for a complete pair.
Rebuild the BSP and operation pack with
`python3 tools/maps/build_quartermaster_test.py --tool /path/to/q2tool`.
Copy `baseq2/operation-quartermaster-test.pk3` into the runtime's `baseq2`
directory before launching the updated range.

## Runtime check

After building the client and game, run the isolated capture harness with
the [hook views](../tools/maps/quartermaster_hook.json). Pick a fresh label
for each run. The first view turns off the harness's initial noclip mode.
The next shots check an off-pad attempt and an unmarked wall. The last shot
uses normal movement to reach the cache.

```sh
python3 tools/maps/capture_sandkeep.py --map-name pp_quartermaster_test \
  --map baseq2/maps/pp_quartermaster_test.bsp --materials baseq2 --assets baseq2 \
  --views tools/maps/quartermaster_hook.json --output-root build/quartermaster-test \
  --display-backend offscreen --renderer gl3 --size 800x480 --label hook-check
```
