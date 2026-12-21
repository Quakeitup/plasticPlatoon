#!/usr/bin/env python3
"""Run continuous zero-wallet FFA series on an isolated Linux dedicated server."""
import argparse
import concurrent.futures
import json
import os
from pathlib import Path
import random
import shutil
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MAPS = ('playroom', 'sandbox2', 'tile_tide')
PERKS = 'item_magnet parachute salvage dual_pistols grenadier sticky_boots strapped sprue_spree grappling_hook crackshot'.split()
ULTS = 'resupply shockwave mounted medic hard_shell ultraspeed battle_tank power_surge air_support helicopter'.split()
TRACKS = 'reinforced_body reinforced_vest bandolier field_training lucky_soldier'.split()
STYLES = 'rusher sniper grenadier cautious hunter recruit'.split()
PLANS = {
    'stock': ['stock'] * 12,
    'perks': PERKS + ['bank'] * 2,
    'ults': ULTS + ['bank'] * 2,
    'tracks': ['bank', 'shockwave', 'reinforced_body', 'reinforced_vest', 'bandolier',
               'lucky_soldier', 'shockwave+field_training', 'reinforced_body+reinforced_vest',
               'bank', 'reinforced_body', 'reinforced_vest', 'shockwave+field_training'],
    'check': ['bank', 'bank', 'grenadier', 'dual_pistols', 'mounted',
              'battle_tank', 'helicopter', 'crackshot', 'reinforced_body+reinforced_vest',
              'dual_pistols+grenadier', 'dual_pistols+grenadier+mounted', 'stock'],
    'builds': ['bank', 'dual_pistols+grenadier+mounted', 'item_magnet+salvage+shockwave',
               'crackshot+grappling_hook+helicopter', 'reinforced_body+reinforced_vest',
               'lucky_soldier+reinforced_body+reinforced_vest'] * 2,
    'personalities': ['style_' + style for style in STYLES] * 2,
}
TRIAL_PRICES = {'perks': {'dual_pistols': {'cost': 250}, 'grenadier': {'cost': 300}},
                'ultimates': {'mounted': {'cost': 250}}}


def build(dest, *, rotation=False, original_ultimates=False):
    """Make a private copy, with exact anchors so source drift fails loudly."""
    shutil.copytree(ROOT / 'src', dest / 'src')
    shutil.copy(ROOT / 'Makefile', dest)

    def edit(filename, before, after):
        path = dest / 'src' / filename
        s = path.read_text()
        if s.count(before) != 1:
            raise ValueError(f'Check instrumentation in {filename} at {before}')
        path.write_text(s.replace(before, after))

    if original_ultimates:
        # The historical price study compares its saved 100/400 controls
        # to a 200/600 ruleset. Recreate its baseline only in that build.
        edit('common/pp_rules.c', 'ULT_MOUNTED, mounted, "Mounted", 200)',
             'ULT_MOUNTED, mounted, "Mounted", 100)')
        edit('common/pp_rules.c', 'ULT_BATTLE_TANK, battle_tank, "Battle Tank", 600)',
             'ULT_BATTLE_TANK, battle_tank, "Battle Tank", 400)')
    edit('common/frame.c', 'Sys_Nanosleep(850000);', '/* Offline timedemo */')
    edit('server/sv_init.c', 'NET_Config((maxclients->value > 1));', 'NET_Config(false);')
    # There is no human client to release the commands queued after +map.
    edit('server/sv_init.c', 'Cbuf_CopyToDefer();', '/* Execute addbot commands now. */')
    edit('game/g_main.c', 'randk_seed();', '''randk_seed();
    for (int skip = atoi(getenv("FFA_SKIP")); skip > 0; --skip) randk();''')
    edit('game/g_main.c', 'static void\nExitLevel(void)\n{',
         (HERE / 'trial.inc').read_text() + '\nstatic void\nExitLevel(void)\n{\n'
         '    if (TrialFinish()) { gi.AddCommandString("quit\\n"); return; }')
    edit('game/g_main.c', 'g_physframe++;', 'g_physframe++;\n    TrialStart();')
    qm = 'game/player/quartermaster.c'
    if rotation:
        # Preserve the regular combat style exactly, including its weapon ranking.
        edit('game/g_bot_brain.c', 'if (base->variation > 0)',
             'styles[slot].style.variation = 0;\n\tif (styles[slot].style.variation > 0)')
        edit('game/g_main.c', 'if (!expected || strcmp(Brain_Style(bot)->name, expected))',
             'if (!expected || Brain_Style(bot)->variation || strcmp(Brain_Style(bot)->name, expected))')
        tag = 'static void QM_BotHumanShop(edict_t *bot);'
        edit(qm, tag, (HERE / 'rotation.inc').read_text() + '\n' + tag)
        tag = 'QM_ApplyLoadout(client);'
        edit(qm, tag, tag + '''
	if ((ent->svflags & SVF_BOT) && !strcmp(getenv("FFA_MODE"), "grant"))
		TrialGrant(ent);''')
        tag = 'const bot_personality_t *style = BotCombat_Personality(bot);'
        edit(qm, tag, '''bot_personality_t shopper = *BotCombat_Personality(bot);
    int gear_count;
    shopper.shop = TrialGear(bot, &gear_count);
    const bot_personality_t *style = &shopper;''')
        # Paid subset trials leave unassigned slots empty. A common upgrade
        # order keeps bots without an ultimate on the same priorities.
        edit(qm, 'qboolean regular = style->shop.ultimate == ULT_NONE;', 'qboolean regular = false;')
        edit(qm, 'int slots = QM_PerkLimit() - QM_CountBits(keep);',
             'int slots = gear_count;')
        edit(qm, 'if (plan->ultimate)\n\t{', 'if (gear_count)\n\t{')
        edit(qm, 'QM_BotSlotChoice(slot, false, 0);', '-1;')
    edit(qm, 'static void\nQM_BotHumanShop(edict_t *bot)\n{',
         'static void\nQM_StockHumanShop(edict_t *bot)\n{')
    tag = 'static void\nQM_BotShop(edict_t *bot)\n{'
    edit(qm, tag, (HERE / 'shop.inc').read_text() + '\n' + tag)
    tag = 'QM_LogBotPurchase(edict_t *bot, const char *name, int cost)\n{'
    edit(qm, tag, tag + r'''
    gi.dprintf("FFA buy %d %.2f %d %d %d %d %s\n", (int)(bot - g_edicts - 1),
        level.intermissiontime ? level.intermissiontime : level.time, !!level.intermissiontime,
        bot->client->deathmatch_round.stats[DM_FRAGS], cost,
        bot->client->quartermaster.progress.sprues, name);''')
    tag = '/* Spend first so instant frags count towards the next charge. */'
    edit('game/player/deathmatch.c', tag, tag + r'''
    gi.dprintf("FFA use %d %.2f %s\n", (int)(player - g_edicts - 1), level.time, pp_ultimates[ultimate].key);''')
    (dest / 'release/baseq2').mkdir(parents=True)
    env = os.environ.copy()
    for key in ('DEBUG', 'ASAN', 'UBSAN'):
        env.pop(key, None)
    subprocess.run(['make', '-s', '-j4', 'QUIET=1', 'release/q2ded', 'release/baseq2/game.so'],
                   cwd=dest, env=env, check=True)
    return dest / 'release'


def play(base, output, arena, suite, rounds, seed, fps, nav, skill, reprice=False, *, rotation=None, trial_prices=None):
    if trial_prices is None:
        trial_prices = TRIAL_PRICES
    name = f'{arena}-{suite}-{seed}' + ('-trial' if reprice else '')
    log = output / (name + '.log')
    rng = random.Random(seed)
    if rotation is None:
        plans = PLANS[suite].copy()
        rng.shuffle(plans)
    else:
        mode, plans = rotation
    meta = dict(arena=arena, suite=suite, rounds=rounds, seed=seed, fps=fps, nav=nav,
                skill=skill, plans=plans, skip=rng.randrange(1000000), prices=trial_prices if reprice else {})
    start = time.monotonic()
    with tempfile.TemporaryDirectory(prefix='pp-ffa-') as work:
        root = Path(work)
        data = root / 'baseq2'
        data.mkdir()
        shutil.copy(base / 'q2ded', root)
        (data / 'game.so').symlink_to(base / 'baseq2/game.so')
        for pack in ('plastic-platoon.pk3', 'operation-tile-tide.pk3', 'operation-toy-room.pk3'):
            target = ROOT / 'release/baseq2' / pack
            if not target.is_file():
                raise FileNotFoundError(target)
            (data / pack).symlink_to(target)
        settings = dict(deathmatch=1, sv_matchmode=0, sv_team_deathmatch=0, maxclients=len(plans)+1,
                        dmflags=32, fraglimit=50, timelimit=0, timedemo=1, fixedtime=1000000//fps,
                        sv_fps=fps, bot_difficulty=skill, bot_nav_msec=nav, sv_match_log=0)
        if reprice:
            (data / 'rulesets').mkdir()
            (data / 'rulesets/trial.json').write_text(json.dumps(trial_prices))
            settings['sv_ruleset'] = 'trial'
        cmd = ['stdbuf', '-oL', str(root / 'q2ded'), '-portable']
        for key, val in settings.items():
            cmd += ['+set', key, str(val)]
        # Keep the roster out of the engine's 50-argument command line.
        cmd += ['+map', 'pp_' + arena, '+exec', 'trial.cfg']
        commands = []
        env = dict(os.environ, FFA_ROUNDS=str(rounds), FFA_SKIP=str(meta['skip']))
        if rotation:
            meta.update(mode=mode, personality='regular', variation=0)
            env['FFA_MODE'] = mode
        for slot in range(len(plans), 0, -1):
            plan = plans[slot-1]
            style = plan.removeprefix('style_') if suite == 'personalities' else 'regular'
            env[f'FFA_PLAN_{slot}'] = 'stock' if suite == 'personalities' else plan
            if rotation:
                env[f'FFA_GEAR_{slot}'] = plan
                env[f'FFA_PLAN_{slot}'] = 'bank' if mode == 'grant' or plan == 'bank' else 'stock'
            env[f'FFA_STYLE_{slot}'] = style
            commands.append(f'addbot B{slot:02d} blue {style} {skill}')
        (data / 'trial.cfg').write_text('\n'.join(commands) + '\n')
        print('start', name, rounds, flush=True)
        with log.open('x') as out:
            print('FFA meta', json.dumps(meta), file=out, flush=True)
            subprocess.run(cmd, cwd=root, env=env, stdout=out, stderr=subprocess.STDOUT,
                           stdin=subprocess.DEVNULL, timeout=300*rounds, check=True)
        contents = log.read_text(errors='replace')
        if contents.count('Score limit hit.') != rounds or contents.count('FFA end ') != rounds*len(plans):
            raise ValueError(f'Incomplete series, inspect {log}')
        print('done', name, round(time.monotonic()-start, 1), flush=True)


def study():
    """(arena, suite, rounds, seed, fps, nav, skill, reprice) for the full experiment."""
    for i, arena in enumerate(MAPS):
        yield arena, 'stock', 6 if i else 26, 1000*i+1, 40, 1, 'brutal', False
        yield arena, 'check', 7 if i else 9, 1000*i+401, 40, 1, 'brutal', False
    for seed in (1, 2):
        for suite, rounds, offset in [('perks', 9, 100), ('ults', 11, 200), ('tracks', 11, 300)]:
            yield 'playroom', suite, rounds, offset+seed, 40, 1, 'brutal', False
    yield 'playroom', 'check', 9, 401, 40, 1, 'brutal', True
    for reprice in (False, True):
        yield 'playroom', 'builds', 10, 501, 40, 8, 'brutal', reprice


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('output', type=Path)
    ap.add_argument('--study', action='store_true', help='Run the full fixed study instead of individual series')
    ap.add_argument('--maps', nargs='+', choices=MAPS, default=['playroom'])
    ap.add_argument('--suites', nargs='+', choices=PLANS, default=['stock'])
    ap.add_argument('--rounds', type=int, default=6)
    ap.add_argument('--jobs', type=int, default=3)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--reprice', action='store_true', help='Apply the temporary three-price trial')
    ap.add_argument('--fps', type=int, choices=[10,20,40], default=40)
    ap.add_argument('--nav', type=int, choices=range(1,21), default=1)
    ap.add_argument('--skill', choices='easy normal hard brutal'.split(), default='brutal')
    args = ap.parse_args()
    if min(args.rounds, args.jobs) < 1:
        ap.error('rounds and jobs must be positive')
    experiments = list(study()) if args.study else [
        (arena, suite, args.rounds, args.seed + MAPS.index(arena)*1000 + list(PLANS).index(suite)*100,
         args.fps, args.nav, args.skill, args.reprice)
        for arena in args.maps for suite in args.suites]
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='pp-build-') as tmp:
        base = build(Path(tmp))
        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            tasks = [pool.submit(play, base, args.output, *params) for params in experiments]
            for task in tasks:
                task.result()


if __name__ == '__main__':
    main()
