# Playroom Zombies economy

**Keep the higher prices with the new infection rewards for now.** Higher prices alone reduced ultimate ownership from 53 to 41 of 144 bot runs. The full update brought it back to 58. Ultimate use stayed close to the original, with 38 activations compared with 40. The biggest remaining issue on Playroom is how often the train starts the outbreak.

## What the bots bought

Each row covers 12 independent matches of 12 rounds each. A buyer counts once per bot per match. Sprues include earnings on both sides before spending. Purchases include zombie mutations and ultimates. A user activated an ultimate at least once.

| Setup | Sprues per bot | Buyers | Purchases | Ult buyers | Ult users | Activations | Infected wins |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Original prices, 5 per infection | 181.5 | 81 | 127 | 53 | 28 | 40 | 142/144 |
| New prices, 5 per infection | 197.5 | 73 | 108 | 41 | 21 | 25 | 140/144 |
| New prices, 10 per infection | 219.3 | 80 | 113 | 46 | 26 | 37 | 140/144 |
| Plus 10 for the opening zombie scoring the first credited infection | 247.1 | 84 | 132 | 57 | 27 | 39 | 137/144 |
| Full update including Z-Gear | 233.4 | 86 | 130 | 58 | 29 | 38 | 143/144 |

In the original and full-update runs, buyers made their first purchase in round 4 at the median. Median active time to purchase went from **5.9 to 6.1 minutes**. Among ultimate buyers, the median time to unlock one rose from **10.6 to 12.6 minutes**. Those times exclude nonbuyers. In the full update, 58 bots made no zombie purchase and 86 never bought an ultimate.

The full update yielded about 52 more Sprues per bot per match than the original, with a paired 95% interval of +34 to +70. The change in ultimate buyers averaged +0.42 per match with an interval of −0.65 to +1.48. The infected win rate changed by +0.69 percentage points with an interval of −2.03 to +3.42. The higher earnings are clearer than any change in ultimate access or wins.

## Where the experiment falls short

**Expensive abilities saw little play.** Rage accounted for 31 of 38 activations under the full rules. Vomit accounted for six and Quantum Tunneling for one. No bot bought Wings or Monstrosity in those 12-round matches. The results measure access under the bots' saving strategy. They cannot establish how strong those abilities are once equipped. Leap was the only default mutation at or below the bots' 50-Sprue allowance while saving, and accounted for 48 of 72 mutation purchases.

**Z-Gear arrived late.** Bots buy upgrades after completing their preferred kit. Only one bot completed its kit in the full 12-round comparison, and none bought an upgrade. The difference between the last two rows cannot be attributed to upgrade effects. A separate 24-round match saw three bots complete their kits and buy seven tiers. The first purchase was Putrefaction in round 13. That bot bought the first tier of every track by round 17. Two other bots bought a tier in round 22. A useful next test would rotate granted tiers among otherwise identical kits to measure combat effects independently of cost.

## The train

The railcar caused **550 of 720 first conversions (76.4%)**, **2,580 of 7,849 total conversions (32.9%)** and **2,580 of 2,601 uncredited conversions (99.2%)**. In the full update it caused 111 of 144 first conversions. The opening zombie secured the first credited infection in 67 of 144 rounds. Hazard conversions leave the bonus available until an infected player gets a kill.

Every train conversion matched a `func_railcar` attacker, a crush obituary and no credited killer. The physics code handles front impacts and trapped actors separately. The logs identify the railcar, but cannot distinguish those collision paths. Bot movement has no dedicated railcar avoidance check. I would test a brief stop or detour when a moving train is about to cross a bot's route. Compare first conversions, survivors at timeout and traversal time before changing train damage or the map.

## Method and data

Each match started with 12 zero-balance regular bots on Brutal with personality variation disabled. One opening zombie faced eleven survivors. Every seat opened once per 12 rounds, with the same seat schedule and random stream offsets across setups. Slots retained their usual shopping preferences. Bots kept Sprues, charge and gear across rounds. Human shopping remained enabled. Rounds ran for up to 180 seconds with the score limit disabled. The five comparisons cover 18.3 hours of active play. The 24-round extension is separate.

The first four setups used the game build before Z-Gear was added. The replay script disables those tracks for the same comparisons on the updated build. Navigation uses a 1 ms time budget, so paired games can diverge even with matching random offsets. Time to purchase excludes round breaks. A purchase during a break counts at the end of the previous round. Paired intervals use the 12 match differences and a Student t multiplier. They are exploratory and do not adjust for multiple comparisons.

- [Summary](summary.csv), [paired differences](paired.csv) and [item breakdown](items.csv)
- [Rounds](rounds.csv), [bot totals](players.csv) and [individual purchases](purchases.csv)
- [Extended run](extended.csv) and [extended bot totals](extended_players.csv)
- [Raw server logs and analysis scripts](evidence.zip) and [current catalog](../../doc/zombies.md)

To repeat from the repository root with the release map packs available, choose an unused directory.

```sh
python3 -B tools/balance/zombies.py /tmp/pp-zombie-repeat build economy final extended
python3 -B tools/balance/zombie_economy.py /tmp/pp-zombie-repeat
```
