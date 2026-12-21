# FFA balance trials

Run from the repository root on Linux with Python 3.10+, GNU Make, a C compiler,
`stdbuf` and the regular server build dependencies. The runner reads the packaged
`plastic-platoon.pk3`, `operation-toy-room.pk3` and `operation-tile-tide.pk3`
from `release/baseq2`.

## Run an experiment

A quick test takes two 50-point rounds on Playroom. Use a new log directory
for each run. The runner refuses to overwrite a series.

```sh
python3 tools/balance/run.py build/ffa-quick --suites check --rounds 2
python3 tools/balance/analyze.py build/ffa-quick build/ffa-quick/data
```

For a longer comparison, use the same seed and add `--reprice` on the second
run to change only the three item prices. Run the analyzer once both finish.

```sh
python3 tools/balance/run.py build/ffa-price --suites check --rounds 9
python3 tools/balance/run.py build/ffa-price --suites check --rounds 9 --reprice
python3 tools/balance/analyze.py build/ffa-price build/ffa-price/data
```

To repeat the full 152-round study, including the two price comparisons,
run the following. This can take a long time. Each worker runs one independent
server. Reduce `--jobs` to leave more CPU for other work.

```sh
python3 tools/balance/run.py build/ffa-study --study --jobs 3
python3 tools/balance/analyze.py build/ffa-study build/ffa-study/data
```

Without `--study`, choose any combination of `--maps playroom sandbox2 tile_tide`
and `--suites stock perks ults tracks check builds personalities`. The defaults are six rounds
of stock shopping on Playroom, 40 Hz, Brutal difficulty, and a 1 ms navigation
search budget per 100 ms step. Use `--nav 8` for the normal navigation budget.
Changing `--seed` shuffles the plan assignments and advances the game's random
stream by a different number of draws. The logged seed includes an offset per
map and suite. Wall-clock limits on navigation mean scores can vary on reruns.
The fixed `--study` schedule in `run.py` uses only the output path and job count.

## What changes during a trial

Each series has 12 bots, all starting with no Sprues, equipment
purchases or tiers. Each round ends when someone reaches a net score of 50.
The in-game awards, shopping, map restart, trained routes, wallets and loadouts
continue normally. The next series starts a clean server with fresh bots.
The headless server runs the actual game and collision maps with no network
sockets, rendering, wall-clock pacing, player profiles or bot navigation cache
from an existing install.

The runner compiles copies of the current working tree in a temporary directory.
It skips the dedicated server sleep, runs the queued bot commands without a
joining client, logs game events, and quits after the requested intermissions.
Its source edits use exact anchors and fail on an unexpected source layout.
The private build uses normal rewards, equip functions, upgrade limits and bot
combat. Its only change to shopping is which purchases a bot requests.

| Suite | Shopping policy |
| --- | --- |
| stock | The regular bot's unmodified shopping AI in all 12 slots |
| personalities | Two bots of each specialist personality, with their actual combat and shopping AI |
| perks | One bot per perk, plus two that bank everything |
| ults | One bot per ultimate, plus two that bank everything |
| tracks | Dedicated upgrade paths, the Body/Vest pair, and Shockwave with and without Field Training |
| check | Single purchases, combinations, stock shopping and controls together on the same map |
| builds | Two bots per strategy, including cheap, premium, defensive and economy-first paths |

The `personalities` suite shuffles the six specialist pairs by seed. The
server verifies each slot's personality at the start and end of every round.
All other suites use regular bots. The `stock` and `style_` labels use the
game's own shopping decisions. To run two 26-round specialist series, use
`--suites personalities --rounds 26` with `--seed 1` and then `--seed 2`.
The full historical `--study` schedule stays unchanged.

For the fixed plans in `run.py`, a bot saves
for the first missing item in its list. Once it buys an upgrade tier it can
work on the next track that round. It returns to the higher priority track
next round. Use at most two perks and one ultimate per fixed plan. The
`bank` control earns the same rewards and makes no purchases. The optional
trial ruleset changes Dual Pistols to 250, Grenadier to 300 and Mounted to
250, for one series only.

## Reading the evidence

Each log starts with the series settings, plans by slot and random offset.
Keep all its rounds together. The analyzer checks the score limit, starting
wallets and kits, round resets, carryover, tier counts, paid gear, ultimate
ownership, earnings floor and weapon kill totals against the frag counters.
It rejects incomplete runs. The six exported CSVs use the same map, suite,
price condition, seed, round and bot identifiers where applicable.

- `rounds.csv` has one row per bot per match. Closing values include awards
  and shopping. Earned equals closing balance plus spending minus opening
  balance. Found is pickup face value before bonuses. Score includes penalties,
  while frags count enemy kills. Winner includes ties.
- `purchases.csv` gives game time, price, balance, tier, current round frags
  and whether the purchase happened at a respawn or after awards. The latter
  takes effect next round. Cumulative minutes exclude intermissions.
- `milestones.csv` gives first purchases in each category per bot. Blank times
  mean the milestone was not reached. Second perk means the second distinct
  perk purchased.
- `activations.csv` counts successful ultimate uses. A deployment can succeed
  even if the bot never boards it.
- `weapons.csv` counts credited kills by the game's kill-feed label. Vehicle
  destruction and run-overs use the obituary phrase when no weapon is named.
- `performance.csv` groups each plan across matching series. The score
  difference compares each bot with the mean score of the bank controls in
  that same match. K/D is total frags divided by total deaths. The `all`
  rows include saving time. The `equipped` rows cover fixed perks and
  ultimates present at the start of play, excluding the acquisition round.
  Fast earners can influence this subset. Do not treat consecutive matches
  with the same bots as independent samples.

## Playroom loadout rotation

The separate rotation study uses 12 identical Brutal regular bots. The private
build disables name-based trait variation and weapon ranking swaps, with a
personality check at the start and end of each round. It runs 156 rounds
across 84 fresh servers. A randomized Latin square places each distinct kit
in each slot once per lineup. See `rotate.py` for the plans.

```sh
python3 tools/balance/rotate.py build/rotation/logs --jobs 5
python3 tools/balance/rotation_stats.py build/rotation/logs build/rotation/results
```

- **paid** uses twelve seven-round series. The eight shoppers start empty.
  Only their perk and ultimate preferences differ in the shop. All use the
  same upgrade priorities, one early tier and the standard prices. Four
  controls bank their earnings. The plan stays with the same bot until the
  next fresh server.
- **kits** equips the same eight kits from first spawn. **perks** and
  **ults** equip the ten items in each category singly. **attack** and
  **support** each test three kits as a pair of perks, an ultimate alone
  and a full kit. **combo** covers all eight subsets of Dual Pistols,
  Grenadier and Mounted, plus the Helicopter kit and its components.
  Every equipped lineup runs for twelve independent one-round games.
  Purchases are disabled. All bots start at zero Sprues with no upgrade
  tiers and use the normal spawn and ultimate charge rules.

The rotation analyzer checks all seeds, assignments, carryover, prices, gear
and the slot balance before exporting. The standard analyzer also accepts
single-round grants, but use `rotation_stats.py` to obtain the paired
comparisons, including differences between individual items. Score
differences are calculated within each match. Multiple bank bots are
averaged first. Paid estimates average matches within each series first.

## Paid ultimate price comparison

Run the original paid rotation with Mounted at 200 and Battle Tank at 600,
plus two matched rotations that give each of three perk pairs a Mounted,
Battle Tank and Helicopter shopper. The controls for the original rotation
come from its archived logs. The two additional rotations both play fresh
games, one at standard prices and one with the two trial overrides. Grants
are excluded because the bots make no purchases in those games.

```sh
python3 tools/balance/price_rotation.py build/ultimate-prices/logs output/ffa-rotation/evidence.zip --jobs 6
python3 tools/balance/price_stats.py build/ultimate-prices/logs build/ultimate-prices/results
```

The runner requires a fresh log directory. It writes overrides only to each
temporary test server's ruleset. The analyzer checks purchase prices, gear
and slot balance, then compares matched seven-round series. See
[study notes](../../output/ffa-ultimate-prices/README.md) for the metrics.

## Paid perk and Mounted combinations

The standard catalog now prices Mounted at 200 and Battle Tank at 600.
The historical price comparison above restores the previous 100 and 400
defaults in its temporary baseline build to keep its two conditions distinct.
Use the archived scripts for reanalyzing older studies at their original prices.

The paid pair study rotates every subset of Dual Pistols, Grenadier and
Mounted through all twelve slots. The empty subset buys upgrades only. Two
additional bots bank their earnings. The remaining two use the Sniper and
Economy kits. The private shop leaves intentionally empty slots open and
uses a common upgrade priority for all shoppers. Each server starts with
zero Sprues and plays seven 50-point rounds.

```sh
python3 tools/balance/perk_pair.py build/paid-pair/logs --jobs 6
python3 tools/balance/perk_pair_stats.py build/paid-pair/logs build/paid-pair/results
```

The analyzer checks every transaction against the default prices, then
averages paired differences within each server before comparing rotations.
