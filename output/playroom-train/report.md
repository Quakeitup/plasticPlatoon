# Playroom train avoidance

**The revised bots suffered 82% fewer train conversions.** The train started the outbreak in 38 of 144 rounds, down from 111. The locomotive, freight cars, track, collision damage, rewards and starting loadouts stayed the same.

## Results

Each build played 144 rounds. A train conversion is a living survivor killed by a railcar. The “Train first” column counts rounds where a railcar killed the first survivor. Credited infections require a zombie attacker. The time column gives median round length.

| Bot behavior | Train conversions | Train first | Train conversions per 100 survivor-minutes | Credited infections | Infected wins | Time |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Original | 505 | 111 | 31.1 | 1067 | 143 | 88.35 s |
| Watch the locomotive nose | 255 | 78 | 9.0 | 1054 | 101 | 140.5 s |
| Watch every car | 93 | 39 | 2.8 | 843 | 70 | 180.0 s |
| Watch every car and wait for the rear to clear | 91 | 38 | 2.6 | 817 | 61 | 180.0 s |

Bots spent 3,539 minutes as survivors in the final series, compared with 1,626 originally. For each survivor, exposure runs from round start until conversion or timeout. Accounting for this extra time, the rate of train conversions fell by 92%. Deaths of already infected bots are outside this measure.

Survivors won once in the original series and 83 times in the final series. In 11 final rounds, all 11 survivors made it to timeout. In rounds with a conversion, the first one happened at a median of 31.9 seconds, compared with 9.8 seconds originally.

## Behavior and tests

Bots check the predicted position and orientation of each car along the actual loop. A bot approaching a blocked crossing can brake and wait for the rear. A bot already on the track can run sideways, checking clearance and footing on both sides. Bots reconsider their destination after an interruption. Riders, pilots, mounted gunners and active grapples keep their normal controls.

The early engine-only test still showed deaths from being pinned by the freight cars. The first full-train version sometimes tried to cross too soon. The final wait uses the distance to the back of the train and its speed. The choice to use the longer wait came from a controlled crossing test. Differences between prototype win rates alone are noisy.

At 10, 20 and 40 Hz, automated tests exercise a bot in the train's path, a fence blocking one escape, a moving bot braking then crossing toward a pickup, and a rider on the locomotive. A full lap checks predicted positions and headings through the bends and the loop seam.

## Method

Each series contains 12 independent matches of 12 rounds with one opening zombie and 11 survivors on Playroom. Identical regular bots played on Brutal with individual variation off. Each bot started with zero Sprues and opened once per match. The round limit was 180 seconds with no score limit. The control uses the [previous full economy run](../zombie-economy/report.md). Three new builds used the same random stream offsets, opening order, shop and match rules. The AI's navigation time budget allows trajectories to diverge. These results describe bot play on this map.

For the final change compared with the original, the paired 95% interval for change in train conversions per round was -3.21 to -2.54. The interval for the infected win rate change was -66.5 to -47.4 percentage points. The intervals use 12 paired match differences, accounting for the shared wallets across rounds in each match. They are exploratory. Server events identify the railcar, the crush obituary and absence of a credited attacker.

[Build totals](summary.csv) · [Round data](rounds.csv) · [Paired differences](paired.csv) · [Logs and analysis scripts](evidence.zip)
