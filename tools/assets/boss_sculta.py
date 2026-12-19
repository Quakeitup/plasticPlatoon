"""Build the two Sandkeep boss meshes from pinned Sculta scenes."""
import json
import math
from pathlib import Path

import numpy as np

from boss_finish import project
from dropship_geometry import BODY_SOCKET, ROTOR_AXLE
from m16_geometry import Mesh
from md2_assets import ROOT, sha
from sculta_mesh import read_parts, scene

HERE = Path(__file__).resolve().parent
SOURCE = HERE / 'sources/boss-helicopter'
OUT = ROOT / 'build/boss-export'
KINDS = ('body', 'main_rotor')
INPUTS = ('common.sculta', *(k + ext for k in KINDS for ext in ('.sculta', '.glb')))
DEPENDENCIES = ('boss_sculta.py', 'boss_finish.py', 'sculta_mesh.py', 'md2_assets.py',
                *(f'sources/boss-helicopter/{name}' for name in (*INPUTS, 'exports.json')))
ANCHORS = {
    'body': dict(socket=list(BODY_SOCKET), guns=[[60, -15, 50], [60, 15, 50]],
                 rockets=[[0, 45, 45], [0, 40, 45], [0, -40, 45], [0, -45, 45]]),
    'main_rotor': dict(axle=list(ROTOR_AXLE)),
}


def hashes():
    return {f: sha((SOURCE / f).read_bytes()) for f in INPUTS}


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    for kind in KINDS:
        code = (SOURCE / 'common.sculta').read_text() + (SOURCE / f'{kind}.sculta').read_text()
        list(scene(code, OUT / f'{kind}.sculta'))
    for kind in KINDS:
        name = kind + '.glb'
        (SOURCE / name).write_bytes((OUT / name).read_bytes())
    (SOURCE / 'exports.json').write_text(json.dumps(hashes(), indent=2)+'\n')


def seam(name, n, paint):
    # The outside and the bore of each recessed barrel have opposite normals.
    if name.startswith(('heavy_cannon', 'rocket_tube', 'Exhaust')) and abs(n[0]) < .2:
        return paint
    if name in ('Hub', 'Mast') and abs(n[2]) < .75:
        return 'round'
    if name.startswith(('Hull', 'Engine', 'Tail', 'Canopy')) and abs(n[0]) < .93:
        sectors = 6 if name == 'Tail' else 8
        return round(math.atan2(n[2], n[1])*sectors/math.tau) % sectors
    return tuple(n.round(3))


def build(kind):
    if hashes() != json.loads((SOURCE / 'exports.json').read_text()):
        raise ValueError('Stale boss meshes. Run build_boss_helicopter.py --export-sculta')
    mesh = Mesh()
    for name, points, faces in read_parts(SOURCE / f'{kind}.glb'):
        mesh.part(name)
        for tri in points[faces]:
            a, b, c = tri
            n = np.cross(b-a, c-a)
            n /= np.linalg.norm(n)
            paint, uv = project(name, points, tri, n)
            mesh.poly(tri, paint, uv=uv, group=seam(name, n, paint))
    model = mesh.finish(kind)
    model.pop('rifle_bounds')
    model['anchors'] = ANCHORS[kind]
    return model
