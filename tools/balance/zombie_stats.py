"""Validate server events and summarize matched zombie games with Python 3."""
from zombies import MUT, ULT, PRICE, OLD_PRICE
import csv, json, sys
from pathlib import Path
from statistics import mean, median, stdev
from collections import defaultdict

cost=dict(PRICE, none=0)
slots=range(1,13)
def read(log):
    lines=log.read_text(errors='replace').splitlines()
    meta=json.loads(lines[0][8:])
    if sum(l.startswith('ZT end ') for l in lines)!=meta['rounds']:return []
    prices=OLD_PRICE if meta['kit']=='original' or not any(l.startswith('ZE rules ') for l in lines) else PRICE
    lines=[l for l in lines if not l.startswith('ZE ')]
    mode=meta['mode']
    plans=meta['plans']
    rows=[]
    elapsed=0
    purchases=set()
    for line_index,line in enumerate(lines[1:],1):
        if not line.startswith('ZT '):continue
        _,event,*args=line.split()
        args=list(map(int,args))
        if event=='start':
            nr,start,first,deadline=args
            assert deadline-start==1800 and nr==len(rows)+1 and first==(meta['seed']+5*(nr-1))%12+1
            key={k:meta[k] for k in ['arena','mode','kit','seed']}
            key.update(round=nr,first=first)
            r=dict(key,turns=[],causes={},deaths=[],uses=[],break_uses=[],buys=[],spawns=[],cash={},elapsed=elapsed)
            rows.append(r)
            infected={first}
            held={}
            ended=False
        elif event=='cash':
            i,value=args
            r['cash'][i]=value
            if nr==1:assert value==0
        else:
            f,*data=args
            t=(f-start)/10
            if event=='end':
                win,=data
                assert len(r['cash'])==12 and bool(win)==(len(infected)==12)
                assert win or t>=180
                assert r['spawns'][0][0:2]==(0,first)
                elapsed+=t
                r.update(win=win,seconds=t)
                ended=True
                continue
            i,*data=data
            assert i in slots
            if event=='buy':
                mut,id_,price,balance=data
                item=(MUT if mut else ULT)[id_]
                assert (i,item) not in purchases and price==prices[item] and balance>=0
                if mode in ('paid','long'):assert item==plans[i-1]
                else:assert mode=='stock'
                purchases.add((i,item))
                r['buys'].append((t,i,item,price,balance,int(ended)))
                continue
            if ended and event=='use':
                assert held[i]==data[0] and t>r['seconds']
                r['break_uses'].append((t,i,ULT[data[0]]))
                continue
            assert not ended
            if event=='turn':
                a,=data
                assert i not in infected and (not a or a in infected)
                obit=lines[line_index-1]
                if obit.startswith(f'B{i:02d} '):
                    r['causes'][i]=obit.split("'s ")[-1] if "'s " in obit else obit[4:].rstrip('.')
                else:
                    r['causes'][i]='unknown'
                infected.add(i)
                r['turns'].append((t,i,a))
            elif event=='death':
                assert i in infected
                r['deaths'].append((t,i))
            elif event=='use':
                u,=data
                assert i in infected and held[i]==u
                r['uses'].append((t,i,ULT[u]))
            elif event=='spawn':
                mask,u,c=data
                assert i in infected and 0<=c<=1200
                if mode!='stock':
                    intended=plans[i-1].split('+')
                    equipped=[k for k in intended if mode not in ('paid','long') or (i,k) in purchases]
                    assert mask==sum(1<<j for j,m in enumerate(MUT) if m in equipped)
                    assert u==next((j for j,v in enumerate(ULT) if v in equipped),0)
                    if mode in ('ready','tuned') and u and i==first and i not in held:assert c==1200
                    if mode in ('paid','long') and nr==1 and t==0:assert not c
                held[i]=u
                r['spawns'].append((t,i,mask,u,c))
            else:raise ValueError(event)
    assert lines.count('Zombies win the round!')==sum(x['win'] for x in rows)
    assert sum(' infected B' in line for line in lines)==sum(bool(a) for x in rows for t,i,a in x['turns'])
    return rows

def load(base):
    rows=[]
    for f in sorted(base.glob('*.log')):
        try:rows.extend(read(f))
        except Exception:
            print(f)
            raise
    return rows

def summary(r):
    first=r['first']
    kills=[t for t,i,a in r['turns'] if a==first]
    uses=[t for t,i,v in r['uses'] if i==first]
    deaths=[t for t,i in r['deaths'] if i==first]
    return dict({k:v for k,v in r.items() if not isinstance(v,(list,dict))},
        credited=sum(bool(a) for t,i,a in r['turns']),other_turns=sum(not a for t,i,a in r['turns']),
        opener_kills=len(kills),opener_30=sum(t<=30 for t in kills),
        opener_deaths=len(deaths),opener_used=int(bool(uses)),opener_first_use=uses[0] if uses else '',
        opener_first_kill=kills[0] if kills else '',opener_scored=int(bool(kills)),
        opener_1st_life=sum(t<=min(deaths,default=181) for t in kills),
        first_turn_credit=int(bool(r['turns'] and r['turns'][0][2]==first)),
        activations=len(r['uses']),deaths=len(r['deaths']))

def write(path,rows):
    if not rows:return
    with path.open('w') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)

def contrast(values):
    # Two-sided 95% t intervals for paired contrasts.
    return {12:2.201,24:2.069,36:2.030,48:2.012}.get(len(values),2.1)*stdev(values)/len(values)**.5

def sign_flip(deltas):
    """Enumerate all within-pair swaps by counting the signed totals."""
    counts={0:1}
    for d in deltas:
        new=defaultdict(int)
        for k,n in counts.items():
            new[k+d]+=n
            new[k-d]+=n
        counts=new
    return sum(n for k,n in counts.items() if abs(k)>=abs(sum(deltas))) / 2**len(deltas)

def comp(raw,arena='playroom'):
    rows=[summary(r) for r in raw if r['mode'] in ('grant','ready') and r['arena']==arena]
    control={r['seed']:r for r in rows if r['kit']=='none'}
    result=[]
    for kit in dict.fromkeys(['none']+MUT+ULT[1:]+[r['kit'] for r in rows]):
        subset=[r for r in rows if r['kit']==kit and r['seed'] in control]
        if len(subset)<2:continue
        def avg(k):return round(mean(r[k] for r in subset),3)
        d=dict(arena=arena,kit=kit,cost=sum(cost[k] for k in kit.split('+')),n=len(subset),
               wins=sum(r['win'] for r in subset),seconds=avg('seconds'),kills=avg('opener_kills'),
               early=avg('opener_30'),score_rate=avg('opener_scored'),first_turn_rate=avg('first_turn_credit'),
               deaths=avg('opener_deaths'),first_life=avg('opener_1st_life'),used=sum(r['opener_used'] for r in subset))
        for key in ['opener_kills','seconds','opener_30','opener_deaths']:
            delta=[r[key]-control[r['seed']][key] for r in subset]
            if key=='opener_kills':
                d['paired_p']=sign_flip(delta)
            d[key+'_delta']=round(mean(delta),3)
            d[key+'_lo']=round(mean(delta)-contrast(delta),3)
            d[key+'_hi']=round(mean(delta)+contrast(delta),3)
        result.append(d)
    tests=sorted(result[1:],key=lambda d:d['paired_p'])
    previous=0
    for j,d in enumerate(tests):
        previous=max(previous,min(1,(len(tests)-j)*d['paired_p']))
        d['holm_p']=round(previous,7)
        d['paired_p']=round(d['paired_p'],7)
    if result:
        result[0].update(holm_p='',paired_p='')
    return result

def events(raw):
    result=[]
    for r in raw:
        key={k:r[k] for k in ('arena','mode','kit','seed','round','first')}
        for what in ('turns','deaths','uses','break_uses','spawns','buys'):
            for t,i,*values in r[what]:
                row=dict(key,event=what[:-1],seconds=t,slot=i,
                         series_seconds=round(r['elapsed']+min(t,r['seconds']),1),
                         attacker='',cause='',item='',cost='',remaining='',mutations='',ultimate='',charge='',break_time='')
                if what=='turns':
                    row['attacker']=values[0]
                    row['cause']=r['causes'][i]
                if what in ('uses','break_uses'):
                    row['break_time']=int(what=='break_uses')
                    row['item']=values[0]
                if what=='buys':
                    row['item'],row['cost'],row['remaining'],row['break_time']=values
                if what=='spawns':
                    mask,u,c=values
                    row.update(mutations='+'.join(v for j,v in enumerate(MUT) if mask&(1<<j)),ultimate=ULT[u],charge=c)
                result.append(row)
    return sorted(result,key=lambda r:tuple(r[k] for k in ('arena','mode','kit','seed','round','seconds')))

def acquisitions(raw):
    # Each row is a complete bot series, even for bots that never bought or activated the target.
    groups=defaultdict(list)
    for r in raw:
        if r['mode'] in ('paid','stock','long'):groups[r['mode'],r['kit'],r['seed']].append(r)
    details=[]
    for (mode,kit,seed),group in groups.items():
        for i in slots:
            targets=MUT+ULT[1:] if mode=='stock' else [(MUT+['none']*2 if kit=='mutations' else ULT[1:]*2)[(i-1+4*seed)%12]]
            if mode=='long':targets=[kit]
            for target in targets:
                buys=[(r['round'],r['elapsed']+min(t,r['seconds'])) for r in group
                      for t,j,item,price,balance,brk in r['buys'] if j==i and item==target]
                acts=[(r['round'],r['elapsed']+t) for r in group for t,j,item in r['uses'] if j==i and item==target]
                assert len(buys)<=1 and (not acts or buys)
                if acts:assert acts[0][1]>=buys[0][1]
                spawn_rounds=set()
                starting=0
                for r in group:
                    spawns=[t for t,j,m,u,c in r['spawns'] if j==i and
                            ((target in MUT and m&(1<<MUT.index(target))) or
                             (target in ULT[1:] and ULT[u]==target) or (target=='none'))]
                    if not spawns:continue
                    spawn_rounds.add(r['round'])
                    starting+=int(i==r['first'])
                details.append(dict(mode=mode,kit=kit,seed=seed,slot=i,target=target,price=cost[target],
                                    bought=int(bool(buys)),buy_round=buys[0][0] if buys else '',
                                    buy_seconds=round(buys[0][1],1) if buys else '',use_count=len(acts),
                                    first_use_round=acts[0][0] if acts else '',
                                    first_use_seconds=round(acts[0][1],1) if acts else '',
                                    equipped_rounds=len(spawn_rounds),equipped_starts=starting,
                                    series_seconds=round(group[-1]['elapsed']+group[-1]['seconds'],1)))
    return details

def access(details):
    results=[]
    for target in MUT+ULT[1:]:
        d=dict(gear=target,price=cost[target])
        for mode in ('stock','paid'):
            data=[r for r in details if r['mode']==mode and r['target']==target]
            buyers=[r for r in data if r['bought']]
            users=[r for r in data if r['use_count']]
            def p50(rows,k):return round(median(r[k] for r in rows),2) if rows else ''
            counts=dict(assigned=len(data),buyers=len(buyers),buy_round=p50(buyers,'buy_round'),
                        buy_seconds=p50(buyers,'buy_seconds'),spawned=sum(r['equipped_rounds']>0 for r in data),
                        users=len(users),uses=sum(r['use_count'] for r in data),
                        first_use_round=p50(users,'first_use_round'),first_use_seconds=p50(users,'first_use_seconds'))
            d.update({mode+'_'+k:v for k,v in counts.items()})
        results.append(d)
    return results

def tables(raw,out):
    out.mkdir(exist_ok=True,parents=True)
    write(out/'rounds.csv',[summary(r) for r in raw])
    write(out/'events.csv',events(raw))
    write(out/'effects.csv',[d for arena in ('playroom','sandbox2','tile_tide') for d in comp(raw,arena)])
    details=acquisitions(raw)
    write(out/'shopping.csv',details)
    write(out/'access.csv',access(details))
def tuning(raw):
    output=[]
    for kit,mode,weapon in [('volatile_spores','grant','Volatile Spores'),('monstrosity','ready','Boulder')]:
        group=[r for r in raw if r['arena']=='playroom' and r['kit']==kit]
        pairs={k:{r['seed']:r for r in group if r['mode']==k} for k in (mode,'tuned')}
        seeds=sorted(set(pairs[mode])&set(pairs['tuned']))
        if len(seeds)<2:continue
        record=dict(kit=kit,n=len(seeds))
        for k,label in ((mode,'current'),('tuned','test')):
            for r in pairs[k].values():
                r['direct']=sum(a==r['first'] and r['causes'][v]==weapon for t,v,a in r['turns'])
        for key in ('opener_kills','direct','opener_30','seconds','opener_deaths','win'):
            values=[[summary(pairs[k][seed])[key] for seed in seeds] for k in (mode,'tuned')]
            delta=[b-a for a,b in zip(*values)]
            for name,value in zip(('current','test','delta','lo','hi'),
                (mean(values[0]),mean(values[1]),mean(delta),mean(delta)-contrast(delta),mean(delta)+contrast(delta))):
                record[key+'_'+name]=round(value,3)
        output.append(record)
    return output

if __name__=='__main__':
    raw=load(Path(sys.argv[1]))
    print(len(raw),'complete rounds',sum(x['win'] for x in raw),'zombie wins')
    for d in comp(raw):
        print('%-20s %2d %2d %4.1fs %.2f (%.2f, %.2f) %.2f early %.1fd %2d uses'%(d['kit'],d['n'],d['wins'],d['seconds'],d['kills'],d['opener_kills_lo'],d['opener_kills_hi'],d['early'],d['deaths'],d['used']))

    if len(sys.argv)>2:
        out=Path(sys.argv[2])
        tables(raw,out)
        trial=tuning(raw)
        if trial:write(out/'tuning.csv',trial)
