"""Reconcile both Playroom samples and export paired comparisons.

Run after analyze.py with the new log directory as the only argument.
The original data lives in ../ffa-balance/evidence.zip.
"""
from collections import Counter, defaultdict
from pathlib import Path
from statistics import mean, median
from zipfile import ZipFile
from tempfile import TemporaryDirectory
import csv
import json
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / 'tools/balance'))
from analyze import read_series, milestones, TRACKS, PERKS, ULTS, export, group_by

PAIR = {'dual_pistols', 'grenadier'}
TRIO = 'dual_pistols+grenadier+mounted'
SUITES = dict(stock=26, perks=18, ults=22, tracks=22, check=9, builds=10)
PRICES = [50,75,125,150,175,200,250,300,400,500]
NEW = 'item_magnet parachute salvage sticky_boots strapped sprue_spree grappling_hook crackshot grenadier dual_pistols'.split()
COSTS = dict(original=dict(zip(PERKS, PRICES)), revised=dict(zip(NEW, PRICES)))
for prices in COSTS.values():
    prices.update(zip(ULTS, [25,50,100,150,200,300,400,500,750,1000]))

def summary(folder, version):
    rows, buys, uses, kills = [], [], [], []
    for f in sorted(folder.glob('playroom-*.log')):
        if '-trial' in f.name:
            continue
        r, b, u, k = read_series(f)
        rows.extend(r)
        buys.extend(b)
        uses.extend(u)
        kills.extend(k)
    assert all(r['arena']=='playroom' and r['prices']=='standard' for r in rows)
    assert Counter(r['suite'] for r in rows)=={s:n*12 for s,n in SUITES.items()}
    assert len(group_by(rows, 'suite','seed','round'))==107
    assert all(b['cost']==(COSTS[version][b['item']] if b['kind']!='upgrade'
               else [50,100,250,500,1000][b['tier']-1]) for b in buys)
    print(version, len(rows),'bot-rounds,',sum(r['frags'] for r in rows),'frags,',
          len(buys),'purchases,',len(uses),'uses,', round(sum(r['seconds'] for r in rows)/43200,2),'hours')
    return rows,buys,uses,kills

def progress(data):
    rows,buys,_,_=data
    stock=[r for r in rows if r['suite']=='stock']
    payments=[r for r in buys if r['suite']=='stock']
    result={}
    for (number,),group in sorted(group_by(stock,'round').items()):
        paid=[r for r in payments if r['round']==number]
        kits=[set(r['closing_kit'].split('+')) for r in group]
        levels=[sum(r[t] for t in TRACKS) for r in group]
        result[number]=dict(minutes=group[0]['cumulative_min'],duration_sec=group[0]['seconds'],
            mean_tiers=round(mean(levels),2), min_tiers=min(levels),max_tiers=max(levels),
            tier_v=sum(any(r[t]==5 for t in TRACKS) for r in group),
            two_perks=sum(len(k.intersection(PERKS))==2 for k in kits),
            dual_pistols=sum('dual_pistols' in k for k in kits),grenadier=sum('grenadier' in k for k in kits),
            pair=sum(PAIR<=k for k in kits),helicopter=sum('helicopter' in k for k in kits),
            distinct_kits=len(set(r['closing_kit'] for r in group)),
            mean_income=round(mean(r['earned'] for r in group),1),
            tiers_bought=sum(r['kind']=='upgrade' for r in paid),
            perk_spend=sum(r['cost'] for r in paid if r['kind']=='perk'),
            ult_spend=sum(r['cost'] for r in paid if r['kind']=='ultimate'),
            upgrade_spend=sum(r['cost'] for r in paid if r['kind']=='upgrade'))
    return result

def pair_window(data, version):
    rows = [r for r in data[0] if r['suite']=='stock']
    for (number,), group in sorted(group_by(rows,'round').items()):
        with_pair = [r for r in group if PAIR <= set(r['opening_kit'].split('+'))]
        without_pair = [r for r in group if r not in with_pair]
        if not with_pair or not without_pair:
            continue
        result = dict(version=version, round=number)
        for name, bots in [('with_pair',with_pair), ('without_pair',without_pair)]:
            result[name+'_bots'] = len(bots)
            result[name+'_score'] = round(mean(r['score'] for r in bots),3)
            result[name+'_opening_tiers'] = round(mean(sum(r['start_'+t] for t in TRACKS) for r in bots),2)
            result[name+'_winners'] = sum(r['winner'] for r in bots)
        result['lead'] = round(result['with_pair_score']-result['without_pair_score'],3)
        yield result

def acquisition(data):
    rows,buys,_,_=data
    stock=[r for r in rows if r['suite']=='stock']
    paid=[r for r in buys if r['suite']=='stock']
    points=defaultdict(list)
    for m in milestones(stock,paid):
        points[m['milestone']]
        if m['round']:
            points[m['milestone']].append((m['round'],m['minutes']))
    for item in NEW+ULTS:
        points[item]=[(b['round'], b['cumulative_min']) for b in paid if b['item']==item]
    for track in TRACKS:
        for tier in range(1,6):
            points[f'{track}_{tier}']=[(b['round'],b['cumulative_min']) for b in paid if b['item']==track and b['tier']==tier]
    for level in range(2,6):
        points['first_tier_'+str(level)]=[next((b['round'],b['cumulative_min']) for b in series)
            for series in group_by([b for b in paid if b['tier']==level],'bot').values()]
    result={}
    for name, values in points.items():
        result[name]=dict(bots=len(values),median_round=median(r for r,m in values) if values else '',
            earliest_round=min((r for r,m in values),default=''),latest_round=max((r for r,m in values),default=''),
            median_min=round(median(m for r,m in values),4) if values else '')
    return result

def describe(group):
    deaths=sum(r['deaths'] for r in group)
    return dict(bot_rounds=len(group),score=round(mean(r['score'] for r in group),3),
        lead=round(mean(r['delta_vs_bank'] for r in group),3),
        kd=round(sum(r['frags'] for r in group)/deaths,3) if deaths else '',
        wins=len(set((r['seed'],r['round']) for r in group if r['winner'])),
        uses=sum(r['uses'] for r in group),average_income=round(mean(r['earned'] for r in group),1))

def plans(data):
    rows,buys,_,_=data
    result={}
    for (suite,plan), all_rows in group_by(rows,'suite','plan').items():
        if suite=='stock':
            continue
        items=set(plan.split('+'))
        fixed_gear=items<=set(PERKS+ULTS)
        complete=[r for r in all_rows if items<=set(r['opening_kit'].split('+'))] if fixed_gear else []
        paid=[b for b in buys if b['suite']==suite and b['plan']==plan and b['item']==plan.split('+')[-1]] if fixed_gear else []
        series=[round(mean(r['delta_vs_bank'] for r in g),3) for _,g in sorted(group_by(all_rows,'seed').items())]
        result[suite,plan]=dict(**describe(all_rows),
            median_full_kit_min=round(median(b['cumulative_min'] for b in paid),4) if paid else '',
            lead_run_1=series[0],lead_run_2=series[1] if len(series)>1 else '',
            equipped_rounds=len(complete) if fixed_gear else '',
            equipped_lead=describe(complete)['lead'] if complete else '',
            equipped_wins=describe(complete)['wins'] if complete else '')
    return result

def equipped_comparison(samples):
    """Compare the same slot and round across builds, once both had the full kit."""
    def equipped(rows):
        wanted = ('perks','ults','check','builds')
        return {(r['suite'],r['plan'],r['seed'],r['round'],r['bot']):r
                for r in rows if r['suite'] in wanted and
                set(r['plan'].split('+')) <= set(r['opening_kit'].split('+'))}
    old, new = [equipped(data[0]) for data in samples]
    paired = sorted(old.keys() & new.keys())
    for suite,plan in sorted(set(k[:2] for k in paired)):
        keys = [k for k in paired if k[:2]==(suite,plan)]
        result = dict(suite=suite,plan=plan,bot_rounds=len(keys))
        for name,sample in [('original',old),('revised',new)]:
            metrics=describe([sample[k] for k in keys])
            for metric in ('lead','score','kd','wins'):
                result[name+'_'+metric]=metrics[metric]
        yield result

def fixed_winners(samples):
    """Record the gear owned before play and the latest full-kit purchase for each winner."""
    for version, (rows,buys,_,_) in zip(('original','revised'),samples):
        for row in rows:
            if not row['winner'] or row['suite']=='stock':
                continue
            items=set(row['plan'].split('+'))
            last=next((b for b in buys if b['suite']==row['suite'] and b['bot']==row['bot']
                       and b['seed']==row['seed'] and b['item']==row['plan'].split('+')[-1]),None)
            stage=''
            if items<=set(PERKS+ULTS):
                if items<=set(row['opening_kit'].split('+')):
                    stage='full at spawn'
                elif last and last['round']==row['round'] and last['phase']=='respawn':
                    stage='completed during round'
                else:
                    stage='incomplete at finish'
            yield dict(version=version,**{k:row[k] for k in
                ('suite','seed','round','bot','plan','opening_kit','frags','deaths')},kit_status=stage)

def compare(logs):
    with TemporaryDirectory() as tmp, ZipFile(HERE.parent/'ffa-balance/evidence.zip') as z:
        original=Path(tmp)
        files=[s for s in z.namelist() if s.startswith('logs/playroom-') and '-trial' not in s]
        assert len(files)==len(list(logs.glob('*.log')))==9
        for filename in files:
            path=original/Path(filename).name
            path.write_bytes(z.read(filename))
            with path.open() as first, (logs/path.name).open() as second:
                before = json.loads(first.readline()[9:])
                before.setdefault("prices", {})  # Early logs predate optional price overrides.
                assert before == json.loads(second.readline()[9:]), path.name
        samples=[summary(original,'original'), summary(logs,'revised')]
    for func,table,fields in [(progress,'progression',['round']), (acquisition,'unlock_times',['milestone']),
                              (plans,'strategies',['suite','plan'])]:
        old,new=map(func,samples)
        assert old.keys()==new.keys()
        out=[]
        for key in old:
            side=dict(zip(fields,key if isinstance(key,tuple) else [key]))
            for label,source in [('original',old),('revised',new)]:
                side.update({label+'_'+k:v for k,v in source[key].items()})
            out.append(side)
        export(HERE,table,out)
    export(HERE,'matched_equipment',equipped_comparison(samples))
    export(HERE,'winners',fixed_winners(samples))
    export(HERE,'pair_window',[row for version,sample in zip(('original','revised'),samples)
                               for row in pair_window(sample,version)])
    return samples

if __name__=='__main__':
    compare(Path(sys.argv[1]))
