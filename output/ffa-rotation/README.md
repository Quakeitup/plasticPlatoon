# Playroom rotation study

[Findings](report.md) · [Logs, data and scripts](evidence.zip)

## Design

All 12 bots used the regular combat personality and explicit Brutal difficulty. The private test server suppressed the normal name-dependent adjustments to traits and weapon rankings. Each bot could still react to events, learn and make decisions during play. The server checked the personality and zero variation at both ends of every round. This study left the live game unchanged.

All matches used Playroom FFA with the current prices, 2 grenades from Grenadier, a score limit of 50, 40 Hz and a 1 ms navigation budget. Score counts penalties, so the winner can have more than 50 enemy kills. All games started their series with zero Sprues and zero upgrade tiers. Every lineup used 12 fresh servers. A shuffled Latin square balanced each loadout across the 12 slots, including bot names and connection order. Slots change between servers. Bots keep a consistent role during a series.

### Measuring gear separately

Each of six lineups played 12 single rounds. Equipment was granted at first spawn without changing ultimate charge or other loadout effects. Bots collected rewards but could buy nothing. The four types of comparison answer different questions.

- **kits** compares all eight complete builds in the same lobby against four unequipped controls.
- **perks** and **ults** each compare all ten items in one category, one per bot, with two controls.
- **attack** and **support** each compare three sets of gear. Each has the pair of perks, the ultimate alone, the complete kit and an unequipped bot. Attack covers Hunter, Sniper and Grenadier. Support covers Rusher, Cautious and Recruit.
- **combo** includes all eight combinations of Dual Pistols, Grenadier and Mounted, including the empty set. The other four bots use the two economy perks, Helicopter, both together, or no gear. The two unequipped controls are averaged.

### Measuring the cost of getting there

The **paid** lineup uses the same kits and four bank controls as the complete-kit test, with 12 continuous seven-round series. Everyone starts empty. A local copy of the regular personality in the shop receives the specified perk and ultimate targets. All shoppers share the same upgrade order (Body, Vest, Bandolier, Field Training, Lucky Soldier) to avoid personality-specific priorities. The current shopping logic allows one early tier, saves for the kit and then continues upgrading. Income, award bonuses, respawn purchases, upgrades, spawn charge and the one-tier-per-track limit are live game mechanics.

For paid series, the score gap vs controls includes the effects of upgrades and earnings. Comparisons **between** shoppers include differences in saving time and subsequent upgrade timing. Both are useful for checking the economy. Use the single-round grants to isolate combat equipment. The two lobbies run separately, so subtracting their results is not a controlled estimate of price alone.

## Reading the numbers

The primary measure is the difference in net score within the same match. The baseline is the mean score of all unequipped bots in that match. All head-to-head comparisons likewise use both scores from the same match. K/D is total enemy kills divided by total deaths. Ultimate uses count successful activations. A deployment does not guarantee a bot boarded the vehicle.

Every estimate uses 12 rotation results. For the paid study, the seven differences from each server are averaged first. The approximate 95% interval is the mean plus or minus 2.201 times the standard error across those 12 results. This describes variability across runs, with no adjustment for the many comparisons. A range spanning zero leaves the direction unresolved. Scores are correlated within a match and end at a score limit. How much an item helps can depend on the other kits in the lobby. Small rank differences and results for one map or one bot personality may not generalize to human play.

The names Hunter, Sniper, Grenadier, Rusher, Recruit and Cautious identify only their usual gear. Combined means Dual Pistols + Grenadier + Mounted. Economy means Sprue Spree + Item Magnet + Helicopter. None of the bots used a specialist's combat traits.

## Evidence

- [summary.csv](summary.csv) includes costs, wins, scores, differences, K/D, income, uses and tiers. Paid rows include all seven rounds and three shorter periods. A bank row pools all controls for that lineup. The ahead and tied columns count rotations, including comparisons of paid series means.
- [components.csv](components.csv) compares perks and ultimates with and without their usual counterpart. The last three rows average the four matched ways to add an item to the other two in the Combined kit. Each set of four comparisons is averaged inside its round.
- [contrasts.csv](contrasts.csv) contains all head-to-head differences, calculated as first minus second.
- [progression.csv](progression.csv) lists purchases in the paid series. Times are medians among buyers in gameplay minutes, measured from the first round. Completed kits include purchases after awards. The opening round seven column counts kits equipped before the final round.
- [rounds.csv](rounds.csv), [purchases.csv](purchases.csv), [activations.csv](activations.csv) and [weapons.csv](weapons.csv) give individual results. Match by suite, seed, round and bot. The archive includes the server logs and the offline benchmark source.

## Reproduction

After extracting the archive, run the first command from its root to regenerate the CSVs from the logs with Python 3.10 or later. The second command plays the full experiment on a new set of private servers from the project root, with the prerequisites in [the runner guide](../../tools/balance/README.md). The final command analyzes that new run. Time-budgeted bot navigation and game events can differ on reruns.

```sh
python3 tools/balance/rotation_stats.py logs regenerated
python3 tools/balance/rotate.py build/rotation/logs --jobs 5
python3 tools/balance/rotation_stats.py build/rotation/logs build/rotation/results
```
