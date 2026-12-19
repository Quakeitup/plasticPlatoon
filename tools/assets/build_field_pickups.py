#!/usr/bin/env python3
"""Bake the Sculta field pickups, including both appearances of the M-8 shell."""
import argparse
import hashlib
import json
import math

import numpy as np

from build_m16 import encode_md2
from build_sprues import icons
from m16_geometry import Mesh
from sculta_mesh import read_parts, scene
from verify_field_pickups import HERE, MANIFEST, MODELS, ROOT, SOURCE, sandbox_sprues, scene_hashes, sha, verify

OUT = ROOT / 'build/field-pickups'
EXPORTS = SOURCE / 'exports.json'
INPUTS = ('build_field_pickups.py', 'build_sprues.py', 'field_finish.py', 'sculta_mesh.py', 'build_m16.py',
          'm16_geometry.py', 'verify_field_pickups.py', 'sources/pickups/exports.json')


def export():
    OUT.mkdir(parents=True, exist_ok=True)
    common = (SOURCE / 'common.sculta').read_text()
    for kind in MODELS:
        source = 'mortar' if kind == 'flight' else kind
        sides = 6 if kind == 'flight' else 8
        code = common + f'sides = {sides}\n' + (SOURCE / f'{source}.sculta').read_text()
        list(scene(code, OUT / f'{kind}.sculta'))
    for kind in MODELS:
        name = f'{kind}.glb'
        (SOURCE / name).write_bytes((OUT / name).read_bytes())
    EXPORTS.write_text(json.dumps(scene_hashes(), indent=2) + '\n')


def geometry(kind):
    from field_finish import surface
    mesh = Mesh()
    for name, points, faces in read_parts(SOURCE / f'{kind}.glb'):
        mesh.part(name)
        for face in faces:
            triangle = points[face]
            a, b, c = triangle
            normal = np.cross(b-a, c-a)
            normal /= np.linalg.norm(normal)
            tile, uv = surface(name, points, triangle, normal)
            # Preserve planar facets at the tiny hard edges. Smooth only the
            # curved body of the shell, casing and exposed brass.
            group = tuple(normal.round(3))
            if name in ('bomb', 'cartridge', 'upper', 'lower', 'sensor') and abs(normal[2]) < .96:
                group = 'wall' if name != 'cartridge' or abs(normal[0]) < .96 else group
            mesh.poly(triangle, tile, uv=uv, group=group)
    data = mesh.finish(kind)
    rotation = np.eye(3)
    if kind == 'flight':
        # The game pitches local +X up for launch and down for the strike.
        rotation = np.array([[0, 0, -1], [0, 1, 0], [1, 0, 0]]) * (14 / 27.2)
    elif kind in ('pack', 'sprue'):
        c, s = math.cos(math.radians(14)), math.sin(math.radians(14))
        rotation = np.array([[1, 0, 0], [0, c, s], [0, -s, c]])
    data['vertices'] = np.asarray(data['vertices']) @ rotation
    normals = np.asarray(data['normals']) @ rotation
    data['normals'] = normals / np.linalg.norm(normals, axis=1)[:, None]
    return data


def assets(*kinds):
    from field_finish import texture
    if json.loads(EXPORTS.read_text()) != scene_hashes():
        raise ValueError('Stale Sculta input. Run build_field_pickups.py --export-sculta')
    files = {}
    meshes = {kind: geometry(kind) for kind in kinds or MODELS}
    for kind, data in meshes.items():
        name = 'models/' + MODELS[kind] + '.md2'
        skin = name.rsplit('/', 1)[0] + '/skin.png'
        if kind == 'flight':
            skin = 'models/items/ammo/mortar/skin.png'
        files[skin] = texture(kind)
        files[name], _ = encode_md2(data['vertices'][None], data['normals'][None],
                                    data['faces'], data['uvs'], [skin], ['idle'])
    if {'pack', 'sprue'} <= meshes.keys():
        files.update(icons(meshes['pack'], meshes['sprue']))
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--export-sculta', action='store_true')
    mode.add_argument('--verify', action='store_true')
    args = parser.parse_args()
    if args.export_sculta:
        export()
    files = assets()
    manifest = dict(inputs={k: sha(HERE / k) for k in INPUTS},
                    files={k: hashlib.sha256(v).hexdigest() for k, v in sorted(files.items())})
    targets = {ROOT / 'baseq2' / k: v for k, v in files.items()}
    targets[MANIFEST] = (json.dumps(manifest, indent=2)+'\n').encode()
    for path, raw in targets.items():
        if path.is_file() and path.read_bytes() == raw:
            continue
        if args.verify:
            raise ValueError(f'Missing or stale field pickup: {path}')
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(raw)
    if not args.verify:
        sandbox_sprues(write=True)
    verify()


if __name__ == '__main__':
    main()
