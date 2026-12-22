#!/usr/bin/env python3
"""Compile the 4x4 ability atlas and draw RGBA sprites for Zombies."""
from pathlib import Path
import math
import random
import struct
import subprocess

import numpy as np
from PIL import Image, ImageDraw

from md2_assets import MD2, raster as draw_model

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / "baseq2"
ATLAS = ROOT / "tools/assets/sources/zombies/abilities.png"
NAMES = """mut_lunge mut_leap mut_toxic_fumes mut_feast
mut_bloat mut_clawed_feet mut_volatile_spores mut_carapace
mut_tentacles mut_unnatural_senses zult_vomit zult_rage
zult_invisibility zult_wings zult_quantum_tunneling zult_monstrosity""".split()


def icons():
    pics = BASE / "pics"
    (pics / "hud").mkdir(exist_ok=True)
    for n, name in enumerate(NAMES):
        outputs = [(32, pics / f"pp_{name}.png"), (384, pics / f"pp_qm_{name}.jpg")]
        if name == "mut_volatile_spores":
            outputs.extend((32, folder / "a_spores.png") for folder in (pics, pics / "hud"))
        for size, out in outputs:
            crop = f"crop=iw/4:ih/4:iw*{n%4}/4:ih*{n//4}/4,scale={size}:{size}:flags=lanczos"
            subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", str(ATLAS), "-vf",
                            crop, "-q:v", "2", "-frames:v", "1", str(out)], check=True)


def boulder_icon():
    model = MD2.read((BASE / "models/zombie/boulder.md2").read_bytes())
    texture = Image.open(BASE / "models/zombie/plastic.png")
    points = model.positions[0]
    center = (points.max(axis=0) + points.min(axis=0)) / 2
    radius = np.linalg.norm(points-center, axis=1).max()
    tile, mask = draw_model(model, texture, 48, 192, (center, radius), elevation=19, cull_front=True)
    pixels = np.asarray(tile, dtype=float)[:, :, :3]
    shaded = np.clip(pixels * 1.7 + 30, 0, 255)
    icon = Image.fromarray(np.dstack((shaded, mask * 255)).astype('uint8'))
    for folder in (BASE / "pics", BASE / "pics/hud"):
        icon.resize((32, 32), Image.Resampling.LANCZOS).save(folder / "a_throwable_boulder.png")


def raster(kind, frame):
    """Shade a field of liquid droplets, or sample billowing fractal noise."""
    rng = random.Random(3719 if kind == "bloat" else 1501)
    y, x = np.mgrid[-1:1:160j, -1:1:160j]
    t = frame / 7
    r = np.hypot(x, y)
    if kind in ("fumes", "dust"):
        # Advect the noise through a curling edge. Keep the frame bounds
        # fixed so the client can grow each puff smoothly over its lifetime.
        dust = kind == "dust"
        u = x + .11*np.sin(5*y + 2*t) + .04*np.sin(11*y - t)
        v = y + .09*np.cos(4*x - t) + .04*np.sin(9*x + 2*t)
        n = 0
        for octave in range(5):
            for j in range(7):
                a = rng.uniform(0, math.tau)
                phase = rng.uniform(0, math.tau) + t * 1.3
                coord = u * math.cos(a) + (v + t * .11) * math.sin(a)
                n += np.sin(coord * (5 << octave) + phase) / (6 * 1.65 ** octave)
        edge = np.clip((1-r)*4, 0, 1)
        density = 1 - np.hypot(u, v) + .48*n
        alpha = np.clip(density * (1.65 if dust else 1.24), 0, 1) * edge
        light = np.clip(.56 + n*.55 - y*.24, 0, 1)
        if dust:
            # Leave headroom for the GL sprite brightness boost.
            gray = 56 + 108*light
            return np.stack((gray, gray, gray, alpha*241), axis=-1)
        return np.stack((58 + 117*light, 130 + 116*light,
                         18 + 34*light, alpha*210), axis=-1)
    burst = kind in ("splash", "bloat")
    pool = kind == "pool"
    thick = kind == "bloat"
    field = np.full(x.shape, -2.)
    for i in range(96 if burst else 46):
        a = rng.uniform(0, math.tau)
        d = rng.random() ** .72
        radius = rng.uniform(.08, .24) * (1 - .64 * d)
        if burst:
            extent = d * (.34 + .55 * t)
            cy = math.sin(a) * extent + (.47 if thick else .22) * t ** 2 - .1
            cx = math.cos(a) * extent
            radius *= (1.35 if thick else .9) * (1 - .38 * t)
        else:
            extent = d * .80
            cy = math.sin(a + t) * extent
            cx = math.cos(a + t) * extent
        dx, dy = x - cx, y - cy
        if thick:
            # Long sticky strands and a few heavy falling drops.
            dy /= 1.4 + .55 * math.cos(8 * a)
        field = np.maximum(field, 1 - (dx*dx + dy*dy) / radius**2)
    if pool:
        edge = .74 + .075 * np.sin(15 * x + t * 6) + .09 * np.sin(13 * y)
        field = np.maximum(field, (edge - r) * .94)
    if burst:
        a = np.arctan2(y + .1, x)
        ripple = np.sin(13 * a + t) * .21 + np.cos(25 * a) * .14
        field = np.maximum(field, (.29 + ripple + .21 * t - r) * 3 - .26 * t)
    alpha = np.clip(field * 10, 0, 1) * np.clip((1 - r) * 10, 0, 1)
    dy, dx = np.gradient(np.clip(field, 0, 1))
    light = np.clip(.55 + .38 * field + 1.8 * (dy + dx), 0, 1)
    glints = np.clip((light - .93) * 14, 0, 1)
    return np.stack((25 + (186 if thick else 144)*light**2 + 63*glints,
                     68 + 182 * light, 4 + 24*light + 135*glints, alpha*255), axis=-1)


def morph_slime(side):
    """Mold a sheet of slime from tapered jets, hanging strands and beads."""
    drop = side == "drop"
    w, h = (48, 48) if drop else (256, 512)
    y, x = np.mgrid[:h, :w] + .5
    if side == "right":
        x = w - x
    rng = random.Random(179 if side == "right" else 714)
    if not drop:
        # Bend the jets as if the sheet is stretching under its own weight.
        y -= (np.sin(.085*x + .04*y)*3.6 + np.cos(.103*y - .023*x)*2.8)
        x += 2*np.cos(.14*y + .07*x)
    field = np.full(x.shape, -100.)

    def strand(ax, ay, bx, by, start, end):
        dx, dy = bx-ax, by-ay
        t = np.clip(((x-ax)*dx + (y-ay)*dy) / max(1, dx*dx + dy*dy), 0, 1)
        distance = start + (end-start)*t - np.hypot(x-ax-t*dx, y-ay-t*dy)
        # Round off the joints where the jets meet.
        blend = np.maximum(0, 5 - abs(field-distance))
        field[:] = np.maximum(field, distance) + blend*blend / 20

    if drop:
        strand(24, 24, 24, 24, 22, 22)
    else:
        for i in range(13):
            y0 = 43*i + rng.uniform(-16, 16)
            length = rng.uniform(65, 195) if i % 2 else rng.uniform(22, 92)
            tip = y0 + (.5*h - y0) * length / 360 + rng.uniform(-43, 43)
            r = rng.uniform(5, 14)
            strand(-10, y0, length, tip, rng.uniform(20, 55), r*.26)
            strand(length, tip, length+3, tip+1, r, r)
            strand(.52*length, .48*y0+.52*tip, .61*length, .39*y0+.61*tip, 11, r+3)
            if i % 3 == 1:
                strand(length, tip, length, tip+48, r*.62, 2)
                strand(length, tip+46, length, tip+51, 4, 6)
        for _ in range(65):
            u, v = rng.uniform(23, 239), rng.uniform(0, h)
            radius = rng.uniform(1.5, 9) * (1 - .55*u/w)
            strand(u, v, u+radius, v+radius*(.5-v/h), radius, radius*.8)

    # A dark keyline, fluorescent rim and hard white reflections like wet plastic.
    depth = np.maximum(field, 0)
    dy, dx = np.gradient(depth)
    shine = np.clip(.48 + .32*dy + .19*dx + .13*np.sin(depth*.29), 0, 1)
    rim = np.exp(-((depth-3)/1.8)**2)
    glint = np.clip((shine-.91)*22, 0, 1)
    color = np.stack((10+160*shine**2+47*rim+96*glint,
                      55+190*shine+42*rim+55*glint,
                      5+18*shine+8*rim+158*glint), axis=-1)
    color *= np.clip(.24 + depth*.58, .24, 1)[:, :, None]
    alpha = np.clip(field+1.6, 0, 1)*255
    data = np.dstack((color, alpha))
    Image.fromarray(np.clip(data, 0, 255).astype('uint8')).save(BASE / f"pics/pp_morph_{side}.png")


def chip(frame):
    """Small angular stone silhouettes with a lit rim and dark fracture faces."""
    rng = random.Random(438 + frame)
    image = Image.new("RGBA", (64, 64))
    draw = ImageDraw.Draw(image)
    center = (rng.randint(21, 38), rng.randint(21, 38))
    width = (14, 24, 19, 28)[frame]
    points = [(32 + width * math.cos(a) * rng.uniform(.7, 1),
               32 + 30 * math.sin(a) * rng.uniform(.77, 1))
              for a in (0, 1.1, 2, 3, 3.7, 5.3)]
    for a, b, gray in zip(points, points[1:] + points[:1], (45, 27, 55, 96, 136, 75)):
        draw.polygon((center, a, b), (gray, gray, gray, 255))
    return image.resize((16, 16), Image.Resampling.LANCZOS)


def sprites():
    folder = BASE / "sprites/zombie"
    folder.mkdir(parents=True, exist_ok=True)
    for kind, sizes in [("fumes", [80] * 6), ("dust", [128] * 8), ("chip", [16] * 4),
                        ("vomit", [15, 21, 27, 34, 42]), ("pool", [55, 78, 106]),
                        ("splash", [225] * 8), ("bloat", [336] * 8)]:
        header = bytearray(struct.pack("<3i", 844317769, 2, len(sizes)))
        for frame, size in enumerate(sizes):
            path = folder / f"{kind}{frame}.png"
            if kind == "chip":
                image = chip(frame)
            else:
                data = np.clip(raster(kind, frame), 0, 255).astype('uint8')
                image = Image.fromarray(data)
                if kind in ("dust", "fumes"):
                    image = image.resize((size, size), Image.Resampling.LANCZOS)
            image.save(path)
            header.extend(struct.pack("<4i64s", size, size, size//2, size//2,
                                      path.relative_to(BASE).as_posix().encode()))
        (BASE / f"sprites/z_{kind}.sp2").write_bytes(header)


if __name__ == "__main__":
    icons()
    boulder_icon()
    sprites()
    for side in ("left", "right", "drop"):
        morph_slime(side)
