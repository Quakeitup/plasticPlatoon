"""Compare matched Playroom logs with the current and previous bot shops.

Run from the project root with python3 output/ffa-personalities/compare.py LOGS
where LOGS contains the before and after directories in the evidence archive.
"""
from collections import Counter
import json
from pathlib import Path
from statistics import mean, median
import sys

HERE = Path(__file__).resolve().parent
root = HERE if (HERE / 'tools' / 'balance').is_dir() else HERE.parents[1]
sys.path.insert(0, str(root / 'tools' / 'balance'))
from analyze import BITS, IDS, TRACKS, export, group_by, read_series

FAVORITES = {
    'rusher': ('sticky_boots','strapped','ultraspeed'),
    'sniper': ('crackshot','grappling_hook','mounted'),
    'grenadier': ('grenadier','strapped','air_support'),
    'cautious': ('salvage','item_magnet','medic'),
    'hunter': ('dual_pistols','grappling_hook','power_surge'),
    'recruit': ('item_magnet','parachute','hard_shell'),
}
PAIR = {'dual_pistols','grenadier'}
ITEMS = ('item_magnet parachute salvage sticky_boots strapped sprue_spree grappling_hook '
         'crackshot grenadier dual_pistols resupply shockwave mounted medic hard_shell '
         'ultraspeed battle_tank power_surge air_support helicopter').split()
COST = dict(zip(ITEMS,[50,75,125,150,175,200,250,300,400,500,25,50,100,150,200,300,400,500,750,1000]))
STAGES = ('before','after')

def target(plan,bot):
    if plan.startswith('style_'):
        return FAVORITES[plan[6:]]
    if plan=='stock':
        slot=int(bot[1:])
        return BITS[7*slot%10],BITS[(7*slot-1)%10],IDS[3*slot%10+1]
    return ()

def equipment(key):
    return set(key.split('+')) if key else set()

def levels(row):
    return sum(row[k] for k in TRACKS)

def inspect(path,version):
    meta=json.loads(path.read_text().splitlines()[0][9:])
    assert meta['fps']==40 and meta['nav']==1 and meta['skill']=='brutal' and not meta['prices']
    assert meta['arena']=='playroom' and len(meta['plans'])==12
    if meta['suite']=='personalities':
        assert Counter(meta['plans'])==Counter({'style_'+k:2 for k in FAVORITES})
    rows,buys,uses,kills=read_series(path)
    for buy in buys:
        price=([50,100,250,500,1000][buy['tier']-1] if buy['kind']=='upgrade' else COST[buy['item']])
        assert buy['cost']==price,buy
    if version=='after':
        for use in uses:
            favorites=target(use['plan'],use['bot'])
            if favorites:
                assert use['item']==favorites[-1],use
    for record in rows+buys+uses+kills:
        record['version']=version
        record['style']=record['plan'].removeprefix('style_') if record['plan']!='stock' else 'regular'
    return meta,rows,buys,uses,kills

def shopping(rows,buys):
    bots=[]
    keys=('version','suite','seed','bot')
    history=group_by(buys,*keys)
    for key,group in group_by(rows,*keys).items():
        last=group[-1]
        favorites=target(last['plan'],last['bot'])
        if not favorites:
            continue
        orders=history[key]
        wanted=set(favorites)
        gear=[b for b in orders if b['kind']!='upgrade']
        tiers=[b for b in orders if b['kind']=='upgrade']
        if last['version']=='after':
            # No gear switches, off-plan payments or extra tiers before completion.
            owned=set()
            early=0
            for buy in orders:
                if buy['kind']=='upgrade':
                    if owned!=wanted:
                        early+=1
                        assert early<=1,buy
                else:
                    assert buy['item'] in wanted,buy
                    owned.add(buy['item'])
            active=set()
            for r in group:
                closing=equipment(r['closing_kit'])
                assert active<=closing<=wanted,r
                assert closing=={b['item'] for b in gear if b['round']<=r['round']},r
                active=closing
            assert active==owned,(key,active,owned)
        item={k:last[k] for k in keys+('style',)}
        item.update(target='+'.join(favorites),end_kit=last['closing_kit'],
                    kept=int(equipment(last['closing_kit'])==wanted),
                    perk_target_count=len(equipment(last['closing_kit']) & set(favorites[:2])),
                    ult_kept=int(favorites[-1] in equipment(last['closing_kit'])),
                    gear_purchases=len(gear),gear_cost=sum(b['cost'] for b in gear),
                    upgrade_cost=sum(b['cost'] for b in tiers),tiers=levels(last),
                    earned=sum(r['earned'] for r in group),banked=last['closing_sprues'])
        def record(label,entries):
            entry=next(iter(entries),None)
            item[label+'_min']=entry['cumulative_min'] if entry else ''
            item[label+'_round']=entry['round'] if entry else ''
        record('first_perk',(v for v in gear if v['kind']=='perk'))
        record('first_ultimate',(v for v in gear if v['kind']=='ultimate'))
        record('target_ultimate',(v for v in gear if v['item']==favorites[-1]))
        record('second_perk',[v for v in gear if v['kind']=='perk'][1:])
        record('first_tier',tiers)
        record('tier_v',(v for v in tiers if v['tier']==5))
        record('all_max',tiers[24:])
        # First actual purchase that completes the desired kit. The prior
        # shopper could later trade away a purchase. Check the end kit separately.
        hits=[v for v in gear if v['item'] in wanted]
        record('targets_bought',hits[-1:] if len(hits)==3 else [])
        bots.append(item)
    return bots

def med(sample,field):
    values=[r[field] for r in sample if r[field]!='']
    return round(median(values),4) if values else ''

def progress(rows):
    for (version,suite,seed,n),group in sorted(group_by(rows,'version','suite','seed','round').items()):
        if suite=='check':continue
        kits=[equipment(r['closing_kit']) for r in group]
        wanted=[set(target(r['plan'],r['bot'])) for r in group]
        yield dict(version=version,suite=suite,seed=seed,round=n,minutes=group[0]['cumulative_min'],
            mean_tiers=round(mean(levels(r) for r in group),2),
            any_v=sum(max(r[k] for k in TRACKS)==5 for r in group),
            all_max=sum(levels(r)==25 for r in group),
            target_kits=sum(k==t for k,t in zip(kits,wanted)),
            distinct_full_kits=len({tuple(sorted(k)) for k in kits if len(k)==3}),
            dual_grenadier=sum(PAIR<=k for k in kits),
            helicopters=sum('helicopter' in k for k in kits),
            mean_balance=round(mean(r['closing_sprues'] for r in group),2))

def by_time(rows,buys):
    keys=('version','suite')
    orders=group_by(buys,*keys)
    for (version,suite),group in sorted(group_by(rows,*keys).items()):
        if suite=='check':continue
        bots=[r for r in group if r['round']==26]
        for minutes in (60,120,180):
            assert all(r['cumulative_min']>=minutes for r in bots)
            tiers=[b for b in orders[(version,suite)]
                   if b['kind']=='upgrade' and b['cumulative_min']<=minutes]
            yield dict(version=version,suite=suite,minutes=minutes,bots=len(bots),
                       mean_tiers=round(len(tiers)/len(bots),3),
                       any_v=len({(b['seed'],b['bot']) for b in tiers if b['tier']==5}))

def describe(group):
    return dict(bot_rounds=len(group),mean_score=round(mean(r['score'] for r in group),3),
                kd=round(sum(r['frags'] for r in group)/sum(r['deaths'] for r in group),3),
                round_wins=len({(r['seed'],r['round']) for r in group if r['winner']}),
                uses=sum(r['uses'] for r in group),income=round(mean(r['earned'] for r in group),1))

def profiles(rows,bots):
    keys=('version','suite','style')
    spending=group_by(bots,*keys)
    for key,group in sorted(group_by(rows,*keys).items()):
        if key not in spending:continue
        buyers=spending[key]
        item=dict(zip(keys,key))
        item.update(bots=len(buyers),**describe(group),complete=sum(b['kept'] for b in buyers),
                    tiers=round(mean(b['tiers'] for b in buyers),2))
        for label in ('first_perk','first_ultimate','target_ultimate','first_tier','targets_bought','tier_v','all_max'):
            item[label+'_buyers']=sum(b[label+'_min']!='' for b in buyers)
            item[label+'_min']=med(buyers,label+'_min')
        for seed in sorted({r['seed'] for r in group}):
            metrics=describe([r for r in group if r['seed']==seed])
            item[f'score_{seed}']=metrics['mean_score']
            item[f'wins_{seed}']=metrics['round_wins']
        yield item

def compare(source):
    combined=[[],[],[],[]]
    for suite,seed in [('personalities',601),('personalities',602),('stock',1),('check',401)]:
        expected=None
        for version in STAGES:
            header,*dataset=inspect(source/version/f'playroom-{suite}-{seed}.log',version)
            assert header['suite']==suite and header['seed']==seed and header['rounds']==(9 if suite=='check' else 26)
            if expected is not None: assert expected==header
            expected=header
            for dst,src in zip(combined,dataset):dst.extend(src)
    rows,buys,uses,kills=combined
    for name,records in zip(('rounds','purchases','uses','weapons'),combined):
        export(HERE,name,records)
    bots=shopping(rows,buys)
    export(HERE,'shopping',bots)
    export(HERE,'progression',progress(rows))
    export(HERE,'playtime',by_time(rows,buys))
    summary=list(profiles(rows,bots))
    # The regular and mixed tests have different seed columns.
    fields=dict.fromkeys((k for item in summary for k in item),'')
    export(HERE,'profiles',[{**fields,**item} for item in summary])
    for (version,suite),group in sorted(group_by(rows,'version','suite').items()):
        print(version,suite,len(group)//12,'rounds',sum(r['frags'] for r in group),'frags',
              round(sum(r['seconds'] for r in group)/43200,2),'game hours')

if __name__=='__main__':
    compare(Path(sys.argv[1]))
