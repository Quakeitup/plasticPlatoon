"""Convert Sculta cockpit and live pointer solids into the shared game mesh."""
import hashlib
import json
from pathlib import Path

import numpy as np

from build_m16 import encode_md2
from cockpit_finish import uv
from m16_geometry import Mesh
from sculta_mesh import read_parts, scene

SOURCE = Path(__file__).resolve().parent / "sources/helicopter-cockpit"
OUT = SOURCE.parents[3] / "build/helicopter-cockpit"
MODELS = ('cockpit', 'needle')
EXPORTS = SOURCE / 'exports.json'


def hashes():
    return {f'{model}.{ext}': hashlib.sha256((SOURCE / f'{model}.{ext}').read_bytes()).hexdigest()
            for model in MODELS for ext in ('sculta', 'glb')}


def export():
    OUT.mkdir(parents=True, exist_ok=True)
    for model in MODELS:
        name = model+'.sculta'
        list(scene((SOURCE/name).read_text(), OUT/name))
    for model in MODELS:
        name = model+'.glb'
        (SOURCE/name).write_bytes((OUT/name).read_bytes())
    EXPORTS.write_text(json.dumps(hashes(), indent=2)+'\n')


def build(model):
    if hashes() != json.loads(EXPORTS.read_text()):
        raise ValueError('Stale cabin export. Run build_vr_cockpit.py --write --export-sculta')
    mesh = Mesh()
    for part, vertices, faces in read_parts(SOURCE / (model+'.glb')):
        mesh.part(part)
        for tri in vertices[faces]:
            a, b, c = tri
            normal = np.cross(b-a, c-a)
            normal /= np.linalg.norm(normal)
            tile, coords = uv(part, vertices, tri, normal)
            # Keep the round bezels, seals and controls smooth along the walls.
            if part in ('Speed', 'Climb', 'Hub'):
                group = tile if abs(normal[0]) < .99 else 'front' if normal[0] < 0 else 'rear'
            elif part.startswith(('Seal', 'Rib', 'Chin', 'Lever', 'Button', 'Grip', 'Boot')):
                group = ('top' if normal[2] > 0 else 'base') if abs(normal[2]) > .99 else 'side'
            else:
                group = tuple(normal.round(3))
            mesh.poly(tri, tile, uv=coords, group=group)
    return mesh.finish('cockpit')


def encode(mesh):
    return encode_md2([mesh['vertices']], [mesh['normals']], mesh['faces'], mesh['uvs'],
                      ['models/vr/cockpit.png'], ['pilot'])[0]
