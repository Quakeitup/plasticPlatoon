#!/usr/bin/env python3
"""Compare all paid subsets of Dual Pistols, Grenadier and Mounted on Playroom."""
import argparse
import concurrent.futures
from pathlib import Path
import random
import tempfile

from rotate import KITS
from run import build, play

ITEMS = KITS['Combined'].split('+')

def subset(mask):
    return '+'.join(k for i,k in enumerate(ITEMS) if (1 << i) & mask) or 'upgrades'

PLANS = [subset(i) for i in range(8)] + [KITS['Sniper'], KITS['Economy'], 'bank', 'bank']

def schedule():
    rng = random.Random(7900)
    plans = rng.sample(PLANS,12)
    columns = rng.sample(range(12),12)
    for i, offset in enumerate(rng.sample(range(12),12)):
        lineup = [plans[(j + offset) % 12] for j in columns]
        yield dict(arena='playroom',suite='pair',rounds=7,seed=7900+i,fps=40,
                   nav=1,skill='brutal',rotation=('paid',lineup))

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs',type=Path)
    ap.add_argument('--jobs',type=int,default=5)
    args=ap.parse_args()
    args.logs.mkdir(parents=True,exist_ok=False)
    with tempfile.TemporaryDirectory(prefix='pp-pair-') as tmp:
        base=build(Path(tmp),rotation=True)
        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            tasks=[pool.submit(play,base,args.logs,**d) for d in schedule()]
            for task in concurrent.futures.as_completed(tasks):
                task.result()
