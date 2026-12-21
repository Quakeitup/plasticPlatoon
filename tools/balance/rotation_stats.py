#!/usr/bin/env python3
"""Check a complete Playroom rotation and export matched score differences."""
import argparse
from collections import Counter
from itertools import combinations
import json
from math import sqrt
from pathlib import Path
import random
from statistics import mean, median, stdev

from analyze import export, group_by, read_series
from rotate import KITS, LOBBIES, design
from run import TRACKS, ULTS

NAMES = {v: k for k, v in KITS.items()}
ORIGINAL_COST = dict(zip(('item_magnet parachute salvage sticky_boots strapped sprue_spree grappling_hook '
                 'crackshot grenadier dual_pistols').split() + ULTS,
                [50,75,125,150,175,200,250,300,400,500,25,50,100,150,200,300,400,500,750,1000],
                strict=True))
COST = dict(ORIGINAL_COST, mounted=200, battle_tank=600)
TIER_PRICES = (50, 100, 250, 500, 1000)
SOURCES = {name: 'attack' if name in ('Hunter', 'Sniper', 'Grenadier') else
           'combo' if name in ('Combined', 'Economy') else 'support' for name in KITS}

def check(ok, detail):
    if not ok:
        raise ValueError(detail)

def validate(path, trial, *, prices=None, catalog=COST):
    with path.open() as log:
        meta = json.loads(log.readline().removeprefix('FFA meta '))
    mode, plans = trial['rotation']
    for key in ('arena','suite','seed','rounds','fps','nav','skill'):
        check(meta[key] == trial[key], (path,key))
    check(meta['plans'] == plans and meta['mode'] == mode and meta['prices'] == (prices or {}), path)
    costs = catalog.copy()
    for offers in meta['prices'].values():
        for item, changes in offers.items():
            costs[item] = changes['cost']
    check(meta['personality'] == 'regular' and meta['variation'] == 0, path)
    check(random.Random(meta['seed']).randrange(1000000) == meta['skip'], path)
    rows, buys, uses, weapons = read_series(path)
    bought = group_by(buys, 'bot')
    for (bot,), series in group_by(rows, 'bot').items():
        plan = series[0]['plan']
        target = set(plan.split('+')) if plan not in ('bank','upgrades') else set()
        active = set(target) if mode == 'grant' else set()
        early = 0
        for r in series:
            check(set(filter(None, r['opening_kit'].split('+'))) == active, r)
            for b in bought[bot,]:
                if b['round'] != r['round']:
                    continue
                check(mode == 'paid' and plan != 'bank', b)
                if b['kind'] == 'upgrade':
                    check(b['item'] in TRACKS and b['cost'] == TIER_PRICES[b['tier']-1], b)
                    if active != target:
                        early += 1
                        check(early <= 1, b)
                else:
                    check(b['item'] in target - active and b['cost'] == costs[b['item']], b)
                    active.add(b['item'])
            check(set(filter(None, r['closing_kit'].split('+'))) == active, r)
    for use in uses:
        check(use['item'] in use['plan'].split('+'), use)
    return rows, buys, uses, weapons

def interval(values):
    # One independent server per rotation. Seven paid rounds count as one cluster.
    check(len(values) == 12, values)
    ratio = 2.200985 * stdev(values) / sqrt(12)
    m = mean(values)
    return dict(delta=round(m,3), low=round(m-ratio,3), high=round(m+ratio,3),
                ahead=sum(x > 1e-9 for x in values), tied=sum(abs(x) < 1e-9 for x in values))

def summarize(rows):
    for (suite, plan), group in group_by(rows,'suite','plan').items():
        for phase, sample in [('all', group)] + ([
            ('rounds 1-2', [r for r in group if r['round'] <= 2]),
            ('rounds 3-5', [r for r in group if 3 <= r['round'] <= 5]),
            ('rounds 6-7', [r for r in group if r['round'] >= 6])
        ] if suite == 'paid' else []):
            differences = [mean(r['delta_vs_bank'] for r in series)
                           for series in group_by(sample, 'seed').values()]
            total = lambda field: sum(r[field] for r in sample)
            yield dict(suite=suite, plan=plan, name=NAMES.get(plan,''), phase=phase,
                       price=sum(COST.get(i,0) for i in plan.split('+')), bot_rounds=len(sample),
                       score=round(total('score')/len(sample),3), **interval(differences),
                       frags=total('frags'), deaths=total('deaths'),
                       kd=round(total('frags')/total('deaths'),3),
                       wins=total('winner'), uses=total('uses'),
                       earned=round(total('earned')/len(sample),2),
                       tiers=round(sum(total(k) for k in TRACKS)/len(sample),2))

def scores(rows):
    # The only duplicated treatment in a server is the unmodified control.
    # Average its bots together before any matching.
    return {suite: [{p:mean(r['score'] for r in sample)
                     for (p,),sample in group_by(group,'plan').items()}
                    for group in group_by(data,'seed').values()]
            for (suite,),data in group_by(rows,'suite').items()}

def contrasts(rows):
    panels = scores(rows)
    for suite, games in panels.items():
        for a,b in combinations(games[0], 2):
            yield dict(suite=suite, first=a, second=b, **interval([g[a]-g[b] for g in games]))

def split_effects(rows):
    panels = scores(rows)
    for name, full in KITS.items():
        pair,ult = full.rsplit('+',1)
        suite = SOURCES[name]
        for effect, a, b in [('perks alone',pair,'bank'), ('ult alone',ult,'bank'),
                             ('full vs control',full,'bank'), ('add ult',full,pair),
                             ('add both perks',full,ult)]:
            yield dict(suite=suite,name=name,effect=effect,first=a,second=b,
                       **interval([g[a]-g[b] for g in panels[suite]]))
    # All eight subsets of the three items, facing the same opponents.
    gamekeys = KITS['Combined'].split('+')
    def subset(bits):
        return '+'.join(k for i,k in enumerate(gamekeys) if (1<<i) & bits) or 'bank'
    for i,key in enumerate(gamekeys):
        effects = [mean(g[subset(j | (1<<i))] - g[subset(j)] for j in range(8) if not j & (1<<i))
                   for g in panels['combo']]
        yield dict(suite='combo',name='Combined',effect='average contribution',
                   first=key,second='four matched backgrounds',**interval(effects))

def paid_progress(rows, buys):
    purchases = group_by(buys, 'seed','bot')
    for (plan,),group in group_by([r for r in rows if r['suite']=='paid'],'plan').items():
        if plan == 'bank': continue
        timings = []
        ends = []
        for key, series in group_by(group,'seed','bot').items():
            gear = [b for b in purchases[key] if b['kind'] != 'upgrade']
            ends.append(series[-1])
            if len(gear) == 3: timings.append(gear[-1])
        ult = [b for b in buys if b['plan']==plan and b['kind']=='ultimate']
        def typical(sample,field):
            return round(median(r[field] for r in sample),3) if sample else ''
        yield dict(name=NAMES[plan],plan=plan,ultimate_buyers=len(ult),
                   ult_min=typical(ult,'cumulative_min'), complete=len(timings),
                   kit_min=typical(timings,'cumulative_min'),kit_round=typical(timings,'round'),
                   opening_round7=sum(len(r['opening_kit'].split('+'))==3 for r in ends),
                   final_tiers=round(mean(sum(r[k] for k in TRACKS) for r in ends),2),
                   final_wallet=round(mean(r['closing_sprues'] for r in ends),2))

def analyze(logs, output):
    data = [[],[],[],[]]
    files = set(logs.glob('*.log'))
    for trial in design():
        path = logs / "playroom-{suite}-{seed}.log".format(**trial)
        files.remove(path)
        for group,records in zip(data,validate(path,trial),strict=True):
            group.extend(records)
    check(not files, files)
    rows,buys,uses,weapons = data
    for suite,lineup in LOBBIES.items():
        first = [r for r in rows if r['suite']==suite and r['round']==1]
        slots = group_by(first,'bot')
        check(len(slots)==12 and all(Counter(r['plan'] for r in g)==Counter(lineup)
                                     for g in slots.values()), suite)
    output.mkdir(parents=True, exist_ok=True)
    for name, records in zip(('rounds','purchases','activations','weapons'),data):
        export(output,name,records)
    export(output,'summary',summarize(rows))
    export(output,'contrasts',contrasts(rows))
    export(output,'components',split_effects(rows))
    export(output,'progression',paid_progress(rows,buys))
    print(len(rows)//12,'matches,',sum(r['frags'] for r in rows),'frags,',
          round(sum(r['seconds'] for r in rows)/43200,2),'game hours,',
          len(uses),'ultimate uses,',len(buys),'purchases')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs', type=Path)
    ap.add_argument('output', type=Path)
    args = ap.parse_args()
    analyze(args.logs,args.output)
