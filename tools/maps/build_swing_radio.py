#!/usr/bin/env python3
"""Refresh only Swing Extraction's radio entities, preserving baked BSP data."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/performance'))
from compile_cache import geometry_matches
from map_inventory import bsp_inventory

NAME = 'pp_swing_extraction'
BASE = ROOT / 'baseq2'
SOURCE = ROOT / f'maps/source/{NAME}.map'
LEVEL = BASE / f'maps/{NAME}.bsp'
PACK = BASE / 'operation-swing-extraction.pk3'


def mission_entities(data):
    start, size = struct.unpack_from('<ii', data, 8)
    entities = data[start:start + size].rstrip(b'\0').split(b'}\n')
    return [e for e in entities if e and b'"swing_green_radio"' not in e]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tool', default=os.getenv('Q2TOOL', 'q2tool'))
    args = parser.parse_args()
    with TemporaryDirectory(dir=ROOT) as directory:
        stage = Path(directory)
        source, level, pack = (stage / path.name for path in (SOURCE, LEVEL, PACK))
        shutil.copyfile(SOURCE, source)
        shutil.copyfile(LEVEL, level)
        subprocess.run([args.tool, '-bsp', '-onlyents', '-largebounds',
                        '-basedir', str(BASE), str(source)], check=True)
        old, new = LEVEL.read_bytes(), level.read_bytes()
        if not geometry_matches(old, new) or mission_entities(old) != mission_entities(new):
            raise ValueError('Unexpected change outside the radio. Check map and q2tool versions.')
        if new.count(b'"swing_green_radio"') != 3:
            raise ValueError('Missing radio, opening relay or closing relay')
        bsp_inventory(level, require_release=True)
        key = f'maps/{level.name}'
        with ZipFile(PACK) as original, ZipFile(pack, 'w') as updated:
            if original.read(key) != old:
                raise ValueError('Loose and packaged levels disagree before rebuild')
            for entry in original.infolist():
                updated.writestr(entry, new if entry.filename == key else original.read(entry))
        with ZipFile(pack) as updated:
            if updated.testzip() or updated.read(key) != new:
                raise ValueError('Swing Extraction package verification failed')
        level.replace(LEVEL)
        pack.replace(PACK)
        print('Verified Swing radio, original encounters, geometry, lighting and package.')


if __name__ == '__main__':
    main()
