# Zombies loadouts

As a zombie, press **Enter** during a round or choose **Quartermaster** from
the match menu. Open the menu with **Start** on a controller or Game Bird,
or **Menu** in VR. The match continues while you shop, so find cover first.
Your current abilities stay active until you die. Changes take effect on your
next zombie spawn.

On the death screen, press **Enter**, **Start** or **Menu** before you respawn.
The shop holds your respawn until you choose **Respawn** or back out. The
usual respawn delay still applies. If the server forces respawns, use the
match menu while alive. The in-round shop only appears when the server
allows at least one mutation or zombie ultimate you can choose.

You can also shop after match awards. By default, you can equip **two
mutations and one zombie ultimate**. For a 125-Sprue starter kit, buy Lunge,
Leap and Vomit. Each purchase equips the ability. Select it again to free its
slot. Swapping an owned ability back in is free.

Survivors can prepare for infection on the last two tabs, **Mutate** and
**Z-Ults**. Their first three tabs still manage human equipment. Infected
players see just **Mutations** and **Zombie Ultimates**. The loadouts share
your Sprue balance and switch automatically when you change sides. Servers
with progression enabled save your purchases and selections for both roles.

Use the arrow keys or controller shoulders to switch tabs. Number keys jump
to the displayed tabs in order. Use **4** and **5** for the zombie tabs when
all five are visible, or **1** and **2** when infected. Move up or down to
choose a row. Press Enter, Fire or the controller's south button to select.

## Starting stats

In **Custom rules → Mode settings → Zombies**, hosts can change the default
125 HP, 125% run speed, 150% jump height and 0% fall damage. The percentages
use a survivor as the baseline. These rules apply to infected players and
bots on every life. Admins can change them for the next round in
**Server → Game mode and rules**. The [mode settings guide](rulesets/README.md#mode-settings)
lists console commands, ranges, claw damage, timers and the opening zombie count.

## Climbing Claw

Every zombie starts with the **Climbing Claw** for free. It takes no
mutation slot. Stand on the ground, aim at fixed scenery up to 1,344
units away and tap **Use**. Stay grounded for the one-second windup.
Aim near the lip of a shelf and move forward as you reach it. The claw
can catch a nearby visible edge when you aim at the side or underside.
For the ceiling light in Play Room, step out from underneath it first.

The claw pulls you at up to 250 units per second. You cannot attack
while climbing. Tap **Use** again to cancel or let go. A successful
catch starts a 10-second cooldown. The HUD shows your Use binding,
the windup and the time left before the next climb.

Equipping **Tentacles** upgrades the same button. It fires immediately,
works in midair, pulls faster and can grab survivors and vehicles.

## Mutations

| Mutation | Sprues | How it works |
| --- | ---: | --- |
| Lunge | 25 | Hold Attack for 0.3 seconds to launch forward and deal extra claw damage. |
| Leap | 50 | Jump at least three times as high as a survivor. |
| Toxic Fumes | 75 | Damage nearby survivors continuously. The drifting wisps are harmless once the zombie moves away. |
| Feast | 100 | Recover up to 50 HP when you kill a survivor. |
| Bloat | 125 | Explode on death. |
| Clawed Feet | 150 | Hold Jump and move into or along a wall to climb or wall-run without a time limit. Release Jump to spring away. |
| Volatile Spores | 175 | Spawn with two splatter grenades. Use Quick Grenade to throw them. The spore icon shows how many remain. |
| Carapace | 200 | Spawn with 50 armor. |
| Tentacles | 250 | Aim and tap Use to grapple scenery, pull a survivor closer or latch onto a vehicle. Tap Use again to release scenery or a survivor. Jump to detach from a vehicle. |
| Unnatural Senses | 300 | See red silhouettes of survivors and their occupied vehicles through walls. |

## Zombie ultimates

Wait for the meter to flash, then press Ultimate. During Monstrosity the
grenade slot shows a boulder. Each impact sprays gray dust and stone chips
and deals blast damage. Press Quick Grenade again when the slot refills
after 1.2 seconds. Throws cost no spores. Any unused spores return to the
slot when the form ends.

| Ultimate | Sprues | How it works |
| --- | ---: | --- |
| Vomit | 50 | Spew green fire for 5 seconds. |
| Rage | 100 | Add 50 percentage points to run speed and attack at 175% speed for 30 seconds. |
| Invisibility | 150 | Fade to a faint silhouette for 30 seconds. |
| Wings | 200 | Fly for 30 seconds. Steer with your aim and movement, jump to rise and crouch to descend. |
| Quantum Tunneling | 250 | Launch a spore and teleport to its impact point. |
| Monstrosity | 500 | Transform for 60 seconds with 600 HP, powerful leaps and heavy punches. Use Quick Grenade to throw boulders. |

## Default controls

| Action | Keyboard and mouse | Xbox controller | Touch | Game Bird |
| --- | --- | --- | --- | --- |
| Climbing Claw or Tentacles | E | X | X | Modifier + B |
| Quick Grenade | G | RB | Right grip | Select |
| Ultimate | Q | Y | Right stick click | L + R together |

Hosts can change slots, prices, starting abilities, charge times and bot
access in [Custom rules](rulesets/README.md#zombies). Disabled abilities
are hidden. A forced ability stays equipped for the session.

## Bots

Bots spend their own Sprues when they spawn as zombies, including on
first infection. They use starting funds and free unlocks right away.
Earnings during a life can buy better abilities on the next spawn.
New bots on standard servers start with zero Sprues. With 100 Sprues
they can take Leap and Vomit, then add Lunge for 25 more. Some hunters
prioritize Wings or Tentacles as soon as they can afford them.

Bots also shop after match awards. Survivors can prepare for infection,
then spend on human equipment once their zombie kit is full. Infected
bots rotate completed kits between matches and keep their purchases
across map changes while connected.

Bots use the same charge meter as players. A short match can end before
the meter fills. Hunters can use Wings to reach a known survivor on a
ledge or activate Rage, Invisibility or Monstrosity on the approach.
They wait for a clear shot before using Vomit or Quantum Tunneling.

Hunters follow visible survivors and can use the Climbing Claw from
their first spawn. A pack can split up, with nearby hunters taking a
jump pad while others grapple the ledge. On Hard and Brutal, hunters
check for clear shots more often and look for space beside teammates
already climbing. With Tentacles they can pull a survivor
off a ledge or grapple the edge to climb after someone farther back.
Winged hunters can fly around shelves and intercept an occupied
helicopter. They match its speed to stay within claw range.

## Playtesting

For local playtesting with the standard ruleset, set `sv_test_loadout 1`
before starting the map. While infected, use `testult 1` through
`testult 6` in the console to select and recharge a zombie ultimate in
table order. Press Ultimate to activate it. This setting disables profile
saves for the test session.
