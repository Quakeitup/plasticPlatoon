"""Run zombies.py DIR build economy final extended, then zombie_economy.py DIR [SECOND_DIR]."""
from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
from statistics import mean, median
import sys
from zipfile import ZipFile, ZIP_DEFLATED

from zombies import ECONOMIES, MUT, ULT, TRACKS, PRICE, OLD_PRICE
from zombie_stats import read, contrast

CASES = dict(ECONOMIES, final=(10, 10))
SLOTS = range(1, 13)


def trial(path):
    lines = path.read_text(errors='replace').splitlines()
    meta = json.loads(lines[0][8:])
    case = meta['kit']
    seed = meta['seed']
    length = 24 if case == 'extended' else 12
    base, bonus = CASES['final' if case == 'extended' else case]
    price = OLD_PRICE if case == 'original' else PRICE
    assert meta['mode'] == 'stock' and meta['arena'] == 'playroom'
    assert lines.count(f"ZE rules {base} {bonus} {price['lunge']}") == length
    rounds = read(path)
    assert len(rounds) == length and {r['first'] for r in rounds} == set(SLOTS)
    players = {i: dict(case=case, seed=seed, slot=i, earned=0, infections=0,
                       opener_bonus=0, mutations=0, ultimate='', uses=0, tiers=0,
                       first_purchase_round='', first_ult_round='', full_kit_round='',
                       first_purchase_sec='', first_ult_sec='') for i in SLOTS}
    rows = []
    buys = []
    for r in rounds:
        credit = [(t, i, a) for t, i, a in r['turns'] if a]
        opener = bool(credit and credit[0][2] == r['first'])
        rows.append(dict(case=case, seed=seed, round=r['round'], opener=r['first'],
                         win=r['win'], seconds=r['seconds'], turns=len(r['turns']),
                         credited=len(credit), rail=0, rail_first=0, opener_first=int(opener),
                         first_turn_sec=r['turns'][0][0] if r['turns'] else '',
                         first_credited_sec=credit[0][0] if credit else '',
                         earned=0, purchases=len(r['buys']), uses=len(r['uses']), tiers=0))
        for t, i, a in credit:
            players[a]['infections'] += 1
        if opener:
            players[r['first']]['opener_bonus'] += bonus
        for t, i, item, cost, balance, ended in r['buys']:
            assert not ended or t <= r['seconds'] + 4
            p = players[i]
            seconds = round(r['elapsed'] + min(t, r['seconds']), 1)
            buys.append(dict(case=case, seed=seed, slot=i, item=item, cost=cost,
                             round=r['round'], in_break=ended, active_seconds=seconds, balance=balance))
            if not p['first_purchase_round']:
                p.update(first_purchase_round=r['round'], first_purchase_sec=seconds)
            if item in MUT:
                p['mutations'] += 1
            else:
                assert item in ULT and not p['ultimate']
                p.update(ultimate=item, first_ult_round=r['round'], first_ult_sec=seconds)
            if p['mutations'] == 2 and p['ultimate']:
                p['full_kit_round'] = r['round']
        for t, i, item in r['uses']:
            assert players[i]['ultimate'] == item
            players[i]['uses'] += 1
    tracks = set()
    for j, line in enumerate(lines):
        if line.startswith('ZT start '):
            nr = int(line.split()[2])
            row = rows[nr-1]
            first = True
            paid = False
        elif line.startswith('ZE earn '):
            _, _, frame, i, value = line.split()
            players[int(i)]['earned'] += int(value)
            row['earned'] += int(value)
        elif line.startswith('ZE tier '):
            _, _, frame, i, track, value = line.split()
            i = int(i)
            name = TRACKS[int(track)]
            assert case in ('final', 'extended') and int(value) == 50 and (i, name) not in tracks
            assert players[i]['full_kit_round'] and players[i]['full_kit_round'] <= nr
            tracks.add((i, name))
            row['tiers'] += 1
            players[i]['tiers'] += 1
        elif line.startswith('ZE rail '):
            _, _, frame, victim, rail, entity = line.split()
            _, _, f, v, attacker = lines[j+1].split()
            assert (frame, victim) == (f, v)
            if int(rail):
                assert entity == 'func_railcar' and attacker == '0'
                assert lines[j-1] == f'B{int(victim):02d} was squished.'
                row['rail'] += 1
                row['rail_first'] += int(first)
            if int(attacker):
                amount = base + (bonus if not paid and int(attacker) == row['opener'] else 0)
                assert lines[j-1].startswith(f'ZE earn {frame} {attacker} ')
                assert int(lines[j-1].split()[-1]) >= amount
                paid = True
            first = False
    assert sum(r['turns'] for r in rows) == sum(l.startswith('ZE rail ') for l in lines)
    return meta['skip'], rows, list(players.values()), buys


def summarize(case, rounds, players, buys):
    def total(key):
        return sum(r[key] for r in rounds)
    def count(key):
        return sum(bool(p[key]) for p in players)
    return dict(case=case, rounds=len(rounds), zombie_wins=total('win'),
                win_pct=round(100*total('win')/len(rounds), 1),
                active_minutes=round(total('seconds')/60, 1),
                median_seconds=median(r['seconds'] for r in rounds),
                earned_per_bot=round(mean(p['earned'] for p in players), 1),
                buyers=count('first_purchase_round'), purchases=len(buys),
                first_buy_round=median(p['first_purchase_round'] for p in players if p['first_purchase_round']),
                first_buy_minutes=round(median(p['first_purchase_sec'] for p in players if p['first_purchase_round'])/60, 1),
                ult_owners=count('ultimate'), ult_users=count('uses'), uses=total('uses'),
                first_ult_minutes=round(median(p['first_ult_sec'] for p in players if p['ultimate'])/60, 1),
                full_kits=count('full_kit_round'), tier_buyers=count('tiers'), tiers=total('tiers'),
                turns=total('turns'), credited=total('credited'), rail=total('rail'),
                rail_first=total('rail_first'), opener_first=total('opener_first'))


def main(sources):
    out = Path('output/zombie-economy')
    out.mkdir(parents=True, exist_ok=True)
    files = [path for base in sources for path in Path(base).glob('playroom-stock-*.log')
             if path.name.split('-')[2] in CASES]
    series = defaultdict(dict)
    seeds = {}
    for f in files:
        skip, rows, players, buys = trial(f)
        case, seed = rows[0]['case'], rows[0]['seed']
        assert seed not in series[case] and seeds.setdefault(seed, skip) == skip
        series[case][seed] = rows, players, buys
    data = defaultdict(list)
    for case in CASES:
        assert set(series[case]) == set(range(12)), case
        groups = [series[case][i] for i in range(12)]
        rounds, players, buys = [[row for g in groups for row in g[i]] for i in range(3)]
        data['rounds'].extend(rounds)
        data['players'].extend(players)
        data['purchases'].extend(buys)
        stats = summarize(case, rounds, players, buys)
        data['summary'].append(stats)
        print(stats)
        purchases = Counter(b['item'] for b in buys)
        for name in MUT + ULT[1:]:
            data['items'].append(dict(case=case, item=name, buyers=purchases[name],
                cost=(OLD_PRICE if case == 'original' else PRICE)[name],
                uses=sum(p['uses'] for p in players if p['ultimate'] == name) if name in ULT else ''))
    # Rounds share wallets and players. Pair entire series, not individual rounds.
    for left, right in [('original', 'prices'), ('prices', 'double'), ('double', 'bonus'),
                        ('bonus', 'final'), ('original', 'final')]:
        for metric in ('win_pct', 'seconds', 'earned', 'buyers', 'ult_owners', 'uses'):
            def measure(group):
                rounds, players, buys = group
                if metric == 'win_pct':
                    return 100 * mean(r['win'] for r in rounds)
                if metric == 'seconds':
                    return mean(r['seconds'] for r in rounds)
                if metric == 'earned':
                    return mean(p['earned'] for p in players)
                if metric == 'buyers':
                    return sum(bool(p['first_purchase_round']) for p in players)
                if metric == 'ult_owners':
                    return sum(bool(p['ultimate']) for p in players)
                return sum(p['uses'] for p in players)
            diff = [measure(series[right][i]) - measure(series[left][i]) for i in range(12)]
            delta, width = mean(diff), contrast(diff)
            data['paired'].append(dict(before=left, after=right, metric=metric,
                mean_delta=round(delta, 2), low95=round(delta-width, 2), high95=round(delta+width, 2)))
    for source in sources:
        extra = Path(source) / 'playroom-stock-extended-0.log'
        if extra.exists():
            _, rounds, players, buys = trial(extra)
            data['extended'].append(summarize('extended', rounds, players, buys))
            data['extended_players'].extend(players)
            files.append(extra)
    for name, records in data.items():
        with (out / (name + '.csv')).open('w', newline='') as f:
            writer = csv.DictWriter(f, fieldnames=records[0], lineterminator='\n')
            writer.writeheader()
            writer.writerows(records)
    with ZipFile(out / 'evidence.zip', 'w', ZIP_DEFLATED) as archive:
        for f in sorted(files):
            archive.write(f, 'logs/' + f.name)
        for f in ('zombies.py', 'zombie_stats.py', 'zombie_economy.py'):
            archive.write(Path(__file__).with_name(f), 'tools/balance/' + f)


if __name__ == '__main__':
    main(sys.argv[1:])
