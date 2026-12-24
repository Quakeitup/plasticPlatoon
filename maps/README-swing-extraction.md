# Swing Extraction field radio

The second paratrooper wave enables one optional Air Support call for
the entire squad. Return to the clearing entrance and find the tripod
with the green antenna. Tap **Use** to target, aim at open ground between
the alphabet blocks and press **Fire** to confirm. The green line spans
the first and last impact. A red X means the pass is unsafe. Tap **Use**
again or walk away to cancel. Radio access ends when the third wave begins.
Skipping the call leaves the encounter and extraction requirements unchanged.

## Place a radio

1. Place a `misc_platoon_radio` point 15 units above the ground. Give it a
   unique `targetname`, an optional `message` to announce availability and
   a shared `count` of calls. The default is one. Players need a clear line
   of sight within 96 units.
2. Set `move_origin` to the center of the target area and `distance` to
   its radius. Exclude scripted objectives. All blast radii must fit inside
   the sphere and clear allies and extraction triggers. The overhead path
   must be clear to the sky or for the full 1,008-unit drop.
3. Open access by targeting the radio from the encounter. A later relay
   closes it with `killtarget`. Repeated activations cannot refill it.
   The [Swing source](source/pp_swing_extraction.map) uses the same wave
   relays for all difficulties.

## Rebuild and check

For radio-only changes, use the q2tool build that compiled the level.
The [rebuild script](../tools/maps/build_swing_radio.py) checks the original
geometry, lighting, visibility and other entities before replacing the BSP
and operation pack. Copy `baseq2/operation-swing-extraction.pk3` to the
runtime's `baseq2` directory.

```sh
python3 tools/maps/build_swing_radio.py --tool /path/to/q2tool
```

After building the client and game, run the [capture sequence](../tools/maps/swing_radio.json)
with a fresh label. The harness starts a two-slot co-op server with one
local player. It walks into the encounter, telefrags the first wave at
its landing sites, then checks the radio announcement, an unsafe attempt
and a successful call.

```sh
python3 tools/maps/capture_sandkeep.py --map-name pp_swing_extraction \
  --map baseq2/maps/pp_swing_extraction.bsp --materials baseq2 \
  --views tools/maps/swing_radio.json --output-root build/swing-radio \
  --display-backend dummy --renderer soft --size 640x360 --label wave-two
```
