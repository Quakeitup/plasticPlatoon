#!/usr/bin/env python3
"""Probe the compiled alpha with the standing player hull and verify its package."""

from collections import Counter
from math import ceil, dist
from pathlib import Path
from zipfile import ZipFile

from verify_sandkeep import BSP, parse_entities, vec
from verify_temple import Collision

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / 'baseq2'

# Floor waypoints. Ray tests resolve the stair treads and sloped surfaces.
ROUTES = {
    'floor circuit': [
        (-728, -736, 0),
        (320, -736, 0),
        (320, -596, 0),
        (904, -596, 0),
        (904, 16, 0),
        (940, 16, 0),
        (940, 744, 0),
        (-940, 744, 0),
        (-940, 16, 0),
        (-728, 16, 0),
        (-728, -736, 0),
    ],
    'low crossing': [(-940, 16, 0), (940, 16, 0)],
    'under couch': [(-728, -600, 0), (-984, -600, 0), (-984, 16, 0), (-728, 16, 0)],
    'under table lengthwise': [(-516, -736, 0), (-516, 16, 0)],
    'under table across': [(-984, -424, 0), (-320, -424, 0)],
    'west cubby': [(-916, 384, 0), (-1000, 384, 0), (-1090, 384, 16)],
    'south bookcase': [(484, -596, 0), (484, -708, 0), (484, -832, 16)],
    'media cabinet': [(904, -400, 0), (972, -400, 0), (1090, -400, 16)],
    'under bridge': [(0, 16, 0), (0, 744, 0)],
    'midfield': [(-432, 376, 0), (432, 376, 0)],
    'storybooks and fort': [(0, -736, 0), (0, -640, 0), (0, -192, 224), (0, 144, 224)],
    'bench bridge': [
        (-24, 144, 224),
        (-24, 184, 224),
        (-24, 188, 228),
        (-24, 588, 228),
        (-24, 592, 224),
        (-24, 704, 224),
    ],
    'under slide': [(320, 400, 0), (940, 400, 0)],
    'couch to tabletop': [
        (-880, -424, 174),
        (-820, -424, 174),
        (-816, -424, 178),
        (-796, -424, 178),
        (-664, -424, 224),
        (-640, -424, 224),
        (-636, -424, 220),
        (-520, -424, 220),
    ],
    'tabletop to fort': [
        (-520, -424, 220),
        (-440, -280, 220),
        (-404, -280, 220),
        (-400, -280, 232),
        (-300, -280, 232),
        (-232, -156, 232),
        (-205, -156, 232),
        (-204, -156, 224),
        (0, -156, 224),
    ],
    'dollhouse front door': [
        (576, 16, 0),
        (576, -32, 0),
        (576, -56, 6),
        (576, -144, 12),
        (724, -144, 12),
    ],
    'dollhouse open side': [
        (320, -412, 0),
        (448, -412, 0),
        (460, -412, 12),
        (576, -412, 12),
        (576, -144, 12),
    ],
    'dollhouse return landing': [
        (724, -424, 124),
        (568, -424, 124),
        (568, -144, 124),
        (724, -144, 124),
    ],
    'dollhouse balcony': [(568, -144, 124), (568, 0, 124), (620, 0, 124)],
    'dollhouse attic': [(724, -424, 236), (568, -424, 236), (568, -144, 236)],
    'window seat': [(-736, 704, 224), (736, 704, 224)],
}
for story, z in enumerate((12, 124), start=1):
    ROUTES[f'dollhouse stairs {story}'] = [
        (724, -144, z),
        (724, -204, z),
        (724, -372, z + 112),
        (724, -424, z + 112),
    ]
for side, sign in [('west', -1), ('east', 1)]:
    x = sign * 736
    ROUTES[side + ' ramp'] = [(x, 16, 0), (x, 128, 0), (x, 576, 224), (x, 704, 224)]
    ROUTES[side + ' inside lane'] = [(sign * 320, -736, 0), (sign * 320, 744, 0)]


def walk(collision, points):
    previous = None
    for a, b in zip(points, points[1:]):
        count = ceil(dist(a, b) / 6)
        for i in range(count + 1):
            x, y, z = (u + (v - u) * i / count for u, v in zip(a, b))
            hit = collision.ray((x, y, z + 20), (x, y, z - 2))
            if not hit:
                raise ValueError(f'Missing floor near {(x, y, z)}')
            location, _, blocker = collision.standing(hit['point'])
            if not location or (previous and abs(location[2] - previous[2]) > 18.03125):
                raise ValueError(f'Cannot walk from {previous} to {hit["point"]}: {blocker}')
            previous = location


def main():
    bsp = BSP(BASE / 'maps/pp_toy_room.bsp')
    collision = Collision(bsp)
    if not bsp.lumps['visibility'] or not bsp.lumps['lighting']:
        raise ValueError('Missing VIS or RAD data')
    source = parse_entities((ROOT / 'maps/source/pp_toy_room.map').read_text())
    for entities in (source, bsp.entities):
        classes = Counter(e['keys']['classname'] for e in entities)
        if classes['info_player_start'] != 1 or classes['info_player_deathmatch'] != 16:
            raise ValueError(f'Unexpected spawn count: {classes}')
        unexpected = classes.keys() - {
            'worldspawn',
            'light',
            'info_null',
            'info_player_start',
            'info_player_intermission',
            'info_player_deathmatch',
        }
        if unexpected:
            raise ValueError(f'Unexpected alpha entities: {unexpected}')
    for entry in bsp.entities:
        keys = entry['keys']
        if keys['classname'] in ('info_player_start', 'info_player_deathmatch'):
            x, y, z = vec(keys['origin'])
            if collision.hit((x, y, z)) or not collision.ray((x, y, z), (x, y, z - 33)):
                raise ValueError(f'Blocked or unsupported start: {keys}')
    for name, points in ROUTES.items():
        walk(collision, points)
        walk(collision, points[::-1])
        print(name, 'OK both ways')
    with ZipFile(BASE / 'operation-toy-room.pk3') as archive:
        # The letter blocks share artwork with Sandbox. The Toy Room package
        # must also work in a standalone installation without other arenas.
        materials = {info[-2].split(b'\0')[0].decode('ascii') for info in bsp.texinfo}
        required = {f'textures/{name}.{suffix}' for name in materials for suffix in ('wal', 'png')}
        missing = required.difference(archive.namelist())
        if missing:
            raise ValueError(f'Missing packaged textures: {sorted(missing)}')
        for path in ('maps/pp_toy_room.bsp', 'toy_room_dm.cfg'):
            if archive.read(path) != (BASE / path).read_bytes():
                raise ValueError(f'Stale package entry: {path}')
        if archive.testzip():
            raise ValueError('Damaged package')
    print('16 DM starts, 1 test start, shell entities, VIS, RAD and package OK')


if __name__ == '__main__':
    main()
