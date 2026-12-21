# Plastic Platoon | FFA balance study

**Dual Pistols and Grenadier deserve the first balance pass.** At 325 Sprues together, they give a fresh spawn strong weapons immediately. In 18 Playroom rounds with one perk per bot, they took 15 wins between them. Each beat the bots that made no purchases by roughly 15 points per round, in both assignments. The pair also held up against more expensive loadouts on the other maps.

**The long wait for upgrades has a different cause.** Regular bots bought 18–20 distinct perks and ultimates before their first 50-Sprue tier. When bots saved for a specific track they could start it in round one. I would change the shopping priorities before cutting upgrade prices.

The study ran **152 matches in 15 separate series**, including 126 on Playroom, 13 on Sandbox and 13 on Tile Tide. Each server started 12 regular Brutal bots with zero Sprues, no unlocks and no upgrades. Each race ended at a net score of 50. The same bots continued through awards, shopping and the next map load. Only the start of a new series reset their progress.

## How long does shopping take?

The following times are median game minutes and seconds from a fresh start, with regular shopping. The round length and income columns use the first six rounds of each map so that late Lucky Soldier bonuses on Playroom don't distort the comparison. Pickup, streak, bounty and award earnings are all included.

| Map | Median round | First ultimate | First perk | Second perk | Mean Sprues per bot per round | Sprues per bot per minute |
|---|---:|---:|---:|---:|---:|---:|
| Playroom | 10:44 | 1:04 | 2:37 | 7:52 | 309 | 30.4 |
| Sandbox | 18:34 | 2:24 | 4:48 | 12:25 | 310 | 16.5 |
| Tile Tide | 30:14 | 5:54 | 9:49 | 26:39 | 292 | 9.4 |

Playroom was the fastest map to test. Tile Tide paid about the same per round, but players waited over three times as long for a second perk. If the goal is a complete starter loadout within one 50-point match, the 25–75 Sprue entry prices work reasonably well. A target based on real minutes would call for a separate look at Tile Tide's pickup access or encounter frequency.

All 36 regular bots chose Resupply first. In the **26-round Playroom series**, every bot bought Item Magnet as its first perk and filled both perk slots before round two. The median bot bought Dual Pistols around 26 minutes, Grenadier around 32 minutes, Battle Tank around 84 minutes, and Helicopter around 186 minutes. The slots converged on Grappling Hook, Crackshot and Helicopter by the end of round 22.

The first upgrade came in rounds **16–22**, with a median of **187 minutes**. The bots had already spent **5,400–5,700 Sprues each** on permanent unlocks. Only three of 12 reached any Tier V by round 26. No regular bot reached a tier in either six-round series on the other maps. The code in `QM_BotHumanShop` returns early while saving for a higher-priced offer. It also ranks offers by catalog cost. A bot may replace a proven weapon perk with a movement perk and postpone inexpensive upgrades. This describes regular AI behavior. Specialists use a different starter plan.

## Which purchases helped on Playroom?

The next three tests kept bot skill and personality fixed. Two bots saved all their Sprues in every match. The other bots spent their own earnings on assigned shopping plans. Each test ran twice with a new random offset and shuffled slots. The **lead** is the average difference in net score from the two savers in the same round. The two run columns show how much the result moved between assignments. Positive means ahead, negative means behind.

Score, lead, wins and K/D include the time spent saving. **Equipped lead** uses only rounds that began with the item equipped. This helps separate delayed access from in-play strength, though early purchasers can be stronger earners. Buy times for individual perks and ultimates are medians of just two purchases apiece. Treat small gaps as uncertain.

### Perks

Each perk had one bot per round across 18 rounds. The two savers averaged 29.6 points and 0.83 K/D.

| Plan | Cost | Buy time | Score | Lead | Run 1 / 2 | K/D | Wins | Equipped lead |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Grenadier | 175 | 6:25 | 45.9 | +16.4 | +15.8 / +16.9 | 1.32 | 8 | +17.1 |
| Dual Pistols | 150 | 6:29 | 44.4 | +14.9 | +14.3 / +15.5 | 1.31 | 7 | +15.3 |
| Item Magnet | 50 | 1:44 | 35.7 | +6.1 | +2.3 / +9.9 | 0.96 | 1 | +4.5 |
| Crackshot | 500 | 15:36 | 34.3 | +4.8 | +3.4 / +6.2 | 0.94 | 0 | +3.5 |
| Salvage | 125 | 7:02 | 32.2 | +2.6 | −0.4 / +5.6 | 0.90 | 0 | +3.0 |
| Sticky Boots | 200 | 6:00 | 31.7 | +2.2 | +0.9 / +3.4 | 0.89 | 0 | +1.1 |
| Sprue Spree | 300 | 12:31 | 30.7 | +1.2 | −0.3 / +2.6 | 0.89 | 0 | +1.0 |
| Strapped | 250 | 9:08 | 29.8 | +0.3 | −0.6 / +1.2 | 0.80 | 0 | +0.1 |
| No purchases | — | — | 29.6 | — | — | 0.83 | 1 | — |
| Parachute | 75 | 3:54 | 29.1 | −0.4 | −5.4 / +4.5 | 0.80 | 1 | −0.8 |
| Grappling Hook | 400 | 14:28 | 27.6 | −2.0 | −2.4 / −1.6 | 0.81 | 0 | −3.8 |

- **Grenadier** supplied four grenades every spawn. Its bots got 334 of 881 frags with hand grenades. The two savers together got 19 hand-grenade kills in twice the bot-rounds.
- **Dual Pistols** accounted for 689 of the plan's 852 frags. The second pistol fires on the recovery frame of each firing cycle and bots give the pair a higher combat rating. The result is especially relevant in frequent respawn fights.
- **Item Magnet** is a strong budget option. Its bots collected 28.3 base Sprues and 1,118 ammo per round versus 11.5 and 536 for the savers. The score lead varied substantially, so I would keep it accessible for now.
- **Sprue Spree** recovered little value for its buyer. The bots recorded 10.3 pickup Sprues per round, below the savers' 11.5. Anyone can collect the drops. Bot routing and theft by opponents both matter here. **Strapped** scored 28 firecracker kills across 18 rounds. Neither made a strong case for its current price in this setting.
- **Crackshot** performed better than most utility perks but cost more than the two leading perks combined. Bots may undervalue deliberate movement, positioning, or a human's aim. The movement perks need human play before a price cut.

### Ultimates

Each ultimate had one bot per round across 22 rounds. The two savers averaged 28.8 points and 0.81 K/D. Uses count successful activations, including deployments that the bot might never board.

| Plan | Cost | Buy time | Score | Lead | Run 1 / 2 | K/D | Wins | Equipped lead | Uses |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Battle Tank | 400 | 13:36 | 40.6 | +11.8 | +12.8 / +10.8 | 1.21 | 7 | +13.1 | 66 |
| Helicopter | 1000 | 38:30 | 38.3 | +9.4 | +9.9 / +9.0 | 1.16 | 8 | +16.4 | 53 |
| Mounted | 100 | 3:58 | 37.4 | +8.5 | +13.0 / +4.0 | 1.07 | 2 | +9.7 | 113 |
| Ultraspeed | 300 | 11:30 | 32.6 | +3.8 | +2.0 / +5.5 | 0.95 | 2 | +4.4 | 104 |
| Resupply | 25 | 1:41 | 32.1 | +3.3 | +1.3 / +5.3 | 0.89 | 1 | +4.3 | 114 |
| Air Support | 750 | 27:00 | 32.0 | +3.2 | +1.9 / +4.5 | 0.88 | 1 | +4.0 | 88 |
| Medic | 150 | 8:52 | 31.0 | +2.2 | +3.6 / +0.8 | 0.87 | 0 | +3.5 | 104 |
| Shockwave | 50 | 2:26 | 30.8 | +1.9 | +5.5 / −1.6 | 0.92 | 0 | +2.4 | 73 |
| No purchases | — | — | 28.8 | — | — | 0.81 | 0 | — | 0 |
| Hard Shell | 200 | 7:39 | 28.5 | −0.3 | +0.9 / −1.5 | 0.82 | 1 | −0.1 | 103 |
| Power Surge | 500 | 23:06 | 27.2 | −1.7 | −0.5 / −2.8 | 0.78 | 0 | +0.4 | 83 |

**Battle Tank** delivered the largest advantage from a fresh start, with a lead above 10 in both runs. **Helicopter** won eight of the 14 rounds it began equipped. Both buyers had to save into round four. Its 1,000-Sprue price delays the advantage, which matters less when veteran players keep their unlocks. I would test vehicle durability, fuel and available cover before raising the Helicopter price again.

**Mounted** produced 253 Mounted M60 kills from 113 activations at a 100-Sprue buy-in. Its lead varied more between runs than the vehicles' leads. **Air Support** got 37 direct strike kills across 88 activations for 750 Sprues. **Power Surge** drew 83 activations with little change in score. These are candidates for a closer look at bot targeting and activation timing before a price change.

The kill feed sometimes labels helicopter rockets as tank cannon shots. The deployment uses `vehicle_plastic_helicopter` while the rocket obituary checks for `monster_plastic_helicopter`. The raw weapon counts preserve the printed labels. Vehicle comparisons here use assigned plans, purchase times, activations and actual scores.

### Upgrades

Each track costs 50, 100, 250, 500 and 1,000 Sprues for tiers I–V. A bot can buy only one tier per track per round. These two 11-round runs included two Body bots, two Vest bots, two Shockwave plus Field Training bots, two savers and one of each remaining plan in every match.

| Plan | Bot-rounds | Score | Lead | Run 1 / 2 | K/D | Wins | Sprues per round |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reinforced Body + Reinforced Vest | 22 | 45.9 | +10.6 | +12.7 / +8.5 | 1.38 | 9 | 421 |
| Reinforced Body | 44 | 39.3 | +4.0 | +4.4 / +3.7 | 1.07 | 6 | 364 |
| Reinforced Vest | 44 | 37.7 | +2.5 | +2.6 / +2.3 | 1.01 | 1 | 332 |
| Shockwave + Field Training | 44 | 35.9 | +0.7 | +1.2 / +0.2 | 0.83 | 3 | 324 |
| No purchases | 44 | 35.2 | — | — | 0.81 | 1 | 310 |
| Shockwave | 22 | 35.1 | −0.1 | +0.4 / −0.5 | 0.84 | 2 | 307 |
| Bandolier | 22 | 33.7 | −1.5 | −2.5 / −0.6 | 0.78 | 0 | 322 |
| Lucky Soldier | 22 | 32.8 | −2.5 | +0.1 / −5.0 | 0.76 | 0 | 672 |

| Priority | Median Tier I | Median Tier V | Tier V round | Buyers |
|---|---:|---:|---:|---:|
| Reinforced Body | 2:12 | 66:15 | 6 | 4 |
| Reinforced Vest | 1:04 | 71:52 | 6 | 4 |
| Bandolier | 4:05 | 74:09 | 6 | 2 |
| Field Training after Shockwave | 4:23 | 73:34 | 6 | 4 |
| Lucky Soldier | 2:05 | 57:00 | 5 | 2 |

**Body plus Vest** was the clear combat leader in this field. The pair averaged 35.7 deaths per round against 47.9 for savers. It won nine of 22 rounds while occupying one slot, including seven of the 12 matches from round six onward. The two buyers finished both tracks in rounds nine and ten. The full pair costs 3,800 Sprues and competes with much cheaper offensive gear.

**Lucky Soldier** showed an income advantage. Its two bots both hit Tier V in the earliest possible round and averaged 672 Sprues per round against 310 for savers. Their assigned plan stopped spending once the track was complete. The mixed-build comparison below measures reinvestment.

**Field Training** increased Shockwave activations from 4.68 to 5.86 per bot per round, for a gain of about 0.8 points. **Bandolier** boosted recorded ammo to 1,046 per round versus 651 for savers without a scoring edge. The number of kills with starter weapons helps explain why more ammo alone did little.

## Does the combination work on other maps?

**Two of the 12 assigned plans took 20 of 23 wins.** Each map had one bot saving for Dual Pistols and Grenadier, one buying those two plus Mounted, two making no purchases, one following stock priorities and seven trying other paths. Bot assignments changed between maps. All rows include the opening rounds before purchases were complete.

| Map | Rounds | Saver score | Pair score | Pair wins | Pair + Mounted score | Trio wins | Time to trio |
|---|---:|---:|---:|---:|---:|---:|---:|
| Playroom | 9 | 25.4 | 40.2 | 1 | 49.7 | 7 | 11:59 |
| Sandbox | 7 | 25.3 | 43.4 | 3 | 46.3 | 3 | 22:57 |
| Tile Tide | 7 | 26.7 | 42.7 | 2 | 45.1 | 4 | 46:53 |

The pair led the savers by 15–18 points on every map. Mounted added the largest observed difference on Playroom. One bot per plan per map limits what we can say about the exact size of that addition. Taking just one of the two perks on Tile Tide was less convincing, with leads of 2.3 for Dual Pistols and 2.7 for Grenadier.

## Would raising prices fix it?

I ran two separate Playroom comparisons using temporary server rules. Dual Pistols went from **150 to 250**, Grenadier from **175 to 300**, and Mounted from **100 to 250**. That takes the pair from 325 to 550 and the full kit from 425 to 800. Every other price and the earning rules stayed the same. The purchase order was Dual Pistols, Grenadier, Mounted. Each comparison kept the roster, plan assignments and starting random offset fixed. The two runs diverged during play.

In the nine-round mixed lobby, the full kit arrived at **11:59 in round two** under current prices and **23:54 in round three** in the trial. Its average score fell from 49.7 to 44.6. The bot buying just the pair went from 40.2 to 43.2. The pair or trio finished first in eight distinct rounds at current prices and five at trial prices, including one shared win. Even with the higher prices, a bot buying Dual Pistols alone won two more rounds.

### Two bots per strategy at the normal navigation budget

The second comparison gave each plan two slots for ten rounds per price condition. Both bots in a plan earned and spent independently. Scores are the mean of 20 bot-rounds per plan per condition. The win counts are rounds won by either bot on the plan.

| Plan | Current score | Trial score | Current wins | Trial wins |
|---|---:|---:|---:|---:|
| Dual Pistols + Grenadier + Mounted | 44.5 | 44.6 | 10 | 9 |
| Item Magnet + Salvage + Shockwave | 30.9 | 28.1 | 0 | 0 |
| Reinforced Body + Reinforced Vest | 29.9 | 27.9 | 0 | 0 |
| Lucky Soldier + Reinforced Body + Reinforced Vest | 26.8 | 26.6 | 0 | 0 |
| Crackshot + Grappling Hook + Helicopter | 24.1 | 26.9 | 0 | 1 |
| No purchases | 23.8 | 19.2 | 0 | 0 |

**Raising the combined price from 425 to 800 delayed the full kit by about nine minutes without solving the scoring problem.** At current prices the two bots completed it after 9:36 and 13:46. At trial prices both finished in round three, after 20:23 and 21:26. They won every round from round two onward even in the higher-price trial. The first-round winner there was saving for Crackshot and had not bought it yet. The two sets of match results support testing the interaction between the perks. They don't establish a fair price for any one item.

The 1,900-Sprue premium plan bought Crackshot, then Grappling Hook, then Helicopter. At current prices both bots reached Helicopter only in round ten and together activated it five times. This does not contradict the strong Helicopter result in the ultimate-only test. The first 900 Sprues went to other purchases.

**Lucky Soldier paid back in currency, but the early combat tradeoff mattered.** At current prices the two bots prioritizing it before Body and Vest earned 488 Sprues per round compared with 274 for Body and Vest alone. By the end of round ten the Lucky Soldier bots had Body V and Vest IV, one more Vest tier each than the direct buyers. Their mean scores still trailed by 3.2. Neither path won a round in that lobby. The 26-round stock run shows how much time a longer progression group could give the income multiplier to matter.

## What I would change first

1. **Adjust regular bot shopping.** Give a starter kit some time to work. Offer an early 50-Sprue tier and compare the current kit's performance with alternatives before spending on replacements. Otherwise bots steadily trade away the strongest pair.
2. **Test Grenadier and Dual Pistols together.** The higher prices offer a way to slow access. For a persistent player pool, also test two spawn grenades instead of four and a longer pause before the next pistol pair. Change one effect per test. Those effect changes still need testing.
3. **Keep a low-cost starter option.** Item Magnet and Resupply make the first purchases accessible. Review the value of Sprue Spree, Power Surge and Air Support before charging more for everything else. A short pickup reservation for the player who triggered Spree is worth testing.
4. **Check veteran versus newcomer games.** A short match hides the power of gear unlocked before it begins. Test equipped vehicles and stacked Body/Vest against comparable opponents in human play before changing their stats. The solo vehicle and upgrade results point to risks, while the mixed lobbies favor the cheaper offensive pair.

## Scope and checks

- Tested the local working tree based on `fa15671`, including its existing uncommitted edits. The three packaged BSPs matched the repository copies. No release files, player saves, game code or shipped rules were changed by this experiment.
- The Linux dedicated server ran offline at 40 Hz with wall-clock pacing removed. Real bot combat, movement, map items, respawns, awards, gear effects and tier limits stayed active. The main tests used a reduced navigation search budget of 1 ms per 100 ms step. The two ten-round build tests used the default 8 ms. Bot path searches depend on wall time, so even a seeded rerun can produce different fights.
- The first series on each map used only the regular shop. Single-category comparisons were confined to Playroom. The mixed lobbies tested the leading candidates on all three maps. The follow-ups targeted strong results from the earlier matches. Repeated rounds share bots, route learning and purchases. The two assignments per category give a sensitivity check, with too few independent series for a reliable confidence interval.
- The timings count match time. A purchase after awards is timestamped at round end and available in the following round. Scores include environmental and self-kill penalties. K/D uses credited enemy frags and all deaths. A tied first counts for each winner in the data. Comparing a loadout with its own lobby's savers helps account for different match lengths.
- The 152 matches produced **64,631 enemy frags, 1,140 purchases and 4,882 ultimate activations** over 31.43 in-game hours. The analyzer checked zero starts, round resets, wallet and equipment carryover, tier purchases, owned ultimates, score limits and per-bot kill feed totals. Separate setup and validation games are excluded.

The [runner instructions](../../tools/balance/README.md) describe the plans, settings and data columns. The [data archive](evidence.zip) includes the complete game logs, analysis tools and six CSVs. Start with [performance](performance.csv) for comparisons or [milestones](milestones.csv) for timing. Individual [rounds](rounds.csv), [purchases](purchases.csv), [activations](activations.csv) and [weapon counts](weapons.csv) are available for auditing.
