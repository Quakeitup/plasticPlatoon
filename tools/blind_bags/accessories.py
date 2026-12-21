#!/usr/bin/env python3
"""Fit the Sculta dress kit to both soldier animation sets and bake its portraits."""
import argparse
import hashlib
import json
import struct
import subprocess

import numpy as np
from PIL import Image, ImageOps

from build import BASE, ROOT, model, studio, texture
from build_m16 import encode_md2, vertex_normals
from sculta_mesh import read_parts


SOURCE = ROOT/'tools/assets/sources/soldier-style'
GLB = SOURCE/'kit.glb'
DIRECTORY = 'models/objects/soldier_style'
SKIN = DIRECTORY + '/skin.png'
PARTS = ('helmet', 'shades', 'pack')


def hashes():
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in (SOURCE/'kit.sculta', GLB)}


def export(sculta):
    review = ROOT/'build/soldier-style'
    review.mkdir(parents=True, exist_ok=True)
    subprocess.run([sculta, '--version'], check=True)
    with (review/'inspect.txt').open('w') as report:
        subprocess.run([sculta, 'eval', '--strict', '--scene', '--out', GLB, '--render',
                        review/'kit.png', '--size', '1000', SOURCE/'kit.sculta'], stdout=report, check=True)
    # The WASM CLI prints its mesh inspection with eval. Validate the GLB
    # independently through the same named-part importer used by the game.
    list(read_parts(GLB))
    (SOURCE/'exports.json').write_text(json.dumps(hashes(), indent=2) + '\n')


def materials():
    """Use the authored GLB colors, including the separate metallic and glass finishes."""
    data = GLB.read_bytes()
    size, = struct.unpack_from('<I', data, 12)
    gltf = json.loads(data[20:20+size])
    ids = {n['name']: gltf['meshes'][n['mesh']]['primitives'][0]['material'] for n in gltf['nodes']}
    pixels = np.zeros((256, 256, 3))
    y, x = np.mgrid[-1:1:64j, -1:1:64j]
    for i, mat in enumerate(gltf['materials']):
        row, col = divmod(i, 4)
        linear = np.array(mat['pbrMetallicRoughness']['baseColorFactor'][:3])
        srgb = np.where(linear < .0031308, 12.92*linear, 1.055*linear**(1/2.4)-.055)
        color = srgb * (215 - 30*y - 18*x*x)[..., None]
        if mat['name'] in ('Gold', 'PaleGold', 'Glass'):
            color += np.exp(-((y+.36+.2*x)*4)**2)[..., None] * [29, 43, 54]
        if mat['name'] in ('Canvas', 'Strap'):
            edge = np.maximum(abs(x), abs(y))
            color[(edge > .72) & (edge < .77)] *= .68
            color[(edge > .77) & (edge < .81)] *= 1.19
            color[(edge > .64) & (edge < .69) & ((x+y) % .18 < .095)] *= 1.36
        pixels[row*64:row*64+64, col*64:col*64+64] = color
    return ids, texture(pixels)


def mesh(name, ids):
    vertices, faces, uvs = [], [], []
    start = 0
    for part, points, triangles in read_parts(GLB):
        if not part.lower().startswith(name):
            continue
        # Project along each face's dominant normal, leaving a four-texel
        # border inside the material tile for filtering and mipmaps.
        local = (points - points.min(0))/np.ptp(points, axis=0)
        row, col = divmod(ids[part], 4)
        for face in triangles:
            a, b, c = points[face]
            normal = np.cross(b-a, c-a)
            u, v = np.delete(local[face], abs(normal).argmax(), axis=1).T
            uvs.append((np.column_stack((u, 1-v))*56 + [col*64+4, row*64+4])/256)
        vertices.append(points)
        faces.append(triangles + start)
        start += len(points)
    points, faces = np.vstack(vertices), np.vstack(faces)
    return points, vertex_normals(points, faces), faces, np.array(uvs)


def poses(body, pack):
    """Recover one rigid pose per MD2 frame from vertices on the head or jacket."""
    x, y, z = body.positions[0].T
    anchor = ((x < -3.6) & (abs(y) < 3.4) & (z > 10) & (z < 18)) if pack else (z > 23)
    points = body.positions[:, anchor]
    if points.shape[:2] != (198, 10 if pack else 72):
        raise ValueError('Review the attachment landmarks on the updated soldier')
    origin = points.mean(axis=1, keepdims=True)
    local = points - origin
    left, _, right = np.linalg.svd(local[0].T @ local)
    # Prevent reflections where the shoulder blades become nearly coplanar.
    left[np.linalg.det(left @ right) < 0, :, -1] *= -1
    rotation = left @ right
    error = np.linalg.norm(local[0] @ rotation - local, axis=2)
    if error.max() > (2.0 if pack else 1.4):
        raise ValueError('Attachment registration drifted outside the reviewed animation')
    return rotation, origin - origin[0] @ rotation


def build(verify=False):
    if hashes() != json.loads((SOURCE/'exports.json').read_text()):
        raise ValueError('Stale Sculta export. Rebuild with --export-sculta.')
    (BASE/DIRECTORY).mkdir(exist_ok=True, parents=True)
    (BASE/'pics/bags').mkdir(exist_ok=True, parents=True)

    def image(path, paint):
        if verify:
            with Image.open(BASE/path) as stored:
                if stored.size != paint.size or stored.tobytes() != paint.tobytes():
                    raise ValueError('Stale image: ' + path)
        else:
            paint.save(BASE/path)

    ids, atlas = materials()
    image(SKIN, atlas)
    for slot, name in enumerate(PARTS):
        points, normals, faces, uvs = mesh(name, ids)
        for suffix in ('', '_pistol'):
            body = model(f'players/soldier/tris{suffix}.md2')
            rotation, offset = poses(body, name == 'pack')
            data, stats = encode_md2(points @ rotation + offset, normals @ rotation,
                                     faces, uvs, [SKIN], body.names)
            path = BASE/DIRECTORY/f'{name}{suffix}.md2'
            if verify:
                if path.read_bytes() != data:
                    raise ValueError(f'Stale model: {path}')
            else:
                path.write_bytes(data)
            print(path.name, len(faces), 'triangles,', len(body.names), 'frames, max error',
                  round(stats['max_vertex_quantization_error'], 4))
        angle, tilt = ((-16, 15), (-22, 15), (144, 16))[slot]
        render = studio([f'{DIRECTORY}/{name}.md2'], angle, tilt, size=480)
        portrait = ImageOps.expand(render(atlas), border=16)
        image(f'pics/bags/style{slot}.png', portrait)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group()
    action.add_argument('--export-sculta', action='store_true')
    action.add_argument('--verify', action='store_true')
    parser.add_argument('--sculta', default='sculta', help='Sculta 0.4.8-dev executable')
    args = parser.parse_args()
    if args.export_sculta:
        export(args.sculta)
    build(args.verify)
