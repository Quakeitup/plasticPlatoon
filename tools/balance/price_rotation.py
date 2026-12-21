#!/usr/bin/env python3
"""Rerun the paid rotation and compare two ultimate prices on matched perks."""
import argparse
import concurrent.futures
from pathlib import Path
import random
import tempfile
from zipfile import ZipFile

from rotate import KITS, design
from run import build, play

PRICES = {'ultimates': {'mounted': {'cost': 200}, 'battle_tank': {'cost': 600}}}
PAIRS = [KITS[key].rsplit('+',1)[0] for key in ('Combined','Sniper','Economy')]
ULTS = ('mounted', 'battle_tank', 'helicopter')
VEHICLES = [pair+'+'+ult for pair in PAIRS for ult in ULTS] + ['bank']*3

def schedule():
    rng = random.Random(7800)
    plans = rng.sample(VEHICLES, 12)
    slots = rng.sample(range(12), 12)
    paid = [d for d in design() if d['suite']=='paid']
    for i, offset in enumerate(rng.sample(range(12),12)):
        row = [plans[(j+offset) % 12] for j in slots]
        extra = dict(paid[i],suite='vehicles',seed=7800+i,rotation=('paid',row))
        yield paid[i], True
        # Alternate the ordering of the two prices across the experiment.
        yield extra, bool(i%2)
        yield extra, not bool(i%2)

def run(base, output, jobs, archive):
    # Reuse the previous paid controls. Their settings, slots, prices and
    # carryover are checked alongside the fresh runs in the analyzer.
    with ZipFile(archive) as z:
        for trial in design():
            if trial['suite']=='paid':
                name='playroom-paid-{seed}.log'.format(**trial)
                with (output/name).open('xb') as f:
                    f.write(z.read('logs/'+name))
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        tasks = [pool.submit(play,base,output,**trial,reprice=changed,trial_prices=PRICES)
                 for trial,changed in schedule()]
        for task in concurrent.futures.as_completed(tasks):
            task.result()

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs',type=Path)
    ap.add_argument('archive',type=Path,help='Prior rotation evidence.zip')
    ap.add_argument('--jobs',type=int,default=5)
    args=ap.parse_args()
    args.logs.mkdir(parents=True,exist_ok=False)
    with tempfile.TemporaryDirectory(prefix='pp-prices-') as temp:
        run(build(Path(temp),rotation=True,original_ultimates=True),args.logs,args.jobs,args.archive)
