#!/usr/bin/env python3
"""Check Toy Room player starts, pickups, train decks and published files."""

from collections import Counter, defaultdict
from math import dist
from zipfile import ZipFile

from build_endline import BASE, ROOT
from map_inventory import bsp_inventory
from verify_sandkeep import BSP, PLAYER_MASK, PLAYER_MAXS, PLAYER_MINS, SOLID, parse_entities, vec


# Standard Deathmatch enables these map pickups. Pistol and knife are starting gear.
AMMO = {
    'weapon_smg': 'ammo_light_bullets', 'weapon_machinegun': 'ammo_bullets',
    'weapon_shotgun': 'ammo_shells', 'weapon_supershotgun': 'ammo_shells',
    'weapon_thunderhead': 'ammo_shells', 'weapon_chaingun': 'ammo_bullets',
    'weapon_grenadelauncher': 'ammo_gl_rounds', 'weapon_rocketlauncher': 'ammo_rockets',
    'weapon_hyperblaster': 'ammo_cells', 'weapon_railgun': 'ammo_slugs',
    'weapon_bfg': 'ammo_mortar_rounds',
}


def placements(entities):
    return Counter((k['classname'], vec(k['origin'])) for k in (e['keys'] for e in entities)
                   if k['classname'].startswith(('info_player_', 'weapon_', 'ammo_', 'item_')))


def check_loadout(points, cargo):
    positions = defaultdict(list)
    for name, origin in points:
        positions[name].append(origin)
    counts = {'item_sprue_pack': 4, 'item_sprue': 9, 'item_armor_jacket': 3,
              'item_armor_combat': 2, 'item_armor_body': 1, 'item_health_mega': 1}
    for weapon in AMMO:
        counts[weapon] = 1 if weapon == 'weapon_bfg' else 2
    for name, expected in counts.items():
        if len(positions[name]) != expected:
            raise ValueError(f'Expected {expected} of {name}')
    if len(positions['item_health']) < 10 or len(positions['item_health_large']) < 6:
        raise ValueError('Expected at least ten regular and six large health packs')
    if Counter(cargo) != Counter(weapon_rocketlauncher=1, ammo_rockets=2, item_health_large=1):
        raise ValueError(f'Unexpected train cargo: {cargo}')

    weapons = [p for name in AMMO for p in positions[name]]
    for name, ammo in AMMO.items():
        spots = positions[name]
        # The balcony and ceiling light are separated mostly by height.
        if len(spots) == 2 and dist(*spots) < 1000:
            raise ValueError(f'Keep the two {name} pickups at least 1000 units apart')
        for p in spots:
            if sum(dist(p, q) <= 80 for q in positions[ammo]) != 2:
                raise ValueError(f'{name} at {p} needs two nearby {ammo} boxes')
    for ammo in set(AMMO.values()) | {'ammo_prox_mines'}:
        if not any(all(dist(p, w) > 96 for w in weapons) for p in positions[ammo]):
            raise ValueError(f'Missing independent supply of {ammo}')
    for name, size in (('item_sprue', 3), ('ammo_grenades', 2)):
        if not positions[name]:
            raise ValueError(f'Missing {name}')
        for p in positions[name]:
            if sum(dist(p, q) <= 80 for q in positions[name]) != size:
                raise ValueError(f'Expected a group of {size} {name} at {p}')


def check_shelves(pickups):
    """Check support surfaces after the drop, including both bookcase tops."""
    def on_surface(x1, x2, y1, y2, height):
        return Counter(name for name, x, y, floor in pickups
                       if x1 <= x <= x2 and y1 <= y <= y2 and floor == height)

    for label, x1, x2, y1, y2, levels in (
        ('north case', 940, 1128, 388, 820, (54, 224, 394, 564, 734, 904, 1080)),
        ('south case', 940, 1128, -820, -388, (54, 224, 394, 564, 734, 904, 1080)),
        ('TV', 970, 1144, -360, 360, (141, 267)),
        ('café', -434, 222, -960, -808, (565, 779)),
        ('closet', 352, 1024, -1248, -1034, (701,)),
    ):
        for height in levels:
            if not on_surface(x1, x2, y1, y2, height):
                raise ValueError(f'Empty {label} shelf at Z {height}')
    if any(floor < 700 for name, _, _, floor in pickups if name == 'ammo_prox_mines'):
        raise ValueError('Keep proximity mines on the high shelves')
    light = on_surface(-143, 143, -143, 143, 1066)
    if light['weapon_railgun'] != 1 or light['ammo_slugs'] != 2:
        raise ValueError('Expected a sniper rifle and two ammo boxes on the ceiling light')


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
    starts, pickups, cargo = 0, [], []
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
            size = 6 if name == 'item_sprue' else 15
            hit = bsp.collision(origin, (-size,) * 3, (size,) * 3, SOLID)
        if hit:
            raise ValueError(f'{name} at {origin} intersects {hit}')
        floor = bsp.segment_hits(origin, (x, y, z - 128))
        if not floor:
            raise ValueError(f'{name} at {origin} has no support within 128 units')
        if not name.startswith('info_player_'):
            # A box can fit inside a cubby even when the player cannot stand there.
            feet = z - 128 * floor[0]['fraction']
            pickups.append((name, x, y, round(feet)))
            top = PLAYER_MAXS
            if name == 'item_sprue_pack':
                # Check the actual support height and room to drop onto the pack.
                if feet < 700:
                    raise ValueError(f'Sprue pack at {origin} needs a high perch')
                top = (*PLAYER_MAXS[:2], PLAYER_MAXS[2] + 48)
            hit = bsp.collision((x, y, feet - PLAYER_MINS[2] + 0.1),
                                PLAYER_MINS, top, PLAYER_MASK)
            if hit:
                raise ValueError(f'No player clearance at {name} {origin}: {hit}')
        if floor[0]['model'] in cars:
            cargo.append(name)
    if not starts:
        raise ValueError('No Deathmatch starts')
    check_loadout(points, cargo)
    check_shelves(pickups)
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
    print(f'{starts} Deathmatch starts, {len(pickups)} pickups, shelves, VIS, lighting and package OK')
    print('Train cargo:', ', '.join(sorted(cargo)) or 'none')


if __name__ == '__main__':
    main()
