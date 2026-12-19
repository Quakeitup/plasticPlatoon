#!/usr/bin/env python3
"""Generate the pilot cabin and instrument pointers. X forward, Y left, Z up.

The origin is the unleaned seat at eye height. See CL_AddHelicopterCockpit for the
pointer pivots and ranges. Run --write or --verify with NumPy and Pillow.
Add --export-sculta to --write to refresh the editable scenes. The earlier
mesh and atlas recipes remain available here for historical comparisons.
"""
import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from build_m16 import encode_md2
from m16_geometry import Mesh

BASE = Path(__file__).resolve().parents[2] / "baseq2/models/vr"
PALETTE = {
    "shell": "#4d713e", "lip": "#80a05a", "seal": "#192321", "rim": "#78837a",
    "panel": "#364441", "dark": "#24332c", "gold": "#ffba35", "red": "#ff5135",
    "mint": "#65ffce", "ivory": "#f7f3d0", "bands": "#20271f", "star": "#4d713e",
    "speed": "#101e21", "climb": "#101e21", "horizon": "#996034", "vent": "#192321",
}


def atlas():
    skin = Image.new("RGB", (256, 256))
    for i, (name, color) in enumerate(PALETTE.items()):
        tile = Image.new("RGB", (64, 64), color)
        d = ImageDraw.Draw(tile)
        if name in ("speed", "climb", "horizon"):
            if name == "horizon":
                d.rectangle((0, 0, 63, 31), "#3995b5")
                d.line((0, 32, 63, 32), "white", 2)
                for y in (18, 25, 39, 46):
                    d.line((25, y, 39, y), "white", 2)
                d.line((9, 32, 23, 32, 32, 36, 41, 32, 55, 32), "#202021", 6)
                d.line((9, 32, 23, 32, 32, 36, 41, 32, 55, 32), PALETTE["gold"], 3)
            else:
                angles = range(-120, 121, 10) if name == "speed" else range(10, 171, 10)
                for a in angles:
                    major = a % (30 if name == "speed" else 40) == (0 if name == "speed" else 10)
                    ink = "ivory" if name == "speed" else "mint"
                    if a >= (100 if name == "speed" else 140):
                        ink = "red"
                    r = math.radians(a)
                    d.line([(32 + t * math.sin(r), 32 - t * math.cos(r))
                            for t in (25, 18 if major else 22)], PALETTE[ink], 3 if major else 1)
                if name == "speed":
                    for x in (23, 31):
                        d.line((x, 43, x + 6, 48, x, 53), PALETTE["mint"], 3)
                else:
                    d.line((12, 25, 17, 19, 22, 25), PALETTE["mint"], 3)
                    d.line((12, 39, 17, 45, 22, 39), PALETTE["red"], 3)
            d.ellipse((4, 4, 59, 59), outline="#bdc7b6", width=2)
        elif name == "bands":
            for x in range(-64, 64, 16):
                d.line((x, 63, x + 63, 0), PALETTE["gold"], 6)
        elif name == "star":
            radii = [27, 12] * 5
            d.polygon([(32 + r * math.sin(a * math.pi / 5), 32 - r * math.cos(a * math.pi / 5))
                       for a, r in enumerate(radii)], PALETTE["ivory"])
        elif name == "vent":
            for y in range(7, 58, 9):
                d.rectangle((8, y, 55, y + 3), PALETTE["rim"])
        else:
            # Molded highlight over the length of each beam.
            for y in range(64):
                gain = 0.79 + 0.31 * math.sin(y * math.pi / 64)
                d.line((0, y, 63, y), tuple(min(255, round(v * gain)) for v in tile.getpixel((0, y))))
        skin.paste(tile, (64 * (i % 4), 64 * (i // 4)))
    # Allow headroom for the renderer's overbright alias lighting.
    return skin.point(lambda value: round(value * .70))


def placard(m, x, y, z, w, h, material):
    m.part(material)
    m.poly([(x, y - w * u, z - h * v) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))],
           material, (-1, 0, 0), [(0, 0), (1, 0), (1, 1), (0, 1)])


def instrument(m, y, radius, dial):
    z = -12.5
    m.tube("socket", [(21.7, y, z, radius, radius), (22.7, y, z, radius + .35, radius + .35)],
           16, "seal", (True, False))
    m.tube("bezel", [(21.5, y, z, radius - .25, radius - .25),
                     (21.7, y, z, radius, radius)], 16, "rim", (True, False))
    m.part(dial)
    angles = [a * math.tau / 16 for a in range(16)]
    m.poly([(21.3, y + (radius - .46) * math.cos(a), z + (radius - .46) * math.sin(a))
            for a in angles], dial, (-1, 0, 0),
           [(.5 - .5 * math.cos(a), .5 - .5 * math.sin(a)) for a in angles])


def cockpit():
    m = Mesh()
    # A wraparound chin window continues underneath the pilot. Keep the
    # centre clear from the horizon through a near-vertical look down.
    m.box("rear floor", (-15, -19.6, -37), (-7, 19.6, -35), "dark", "seal")
    m.limb("rear trim", (-7, -19, -35), (-7, 19, -35), .65, .65, "shell", 8)
    m.box("bulkhead", (-16, -20, -36), (-14, 20, 15), "shell")
    m.box("canopy", (-15, -17, 13.4), (17.45, 17, 16), "dark")
    m.limb("brow", (16, -16.5, 13), (16, 16.5, 13), 1.15, 1.15, "shell", 8)
    m.limb("visor trim", (15, -16, 12.8), (15, 16, 12.8), .48, .48, "seal")
    m.box("overhead", (13, -4.2, 11.5), (16.6, 4.2, 14.5), "panel")
    placard(m, 12.7, 0, 13.1, 3.7, .95, "vent")
    for side in (-1, 1):
        y = side * 19
        m.box("door", (-14, y - 1, -36), (27, y + 1, -12), "dark", "lip")
        m.limb("sill", (-14.5, y, -11.7), (26, y, -11.7), 1.4, 1.4, "shell", 8)
        m.limb("window", (-14, y, -12), (-13, side * 16, 14), 1.7, 1.4, "shell")
        m.limb("rail", (-14, side * 16, 13), (16, side * 16, 13), 1.4, 1.4, "shell")
        # Sloping windshield mullions leave the centre and the chin windows clear.
        foot = np.array([25, y, -12.9])
        top = np.array([16, side * 15, 13])
        m.limb("pillar", foot, top, 1.15, .85, "shell", 8)
        m.limb("gasket", foot - [0, side, 0], top - [0, side * .75, 0], .4, .32, "seal")
        for t in (.12, .83):
            p = foot + t * (top - foot)
            # Share a ring at the color change to avoid overlapping sleeves.
            seam = p + .023 * (top - foot)
            m.limb("band", p, seam, 1.4, 1.4, "gold", 8, caps=(True, False))
            m.limb("collar", seam, p + .06 * (top - foot), 1.4, 1.4, "dark", 8,
                   caps=(False, True))
        m.box("grip console", (-7, side * 15 - 2.5, -35), (15, side * 15 + 2.5, -21), "panel")
        m.limb("lever", (7, side * 15, -21), (12, side * 14, -15), .7, .7, "rim")
        m.limb("grip", (12, side * 14, -16), (12, side * 14, -12), 1.2, 1.2, "seal", 8)
        m.limb("button", (12, side * 14, -12), (12, side * 14, -11.4), .7, .6, "red")
        m.box("footwell", (-7, side * 14.8 - 4.8, -37), (26, side * 14.8 + 4.8, -35), "dark", "seal")
        m.limb("floor trim", (-6.7, side * 10, -35), (25, side * 10, -35), .5, .5, "shell", 8)
        m.limb("chin trim", (25, side * 10, -35), (24, side * 9, -19), .65, .65, "shell", 8)

        # Separate instrument pods leave a wide central gap between the gauges.
        y = side * 13
        m.box("dash", (22.5, y - 5.8, -22), (25, y + 5.8, -8), "shell", "lip")
        m.box("fascia", (22, y - 5.2, -21.5), (22.7, y + 5.2, -8.4), "panel")
        m.box("shade", (21, y - 6.1, -8.5), (25.4, y + 6.1, -7.6), "seal", "dark")
        m.limb("padded edge", (21, y - 5.8, -8), (21, y + 5.8, -8), .78, .78, "shell", 8)
        instrument(m, y, 3.7, "speed" if side > 0 else "climb")
        # X rounds in ~0.17-unit steps. Keep the graphics ahead of the fascia.
        placard(m, 21.75, y, -20.5, 4.7, .45, "bands")
        placard(m, 21.75, y - side * 3.4, -18, 1.3, 1.3, "star")
        for i, color in enumerate(("mint", "gold", "red")):
            switch = y + side * (-1 + 2 * i)
            m.box("switch", (21.7, switch - .8, -19.5), (22.35, switch + .8, -16.6), "seal")
            z = -18.5 if i == 2 else -17.5
            m.box("rocker", (21.1, switch - .55, z - .6), (21.8, switch + .55, z + .6), color)
    return m


def pointer():
    m = Mesh()
    m.box("pointer", (-.08, -.16, -.6), (.08, .16, 2.3), "red")
    m.tube("hub", [(-.26, 0, 0, .44, .44), (0, 0, 0, .5, .5)], 8, "gold", (True, True))
    return m


def encode(model):
    mesh = model.finish("vr")
    tiles = np.array([list(PALETTE).index(name) for name in mesh["materials"]])
    origins = np.column_stack((tiles % 4, tiles // 4)) * 64
    uv = (origins[:, None, :] + 3.5 + np.asarray(mesh["uvs"]) * 57) / 256
    return encode_md2([mesh["vertices"]], [mesh["normals"]], mesh["faces"], uv,
                      ["models/vr/cockpit.png"], ["pilot"])[0]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--verify", action="store_true")
    parser.add_argument("--export-sculta", action="store_true", help="refresh source GLBs and previews")
    args = parser.parse_args()
    import cockpit_sculta
    import cockpit_finish
    if args.export_sculta:
        if not args.write:
            parser.error("--export-sculta requires --write")
        cockpit_sculta.export()
    for name in cockpit_sculta.MODELS:
        mesh = cockpit_sculta.build(name)
        data = cockpit_sculta.encode(mesh)
        path = BASE / (name + ".md2")
        if args.write:
            path.write_bytes(data)
        if path.read_bytes() != data:
            parser.error(f"Stale model {path}")
        print(name, len(mesh["vertices"]), "vertices,", len(mesh["faces"]), "triangles")
    skin = cockpit_finish.atlas()
    path = BASE / "cockpit.png"
    if args.write:
        skin.save(path)
    with Image.open(path) as packed:
        if packed.tobytes() != skin.tobytes():
            parser.error(f"Stale skin {path}")
