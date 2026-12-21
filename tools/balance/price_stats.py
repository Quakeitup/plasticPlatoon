#!/usr/bin/env python3
"""Validate Playroom price rotations and aggregate by matched seven-round servers."""
import argparse
from collections import Counter
from pathlib import Path
from statistics import mean, median

from analyze import export, group_by
from price_rotation import PRICES, ULTS, VEHICLES, schedule
from rotate import BASE, design
from rotation_stats import ORIGINAL_COST as COST, TRACKS, check, interval, validate

PHASES = {'all': range(1,8), 'early': (1,2), 'middle': (3,4,5), 'late': (6,7)}
LEVELS = ('standard','trial')

def trials():
    yield from ((d,False) for d in design() if d['suite']=='paid')
    yield from schedule()

def trial_path(logs, trial, changed):
    suffix = '-trial' if changed else ''
    return logs / ('playroom-{suite}-{seed}'.format(**trial) + suffix + '.log')

def load(logs):
    files = set(logs.glob('*.log'))
    data = [[],[],[],[]]
    for d, changed in trials():
        path = trial_path(logs,d,changed)
        files.remove(path)
        records = validate(path,d,prices=PRICES if changed else None,catalog=COST)
        for dst, src in zip(data, records, strict=True):
            dst.extend(src)
    check(not files, files)
    for (suite,price), rows in group_by(data[0],'suite','prices').items():
        openers = group_by([r for r in rows if r['round']==1],'bot')
        expected = Counter(BASE if suite=='paid' else VEHICLES)
        check(len(openers)==12 and all(Counter(r['plan'] for r in bots)==expected
                                       for bots in openers.values()), (suite,price))
    return data

def milestones(rows, buys):
    keys = ('suite','prices','seed','bot')
    orders = group_by(buys,*keys)
    for k, games in group_by(rows,*keys).items():
        first = games[0]
        if first['plan']=='bank':
            continue
        gear = [b for b in orders[k] if b['kind']!='upgrade']
        ult = next((b for b in gear if b['kind']=='ultimate'),{})
        last = gear[-1] if len(gear)==3 else {}
        pair, name = first['plan'].rsplit('+',1)
        price = PRICES['ultimates'].get(name,{}).get('cost',COST[name]) if k[1]=='trial' else COST[name]
        yield dict(zip(keys,k), plan=first['plan'], perks=pair, ultimate=name, price=price,
                   bought_min=ult.get('cumulative_min',''), bought_round=ult.get('round',''),
                   before_perks=int(bool(ult) and gear[0]==ult),
                   complete_min=last.get('cumulative_min',''), complete_round=last.get('round',''),
                   ready_r2=int(name in games[1]['opening_kit'].split('+')),
                   ready_r4=int(name in games[3]['opening_kit'].split('+')),
                   full_r7=int(len(games[-1]['opening_kit'].split('+'))==3),
                   tiers=sum(games[-1][track] for track in TRACKS),
                   earned=sum(r['earned'] for r in games), spent=sum(r['spent'] for r in games),
                   uses=sum(r['uses'] for r in games))

def bucket(records):
    # Each vehicle group has one buyer on each of three perk pairs per server.
    for (suite,plan), group in group_by(records,'suite','plan').items():
        yield suite,plan,group
    shopping = [r for r in records if r['suite']=='vehicles' and r['plan']!='bank']
    if not shopping:
        return
    for ult in ULTS:
        yield 'vehicles',ult,[r for r in shopping if r['plan'].endswith('+'+ult)]

def typical(data,field):
    v = [r[field] for r in data if r[field]!='']
    return round(median(v),3) if v else ''

def progression(marks):
    for suite, plan, group in bucket(marks):
        for (prices,),data in group_by(group,'prices').items():
            total = lambda field: sum(r[field] for r in data)
            yield dict(suite=suite,plan=plan,prices=prices,n=len(data),
                       ult_price=data[0]['price'],buyers=sum(r['bought_min']!='' for r in data),
                       ult_min=typical(data,'bought_min'), ult_round=typical(data,'bought_round'),
                       before_perks=total('before_perks'),ready_r2=total('ready_r2'),ready_r4=total('ready_r4'),
                       complete=sum(r['complete_min']!='' for r in data),
                       kit_min=typical(data,'complete_min'),full_r7=total('full_r7'),
                       tiers=round(total('tiers')/len(data),3),
                       earnings=round(total('earned')/len(data),2),uses=total('uses'))

def compare(rows):
    for suite,plan,group in bucket(rows):
        for phase, rounds in PHASES.items():
            sample = [r for r in group if r['round'] in rounds]
            out = dict(suite=suite,plan=plan,phase=phase)
            paired = group_by(sample,'seed','prices')
            # Match within the same slot, seed and pricing comparison. Average
            # slots and rounds first, so the sample is always 12 servers per arm.
            seeds = sorted(set(r['seed'] for r in group))
            for key in ('score','delta_vs_bank'):
                def change(seed):
                    old,new = [paired[seed,price] for price in LEVELS]
                    check([(r['bot'],r['round']) for r in old]==[(r['bot'],r['round']) for r in new],seed)
                    return mean(r[key] for r in new)-mean(r[key] for r in old)
                for field,x in interval([change(seed) for seed in seeds]).items():
                    out[key+'_'+field] = x
            for (version,),data in group_by(sample,'prices').items():
                total = lambda key: sum(r[key] for r in data)
                metrics = dict(score=round(total('score')/len(data),3),
                               gain=round(total('delta_vs_bank')/len(data),3),wins=total('winner'),
                               kd=round(total('frags')/total('deaths'),3), uses=total('uses'),
                               frags=total('frags'),deaths=total('deaths'),
                               points_per_min=round(60*total('score')/total('seconds'),3))
                out.update({version+'_'+k:v for k,v in metrics.items()})
            yield out

def run(logs, output):
    rows,buys,uses,kills = load(logs)
    marks = list(milestones(rows,buys))
    output.mkdir(parents=True,exist_ok=True)
    for name,records in [('rounds',rows), ('purchases',buys), ('activations',uses), ('weapons',kills),
                         ('shoppers',marks), ('progression',progression(marks)), ('comparison',compare(rows))]:
        export(output,name,records)
    for (suite,prices),sample in sorted(group_by(rows,'suite','prices').items()):
        print(suite,prices,len(sample)//12,'rounds',sum(r['frags'] for r in sample),'frags',
              sum(r['winner'] for r in sample),'wins',round(sum(r['seconds'] for r in sample)/43200,3),'hours')

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs',type=Path)
    ap.add_argument('output',type=Path)
    args=ap.parse_args()
    run(args.logs,args.output)
