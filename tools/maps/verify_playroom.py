#!/usr/bin/env python3
"""Compare the optimized Playroom with the original arena and check its portable pack."""

from collections import Counter
from copy import copy
from math import cos, sin, tau
from zipfile import ZipFile

from build_endline import BASE, ROOT
from map_inventory import bsp_inventory
from toy_room_crossing import BELL
from verify_sandkeep import BSP, PLAYER_MINS, SOLID, parse_entities, vec
from verify_temple import Collision
from verify_toy_room import opaque


def placements(entities):
    return Counter((k['classname'], vec(k['origin'])) for k in (e['keys'] for e in entities)
                   if k['classname'].startswith(('info_player_', 'weapon_', 'ammo_', 'item_')))


def check_cover(bsp):
    markers = 0
    for entity, index, offset in bsp.bmodels:
        if entity['keys']['classname'] != 'func_occluder':
            continue
        model = bsp.models[index]
        bounds = tuple(v + offset[i % 3] for i, v in enumerate(model[:6]))
        inset = tuple(v + (1 if i < 3 else -1) for i, v in enumerate(model[:6]))
        if (model[-1] or not opaque(bsp, model[9], inset)
                or not opaque(bsp, bsp.models[0][9], bounds)):
            raise ValueError(f'Visible or unsupported occluder at {bounds}')
        markers += 1
    if markers != 52:
        raise ValueError(f'Expected 52 authored occluders, got {markers}')
    return markers


def gameplay_brushes(bsp):
    result = []
    for entity in bsp.entities:
        keys = entity['keys']
        if keys['classname'] in ('func_railcar', 'trigger_push', 'func_mortar_sky'):
            model = bsp.models[int(keys['model'][1:])]
            # Wheel bevels account for less than 1/32 unit in the old bounds.
            settings = {k: v for k, v in keys.items() if not k.startswith('_tb_') and k != 'model'}
            result.append((settings, tuple(round(v, 1) for v in model[:6])))
    return result


def check_basket(original, current):
    # Trace toward the ball at three heights. A folded wicker panel can
    # stick out by tens of units while leaving the rim and trigger intact.
    for z in (36, 76, 110):
        for i in range(64):
            angle = tau * i / 64
            start = (-920 + 124 * cos(angle), -568 + 124 * sin(angle), z)
            end = (-920, -568, z)
            old, new = (level.ray(start, end) for level in (original, current))
            if not old or not new or abs(old['fraction'] - new['fraction']) * 124 > 0.1:
                raise ValueError(f'Basket wall changed along ray from {start}')


def check_layout(original, bsp, source):
    # Compare every loadout and shelf against the published pre-optimization
    # map, including the later additions to the closet and the jump pads.
    points = placements(bsp.entities)
    if points != placements(source) or points != placements(original.entities):
        raise ValueError('Starts or pickups differ from the source or original Playroom')
    if gameplay_brushes(original) != gameplay_brushes(bsp):
        raise ValueError('Train, jump pad or mortar sky settings or bounds changed')

    # Only the train contributes moving collision. Compare support directly
    # with this Playroom revision, including items hanging above the floor.
    original, bsp = copy(original), copy(bsp)
    for level in (original, bsp):
        level.bmodels = [m for m in level.bmodels if m[0]['keys']['classname'] == 'func_railcar']
    baseline, collision = Collision(original), Collision(bsp)
    check_basket(baseline, collision)
    cargo = Counter()
    for (name, origin), count in points.items():
        if count != 1:
            raise ValueError(f'Duplicate {name} at {origin}')
        x, y, z = origin
        if name == 'info_player_intermission':
            if bsp.point_contents(origin) & SOLID:
                raise ValueError('Intermission camera inside a solid')
            continue
        if name.startswith('info_player_'):
            hit = collision.hit(origin, PLAYER_MINS, (16, 16, 42))
        else:
            size = 6 if name == 'item_sprue' else 15
            hit = collision.hit(origin, (-size,) * 3, (size,) * 3)
        if hit:
            raise ValueError(f'{name} at {origin} intersects {hit}')
        floors = [level.segment_hits(origin, (x, y, -64)) for level in (original, bsp)]
        if not all(floors):
            raise ValueError(f'No floor under {name} at {origin}')
        old, new = (hits[0] for hits in floors)
        delta = abs(old['fraction'] - new['fraction']) * (z + 64)
        if bool(old['model']) != bool(new['model']) or delta > 0.1:
            raise ValueError(f'Support changed for {name} at {origin}')
        # Several tight pickups are reached from the side in the original.
        # Preserve standing room wherever the original has it.
        feet = z - new['fraction'] * (z + 64)
        standing = (x, y, feet - PLAYER_MINS[2] + 0.1)
        if collision.hit(standing) and not baseline.hit(standing):
            raise ValueError(f'Lost standing room for {name} at {origin}')
        if new['model']:
            cargo[name] += 1
    if cargo != Counter(weapon_rocketlauncher=1, ammo_rockets=2, item_health_large=1):
        raise ValueError(f'Unexpected railcar cargo {cargo}')


def verify(map_id, package, config, archives=()):
    member = f'maps/{map_id}.bsp'
    path = BASE / member
    original = BSP(BASE / 'maps/pp_playroom_backup.bsp')
    stats = bsp_inventory(path, require_release=True, require_full_vis=True)
    bsp = BSP(path)
    if len(bsp.faces) >= len(original.faces) or len(bsp.nodes) >= len(original.nodes):
        raise ValueError('Expected fewer faces and BSP nodes than the original Playroom')
    markers = check_cover(bsp)
    source = parse_entities((ROOT / 'maps/source' / f'{map_id}.map').read_text())
    check_layout(original, bsp, source)
    with ZipFile(BASE / package) as pack:
        if pack.testzip():
            raise ValueError('Damaged Playroom package')
        for name in (member, config, 'sound/' + BELL, *archives):
            if pack.read(name) != (BASE / name).read_bytes():
                raise ValueError(f'Stale package entry: {name}')
        if f'map {map_id}'.encode() not in pack.read(config).splitlines():
            raise ValueError('Wrong map in Deathmatch preset')
        for level in (bsp, *(BSP(BASE / name) for name in archives)):
            for info in level.texinfo:
                material = info[-2].split(b'\0')[0].decode('ascii')
                pack.getinfo(f'textures/{material}.wal')
        for side in ('bk', 'dn', 'ft', 'lf', 'rt', 'up'):
            pack.getinfo(f'env/pp_window_yard{side}.png')
    print(f'{map_id} layout, basket, train, {markers} occluders, lighting and package OK')
    print(f"{len(bsp.faces)} faces, {stats['clusters']} clusters, "
          f"{stats['pvs_visible_fraction_mean']:.1%} visible on average")


if __name__ == '__main__':
    verify('pp_playroom', 'operation-toy-room.pk3', 'toy_room_dm.cfg',
           ('maps/pp_toy_room.bsp', 'maps/pp_playroom_backup.bsp'))
