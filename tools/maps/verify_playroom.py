#!/usr/bin/env python3
"""Check Toy Room player starts, pickups, train decks and published files."""

from collections import Counter
from zipfile import ZipFile

from build_endline import BASE, ROOT
from map_inventory import bsp_inventory
from verify_sandkeep import BSP, PLAYER_MASK, PLAYER_MINS, SOLID, parse_entities, vec


def placements(entities):
    return Counter((k['classname'], vec(k['origin'])) for k in (e['keys'] for e in entities)
                   if k['classname'].startswith(('info_player_', 'weapon_', 'ammo_', 'item_')))


def main():
    path = BASE / 'maps/pp_playroom.bsp'
    bsp_inventory(path, require_release=True, require_full_vis=True)
    bsp = BSP(path)
    source = parse_entities((ROOT / 'maps/source/pp_playroom.map').read_text())
    points = placements(bsp.entities)
    if points != placements(source):
        raise ValueError('Rebuild the map to publish the current starts and pickups.')
    cars = {index for entity, index, _ in bsp.bmodels
            if entity['keys']['classname'] == 'func_railcar'}
    if len(cars) != 3:
        raise ValueError('Expected three railcar brush models.')
    starts, items, cargo = 0, 0, []
    for (name, origin), count in points.items():
        if count != 1:
            raise ValueError(f'Duplicate {name} at {origin}')
        x, y, z = origin
        if name == 'info_player_intermission':
            if bsp.point_contents(origin) & SOLID:
                raise ValueError(f'Camera in solid space at {origin}')
            continue
        if name.startswith('info_player_'):
            starts += name == 'info_player_deathmatch'
            # Include the spawn lift in the standing clearance check.
            hit = bsp.collision(origin, PLAYER_MINS, (16, 16, 42), PLAYER_MASK)
        else:
            items += 1
            size = 6 if name == 'item_sprue_pack' else 15
            hit = bsp.collision(origin, (-size,) * 3, (size,) * 3, SOLID)
        if hit:
            raise ValueError(f'{name} at {origin} intersects {hit}')
        floor = bsp.segment_hits(origin, (x, y, z - 128))
        if not floor:
            raise ValueError(f'{name} at {origin} has no support within 128 units')
        if floor[0]['model'] in cars:
            cargo.append(name)
    if not starts:
        raise ValueError('No Deathmatch starts')
    with ZipFile(BASE / 'operation-toy-room.pk3') as archive:
        for member in ('maps/pp_playroom.bsp', 'maps/pp_toy_room.bsp', 'toy_room_dm.cfg'):
            if archive.read(member) != (BASE / member).read_bytes():
                raise ValueError(f'Stale package entry: {member}')
        if b'map pp_playroom' not in archive.read('toy_room_dm.cfg').splitlines():
            raise ValueError('Toy Room preset points at the wrong map')
        for info in bsp.texinfo:
            material = info[-2].split(b'\0')[0].decode('ascii')
            archive.getinfo(f'textures/{material}.wal')
        if archive.testzip():
            raise ValueError('Damaged package')
    print(f'{starts} Deathmatch starts, {items} pickups, VIS, lighting and package OK')
    print('Train cargo:', ', '.join(sorted(cargo)) or 'none')


if __name__ == '__main__':
    main()
