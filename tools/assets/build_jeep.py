#!/usr/bin/env python3
"""Build the original molded toy jeep MD2 and its player-color skins."""
from __future__ import annotations

import argparse
import colorsys
import io
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from build_color_variants import supported_palette
from build_heavy_tank import Mesh
from build_m16 import encode_md2
from md2_assets import MD2, ROOT, normal_table, sha

DIRECTORY = 'models/vehicles/plastic_jeep'
MODEL = f'{DIRECTORY}/tris.md2'
SKIN = f'{DIRECTORY}/tan.png'
MANIFEST = ROOT / 'tools/assets/jeep-manifest.json'
WHEEL_FRAMES = 8
TILE_SIZE = 64
ATLAS_SIZE = TILE_SIZE * 4
BODY, EDGE, HIGHLIGHT, HOOD, SIDE, RUBBER, TREAD, HUB, SEAT, GLASS, GRILLE, LAMP, TAIL, STEEL, DASH, FLOOR = range(16)
NEUTRAL_PAINT = (187, 147, 92)


def scale_color(color, scale):
    return tuple(min(255, round(channel * scale)) for channel in color)


def team_paint(pigment):
    # Open the highlights so dark soldier pigments remain readable on a vehicle.
    value = .42 + .52 * pigment['value'] ** .62
    saturation = min(.84, pigment['saturation'] * .92)
    return tuple(round(channel * 255) for channel in
                 colorsys.hsv_to_rgb(pigment['hue'], saturation, value))


def texture(paint):
    edge, highlight = scale_color(paint, .77), scale_color(paint, 1.13)
    materials = (
        paint, edge, highlight, paint, paint, (46, 45, 39), (55, 54, 46), edge,
        (73, 65, 48), (61, 85, 87), (38, 37, 32), (239, 215, 142),
        (167, 53, 30), (52, 53, 49), (50, 51, 43), (62, 58, 47),
    )
    image = Image.new('RGB', (ATLAS_SIZE, ATLAS_SIZE))
    pixels = image.load()
    for material, color in enumerate(materials):
        x, y = material % 4 * TILE_SIZE, material // 4 * TILE_SIZE
        for v in range(TILE_SIZE):
            for u in range(TILE_SIZE):
                pigment = .94 + .10 * v / (TILE_SIZE - 1)
                fleck = ((u * 13 + v * 7 + material) % 5 - 2) * .003
                pixels[x + u, y + v] = scale_color(color, pigment + fleck)

    def patch(material, painter):
        x, y = material % 4 * TILE_SIZE, material // 4 * TILE_SIZE
        tile = image.crop((x, y, x + TILE_SIZE, y + TILE_SIZE))
        painter(ImageDraw.Draw(tile))
        image.paste(tile, (x, y))

    def hood(draw):
        draw.rounded_rectangle((10, 9, 53, 54), 5, outline=edge, width=2)
        draw.line((12, 53, 51, 53), fill=highlight, width=2)
        for y in (21, 29, 37, 45):
            draw.line((14, y, 22, y), fill=edge, width=2)
            draw.line((41, y, 49, y), fill=edge, width=2)
        star = []
        for corner in range(10):
            angle = corner * math.pi / 5
            radius = 11 if corner % 2 == 0 else 4.7
            star.append((31.5 + radius * math.cos(angle), 32 + radius * math.sin(angle)))
        draw.polygon(star, fill=(229, 219, 184))

    def side(draw):
        draw.rounded_rectangle((8, 9, 55, 54), 5, outline=edge, width=2)
        draw.line((12, 51, 51, 51), fill=highlight, width=2)
        for u in (13, 50):
            for v in (17, 46):
                draw.ellipse((u - 2, v - 2, u + 2, v + 2), fill=highlight, outline=edge)

    def tread(draw):
        for y in (13, 31, 49):
            draw.line((6, y + 6, 32, y - 5, 57, y + 6), fill=(36, 36, 33), width=5)
            draw.line((6, y + 8, 32, y - 3, 57, y + 8), fill=(71, 68, 58), width=2)

    def hub(draw):
        draw.ellipse((5, 5, 58, 58), fill=(42, 42, 37), outline=highlight, width=2)
        draw.ellipse((12, 12, 51, 51), fill=edge, outline=paint, width=2)
        draw.ellipse((24, 24, 39, 39), fill=highlight, outline=(62, 60, 50), width=2)
        for index in range(5):
            angle = index * math.tau / 5
            x, y = 32 + 14 * math.cos(angle), 32 + 14 * math.sin(angle)
            draw.ellipse((x - 2, y - 2, x + 2, y + 2), fill=(58, 54, 45))

    def seat(draw):
        draw.rounded_rectangle((9, 8, 54, 55), 7, outline=(100, 90, 64), width=2)
        for x in (20, 31, 42):
            draw.line((x, 13, x, 50), fill=(53, 47, 38), width=2)

    def glass(draw):
        draw.rectangle((8, 8, 55, 55), fill=(59, 82, 89), outline=(37, 54, 57), width=2)
        draw.polygon(((9, 28), (9, 37), (41, 54), (51, 54)), fill=(100, 126, 128))
        draw.polygon(((9, 15), (9, 18), (55, 44), (55, 41)), fill=(83, 106, 112))
        draw.line((11, 53, 52, 53), fill=(145, 164, 156), width=2)

    def grille(draw):
        for x in (10, 17, 24, 31, 38, 45, 52):
            draw.rounded_rectangle((x, 9, x + 4, 54), 2, fill=(23, 25, 23))
            draw.line((x + 4, 12, x + 4, 50), fill=edge)

    def lens(draw, highlight):
        draw.ellipse((6, 6, 57, 57), outline=(81, 72, 52), width=3)
        draw.arc((13, 13, 50, 50), 198, 309, fill=highlight, width=4)

    def dash(draw):
        for x in (14, 31, 48):
            draw.ellipse((x - 6, 22, x + 6, 34), fill=(21, 25, 23), outline=(113, 110, 86))
            draw.line((x, 28, x + 3, 25), fill=(202, 196, 155))

    for material, painter in (
        (HOOD, hood), (SIDE, side), (TREAD, tread), (HUB, hub),
        (SEAT, seat), (GLASS, glass), (GRILLE, grille),
        (LAMP, lambda draw: lens(draw, (255, 249, 189))),
        (TAIL, lambda draw: lens(draw, (234, 107, 64))), (DASH, dash),
    ):
        patch(material, painter)

    output = io.BytesIO()
    image.save(output, format='PNG', compress_level=9)
    return output.getvalue()


def fender(mesh, side, sections):
    """Span the wheel with a flat top and bent-down ends."""
    inner, outer = side * 13.6, side * 22.5
    for (x, floor, roof), (next_x, next_floor, next_roof) in zip(sections, sections[1:]):
        mesh.poly([(x, inner, roof), (next_x, inner, next_roof),
                   (next_x, outer, next_roof), (x, outer, roof)], HIGHLIGHT, [0, 0, 1])
        mesh.poly([(x, inner, floor), (next_x, inner, next_floor),
                   (next_x, outer, next_floor), (x, outer, floor)], EDGE, [0, 0, -1])
        for y, outward in ((inner, -side), (outer, side)):
            mesh.poly([(x, y, floor), (next_x, y, next_floor),
                       (next_x, y, next_roof), (x, y, roof)], BODY, [0, outward, 0])
    for (x, floor, roof), outward in ((sections[0], -1), (sections[-1], 1)):
        mesh.poly([(x, inner, floor), (x, outer, floor),
                   (x, outer, roof), (x, inner, roof)], EDGE, [outward, 0, 0])


def steering_wheel(mesh, center):
    """A single smooth ring keeps the small rim within the MD2 vertex budget."""
    cx, cy, cz = center
    base = len(mesh.vertices)
    sides, profile = 10, 5
    for side in range(sides):
        angle = side * math.tau / sides
        for point in range(profile):
            around = point * math.tau / profile
            radius = 3 + .57 * math.cos(around)
            mesh.vertices.append([cx + .57 * math.sin(around), cy + radius * math.cos(angle),
                                  cz + radius * math.sin(angle)])
            mesh.normals.append([math.sin(around), math.cos(around) * math.cos(angle),
                                 math.cos(around) * math.sin(angle)])
    for side in range(sides):
        for point in range(profile):
            next_side, next_point = (side + 1) % sides, (point + 1) % profile
            a, b = base + side * profile + point, base + side * profile + next_point
            c, d = base + next_side * profile + point, base + next_side * profile + next_point
            mesh.faces.extend([[a, c, d], [a, d, b]])
            mesh.uvs.extend([[mesh.uv(STEEL, .5, .5)] * 3] * 2)
    mesh.cylinder((cx, cy - 2.65, cz), (cx, cy + 2.65, cz), .65, STEEL, STEEL, 6)


def body():
    mesh = Mesh()
    # Ladder chassis, open passenger tub, chamfered hood and flat front grille.
    mesh.box((-36, -16, -8), (36, 16, -3), EDGE, FLOOR)
    mesh.ring_hull([(6, 34, -14, 14, -3, 1.5),
                    (6, 35, -15.5, 15.5, 10, 2.5),
                    (7, 34, -14.5, 14.5, 13, 2.5)], BODY, HOOD)
    mesh.box((34.5, -11, 0), (36, 11, 10), EDGE, HIGHLIGHT, front=GRILLE)
    mesh.box((35.5, -20, -6), (39, 20, -2), EDGE, HIGHLIGHT)
    mesh.box((-38, -18.5, -7), (-34, 18.5, -3), EDGE, HIGHLIGHT)
    mesh.box((-35, -15, -3), (-32, 15, 9), BODY, HIGHLIGHT)
    mesh.box((-32.5, -13, 5), (-26, 13, 8), FLOOR, SEAT)
    for side in (-1, 1):
        y = side * 13.4
        outer_y = side * 16
        low, high = sorted((y, outer_y))
        mesh.box((-35, low, -3), (-15, high, 8), BODY, HIGHLIGHT)
        mesh.box((-15, low, -3), (7, high, .8), BODY, HIGHLIGHT)
        mesh.poly([(-14, side * 16.2, -2.7), (-1, side * 16.2, -2.7),
                   (-1, side * 16.2, .5), (-14, side * 16.2, .5)], SIDE, [0, side, 0])
        low, high = sorted((side * 15, side * 21.5))
        mesh.box((-14, low, -5.5), (10, high, -3.5), STEEL, TREAD)
        fender(mesh, side, [(10, 2.5, 3.5), (15, 5.5, 8), (31, 5.5, 8), (36, 3, 4.5)])
        fender(mesh, side, [(-35, -.3, 1), (-30, 4.2, 6.5), (-17, 4.2, 6.5), (-12, -.3, 1)])
        mesh.cylinder((35, y, 7.1), (36.8, y, 7.1), 3.8, BODY, LAMP, 12)
        mesh.cylinder((-34.5, y, 2.1), (-36.1, y, 2.1), 1.9, EDGE, TAIL, 8)
        # Seat cushions and slanted backs rise above the open entry sill.
        yl, yh = sorted((side * 1.7, side * 11.8))
        mesh.ring_hull([(-16.5, -5.5, yl, yh, -1, 1.25),
                        (-15.7, -6.1, yl + .4, yh - .4, 3, 1.25)], SEAT, SEAT)
        mesh.ring_hull([(-17, -13, yl, yh, 2, 1),
                        (-19, -15, yl + .5, yh - .5, 13, 1)], SEAT, SEAT)
        # Roll hoop, tied back on each side so the body still reads open.
        mesh.cylinder((-20, side * 13.3, 5), (-20, side * 12.3, 23),
                      1.3, EDGE, HIGHLIGHT, 8)
        mesh.cylinder((-32, side * 13, 7), (-20, side * 12.3, 22),
                      1.1, EDGE, HIGHLIGHT, 8)
    mesh.cylinder((-20, -12.6, 23), (-20, 12.6, 23), 1.3, EDGE, HIGHLIGHT, 8)

    # The windshield has two framed panes and a dashboard on the cabin side.
    for y in (-14, 0, 14):
        mesh.cylinder((7, y, 12.6), (3, y, 24.6), 1.1, EDGE, HIGHLIGHT, 8)
    for x, z in ((7, 12.6), (3, 24.6)):
        mesh.cylinder((x, -14, z), (x, 14, z), 1.25, BODY, HIGHLIGHT, 8)
    for a, b in ((-13.5, -.5), (.5, 13.5)):
        pane = [(6.9, a, 13.2), (6.9, b, 13.2), (3.1, b, 24.2), (3.1, a, 24.2)]
        mesh.poly(pane, GLASS, [1, 0, 0])
        mesh.poly([(x - .4, y, z) for x, y, z in pane], GLASS, [-1, 0, 0])
    mesh.poly([(5.65, -12, 5), (5.65, 12, 5), (5.65, 12, 11),
               (5.65, -12, 11)], DASH, [-1, 0, 0])
    mesh.cylinder((6, 6.8, 6.5), (.5, 6.8, 10.5), 1, STEEL, STEEL, 8)
    steering_wheel(mesh, (-.1, 6.8, 10.7))

    # Tail-mounted spare and a flat, compact service box.
    mesh.cylinder((-35.1, -2.2, 5), (-38.5, -2.2, 5), 7.5, TREAD, RUBBER, 16)
    mesh.cylinder((-38.4, -2.2, 5), (-39, -2.2, 5), 4.3, EDGE, HUB, 12)
    mesh.box((-36.5, 6, 2), (-32, 11.5, 9), EDGE, HIGHLIGHT)
    return mesh


def wheel(mesh, x, side, phase):
    center = np.array([x, 0, -6.])
    first = len(mesh.vertices)
    mesh.cylinder((x, side * 14.8, -6), (x, side * 22.2, -6), 10, TREAD, RUBBER, 16)
    mesh.cylinder((x, side * 21.9, -6), (x, side * 23, -6), 6.7, EDGE, HUB, 12)
    c, s = math.cos(phase), math.sin(phase)
    rotation = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
    mesh.vertices[first:] = ((mesh.vertices[first:] - center) @ rotation.T + center).tolist()
    mesh.normals[first:] = (np.asarray(mesh.normals[first:]) @ rotation.T).tolist()


def build_model():
    mesh = body()
    static_vertices = len(mesh.vertices)
    positions, normals = [], []
    for frame in range(WHEEL_FRAMES):
        pose = Mesh()
        phase = frame * math.tau / WHEEL_FRAMES
        for x in (-24, 24):
            for side in (-1, 1):
                wheel(pose, x, side, phase)
        positions.append(mesh.vertices + pose.vertices)
        normals.append(mesh.normals + pose.normals)
    faces = mesh.faces + [[vertex + static_vertices for vertex in face] for face in pose.faces]
    data, _ = encode_md2(positions, normals, faces, mesh.uvs + pose.uvs,
                         [SKIN], [f'wheel{i:02}' for i in range(WHEEL_FRAMES)])
    model = MD2.read(data)
    for vertices, frame_normals in zip(model.positions, model.normals):
        points = vertices[model.faces]
        cross = np.cross(points[:, 1] - points[:, 0], points[:, 2] - points[:, 0])
        light_normals = normal_table()[frame_normals][model.faces].mean(axis=1)
        if (np.einsum('ij,ij->i', cross, light_normals) >= 0).any():
            raise ValueError('Jeep MD2 winding disagrees with the exterior lighting normals')
    return model


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify', action='store_true', help='compare reproducible output bytes')
    args = parser.parse_args()
    model = build_model()
    palette, palette_inputs = supported_palette()
    assets = {MODEL: model.data, SKIN: texture(NEUTRAL_PAINT)}
    for name, pigment in palette.items():
        assets[f'{DIRECTORY}/colors/tris_{name}.png'] = texture(team_paint(pigment))
    manifest = {
        'schema': 1,
        'generator': 'tools/assets/build_jeep.py',
        'description': 'Original open-top molded toy utility jeep with rotating road wheels',
        'coordinate_contract': {'forward_axis': '+X', 'ground_z': -16, 'wheel_frames': WHEEL_FRAMES},
        'model': {'path': MODEL, **model.stats()},
        'selectable_player_palette_inputs': palette_inputs,
        'skins': {path: sha(data) for path, data in sorted(assets.items()) if path != MODEL},
    }
    outputs = {ROOT / 'baseq2' / path: data for path, data in assets.items()}
    outputs[MANIFEST] = (json.dumps(manifest, indent=2) + '\n').encode()
    for path, data in outputs.items():
        if args.verify:
            if path.read_bytes() != data:
                raise ValueError(f'Jeep asset differs from reproducible build: {path}')
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    print(f'{"Verified" if args.verify else "Built"} {MODEL} and {len(assets) - 1} skins')


if __name__ == '__main__':
    main()
