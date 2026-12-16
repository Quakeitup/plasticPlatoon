#!/usr/bin/env python3
"""Exercise a complete Tile Tide CTF run on a clean Linux dedicated server."""

import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from verify_sandbox import ROOT, send, stage_runtime, wait_for


def check_capture(release, fps, port, timeout):
    # Start with no learned graph. One unopposed green bot must find the lower
    # flag and physically bring it to the upper base before the match ends.
    with tempfile.TemporaryDirectory() as directory:
        runtime = Path(directory)
        stage_runtime(runtime, release, release / "baseq2/plastic-platoon.pk3")
        shutil.copy2(release / "baseq2/operation-tile-tide.pk3", runtime / "baseq2")
        cmd = [
            "stdbuf", "-oL", str(runtime / "q2ded"), "-portable", "-datadir", str(runtime),
            "+set", "ip", "127.0.0.1", "+set", "public", "0", "+set", "port", str(port),
            "+set", "deathmatch", "1", "+set", "maxclients", "2", "+set", "dmflags", "256",
            "+set", "sv_matchmode", "4", "+set", "sv_team_deathmatch", "1",
            "+set", "timelimit", "2", "+set", "fraglimit", "1", "+set", "sv_fps", str(fps),
            "+set", "timedemo", "1", "+set", "fixedtime", "100000", "+set", "bot_combat_debug", "1",
            "+map", "pp_tile_tide", "1",
        ]
        stolen = returning = False

        def check(line):
            nonlocal stolen, returning
            if line.endswith(" took the red flag!"):
                stolen = True
            elif stolen and "role=return " in line and "goal=1132 812 1112" in line:
                returning = True
            elif line.endswith(" captured for green!"):
                if not returning:
                    raise AssertionError("Capture without a return order to Tile Tide's upper base")
                return True
            elif "Timelimit hit" in line or "Playing Deathmatch" in line:
                raise AssertionError(f"No capture at {fps} Hz, stolen={stolen}, returning={returning}")
            return False

        log = runtime / "server.log"
        with log.open("w") as output, log.open() as reader:
            process = subprocess.Popen(cmd, cwd=runtime, stdin=subprocess.PIPE, stdout=output,
                                       stderr=subprocess.STDOUT)
            try:
                wait_for(process, reader, check, time.monotonic() + timeout)
            finally:
                if process.poll() is None:
                    try:
                        send(process, "quit")
                        process.wait(timeout=5)
                    except (BrokenPipeError, subprocess.TimeoutExpired):
                        process.kill()
                        process.wait()
                process.stdin.close()
        print(f"Tile Tide {fps} Hz passed. The bot stole the red flag and scored at the upper base.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, default=ROOT / "release")
    parser.add_argument("--port", type=int, default=32580)
    parser.add_argument("--timeout", type=float, default=60)
    args = parser.parse_args()
    for fps in (10, 40):
        check_capture(args.release.resolve(), fps, args.port, args.timeout)


if __name__ == "__main__":
    main()
