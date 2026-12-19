"""Molded S-12 markings, fore-end ribs and painted sight dots."""

import math
import numpy as np
from PIL import ImageDraw
from m16_finish import ink, paint, TILES

RECT = dict(
    TILES,
    Receiver=(0, 42, 128, 64),
    Spine=(0, 106, 128, 22),
    Pump=(128, 0, 128, 42),
    Barrel=(0, 192, 128, 32),
    Tube=(0, 224, 128, 32),
    Band=(128, 42, 56, 86),
)


def atlas():
    image = paint()
    for name, base in (
        ("Receiver", 53),
        ("Spine", 54),
        ("Pump", 48),
        ("Barrel", 42),
        ("Tube", 36),
        ("Band", 49),
        ("Badge", 46),
        ("Notch", 29),
        ("Post", 33),
    ):
        x, y, w, h = RECT[name]
        tile = image.crop((x, y, x + w, y + h))
        d = ImageDraw.Draw(tile)
        for j in range(h):
            d.line((0, j, w, j), ink(round(base * (1.15 - 0.34 * j / h))))

        def rivet(cx, cy, r):
            for offset, radius, c in [(1, r + 1, 73), (0, r + 1, 23), (-1, r - 1, 48)]:
                d.ellipse((cx - radius, cy + offset - radius, cx + radius, cy + offset + radius), ink(c))
            d.line((cx - 2, cy + 1, cx + 2, cy - 2), ink(21), 2)

        def star(cx, cy, rx, ry):
            for offset, color in [(2, 17), (0, 89)]:
                points = []
                for i in range(10):
                    a = math.pi * i / 5
                    r = 1 if i % 2 == 0 else 0.46
                    points.append(
                        (round(cx + rx * r * math.sin(a)), round(cy + offset - ry * r * math.cos(a)))
                    )
                d.polygon(points, ink(color))

        if name == "Receiver":
            d.rectangle((0, 6, w, 10), ink(27))
            d.line((0, 11, w, 11), ink(75), 2)
            d.rounded_rectangle((43, 17, 107, 37), 5, ink(74))
            d.rounded_rectangle((43, 15, 107, 35), 5, ink(16))
            d.rounded_rectangle((48, 17, 102, 31), 3, ink(37))
            d.line((52, 19, 96, 19), ink(59), 2)
            for j in range(52, 62, 5):
                d.line((j, 23, j - 2, 30), ink(20), 2)
                d.line((j + 2, 23, j, 30), ink(63))
            d.ellipse((12, 14, 38, 41), ink(22), ink(76))
            star(25, 27, 11, 12)
            for j in [16, 111]:
                rivet(j, 49, 4)
            d.rounded_rectangle((27, 44, 100, 52), 3, ink(29))
            d.line((29, 53, 98, 53), ink(65))
            # Keep the stamp above the full travel of the action bars.
            for i, row in enumerate(
                (
                    "1111100000100011111",
                    "1000000001100000001",
                    "1000000000100000001",
                    "1111101100100011111",
                    "0000100000100010000",
                    "0000100000100010000",
                    "1111100001110011111",
                )
            ):
                for j, bit in enumerate(row):
                    if bit == "1":
                        d.line((62 + j * 2, 22 + i, 63 + j * 2, 22 + i), ink(84))
        elif name == "Badge":
            d.rounded_rectangle((5, 4, 44, 33), 6, ink(22), ink(74), 2)
            d.rounded_rectangle((9, 7, 40, 27), 4, ink(36))
            star(25, 16, 12, 8)
            for k in (26, 29):
                d.line((15, k, 35, k), ink(72), 2)
        elif name == "Spine":
            for j in range(14, 115, 8):
                d.line((j, 2, j, 19), ink(26), 4)
                d.line((j + 3, 2, j + 3, 19), ink(76), 2)
            d.rectangle((22, 8, 104, 13), ink(46))
            d.line((22, 10, 104, 10), ink(68))
        elif name == "Pump":
            for j in range(19, 112, 10):
                d.rounded_rectangle((j - 3, 4, j + 3, 39), 3, ink(19))
                d.line((j + 4, 5, j + 4, 36), ink(83), 2)
                d.line((j - 1, 6, j - 1, 37), ink(32), 2)
            for j in [8, 118]:
                d.rectangle((j - 4, 0, j + 4, 41), ink(28))
                d.line((j + 3, 0, j + 3, 41), ink(65), 2)
        elif name == "Barrel":
            d.rectangle((0, 0, 88, 17), ink(53))
            d.line((0, 17, 89, 17), ink(76), 2)
            for j in range(12, 85, 8):
                d.rounded_rectangle((j, 5, j + 4, 12), 2, ink(17))
                d.line((j, 13, j + 4, 13), ink(72))
            for j in (87, 91, 117):
                d.line((j, 0, j, 32), ink(21), 2)
                d.line((j + 2, 0, j + 2, 32), ink(66))
        elif name == "Tube":
            d.line((0, 9, 128, 9), ink(62), 2)
            for j in (16, 20, 106, 117, 121):
                d.line((j, 0, j, 32), ink(19), 2)
        elif name == "Band":
            for j in (8, 43):
                d.line((j, 0, j, 86), ink(22), 4)
                d.line((j + 4, 0, j + 4, 86), ink(72), 2)
            rivet(26, 42, 9)
        elif name == "Notch":
            for cx in (8, 28):
                d.ellipse((cx - 4, 6, cx + 4, 14), ink(14))
                d.ellipse((cx - 2, 8, cx + 2, 12), ink(108))
            d.line((4, 21, 32, 21), ink(68), 2)
        elif name == "Post":
            d.rounded_rectangle((13, 2, 23, 10), 3, ink(135))
        image.paste(tile, (x, y))
    return image


def project(name, tri, n, lo, span):
    u, v, z = ((tri - lo) / span).T
    nx, ny, nz = n
    a, b = u, 1 - z
    if name == "Receiver" and nx < -0.99:
        key, a = "Badge", 1 - v
    elif name == "Receiver" and nz > 0.93:
        key, b = "Spine", v
    elif name == "Receiver" and abs(ny) > 0.93:
        key = name
        if ny > 0:
            a = 1 - u
    elif name in ("Stock", "Grip", "Pump", "Band") and abs(ny) > 0.45:
        key = name
    elif name in ("Barrel", "Tube") and abs(nx) < 0.3:
        key = name
    elif name == "Barrel" and nx > 0.99:
        key, a = "Bore", v
    elif name in ("Notch", "Bead") and nx < -0.99:
        key, a = ("Notch" if name == "Notch" else "Post"), 1 - v
    else:
        key = "rim" if nz > 0.35 else "olive" if nz < -0.35 else "shell"
        if name in ("Rear", "Notch", "Trigger", "Pad", "Grip", "Bead", "Tube", "RightBar", "LeftBar"):
            key = "olive" if nz > 0.5 else "shade"
        if name == "Pump" and abs(nx) > 0.95:
            key = "shade"
        a = b = np.full(3, 0.5)
    x, y, w, h = RECT[key]
    return np.column_stack((x + 2 + a * (w - 4), y + 2 + b * (h - 4))) / 256
