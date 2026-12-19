"""Read the editable H-07 tank components and bake the engine-facing seams."""

from pathlib import Path
import hashlib
import json
from types import SimpleNamespace

import numpy as np

from heavy_tank_finish import surface
from sculta_mesh import read_parts, scene

HERE = Path(__file__).resolve().parent
SRC = HERE / 'sources/heavy-tank'
PARTS = ('hull', 'turret')


def hashes():
    files = ('common.sculta', *(part+ext for part in PARTS for ext in ('.sculta', '.glb')))
    return {name: hashlib.sha256((SRC / name).read_bytes()).hexdigest() for name in files}


def export():
    out = HERE.parents[1] / 'build/tank-export'
    out.mkdir(parents=True, exist_ok=True)
    common = (SRC / 'common.sculta').read_text()
    for part in PARTS:
        name = f'{part}.sculta'
        list(scene(common + (SRC / name).read_text(), out / name))
    for part in PARTS:
        name = f'{part}.glb'
        (SRC / name).write_bytes((out / name).read_bytes())
    (SRC / 'exports.json').write_text(json.dumps(hashes(), indent=2) + '\n')


def geometry(part):
    if part not in PARTS:
        raise ValueError(part)
    if hashes() != json.loads((SRC / 'exports.json').read_text()):
        raise ValueError('Stale tank scene or GLB. Run build_heavy_tank.py --export-sculta')
    vertices, normals, faces, uvs = [], [], [], []
    for name, points, triangles in read_parts(SRC / f'{part}.glb'):
        indices = {}
        for tri in points[triangles]:
            a, b, c = tri
            normal = np.cross(b-a, c-a)
            normal /= np.linalg.norm(normal)
            uvs.append(surface(name, points, tri, normal))
            face = []
            for point in tri:
                # Smooth along turned barrels and wheel treads. The bore has
                # inward-facing normals and shares no normals with the lip.
                n = normal
                if name in ('barrel', 'coax') and abs(n[0]) < .001:
                    n = np.array((0., point[1] + (13 if name == 'coax' else 0), point[2]-8))
                    n /= np.linalg.norm(n)
                    if n @ normal < 0:
                        n = -n
                if name.startswith(('wheel', 'drive')) and abs(n[1]) < .001:
                    n = point - points.mean(0)
                    n[1] = 0
                    n /= np.linalg.norm(n)
                if name in ('race', 'bearing', 'cupola') and abs(n[2]) < .001:
                    n = point - points.mean(0)
                    n[2] = 0
                    n /= np.linalg.norm(n)
                key = (*point, *np.round(n, 5))
                if key not in indices:
                    indices[key] = len(vertices)
                    vertices.append(point)
                    normals.append(n)
                face.append(indices[key])
            faces.append(face)
    return SimpleNamespace(vertices=vertices, faces=faces, normals=normals, uvs=uvs)
