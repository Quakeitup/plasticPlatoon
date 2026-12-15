#!/usr/bin/env python3
"""Run two bots from earning Sprues through shopping and using their purchases."""

from pathlib import Path
import re
import tempfile

from verify_sandbox import ROOT, fixture, package_fixture, sandbox_server, send, stage_runtime, wait_for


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
            wait_for(process, reader, lambda line: line.startswith("bot_shop "), deadline)
            send(process, "set fraglimit 0", "set timelimit 5")
            observed = set()

            def used_loadouts(line):
                if " item=item_sprue " in line:
                    observed.add("Sprue Spree")
                if line == 'bot_ultimate slot=4 name="Ultraspeed"':
                    observed.add("Ultraspeed")
                return len(observed) == 2

            wait_for(process, reader, used_loadouts, deadline)

        lines = log.read_text()
        _, shop, play = lines.split("------- server initialization ------", 2)
        assert "Fraglimit hit." in shop
        for slot in (3, 4):
            assert f"bot_item slot={slot} item=item_sprue_pack " in shop
            purchases = re.findall(rf'bot_shop slot={slot} purchase="(.+?)" cost=(\d+) balance=(\d+)', shop)
            assert len(purchases) >= 2
            for previous, current in zip(purchases, purchases[1:]):
                assert int(previous[2]) - int(current[1]) == int(current[2])
        assert 'slot=3 purchase="Sprue Spree" cost=300 ' in shop
        assert 'slot=4 purchase="Dual Pistols" cost=150 ' in shop
        assert 'slot=4 purchase="Ultraspeed" cost=300 ' in shop
        assert " item=item_sprue " in play  # Loose Sprues only come from Spree in this fixture.
        assert 'bot_ultimate slot=4 name="Ultraspeed"' in play
        print("Bots earned, spent, equipped, collected Spree drops and activated Ultraspeed across rounds.")


if __name__ == "__main__":
    main()
