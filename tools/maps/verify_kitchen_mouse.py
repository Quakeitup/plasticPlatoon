#!/usr/bin/env python3
"""Check standing clearance and support from the Kitchen floor to the drainboard."""

from zipfile import ZipFile

from build_endline import BASE
from map_inventory import bsp_inventory
from verify_sandkeep import BSP, PLAYER_MASK, PLAYER_MAXS, PLAYER_MINS


def walk(bsp, path):
    # The standing hull rides on its uphill edge. Allow the small timber
    # battens to lift the player slightly above the nominal ramp plane.
    for x, y, surface in path:
        z = surface - PLAYER_MINS[2]
        if bsp.collision((x, y, z + 5), PLAYER_MINS, PLAYER_MAXS, PLAYER_MASK):
            raise ValueError(f'Passage obstructed near {(x, y, surface)}')
        if not bsp.collision((x, y, z - 1), PLAYER_MINS, PLAYER_MAXS, PLAYER_MASK):
            raise ValueError(f'Unsupported path near {(x, y, surface)}')


def check_route(bsp):
    for offset in (-20, 0, 20):
        walk(bsp, ((-156 + offset, y, max(0, min(61, (y + 16 - 564) * 61 / 174)))
                   for y in range(500, 1181, 8)))
        walk(bsp, ((x, 1180 + offset, 61 + max(0, min(371, (x + 16 + 84) * 371 / 584)))
                   for x in range(-156, 601, 8)))
        walk(bsp, ((600 + offset, y, 432) for y in range(1180, 768, -8)))


def main():
    member = 'maps/pp_kitchen_mouse.bsp'
    path = BASE / member
    bsp_inventory(path, require_release=True, require_full_vis=True)
    bsp = BSP(path)
    check_route(bsp)
    with ZipFile(BASE / 'operation-kitchen-mouse.pk3') as pack:
        if pack.read(member) != bsp.raw or pack.testzip():
            raise ValueError('Stale or damaged Kitchen mouse passage pack')
        for info in bsp.texinfo:
            name = info[-2].split(b'\0')[0].decode('ascii')
            pack.getinfo(f'textures/{name}.wal')
    print('Kitchen mouse passage, VIS, lighting and pack OK')


if __name__ == '__main__':
    main()
