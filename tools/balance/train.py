"""Compare Playroom stock runs from zombies.py using one independent match per seed.

Run from the repository root with python3 -B tools/balance/train.py BEFORE NOSE ALL FINAL.
Each directory should contain the 12 playroom-stock-final-*.log files. The
archived logs are grouped by build in output/playroom-train/evidence.zip.
"""
import csv
import json
from pathlib import Path
from statistics import mean, median
import sys
from zipfile import ZipFile, ZIP_DEFLATED

from zombie_stats import contrast, read


def match(path, case, seed):
    lines = path.read_text(errors='replace').splitlines()
    meta = json.loads(lines[0][8:])
    assert meta['seed'] == seed and meta['mode'] == 'stock' and meta['kit'] == 'final'
    assert meta['arena'] == 'playroom' and lines.count('ZE rules 10 10 75') == 12
    rounds = read(path)
    assert len(rounds) == 12 and {r['first'] for r in rounds} == set(range(1, 13))
    rail = set()
    for j, line in enumerate(lines):
        if line.startswith('ZT start '):
            nr = int(line.split()[2])
        if not line.startswith('ZE rail '):
            continue
        _, _, frame, victim, train, source = line.split()
        assert lines[j+1].startswith(f'ZT turn {frame} {victim} ')
        if int(train):
            assert source == 'func_railcar' and lines[j+1].endswith(' 0')
            assert lines[j-1] == f'B{int(victim):02d} was squished.'
            rail.add((nr, int(victim)))
    rows = []
    for r in rounds:
        turns = r['turns']
        nr = r['round']
        humans = 11 - len(turns)
        mins = (sum(t for t, i, a in turns) + humans*r['seconds']) / 60
        rows.append(dict(case=case, seed=seed, round=nr, opener=r['first'], seconds=r['seconds'],
                         win=r['win'], humans=humans, survivor_minutes=round(mins, 4),
                         first_sec=turns[0][0] if turns else '', turns=len(turns),
                         credited=sum(bool(a) for t, i, a in turns),
                         rail=sum((nr, i) in rail for t, i, a in turns),
                         rail_first=int(bool(turns and (nr, turns[0][1]) in rail))))
    assert sum(r['rail'] for r in rows) == len(rail)
    return meta['skip'], rows


def summary(rows):
    def total(key):
        return sum(r[key] for r in rows)
    return dict(case=rows[0]['case'], rounds=len(rows), train_deaths=total('rail'),
                train_first=total('rail_first'), conversions=total('turns'),
                credited=total('credited'), zombie_wins=total('win'), survivors=total('humans'),
                first_sec=round(median(r['first_sec'] for r in rows if r['first_sec'] != ''), 2),
                no_conversions=sum(not r['turns'] for r in rows),
                duration_sec=round(median(r['seconds'] for r in rows), 2),
                survivor_minutes=round(total('survivor_minutes'), 2),
                train_per_100_min=round(100 * total('rail') / total('survivor_minutes'), 2))


def main(before, nose, all_cars, final):
    out = Path('output/playroom-train')
    out.mkdir(parents=True, exist_ok=True)
    summaries, rounds, deltas = [], [], []
    files, streams = {}, {}
    for case, source in [('before', before), ('engine', nose), ('cars', all_cars), ('train', final)]:
        rows = []
        for seed in range(12):
            f = Path(source) / f'playroom-stock-final-{seed}.log'
            skip, group = match(f, case, seed)
            assert streams.setdefault(seed, skip) == skip
            files[f'{case}/{f.name}'] = f
            rows.extend(group)
        summaries.append(summary(rows))
        rounds.extend(rows)
        print(summaries[-1])
    for metric in ('rail', 'rail_first', 'credited', 'win', 'seconds'):
        values = []
        for seed in range(12):
            def result(case):
                return mean(r[metric] for r in rounds if r['seed'] == seed and r['case'] == case)
            values.append(result('train') - result('before'))
        delta, radius = mean(values), contrast(values)
        deltas.append(dict(metric=metric, difference=round(delta, 4), low95=round(delta-radius, 4),
                           high95=round(delta+radius, 4), decreases=sum(d < 0 for d in values)))
    for name, table in [('summary', summaries), ('rounds', rounds), ('paired', deltas)]:
        with (out / (name + '.csv')).open('w', newline='') as f:
            w = csv.DictWriter(f, fieldnames=table[0], lineterminator='\n')
            w.writeheader()
            w.writerows(table)
    with ZipFile(out / 'evidence.zip', 'w', ZIP_DEFLATED) as z:
        for name, f in files.items():
            z.write(f, name)
        for name in ('zombies.py', 'zombie_stats.py', 'train.py'):
            z.write(Path(__file__).with_name(name), 'tools/balance/' + name)


if __name__ == '__main__':
    main(*sys.argv[1:])
