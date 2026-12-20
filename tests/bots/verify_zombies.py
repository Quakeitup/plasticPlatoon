#!/usr/bin/env python3
"""Check pack attacks, Climbing Claw, Tentacles and Wings on a live Play Room server."""

import argparse
import binascii
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zipfile

from verify_sandbox import ROOT, sandbox_server, send, stage_runtime, wait_for

# The states recorded by zombie_scenario.c use the IDs from shared.h.
GRAPPLE_SURVIVOR = 2
ZULT_WINGS = 4
OPEN_FLOOR = [(400, 0, 31), (600, 100, 25), (0, -450, 31), (600, -100, 25)]
UNDER_LIGHT = [(80, 0, 31), (80, 60, 31), (0, 80, 31), (-80, 80, 31)]


def run_scenario(release, port, scenario, humans, hunters, *, settings=(), timeout=30,
                 extras="", debug=False, seconds=25, rules=None, climb_pitch=None):
    """Return 100 ms samples and the server log. Setup never edits the release."""
    with tempfile.TemporaryDirectory(prefix="pp-zombies-") as tmp:
        runtime = Path(tmp)
        stage_runtime(runtime, release, release / "baseq2/plastic-platoon.pk3")
        base = runtime / "baseq2"
        (base / "game.so").rename(base / "game-real.so")
        subprocess.run([os.environ.get("CC", "cc"), "-shared", "-fPIC", "-std=c11",
                        "-D_DEFAULT_SOURCE", "-DDEDICATED_ONLY", '-DYQ2ARCH="test"',
                        '-DYQ2OSTYPE="test"', str(Path(__file__).with_name("zombie_scenario.c")),
                        "-ldl", "-lm", "-o", str(base / "game.so")], check=True)

        # Keep the full map, including its moving train, pickups and both pads.
        pack = "operation-toy-room.pk3"
        with zipfile.ZipFile(release / "baseq2" / pack) as source, zipfile.ZipFile(base / pack, "w") as output:
            bsp = source.read("maps/pp_playroom.bsp")
            assert bsp == (ROOT / "baseq2/maps/pp_playroom.bsp").read_bytes(), "Stale Play Room pack"
            offset, size = struct.unpack_from("<2i", bsp, 8)
            original = bsp[offset:offset + size - 1]
            override = f"maps/pp_playroom@{binascii.crc_hqx(original, 0xffff):04x}.ent"
            for name in source.namelist():
                if name != override:
                    output.writestr(name, source.read(name))
            output.writestr(override, original + b"\n" + extras.encode())

        players = [*humans, *hunters]
        (runtime / "scenario.txt").write_text(
            f"{len(humans)} {len(players)} {round(seconds * 10) * 100}\n" +
            "".join(f"{x} {y} {z}\n" for x, y, z in players) +
            (f"{climb_pitch}\n" if climb_pitch is not None else ""))
        config = [("sv_matchmode", 3), ("sv_zombie_count", len(hunters)), ("sv_spawn_protect", 0)]
        if rules:
            (base / "rulesets").mkdir(exist_ok=True)
            (base / "rulesets/ztest.json").write_text(json.dumps(rules))
            config.append(("sv_ruleset", "ztest"))
        (base / "autoexec.cfg").write_text("".join(
            f'set {key} "{value}"\n' for key, value in (*config, *settings)))
        output = runtime / "server.log"
        try:
            with sandbox_server(runtime, override, timeout, output, port, 0, combat=2,
                                map_name="pp_playroom", settings=(("maxclients", len(players) + 1),)) as server:
                process, reader, deadline = server
                send(process, *(f"addbot Test{i}" for i in range(len(players))))
                wait_for(process, reader, lambda line: line == "scenario done" or line.startswith("ERROR:"), deadline)
        except Exception:
            print(scenario, output.read_text()[-2500:])
            raise

        frames = []
        log = output.read_text()
        assert "scenario done" in log, (scenario, log[-1000:])
        fps = dict(settings).get("sv_fps")
        if fps:
            assert f"scenario fps={fps}\n" in log, "Server tick rate mismatch"
        if debug:
            print(log)
        for line in log.splitlines():
            if line.startswith("aircraft "):
                _, hp, x, y, z, occupied = line.split()
                frames[-1]["helicopter"] = dict(hp=int(hp), x=float(x), y=float(y), z=float(z),
                                                occupied=bool(int(occupied)))
            if not line.startswith("sample "):
                continue
            _, ms, index, slot, x, y, z, hp, vz, ground, hook, grapple, ult, mutations, attack, claw = line.split()
            if index == "0":
                frames.append(dict(time=int(ms) / 1000, humans=[], hunters=[]))
            group = "humans" if int(index) < len(humans) else "hunters"
            frames[-1][group].append(dict(slot=int(slot), x=float(x), y=float(y), z=float(z),
                                          hp=int(hp), vz=float(vz), ground=bool(int(ground)),
                                          hook=int(hook), grapple=bool(int(grapple)), ult=int(ult),
                                          mutations=int(mutations), attack=bool(int(attack)), claw=int(claw)))
        return frames, log


def check_pincer(release, port, fps):
    # Two survivors stand a few steps apart. Split around the front one
    # and get both claws in before a single hunter could swing twice.
    frames, log = run_scenario(release, port, "pincer", [(0, -450, 31), (0, -520, 31)],
                               [(-40, 60, 31), (40, 60, 31)], seconds=4,
                               settings=(("sv_fps", fps), ("bot_difficulty", "brutal")))
    victim = frames[0]["humans"][0]["slot"]
    hunters = {z["slot"] for z in frames[0]["hunters"]}
    hitters = re.findall(rf"bot_combat hit slot=(\d+) enemy={victim} mod=47 damage=45 ", log)
    assert {int(slot) for slot in hitters[:2]} == hunters, hitters
    assert any(f["hunters"][0]["x"] < -75 and f["hunters"][1]["x"] > 75
               for f in frames), "Hunters stayed in the same lane"
    damage = [f for f in frames if f["humans"][0]["hp"] < 100]
    assert any(f["humans"][0]["hp"] <= 10 and f["time"] - damage[0]["time"] < .4
               for f in damage), "Hunters arrived one at a time"
    assert frames[-1]["humans"][0]["hp"] <= 0 and frames[-1]["time"] < 3, frames[-1]
    print(f"Play Room {fps} Hz Brutal pincer, both hunters hit, infection in {frames[-1]['time']}s")


def check_player_claw(release, port, fps):
    # A 73-degree upward shot strikes the bottom of the light at z=992.
    # Tap Use once, then walk over the lip as the pull finishes.
    frames, _ = run_scenario(release, port, "player claw", [(-90, 0, 1091)], [(400, 0, 31)],
                             settings=(("sv_fps", fps),), seconds=8, climb_pitch=-73)
    player = frames[-1]["hunters"][0]
    assert not player["mutations"] and not player["grapple"], player
    assert player["ground"] and player["z"] >= 1089 and player["x"] < 143, player
    print(f"Play Room {fps} Hz player Climbing Claw reached the light from an underside shot")


def check_climbing_claw(release, port, fps, name, floor):
    frames, log = run_scenario(release, port, name, [(90, 0, 1091)], floor,
                               settings=(("sv_fps", fps),), seconds=18)
    victim = frames[0]["humans"][0]["slot"]
    kill = re.search(rf"bot_combat hit slot=(\d+) enemy={victim} mod=47 damage=\d+ kill=1 ", log)
    assert kill and "Zombies win the round!" in log, (name, frames[-1])
    assert min(f["humans"][0]["z"] for f in frames[:-1]) >= 1089, "Survivor left the light"
    assert all(not z["mutations"] and not z["ult"] for f in frames for z in f["hunters"])
    killer = [z for f in frames for z in f["hunters"] if z["slot"] == int(kill[1])]
    windup = [z for z in killer if z["claw"] < 0]
    assert len(windup) >= 9 and all(z["ground"] and not z["attack"] for z in windup), "Invalid windup"
    climb = [z for z in killer if z["grapple"]]
    assert climb and min(z["z"] for z in climb) < 450 and max(z["z"] for z in climb) > 1000, killer[-1]
    assert all(z["vz"] <= 251 and not z["attack"] for z in climb), "Invalid Climbing Claw ascent"
    assert 98 <= max(z["claw"] for z in climb) <= 100, "Missing ten-second cooldown"
    assert any(z["ground"] and z["z"] >= 1089 for z in killer), "No landing on the ceiling light"
    print(f"Play Room {fps} Hz Climbing Claw infection on the light from {name} in {frames[-1]['time']}s")


def check_claw_horde(release, port, fps, difficulty):
    # Half the horde starts in the shadow of the light and must move out
    # to find anchors. Lower melee damage gives those hunters time to join
    # the fight before the first arrivals finish the survivor.
    name = f"Play Room {fps} Hz {difficulty} horde"
    settings = (("sv_fps", fps), ("bot_difficulty", difficulty), ("sv_zombie_claws", 10))
    frames, log = run_scenario(release, port, name, [(90, 0, 1091)], OPEN_FLOOR + UNDER_LIGHT,
                               settings=settings, seconds=11)
    victim = frames[0]["humans"][0]["slot"]
    assert f"enemy={victim} difficulty={difficulty} weapon=zombie_claws " in log, name
    assert "Zombies win the round!" in log, (name, frames[-1])
    assert all(f["humans"][0]["z"] >= 1089 for f in frames[:-1]), "Survivor left the light"

    anchored, landed = set(), set()
    for frame in frames:
        for z in frame["hunters"]:
            assert not z["mutations"] and not z["ult"], (name, z)
            if frame["time"] <= 4 and z["grapple"] and z["claw"] > 0:
                anchored.add(z["slot"])
            if (z["slot"] in anchored and z["ground"] and 1089 <= z["z"] <= 1091
                    and z["x"] ** 2 + z["y"] ** 2 <= 170 ** 2):
                landed.add(z["slot"])
    hitters = {int(slot) for slot in re.findall(
        rf"bot_combat hit slot=(\d+) enemy={victim} mod=47 damage=10 kill=[01] ", log)}
    assert len(anchored) >= 7, (name, "anchored by 4s", anchored)
    assert len(landed) >= 4, (name, "landed on the light", landed)
    assert len(landed & hitters) >= 2, (name, "melee hits", landed, hitters)
    print(f"{name} anchored {len(anchored)}/8 by 4s, {len(landed)} landed, "
          f"{len(landed & hitters)} dealt damage, infection in {frames[-1]['time']}s")


def check_tentacles(release, port, fps):
    rules = {"mutations": {"tentacles": {"state": "forced"}}}
    settings = (("sv_fps", fps),)
    # The uninterrupted lane under the television is over 600 units long.
    # Check the victim moves on the line before the first claw can land.
    frames, log = run_scenario(release, port, "grab", [(1060, -308, 25)], [(1060, 308, 25)],
                               rules=rules, settings=settings, seconds=6)
    # First contact can fall between samples. Require two player widths
    # of movement before damage and four while still attached.
    start = frames[0]["humans"][0]["y"]
    pulled = [(f["humans"][0]["y"] - start, f["humans"][0]["hp"]) for f in frames
              if f["hunters"][0]["hook"] == GRAPPLE_SURVIVOR]
    assert any(d >= 64 and hp == 100 for d, hp in pulled), ("No pull before melee", pulled)
    assert any(d >= 128 for d, hp in pulled), ("Short tentacle pull", pulled)
    assert "Zombies win the round!" in log and " infected Test" in log, frames[-1]
    print(f"Play Room {fps} Hz tentacle pull and infection passed in {frames[-1]['time']}s")

    # Set back on the couch, the survivor is hidden by the lip. Only a
    # scenery anchor can lift this hunter from the floor to the cushions.
    frames, log = run_scenario(release, port + 1, "climb", [(-900, -125, 216)], [(-475, -125, 31)],
                               rules=rules, settings=settings, seconds=6)
    hunter = [f["hunters"][0] for f in frames]
    assert any(p["grapple"] and p["vz"] > 0 and p["z"] > 100 for p in hunter), "No scenery grapple"
    assert any(p["ground"] and p["x"] < -775 and p["z"] > 210 for p in hunter), "Missed couch"
    assert "Zombies win the round!" in log and " infected Test" in log, frames[-1]
    print(f"Play Room {fps} Hz tentacle climb and infection passed in {frames[-1]['time']}s")

    # At the edge of the same couch a hunter can see and reel in the survivor.
    frames, log = run_scenario(release, port + 2, "ledge", [(-776, -125, 216)], [(-450, -125, 31)],
                               rules=rules, settings=settings, seconds=6)
    assert any(f["hunters"][0]["hook"] == GRAPPLE_SURVIVOR and f["humans"][0]["x"] > -700
               and f["humans"][0]["z"] < 190 for f in frames), "No pull off couch"
    assert "Zombies win the round!" in log and " infected Test" in log, frames[-1]
    print(f"Play Room {fps} Hz ledge pull and infection passed in {frames[-1]['time']}s")

    # Upgrading must retain the full climb, even with short server frames.
    frames, log = run_scenario(release, port + 3, "tentacle ceiling climb", [(90, 0, 1091)],
                               UNDER_LIGHT, rules=rules, settings=settings, seconds=12)
    assert "Zombies win the round!" in log and " infected Test" in log, frames[-1]
    assert all(z["claw"] == 0 for f in frames for z in f["hunters"])
    assert any(z["grapple"] and z["vz"] > 300 and z["z"] > 900
               for f in frames for z in f["hunters"]), "No high-speed tentacle climb"
    assert any(z["ground"] and z["z"] >= 1089 for f in frames for z in f["hunters"])
    print(f"Play Room {fps} Hz Tentacles reached the ceiling light and infected in {frames[-1]['time']}s")


def check_wings(release, port, fps):
    # A second survivor stands closer. The pilot takes off and strafes.
    # Lunge and Tentacles are available, but holding Attack or grappling
    # the moving hull can get a flying zombie crushed.
    rules = {"mutations": {"tentacles": {"state": "forced"}, "lunge": {"state": "forced"}},
             "zombie_ultimates": {"wings": {"state": "forced"}, "spawn_charge": 100}}
    vehicle = '{\n"classname" "vehicle_plastic_helicopter"\n"origin" "500 500 45"\n}\n'
    frames, log = run_scenario(release, port, "intercept", [(400, 500, 31), (690, 110, 25)],
                               [(600, -125, 25)], rules=rules, settings=(("sv_fps", fps),),
                               extras=vehicle, seconds=12)
    hull = [f["helicopter"] for f in frames]
    assert hull[0]["hp"] == 450 and all(h["occupied"] for h in hull[:-1]), hull[-1]
    assert max(h["y"] for h in hull) - min(h["y"] for h in hull) > 100, "Pilot failed to strafe"
    assert all(f["humans"][1]["hp"] == 100 for f in frames), "Chased the ground target"
    assert all(f["hunters"][0]["hp"] > 0 for f in frames), "Hunter died during intercept"
    assert 'name="Wings"' in log and any(
        f["hunters"][0]["ult"] == ZULT_WINGS and f["hunters"][0]["z"] > 350 and
        f["helicopter"]["hp"] < prev["helicopter"]["hp"]
        for prev, f in zip(frames, frames[1:])), "No aerial Wings attack"
    assert hull[-1]["hp"] <= 0 and not hull[-1]["occupied"], frames[-1]
    print(f"Play Room {fps} Hz Wings destroyed a moving helicopter in {frames[-1]['time']}s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, default=ROOT / "release")
    parser.add_argument("--port", type=int, default=32700)
    args = parser.parse_args()
    for offset, rate in enumerate((10, 20, 40)):
        port = args.port + offset * 10
        check_pincer(args.release.resolve(), args.port + 30 + offset, rate)
        check_tentacles(args.release.resolve(), port, rate)
        check_wings(args.release.resolve(), port + 4, rate)
        check_player_claw(args.release.resolve(), port + 5, rate)
        check_climbing_claw(args.release.resolve(), port + 6, rate, "open floor", OPEN_FLOOR)
        check_climbing_claw(args.release.resolve(), port + 7, rate, "directly below", UNDER_LIGHT)
        check_claw_horde(args.release.resolve(), port + 8, rate, "hard")
        check_claw_horde(args.release.resolve(), port + 9, rate, "brutal")
