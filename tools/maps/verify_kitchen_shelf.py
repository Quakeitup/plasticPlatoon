#!/usr/bin/env python3
"""Check the Kitchen route from the floor via the counter to the high shelf."""

from zipfile import ZipFile

from build_endline import BASE
from map_inventory import bsp_inventory
from verify_kitchen import check_floor
from verify_kitchen_mouse import walk
from verify_kitchen_mouse_half import check_route as check_lower_route
from verify_sandkeep import BSP, PLAYER_MAXS


def check_extension(bsp):
    # Each flight climbs 336 units over 560. The front edge of the
    # standing player reaches the slope before its center does.
    def rise(distance):
        return min(336, max(0, (distance + PLAYER_MAXS[0]) * 0.6))

    for offset in (-8, 0, 8):
        walk(bsp, ((x, 1180 + offset, 432 + rise(x - 800))
                   for x in range(600, 1477, 8)))
        walk(bsp, ((1468 + offset, y, 768 + rise(1060 - y))
                   for y in range(1180, 355, -8)))
        for x in range(1476, 1179, -4):
            check_floor(bsp, 'Range shelf exit', x, 368 + offset, 1104)
    for y in range(-896, 897, 16):
        check_floor(bsp, 'Range shelf', 1184, y, 1104)


def main():
    member = 'maps/pp_kitchen_shelf.bsp'
    path = BASE / member
    bsp_inventory(path, require_release=True, require_full_vis=True)
    bsp = BSP(path)
    check_extension(bsp)
    check_lower_route(bsp)
    with ZipFile(BASE / 'operation-kitchen-shelf.pk3') as pack:
        if pack.read(member) != bsp.raw or pack.testzip():
            raise ValueError('Stale or damaged Kitchen shelf pack')
        for info in bsp.texinfo:
            name = info[-2].split(b'\0')[0].decode('ascii')
            pack.getinfo(f'textures/{name}.wal')
    print('Both ramps, all three openings, shelf, VIS, lighting and pack OK')


if __name__ == '__main__':
    main()
