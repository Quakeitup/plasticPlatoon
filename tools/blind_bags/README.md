# Quartermaster Blind Bags and Collection

## Match controls

Press **Esc** or **Start** and choose **Collection** in a match with a
saved server profile. Each split-screen player opens their own collection.
The match continues while you browse. Your character remains vulnerable.

| Keyboard | Controller | Action |
| --- | --- | --- |
| Arrows | D-pad | Move the cursor and preview an item |
| Enter | A | Equip, restore, craft or open the highlighted bag |
| C | X | Switch between the skin collection and All Unlocks |
| B | Y | Visit the Blind Bag counter |
| Esc | B | Return to the game or death screen |
| A/D | LB/RB | Cycle screens or available Quartermaster tabs |

From the bag, Up opens All Unlocks and Down opens Collection. The counter
is also the last tab in the regular Quartermaster while dead or after awards.
The pause shortcut leaves normal gear purchase timing in place.

* A question mark conceals the art and name until you earn the item.
  Checkmarks indicate your current selections. Each row has its own count.
* Selecting an equipped skin restores the original for **that slot only**.
  For a green soldier with a gold rifle, leave Soldier unequipped and select
  Gold Rush on the Weapon row. Weapon paint applies across the weapon set,
  including third-person and first-person guns and model-based aiming.
  The Collection preview uses a green soldier and rifle for the originals.
  Team uniforms and vehicle colors take priority in team matches. The saved
  paint returns in free-for-all.
* To try the tank, equip Battle Tank in Ultimates, respawn and deploy it
  on open ground when charged. The hull and turret take the driver's paint.
* In Zombies, the zombie uniform takes effect when you are infected.
  The other slots apply when you return to the human side.
* All Unlocks tracks 93 squares under the standard rules. That includes
  the 32 Series 01 cosmetics, 10 perks, 10 ultimates, 10 mutations, 6 zombie
  ultimates and 25 upgrade tiers. The wall counts server grants and excludes
  disabled offers. Inspecting a square on the wall never spends currency.
  Collection shows the independent 32-skin goal.

## Odds and economy

Each bag rolls one of the four slots with equal probability. Within the
selected slot, pairs of finishes split their rarity's probability equally.
For example, Gold Rush has a 1% chance across the whole series and a 0.25%
chance for a specific slot.

| Rarity | Chance | Finishes |
| --- | ---: | --- |
| Common | 50% | Dust Patrol, Deep Sea |
| Uncommon | 30% | Tiger Stripe, Alpine |
| Rare | 14% | Bubblegum, Arcade |
| Epic | 5% | Night Ops |
| Legendary | 1% | Gold Rush |

Only an exact repeat of both the slot and finish awards a duplicate pellet.
Spend five pellets on any locked skin to craft that square. This makes every
finish attainable. After you complete the skin collection, you can only
buy a bag when a free-for-all bonus is available.

In free-for-all the first bag grants one bonus on the next spawn. Later bags in
that match only give paint or pellets. The post-match shop counts toward
the next match. The bonus is an independent, uniform draw among eligible
options. Extra Rations grants 10 extra starting HP, Fresh Coat gives 25
armor when jacket armor is allowed, and Jump Start adds 20 percentage points
of ultimate charge when an ultimate is equipped, up to 100%. Death ends the
extra health and armor. Normal charge rules apply. Unclaimed bonuses expire
at the end of the match.

## Persistence and assets

The main game ships these assets in `plastic-platoon.pk3`. Standard matches
save the four equipped slots, earned skins and pellets with the wallet
in the server's progression group. A server can disable the feature with
`sv_blind_bags 0`. Records with the earlier paired paint format retain
both items and both selections. See [server storage](../../doc/rulesets/README.md#collections).

Run `python3 tools/blind_bags/build.py` after changing stock UVs or
textures. Repack with `make assets`. Only regenerating the checked-in
skins and cards requires NumPy and Liberation Sans Narrow. The generator
uses Python 3, Pillow, the existing MD2s and UVs,
the pigment masks in `tools/assets/build_color_variants.py` and uniform tiles
from `tools/assets/build_zombie.py`. It preserves the original assets. The
soldier and rifle previews share a depth pass so layers can be mixed.
First-person models use the hand region from `m16_finish.py` or the grenade
glove tiles from `build_support_models.py`. The shared image loader combines
those regions at first use. Only one atlas per weapon and finish ships. Metallic
highlights and neon accents are baked into the textures. The original foil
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
`./test_blind_bags.sh --capture` uses the SDL test controls, Mesa GL3 and a
disposable profile to write screenshots to `build/blind-bags/captures`. It
buys a random bag, tests the next spawn, then stages partially and nearly
complete collections for repeatable crafting, preview and restart tests.
The standard ruleset check navigates the pause menu with SDL key events
and changes skins without spending Sprues. Add `--field` for a tank and
Zombies match. To run just one check after building, use
`python3 tools/blind_bags/trial.py --capture --only menu` or `--only field`.
The inspection camera and brighter gamma are used for the character shots.
These checks never edit the playtest wallet.
