# Repeating the Playroom comparison

Read the [findings](report.md) or inspect the [paired progress](progression.csv), [shopping times](unlock_times.csv), [strategies](strategies.csv), [matched equipment](matched_equipment.csv) and [winning bots](winners.csv).

## Run the same schedule

Use the [balance runner prerequisites](../../tools/balance/README.md). Run from the repository root and choose a fresh directory. For a new run, copy this folder to a sibling folder first if you want to preserve the existing comparison CSVs. The analyzer and comparison script write their output into the indicated paths. Report prose is a snapshot of this run.

```sh
study=output/ffa-playroom-retest
logs=build/playroom-new-logs
python3 "$study/replay.py" "$logs"
python3 tools/balance/analyze.py "$logs" "$study/data"
python3 "$study/compare.py" "$logs"
```

The runner builds a private headless server from the current working tree. It runs five independent servers at a time. The two-bots-per-plan test uses 8 ms of navigation search per step, the other tests use 1 ms. All use 40 Hz. Wall-clock navigation limits mean rerunning the same random offsets and slot assignments can lead to different routes and scores.

The comparison reads the original logs in [the first study archive](../ffa-balance/evidence.zip) and the revised logs in the specified directory. To reanalyze the existing retest, extract [evidence.zip](evidence.zip) and pass its logs subdirectory to the last two commands. The price label `standard` always means the defaults in the build that generated the log. The script checks actual transaction costs against both catalogs. It compares all nine Playroom series with the original settings, checks roster assignment, and uses the same reconciliation code to read both samples.

## Reading the files

- [progression.csv](progression.csv) gives one row per round of the 26-round regular shopping series. Counts are out of 12 after awards, including bots that just purchased. Mean tiers sums across all five tracks per bot before averaging. Spending is for the full lobby in that round.
- [unlock_times.csv](unlock_times.csv) gives first purchases in the regular series. Times are cumulative game minutes, excluding menus. Buyers count once per milestone. Time and round medians include buyers only, and blank values mark unreached milestones.
- [strategies.csv](strategies.csv) compares the other eight series. Score, lead, earnings and K/D include saving time. Wins count distinct rounds won by the plan, including ties. Activations are totals. Full-kit timing and equipped rows apply only to fixed equipment plans. Each sample uses its own eligible rounds for these columns.
- [matched_equipment.csv](matched_equipment.csv) keeps the same plan, assignment, bot and round number in both samples, provided both began the round with every listed item. This separate comparison excludes partial rounds and gives each side the same exposure count. It cannot control for opponents' different equipment.
- [pair_window.csv](pair_window.csv) compares regular bots starting a round with Dual Pistols and Grenadier to their peers in the same round. It excludes rounds with everyone or nobody using that pair. The groups are self-selected by progress.
- [winners.csv](winners.csv) identifies the starting equipment of winning bots in fixed-plan lobbies. For perk and ultimate plans, a purchase at awards counts toward the next round. Blank kit status marks plans without a fixed set of perks and ultimates.
- The [data folder](data/) contains the new purchase ledger, milestones, end-of-round snapshots, weapon frags, ultimate uses and performance summaries. The archived logs also contain the unaggregated event feed.

The original three-price override trials are excluded. They would replace two of the prices being measured. No original results or game settings are changed by this comparison.
