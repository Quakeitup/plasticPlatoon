# Campaign perks and mission equipment

**Design and playtest plan for single player, split-screen and network co-op.**
All prices, effects and unlocks below are playtest defaults.

The [player guide](../../README.md#campaign-perks) describes the playable
version. All six perks and both personal ultimates are available at the first
locker, including Combat Diver for maps with water. Hard Shell starts equipped.
See the [hook lane](../../maps/README-quartermaster-test.md) and
[field radio tests](../../tests/sandstorm/campaign_radio.inc) for authoring examples.
Parachutes and Sticky Boots are reserved for a future vertical mission.

The checklist below records the original milestones. Remaining playtests
include full runs with and without perks, Sprue balances along different
routes and four-player performance with everyone using Thermal Vision.

Players build a soldier over the campaign. Level designers decide where the
squad can fly, grapple or call in support. A player who spends every Sprue on
ammunition can still complete every required objective.

## What the player experiences

| When | Player choice | Design intent |
| --- | --- | --- |
| Green Army Base | Open a footlocker. Choose **Crackshot I** or **Field Medic I** for one slot. Both are free to own. Start with Field Medic equipped if the locker is skipped. | Give everyone a build before the first fight, even with zero Sprues. |
| Garden Infiltration | Try the perk in the opening fights. Finish the breach to open slot two in the Mission Complete shop. | Preserve the pistol and shotgun lessons and reward exploration. |
| Sandbox Assault | Bring two perks. Recover and extract the printer manual to open slot three at the next shop. | Choose between improving a favorite perk and buying a new one. |
| Swing Extraction | Bring up to three perks to the defense and helicopter fight. | Let the player use their strongest build before returning to base. |
| Green Army Base after extraction | Spend Sprues, train or take Deploy to finish the demo. | Give the squad a break after the three-mission set. |

For example, two players leaving Garden with 100 Sprues each could make
different choices. One buys Crackshot II for 75 and pairs it with Field Medic I.
The other buys Salvage I and Scavenger I for 50 each and equips both to
keep armor and ammo topped up. Either could spend the same 100 on Reinforced
Body I and equip both free perks.

### Quartermaster rules

- Keep the five existing four-tier upgrades, Resupply and Weapons. Add **Perks**
  as tab 4 at the [barracks lockers](../../maps/README-sandstorm.md#green-army-base)
  and [Mission Complete](../../README.md#mission-complete-quartermaster).
  Keep shortcuts 1–3, controller navigation, private **Close** at base and the
  squad **Ready** check between missions within the set. No swapping during combat.
- Show slots, wallet, equipped marks, current effect, next effect and price.
  Selecting a perk opens explicit **Buy / Upgrade**, **Equip / Remove** and
  **Back** actions. When full, let the player choose which slot to replace.
  Canceling keeps the old build. Buying a rank never silently replaces a perk.
- Ranks are permanent within that campaign save. Equip the highest owned rank
  once, swap freely at shops and retain ranks while unequipped. Each purchase
  advances one rank. The server checks the shop, player, expected rank, price,
  balance and slot legality before applying a change once.
- Keep equipment off the price list. Show its name, use hint and availability
  in the relevant player's view when issued or in range. Suppress all gameplay
  benefits in scored firing-range drills.

### First perk catalog

Each column gives the total effect at that rank. Start with four perks so
even a fully upgraded soldier has to leave one behind. Add Combat Diver and
Thermal Vision once their mission and visibility checks pass.

| Perk | I | II | III | Limits |
| --- | --- | --- | --- | --- |
| Crackshot | 10% less spread | 20% | 30% | Handheld hitscan weapons only. Apply once alongside aiming and stance. |
| Field Medic | 20% more healing | 40% | 60% | Ordinary health pickups. Keep caps, special overhealth, shop refills and revive settings intact. |
| Salvage | +1 armor | +2 | +3 | Once per hostile killed by the standing player, up to the vest cap. No friendly, prop or repeated corpse credit. |
| Scavenger | 20% more ammo | 40% | 60% | Placed bullet and shell pickups only. Keep ammo caps. Exclude dropped ammo, weapon grants and shop refills. |
| Combat Diver | 24 seconds of air | 36 seconds | Unlimited air | Normal water. Preserve suit and rebreather behavior and hazardous liquid damage. |
| Thermal Vision | 256 units | 384 units | 512 units | While aiming, show living hostile NPCs behind nearby cover. Exclude allies, dormant waves and scripted actors. |

**Pricing trial.** Charge 50 / 75 / 125 Sprues for ranks I / II / III, with
the two starter ranks already owned. A starter costs 200 to master. Another
perk costs 250 from scratch. Keep the existing wallet and earning rules.

The current loose BSPs contain the following opportunities per eligible player.
These figures count placed packs and secret targets only. They assume every
one is found and activated.

| Map | Packs | Secrets | Potential shared payout |
| --- | --- | --- | --- |
| `pp_garden_infiltration` | 9 worth 218 | 3 × 20 | 278 |
| `pp_sandbox_assault` | 9 worth 180 | 0 | 180 |
| `pp_swing_extraction` | 8 worth 160 | 0 | 160 |

Only the first two payouts can fund a later fight in the current route.
Collecting half their combined value gives 229 Sprues, enough to master a
starter and buy a 15-Sprue health refill. A squad that misses the secrets
could easily have less, especially if players also want to upgrade their gear.
[Loose monster drops](../../src/game/g_items.c) pay their collector. Packs and
secrets pay each eligible squad member. First golds at the range pay 25
personally. Budget for a four-player squad where one player gets no loose
drops or medals. Measure the actual balances before each shop on a direct run
and an exploration run. Aim for a typical player to afford rank II after
Garden and one rank III before Swing while still buying supplies. Tune prices
first if only completionists can specialize.

## How mission equipment works

The map grants access for a specific encounter. It costs zero Sprues and uses
zero perk slots. Existing maps keep their placed vehicles and ordinary routes.
Only maps with explicit authoring enable new abilities.

| Equipment | Author controls | First use |
| --- | --- | --- |
| Grappling Hook | Marked launch area and matching anchor surfaces | Optional elevated cache with a walkable return in the Quartermaster test range |
| Air Support | Radio, enabled encounter, legal impact area and shared call count | Test fixture only. Swing Extraction uses no radio. |
| Parachute / Sticky Boots | Designated drop or climb section, with a safe end | Future vertical mission |
| Tank / Jeep / Helicopter | Existing placed vehicles, room to maneuver, dismount and recovery points | Vehicle ranges, then a purpose-built mission |

### First playable equipment test

1. Extend [the test range](../../maps/source/pp_quartermaster_test.map) off
   the existing route. Keep the rescue checkpoint, spawns and Backyard Exit.
   Add a side platform, visible hook marker, safe floor and a way back.
2. Add proposed campaign-only brush entities `trigger_platoon_grapple` and
   `func_platoon_anchor`. Pair launch area `target` with anchor `targetname`.
   The anchor marks a patch of solid scenery. An optional objective relay
   enables the lane for the squad. Missing or invalid pairs disable that lane
   and produce a map diagnostic.
3. On **Use**, check the player's position, enabled lane, range and unobstructed
   trace to the marked patch. Check the actual impact against the same anchor
   before pulling. Reject unmarked walls, sky, actors and vehicles. Apply
   identical checks to inventory and console commands.
4. Track each pull independently. Leaving the launch box during a pull is
   expected. Let the player release at any time. Block new launches when the
   encounter closes and let existing pulls finish safely. Verify that early
   release and retained momentum cannot clear progression barriers.
5. Reach the cache with one player while another revives a teammate below.
   Leave via the usual exit. Confirm that everyone keeps their perks in Garden
   and nobody can grapple over the banks or breach.

### Air Support and ultimates

The field radio prototype is available for custom missions. Place a
`misc_platoon_radio` point 15 units above ground with a unique `targetname`.
Set `move_origin` and `distance` to the center and radius of the strike area.
Target the radio to open access and use `killtarget` to close it. Players
need line of sight within 96 units. The squad shares `count` calls (default one).

Using the marked radio enters
targeting. Show the impact line and remaining calls. Fire confirms and
Use cancels. Share the server query for preview and execution. Check the active
wave, clear overhead path and every bomb's blast area. Reject unsafe passes
near allies, objectives or outside the marked area without spending a call.
Resolve simultaneous requests once. Announce a successful call to the squad.
Close the radio before the helicopter phase. The encounter must still work
when nobody calls it in.

Players have **one personal ultimate slot** on a separate tab. Hard Shell
and Medic use the existing Ultimate binding. Personal kills earn 5% charge,
squadmate kills earn 3% and secrets and goals earn 20%. Check how often
players reach a full meter during a major encounter before tuning recharge.
Keep vehicle summons out of the catalog.

## Implementation order and acceptance checks

### 1. Play Garden with two different builds

- [x] Add a small campaign perk table and server queries for owned rank,
      equipped rank and active benefits. Use stable IDs independent of display
      order. Gate on `QM_Campaign()`. Leave deathmatch loadouts, rulesets,
      profiles and Zombies unchanged. Register new files in Make and CMake.
- [x] Append a pointer-free campaign record to [gclient_t](../../src/game/header/local.h).
      Save the ranks, three equipped IDs and unlocked slot count. Preserve the
      record through `PutClientAtSpawn`. Keep menu cursors and active effects
      transient. Do not enlarge the saved Quartermaster prefix.
- [x] In [savegame.c](../../src/game/savegame/savegame.c), write a versioned
      record after `range_progress` in `WriteClient` and read it in `ReadClient`.
      Register YQ2-11. Read v9/v10 with free ranks, no forced equipped perks
      on a mid-mission load and the current mission's slot allowance. Preserve
      wallets, upgrades, inventory and medals. Validate IDs, ranks and lengths.
- [x] Set the slot minimum from a campaign milestone table at successful
      completion, before the shop opens. Use the destination's minimum on
      direct start and late join. Keep the higher of that and the saved count.
      Repeated triggers, retries and the briefing never add extra slots.
- [x] Apply Crackshot in [weapon tuning](../../src/game/player/pp_weapon_tuning.c)
      and Field Medic in `Pickup_Health`. Test every rank, unequipped behavior
      and scored drills. Keep the default firing range results reproducible.
- [x] Extend [quartermaster.c](../../src/game/player/quartermaster.c)
      (`QM_Tab`, `QM_ShopRows`, `QM_Select`, `QM_Input`, `QM_SendLayout`) and
      [cl_screen.c](../../src/client/cl_screen.c) with a dedicated campaign page.
      Paginate to fit the 1,024-byte layout buffer. Test both starter perks in
      combat, two simultaneous purchases, held buttons, insufficient funds,
      replacement, save/load and the next map.

### 2. Complete the four-perk roster and test the restricted hook

- [x] Award Salvage in [Killed](../../src/game/g_combat.c) using `QM_AddArmor`.
      Apply Scavenger in `Pickup_Ammo` before `Pickup_AddAmmo`. Exclude both
      drop flags. Test caps, simultaneous kills and dropping and reclaiming ammo.
- [x] In [hud.c](../../src/game/player/hud.c), dispatch loadout stats by mode.
      Keep the 64-stat format. Audit readers of the reused words, especially
      dual pistols, hook controls, rescue bars and mortar targeting.
- [x] Register equipment entities in [g_spawn.c](../../src/game/g_spawn.c).
      Store enabled state and remaining calls in existing saved entity fields.
      Register new callbacks in the save tables. Keep the existing saved
      entity and level structure sizes. Precache only needed equipment.
- [x] Factor the hook physics out of the deathmatch-only path in
      [mobility.c](../../src/game/player/mobility.c) and
      [ClientThink](../../src/game/player/client.c). Preserve movement prediction.
      A valid revive, ladder, vehicle or locker interaction takes priority over
      a new shot. Check revive eligibility before movement consumes **Use**.
      Check Game Bird's Modifier + B routing and release behavior per seat.
- [x] Rebuild the test map with `python3 tools/maps/build_quartermaster_test.py`.
- [ ] Run `exec quartermaster_test.cfg` and `exec quartermaster_test_coop.cfg`.
      Test the cache, shop and Garden transition, including the cases below.

| Event | Personal progression | Mission equipment |
| --- | --- | --- |
| Downed, waiting or spectating | Retain choices and suspend benefits | Cancel targeting and pulls. Clear movement flags and prompts. |
| Revive or checkpoint redeploy | Resume that player's build | Recheck current access. Preserve spent calls. |
| Save and load | Restore each saved player's choices | Restore enabled areas and remaining uses. Clear unfinished targeting and pulls. Design a safe landing below the lane and test saves mid-pull. |
| Disconnect or join | Match returning players through the existing co-op seat IDs. New players get starters and current slots. | Read shared encounter state. A missing player cannot take required gear away. |
| Full squad wipe | Keep purchases through `coop_restart` | Reset the fresh map's encounters and calls. Solo reload follows the chosen save. |
| Map exit | Keep wallet, ranks, slots and selections | Release temporary gear and clear transient state for every seat. |

### 3. Verify the first release on the campaign route

Run the full route from base to end card solo, with two LAN clients and with
two and four local players. Verify Garden's barrel breach, Sandbox's one-player
manual extraction and Swing's all-survivor rally. Check that the flight
returns everyone to the barracks with their wallets and medals, that the
briefing stays silent and that Deploy ends the demo. Run once with no perks or
optional gear. Use the [current Garden route](../../maps/garden-infiltration-level-design.md)
and check the packaged BSPs. The standalone `pp_sandstorm` radio mission is
a separate test case.

### 4. Introduce specialist perks and the radio individually

- [x] Implement Combat Diver in [P_WorldEffects](../../src/game/player/view.c).
      Test normal air, long dives, surfacing and hazards.
- [x] Restore submerged players and their remaining air in a two-seat save test.
- [ ] When authoring a swimming mission, give everyone loaned breathing
      gear for any mandatory extended dive.
- [x] Adapt the Unnatural Senses effect in
      [sv_entities.c](../../src/server/sv_entities.c) and
      [cl_entities.c](../../src/client/cl_entities.c). Select eligible enemies
      per viewer on the server. Cap extra entities by range and count.
- [ ] Check all four views in a live fight and measure frame time and
      network traffic while aiming.
- [x] For the radio, share the impact calculation in
      [deploy.c](../../src/game/player/deploy.c) with `G_StrikeSight` and add
      the campaign restrictions above. Test two simultaneous callers, a save
      before and after a strike, an obstructed target and the wave transition
      while aiming.

### Regression coverage

| Area | Existing entry points |
| --- | --- |
| Wallet, shops, campaign transitions and competitive isolation | `sh tests/sandstorm/run_tests.sh`, `sh tests/rulesets/run_tests.sh` |
| Rescue, old saves, reconnect and equipment callbacks | `sh tests/coop_rescue/run_tests.sh`, `python3 tests/savegame/test_function_tables.py`. The Sandstorm suite covers v9/v10 fixtures and a v11 round trip. |
| Grappling, prediction and Thermal Vision | `sh tests/ladders/run_tests.sh`, `sh tests/rate/run_tests.sh` and the Sandstorm suite. |
| Input and small screens | `sh tests/input/run_gamebird_tests.sh`, `sh tests/screen_image/run_gamebird_hud_tests.sh` |
| Live saves and per-player views | [Split-screen smoke tests](../../tests/splitscreen/README.md) with `--rescue --save-resume --players 2` and `--rescue --players 4 --size 240x240` |

Ship the first four perks and the tested equipment rules when the save,
shop, co-op and route checks pass. Update the player guide and map authoring
examples alongside each playable feature.
