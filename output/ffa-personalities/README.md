# Playroom personality shopping trials

See [the results](report.md) and [the evidence archive](evidence.zip). All trials used Playroom FFA, 12 bots, 40 Hz, 1 ms navigation budget, explicit Brutal difficulty and a net score limit of 50. Each series started without gear, tiers or Sprues. Bots carried their progress through awards, respawns and map changes until the series ended. The perk prices and the two-grenade minimum were identical in both samples.

## Series and controls

- The two **personalities** runs used seeds 601 and 602 over 26 rounds each, with two bots of each of six specialist personalities. Each seed changed which slots were assigned each personality. Before and after used the same slot assignments and random offsets. All 104 of these rounds were run for this comparison. The old build was copied before the edit. Both builds ran the actual shopping AI, with no purchases dictated by the test. The test server checked every bot's active personality at both ends of every round.
- The **stock** series used 26 regular-bot rounds and seed 1. Slot priorities come from the game's existing internal perk and ultimate order, independent of the price list. The new shop keeps these targets even when a cheaper alternative is available. Two of the twelve slots repeat combinations because there are ten catalog positions.
- The **check** series used nine rounds and seed 401. One regular bot in slot B03 played against eleven unchanged plans, including two no-purchase controls. The other eleven followed fixed purchase lists. These plans test the regular shop in the earlier mixed lobby.
- The old stock and check samples came from the [previous Playroom run](../ffa-playroom-retest/report.md). Those 35 archived rounds and the 139 newly played rounds give 87 rounds per policy. Settings and plan assignments are matched for all four comparisons. The perk-only, ultimate-only, upgrade-only and fixed-build studies use scripted purchases in every slot. Those tests bypass the shopping change and were excluded.

Each bot's combat personality stayed active. Explicit skill prevents the usual Hunter and Recruit difficulty adjustments. Aim, perception, positioning, aggression, weapon selection, throwable use and shopping preferences still vary by personality. Navigation is time-budgeted and game events diverge on reruns. Outcomes show how these combinations played together, with two independent assignments per specialist and repeated observations within each series.

## Data

- [profiles.csv](profiles.csv) summarizes each personality. Scores and earnings are per bot per round. K/D divides total frags by total deaths. Wins count distinct rounds won by a personality, including ties. The seed columns show the two assignments separately.
- [shopping.csv](shopping.csv) lists each AI shopper's intended kit, final gear, spending, milestones and banked Sprues. A target purchase includes a permanent unlock even if it was later replaced. The kept column checks the exact final kit. For the previous regular shop, targets are the corresponding slot's preferences under the new policy.
- [playtime.csv](playtime.csv) compares cumulative tier purchases at 60, 120 and 180 minutes of gameplay, including bots without upgrades.
- [progression.csv](progression.csv) gives after-awards kit counts, Tier V counts, mean total tiers out of 25 and mean balances. Distinct kits include only complete sets of two perks and one ultimate. Tier V means at least one maxed track.
- [rounds.csv](rounds.csv), [purchases.csv](purchases.csv), [uses.csv](uses.csv) and [weapons.csv](weapons.csv) contain individual observations. Times are game minutes excluding menus unless a column specifies seconds. Activations of a vehicle ultimate include deployments that the bot might never board.

## Repeat or audit

Use the [balance tool prerequisites](../../tools/balance/README.md). The following commands run the new policy with the same seeds, slot assignments and settings. Choose a fresh log directory. Archives include the old and new logs, the runner and a patch showing the exact shopping code change.

```sh
python3 tools/balance/run.py build/playroom-personalities/after --suites personalities stock --rounds 26 --seed 1
python3 tools/balance/run.py build/playroom-personalities/after --suites personalities --rounds 26 --seed 2
python3 tools/balance/run.py build/playroom-personalities/after --suites check --rounds 9 --seed 1
```

To reproduce the comparison without playing new matches, extract the archive to a fresh directory and run the command below from the project root, substituting the extraction directory. The script writes the CSVs beside itself. It checks the original and revised settings, zero starts, score limits, transactions, tier counts, carryover and weapon kills. It also checks the revised shoppers against the expected kits, rejects off-plan gear, and verifies they keep all acquired gear and buy at most one upgrade while saving.

```sh
python3 output/ffa-personalities/compare.py path/to/extracted/logs
```
