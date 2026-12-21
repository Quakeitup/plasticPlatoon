# Paid Playroom loadout comparison

[Results](report.md) · [Per-plan summary](summary.csv) · [Paired score differences](contrasts.csv) · [Logs and scripts](evidence.zip)

The dedicated test server ran the standard rules with the new 200-Sprue Mounted price. Battle Tank is now 600 and Helicopter remains 1,000. None of these trials used price overrides or granted gear. The experiment targets the two highest-priced perks and their interaction with Mounted. Battle Tank was covered in the [previous price study](../ffa-ultimate-prices/report.md).

## Design

Twelve seven-round series played on Playroom FFA at 40 Hz with a 1 ms navigation budget and a 50-point limit. Every bot used the same regular personality and explicit Brutal skill. A private test build removed name-dependent trait variation. A randomized Latin square covered every slot once for each distinct purchase plan. Every series began with a fresh server and zero Sprues, gear and upgrades. The bots retained their purchases and learning between rounds.

Eight slots covered all combinations of Dual Pistols, Grenadier and Mounted, including one bot buying only upgrades. The other four slots used the Sniper and Economy kits from the previous study and two controls that banked their earnings. The lineup differs from the earlier experiments. The comparisons here are between bots in the same rounds.

The test shop left unassigned slots empty and used a common upgrade priority order. Bots bought one early upgrade tier while saving for their gear. After completing a kit, they continued to buy upgrades. The upgrades-only bot invested immediately. All purchase prices, respawn and award opportunities, tier limits and combat effects used game rules. This measures the combined effect of equipment and its cost in an ongoing match, including upgrade delays.

## Reading the data

- [Summary](summary.csv) reports average net points per bot per round, the difference from the mean score of the two bank controls, K/D across all kills and deaths, wins including ties and successful ultimate activations. A deployment counts even if the bot did not board it. Controls are pooled. The three shorter phases cover rounds 1–2, 3–5 and 6–7. Kit time, completion and final tiers describe the full series. Kit time uses cumulative minutes excluding intermissions and is the median last gear purchase among completed kits.
- [Paired comparisons](contrasts.csv) subtract the second plan's mean score from the first within each series. A positive value favors the first. Each 95% interval uses the 12 paired series differences and a t multiplier of 2.201. For the mean contribution of each item, we compare all four ways of adding that item to the other two inside a series before averaging across series. These exploratory intervals have no multiple-comparison adjustment. Small differences can be uncertain and regular bots on one map do not represent every play style.
- [Rounds](rounds.csv), [purchases](purchases.csv), [activations](activations.csv) and [weapon kills](weapons.csv) can be matched by seed, round and bot. Each series has a unique seed. The analyzer validates the roster, starting balance, purchases, gear carryover, stats, frag limit and kill feed.

From the archive root, regenerate the CSVs from the 12 recorded server logs with Python 3.10 or later.

```sh
python3 tools/balance/perk_pair_stats.py logs regenerated
```

For a new simulation use the [benchmark prerequisites](../../tools/balance/README.md) and run the following from the project root. Time-budgeted navigation can produce different results across reruns.

```sh
python3 tools/balance/perk_pair.py build/paid-pair/logs --jobs 6
python3 tools/balance/perk_pair_stats.py build/paid-pair/logs build/paid-pair/results
```
