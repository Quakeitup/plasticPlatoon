#!/usr/bin/env python3
"""Reconcile a set of completed FFA trials and export auditable CSVs."""
import argparse
from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
import re
from statistics import mean

from run import PERKS, TRACKS, ULTS

# The network bit order is different from the shop's price order.
BITS = ('item_magnet sprue_spree sticky_boots salvage parachute strapped '
        'grenadier grappling_hook dual_pistols crackshot').split()
IDS = ('none resupply medic ultraspeed mounted hard_shell shockwave power_surge '
       'air_support battle_tank helicopter').split()
FIELDS = ['score', 'frags', 'deaths', 'streak', 'found', 'ammo', 'awards',
          'wallet', 'perks', 'ult', *TRACKS]
KILL = re.compile(r"B\d\d (.+?) B(\d\d)(?:'s (.+))?")


def kit(state):
    items = [p for i, p in enumerate(BITS) if state['perks'] & (1 << i)]
    if state['ult']:
        items.append(IDS[state['ult']])
    return items


def read_series(path):
    lines = path.read_text(errors='replace').splitlines()
    meta = json.loads(lines[0].removeprefix('FFA meta '))
    prices = 'trial' if meta.get('prices') else 'standard'
    slots = range(1, len(meta['plans']) + 1)
    count = meta['rounds']
    granted = meta.get('mode') == 'grant'
    info = dict(arena=meta['arena'], suite=meta['suite'], prices=prices, seed=meta['seed'])
    context = {}
    opened = {}
    closed = {}
    last = {}
    inventory = defaultdict(Counter)
    round_buys = defaultdict(Counter)
    activations = Counter()
    weapons = defaultdict(Counter)
    purchases, uses, rows, kills = [], [], [], []
    elapsed = 0

    def require(condition, message):
        if not condition:
            raise ValueError(f'{path.name}: {message}')

    require(lines.count('Score limit hit.') == count, 'incomplete score-limit series')
    require(f'Deathmatch ruleset: {prices}' in lines, 'unexpected ruleset')
    require(count > 0, 'no rounds')
    require(not granted or count == 1, 'rotation grants require a fresh server per round')
    for line in lines:
        obituary = KILL.fullmatch(line)
        if obituary:
            phrase, killer, weapon = obituary.groups()
            weapons[int(killer)][weapon or phrase] += 1
            continue
        if not line.startswith('FFA ') or line.startswith('FFA meta '):
            continue
        _, event, *parts = line.split()
        if event in ('start', 'end'):
            number, slot = map(int, parts[:2])
            bot, seconds = parts[2], float(parts[3])
            state = dict(zip(FIELDS, map(int, parts[4:]), strict=True))
            require(slot in slots and bot == f'B{slot:02}', f'roster changed at {line}')
            if event == 'start':
                require(number == len(rows)//len(slots)+1 and slot not in opened, line)
                context[slot] = dict(**info, round=number, bot=bot, plan=meta['plans'][slot-1])
                require(not any(state[k] for k in FIELDS[:7]), f'stats not reset at {line}')
                if granted:
                    plan = context[slot]['plan']
                    items = [] if plan == 'bank' else plan.split('+')
                    require(sorted(items) == sorted(kit(state)), f'incorrect grant at {line}')
                    inventory[slot].update(items)
                    last[slot] = {k: state[k] for k in ('perks', 'ult')}
                for key in FIELDS[7:]:
                    require(state[key] == last.get(slot, {}).get(key, 0), f'bad carryover at {line}')
                opened[slot] = state
                continue

            require(number == context[slot]['round'] and slot not in closed, line)
            start = opened[slot]
            buys = round_buys[slot]
            if granted:
                require(not buys and kit(start) == kit(state), f'grant changed at {line}')
            for key in TRACKS:
                require(state[key] == inventory[slot][key] <= 5, f'bad tier at {line}')
            if context[slot]['plan'] == 'bank':
                require(not buys and not state['perks'] and not state['ult'], line)
            require(all(inventory[slot][item] for item in kit(state)), f'unpaid equipment at {line}')
            require(sum(weapons[slot].values()) == state['frags'], f'kill feed mismatch at {line}')
            for weapon, frags in weapons[slot].items():
                kills.append(dict(**context[slot], weapon=weapon, frags=frags))

            earned = state['wallet'] - start['wallet'] + sum(buys.values())
            require(earned >= state['awards'] + state['found'] + state['frags']*5, line)
            closed[slot] = dict(**context[slot], seconds=seconds,
                                cumulative_min=round((elapsed+seconds)/60, 3),
                                **{k: state[k] for k in FIELDS[:7]}, uses=activations[slot],
                                opening_sprues=start['wallet'], earned=earned, spent=sum(buys.values()),
                                closing_sprues=state['wallet'], opening_kit='+'.join(kit(start)),
                                closing_kit='+'.join(kit(state)),
                                **{'start_'+k: start[k] for k in TRACKS}, **{k: state[k] for k in TRACKS})
            last[slot] = state
            if len(closed) == len(slots):
                group = list(closed.values())
                top = max(r['score'] for r in group)
                require(top >= 50 and len({r['seconds'] for r in group}) == 1, line)
                controls = [r['score'] for r in group if r['plan'] == 'bank']
                for row in group:
                    row['winner'] = int(row['score'] == top)
                    row['delta_vs_bank'] = row['score'] - mean(controls) if controls else ''
                rows.extend(group)
                elapsed += seconds
                opened.clear()
                closed.clear()
                round_buys.clear()
                activations.clear()
                weapons.clear()
            continue

        slot, seconds = int(parts[0]), float(parts[1])
        require(slot in opened, line)
        entry = dict(**context[slot], seconds=seconds, cumulative_min=round((elapsed+seconds)/60, 3))
        if event == 'buy':
            intermission, frags, cost, wallet = map(int, parts[2:6])
            item = '_'.join(parts[6:]).lower()
            kind = 'perk' if item in PERKS else 'ultimate' if item in ULTS else 'upgrade'
            require(item in PERKS+ULTS+TRACKS and item not in round_buys[slot], line)
            require(wallet >= 0 and (kind == 'upgrade' or not inventory[slot][item]), line)
            override = meta.get('prices', {}).get(kind+'s', {}).get(item, {})
            require(cost == override.get('cost', cost), line)
            inventory[slot][item] += 1
            round_buys[slot][item] = cost
            purchases.append(dict(**entry, phase='awards' if intermission else 'respawn',
                                  frags=frags, kind=kind, item=item, tier=inventory[slot][item]
                                  if kind == 'upgrade' else '', cost=cost, balance=wallet))
        elif event == 'use':
            require(parts[2] in ULTS and inventory[slot][parts[2]], line)
            activations[slot] += 1
            uses.append(dict(**entry, item=parts[2]))
        else:
            raise ValueError(line)
    require(len(rows) == len(slots)*count and not opened, 'missing snapshots')
    return rows, purchases, uses, kills


def group_by(records, *keys):
    groups = defaultdict(list)
    for row in records:
        groups[tuple(row[k] for k in keys)].append(row)
    return groups


def performance(rows):
    keys = ('arena', 'suite', 'prices', 'plan')
    for group, values in sorted(group_by(rows, *keys).items()):
        record = dict(zip(keys, group))
        for phase in ('all', 'equipped'):
            selected = values
            if phase == 'equipped':
                # Fixed perks/ultimates only. Include full rounds from first spawn.
                plan = record['plan'].split('+')
                if any(k not in PERKS+ULTS for k in plan):
                    continue
                selected = [v for v in values if set(plan) <= set(v['opening_kit'].split('+'))]
                if not selected:
                    continue
            deltas = [v['delta_vs_bank'] for v in selected if v['delta_vs_bank'] != '']
            deaths = sum(v['deaths'] for v in selected)
            yield dict(**record, phase=phase, bot_rounds=len(selected),
                       score=round(mean(v['score'] for v in selected), 2),
                       delta_vs_bank=round(mean(deltas), 2) if deltas else '',
                       kd=round(sum(v['frags'] for v in selected)/deaths, 3) if deaths else '',
                       wins=sum(v['winner'] for v in selected),
                       activations=sum(v['uses'] for v in selected),
                       sprues_per_round=round(mean(v['earned'] for v in selected), 1),
                       seeds=' '.join(str(k) for k in sorted({v['seed'] for v in selected})))


def milestones(rows, purchases):
    keys = ('arena', 'suite', 'prices', 'seed', 'bot', 'plan')
    indexed = group_by(purchases, *keys)
    for group in sorted(group_by(rows, *keys)):
        paid = indexed[group]
        for kind, n, label in [('ultimate', 1, 'first_ult'), ('perk', 1, 'first_perk'),
                               ('perk', 2, 'second_perk'), ('upgrade', 1, 'first_tier'),
                               ('upgrade', 1, 'first_tier_v')]:
            candidates = [v for v in paid if v['kind'] == kind and
                          (label != 'first_tier_v' or v['tier'] == 5)]
            hit = candidates[n-1] if len(candidates) >= n else {}
            yield dict(zip(keys, group), milestone=label, item=hit.get('item', ''),
                       round=hit.get('round', ''), minutes=hit.get('cumulative_min', ''),
                       phase=hit.get('phase', ''))


def export(folder, name, data):
    data = list(data)
    with (folder / f'{name}.csv').open('w', newline='') as f:
        if data:
            writer = csv.DictWriter(f, fieldnames=data[0].keys())
            writer.writeheader()
            writer.writerows(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs', type=Path)
    ap.add_argument('output', type=Path)
    args = ap.parse_args()
    logs = sorted(args.logs.glob('*.log'))
    if not logs:
        ap.error('No trial logs found')
    rows, purchases, uses, kills = [], [], [], []
    for log in logs:
        a, b, c, d = read_series(log)
        rows.extend(a)
        purchases.extend(b)
        uses.extend(c)
        kills.extend(d)
    args.output.mkdir(parents=True, exist_ok=True)
    export(args.output, 'rounds', rows)
    export(args.output, 'purchases', purchases)
    export(args.output, 'activations', uses)
    export(args.output, 'weapons', kills)
    export(args.output, 'performance', performance(rows))
    export(args.output, 'milestones', milestones(rows, purchases))
    matches = group_by(rows, 'arena', 'suite', 'prices', 'seed', 'round')
    print(f'{len(logs)} series, {len(matches)} rounds, {len(rows)} bot-rounds, '
          f'{sum(r["frags"] for r in rows)} frags, {len(purchases)} purchases, {len(uses)} uses, '
          f'{sum(v[0]["seconds"] for v in matches.values())/3600:.2f} game hours')


if __name__ == '__main__':
    main()
