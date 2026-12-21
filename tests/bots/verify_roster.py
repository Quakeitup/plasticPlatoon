#!/usr/bin/env python3
"""Save and reload inherited personalities, then check two real Quartermaster visits."""

import json
import re
import tempfile
from pathlib import Path

from verify_sandbox import ROOT, fixture, package_fixture, sandbox_server, send, stage_runtime, wait_for


PLANS = {
    "rusher": ("Sticky Boots", "Ultraspeed", "Reinforced Body", "Strapped"),
    "sniper": ("Crackshot", "Mounted", "Bandolier", "Grappling Hook"),
    "grenadier": ("Grenadier", "Air Support", "Bandolier", "Strapped"),
    "cautious": ("Salvage", "Medic", "Reinforced Vest", "Item Magnet"),
    "hunter": ("Dual Pistols", "Power Surge", "Bandolier", "Grappling Hook"),
    "recruit": ("Item Magnet", "Hard Shell", "Reinforced Body", "Parachute"),
}
UPGRADES = {"Reinforced Body", "Reinforced Vest", "Bandolier", "Field Training", "Lucky Soldier"}


def check_pair(runtime, override, styles):
    config = runtime / "baseq2/bots.json"
    config.write_text(json.dumps({
        "version": 1,
        "personalities": [{"name": "custom" + style, "base": style} for style in styles],
        "roster": [{"name": name, "color": color, "personality": "custom" + style, "skill": "match"}
                   for name, color, style in zip(("Ace", "Jack"), ("blue", "red"), styles)],
    }))
    log = runtime / "server.log"
    with sandbox_server(runtime, override, 90, log, 29961, 0x200 | 0x20, combat=True) as (server, reader, end):
        send(server, "sv bot_save", "sv bot_reload", "set bot_difficulty brutal",
             "set fraglimit 2", "set bot_fill 1")
        for _ in range(2):
            wait_for(server, reader, lambda line: line.startswith("bot_shop "), end)
            wait_for(server, reader, lambda line: line.startswith("------- server initialization ------"), end)

    saved = json.loads(config.read_text())
    assert [p.get("base") for p in saved["personalities"][-2:]] == list(styles)
    _, first, second, *_ = log.read_text().split("------- server initialization ------")
    for slot, style in zip((4, 3), styles):
        pattern = rf'bot_shop slot={slot} purchase="(.+?)"'
        buys = re.findall(pattern, first)
        later = re.findall(pattern, second)
        assert tuple(buys[:4]) == PLANS[style], (style, buys)
        assert later and set(buys[4:] + later) <= UPGRADES, (style, buys, later)
        print(style, "kept its kit and bought upgrades", later, flush=True)


def main():
    release = ROOT / "release"
    source = release / "baseq2/plastic-platoon.pk3"
    override, _, _ = fixture(source)
    with tempfile.TemporaryDirectory(prefix="pp-roster-") as directory:
        root = Path(directory)
        packs = root / "packs.ent"
        packs.write_text("".join(
            '{\n"classname" "item_sprue_pack"\n'
            f'"origin" "-2312 {y} -968"\n"count" "1800"\n' + '}\n'
            for y in (130, 480)))
        pack = root / "arena.pk3"
        package_fixture(source, pack, override, Path(__file__).with_name("sandbox_duel.ent"), packs)
        for left, right in zip(list(PLANS)[::2], list(PLANS)[1::2]):
            stage_runtime(root / left, release, pack)
            check_pair(root / left, override, (left, right))


if __name__ == "__main__":
    main()
