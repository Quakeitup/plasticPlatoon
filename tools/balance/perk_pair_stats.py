#!/usr/bin/env python3
"""Validate the paid perk-pair schedule and compare scores within each rotation."""
import argparse
from collections import Counter
from itertools import combinations
from pathlib import Path
from statistics import mean, median

from analyze import export, group_by
from perk_pair import ITEMS, PLANS, schedule, subset
from rotation_stats import COST, TRACKS, check, interval, validate

PHASES = {'all': range(1, 8), 'early': (1, 2), 'middle': (3, 4, 5), 'late': (6, 7)}

def summaries(rows, purchases):
    by_bot = group_by(purchases, 'seed', 'bot')
    for (plan,), games in group_by(rows, 'plan').items():
        times = []
        for key in group_by(games, 'seed', 'bot'):
            gear = [b for b in by_bot[key] if b['kind'] != 'upgrade']
            if gear and len(gear) == len(plan.split('+')):
                times.append(gear[-1]['cumulative_min'])
        tiers = [sum(r[k] for k in TRACKS) for r in games if r['round'] == 7]
        for phase, numbers in PHASES.items():
            sample = [r for r in games if r['round'] in numbers]
            total = lambda k: sum(g[k] for g in sample)
            yield dict(plan=plan, phase=phase, cost=sum(COST.get(x,0) for x in plan.split('+')),
                       bot_rounds=len(sample), wins=total('winner'),
                       score=round(total('score')/len(sample),3),
                       gain=round(total('delta_vs_bank')/len(sample),3),
                       kd=round(total('frags')/total('deaths'),3), uses=total('uses'),
                       complete=len(times) if times else '',
                       kit_min=round(median(times),3) if times else '',
                       final_tiers=round(mean(tiers),3))

def contrasts(rows):
    for phase, numbers in PHASES.items():
        sample = [r for r in rows if r['round'] in numbers]
        games = [{key: mean(r['score'] for r in records)
                  for (key,), records in group_by(series,'plan').items()}
                 for series in group_by(sample,'seed').values()]
        for a,b in combinations(dict.fromkeys(PLANS),2):
            yield dict(phase=phase,first=b,second=a,**interval([g[b]-g[a] for g in games]))
        for i, item in enumerate(ITEMS):
            # Add the item to the same four backgrounds, averaging within series.
            masks = [j for j in range(8) if not j & (1<<i)]
            diffs = [mean(g[subset(j | (1<<i))]-g[subset(j)] for j in masks) for g in games]
            yield dict(phase=phase,first=item,second='mean over four backgrounds',**interval(diffs))

def run(logs, output):
    data = [[],[],[],[]]
    for d in schedule():
        path = logs / 'playroom-pair-{seed}.log'.format(**d)
        for dst, src in zip(data, validate(path,d), strict=True):
            dst.extend(src)
    rows, buys, uses, kills = data
    first = group_by([r for r in rows if r['round']==1], 'bot')
    check(len(first)==12 and all(Counter(r['plan'] for r in g)==Counter(PLANS)
                                 for g in first.values()), 'unbalanced slots')
    output.mkdir(exist_ok=True,parents=True)
    for name, records in zip(('rounds','purchases','activations','weapons'), data):
        export(output,name,records)
    export(output,'summary',summaries(rows,buys))
    export(output,'contrasts',contrasts(rows))
    print(len(rows)//12, 'games,', sum(r['frags'] for r in rows), 'frags,',
          round(sum(r['seconds'] for r in rows)/43200,2), 'game hours,', len(buys), 'purchases')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs',type=Path)
    ap.add_argument('output',type=Path)
    args = ap.parse_args()
    run(args.logs,args.output)
