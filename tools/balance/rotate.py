#!/usr/bin/env python3
"""Cross every Playroom loadout over all twelve slots on identical regular bots."""
import argparse
import concurrent.futures
from pathlib import Path
import random
import tempfile

from run import PERKS, ULTS, build, play

KITS = {
    'Hunter': 'dual_pistols+grappling_hook+power_surge',
    'Sniper': 'crackshot+grappling_hook+mounted',
    'Grenadier': 'grenadier+strapped+air_support',
    'Rusher': 'sticky_boots+strapped+ultraspeed',
    'Recruit': 'item_magnet+parachute+hard_shell',
    'Cautious': 'salvage+item_magnet+medic',
    'Combined': 'dual_pistols+grenadier+mounted',
    'Economy': 'sprue_spree+item_magnet+helicopter',
}

def split_kits(names):
    plans = []
    for name in names:
        pair, ult = KITS[name].rsplit('+', 1)
        plans.extend([pair, ult, KITS[name], 'bank'])
    return plans

DUO = 'dual_pistols+grenadier'
BASE = list(KITS.values()) + ['bank'] * 4
LOBBIES = {
    'paid': BASE,
    'kits': BASE,
    'perks': PERKS + ['bank'] * 2,
    'ults': ULTS + ['bank'] * 2,
    'attack': split_kits(['Hunter', 'Sniper', 'Grenadier']),
    'support': split_kits(['Rusher', 'Recruit', 'Cautious']),
    'combo': ['dual_pistols', 'grenadier', DUO, 'bank', 'mounted',
              'dual_pistols+mounted', 'grenadier+mounted', KITS['Combined'],
              'sprue_spree+item_magnet', 'helicopter', KITS['Economy'], 'bank'],
}

def design():
    # Randomize rows, columns, and labels of a cyclic Latin square.
    for index, (suite, lineup) in enumerate(LOBBIES.items(), 1):
        seed = 7000 + 100 * index
        rng = random.Random(seed)
        plans = lineup.copy()
        rng.shuffle(plans)
        slots = rng.sample(range(12), 12)
        for i, offset in enumerate(rng.sample(range(12), 12)):
            row = [plans[(j+offset) % 12] for j in slots]
            paid = suite == 'paid'
            yield dict(arena='playroom', suite=suite, seed=seed+i, rounds=7 if paid else 1,
                       fps=40, nav=1, skill='brutal', rotation=('paid' if paid else 'grant', row))

def run(base, logs, jobs):
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        tasks = [pool.submit(play, base, logs, **trial) for trial in design()]
        for task in tasks:
            task.result()

if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs', type=Path)
    ap.add_argument('--jobs', type=int, default=4)
    args = ap.parse_args()
    args.logs.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(prefix='pp-rotation-') as tmp:
        run(build(Path(tmp), rotation=True), args.logs, args.jobs)
