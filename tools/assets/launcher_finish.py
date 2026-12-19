"""Paint and unwrap the longitudinal rocket casing and eight indexing drum panels."""

import io
import math

import numpy as np
from PIL import ImageDraw

from m16_finish import TILES, ink, paint

# Reserve y=128..191 for the palms, fingers and sleeves of the M16.
RECT = dict(
    TILES,
    Tube=(0, 0, 256, 76),
    Saddle=(0, 76, 128, 52),
    Fore=(128, 76, 128, 52),
    Receiver=(0, 0, 128, 54),
    Spine=(0, 54, 128, 22),
    Drum=(128, 0, 62, 44),
    Hub=(190, 0, 66, 66),
    Barrel=(0, 76, 128, 52),
    Stock=(128, 76, 128, 52),
    Grip=(0, 192, 38, 64),
    Notch=(38, 192, 44, 38),
    Post=(38, 230, 44, 26),
    Vent=(82, 192, 96, 32),
    Trim=(82, 224, 96, 32),
)


def texture_bytes(weapon):
    image = paint()

    def tile(name, value):
        x, y, w, h = RECT[name]
        d = ImageDraw.Draw(image)
        for k in range(h):
            d.line((x, y + k, x + w - 1, y + k), ink(round(value * (1.16 - 0.32 * k / h))))

    def star(cx, cy, r, v):
        points = []
        for i in range(10):
            s = r if i % 2 == 0 else 0.445 * r
            a = math.pi * i / 5
            points.append((round(cx + s * math.sin(a)), round(cy - s * math.cos(a))))
        draw.polygon(points, ink(v))

    def bolt(x, y, r):
        for dy, radius, val in [(1, r, 80), (0, r, 17), (0, r - 2, 49)]:
            draw.ellipse((x - radius, y + dy - radius, x + radius, y + dy + radius), ink(val))
        draw.line((x - 1, y + 1, x + 1, y - 1), ink(15))

    draw = ImageDraw.Draw(image)
    tile("Grip", 36)
    for y in range(203, 246, 6):
        draw.line((4, y, 33, y), ink(18), 3)
        draw.line((4, y + 2, 33, y + 2), ink(68))
    bolt(18, 248, 4)
    tile("Notch", 25)
    for x in (47, 72):
        draw.ellipse((x - 4, 197, x + 4, 206), ink(13))
        draw.ellipse((x - 2, 199, x + 2, 204), ink(132))
    draw.line((57, 217, 62, 217), ink(97), 2)
    tile("Post", 20)
    draw.rectangle((38, 230, 81, 240), ink(174))
    tile("Trim", 43)
    tile("Vent", 34)
    for x in range(90, 174, 13):
        draw.polygon([(x, 201), (x + 6, 201), (x + 1, 217), (x - 5, 217)], ink(14))
        draw.line((x + 7, 201, x + 2, 218), ink(73), 2)
        draw.line((x, 230, x + 4, 246), ink(19), 3)
        draw.line((x + 3, 230, x + 7, 246), ink(64))

    if weapon == "rlauncher":
        tile("Tube", 49)
        tile("Saddle", 43)
        for x in (2, 12, 28, 78, 88, 138, 217, 226, 242, 248):
            draw.rectangle((x, 0, x + 4, 75), ink(23))
            draw.line((x + 5, 0, x + 5, 75), ink(76), 2)
        # A raised ranging scale along the crown, visible in the hip pose.
        draw.rectangle((92, 0, 212, 7), ink(30))
        draw.line((92, 8, 212, 8), ink(79), 2)
        for x in range(99, 210, 8):
            draw.line((x, 1, x, 6 if x % 16 == 3 else 3), ink(94), 2)
        for x in (32, 145):
            w = 39 if x == 32 else 62
            draw.rounded_rectangle((x, 27, x + w, 50), 5, ink(75))
            draw.rounded_rectangle((x, 25, x + w, 48), 5, ink(25))
            for i in range(x + 4, x + w - 6, 10):
                draw.polygon([(i, 29), (i + 6, 29), (i + 10, 44), (i + 4, 44)], ink(61))
        # Star trailing three speed lines against a recessed shield.
        draw.rounded_rectangle((94, 20, 135, 55), 8, ink(24), ink(76), 2)
        for y in (30, 37, 44):
            draw.line((99, y, 115, y), ink(79), 3)
        star(119, 37, 15, 99)
        for x in (22, 122, 158, 211):
            bolt(x, 15, 4)
        draw.rounded_rectangle((18, 84, 106, 111), 6, ink(22), ink(74), 2)
        for x in range(29, 96, 12):
            draw.line((x, 91, x - 4, 104), ink(60), 5)
    else:
        tile("Receiver", 54)
        tile("Spine", 36)
        tile("Drum", 44)
        tile("Hub", 34)
        tile("Barrel", 48)
        tile("Stock", 42)
        draw.line((4, 8, 121, 8), ink(76), 2)
        draw.line((4, 11, 121, 11), ink(22), 3)
        draw.rounded_rectangle((12, 15, 47, 46), 4, ink(21), ink(76), 2)
        star(30, 30, 14, 87)
        for x in (55, 71, 87, 103):
            draw.line((x, 23, x + 7, 35), ink(19), 6)
            draw.line((x - 3, 27, x + 3, 38), ink(82), 2)
        for x in range(8, 123, 9):
            draw.line((x, 58, x, 70), ink(18), 4)
            draw.line((x + 3, 58, x + 3, 70), ink(65), 2)
        # These facets repeat exactly at the end of a chamber step.
        draw.rounded_rectangle((132, 4, 186, 40), 6, ink(25), ink(79), 2)
        draw.rounded_rectangle((134, 5, 184, 38), 5, ink(50), ink(14), 3)
        draw.rounded_rectangle((140, 14, 176, 31), 5, ink(72))
        draw.rounded_rectangle((140, 12, 176, 28), 5, ink(23))
        for x in (147, 154, 161, 168):
            draw.line((x, 16, x - 2, 24), ink(62), 3)
        # Riveted rosette and alternating arcs on both drum covers.
        for r, v in [(29, 78), (28, 20), (25, 57), (16, 24), (12, 72), (10, 37)]:
            draw.ellipse((223 - r, 33 - r, 223 + r, 33 + r), ink(v))
        for i in range(8):
            a = i * math.pi / 4
            bolt(round(223 + 20 * math.sin(a)), round(33 + 20 * math.cos(a)), 4)
        star(223, 33, 9, 86)
        for x in (6, 18, 87, 96, 114, 119):
            draw.line((x, 77, x, 126), ink(26), 4)
            draw.line((x + 3, 77, x + 3, 126), ink(77))
        for x in range(28, 81, 10):
            draw.rounded_rectangle((x, 92, x + 5, 111), 2, ink(19))
            draw.line((x + 1, 112, x + 4, 112), ink(79), 2)
        for x in (144, 152, 160):
            draw.line((x + 6, 77, x, 126), ink(70), 4)
        draw.rounded_rectangle((171, 91, 237, 112), 4, ink(24), ink(76), 2)
        bolt(181, 101, 4)
        bolt(225, 101, 4)
    stream = io.BytesIO()
    image.save(stream, format="PNG", compress_level=9)
    return stream.getvalue()


def project(name, p, n, low, span):
    u, v, h = ((p - low) / span).T
    s, t = u, 1 - h
    nx, ny, nz = n
    tile = "rim" if nz > 0.5 else "olive"
    if name in ("Tube", "Barrel"):
        radius = np.hypot(p[:, 1], p[:, 2] - 3.6)
        if abs(nx) > 0.998:
            tile = "shade" if name == "Barrel" and p[:, 0].mean() < 87 else "glint"
        elif radius.max() < 3.4:
            return np.full((3, 2), (197, 211)) / 256
        else:
            tile = name
            # Give the flat crown its own UV width. Angle alone gives the
            # two symmetric corners of an octagon the same elevation.
            if abs(ny) < 0.01 and nz > 0:
                t = np.where(p[:, 1] > 0, 0.125, 0.)
            else:
                t = np.arccos(np.clip((p[:, 2] - 3.6) / radius, -1, 1)) / math.pi
    elif name == "Drum":
        if abs(nx) > 0.999:
            tile = "Hub"
            s = v
        elif abs(nx) < 0.05:
            tile = "Drum"
            t = ((p - p.mean(0)) @ np.array([0.0, -nz, ny]) > 0).astype(float)
        else:
            tile = "shade"
    elif name in ("Post", "Notch"):
        if nx < -0.999:
            tile = name
            s = 1 - v
        else:
            tile = "shade"
    elif name == "Receiver" and nz > 0.98:
        tile = "Spine"
        t = v
    elif name in ("Grip", "Handle", "Fore", "Stock", "Receiver", "Saddle") and abs(ny) > 0.999:
        tile = {"Handle": "Grip", "Fore": "Vent"}.get(name, name)
    elif name == "Strut" and abs(ny) > 0.999:
        tile = "Trim"
    elif name in ("Pad", "Rear", "Grip", "Trigger", "Handle"):
        tile = "shade"
    if tile in ("rim", "olive", "shade", "glint"):
        s = t = np.full(3, 0.5)
    x, y, w, h = RECT[tile]
    return np.column_stack((x + 2.5 + (w - 5) * s, y + 2.5 + (h - 5) * t)) / 256
