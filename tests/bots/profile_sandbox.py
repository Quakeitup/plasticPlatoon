#!/usr/bin/env python3
"""Measure real-time dedicated server ticks on the packaged Sandbox BSP."""

import argparse
import json
import math
from pathlib import Path
import re
import tempfile

from verify_sandbox import ROOT, fixture, sandbox_server, send, stage_runtime, wait_for


def number_fields(line):
    return {key: int(value) for key, value in re.findall(r"(\w+)=(-?\d+)", line)}


def summarize(samples):
    def timing(field):
        values = sorted(sample[field] for sample in samples)
        return {"p50": values[math.ceil(len(values) * 0.50) - 1],
                "p99": values[math.ceil(len(values) * 0.99) - 1], "max": values[-1]}

    alive = sum(sample.get("alive", 0) for sample in samples)
    stationary = sum(sample.get("stationary", 0) for sample in samples)
    return {
        "ticks": len(samples),
        "server_us": timing("server_us"),
        "planner_us": timing("planner_us"),
        "tick_interval_us": timing("interval_us"),
        "over_100ms": sum(sample["server_us"] > 100_000 for sample in samples),
        "waiting_bots_mean": round(sum(sample.get("waiting", 0) for sample in samples) / len(samples), 2),
        "stationary_bots_mean": round(stationary / len(samples), 2) if "stationary" in samples[0] else None,
        "stationary_percent": round(100 * stationary / alive, 1) if alive else None,
        "stationary_combat_ticks": sum(sample.get("station_combat", 0) for sample in samples),
        "stationary_hold_ticks": sum(sample.get("station_hold", 0) for sample in samples),
        "stationary_after_one_second_ticks": sum(sample.get("prolonged", 0) for sample in samples),
        "patrol_routes": sum(sample.get("patrols", 0) for sample in samples),
        "jump_exits": sum(sample.get("jump_exits", 0) for sample in samples),
        "waiting_loops": sum(sample.get("wait_loops", 0) for sample in samples),
        "lookahead_slices": sum(sample.get("lookahead", 0) for sample in samples),
        "joined_routes": sum(sample.get("joined", 0) for sample in samples),
        "queued_approaches": sum(sample.get("approach", 0) for sample in samples),
        "direct_routes": sum(sample.get("direct", 0) for sample in samples),
        "partial_routes": sum(sample.get("partial", 0) for sample in samples),
        "deferred_goals": sum(sample.get("deferred", 0) for sample in samples),
        "graph_routes": samples[-1].get("graph_routes", 0),
        "graph_hops": samples[-1].get("hops", 0),
        "graph_hop_failures": samples[-1].get("hop_fails", 0),
        "escapes_attempted": samples[-1].get("escapes", 0),
        "escapes_completed": samples[-1].get("escaped", 0),
        "escapes_failed": samples[-1].get("escape_failed", 0),
    }


def sample_match(runtime, override, output, count, ticks):
    pending = None
    samples = []

    def completed(line):
        nonlocal pending
        if line.startswith("bot_profile bots "):
            pending = number_fields(line)
        elif line.startswith("bot_profile server ") and pending is not None:
            # Bot stats precede the matching server record. Several physics
            # ticks can share one game frame, so frame numbers are not 1:1.
            if pending["active"] == count:
                server = number_fields(line)
                samples.append(dict(pending, server_frame=server["frame"],
                                    server_us=server["work_us"], game_us=server["game_us"],
                                    interval_us=server["interval_us"],
                                    planner_us=pending["search_us"] + pending["rebuild_us"]))
            pending = None
        return len(samples) == ticks

    with sandbox_server(runtime, override, ticks * 0.35 + 20, output / f"bots-{count}.log",
                        32212 + count, 0, profile=True) as (process, reader, deadline):
        if count:
            send(process, *(f"addbot Profile{i + 1}" for i in range(count)))
        wait_for(process, reader, completed, deadline)
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, default=ROOT / "release")
    parser.add_argument("--counts", type=int, nargs="+", default=[0, 2, 4, 8])
    parser.add_argument("--ticks", type=int, default=200)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.ticks < 1 or any(count < 0 or count > 8 for count in args.counts):
        parser.error("use positive ticks and bot counts from zero through eight")

    pack = args.release / "baseq2/plastic-platoon.pk3"
    override, _, _ = fixture(pack)
    args.output.mkdir(parents=True, exist_ok=True)
    report = {}
    with tempfile.TemporaryDirectory(prefix="pp-bot-profile-") as directory:
        runtime = Path(directory)
        stage_runtime(runtime, args.release, pack)
        for count in args.counts:
            samples = sample_match(runtime, override, args.output, count, args.ticks)
            (args.output / f"bots-{count}.json").write_text(json.dumps(samples) + "\n")
            result = summarize(samples)
            report[count] = result
            movement = f"stationary {result['stationary_percent']}%, " if result["stationary_percent"] is not None else ""
            print(f"{count} bots: server p99 {result['server_us']['p99'] / 1000:.1f} ms, "
                  f"peak {result['server_us']['max'] / 1000:.1f} ms, "
                  f"{movement}{result['escapes_completed']}/{result['escapes_attempted']} escapes completed",
                  flush=True)
    (args.output / "summary.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
