# Zombies balance · Playroom, Sandbox 2 and Tile Tide

**Monstrosity is the strongest charged ultimate. Volatile Spores is the clearest mutation outlier.** On Playroom, the starting zombie averaged 1.88 credited infections without gear, 3.25 with Volatile Spores and 7.38 with a full Monstrosity meter. The stronger abilities are difficult to reach from a fresh wallet. The game’s current prices and behavior are unchanged.

The study covers 1,020 Zombies rounds across 26.26 hours of simulated play, including 408 controlled Playroom openings, 432 continuous shopping rounds, 96 additional map checks, 48 tuning trials and one 36-round saving test. The results measure identical Brutal bots. A charged opening shows an ultimate’s potential when ready. The shopping tests show how often that opportunity arises.

[Methods and replication](README.md) · [All item effects](effects.csv) · [Shopping summary](access.csv) · [Tuning results](tuning.csv) · [Logs, data and scripts](evidence.zip)

## What I would change first

1. **Double the boulder cooldown to 2.4 seconds and keep Monstrosity at 500 Sprues.** This keeps the transformation powerful while giving survivors more time between attacks. A price increase would mainly push an already late purchase further out. The slower throw still gave the starter about three times the unequipped infection count.
2. **Try one Volatile Spore per life in playtesting.** In these bot matches it put the starting zombie close to the unequipped control. At 175 Sprues that may leave it too weak, so I would check human accuracy and feel before making it permanent. Keep Tentacles at 250 for now. It had similar results to the two-spore version and only three of twelve savers reached it.
3. **Give regular bots different savings goals and block ultimate use between rounds.** The normal shop produced only Rage activations. Saving for individual items exposed more of the catalog at existing prices. I would make those changes before repricing the remaining gear.
4. **Check Playroom’s crush deaths and Tile Tide’s routes to survivors separately.** Their baseline win rates differ sharply. A global change to zombie health or speed could make one of those maps worse.

## What the two tuning trials changed

Only the test server used these changes. Each original and modified version had 24 matched Playroom starts. The intervals describe changes in the starting zombie’s credited infections per round.

| Change | Original | Modified | Difference [95% interval] | Mean round time |
|---|---:|---:|---:|---:|
| Volatile Spores from two to one per life | 3.25 | 2.13 | −1.13 [−1.83, −0.42] | 74.2 → 84.5 s |
| Boulder cooldown from 1.2 to 2.4 s | 7.38 | 5.71 | −1.67 [−3.07, −0.27] | 35.7 → 39.5 s |

Boulders delivered 147 of 177 infections by the original Monstrosity starters. Slowing the throw reduced boulder finishes from 6.13 to 3.83 per round. Cutting spore inventory reduced spore finishes from 2.17 to 1.00. Zombies still swept all 24 rounds under each modified setting. The data show lower individual output. The changes in round time remain uncertain.

## Playroom with one item equipped

Every line covers 24 rounds against eleven initially uninfected bots. Only the first zombie received gear. Its credited infections and deaths are averages per round. Early infections are the subset scored in the first 30 seconds. The change column compares the mean infection count with the same 24 unequipped openings and gives an unadjusted 95% paired interval. Round length includes survivor timeouts. Wins belong to the whole zombie side.

### Mutations

| Item | Sprues | Infections | Change [95% interval] | Early | Deaths | Seconds | Wins |
|---|---:|---:|---:|---:|---:|---:|---:|
| No gear | 0 | 1.88 | — | 0.58 | 5.58 | 99.4 | 23/24 |
| Lunge | 25 | 2.42 | +0.54 [-0.39, +1.47] | 0.50 | 5.08 | 95.6 | 24/24 |
| Leap | 50 | 1.33 | -0.54 [-1.42, +0.34] | 0.46 | 4.88 | 92.1 | 24/24 |
| Toxic Fumes | 75 | 2.08 | +0.21 [-0.61, +1.02] | 0.67 | 4.33 | 84.7 | 24/24 |
| Feast | 100 | 2.17 | +0.29 [-0.72, +1.31] | 0.29 | 4.71 | 95.4 | 24/24 |
| Bloat | 125 | 2.08 | +0.21 [-0.52, +0.93] | 0.67 | 4.00 | 77.3 | 24/24 |
| Clawed Feet | 150 | 1.04 | -0.83 [-1.78, +0.11] | 0.33 | 4.67 | 93.9 | 23/24 |
| Volatile Spores | 175 | 3.25 | +1.38 [+0.59, +2.16] | 1.08 | 3.46 | 74.2 | 24/24 |
| Carapace | 200 | 1.38 | -0.50 [-1.48, +0.48] | 0.29 | 5.00 | 101.6 | 23/24 |
| Tentacles | 250 | 3.17 | +1.29 [+0.45, +2.13] | 1.17 | 4.50 | 69.8 | 24/24 |
| Unnatural Senses | 300 | 1.83 | -0.04 [-1.09, +1.01] | 0.50 | 5.21 | 97.1 | 23/24 |

### Ultimates with one full charge

| Item | Sprues | Infections | Change [95% interval] | Early | Deaths | Seconds | Wins |
|---|---:|---:|---:|---:|---:|---:|---:|
| No gear | 0 | 1.88 | — | 0.58 | 5.58 | 99.4 | 23/24 |
| Rage | 50 | 2.00 | +0.12 [-0.81, +1.06] | 0.71 | 5.75 | 98.5 | 23/24 |
| Vomit | 100 | 1.67 | -0.21 [-1.09, +0.67] | 0.79 | 4.46 | 94.6 | 23/24 |
| Invisibility | 150 | 2.83 | +0.96 [-0.08, +2.00] | 1.79 | 1.96 | 78.6 | 23/24 |
| Wings | 200 | 1.58 | -0.29 [-1.19, +0.60] | 0.38 | 6.00 | 102.9 | 22/24 |
| Quantum Tunneling | 250 | 1.88 | +0.00 [-0.73, +0.73] | 0.71 | 5.21 | 93.6 | 24/24 |
| Monstrosity | 500 | 7.38 | +5.50 [+4.48, +6.52] | 6.33 | 0.42 | 35.7 | 24/24 |

The first zombie activated each ultimate in all 24 games except Vomit, which it used in 23. In the 16 comparisons of overall infection counts against no gear, Monstrosity and Volatile Spores passed a Holm-adjusted 5% threshold. Tentacles had the fastest average clear among mutations, with weaker statistical evidence for its infection advantage after correction. Invisibility cut the opener’s deaths from 5.58 to 1.96 and more than tripled its early infections. Its overall infection gain was less certain.

**The bots favor some mechanics.** Lunge delivered 35 of its user’s 58 infections through the dash. Leap had no recorded Leap finishing hits across the 24 openings. Its bot attack routine specifically jumps at elevated targets. These data cannot tell us how much damage a skilled player can extract from landing hits. Wings, Clawed Feet and Unnatural Senses also offer mobility or information whose value can change when humans choose where to hide.

**Playroom has a strong environmental effect.** Without gear, 77 of 259 survivor turns came from crushing. This helped zombies win 23 of 24 rounds before any test gear was added. Only direct, game-credited infections count toward the individual columns. Round outcomes still include every turn.

## What carried over to other maps

Each cell gives the starting zombie’s mean credited infections followed by team wins out of 12. Only the selected abilities were tested. Ultimate starts used a full meter.

| Opening loadout | Sandbox 2 | Tile Tide |
|---|---:|---:|
| No gear | 1.67 · 4/12 | 0.67 · 0/12 |
| Volatile Spores | 3.67 · 7/12 | 1.75 · 0/12 |
| Invisibility | 3.50 · 4/12 | 0.42 · 0/12 |
| Monstrosity | 6.83 · 10/12 | 3.25 · 2/12 |

The same ability produced very different team outcomes. Monstrosity increased credited infections on all three maps. Invisibility worked well on Sandbox 2, with little evidence of a benefit on Tile Tide. The three abilities selected for these map checks had looked strong early on Playroom. The additional tests leave other items and stacked loadouts open.

## How long the top ultimate takes to reach

In a single 36-round Playroom stress test, every bot saved its entire wallet for Monstrosity. The first purchase came in round 20 at 35:09 of active play. The first activation came in round 23 at 39:11. All twelve bots eventually bought it, with a median purchase time of 48:55. Six activated it at least once and the group recorded 11 uses. Four of those came from the earliest buyer.

This match lasted 56:16 of active play. It illustrates why the 500-Sprue price can delay the form for most of a session, even when it is the only purchase. Persistent wallets and a full meter can give returning players a different experience.

## From zero Sprues on Playroom

Each history spans 12 continuous rounds. The first two columns of results are from the game's normal shopping behavior. In the saving tests each bot reserved all Sprues for one target. Each mutation had 12 dedicated savers and each ultimate had 24. Purchase and first-use times are medians in minutes and seconds of active play among those who reached that milestone. A dash means no observed event or no activation mechanic.

| Gear | Sprues | Normal buyers / 144 | Normal users | Savers who bought | Median purchase | Savers who used | Median first use |
|---|---:|---:|---:|---:|---:|---:|---:|
| Lunge | 25 | 144 | — | 12/12 | 4:25 | — | — |
| Leap | 50 | 85 | — | 12/12 | 6:38 | — | — |
| Toxic Fumes | 75 | 6 | — | 12/12 | 6:56 | — | — |
| Feast | 100 | 0 | — | 12/12 | 10:13 | — | — |
| Bloat | 125 | 0 | — | 12/12 | 10:37 | — | — |
| Clawed Feet | 150 | 1 | — | 8/12 | 14:21 | — | — |
| Volatile Spores | 175 | 0 | — | 6/12 | 16:10 | — | — |
| Carapace | 200 | 0 | — | 4/12 | 12:31 | — | — |
| Tentacles | 250 | 0 | — | 3/12 | 19:44 | — | — |
| Unnatural Senses | 300 | 0 | — | 0/12 | — | — | — |
| Rage | 50 | 135 | 76 | 24/24 | 5:25 | 23 | 12:33 |
| Vomit | 100 | 2 | 0 | 24/24 | 10:53 | 10 | 16:49 |
| Invisibility | 150 | 0 | 0 | 20/24 | 13:44 | 5 | 15:17 |
| Wings | 200 | 0 | 0 | 9/24 | 16:08 | 1 | 19:14 |
| Quantum Tunneling | 250 | 0 | 0 | 5/24 | 14:56 | 0 | — |
| Monstrosity | 500 | 0 | 0 | 0/24 | — | 0 | — |

In 144 rounds under normal shopping, zombies won 143. All 144 bot histories included Lunge, with a median purchase time of 3:38. Rage was bought by 135 bots at a median of 8:38. Only 76 of those bots used it, accounting for all 102 live zombie activations in that condition.

Buying an ultimate late leaves little time to charge it. The default meter takes 200 seconds of passive charging from empty, with a 10% boost per credited frag. Equipment and charge carry between rounds. Among dedicated savers, five of 24 bought Quantum Tunneling and none used it. The small number of buyers for expensive items makes their purchase medians especially sensitive to the fastest earners.

**One lost activation.** In the dedicated ultimate series with seed 9, bot 7 spent Vomit 3.3 seconds after the survivors won round 10, just before round 11 began. The event remains in the log and [event data](events.csv) as `break_use`. The live-use totals exclude it.
