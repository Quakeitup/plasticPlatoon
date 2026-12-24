# Quartermaster Blind Bags and Collection

## Match controls

Press **Esc** or **Start** and choose **Collection** in a match with a
saved server profile. Each split-screen player opens their own collection.
The match continues while you browse. Your character remains vulnerable.

In the Quartermaster, use **Left/Right** or the **D-pad** to move past
**Bags** like any other tab. Press **Enter** or **A** to enter the counter.
This first press costs nothing. Inside, the arrows move the cursor.
Press **Esc** or controller **B** to return to the tabs with Bags highlighted.
When Collection is the only available screen, Back returns directly to play.

| Keyboard | Controller | Action |
| --- | --- | --- |
| Arrows | D-pad | Move the cursor and preview an item |
| Enter | A | Equip, restore, craft or open the highlighted bag |
| C | X | Switch between the skin collection and All Unlocks |
| G | Left trigger | Open the Armory or return to the Weapon row |
| R | Right stick click | Change series at the counter, on the grid or in the Armory |
| V | Left stick click | Open the Style Locker or return to the grid |
| B | Y | Visit the Blind Bag counter |
| Esc | B | Return to the tabs or exit a standalone collection |
| A/D | LB/RB | Cycle screens or available Quartermaster tabs |

From the bag, Up opens All Unlocks and Down opens Collection.
The pause shortcut leaves normal gear purchase timing in place.

* A question mark conceals missing skins and their names until you earn them.
  Checkmarks indicate your current selections. Each row has its own count.
* Selecting an equipped skin restores the original for **that slot only**.
  For a green soldier with a gold rifle, leave Soldier unequipped and select
  Gold Rush on the Weapon row. The default applies in first person, when
  aiming with a model and on third-person weapons. Collection previews
  use a green soldier and rifle for the originals.
  Team uniforms and vehicle colors take priority in team matches. The saved
  paint returns in free-for-all.
* Move down past Zombie to reach the second page. Vehicle finishes follow
  the driver. A tank uses the same paint for its hull and turret. The
  helicopter matches its body, rotors and cockpit while preserving the
  gauges. You can change the paint while driving or flying.
* Parachute changes the deployed canopy. Mounted M60 changes the deployed
  gun and tripod separately from your handheld M60. Equipping a finish
  doesn't grant a vehicle, perk or ultimate.
* In Zombies, your infected finish covers your body, claws, tentacles,
  wings, spores and thrown boulders. Human uniforms and accessories
  return when you rejoin the human side.
* All Unlocks tracks 173 squares under standard rules. This includes the
  original 64 skins, 48 Series 02 skins, 10 perks, 10 ultimates, 10 mutations,
  6 zombie ultimates and 25 upgrade tiers. Server grants count and disabled
  offers are excluded. Inspecting a square never spends currency.

## Style Locker and completion rewards

Each distinct bag skin counts once. Rewards unlock automatically and never
consume Sprues or pellets. In the Style Locker, select a reward to equip it.
Select it again to remove it. Accessories and effects stack. Each player can
display one title with its matching nameplate and scoreboard badge.

| Goal | Reward |
| --- | --- |
| 4 skins | Officer Star helmet band |
| 8 skins | Mirrored shades |
| 12 skins | Field pack |
| 16 skins | Gunfire tracers tinted by the firing weapon |
| 20 skins | Kill burst tinted by the killer's uniform |
| 24 skins | Exhaust tinted by the vehicle finish |
| 64 Series 01 skins | Collector title and Holographic finish |
| Original wall complete (125 under standard rules) | Marshal title and Prestige finish |

Series 02 progress never affects the two original milestones. Holographic
and Prestige appear in the last two columns of Series 02 for all eight
slots and all 16 Armory items. These bonus columns and the Style Locker
do not increase the wall total. Set `cl_stylefx 0` to hide cosmetic
tracers, kill bursts and exhaust for all players on this client.

## Armory

**G** or **left trigger** opens four pages of weapons and tools. Scroll
through them with Up and Down. Each Weapon skin you own works on all 16
items, including the knife, grenade, mine and grapple. For example, you
can equip Gold Rush on the Weapon row and pin Tiger Stripe to the M9.
The M16 and every other weapon on **Auto** will still be gold.

Choose **Auto** in the first column to follow the Weapon row, or **Base**
in the last column to keep the original material. Selecting the pinned
finish again restores **Auto**. Switching costs nothing. On a question
mark, **G** or **left trigger** opens that finish on the Weapon row, where
you can spend pellets to craft it. Armory choices add no extra squares
to the collection goal.

Hand grenades, launcher rounds, rockets, mortar shells and mines keep the
finish they had at launch. An armed mine still lights up. The grapple
finish applies to the hook and cable. Firecrackers use the hand grenade
finish. Pickup models keep their normal appearance.

## Odds and economy

Each bag rolls one of the eight slots with equal probability. Within the
selected slot, pairs of finishes split their rarity's probability equally.
For example, Gold Rush has a 1% chance across the whole series and a 0.125%
chance for a specific slot.

### Series 01

| Rarity | Chance | Finishes |
| --- | ---: | --- |
| Common | 50% | Dust Patrol, Deep Sea |
| Uncommon | 30% | Tiger Stripe, Alpine |
| Rare | 14% | Bubblegum, Arcade |
| Epic | 5% | Night Ops |
| Legendary | 1% | Gold Rush |

### Series 02

| Rarity | Chance | Finishes |
| --- | ---: | --- |
| Common | 50% | Toy Box, Sea Glass |
| Uncommon | 30% | Afterglow, Magma |
| Rare | 15% | Chrome |
| Legendary | 5% | Cosmic |

Only an exact repeat of both the slot and finish awards a duplicate pellet.
Spend five pellets to craft any missing bag skin across either series.
You can buy a bag from a completed series only when a free-for-all bonus
is available. Each bag costs 25 Sprues.

In free-for-all the first bag from either series grants one bonus on the next spawn. Later bags in
that match only give paint or pellets. The post-match shop counts toward
the next match. The bonus is an independent, uniform draw among eligible
options. Extra Rations grants 10 extra starting HP, Fresh Coat gives 25
armor when jacket armor is allowed, and Jump Start adds 20 percentage points
of ultimate charge when an ultimate is equipped, up to 100%. Death ends the
extra health and armor. Normal charge rules apply. Unclaimed bonuses expire
at the end of the match.

## Persistence and assets

The main game ships these assets in `plastic-platoon.pk3`. Standard matches
save eight slots, Armory choices, Style Locker selections, Prestige, skins and pellets
in the server's progression group. A server can disable the feature with
`sv_blind_bags 0`. Earlier four-slot profiles retain all their items and
start with every weapon on Auto. Paired profiles retain both items and
both selections. See [server storage](../../doc/rulesets/README.md#collections).

Run `python3 tools/blind_bags/build.py` after changing stock UVs or
textures. Repack with `make assets`. Only regenerating the checked-in
skins and cards requires NumPy and Liberation Sans Narrow. The generator
uses Python 3, Pillow, the existing MD2s and UVs,
the pigment masks in `tools/assets/build_color_variants.py` and uniform tiles
from `tools/assets/build_zombie.py`. It preserves the original assets. The
soldier and rifle previews share a depth pass so layers can be mixed.
The same script runs `vehicles.py`, `equipment.py`, `armory.py` and
`projectiles.py` to generate vehicle paint, gear, individual weapon
previews and projectile materials. It also runs `style_art.py` and
`accessories.py`. See [soldier accessories](../assets/sources/soldier-style/README.md)
for the Sculta scene, its exported geometry and animation checks.
First-person models use the hand region from `m16_finish.py` or the grenade
glove tiles from `build_support_models.py`. The shared image loader combines
those regions at first use. Only one atlas per weapon and finish ships. Metallic
highlights, holographic colors and Sea Glass refraction are baked into the
textures so silhouettes stay opaque. Afterglow retains a minimum brightness
in the dark. The first-person hand and weapon share a lighting pass.
The renderers cache up to 256 tiles and 32 larger collection pictures.
The eight-picture ADS cache keeps its own budget. The original foil
wrapper in `baseq2/pics/bags/foil.png` was generated with ImageGen. See [the prompt](foil.txt).

## Verification

Run `./test_blind_bags.sh` on Linux for a separate loopback match with
a rifle, Resupply, access to Battle Tank and 250 Sprues. The sandbox
uses the normal release pack and a separate wallet in
`build/blind-bags/play/baseq2/progression/blindbags/local1.json`.
F2, F3 and F4 jump to All Unlocks, Collection and Bags in this launcher.
F5 adds a bot and F6 requests a fresh spawn. Use `--zombies` to test
the infected side on the same profile.

Run `sh tests/rulesets/run_tests.sh` and `sh tests/input/run_color_skins_tests.sh`
for profile migration, movement, transactions and material resolution.
Run `sh tests/renderers/run_color_pic_cache_tests.sh` to check image eviction.
`./test_blind_bags.sh --capture` uses the SDL test controls, Mesa GL3 and a
disposable profile to write screenshots to `build/blind-bags/captures`. It
buys a random bag, tests the next spawn, then stages partially and nearly
complete collections for repeatable crafting, preview and restart tests.
The standard ruleset check navigates the pause menu with SDL key events
and changes equipment and weapon skins without spending Sprues. Add
`--field` for a tank, Zombies match and helicopter. To run one flow after
building, use `python3 tools/blind_bags/trial.py --capture --only menu`,
`--only gallery` for crafting, `--only complete` for the final unlock,
`--only field` for tank and Zombies, `--only air` for the cockpit or
`--only gear` to board a jeep, deploy an M60 and open the parachute.
Use `--only series` for a Series 02 purchase, completion finishes, title
switching and a full game restart. Use `--only showcase` for a 173/173 wall
and mixed Series 02 loadout, or `--only wings` for infected equipment.
The gear check uses neutral lighting on the tank range.
The inspection camera and brighter gamma are used for the character shots.
These checks never edit the playtest wallet.
