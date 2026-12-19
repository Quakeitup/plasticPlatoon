"""H-17 gunship scene exports, material assignments and MD2 normal splits."""
import json
import math
from pathlib import Path

import numpy as np

from build_m16 import encode_md2
from helicopter_finish import project
from m16_geometry import Mesh
from md2_assets import ROOT, sha
from sculta_mesh import read_parts, scene

HERE = Path(__file__).resolve().parent
SOURCE = HERE / 'sources/helicopter'
OUT = ROOT / 'build/helicopter-export'
PARTS = ('body', 'main_rotor', 'tail_rotor')
INPUTS = ('common.sculta', *(kind + ext for kind in PARTS for ext in ('.sculta', '.glb')))
DEPENDENCIES = ('helicopter_sculta.py', 'helicopter_finish.py', 'build_m16.py', 'm16_geometry.py',
                'sculta_mesh.py', 'md2_assets.py', 'sources/helicopter/exports.json')


def hashes():
    return {f: sha((SOURCE / f).read_bytes()) for f in INPUTS}


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    for detail in PARTS:
        code = (SOURCE / 'common.sculta').read_text() + (SOURCE / f'{detail}.sculta').read_text()
        list(scene(code, OUT / f'{detail}.sculta'))
    for detail in PARTS:
        name = f'{detail}.glb'
        (SOURCE / name).write_bytes((OUT / name).read_bytes())
    (SOURCE / 'exports.json').write_text(json.dumps(hashes(), indent=2)+'\n')


def build_mesh(detail):
    if hashes() != json.loads((SOURCE / 'exports.json').read_text()):
        raise ValueError('Stale gunship exports. Run build_helicopter.py --export-sculta')
    mesh = Mesh()
    for name, points, faces in read_parts(SOURCE / f'{detail}.glb'):
        mesh.part(name)
        for tri in points[faces]:
            a, b, c = tri
            normal = np.cross(b-a, c-a)
            normal /= np.linalg.norm(normal)
            material, uv = project(name, points, tri, normal)
            group = tuple(normal.round(3))
            # Keep the tube mouths, glazing frames and flat pod ends crisp.
            if name.startswith(('Cannon', 'Tube', 'Pod', 'Chin', 'Exhaust')) and abs(normal[0]) < .54:
                group = 'round'
            elif name in ('Mast', 'MainHub') and abs(normal[2]) < .82:
                group = 'shaft'
            elif name in ('Axle', 'TailHub') and abs(normal[1]) < .1:
                group = 'shaft'
            elif name in ('Keel', 'EngineL', 'EngineR', 'Boom', 'Canopy') and abs(normal[0]) < .96:
                # Smooth longitudinally along the loft, keeping the creases
                # between the roof, cheeks, windows and belly distinct.
                angle = math.atan2(normal[2], normal[1])
                sectors = 6 if name == 'Boom' else 8
                group = round(angle * sectors / math.tau) % sectors
            mesh.poly(tri, material, uv=uv, group=group)
    return mesh.finish(detail)


def encode(detail, skin):
    mesh = build_mesh(detail)
    count = 32 if detail == 'body' else 1
    names = [f'flight{i:02}' for i in range(count)]
    raw, _ = encode_md2([mesh['vertices']]*count, [mesh['normals']]*count,
                        mesh['faces'], mesh['uvs'], [skin], names)
    return raw
