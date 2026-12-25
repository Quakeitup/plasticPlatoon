# Swing Extraction

Defend the clearing through the paratrooper waves, then shoot down the
enemy helicopters. When the dropship arrives, all surviving soldiers must
reach the top of the bird bath. The [mission](source/pp_swing_extraction.map)
has no field radio or Air Support objective.

After the 12-second flight, the squad returns to [Green Army Base](README-sandstorm.md#green-army-base).
Shop at the footlockers or visit the range. The Deploy door is already
open and leads to the demo end card.

## Rebuild and check

For point entity changes, use the same q2tool build that compiled the
level. The [rebuild script](../tools/maps/build_swing_extraction.py) checks
geometry, lighting and visibility before replacing the BSP and operation
pack. Copy `baseq2/operation-swing-extraction.pk3` to the runtime's
`baseq2` directory.

```sh
python3 tools/maps/build_swing_extraction.py --tool /path/to/q2tool
```

After building the client and game, run the [capture sequence](../tools/maps/swing_extraction.json)
with a fresh label. The harness starts a two-slot co-op server with one
local player. It enters the clearing, telefrags the first wave at its
landing sites and revisits the entrance. Check that the entrance is clear
and no radio prompt appears.

```sh
python3 tools/maps/capture_sandkeep.py --map-name pp_swing_extraction \
  --map baseq2/maps/pp_swing_extraction.bsp --materials baseq2 \
  --views tools/maps/swing_extraction.json --output-root build/swing-extraction \
  --display-backend dummy --renderer soft --size 640x360 --label clearing
```
