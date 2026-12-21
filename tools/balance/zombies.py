"""Offline Playroom Zombies study. Invoke from the repository with Python 3."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import os, shutil, json, subprocess, sys, tempfile, random, time

ROOT = Path(__file__).resolve().parents[2]
MUT = 'lunge leap toxic_fumes feast bloat clawed_feet volatile_spores carapace tentacles unnatural_senses'.split()
ULT = 'none vomit rage invisibility wings quantum_tunneling monstrosity'.split()
ECONOMIES = {'original':(5,0), 'prices':(5,0), 'double':(10,0), 'bonus':(10,10)}
OLD_PRICE = dict(zip(MUT + ULT[1:], [25,50,75,100,125,150,150,200,250,300,100,50,200,200,250,500]))

PRICE = dict(zip(MUT + ULT[1:], [75,50,100,125,150,175,225,200,400,300,125,75,300,350,250,750]))
TRACKS = 'thick_skin sharp_claws putrefaction reanimation scavenger'.split()

def build(dest, tuned=False):
    shutil.copytree(ROOT/'src', dest/'src')
    shutil.copy(ROOT/'Makefile',dest)
    def edit(filename, before, after):
        f=dest/'src'/filename
        s=f.read_text()
        assert s.count(before)==1,(filename,before)
        f.write_text(s.replace(before,after))
    def inject(filename,tag,s):
        edit('game/player/'+filename+'.c',tag,tag+s)
    edit('common/frame.c','Sys_Nanosleep(850000);','/* Offline timedemo */')
    edit('server/sv_init.c','NET_Config((maxclients->value > 1));','NET_Config(false);')
    edit('server/sv_init.c','Cbuf_CopyToDefer();','/* Execute addbot commands now. */')
    edit('game/g_main.c','randk_seed();','randk_seed();\n for(int n=atoi(getenv("Z_SKIP"));n>0;--n) randk();')
    edit('game/g_bot_brain.c','if (base->variation > 0)','styles[slot].style.variation = 0;\n\tif (styles[slot].style.variation > 0)')
    inject('modes','#include "../header/local.h"',r'''
#include "../header/bot_brain.h"
static unsigned zSeen;
static int firstSlot;
''')
    inject('modes','match.remaining = count - initial;',r'''
    if(count!=12 || initial!=1) gi.error("Invalid trial roster");
    zSeen=0;
    firstSlot=(atoi(getenv("Z_FIRST"))-1+5*match.completed)%12+1;
    gi.dprintf("ZT start %d %d %d %d\n",match.completed+1,level.framenum,firstSlot,match.deadline);
    for(int i=1;i<=12;i++) {
        edict_t *p=g_edicts+i+1;
        if(!Playing(p)||strcmp(Brain_Style(p)->name,"regular")||Brain_Style(p)->variation) gi.error("Invalid style");
        gi.dprintf("ZT cash %d %d\n",i,p->client->quartermaster.progress.sprues);
    }''')
    edit('game/player/modes.c','qboolean infected = needed > 0 && (unsigned)randk() % left < (unsigned)needed;',
         'qboolean infected = i-1 == firstSlot;')
    inject('modes','DM_LoadoutSpawn(player);',r'''
    int n=player-g_edicts-1;
    if(match.phase==ROUND_LIVE){
        if(!(zSeen & (1u<<n)) && getenv("Z_FULL") && client->loadout.zombie_ultimate) round->ultimate_charge=DM_CHARGE_FULL;
        zSeen|=1u<<n;
        gi.dprintf("ZT spawn %d %d %u %d %d\n",level.framenum,n,client->loadout.mutations,client->loadout.zombie_ultimate,round->ultimate_charge);
    }''')
    edit('game/player/modes.c','if (r->in_round && !r->infected)',r'''if(r->in_round && r->infected) gi.dprintf("ZT death %d %d\n",level.framenum,(int)(ent-g_edicts-1));
    if (r->in_round && !r->infected)''')
    inject('modes','match.last_infected = ent;',r'''
        gi.dprintf("ZT turn %d %d %d\n",level.framenum,(int)(ent-g_edicts-1),
            attacker && attacker!=ent && Playing(attacker) && DM_IsZombie(attacker) ? (int)(attacker-g_edicts-1):0);''')
    inject('modes','EndRound(side);',r'''
    gi.dprintf("ZT end %d %d\n",level.framenum,side==ZOMBIE_WIN_INFECTED);
    if(match.completed>=atoi(getenv("Z_ROUNDS"))) gi.AddCommandString("quit\n");''')
    inject('deathmatch','/* Spend first so instant frags count towards the next charge. */',r'''
    if(infected) gi.dprintf("ZT use %d %d %d\n",level.framenum,(int)(player-g_edicts-1),ultimate);''')
    inject('quartermaster','QM_BotHumanShop(edict_t *bot)\n{','\n    if(!getenv("Z_STOCK"))return;')
    inject('quartermaster','*balance -= price;\n\t\t*owned |= bit;',r'''
        gi.dprintf("ZT buy %d %d %d %d %d %d\n",level.framenum,(int)(player-g_edicts-1),mutation,id,price,*balance);''')
    inject('quartermaster','QM_BotZombieShop(edict_t *bot, qboolean spawning)\n{',r'''
    if(!getenv("Z_STOCK")){
        if(!spawning) return false;
        int n=bot-g_edicts-1;
        dm_loadout_t *k=&bot->client->loadout;
        unsigned mask=atoi(getenv(va("Z_M%d",n)));
        int u=atoi(getenv(va("Z_U%d",n)));
        if(getenv("Z_PAY")){
            for(int j=0;j<MUT_COUNT;j++)
                if((mask & (1u<<j)) && !(k->mutations & (1u<<j))) QM_SelectZombie(bot,QM_PAGE_MUTATIONS,j);
            if(u && k->zombie_ultimate!=u) QM_SelectZombie(bot,QM_PAGE_ZOMBIE_ULTIMATES,u);
        }else{
            k->owned_mutations=k->preferred_mutations=k->mutations=mask;
            if(u) k->owned_zombie_ultimates=1u<<u;
            k->preferred_zombie_ultimate=k->zombie_ultimate=u;
        }
        return false;
    }''')
    inject('modes','match.last_infected = ent;',r'''
        gi.dprintf("ZE rail %d %d %d %s\n",level.framenum,(int)(ent-g_edicts-1),
            G_IsRailcar(attacker),attacker && attacker->classname ? attacker->classname : "none");''')
    inject('modes','match.remaining = count - initial;',r'''
    gi.dprintf("ZE rules %d %d %d\n",DM_ModeValue(MR_ZOMBIE_INFECTION_SPRUES),
        DM_ModeValue(MR_ZOMBIE_FIRST_BONUS),pp_rules.mutations[MUT_LUNGE].cost);''')
    inject('quartermaster','progress->sprues += amount;',r'''
    gi.dprintf("ZE earn %d %d %d\n",level.framenum,(int)(player-g_edicts-1),amount);''')
    inject('quartermaster','ent->client->deathmatch_round.upgrades_bought |= 1u << upgrade;',r"""
        if(upgrade>=QM_THICK_SKIN)
            gi.dprintf("ZE tier %d %d %d %d\n",level.framenum,(int)(ent-g_edicts-1),upgrade-QM_THICK_SKIN,*spent);""")
    if tuned:
        edit('game/player/modes.c','Z_HasMutation(player, MUT_VOLATILE_SPORES) ? 1 : 0',
             'Z_HasMutation(player, MUT_VOLATILE_SPORES) ? 2 : 0')
        edit('game/player/zombie.c','(rock ? 24 : 8)','(rock ? 12 : 8)')
    (dest/'release/baseq2').mkdir(parents=True)
    env=os.environ.copy()
    for key in ('DEBUG','ASAN','UBSAN'):env.pop(key,None)
    subprocess.run(['make','-s','-j4','QUIET=1','release/q2ded','release/baseq2/game.so'],cwd=dest,env=env,check=True)

def play(out,mode,kit,seed,rounds=1,arena='playroom'):
    first=1+seed%12
    skip=random.Random(9370+seed).randrange(1000000)
    plans=['none']*12
    if mode in ('grant','ready','tuned'):plans[first-1]=kit
    elif mode=='paid':
        choices=(MUT+['none']*2 if kit=='mutations' else ULT[1:]*2)
        plans=[choices[(i+4*seed)%12] for i in range(12)]
    elif mode=='stock':plans=['stock']*12
    elif mode=='long':plans=[kit]*12
    else:raise ValueError(mode)
    log=out/f'{arena}-{mode}-{kit}-{seed}.log'
    if log.exists():
        assert log.read_bytes().count(b'ZT end ')==rounds,log
        return
    t=time.monotonic()
    with tempfile.TemporaryDirectory(prefix='pp-zombies-') as work:
        base=out/('tuning' if mode=='tuned' else 'build')/'release'
        root=Path(work)
        data=root/'baseq2'
        data.mkdir()
        shutil.copy(base/'q2ded',root)
        (data/'game.so').symlink_to(base/'baseq2/game.so')
        for pack in ('plastic-platoon.pk3','operation-tile-tide.pk3','operation-toy-room.pk3'):
            (data/pack).symlink_to(ROOT/'release/baseq2'/pack)
        settings=dict(deathmatch=1,sv_matchmode=3,sv_roundlimit=rounds,maxclients=13,dmflags=32,
                      fraglimit=0,timelimit=0,timedemo=1,fixedtime=25000,sv_fps=40,
                      bot_difficulty='brutal',bot_nav_msec=1,sv_match_log=0)
        if mode=='stock' and kit in ECONOMIES:
            reward,bonus=ECONOMIES[kit]
            rules={'modes':dict(zombie_infection_sprues=reward,zombie_first_bonus=bonus)}
            # Isolate the four price and reward comparisons from new upgrades.
            rules['upgrades']={k:{'max_tier':0} for k in TRACKS}
            if kit=='original':
                for tab,keys in [('mutations',MUT),('zombie_ultimates',ULT[1:])]:
                    rules[tab]={k:{'cost':OLD_PRICE[k]} for k in keys}
            (data/'rulesets').mkdir()
            (data/'rulesets/economy.json').write_text(json.dumps(rules))
            settings['sv_ruleset']='economy'
        cmd=['stdbuf','-oL',str(root/'q2ded'),'-portable']
        for k,v in settings.items():cmd+=['+set',k,str(v)]
        cmd+=['+map','pp_'+arena,'+exec','trial.cfg']
        (data/'trial.cfg').write_text(''.join(f'addbot B{i:02d} blue regular brutal\n' for i in range(12,0,-1)))
        env=dict(os.environ,Z_SKIP=str(skip),Z_FIRST=str(first),Z_ROUNDS=str(rounds))
        for flag in ('Z_STOCK','Z_PAY','Z_FULL'):
            env.pop(flag,None)
        if mode=='ready' or (mode=='tuned' and kit=='monstrosity'):env['Z_FULL']='1'
        if mode=='stock':env['Z_STOCK']='1'
        if mode in ('paid','long'):env['Z_PAY']='1'
        for i,plan in enumerate(plans,1):
            parts=plan.split('+')
            env[f'Z_M{i}']=str(sum(1<<j for j,m in enumerate(MUT) if m in parts))
            env[f'Z_U{i}']=str(next((j for j,u in enumerate(ULT) if u in parts),0))
        with log.open('x') as f:
            print('ZT meta',json.dumps(dict(mode=mode,kit=kit,seed=seed,plans=plans,rounds=rounds,skip=skip,arena=arena)),file=f,flush=True)
            subprocess.run(cmd,cwd=root,env=env,stdout=f,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL,timeout=120*rounds,check=True)
        assert log.read_bytes().count(b'ZT end ')==rounds,log
    print(log.name,round(time.monotonic()-t,2),flush=True)
if __name__=='__main__':
    out=Path(sys.argv[1]).resolve()
    if 'build' in sys.argv[2:]:build(out/'build')
    if 'pilot' in sys.argv[2:]:play(out,'ready','wings',0)
    jobs=[]
    if 'economy' in sys.argv:
        jobs.extend(('stock',case,seed,12) for seed in range(12) for case in ECONOMIES)
    if 'extended' in sys.argv:
        jobs.append(('stock','extended',0,24))
    if 'final' in sys.argv:
        jobs.extend(('stock','final',seed,12) for seed in range(12))
    if 'tune-build' in sys.argv:build(out/'tuning',tuned=True)
    if 'tune' in sys.argv:
        jobs += [('tuned',kit,seed) for seed in range(24) for kit in ('volatile_spores','monstrosity')]
    if 'recheck' in sys.argv:
        jobs.extend(('stock','shop',seed,12) for seed in range(12))
        jobs.extend(('ready','monstrosity',seed) for seed in range(24))
    if 'single' in sys.argv:
        for seed in range(24):
            jobs += [('grant',kit,seed) for kit in ['none']+MUT]
            jobs += [('ready',kit,seed) for kit in ULT[1:]]
    if 'series' in sys.argv:
        for seed in range(12):
            jobs.extend([('stock','shop',seed,12),('paid','mutations',seed,12),('paid','ultimates',seed,12)])
    if 'long' in sys.argv:
        jobs.append(('long','monstrosity',397,36))
    if 'maps' in sys.argv:
        for seed in range(12):
            for arena in ('sandbox2','tile_tide'):
                for kit in ['none','volatile_spores','invisibility','monstrosity']:
                    jobs.append(('grant' if kit in ('none','volatile_spores') else 'ready',kit,seed,1,arena))
    with ThreadPoolExecutor(max_workers=int(os.getenv('WORKERS',6))) as pool:
        list(pool.map(lambda j:play(out,*j),jobs))
