#!/usr/bin/env python3
"""Run the blind bag playtest, or use --capture for a disposable offscreen test."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RELEASE = ROOT / 'release'
OUT = ROOT / 'build/blind-bags'
SLOTS = ('soldier', 'weapon', 'tank', 'zombie')


def stage(runtime, review, zombies=False, standard=False):
    base = runtime/'baseq2'
    (base/'rulesets').mkdir(exist_ok=True, parents=True)
    for name in ['quake2', 'baseq2/game.so', 'ref_gl3.so', 'ref_gl1.so']:
        shutil.copy2(RELEASE/name, runtime/name)
    # Retire only the obsolete playtest symlink left by the standalone trial.
    old_pack = base/'blind-bags.pk3'
    if old_pack.is_symlink() and old_pack.resolve() == OUT/'blind-bags.pk3':
        old_pack.unlink()
    for path in (RELEASE/'baseq2/plastic-platoon.pk3',
                 RELEASE/'baseq2/operation-tile-tide.pk3'):
        if not (base/path.name).exists():
            (base/path.name).symlink_to(path)
    shutil.copytree(RELEASE/'baseq2/tuning', base/'tuning', dirs_exist_ok=True)
    rules = dict(starting_weapon='rifle', items=dict(rifle=dict(start=1), heavy_bullets=dict(start=100)),
                 ultimates=dict(resupply=dict(state='equipped'), battle_tank=dict(state='unlocked')),
                 progression=dict(enabled=True, group='blindbags'), economy=dict(starting_sprues=250))
    (base/'rulesets/bags.json').write_text(json.dumps(rules, indent=2))
    settings = dict(name='Scout', skin='soldier/green', sv_ruleset='standard' if standard else 'bags',
                    sv_matchmode=3 if zombies else 0, sv_team_deathmatch=0, deathmatch=1, singleplayer=0, coop=0,
                    maxclients=5, dmflags=528, fraglimit=15, timelimit=0, bot_fill=3 if zombies and not review else 0,
                    r_retexturing=1, public=0, r_vsync=0, vid_maxfps=60, cl_maxfps=60)
    command = [str(runtime/'quake2'), '-portable', '-datadir', str(runtime),
               '+set', 'ip', '127.0.0.1', '+set', 'public', '0']
    if review:
        video = dict(vid_renderer='gl3', vid_fullscreen=0, r_mode=-1,
                     r_customwidth=960, r_customheight=960, s_initsound=0)
        for k, v in video.items():
            command.extend(['+set', k, str(v)])
        settings.update(video, cheats=1, logfile=2, con_notifytime=0, cl_bob=0,
                        cl_blend=0, r_msaa_samples=0, gl3_intensity_2D=1, crosshair=0,
                        cl_mflash_tune_cam_back=-57, cl_mflash_tune_cam_right=49,
                        cl_mflash_tune_cam_up=4, cl_mflash_tune_target_up=3,
                        cl_mflash_tune_lookat=1, cl_mflash_tune_show_viewmodel=0)
    cfg = ''.join(f'set {k} "{v}"\n' for k, v in settings.items())
    if not standard:
        cfg += 'bind F3 "cmd qm_nav collection"\nbind F2 "cmd qm_nav unlocks"\n'
        cfg += 'bind F4 "cmd qm_nav bags"\nbind F5 "addbot"\nbind F6 "kill"\n'
    cfg += 'map pp_tile_tide\n'
    (base/'trial.cfg').write_text(cfg)
    return command + ['+exec', 'trial.cfg']


def capture(runtime, command, output, *, gallery=False):
    sys.path.insert(0, str(ROOT/'tools/performance'))
    from qa_controls import compile_controls, FileControls
    lib, env = compile_controls(runtime, runtime, defines=['PP_MENU_QA'])
    controls = runtime/'commands.txt'
    controls.write_text('')
    env.update(SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='dummy', SDL_HINT_EGL_DEVICE='1',
               LIBGL_ALWAYS_SOFTWARE='1', LP_NUM_THREADS='3', LD_PRELOAD=str(lib),
               XDG_CACHE_HOME=str(runtime/'cache'), PP_COLOR_CONTROLS=str(controls))
    output.mkdir(parents=True, exist_ok=True)
    log = output/(f'{gallery}.log' if gallery else 'console.log')
    base = runtime/'baseq2'
    group = 'main' if gallery == 'standard' else 'blindbags'
    profile = base/'progression'/group/'local1.json'
    # The second process must wait for its own spawn message.
    (base/'qconsole.log').unlink(missing_ok=True)
    with log.open('w') as f:
        game = subprocess.Popen(command, cwd=runtime, stdout=f, stderr=subprocess.STDOUT, env={**os.environ, **env})
    qa = FileControls(controls, log, game, timeout=12)

    def cmd(*commands):
        for text in commands:
            qa.console(text)
        time.sleep(.35)

    def shot(label):
        before = set((base/'scrnshot').glob('*.png'))
        qa.console('screenshot png')
        def complete():
            for file in set((base/'scrnshot').glob('*.png')) - before:
                if file.read_bytes().endswith(b'IEND\xaeB`\x82'):
                    return file
        path = qa.wait(complete, label)
        shutil.copyfile(path, output/(label+'.png'))
        print(label, flush=True)

    try:
        qa.wait(lambda: 'Scout entered the game' in (base/'qconsole.log').read_text(errors='replace')
                if (base/'qconsole.log').exists() else False, 'player profile', timeout=40)
        time.sleep(1.5)
        cmd('cl_bench_pose 0 932 72 60 0 153', 'set r_modulate 1.28', 'set fov 66')

        def nav(*keys):
            cmd(*('cmd qm_nav '+str(k) for k in keys))
            time.sleep(.28)

        def inventory():
            return json.loads(profile.read_text())['blind_bags']

        def expect(soldier=0, weapon=0, tank=0, zombie=0):
            chosen = (soldier, weapon, tank, zombie)
            qa.wait(lambda: tuple(inventory()[s]['equipped'] for s in SLOTS) == chosen,
                    f'equipped {chosen}')
            key = f'bb{soldier}{weapon}{tank}0_' if soldier or weapon or tank else ''
            qa.wait(lambda: qa.state()['clients'][0]['body_skin'] == f'soldier/{key}green',
                    'player configstring')
            color = f'bag{soldier:02d}' if soldier else 'green'
            assert qa.state()['clients'][0]['body_image'] == f'players/soldier/colors/body_{color}.png'

        def portrait(name):
            cmd('set vid_gamma 1.65', 'set cl_mflash_tune_mode 1')
            shot(name)
            cmd('set cl_mflash_tune_mode 0', 'set vid_gamma 1.2')

        def press(*keys):
            for key in keys:
                qa.action('key ' + key)
                time.sleep(.4)

        def screen(row):
            def visible():
                client = qa.state()['clients'][0]
                return client['layouts'] & 4 and f'qmbags {row} ' in client['layout']
            qa.wait(visible, f'collection cursor {row}')

        if gallery == 'standard':
            # Exercise real menu input on standard, with no test bindings.
            expect(3, 8, 2, 5)
            assert qa.state()['clients'][0]['layouts'] & 0x8000
            before = json.loads(profile.read_text())['sprues']
            press('Escape', 'Down')
            shot('pause')
            press('Return')
            screen(1)
            shot('main-collection')
            press('C')
            screen(65)
            shot('main-unlocks')
            press('B')
            screen(0)
            shot('main-bags')
            press('C', 'Right', 'Right', 'Return')
            screen(3)
            expect(0, 8, 2, 5)
            press('Down', 'Left', 'Left', 'Left')
            screen(16)
            shot('main-gold')
            press('Escape')
            qa.wait(lambda: not qa.state()['clients'][0]['layouts'] & 4, 'resume via Escape')
            assert json.loads(profile.read_text())['sprues'] == before
            shot('main-pistol')
            portrait('main-player')
            return
        if gallery == 'field':
            expect(3, 8, 2, 8)
            cmd('ultimate')
            def driven():
                entities = qa.record('enemy_state', 'PP_COLOR_ENEMIES ')['entities']
                return sum('plastic_tank/' in e['model'] and bool(e['flags'] & 0x00400000)
                           for e in entities) == 2
            time.sleep(.6)
            cmd('+use')
            cmd('-use')
            qa.wait(driven, 'driver owns both hull and turret')
            press('Escape', 'Down', 'Return')
            screen(1)
            press('Down', 'Down', 'Return')
            expect(3, 8, 1, 8)
            press('Right', 'Return', 'Escape')
            expect(3, 8, 2, 8)
            qa.wait(driven, 'still driving after using the collection')
            cmd('set vid_gamma 1.55', 'set fov 92')
            shot('driving')
            return
        if gallery == 'zombies':
            def logged(phrase):
                return phrase in (base/'qconsole.log').read_text(errors='replace')
            press('Escape', 'Down')
            shot('zombies-pause')
            press('Return')
            screen(1)
            press('B')
            screen(0)
            shot('zombies-bags')
            press('D')
            shot('zombies-tabs')
            press('Escape')
            cmd('notarget', 'addbot', 'addbot', 'addbot')
            qa.wait(lambda: logged('Zombies round 1 started'), 'infection', timeout=50)
            if not logged('Scout is the first zombie'):
                # Convert a survivor to infected while teammates keep the round live.
                for _ in range(40):
                    cmd('cmd kill')
                    if logged('Scout turned into a zombie'):
                        break
                else:
                    raise RuntimeError('Could not enter the infected team')
                for _ in range(40):
                    cmd('cmd qm_nav open', 'cmd qm_nav spawn')
                    if qa.state()['clients'][0]['body_skin'] == 'soldier/bb0008_gray':
                        break
            qa.wait(lambda: qa.state()['clients'][0]['body_skin'] == 'soldier/bb0008_gray',
                    'infected uniform after map change')
            cmd('cl_bench_pose 0 932 72 60 0 153', 'set fov 66')
            time.sleep(1)
            portrait('infected')
            nav('collection', 'down', 'down', 'down', 'left', 'select')
            qa.wait(lambda: qa.state()['clients'][0]['body_skin'] == 'soldier/gray', 'live infected reset')
            nav('select', 'close')
            qa.wait(lambda: qa.state()['clients'][0]['body_skin'] == 'soldier/bb0008_gray', 'live infected equip')
            return
        if gallery == 'complete':
            # Restore a mixed kit, craft the last item and verify duplicate handling.
            expect(3, 8, 2, 5)
            nav('open', 'collection', 'down', 'down', 'down', 'left')
            shot('last-tile')
            nav('select', 'select')
            expect(3, 8, 2, 8)
            assert inventory()['pellets'] == 0
            shot('complete')
            nav('unlocks', 'down')
            nav('left')
            shot('all-complete')
            nav('bags', 'select')
            qa.wait(lambda: inventory()['pellets'] == 1, 'duplicate')
            shot('duplicate')
            nav('bags', 'select')
            assert json.loads(profile.read_text())['sprues'] == 200
            return
        if gallery:
            nav('bags')
            shot('shop')
            nav('up', 'down')
            nav('left')
            shot('all-locked')
            nav('select')
            shot('craft')
            nav('select')
            shot('gold-reveal')
            assert inventory()['pellets'] == 0 and inventory()['weapon']['owned'] == 205
            nav('select')
            expect(weapon=8)
            shot('collection')
            nav('unlocks', 'down')
            nav('left')
            shot('all-unlocks')
            nav('close')
            portrait('green-gold')
            shot('rifle-gold')
            nav('open', 'collection', 'right', 'right')
            shot('preview')
            expect(weapon=8)
            nav('select')
            expect(3, 8)
            shot('paired')
            nav('close')
            portrait('tiger-gold')
            shot('tiger-rifle')
            nav('open', 'collection', 'down', 'down', 'right', 'select')
            expect(3, 8, 2)
            shot('tank')
            nav('down', 'right', 'right', 'right', 'select')
            expect(3, 8, 2, 5)
            shot('zombie')
            nav('collection', 'right', 'right', 'select')
            expect(0, 8, 2, 5)
            nav('down', 'left', 'left', 'left')
            shot('restored')
            nav('up', 'right', 'right', 'right', 'select')
            expect(3, 8, 2, 5)
            nav('close')
            return

        time.sleep(.8)
        portrait('standard')
        nav('bags')
        shot('counter')
        nav('down')
        shot('empty')
        nav('up', 'select')
        shot('reveal')
        data = json.loads(profile.read_text())
        print(data['blind_bags'], flush=True)
        masks = [inventory()[s]['owned'] for s in SLOTS]
        assert data['sprues'] == 225 and sum(m.bit_count() for m in masks) == 1
        nav('select')
        expect(*(m.bit_length() for m in masks))
        shot('equipped')
        nav('bags')
        shot('cosmetic-only')
        nav('close')
        # Respawn and suicide delays use server frames, which can lag wall
        # time on a software renderer. Wait for the server to acknowledge.
        for _ in range(30):
            cmd('cmd kill')
            if qa.state()['clients'][0]['pm_type'] in (2, 3):
                break
        else:
            raise RuntimeError('Player did not reach the death screen')
        cmd('cmd qm_nav open', 'cmd qm_nav spawn')
        qa.wait(lambda: 'Blind Bag bonus:' in (base/'qconsole.log').read_text(errors='replace'),
                'spawn bonus', timeout=30)
        time.sleep(1.9)
        shot('bonus')
        expect(*(m.bit_length() for m in masks))
    finally:
        if game.poll() is None:
            qa.console('quit')
            try:
                game.wait(timeout=5)
            except subprocess.TimeoutExpired:
                game.terminate()
                game.wait(timeout=5)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--capture', action='store_true')
    p.add_argument('--only', choices=['menu', 'field'], help='capture a single flow with a prepared profile')
    p.add_argument('--field', action='store_true', help='also drive a tank and spawn infected with bots')
    p.add_argument('--zombies', action='store_true', help='play Zombies with the same saved cosmetics')
    args = p.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    if args.capture:
        with tempfile.TemporaryDirectory(dir=OUT) as folder:
            runtime = Path(folder)
            command = stage(runtime, True)
            # Limit the run to one flow when profiling the menu or field.
            path = runtime/'baseq2/progression/blindbags/local1.json'
            if args.only:
                path.parent.mkdir(parents=True)
                path.write_text(json.dumps(dict(version=1, last_seen=int(time.time()), sprues=225,
                    preferred_ultimate=0, frags=0, deaths=0, ammo=0, health=0, best_streak=0,
                    sprues_found=0, zombie={}, blind_bags={s: {} for s in SLOTS})))
                flows = [('menu', (47, 205, 102, 21))] if args.only == 'menu' else [('field', (255,)*4)]
            else:
                capture(runtime, command, OUT/'captures')
                flows = [('gallery', (47, 77, 102, 21)), ('complete', (255, 255, 255, 127))]
            for name, masks in flows:
                fixture = json.loads(path.read_text())
                # Mix purchases and remaining gaps for the full server inventory.
                full = name in ('complete', 'field')
                fixture.update(owned_perks=1023 if full else 93, preferred_perks=1,
                               owned_ultimates=2046 if full else 100,
                               reinforced_body=5 if full else 2, reinforced_vest=5 if full else 3,
                               bandolier=5, field_training=5 if full else 1, lucky_soldier=5 if full else 0)
                fixture['zombie'].update(owned_mutations=1023 if full else 199, mutations=1,
                                         owned_ultimates=126 if full else 18, ultimate=1)
                bags = fixture['blind_bags']
                bags['pellets'] = 0 if args.only else 5
                selected = (3, 8, 2, 8 if full else 5) if args.only else (0,)*4
                for slot, owned, equipped in zip(SLOTS, masks, selected):
                    bags[slot]['owned'] = owned
                    if name != 'complete':
                        bags[slot]['equipped'] = equipped
                path.write_text(json.dumps(fixture))
                if not args.only:
                    capture(runtime, command, OUT/'captures', gallery=name)
                if name in ('gallery', 'menu'):
                    # Seed a separate, disposable standard profile for the pause-menu test.
                    normal = runtime/'baseq2/progression/main/local1.json'
                    normal.parent.mkdir(exist_ok=True)
                    shutil.copyfile(path, normal)
                    capture(runtime, stage(runtime, True, standard=True), OUT/'captures', gallery='standard')
                    command = stage(runtime, True)
            if args.field or args.only == 'field':
                ruleset = runtime/'baseq2/rulesets/bags.json'
                rules = json.loads(ruleset.read_text())
                rules['ultimates'] = dict(battle_tank=dict(state='equipped'), spawn_charge=100)
                ruleset.write_text(json.dumps(rules))
                capture(runtime, command, OUT/'captures', gallery='field')
                command = stage(runtime, True, zombies=True)
                capture(runtime, command, OUT/'captures', gallery='zombies')
    else:
        runtime = OUT/'play'
        subprocess.run(stage(runtime, False, zombies=args.zombies), cwd=runtime, check=True)


if __name__ == '__main__':
    main()
