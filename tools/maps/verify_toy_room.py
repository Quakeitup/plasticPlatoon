#!/usr/bin/env python3
"""Probe the compiled Toy Room with the standing player hull and verify its package."""

from collections import Counter
from math import ceil, dist, hypot
from pathlib import Path
import wave
from zipfile import ZipFile

from toy_room_crossing import BELL, LOWER, PIVOTS, REQUEST, SIGNALS
from toy_room_play import LOOKOUT, PICKUPS
from toy_room_train import STOPS
from toy_room_visibility import COVER
from toy_room_walls import HOLES, point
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
    'inside couch to seat': [
        (-1056, 16, 0), (-1056, -64, 0), (-1056, -224, 96), (-1056, -400, 96),
        (-1056, -564, 96), (-992, -564, 96), (-864, -564, 174), (-840, -564, 174),
        (-840, -424, 174), (-880, -424, 174),
    ],
    'under table lengthwise': [(-516, -736, 0), (-516, 16, 0)],
    'under table across': [(-984, -424, 0), (-320, -424, 0)],
    'shelf railway to table': [
        (-1056, 608, 168), (-1056, 436, 168), (-1056, 430, 172),
        (-1056, 384, 172), (-1000, 384, 172), (-992, 384, 168),
        (-935, 361, 168), (-912, 304, 168), (-912, 164, 224),
        (-912, 80, 224), (-889, 23, 224), (-832, 0, 224), (-680, 0, 224),
        (-623, -23, 224), (-600, -80, 224), (-600, -288, 224),
        (-600, -294, 220), (-600, -424, 220), (-520, -424, 220),
    ],
    'wedge to crossing': [
        (-736, 444, 158), (-832, 444, 158), (-896, 444, 166), (-1000, 444, 166),
        (-1056, 444, 168), (-1056, 436, 168), (-1056, 430, 172), (-1056, 384, 172),
    ],
    'crossing to bend': [
        (-940, 444, 166), (-940, 432, 166), (-940, 384, 168),
        (-935, 361, 168), (-912, 304, 168), (-912, 164, 224),
    ],
    'rail junction to fort': [
        (-600, -152, 224), (-552, -152, 224), (-456, -152, 232),
        (-205, -152, 232), (-204, -152, 224), (0, -152, 224),
    ],
    'west cubby': [(-916, 384, 0), (-1000, 384, 0), (-1090, 384, 16)],
    'south bookcase': [(484, -596, 0), (484, -708, 0), (484, -832, 16)],
    'media cabinet': [(904, -400, 0), (972, -400, 0), (1090, -400, 16)],
    'west baseboard to cubby': [
        (-940, 24, 0), (-1296, 24, 0), (-1296, 248, 0), (-1296, 254, 16),
        (-1296, 344, 16), (-1090, 344, 16), (-1090, 384, 16),
    ],
    'cubby to window seat': [
        (-1090, 344, 16), (-1296, 344, 16), (-1296, 384, 16), (-1296, 568, 168),
        (-1296, 608, 168), (-1000, 608, 168), (-896, 608, 224), (-736, 608, 224),
    ],
    'door trim to bookcase': [
        (304, -736, 0), (304, -1040, 0), (388, -1040, 0), (394, -1040, 16),
        (484, -1040, 16), (484, -832, 16),
    ],
    'bookcase to attic': [
        (484, -832, 16), (484, -1040, 16), (524, -1040, 16), (764, -1040, 212),
        (804, -1040, 212), (804, -748, 212), (700, -748, 212), (700, -708, 212),
        (700, -500, 236), (700, -424, 236),
    ],
    'east baseboard to cabinet': [
        (940, 24, 0), (1296, 24, 0), (1296, -268, 0), (1296, -274, 16),
        (1296, -364, 16), (1090, -364, 16), (1090, -400, 16),
    ],
    'media cabinet to attic': [
        (1090, -364, 16), (1296, -364, 16), (1296, -404, 16), (1296, -644, 224),
        (1296, -684, 224), (1216, -684, 224), (1210, -684, 240), (1004, -684, 240),
        (1004, -444, 240), (972, -444, 240), (792, -444, 236), (700, -444, 236),
    ],
    'behind the southeast corner': [
        (804, -1040, 212), (1216, -1040, 212), (1222, -1040, 224),
        (1296, -1040, 224), (1296, -684, 224),
    ],
    'through the mouse nest': [
        (1096, -1040, 212), (1096, -1120, 212), (1096, -1126, 224),
        (1096, -1272, 224), (1232, -1272, 224), (1280, -1272, 224),
        (1280, -1040, 224),
    ],
    'escape beside the cheese': [
        (1320, -1346, 224), (1296, -1346, 224), (1296, -1272, 224), (1280, -1272, 224),
    ],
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
    'toy chest to table': [(-728, -736, 0), (-516, -736, 0), (-516, -424, 0)],
    'storybook to chest lid': [
        (0, -400, 128), (-110, -400, 128), (-116, -400, 144), (-304, -400, 144),
        (-304, -816, 144), (-360, -816, 144), (-366, -816, 146), (-428, -816, 146),
        (-428, -624, 220), (-428, -424, 220), (-516, -424, 220),
    ],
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
    'raceway': [(144, -144, 224), (204, -144, 224), (210, -144, 236), (568, -144, 236)],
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
    ROUTES[side + ' pit lane'] = [(sign * 532, 16, 0), (sign * 532, 376, 0)]
    ROUTES[side + ' garage to ramp'] = [
        (sign * 424, 16, 0), (sign * 424, 64, 0), (sign * 424, 256, 96),
        (sign * 424, 320, 96), (x, 320, 96), (x, 576, 224),
    ]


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


def opaque(bsp, node, bounds):
    """Follow the renderer's conservative box test through the BSP."""
    if node < 0:
        # SOLID, excluding WINDOW and TRANSLUCENT.
        return bsp.leaves[-1 - node][0] & (1 | 2 | 0x10000000) == 1
    plane, front, back = bsp.nodes[node]
    *normal, distance = bsp.planes[plane]
    low = sum(v * bounds[i if v >= 0 else i + 3] for i, v in enumerate(normal))
    high = sum(v * bounds[i + 3 if v >= 0 else i] for i, v in enumerate(normal))
    if low >= distance:
        return opaque(bsp, front, bounds)
    if high < distance:
        return opaque(bsp, back, bounds)
    # At an axial split each child only needs to cover its side of the box.
    above, below = list(bounds), list(bounds)
    if 1 in normal:
        axis = normal.index(1)
        above[axis] = below[axis + 3] = distance
    return opaque(bsp, front, above) and opaque(bsp, back, below)


def check_crossing(bsp, source):
    """The shelf train and the bell pad must drive one repeatable gate cycle."""
    for entries in (source, bsp.entities):
        def group(kind):
            return [e['keys'] for e in entries if e['keys']['classname'] == kind]

        station, = (e for e in group('path_corner') if e['targetname'] == 'station_b')
        button, = group('func_button')
        pad, = group('trigger_multiple')
        bell, = group('target_speaker')
        gates = group('func_door_rotating')
        if (station.get('pathtarget') != REQUEST or pad.get('target') != REQUEST
                or button.get('targetname') != REQUEST or button.get('target') != LOWER
                or bell.get('targetname') != LOWER or bell.get('noise') != BELL
                or len(gates) != 2 or any(gate.get('targetname') != LOWER for gate in gates)
                or {vec(g['origin']): int(g['spawnflags']) for g in gates}
                != {PIVOTS[0]: 66, PIVOTS[1]: 64}):
            raise ValueError('Broken train, bell pad or crossing control connection')

    # Roll about X keeps every point inside a cylinder. Reserve a 56-unit
    # central lane for the full swing, including intermediate angles.
    for entry, index, origin in bsp.bmodels:
        if entry['keys']['classname'] == 'func_door_rotating':
            _, y, z, _, Y, Z = bsp.models[index][:6]
            reach = hypot(max(abs(y), abs(Y)), max(abs(z), abs(Z)))
            if abs(origin[1] - 444) - reach < 28:
                raise ValueError(f'Crossing arm {index} reaches into the center lane')

    chain = ['toyroom/' + name for name in SIGNALS]
    links = {info[-2].split(b'\0')[0].decode('ascii'): i for i, info in enumerate(bsp.texinfo)}
    for name, following in zip(chain, chain[1:] + chain[:1]):
        nxt = bsp.texinfo[links[name]][-1]
        if nxt < 0 or bsp.texinfo[nxt][-2].split(b'\0')[0].decode('ascii') != following:
            raise ValueError(f'Broken signal animation after {name}')
    with wave.open(str(BASE / 'sound' / BELL), 'rb') as audio:
        if audio.getnchannels() != 1 or audio.getsampwidth() != 2 or audio.getnframes() == 0:
            raise ValueError('Expected a mono PCM crossing bell')
    print('Crossing controls, flashing lamps, bell and arm clearance OK')


def check_layout(bsp, source):
    collision = Collision(bsp)
    check_crossing(bsp, source)
    # With the engine and wagon grouped into one translating model, the
    # union of its two end boxes bounds the entire trip on this straight line.
    for entry, index, origin in bsp.bmodels:
        if entry['keys']['classname'] != 'func_train':
            continue
        model = bsp.models[index]
        size = tuple(model[i + 3] - model[i] for i in range(3))
        if tuple(model[i] + origin[i] for i in range(3)) != STOPS[0]:
            raise ValueError('Train brushes are misaligned with the first stop')
        low = tuple(map(min, *STOPS))
        high = tuple(max(a, b) + extent for a, b, extent in zip(*STOPS, size))
        center = tuple((a + b) / 2 for a, b in zip(low, high))
        radius = tuple((b - a) / 2 - .125 for a, b in zip(low, high))
        if collision.hit(center, tuple(-v for v in radius), radius, models=False):
            raise ValueError('The train intersects scenery between stations')
        print('Train clearance OK between both stops')
    # Verify each marker independently of the actual world geometry it hides.
    markers = []
    for entry, index, origin in bsp.bmodels:
        if entry['keys']['classname'] != 'func_occluder':
            continue
        model = bsp.models[index]
        world = tuple(n + origin[i % 3] for i, n in enumerate(model[:6]))
        inset = tuple(n + (1 if i < 3 else -1) for i, n in enumerate(model[:6]))
        if not opaque(bsp, model[9], inset) or not opaque(bsp, bsp.models[0][9], world):
            raise ValueError(f'Occluder {index} crosses empty space: {world}')
        markers.append(world)
    if Counter(markers) != Counter(COVER):
        raise ValueError('Compiled occluder bounds differ from the layout')
    collision.models = [m for m in collision.models if m[0]['keys']['classname'] != 'func_occluder']
    pickups = Counter((name, (x, y, z + 32)) for name, x, y, z in PICKUPS)
    kinds = {name for name, _ in pickups}
    for entities in (source, bsp.entities):
        classes = Counter(e['keys']['classname'] for e in entities)
        if classes['info_player_start'] != 1 or classes['info_player_deathmatch'] != 16:
            raise ValueError(f'Unexpected spawn count: {classes}')
        if classes['func_occluder'] != len(COVER):
            raise ValueError('Missing or extra occluder')
        trains = [e['keys'] for e in entities if e['keys']['classname'] == 'func_train']
        stops = [e['keys'] for e in entities if e['keys']['classname'] == 'path_corner']
        if (len(trains) != 1 or trains[0]['target'] != 'station_a'
                or int(trains[0]['spawnflags']) != 5 or len(stops) != 2
                or {s['targetname']: (s['target'], vec(s['origin'])) for s in stops} != {
                    'station_a': ('station_b', STOPS[0]), 'station_b': ('station_a', STOPS[1])}):
            raise ValueError('Broken train shuttle or missing stop-on-block flag')
        perches = [vec(e['keys']['origin']) for e in entities
                   if e['keys']['classname'] == 'info_bot_vantage']
        if perches != [LOOKOUT]:
            raise ValueError(f'Unexpected bot lookout: {perches}')
        found = Counter((k['classname'], vec(k['origin'])) for k in (e['keys'] for e in entities)
                        if k['classname'] in kinds)
        if found != pickups:
            raise ValueError(f'Pickup mismatch: missing {pickups - found}, extra {found - pickups}')
        unexpected = classes.keys() - kinds - {
            'worldspawn',
            'func_occluder',
            'func_train',
            'func_button',
            'func_door_rotating',
            'trigger_multiple',
            'target_speaker',
            'path_corner',
            'light',
            'info_null',
            'info_bot_vantage',
            'info_player_start',
            'info_player_intermission',
            'info_player_deathmatch',
        }
        if unexpected:
            raise ValueError(f'Unexpected entities: {unexpected}')
    for name, origin in pickups:
        x, y, z = origin
        hit = collision.ray(origin, (x, y, z - 34))
        # The couch ramp's sloped floor is rounded to the nearest map unit.
        if (not hit or abs(hit['point'][2] - (z - 32)) > .51
                or collision.hit(origin, (-15,) * 3, (15,) * 3)
                or not collision.standing(hit['point'])[0]):
            raise ValueError(f'Blocked or unsupported {name} at {origin}: {hit}')
    for entry in bsp.entities:
        keys = entry['keys']
        if keys['classname'] in ('info_player_start', 'info_player_deathmatch', 'info_bot_vantage'):
            x, y, z = vec(keys['origin'])
            # On a slope the uphill edge of the hull touches first. Allow
            # the same nine-unit drop to a standing position as on flat ground.
            floor = collision.ray((x, y, z), (x, y, z - 33 - 18))
            standing = floor and collision.standing(floor['point'])[0]
            if not standing or z - standing[2] > 9 or collision.hit((x, y, z)):
                raise ValueError(f'Blocked or unsupported start: {keys}')
    for name, points in ROUTES.items():
        walk(collision, points)
        walk(collision, points[::-1])
        print(name, 'OK both ways')
    # Also test entering near both jambs. A centerline check alone misses
    # head collisions with the shoulders of a low arch.
    for side, openings in HOLES.items():
        for center, sill in openings:
            deck = 224 if side == 'east' and sill == 240 else sill
            for offset in (-14, 14):
                points = [point(side, center + offset, depth, z)
                          for depth, z in ((-48, sill), (58, sill), (64, deck), (118, deck))]
                walk(collision, points)
                walk(collision, points[::-1])
    for x, z in ((1096, 212), (1280, 224)):
        for offset in (-14, 14):
            points = [(x + offset, y, h) for y, h in
                      ((-1056, z), (-1120, z), (-1126, 224), (-1230, 224))]
            walk(collision, points)
            walk(collision, points[::-1])
    print('All eleven arches clear at both shoulders')


def main():
    bsp = BSP(BASE / 'maps/pp_toy_room.bsp')
    if not bsp.lumps['visibility'] or not bsp.lumps['lighting']:
        raise ValueError('Missing VIS or RAD data')
    source = parse_entities((ROOT / 'maps/source/pp_toy_room.map').read_text())
    check_layout(bsp, source)
    with ZipFile(BASE / 'operation-toy-room.pk3') as archive:
        # The letter blocks share artwork with Sandbox. The Toy Room package
        # must also work in a standalone installation without other arenas.
        materials = {info[-2].split(b'\0')[0].decode('ascii') for info in bsp.texinfo}
        required = {f'textures/{name}.{suffix}' for name in materials for suffix in ('wal', 'png')
                    if (name, suffix) != ('common/caulk', 'png')}
        required.add('sound/' + BELL)
        missing = required.difference(archive.namelist())
        if missing:
            raise ValueError(f'Missing packaged assets: {sorted(missing)}')
        for path in ('maps/pp_toy_room.bsp', 'toy_room_dm.cfg', *sorted(required)):
            if not (BASE / path).is_file() and path.startswith('textures/'):
                continue  # Shared materials can be sourced from other packages.
            if archive.read(path) != (BASE / path).read_bytes():
                raise ValueError(f'Stale package entry: {path}')
        if archive.testzip():
            raise ValueError('Damaged package')
    print(f'{len(ROUTES)} paths, 16 DM starts, 1 test start, {len(PICKUPS)} pickups, '
          f'{len(COVER)} occluders, VIS, RAD and package OK')


if __name__ == '__main__':
    main()
