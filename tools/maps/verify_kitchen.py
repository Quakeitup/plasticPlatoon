#!/usr/bin/env python3
"""Check the Kitchen BSP, standing clearance on the high walks and packaged art."""

from math import cos, radians, sin
from zipfile import ZipFile

from build_endline import BASE
from map_inventory import bsp_inventory
from verify_sandkeep import BSP, PLAYER_MASK, PLAYER_MAXS, PLAYER_MINS, vec


def check_floor(bsp, name, x, y, z):
    """Probe the standing hull just above and just below a walking surface."""
    origin = z - PLAYER_MINS[2]
    hit = bsp.collision((x, y, origin + 0.1), PLAYER_MINS, PLAYER_MAXS, PLAYER_MASK)
    if hit:
        raise ValueError(f'{name} blocked at {(x, y, z)} by {hit}')
    if not bsp.collision((x, y, origin - 1), PLAYER_MINS, PLAYER_MAXS, PLAYER_MASK):
        raise ValueError(f'{name} has no support at {(x, y, z)}')


def main():
    member = 'maps/pp_kitchen.bsp'
    path = BASE / member
    bsp_inventory(path, require_release=True, require_full_vis=True)
    bsp = BSP(path)
    starts = [vec(e['keys']['origin']) for e in bsp.entities
              if e['keys']['classname'] == 'info_player_start']
    if len(starts) != 1:
        raise ValueError('Expected one solo start')
    x, y, z = starts[0]
    if bsp.collision((x, y, z), PLAYER_MINS, (16, 16, 42), PLAYER_MASK):
        raise ValueError('Obstructed solo start')
    check_floor(bsp, 'Entry', x, y, 0)
    check_floor(bsp, 'Sink bowl', 82, 855, 338)
    check_floor(bsp, 'Under sink', 0, 790, 61)

    for deg in range(0, 360, 3):
        angle = radians(deg)
        check_floor(bsp, 'Chandelier ring', 190 * cos(angle), 190 * sin(angle), 960)
    for sign in (-1, 1):
        for distance in range(52, 191, 8):
            check_floor(bsp, 'Chandelier spoke', sign * distance, 0, 960)
            check_floor(bsp, 'Chandelier spoke', 0, sign * distance, 960)
        for x in range(-1184, 1185, 16):
            check_floor(bsp, 'Long shelf', x, sign * 896, 1104)
        for y in range(-896, 897, 16):
            check_floor(bsp, 'Short shelf', sign * 1184, y, 1104)

    with ZipFile(BASE / 'operation-kitchen.pk3') as pack:
        if pack.read(member) != bsp.raw or pack.testzip():
            raise ValueError('Stale or damaged Kitchen pack')
        for info in bsp.texinfo:
            material = info[-2].split(b'\0')[0].decode('ascii')
            pack.getinfo(f'textures/{material}.wal')
        for side in ('bk', 'dn', 'ft', 'lf', 'rt', 'up'):
            pack.getinfo(f'env/pp_window_yard{side}.png')
    print('Kitchen start, sink, chandelier, shelf, VIS, lighting and pack OK')


if __name__ == '__main__':
    main()
