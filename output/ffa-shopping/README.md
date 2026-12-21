# Playroom follow-up

Two separate tests used 12 regular Brutal bots starting with zero Sprues, 50-point FFA rounds, 40 Hz and a 1 ms bot navigation budget. Sprues, unlocks and upgrades carried over between rounds within each series. All prices stayed at their defaults. The [original study](../ffa-balance/report.md) provides the comparison runs.

## Shopping change

After the starter purchases, bots now try to buy one preferred tier each round before looking for better equipment. If that tier is out of reach they can still buy gear. They can spend spare Sprues on other tracks once they finish saving for equipment.

| Median game time from a fresh start | Previous | Revised |
|---|---:|---:|
| First ultimate | 1:04 | 1:38 |
| First perk | 2:37 | 3:00 |
| First upgrade | 187:22 | 4:51 |
| Second perk | 7:52 | 9:00 |
| Dual Pistols | 25:52 | 29:35 |
| Grenadier | 31:45 | 35:41 |

The original series ran 26 rounds. The first upgrade took 16–22 rounds. In the new six-round series every bot bought its first upgrade on a respawn during round one, between 3:21 and 8:54. Eleven bought their second perk during play and one after awards. All 12 bought exactly one tier per round and ended with four tracks at Tier I and one at Tier II. This run covers early progression only.

Both series used seed 1. Navigation depends on wall-clock time, so even starter purchases can vary. See [milestones](stock/milestones.csv), [purchases](stock/purchases.csv) and [round results](stock/rounds.csv).

## Two spawn grenades

In a private build, the Grenadier minimum at spawn in `DM_LoadoutSpawn` changed from four to two. Map pickups and inventory limits stayed the same. This test used the original fixed purchase plans, independent of the shopping change. Each series had one bot per perk plus two bots that saved their Sprues. Each condition ran twice for nine rounds with the same two shuffled assignments, seeds 101 and 102.

| Spawn grant | Perk | Mean net score | Lead over savers by series | Wins | Hand grenade frags |
|---|---|---:|---:|---:|---:|
| Four | Grenadier | 45.9 | +15.8 / +16.9 | 8 of 18 | 334 |
| Two | Grenadier | 42.7 | +12.4 / +12.6 | 4 of 18 | 291 |
| Four | Dual Pistols | 44.4 | +14.3 / +15.5 | 7 of 18 | 11 |
| Two | Dual Pistols | 46.1 | +15.2 / +16.6 | 9 of 18 | 11 |

Grenadier stayed competitive with two grenades. Its hand grenade frags fell by 13% and its average lead fell from 16.4 to 12.5 points. Dual Pistols led in both two-grenade series. The same two bots played each perk across the 18 rounds per condition, so the precise win counts could move substantially on repeat runs. These rounds tested one perk per bot, leaving combinations, human play and proposed prices untested.

See [all perks](two-grenades/performance.csv), [weapon kills](two-grenades/weapons.csv) and [round results](two-grenades/rounds.csv). The [logs and comparison script](logs.zip) preserve the three new series. Use the folder names to distinguish the experiments. The standard label in the logs and tables refers to the price ruleset.
