#!/usr/bin/env python3
"""Compile the edited Tile Tide MAP and package it for the portable game."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

from build_endline import BASE, LOCAL_TOOL, ROOT, prepare_compile_assets, sha
from map_inventory import map_inventory


def build_arena(name, sky_pattern, description, *, rad_subdiv=64, extra_files=(),
                map_id=None, extra_textures=(), include_dm_config=True, rad_min=None,
                large_bounds=True, rad_maxlight=None):
    """Build an edited map without regenerating its brushes."""
    slug = name.replace('_', '-')
    map_id = map_id or f'pp_{name}'
    original = ROOT / 'maps/source' / f'{map_id}.map'
    bsp = Path('maps') / f'{map_id}.bsp'
    config = Path(f'{name}_dm.cfg')
    package = f'operation-{slug}.pk3'
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument('--tool', default=os.environ.get(
        'Q2TOOL', str(LOCAL_TOOL) if LOCAL_TOOL.is_file() else 'q2tool'))
    parser.add_argument('--threads', type=int, default=8)
    parser.add_argument('--release-dir', type=Path, default=ROOT / 'release/baseq2')
    args = parser.parse_args()

    build = ROOT / 'build' / slug
    build.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=build) as directory:
        stage = Path(directory)
        source = stage / original.name
        shutil.copyfile(original, source)
        inventory = map_inventory(source)
        assets = stage / 'compile-assets'
        with ZipFile(stage / package, 'w', ZIP_DEFLATED) as pack:
            prepare_compile_assets(set(inventory['textures']).union(extra_textures), assets, pack)
        subprocess.run([
            sys.executable, str(ROOT / 'tools/performance/compile_map.py'),
            '--source', str(source), '--tool', args.tool,
            '--basedir', str(assets), '--profile', 'release',
            *(['--large-bounds'] if large_bounds else []),
            '--threads', str(args.threads), '--build-dir', str(build),
            '--rad-subdiv', str(rad_subdiv), '--rad-ambient', '16', '--rad-smooth', '80',
            *(['--rad-min', str(rad_min)] if rad_min is not None else []),
            *(['--rad-maxlight', str(rad_maxlight)] if rad_maxlight is not None else []),
            '--output-dir', str(stage),
        ], check=True)
        files = {bsp.as_posix(): stage / bsp.name}
        if include_dm_config:
            files[config.as_posix()] = BASE / config
        files.update({path: BASE / path for path in extra_files})
        files.update({file.relative_to(BASE).as_posix(): file
                      for file in (BASE / 'env').glob(sky_pattern)})
        with ZipFile(stage / package, 'a', ZIP_DEFLATED) as pack:
            for member, path in sorted(files.items()):
                pack.write(path, member)
        if sha(original) != inventory['sha256']:
            raise RuntimeError(f'{original.name} changed during compilation. Rebuild the current map.')
        (stage / bsp.name).replace(BASE / bsp)
        (stage / package).replace(BASE / package)

    if args.release_dir.is_dir() and args.release_dir.resolve() != BASE:
        with TemporaryDirectory(dir=args.release_dir) as directory:
            archive = Path(directory) / package
            shutil.copy2(BASE / package, archive)
            archive.replace(args.release_dir / package)
    print(BASE / package)


def main():
    build_arena('tile_tide', 'pp_window_yard*.png', __doc__, rad_subdiv=48,
                large_bounds=False, rad_maxlight=192, rad_min=0.0002)


if __name__ == '__main__':
    main()
