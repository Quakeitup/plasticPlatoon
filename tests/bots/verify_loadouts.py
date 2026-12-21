#!/usr/bin/env python3
"""Run two bots from earning Sprues through shopping and using their purchases."""

from pathlib import Path
import re
import tempfile

from verify_sandbox import ROOT, fixture, package_fixture, sandbox_server, send, stage_runtime, wait_for


def check_zombies(runtime, override):
    # Either bot can be randomly infected. Give both enough to afford their
    # preferred kit and a charged meter so the duel doesn't end mid-recharge.
    # The first kit costs 11 + 50 + 375. Any extra 17 would let the
    # Rage bot buy discounted Invisibility before the carryover check.
    rules = runtime / "baseq2/rulesets"
    rules.mkdir(exist_ok=True)
    (rules / "zduel.json").write_text(
        '{"economy":{"starting_sprues":436,"earning_percent":0},'
        '"mutations":{"clawed_feet":{"cost":11},"toxic_fumes":{"cost":375}},'
        '"zombie_ultimates":{"spawn_charge":100,"invisibility":{"cost":17}}}')
    settings = (("maxclients", 3), ("sv_matchmode", 3), ("sv_roundlimit", 1), ("sv_ruleset", "zduel"))
    log = runtime / "zombies.log"
    with sandbox_server(runtime, override, 60, log, 29620, 0x200 | 0x20,
                        combat=True, settings=settings) as (process, reader, deadline):
        send(process, "set bot_difficulty brutal", "addbot Ace", "addbot Jack")
        wait_for(process, reader, lambda line: line.startswith("------- server initialization ------"), deadline)
        wait_for(process, reader, lambda line: line.startswith("bot_ultimate "), deadline)

    _, shop, play = log.read_text().split("------- server initialization ------", 2)
    assert "Round limit hit." in shop
    assert 'slot=1 purchase="Clawed Feet" cost=11 ' in shop
    assert 'slot=2 purchase="Invisibility" cost=17 ' in shop
    for slot, kit in ((1, ("Clawed Feet", "Rage", "Toxic Fumes")),
                      (2, ("Tentacles", "Invisibility", "Feast"))):
        purchases = re.findall(rf'bot_shop slot={slot} purchase="(.+?)"', shop)
        assert tuple(purchases[:3]) == kit, purchases
    # The opening zombie must buy and use the kit immediately. The other
    # bot can prepare at intermission. Neither should buy it again.
    for index, match in enumerate((shop, play)):
        live = match.split("Round limit hit.")[0]
        first = re.search(r"(Ace|Jack) is the first zombie!", live).group(1)
        slot, ultimate = (2, "Invisibility") if first == "Ace" else (1, "Rage")
        purchase = f'bot_shop slot={slot} purchase="{ultimate}"'
        activation = f'bot_ultimate slot={slot} name="{ultimate}"'
        assert activation in live, live
        if index == 0:
            assert live.index(purchase) < live.index(activation)
        else:
            assert purchase not in live, live
    print("Zombies PASS: kits purchased before use, activated on first infection and after map change.")

    # Even the cheaper fallback kit can be useful. Either slot can afford
    # exactly Tentacles and Wings. A free grant cannot satisfy this test.
    (rules / "zduel.json").write_text(
        '{"economy":{"starting_sprues":28,"earning_percent":0},'
        '"mutations":{"tentacles":{"cost":11}},'
        '"zombie_ultimates":{"spawn_charge":100,"wings":{"cost":17}}}')
    log = runtime / "wings.log"
    with sandbox_server(runtime, override, 30, log, 29621, 0x200 | 0x20, combat=True,
                        settings=settings + (("sv_zombie_health", 500),)) as (process, reader, deadline):
        send(process, "set bot_difficulty brutal", "addbot Ace", "addbot Jack")
        wait_for(process, reader, lambda line: " win the round!" in line, deadline)
    live = log.read_text().split(" win the round!", 1)[0]
    slot = 2 if "Ace is the first zombie!" in live else 1
    assert f'bot_shop slot={slot} purchase="Tentacles" cost=11 balance=17' in live, live
    assert f'bot_shop slot={slot} purchase="Wings" cost=17 balance=0' in live, live
    flight = live.index(f'bot_ultimate slot={slot} name="Wings"')
    assert re.search(rf"bot_combat hit slot={slot} .* mod=47 .* kill=1 ", live[flight:]), live
    print("Zombies PASS: bought Tentacles and Wings on a tight budget, activated Wings and killed with claws.")


def main():
    release = ROOT / "release"
    source = release / "baseq2/plastic-platoon.pk3"
    override, _, _ = fixture(source)
    with tempfile.TemporaryDirectory(prefix="pp-bot-loadouts-") as tmp:
        root = Path(tmp)
        # The ordinary pickup and award paths fund each wallet. The short
        # first round ends on frags, then round two allows time to charge.
        packs = root / "packs.ent"
        packs.write_text("".join(
            '{\n"classname" "item_sprue_pack"\n'
            f'"origin" "-2312 {y} -968"\n"count" "1100"\n' + '}\n'
            for y in (130, 480)))
        pack = root / "arena.pk3"
        package_fixture(source, pack, override, Path(__file__).with_name("sandbox_duel.ent"), packs)
        runtime = root / "server"
        stage_runtime(runtime, release, pack)
        log = root / "arena.log"
        with sandbox_server(runtime, override, 45, log, 29619, 0x200 | 0x20, combat=True) as server:
            process, reader, deadline = server
            send(process, "set bot_difficulty brutal", "addbot Ace", "addbot Jack", "set fraglimit 2")
            # The first purchase can now happen on a respawn before awards.
            wait_for(process, reader, lambda line: line == "Score limit hit.", deadline)
            send(process, "set fraglimit 0", "set timelimit 5")
            observed = set()

            def used_loadouts(line):
                if " item=item_sprue " in line:
                    observed.add("Sprue Spree")
                if line == 'bot_ultimate slot=3 name="Helicopter"':
                    observed.add("Helicopter")
                return len(observed) == 2

            wait_for(process, reader, used_loadouts, deadline)

        lines = log.read_text()
        _, shop, play = lines.split("------- server initialization ------", 2)
        assert "Score limit hit." in shop
        for slot in (3, 4):
            assert f"bot_item slot={slot} item=item_sprue_pack " in shop
            # Frags and awards can fund a later visit. Check each uninterrupted
            # series of purchases against the wallet at the previous item.
            pattern = rf'bot_shop slot={slot} purchase="(.+?)" cost=(\d+) balance=(\d+)'
            purchases = list(re.finditer(pattern, lines))
            assert len(purchases) >= 2
            for previous, current in zip(purchases, purchases[1:]):
                if not lines[previous.end():current.start()].strip():
                    assert int(previous[3]) - int(current[2]) == int(current[3])
        assert 'slot=3 purchase="Sprue Spree" cost=200 ' in shop
        assert 'slot=4 purchase="Dual Pistols" cost=500 ' in shop
        assert 'slot=4 purchase="Ultraspeed" cost=300 ' in shop
        assert " item=item_sprue " in play  # Loose Sprues only come from Spree in this fixture.
        helicopter = 'slot=3 purchase="Helicopter" cost=1000 '
        assert lines.count(helicopter) == 1 and helicopter not in shop
        assert lines.index(helicopter) < lines.index('bot_ultimate slot=3 name="Helicopter"')
        assert 'slot=4 purchase="Helicopter"' not in lines
        print("Bots collected Spree drops, saved for Helicopter and kept their separate ultimates.")
        check_zombies(runtime, override)


if __name__ == "__main__":
    main()
