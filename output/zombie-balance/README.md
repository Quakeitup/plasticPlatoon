# Zombies balance study

[Findings and recommendations](report.md) · [Test logs and scripts](evidence.zip)

## What the tests measure

Twelve bots played dedicated server Zombies. They shared the regular personality and Brutal difficulty. The test build turned off the small variations between bots. It also disabled network sockets and real-time pacing, supplied the bot roster, added logging and chose the initial infected slot. Game time ran in 25 ms physics steps with the 10 Hz rules clock and a 1 ms navigation budget. Combat, weapons, goals, spawn placement and the 180-second round timer used the game rules. Each new server started with a fresh navigation cache and 12 verified zero balances.

**Isolated tests.** One designated zombie starts against eleven humans. Only that zombie has the tested item, which it keeps across lives. Other infected players have standard claws and climbing ability. Human shopping is off. Each Playroom condition has 24 fresh games. Each seat goes first twice, with the same starting slot and random stream offset in the corresponding control. Navigation is time-budgeted, so the resulting games can diverge even before a kit has an effect. The test gives an ultimate a full meter once at the start of the round. The bot decides when to use it. Death does not refill the meter. An unused ability still counts in the averages.

**Additional maps.** After seeing the early Playroom results, we took Volatile Spores, Invisibility and Monstrosity to Sandbox 2 and Tile Tide. Each item and the control has one start per slot on each map. Treat these as checks on the selected items. No other abilities were tested on these maps.

**Continuous tests.** Each of the three Playroom shopping conditions has 12 independent matches of 12 rounds. The first zombie advances five seats each round so every bot opens once. Earnings, equipment, charge and learned navigation persist within a match. The stock condition uses the regular bot shop for both roles and a shared wallet. In the saving conditions, bots spend only on a single assigned zombie item, at infected spawn using the normal purchase check and price. One lineup covers all ten mutations and two savers who buy nothing. The other has two bots per ultimate. Each item rotates through the opening order. No starter gear or extra charge was given here. An elimination can end a round before the last infected bot respawns.

**Long match.** One additional 36-round Playroom match had every bot save solely for Monstrosity at 500 Sprues, with standard charge. Each bot opened three rounds. This checks late access under dedicated saving. These 12 histories share one match and are excluded from the shorter shopping summaries.

**Tuning tests.** A second private build supplied one spore per infected life or a 2.4-second boulder cooldown. The two items were tested separately using the same 24 Playroom openings as the originals. All other abilities were absent. No tuning was applied to the game files.

## Reading the results

- [Round results](rounds.csv) list the outcome, elapsed game seconds and credited infections for the initial zombie. The 30-second measure starts at the round opening. An attacker of zero marks a turn with no credited zombie, including crushing and drowning. All turns still count for the team objective. A first infection time is blank if the opener never scored.
- [Item effects](effects.csv) compare each item with the control on that map. Kills are credited infections by the opener. Early kills cover the first 30 seconds. Deaths are the opener's own deaths per round, including hazards. The measured round duration includes timeouts at 180 seconds. Lower is faster. The intervals are unadjusted paired 95% t intervals across starting conditions. The primary comparison uses a two-sided paired sign-flip test on credited infections, with Holm correction across the items on each map. The other measures are exploratory.
- [Purchases and activation summary](access.csv) shows buyers and distinct users per target, with medians among bots reaching each milestone. Stock counts are out of the same 144 bot histories for each item. Assigned counts are out of 12 histories per mutation and 24 per ultimate. A purchase can occur without a later spawn or activation. Blank times indicate no observations. Costs are in Sprues.
- [Bot histories](shopping.csv) record the first purchase and first use for each bot and target. Times in seconds exclude breaks. Purchases between rounds count at the end of the preceding round. Unpurchased items are included. The clock stops after round 12 in the shopping comparisons and round 36 in the long match, so later purchases and activations are unknown.
- [Event data](events.csv) includes spawns, deaths, purchases, uses and turns. Charge is in units out of 1,200. The single activation between rounds is marked `break_use` and excluded from live-use counts. The kill feed identifies the finishing attack, which does not measure all damage or assists. Match by arena, mode, kit, seed, round and slot.
- [Tuning comparisons](tuning.csv) give changes relative to the original ability. Direct kills count spore or boulder finishes. Each interval uses the same 24 paired starts.
- The scripts check roster and style in the test server, then verify zero starts, turn counts against the infection feed, winners, opener rotation, item prices, controlled loadouts and activations against the event stream. The archive includes the original server logs.

## Repeating the tests

From the Plastic Platoon repository root on Linux, use the regular game build dependencies, Python 3.10 or newer and the three current content packs in `release/baseq2`. Place the two scripts in `tools/balance`. Choose an unused work directory. The runner makes private server builds there.

```sh
python3 tools/balance/zombies.py /tmp/pp-replay build single series maps long tune-build tune
python3 tools/balance/zombie_stats.py /tmp/pp-replay /tmp/pp-replay/results
```

A single pilot can be run with `build pilot`. The full run can resume completed log files by omitting the build arguments. Set `WORKERS` to change concurrency. The study uses the local source tree based on revision `13eec11` with existing working-tree changes. The harness verifies the source anchors before instrumentation. The maps and server source remain in the game repository.
