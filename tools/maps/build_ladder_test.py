#!/usr/bin/env python3
"""Generate, compile and package the ladder test range.

Three ladders, all climbed with Use:
  west    a Quake II ladder: one solid brush with the ladder content flag,
          up to a ledge in front;
  middle  a ladder volume up a wall, through hatches in two floors;
  east    a ladder volume up to a high ledge in front.

A ladder volume is a brush with the ladder, mist and detail content flags
and a nodraw texture. Mist keeps the BSP compiler from making it solid; the
rungs and rails are plain detail brushes. Extend a volume a little above
the floor it leads to, so climbing past its top reaches that floor.

The source is generated into maps/source/pp_ladder_test.map; --keep-source
compiles an edited source as it is.
"""

import argparse
import os
import subprocess
import sys
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from build_endline import BASE, LOCAL_TOOL, ROOT, prepare_assets, stage_compile_asset

SOURCE = ROOT / 'maps/source/pp_ladder_test.map'
# Never drawn here, and already in the main asset pack.
TOOL_TEXTURE = 'e1u1/clip'

DETAIL = 0x08000000
LADDER = 0x20000000
MIST = 0x40
NODRAW = 0x80
LADDER_BRUSH = LADDER | DETAIL          # the compiler makes it solid
LADDER_VOLUME = LADDER | MIST | DETAIL  # stays passable


def box(lo, hi, texture='sandkeep/wood', contents=0, flags=0):
    x, y, z = lo
    X, Y, Z = hi
    assert x < X and y < Y and z < Z
    planes = [((x, y, z), (x, Y, Z), (x, y, Z)),
              ((X, y, z), (X, Y, Z), (X, Y, z)),
              ((x, y, z), (X, y, Z), (X, y, z)),
              ((x, Y, z), (X, Y, Z), (x, Y, Z)),
              ((x, y, z), (X, Y, z), (x, Y, z)),
              ((x, y, Z), (X, Y, Z), (X, y, Z))]
    faces = []
    for plane in planes:
        points = ' '.join('( ' + ' '.join(f'{v:g}' for v in p) + ' )' for p in plane)
        faces.append(f'{points} {texture} 0 0 0 1 1 {contents} {flags} 0\n')
    return '{\n' + ''.join(faces) + '}\n'


def entity(classname, origin=None, **keys):
    props = {'classname': classname}
    if origin is not None:
        props['origin'] = ' '.join(f'{v:g}' for v in origin)
    props.update({key: str(value) for key, value in keys.items()})
    return '{\n' + ''.join(f'"{key}" "{value}"\n' for key, value in props.items()) + '}\n'


def generate():
    world, entities = [], []

    def solid(lo, hi, texture='sandkeep/wood', detail=False):
        world.append(box(lo, hi, texture, DETAIL if detail else 0))

    def rungs(x0, x1, y0, y1, top, step=24):
        """Rails and rungs: plain detail, the visible ladder."""
        solid((x0 - 8, y0, 0), (x0, y1, top), 'sandkeep/wood_end', True)
        solid((x1, y0, 0), (x1 + 8, y1, top), 'sandkeep/wood_end', True)
        for z in range(16, top - 4, step):
            solid((x0, y0, z), (x1, y1, z + 4), 'sandkeep/trim', True)

    def volume(lo, hi):
        world.append(box(lo, hi, TOOL_TEXTURE, LADDER_VOLUME, NODRAW))

    # A sealed, lit toy box; an opaque lid avoids sky dependencies.
    solid((-768, -768, -64), (768, 768, 0), 'sandkeep/sand')
    solid((-768, -768, 512), (768, 768, 544), 'sandkeep/wood_end')
    for lo, hi in [((-768, -768, 0), (-736, 768, 512)), ((736, -768, 0), (768, 768, 512)),
                   ((-736, -768, 0), (736, -736, 512)), ((-736, 736, 0), (736, 768, 512))]:
        solid(lo, hi)

    # West: a Quake II ladder, one solid brush flagged as a ladder.
    solid((-640, 128, 0), (-256, 512, 192), 'sandkeep/plastic_green_smooth')
    world.append(box((-480, 120, 0), (-416, 128, 192), 'sandkeep/wood', LADDER_BRUSH))

    # Middle: a ladder volume up a wall, through hatches in two floors.
    solid((-128, 448, 0), (128, 480, 512), 'sandkeep/wood')
    for z in (176, 352):
        solid((-128, 192, z), (128, 400, z + 16), 'sandkeep/plastic_blue_smooth')
        solid((-128, 400, z), (-32, 448, z + 16), 'sandkeep/plastic_blue_smooth')
        solid((32, 400, z), (128, 448, z + 16), 'sandkeep/plastic_blue_smooth')
    for x, y in ((-128, 192), (112, 192)):
        solid((x, y, 0), (x + 16, y + 16, 352), 'sandkeep/iron', True)
    rungs(-24, 24, 440, 448, 384)
    volume((-24, 392, 0), (24, 448, 384))

    # East: a ladder volume up to a high ledge.
    solid((256, 128, 0), (640, 512, 256), 'sandkeep/plastic_red')
    rungs(424, 472, 120, 128, 256)
    volume((424, 96, 0), (472, 128, 272))

    for x, y, z in ((-448, -64, 320), (0, 128, 160), (0, 320, 448), (448, -64, 320),
                    (-448, -512, 320), (448, -512, 320), (0, -512, 320)):
        entities.append(entity('light', (x, y, z), light=700, _color='1 .94 .79'))

    entities.append(entity('info_player_start', (0, -560, 24), angle=90))
    entities.append(entity('info_player_coop', (-96, -560, 24), angle=90))
    entities.append(entity('info_player_coop', (96, -560, 24), angle=90))
    entities.append(entity('info_player_coop', (192, -560, 24), angle=90))
    entities.append(entity('weapon_chaingun', (0, -448, 32)))
    entities.append(entity('ammo_bullets', (-64, -448, 32)))
    entities.append(entity('ammo_bullets', (64, -448, 32)))
    entities.append(entity('info_player_intermission', (560, -560, 320), angles='20 135 0'))
    entities.append(entity('target_help', targetname='range_help', spawnflags=1,
                           message='LADDER TEST\\nUse grabs a ladder. W/S climb, A/D turn,\\n'
                                   'the mouse moves the crosshair. Jump leaps off;\\n'
                                   'Use lets go or steps onto the floor you face.'))
    entities.append(entity('trigger_always', target='range_help', delay=1))

    header = ('// Ladder test range. Original geometry; existing Sandkeep materials.\n'
              '// Generated by tools/maps/build_ladder_test.py; directly editable.\n'
              '{\n"classname" "worldspawn"\n"message" "Ladder Test Range"\n"sounds" "0"\n')
    SOURCE.parent.mkdir(parents=True, exist_ok=True)
    SOURCE.write_text(header + ''.join(world) + '}\n' + ''.join(entities))


def stage_assets(stage):
    """Stages the visible materials with prepare_assets, which takes only
    project material families, and the tool texture beside them."""
    materials = stage.parent / 'materials.map'
    stage.mkdir(parents=True, exist_ok=True)
    materials.write_text(SOURCE.read_text().replace(f') {TOOL_TEXTURE} ', ') sandkeep/trim '))
    assets = prepare_assets(materials, stage)
    for suffix in ('.wal', '.png'):
        relative = f'textures/{TOOL_TEXTURE}{suffix}'
        stage_compile_asset((BASE / relative).read_bytes(), stage / relative)
    return assets


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--tool', default=os.environ.get(
        'Q2TOOL', str(LOCAL_TOOL) if LOCAL_TOOL.is_file() else 'q2tool'))
    parser.add_argument('--keep-source', action='store_true',
                        help='compile maps/source/pp_ladder_test.map without regenerating it')
    args = parser.parse_args()

    if not args.keep_source:
        generate()
    stage = ROOT / 'build/ladder-test/assets'
    assets = stage_assets(stage)
    subprocess.run([
        sys.executable, str(ROOT / 'tools/performance/compile_map.py'),
        '--source', str(SOURCE), '--tool', args.tool, '--basedir', str(stage),
        '--profile', 'release', '--rad-ambient', '40',
        '--output-dir', str(BASE / 'maps'),
    ], check=True)

    entries = {'maps/pp_ladder_test.bsp': BASE / 'maps/pp_ladder_test.bsp',
               'maps/pp_ladder_test.map': SOURCE, 'ladder_test.cfg': BASE / 'ladder_test.cfg'}
    entries.update((file['path'], BASE / file['path']) for file in assets['files']
                   if file['path'].startswith('textures/'))
    archive = BASE / 'operation-ladder-test.pk3'
    temporary = archive.with_suffix('.pk3.tmp')
    try:
        with ZipFile(temporary, 'w', ZIP_DEFLATED) as pack:
            for name, path in sorted(entries.items()):
                entry = ZipInfo(name)
                entry.external_attr = 0o100644 << 16
                pack.writestr(entry, path.read_bytes(), compress_type=ZIP_DEFLATED, compresslevel=9)
        temporary.replace(archive)
    finally:
        temporary.unlink(missing_ok=True)
    print(archive)


if __name__ == '__main__':
    main()
