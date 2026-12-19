"""Build the T-07 transport and linked rotor from checked Sculta exports."""
import json
import math
from pathlib import Path

import numpy as np

from dropship_geometry import BODY_SOCKET, ROTOR_AXLE
from dropship_finish import project
from m16_geometry import Mesh
from md2_assets import ROOT, sha
from sculta_mesh import scene, read_parts

HERE = Path(__file__).resolve().parent
SOURCE = HERE / 'sources/dropship'
OUT = ROOT / 'build/dropship-export'
PARTS = ('body', 'main_rotor')
INPUTS = ('common.sculta', *(part + ext for part in PARTS for ext in ('.sculta', '.glb')))
DEPENDENCIES = ('dropship_sculta.py', 'dropship_finish.py', 'sculta_mesh.py', 'md2_assets.py',
                *('sources/dropship/' + name for name in (*INPUTS, 'exports.json')))


def hashes():
    return {name: sha((SOURCE / name).read_bytes()) for name in INPUTS}


def export():
    OUT.mkdir(parents=True, exist_ok=True)
    for part in PARTS:
        script = (SOURCE / 'common.sculta').read_text() + (SOURCE / (part+'.sculta')).read_text()
        list(scene(script, OUT / (part+'.sculta')))
    for part in PARTS:
        name = part+'.glb'
        (SOURCE / name).write_bytes((OUT / name).read_bytes())
    (SOURCE / 'exports.json').write_text(json.dumps(hashes(), indent=2)+'\n')


def seam(name, n):
    # Keep longitudinal creases distinct while smoothing each swept strip.
    if name == 'mast_socket' and abs(n[2]) < .5:
        return 'mast'
    if name == 'rotor_hub' and abs(n[2]) < .9:
        return 'hub'
    if name == 'nose_searchlight' and abs(n[0]) < .5:
        return 'lens'
    if abs(n[0]) < .97 and name.startswith(('transport_', 'rising_', 'engine_', 'wing_pod_')):
        sectors = 6 if name == 'rising_tail_boom' else 8
        return round(math.atan2(n[2], n[1])*sectors/math.tau) % sectors
    return tuple(n.round(4))


def build(kind):
    if kind not in PARTS:
        raise ValueError(kind)
    if hashes() != json.loads((SOURCE / 'exports.json').read_text()):
        raise ValueError('Stale T-07 exports. Run build_dropship.py --export-sculta')
    mesh = Mesh()
    for name, points, faces in read_parts(SOURCE / (kind+'.glb')):
        mesh.part(name)
        for tri in points[faces]:
            a, b, c = tri
            normal = np.cross(b-a, c-a)
            normal /= np.linalg.norm(normal)
            material, uv = project(name, points, tri, normal)
            mesh.poly(tri, material, uv=uv, group=seam(name, normal))
    data = mesh.finish(kind)
    data.pop('rifle_bounds')
    data['anchors'] = {'socket': list(BODY_SOCKET)} if kind == 'body' else {'axle': list(ROTOR_AXLE)}
    return data
