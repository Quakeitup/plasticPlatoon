# Playroom ultimate price trial

[Results](report.md) · [Comparison by lineup](comparison.csv) · [Purchase timing](progression.csv) · [Archive](evidence.zip)

All three fresh batches used the [previous rotation](../ffa-rotation/report.md) server build. The trial ruleset changed the purchase prices of Mounted from 100 to 200 and Battle Tank from 400 to 600 Sprues. Standard prices applied to every other item, including Helicopter at 1,000. The trial did not change combat abilities, spawn charge, grenade count, perk prices, upgrade priorities or the live game's defaults.

## What was compared

Each price and lineup combination used 12 independent server starts with seven continuous rounds apiece. Each of the 12 slots received each shopping plan once, including repeats of the control. Within a matched pair of servers the slot assignments, bot names, difficulty, map, game settings and initial random offsets were the same. The bots carried their gear, earnings, upgrades and learning into the next round of their series. No items were granted. All bots started empty with zero Sprues. Each FFA round ended at 50 net points. Navigation uses wall-clock budgets, so matching the setup does not guarantee identical events.

- **Original lineup** (`paid`) repeats the eight shopping plans and four no-purchase controls from the last experiment. Two bots buy Mounted and none buys Battle Tank. This lineup isolates a change to Mounted in the presence of the previous opponents. The original 84 rounds at standard prices were read from the prior archive. The 84 trial rounds were new. The previous single-round tests handed out all gear before play and disabled purchases. Prices cannot affect those tests.
- **Matched perk pairs** (`vehicles`) uses the nine combinations of three pairs and three ultimates, plus three no-purchase controls. The pairs are Dual Pistols + Grenadier, Crackshot + Grappling Hook, and Sprue Spree + Item Magnet. Each pair has one Mounted, one Battle Tank and one Helicopter shopper. Standard and trial batches each played 84 new rounds. The two prices changed together, so this tests how Battle Tank fares in the proposed economy. Helicopter's price stays fixed, though it faces changed opponents.

Identical Brutal regular bots used 40 Hz and a 1 ms navigation budget. The benchmark disabled name-based combat variation. The shop used the assigned preferences with the same upgrade priorities for every shopper. Each bot could buy one early tier before finishing its kit. Afterward, it invested in more upgrades, subject to the usual limits. The control bots banked everything.

## Interpretation

The main score comparison is the change in a shopper's margin over that round's mean unequipped bot. This adjusts for differences in round pace. It includes any knock-on effects of savings, earnings, upgrade progression and the changed opposition. Raw net score, K/D and wins are also shown. A win counts a share of first place as one win for every tied bot. The number of wins in the matched perk test pools three buyers per ultimate in each match. Each ultimate therefore has three opportunities to win in each of 84 games.

For each score difference, the three buyers of an ultimate (where applicable) and the rounds within each server are averaged first. Trial minus standard is then computed for each of the 12 matched rotations. The approximate 95% interval uses a paired t interval with 11 degrees of freedom. These are exploratory intervals without correction for multiple comparisons. Intervals spanning zero leave the direction unclear. Purchase times use cumulative game minutes excluding intermissions and are medians among buyers. A purchase during awards becomes playable in the next round. A deployment can count as a use even if the bot never boards the vehicle.

## Files and reproduction

- [Comparison](comparison.csv) includes score, advantage over controls, wins, K/D, uses, frags, deaths and points per minute across all seven rounds and three shorter periods. Columns beginning with `score_` describe raw score changes. Columns beginning with `delta_vs_bank_` describe changes in advantage. The ahead and tied fields count matched rotations. Single-word ultimate rows in the second lineup pool all three perk pairs.
- [Progression](progression.csv) gives purchase counts, readiness at the start of rounds two and four, full kits at round seven, and mean final upgrade tiers. [Shopper details](shoppers.csv) give individual milestones.
- [Round snapshots](rounds.csv), [transactions](purchases.csv), [ultimate uses](activations.csv) and [weapon kills](weapons.csv) can be joined by suite, prices, seed, round and bot. All 48 logs and the benchmark scripts are in the archive.

To regenerate the CSVs after extracting the archive, run the following from the extraction root with Python 3.10 or later.

```sh
python3 tools/balance/price_stats.py logs regenerated
```

To play new matches from the project root, follow the [benchmark prerequisites](../../tools/balance/README.md). Supply a fresh log directory and the archive containing the original price controls. The runner makes a private build, then starts the three new batches.

```sh
python3 tools/balance/price_rotation.py build/ultimate-prices/logs output/ffa-rotation/evidence.zip --jobs 6
python3 tools/balance/price_stats.py build/ultimate-prices/logs build/ultimate-prices/results
```
