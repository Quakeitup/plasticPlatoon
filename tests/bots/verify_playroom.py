#!/usr/bin/env python3
"""Verify bot pickups and zombie pursuit across Play Room's stacked shelves."""

import argparse
import binascii
from pathlib import Path
import re
import struct
import tempfile
import zipfile

from verify_sandbox import ROOT, sandbox_server, send, stage_runtime, wait_for
from verify_zombies import run_scenario, ZULT_WINGS


MAP = "pp_playroom"
PACK = "operation-toy-room.pk3"


def fixture(source, output, spawn, destination):
    # Preserve the real brushes and pad settings. Offer just one destination
    # to make the choice of route independent of nearby guns and pickups.
    with zipfile.ZipFile(source) as original, zipfile.ZipFile(output, "w") as archive:
        bsp = original.read(f"maps/{MAP}.bsp")
        offset, size = struct.unpack_from("<2i", bsp, 8)
        data = bsp[offset:offset + size - 1]
        crc = binascii.crc_hqx(data, 0xffff)
        name = f"maps/{MAP}@{crc:04x}.ent"
        entities = [record for record in re.findall(r"\{[^{}]*\}", data.decode())
                    if '"worldspawn"' in record or '"trigger_push"' in record]
        entities += [f'{{\n"classname" "info_player_deathmatch"\n"origin" "{spawn}"\n}}',
                     f'{{\n"classname" "weapon_rocketlauncher"\n"origin" "{destination}"\n}}']
        for entry in original.namelist():
            if entry != name:
                archive.writestr(entry, original.read(entry))
        archive.writestr(name, "\n".join(entities) + "\n")
        return name


def check(release, port, pad, speed, spawn, destination):
    launches = 0

    def completed(line):
        nonlocal launches
        if line.startswith("bot_launch "):
            assert line.endswith(f"speed={speed}"), line
            launches += 1
            assert launches <= 2, f"Repeatedly bouncing on the {pad}"
        if line.startswith("bot_item "):
            assert "item=weapon_rocketlauncher" in line and launches, line
            return True
        return False

    with tempfile.TemporaryDirectory() as temp:
        runtime = Path(temp)
        stage_runtime(runtime, release, release / "baseq2/plastic-platoon.pk3")
        override = fixture(release / "baseq2" / PACK, runtime / "baseq2" / PACK, spawn, destination)
        with sandbox_server(runtime, override, 25, runtime / "server.log", port, 0,
                            combat=True, map_name=MAP) as (process, reader, deadline):
            send(process, "set bot_graph 0", "addbot Scout")
            wait_for(process, reader, completed, deadline)
        print(f"Toy Room {pad} launch and shelf pickup passed")


def check_horde(release, port, fps, name, survivor, pack, pad_speed, *, shop=False,
                difficulty="normal", min_climbers=0):
    # Test every holdout with starting gear. Repeat the high ones with
    # enough Sprues for Wings and leave the whole shop open.
    rules = None
    if shop:
        rules = {"economy": {"starting_sprues": 200, "earning_percent": 0},
                 "zombie_ultimates": {"spawn_charge": 100}}
    frames, log = run_scenario(release, port, name, [survivor], pack, seconds=15,
                               settings=(("sv_fps", fps), ("bot_difficulty", difficulty)), rules=rules)
    victim = frames[0]["humans"][0]["slot"]
    kill = re.search(rf"bot_combat hit slot=(\d+) enemy={victim} mod=47 damage=\d+ kill=1 ", log)
    assert kill and " infected Test" in log and "Zombies win the round!" in log, (name, frames[-1])
    killer = int(kill[1])
    # The survivor must still be holding the perch when the pack gets there.
    assert min(f["humans"][0]["z"] for f in frames[:-1]) >= survivor[2] - 6, name
    if shop:
        route = "Wings"
        assert f'bot_shop slot={killer} purchase="Wings" cost=200 balance=0' in log[:kill.start()], name
        assert any(z["slot"] == killer and z["ult"] == ZULT_WINGS and z["z"] > survivor[2] - 56
                   for f in frames for z in f["hunters"]), name
    else:
        assert "bot_shop slot=" not in log[:kill.start()] and "bot_ultimate slot=" not in log[:kill.start()], name
        assert all(not z["mutations"] and not z["ult"] for f in frames for z in f["hunters"])
        climbing = [z for f in frames for z in f["hunters"] if z["grapple"] and z["claw"] > 0]
        climbers = {z["slot"] for z in climbing}
        assert len(climbers) >= min_climbers, (name, difficulty, climbers)
        launched = set()
        if pad_speed:
            launched = {int(n) for n in re.findall(rf"bot_launch slot=(\d+) speed={pad_speed}\b", log[:kill.start()])}
            assert len(launched) >= (2 if pad_speed == 1100 else 1), (name, launched)
        # The pack can take both routes. Keep checking the pad launches
        # even if a hunter using the claw gets the last hit first.
        route = "jump pad" if killer in launched else "Climbing Claw"
        if killer not in launched:
            assert any(z["slot"] == killer and z["z"] > survivor[2] - 96 for z in climbing), name
        # A direct landing on the survivor also puts them in claw range.
        assert any(z["slot"] == killer and z["ground"] and
                   (abs(z["z"] - survivor[2]) < 6 or
                    (abs(z["z"] - survivor[2] - 56) < 6 and abs(z["x"] - survivor[0]) <= 32
                     and abs(z["y"] - survivor[1]) <= 32))
                   for f in frames for z in f["hunters"]), (name, "no landing")
    print(f"Play Room {fps} Hz {difficulty} {name} infection via {route} in {frames[-1]['time']}s")


def check_holdouts(release, port):
    floor = [(914, 640, 25), (875, 689, 25), (914, 750, 25), (910, 865, 25)]
    below = [(969, 460, 249), (965, 680, 419), (1066, 446, 249), (930, 520, 25)]
    south = [(870, 240, 25), (870, 325, 25), (930, 360, 25), (780, 360, 25)]
    west = [(-475, -125, 31), (-228, -217, 34), (-479, 341, 48), (-226, -39, 34)]
    cases = (
        ("rocket shelf from below", (988, 520, 759), below, 1100),
        ("lower bookcase", (965, 680, 419), floor, 1100),
        ("middle bookcase", (965, 648, 589), floor, 1100),
        ("TV shelf", (1006, 280, 292), floor, 1100),
        ("far couch via basket", (-866, 52, 215), west, 600),
        ("bookcase roof", (990, 505, 1105), floor, None),
        ("south sniper shelf", (987, -613, 419), south, None),
        ("TV roof", (1104, -7, 758), south, None),
    )
    for fps in (10, 40):
        for case in cases:
            check_horde(release, port, fps, *case)
            port += 1
            if case[-1] is None:
                check_horde(release, port, fps, *case, shop=True)
                port += 1
    # Eight hunters share the search budget and the same narrow landing.
    check_horde(release, port, 20, "deep bookcase", (1086, 467, 589), floor + below, 1100)
    # Both routes work. Better hunters should find more direct lines to
    # the rocket shelf while the nearest hunters still take the drum.
    for difficulty, count in (("hard", 3), ("brutal", 4)):
        port += 1
        check_horde(release, port, 40, "mixed rocket shelf", (988, 520, 759), floor + below,
                    1100, difficulty=difficulty, min_climbers=count)

    # The yellow lamp by the couch has a tilted top and a beveled lip.
    # Use actual nearby start spots, including two behind the shade.
    starts = [(-927, -327, 228), (-1090, 515, 38), (-1090, 871, 38), (-490, 905, 38),
              (-155, 961, 62), (-479, 341, 58), (-228, -217, 44), (191, 422, 44)]
    for fps in (10, 40):
        port += 1
        frames, log = run_scenario(release, port, "tilted lamp", [(-956, 680, 722)], starts,
                                   settings=(("sv_fps", fps), ("bot_difficulty", "brutal")), seconds=12)
        assert "Zombies win the round!" in log and " infected Test" in log
        assert all(f["humans"][0]["z"] > 700 for f in frames[:-1])
        anchored = {z["slot"] for f in frames for z in f["hunters"] if z["grapple"] and z["claw"] > 0}
        landed = {z["slot"] for f in frames for z in f["hunters"] if z["ground"] and
                  z["z"] > 685 and abs(z["x"] + 956) < 120 and abs(z["y"] - 680) < 110}
        assert len(anchored) >= 6 and len(landed & anchored) >= 2, (fps, anchored, landed)
        print(f"Play Room {fps} Hz tilted lamp, {len(anchored)}/8 anchored, {len(landed)} landed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, default=ROOT / "release")
    parser.add_argument("--port", type=int, default=32650)
    args = parser.parse_args()
    check(args.release.resolve(), args.port, "drum", 1100, "1066 446 252", "986 514 754")
    check(args.release.resolve(), args.port + 1, "ball", 600, "-915 -550 220", "-916 -410 290")
    check_holdouts(args.release.resolve(), args.port + 2)
