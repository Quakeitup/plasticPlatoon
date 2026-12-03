#!/usr/bin/env python3
"""Render transparent HUD icons from the project's pistol and grenade meshes."""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from ammo_geometry import add_grenade
from build_m16 import COLORS, MATERIALS
from build_smg import png_bytes
from m16_geometry import Mesh
from pistol_geometry import build_pistol

PICS = Path(__file__).resolve().parents[2] / 'baseq2/pics'


def render_icon(mesh, palette, camera):
    vertices = np.asarray(mesh['vertices'])
    faces = np.asarray(mesh['faces'])
    triangles = vertices[faces]
    camera = np.asarray(camera)
    camera /= np.linalg.norm(camera)
    right = np.cross((0, 0, 1), camera)
    right /= np.linalg.norm(right)
    up = np.cross(camera, right)
    light = camera - 0.4 * right + 0.8 * up
    light /= np.linalg.norm(light)

    points = np.column_stack((vertices @ right, -vertices @ up))
    low, high = points.min(axis=0), points.max(axis=0)
    points = (points - (low + high) / 2) * (108 / (high - low).max()) + 64

    art = Image.new('RGBA', (128, 128))
    draw = ImageDraw.Draw(art)
    for i in np.argsort(triangles.mean(axis=1) @ camera):
        a, b, c = triangles[i]
        normal = np.cross(b - a, c - a)
        if normal @ camera <= 0:
            continue
        normal /= np.linalg.norm(normal)
        shade = 0.76 + 0.39 * max(0, normal @ light)
        color = palette[mesh['materials'][i]]
        draw.polygon([tuple(point) for point in points[faces[i]]],
                     fill=tuple(round(channel * shade) for channel in color) + (255,))

    outline = Image.new('RGBA', art.size, (35, 48, 25))
    outline.putalpha(art.getchannel('A').filter(ImageFilter.MaxFilter(5)))
    outline.alpha_composite(art)
    return png_bytes(outline.resize((32, 32), Image.Resampling.LANCZOS))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify', action='store_true')
    args = parser.parse_args()

    green = dict(zip(MATERIALS, COLORS))
    grenade = Mesh()
    add_grenade(grenade)
    icons = {
        'a_grenades.png': render_icon(grenade.finish('pickup'), green, (0.28, -1., 0.24)),
        'w_blaster.png': render_icon(build_pistol('world'), green, (0.12, -1., 0.32)),
    }
    for name, data in icons.items():
        path = PICS / name
        if args.verify:
            if path.read_bytes() != data:
                raise SystemExit(f'Rebuild outdated HUD icon: {path}')
        elif not path.is_file() or path.read_bytes() != data:
            path.write_bytes(data)


if __name__ == '__main__':
    main()
