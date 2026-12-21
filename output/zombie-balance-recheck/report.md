# Playroom Zombies after the balance changes

**The starting zombie with a charged Monstrosity averaged 4.75 infections, down from 7.38.** All 24 opening zombies still activated Monstrosity. The infected side won all 24 rounds under each setting. The balance changes reduced the opener's share of the action, while Playroom still favored the infected.

| Monstrosity setting | Opener infections per round | First 30 seconds | Boulder kills over 24 rounds | Mean round length |
|---|---:|---:|---:|---:|
| Previous 1.2 s cooldown | 7.38 | 6.33 | 147 | 35.7 s |
| 2.4 s cooldown alone | 5.71 | 5.08 | 92 | 39.5 s |
| 2.4 s cooldown plus new bot aim | 4.75 | 4.21 | 80 | 49.6 s |

The average difference from the original was −2.63 infections per opener, with a paired 95% interval of −3.82 to −1.43. The extra change from the cooldown-only trial was −0.96 with an interval of −2.12 to +0.20. The combined effect is clearer than the incremental contribution of aim alone. Boulder kills include splash damage. They do not measure the percentage of throws that hit.

A separate combat test checked the launch direction as a target grappled across the thrower's view at 600 units per second, 400 units away. With angular bias set to zero, the old aiming rule led by 270 units. Normal now leads by 137.7 and Brutal by 226.8. The test also checks that varying aim bias moves the impact line both ways. Human aim and boulder damage are unchanged.

## Shopping over 12 rounds

Twelve independent matches used 12 identical regular bots each. Each bot began with zero Sprues and started infected once. They retained gear, Sprues and charge during the match. Both versions produced 143 zombie wins in 144 rounds.

| Ultimate | Buyers before | Buyers now | Activations before | Activations now |
|---|---:|---:|---:|---:|
| Rage | 135 | 24 | 102 | 32 |
| Vomit | 2 | 18 | 0 | 7 |
| Invisibility | 0 | 8 | 0 | 1 |
| Wings | 0 | 3 | 0 | 0 |
| Quantum Tunneling | 0 | 5 | 0 | 0 |
| Monstrosity | 0 | 0 | 0 | 0 |

Bots purchased a wider range of ultimates, but live activations fell from 102 to 40 as bots waited for costlier favorites. Wings and Quantum Tunneling were bought too late or went unused. No regular bot bought Monstrosity or Volatile Spores in these short matches. Separate tests verify the Grenadier's Monstrosity and single-spore kit, including the respawn refill. No between-round activation was recorded. A dedicated regression test checks that attempting to activate Vomit during a break leaves the charge intact.

## Methods and data

The recheck used the [previous study](../zombie-balance/report.md) settings, starting slots and random stream offsets. Navigation uses a real-time search budget, so matched starts can diverge. Only the 144 stock rounds and 24 charged trials in the last row of the first table were newly run. Other comparison data came from the earlier study. The shopping CSV's paid columns are empty or zero because this recheck used normal purchasing. The bot-only results do not establish a human player's hit probability.

[Round results](rounds.csv) · [Event log](events.csv) · [Shopping totals](access.csv) · [Bot histories](shopping.csv) · [Server logs and scripts](evidence.zip)

Run from the repository root in a fresh work directory with the three game packs installed.

```sh
python3 tools/balance/zombies.py /tmp/pp-z-replay build recheck
python3 tools/balance/zombie_stats.py /tmp/pp-z-replay /tmp/pp-z-replay/results
```
