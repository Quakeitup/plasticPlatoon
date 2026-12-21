# Playroom FFA • Before and after the perk changes

**Keep the early upgrade priority. The new prices bought time for other builds, but Dual Pistols and Grenadier still make a strong pair.** The best evidence comes from two different tests. In regular play, bots equipped with both perks finished ahead of their peers in every round that started with a mix of buyers and nonbuyers. In the assigned builds test, the pair plus Mounted went from ten wins in ten rounds to six, leaving room for a cheap opener and a late Helicopter build.

I ran **107 new 50-point rounds** with 12 regular Brutal bots starting each series with zero Sprues. The comparison covers the same 107 Playroom rounds under the original defaults. The retest logged 46,389 frags, 747 purchases and 3,681 ultimate activations across 18.67 hours of game time. Both samples used nine independent series. The [methods and files](README.md) include the original and revised price checks.

## Regular shopping over 26 continuous rounds

All 12 bought their first upgrade on a respawn in round one, after spending just 75 Sprues on Item Magnet and Resupply. Originally they spent 5,400–5,700 Sprues each before the first tier, which came in rounds 16–22. Eleven of the twelve still filled both perk slots by the end of round one. The last bot did so in round two.

Times below are **minutes and seconds of game time**, excluding intermissions. Each entry gives the median time, median round and number of buyers out of 12. The medians include only bots that reached the milestone. A half-round is the midpoint between the two central observations.

| Regular buyers | Original time / round / buyers | Revised time / round / buyers |
|---|---:|---:|
| First ultimate | 1:04 / 1 / 12 | 1:01 / 1 / 12 |
| First perk | 2:37 / 1 / 12 | 2:41 / 1 / 12 |
| First upgrade | 187:22 / 18.5 / 12 | 4:58 / 1 / 12 |
| Second perk | 7:52 / 1 / 12 | 10:00 / 1 / 12 |
| First Tier II | 196:32 / 20 / 12 | 67:13 / 6 / 12 |
| First Tier III | 212:46 / 21.5 / 12 | 132:40 / 11 / 12 |
| First Tier IV | 235:30 / 23.5 / 8 | 188:10 / 16 / 12 |
| First Tier V | 241:35 / 24 / 3 | 269:50 / 24 / 12 |
| Mounted | 9:59 / 1 / 11 | 11:46 / 1 / 11 |
| Grappling Hook | 94:25 / 9.5 / 12 | 63:16 / 5 / 12 |
| Crackshot | 125:22 / 12 / 12 | 88:44 / 7 / 12 |
| Grenadier | 31:45 / 3 / 12 | 124:56 / 10 / 12 |
| Dual Pistols | 25:52 / 3 / 12 | 216:43 / 18.5 / 12 |
| Battle Tank | 84:11 / 9 / 12 | 102:37 / 8 / 12 |
| Helicopter | 185:48 / 18.5 / 12 | 255:25 / 22 / 2 |

**Late progression shifted toward upgrades.** By round 26, every bot had at least one Tier V and three had all 25 tiers. In the original run only three bots reached any Tier V. The Tier V time above compares those three unusually fast buyers to all twelve new ones. The 26 rounds also took longer, rising from 264 to 300 game minutes.

Average spending per bot on upgrades grew from **3,750 to 7,083 Sprues**. Ultimate spending fell from 3,417 to 2,633, while perk spending barely changed at 2,219 versus 2,225. Average income rose from 372 to 494 Sprues per round. Earlier Lucky Soldier purchases and longer rounds can both raise income. This comparison does not isolate their individual effects.

### What the bots actually equipped

These counts are end-of-round snapshots after awards. The weapon pair is Dual Pistols and Grenadier. Distinct kits count different equipped perk and ultimate combinations. Arrows run from original to revised throughout.

| Round | Mean tiers | Bots with both weapon perks | Helicopters | Distinct kits |
|---|---:|---:|---:|---:|
| 1 | 0 → 1 | 0 → 0 | 0 → 0 | 4 → 4 |
| 5 | 0 → 5 | 0 → 0 | 0 → 0 | 3 → 3 |
| 10 | 0 → 10 | 0 → 1 | 0 → 0 | 4 → 4 |
| 15 | 0 → 15 | 0 → 5 | 0 → 0 | 2 → 3 |
| 20 | 7.67 → 19.58 | 0 → 6 | 11 → 1 | 2 → 4 |
| 26 | 18 → 22.58 | 0 → 12 | 12 → 2 | 1 → 2 |

In the original run the pair peaked at eight bots after round three and disappeared by round five. Every bot eventually equipped Grappling Hook, Crackshot and Helicopter. In the new run the first bot finished the pair at the end of round ten. **All 12 had it by the end of round 23.** Ten finished the series with Air Support and two with Helicopter. Regular bots rank gear by catalog price, so this convergence reflects the shopping rule.

**The pair also appeared to help.** In rounds 11–23 some bots started with both perks and others did not. The first group outscored the second in all 13 rounds, averaging an 11.2-point lead when giving each round equal weight. It held 61 of 156 starting slots (39%) and won nine rounds (69%). In rounds 11–17, when all bots started each round with equal tier counts, that lead averaged 10.2 points. Faster earners can buy earlier, different tracks and ultimates matter, and some opponents bought the pair during a round. These are associations. See [the score breakdown](pair_window.csv).

## Balance recommendation

1. **Keep the new upgrade behavior, prices and two-grenade grant for now.** The opening is more varied and a full match typically covers a first tier and two perks.
2. **Test bot choices separately from prices.** Give some bots a chance to keep a favorite perk and save directly for a target ultimate. The regular bot's median Dual Pistols purchase was 216:43, compared with 18:31 for bots saving exclusively for it. The item costs 500 in both cases.
3. **Watch the pair in human play before another price increase.** If it still dominates, test its combat strength when equipped together. The one-time purchase price has little effect after both unlocks. Item Magnet at 50 is the next budget perk worth watching.

## Which builds won at the normal navigation budget?

In this ten-round test, two bots independently bought each build. The Dual Pistols, Grenadier and Mounted bots completed their kits at **9:36 and 13:46 originally**, then **29:12 and 29:32 in the retest**. The price rose from 425 to 1,000. The results show where the extra saving time mattered.

| Rounds | Original winners | Revised winners |
|---|---|---|
| 1–2 | Dual Pistols build twice | Item Magnet, Salvage and Shockwave twice |
| 3–7 | Dual Pistols build five times | Dual Pistols build five times |
| 8–10 | Dual Pistols build three times | Helicopter build twice, Dual Pistols build once |

The original Dual Pistols build swept all ten rounds. This time it won six and still averaged 45.1 points. Both bots finished buying during round three, then won five of the seven remaining rounds. Their rivals had more ways to win at the beginning and end.

| Plan | Score | Lead | K/D | Wins | Activations |
|---|---:|---:|---:|---:|---:|
| Dual Pistols + Grenadier + Mounted | 44.5 → 45.1 | +20.8 → +18.9 | 1.36 → 1.23 | 10 → 6 | 96 → 84 |
| Item Magnet + Salvage + Shockwave | 30.9 → 35.1 | +7.1 → +8.9 | 0.92 → 0.97 | 0 → 2 | 66 → 76 |
| Crackshot + Grappling Hook + Helicopter | 24.1 → 34.0 | +0.3 → +7.8 | 0.71 → 0.92 | 0 → 2 | 5 → 28 |
| Reinforced Body + Reinforced Vest | 29.9 → 32.9 | +6.2 → +6.7 | 1.05 → 1.04 | 0 → 0 | 0 → 0 |
| Lucky Soldier + Reinforced Body + Reinforced Vest | 26.8 → 27.2 | +3.0 → +1.0 | 0.92 → 0.81 | 0 → 0 | 0 → 0 |
| No purchases | 23.8 → 26.2 | — | 0.68 → 0.65 | 0 → 0 | 0 → 0 |

**Crackshot, Grappling Hook and Helicopter** fell from 1,900 to 1,550 Sprues. Its bots reached Helicopter in rounds five and seven, compared with round ten for both in the original run. Once both plans were fully equipped, their last three rounds averaged 43.7 for the Helicopter plan versus 45.2 for the Dual Pistols plan. That small sample suggests a competitive alternative late in the series. It gives little evidence about Crackshot on its own.

**Item Magnet, Salvage and Shockwave** costs just 225. Its two early wins make it a reasonable opening choice. The bots in this test stayed with their assigned plans. A switch from this opener to the weapon perks is still untested.

## What changed when bots saved for one perk?

Each bot bought only its assigned perk, then kept it. The two control bots banked everything. The table compares **original → revised**. Purchase time is the median of two buyers, one per assignment. Lead is average net score minus the two controls' average in the same match. The matched column uses only rounds in which the same slot started with that perk in both versions. The number in parentheses counts those matched rounds.

| Perk | Price | Median purchase | Lead | Matched lead (n) | Wins |
|---|---:|---:|---:|---:|---:|
| Dual Pistols | 150 → 500 | 6:29 → 18:31 | +14.9 → +12.4 | +15.5 → +14.7 (14) | 7 → 7 |
| Grenadier | 175 → 400 | 6:25 → 14:38 | +16.4 → +11.3 | +17.2 → +15.5 (14) | 8 → 5 |
| Item Magnet | 50 → 50 | 1:44 → 2:06 | +6.1 → +6.3 | +4.5 → +7.0 (16) | 1 → 2 |
| Strapped | 250 → 175 | 9:08 → 7:00 | +0.3 → +1.7 | +0.1 → +2.5 (16) | 0 → 0 |
| Salvage | 125 → 125 | 7:02 → 4:09 | +2.6 → +1.3 | +3.0 → +1.0 (16) | 0 → 2 |
| Sprue Spree | 300 → 200 | 12:31 → 8:11 | +1.2 → +0.8 | +1.0 → +1.6 (14) | 0 → 0 |
| Crackshot | 500 → 300 | 15:36 → 12:44 | +4.8 → -0.4 | +3.5 → 0.0 (14) | 0 → 0 |
| Sticky Boots | 200 → 150 | 6:00 → 8:34 | +2.2 → -1.6 | +1.1 → -0.7 (16) | 0 → 1 |
| Grappling Hook | 400 → 250 | 14:28 → 11:45 | -2.0 → -3.8 | -3.8 → -1.8 (14) | 0 → 0 |
| Parachute | 75 → 75 | 3:54 → 3:38 | -0.4 → -3.8 | -0.8 → -2.9 (16) | 1 → 0 |

The **Dual Pistols and Grenadier plans won 12 of 18**, down from 15. In the retest, ten of the twelve wins started with the perk, one bot bought Dual Pistols mid-round, and one won before buying it at awards. Both assignments still showed a clear lead over controls, including the time spent saving. Dual Pistols led by 10.4 and 14.4 points, Grenadier by 12.1 and 10.6.

- **Grenadier** accounted for 289 hand-grenade frags, down from 334. The earlier [two-grenade experiment](../ffa-shopping/README.md) at the old prices recorded 291. Those totals include map pickups. The matched score lead stayed high at +15.5. The new cost and reduced supply make it less dominant across the full series, with a smaller difference once equipped.
- **Dual Pistols** arrived at 12:11 and 24:50. The 500-Sprue price creates a meaningful wait for a slower earner. It still gave the largest full-series lead. The price only matters until the permanent unlock.
- **Item Magnet** is the strongest budget candidate. At 50 Sprues its buyers averaged +6.3 points and earned 383 Sprues per round, almost exactly the same income as Dual Pistols buyers. It deserves attention if the opening choice feels automatic.
- **Crackshot** was close to even with controls. Its two leads were +2.7 and −3.4, and it won once in the separate mixed lobby. There is little evidence here of excessive power at 300. Bots' use of movement and aiming perks may differ from human play.

## Nine rounds with one bot per strategy

The same bot assigned to Dual Pistols, Grenadier and Mounted paid **425 → 1,000 Sprues**. The full kit arrived at **11:59 in round two → 26:45 in round three**. This bot won seven rounds originally and six this time. In the retest it won round two with just Dual Pistols, completed its kit during round three, then won four of the six rounds it started fully equipped. Combined with the bot saving for the pair, these strategies took eight of nine rounds originally and seven of nine now.

| Plan | Score | Lead | K/D | Wins | Activations |
|---|---:|---:|---:|---:|---:|
| Dual Pistols + Grenadier + Mounted | 49.7 → 46.6 | +24.2 → +21.9 | 1.55 → 1.47 | 7 → 6 | 47 → 38 |
| Dual Pistols + Grenadier | 40.2 → 40.2 | +14.8 → +15.6 | 1.26 → 1.28 | 1 → 1 | 0 → 0 |
| Battle Tank | 28.7 → 35.1 | +3.2 → +10.4 | 0.84 → 1.00 | 1 → 1 | 19 → 19 |
| Dual Pistols | 37.2 → 34.2 | +11.8 → +9.6 | 1.09 → 1.07 | 0 → 0 | 0 → 0 |
| Helicopter | 33.8 → 30.9 | +8.3 → +6.2 | 0.94 → 0.86 | 0 → 0 | 17 → 15 |
| Grenadier | 35.7 → 29.9 | +10.2 → +5.2 | 0.92 → 0.90 | 0 → 0 | 0 → 0 |
| Crackshot | 22.4 → 29.7 | -3.0 → +5.0 | 0.68 → 0.82 | 0 → 1 | 0 → 0 |
| Regular shopping | 26.7 → 26.4 | +1.2 → +1.8 | 0.84 → 0.84 | 0 → 0 | 41 → 40 |
| No purchases | 25.4 → 24.7 | — | 0.70 → 0.74 | 0 → 0 | 0 → 0 |
| Reinforced Body + Reinforced Vest | 32.3 → 24.4 | +6.9 → -0.2 | 1.08 → 0.81 | 0 → 0 | 0 → 0 |
| Mounted | 27.6 → 23.9 | +2.1 → -0.8 | 0.82 → 0.74 | 0 → 0 | 36 → 32 |

The regular shopping bot ended round nine with Sprue Spree, Grappling Hook and Hard Shell. Its nine-round average was almost unchanged. The gap between this bot and the dedicated buyers matters. A player who saves directly for the strongest kit can skip many of the intermediate purchases that regular bots make.

## Benchmarks with unchanged prices

These tests used fixed plans with no perks. They give a useful sense of normal variation in the experiment. Activations count successful uses, including vehicle deployments, and wins count rounds in which the plan had a top scorer. Lead compares each plan to the bots that made no purchases in the same round.

### Ultimates

Helicopter and Battle Tank took 16 of 22 wins, up from 15. Mounted scored above the controls again but its lead fell from 8.5 to 3.4. None of these ultimate prices changed. That variation is a reason to treat small differences in the other tests cautiously.

| Plan | Score | Lead | K/D | Wins | Activations |
|---|---:|---:|---:|---:|---:|
| Helicopter | 38.3 → 41.8 | +9.4 → +13.6 | 1.16 → 1.33 | 8 → 11 | 53 → 54 |
| Battle Tank | 40.6 → 37.1 | +11.8 → +8.9 | 1.22 → 1.22 | 7 → 5 | 66 → 62 |
| Mounted | 37.4 → 31.5 | +8.5 → +3.4 | 1.07 → 0.99 | 2 → 0 | 113 → 97 |
| Air Support | 32.0 → 29.1 | +3.2 → +1.0 | 0.88 → 0.89 | 1 → 1 | 88 → 80 |
| Power Surge | 27.2 → 28.9 | -1.7 → +0.7 | 0.78 → 0.90 | 0 → 2 | 83 → 90 |
| Hard Shell | 28.5 → 28.4 | -0.3 → +0.2 | 0.82 → 0.91 | 1 → 1 | 103 → 95 |
| No purchases | 28.8 → 28.2 | — | 0.81 → 0.84 | 0 → 0 | 0 → 0 |
| Resupply | 32.1 → 27.6 | +3.3 → -0.5 | 0.89 → 0.84 | 1 → 0 | 114 → 103 |
| Ultraspeed | 32.6 → 27.5 | +3.8 → -0.6 | 0.94 → 0.84 | 2 → 1 | 104 → 92 |
| Medic | 31.0 → 26.7 | +2.2 → -1.5 | 0.87 → 0.84 | 0 → 0 | 104 → 88 |
| Shockwave | 30.8 → 26.3 | +1.9 → -1.9 | 0.92 → 0.80 | 0 → 1 | 73 → 72 |

### Upgrade paths

Reinforced Body plus Reinforced Vest stayed ahead by about ten points in both studies. Each round had one bot on the pair and two each on Body and Vest alone, so the individual tracks had twice as many opportunities to win. The pair was less decisive against the fully equipped offensive builds above.

| Plan | Score | Lead | K/D | Wins | Activations |
|---|---:|---:|---:|---:|---:|
| Reinforced Body + Reinforced Vest | 45.9 → 43.3 | +10.6 → +10.4 | 1.38 → 1.39 | 9 → 6 | 0 → 0 |
| Reinforced Vest | 37.7 → 36.9 | +2.5 → +4.0 | 1.01 → 1.05 | 1 → 7 | 0 → 0 |
| Reinforced Body | 39.3 → 36.4 | +4.0 → +3.5 | 1.07 → 1.08 | 6 → 4 | 0 → 0 |
| Shockwave + Field Training | 35.9 → 35.6 | +0.7 → +2.7 | 0.83 → 0.88 | 3 → 3 | 258 → 246 |
| Bandolier | 33.7 → 32.9 | -1.5 → +0.0 | 0.78 → 0.77 | 0 → 0 | 0 → 0 |
| No purchases | 35.2 → 32.9 | — | 0.81 → 0.80 | 1 → 2 | 0 → 0 |
| Shockwave | 35.1 → 32.6 | -0.1 → -0.3 | 0.84 → 0.80 | 2 → 0 | 103 → 95 |
| Lucky Soldier | 32.8 → 31.7 | -2.5 → -1.2 | 0.76 → 0.76 | 0 → 0 | 0 → 0 |

## Scope and evidence

The retest repeated the 26 regular rounds, 18 perk rounds, 22 ultimate rounds, 22 upgrade rounds, nine mixed rounds and ten two-bot build rounds. It excludes the original 19 Playroom rounds with experimental price overrides. The original and revised logs matched on map, bots, difficulty, slot assignments, random offsets, frame rate and navigation budget for all nine series. Wall-clock limits affect bot routes, so results vary even at the same settings.

The same bots carried money and purchases through each series. The repeated matches within a series are correlated. The shopping policy, perk prices and Grenadier supply changed together. Only the regular series and one mixed-lobby bot used the regular shopping policy. Other bots followed their assigned plans. Playroom's pace and bot behavior limit generalization to humans and other maps.

[Full comparison data and reproduction steps](README.md) · [Raw logs and analysis files](evidence.zip) · [Original study](../ffa-balance/report.md)
