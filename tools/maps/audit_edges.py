#!/usr/bin/env python3
"""Locate unmatched solid face edges and bright lightmap samples in IBSP38 maps.

A closed surface has an opposite edge for every directed edge. Missing pairs
can indicate an open seam, a T-junction or an intentional opening. Inspect
reported sites in the editor before changing geometry. Coordinates of inline
models are local to the model. Liquid surfaces have intentional open edges.
"""

import argparse
import csv
from math import dist
from pathlib import Path

from verify_sandkeep import BSP, ROOT

MAPS = ROOT / 'baseq2/maps'
DEFAULTS = ('pp_sandbox2', 'pp_playroom', 'pp_tile_tide', 'pp_garden_infiltration',
            'pp_sandbox_assault', 'pp_swing_extraction')
SURF_WARP = 8


def unmatched(bsp, model):
    start, count = bsp.models[model][-2:]
    pending = {}
    for face_num in range(start, start + count):
        _, _, first, size, texture, *_ = bsp.faces[face_num]
        info = bsp.texinfo[texture]
        if info[8] & SURF_WARP:
            continue
        for signed in bsp.surfedges[first:first + size]:
            u, v = bsp.edges[abs(signed)]
            if signed < 0:
                u, v = v, u
            a, b = bsp.vertexes[u], bsp.vertexes[v]
            # Different vertex indices can represent the same point. Layered
            # faces (glass, decals) can share a single opposite edge.
            pending.setdefault((a, b), (face_num, texture))
    for (a, b), (face, texture) in pending.items():
        if (b, a) in pending:
            continue
        material = bsp.texinfo[texture][-2].split(b'\0')[0].decode('ascii', 'replace')
        yield (model, face, material, round(dist(a, b), 3), *a, *b)


def audit(path, out):
    bsp = BSP(path)
    edges = [edge for model in range(len(bsp.models)) for edge in unmatched(bsp, model)]
    world = sum(edge[0] == 0 for edge in edges)
    if out:
        for edge in sorted(edges, key=lambda e: (-e[3], e[0], e[1])):
            out.writerow((path.stem, *edge[:4], *(round(x, 4) for x in edge[4:])))
    light = bsp.lumps['lighting']
    samples = len(light) // 3
    clipped = sum(255 in light[i:i+3] for i in range(0, 3 * samples, 3))
    return world, len(edges) - world, max(light, default=0), 100 * clipped / max(1, samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('maps', nargs='*', type=Path, help='BSP files, defaults to the three arenas and three missions')
    parser.add_argument('--csv', type=Path, help='Write each unmatched edge with its face, texture and endpoints')
    args = parser.parse_args()
    paths = args.maps or [MAPS / (name + '.bsp') for name in DEFAULTS]
    if args.csv:
        args.csv.parent.mkdir(parents=True, exist_ok=True)
    stream = args.csv.open('w', newline='') if args.csv else None
    try:
        out = csv.writer(stream, lineterminator='\n') if stream else None
        if out:
            out.writerow(('map', 'model', 'face', 'texture', 'length', 'x1', 'y1', 'z1', 'x2', 'y2', 'z2'))
        print(f'{"Map":30} {"World":>7} {"Inline":>7} {"Peak":>5} {"At 255":>9}')
        for path in paths:
            world, inline, peak, pct = audit(path, out)
            print(f'{path.stem:30} {world:7} {inline:7} {peak:5} {pct:8.2f}%')
    finally:
        if stream:
            stream.close()


if __name__ == '__main__':
    main()
