"""Paint the D-2's paired bands, checkering and molded winged-star badge."""

import math
import numpy as np
from PIL import ImageDraw
from m16_finish import TILES, ink
from shotgun_finish import atlas as shared_atlas

RECT = dict(
    TILES,
    Stock=(0, 0, 128, 52),
    Receiver=(0, 52, 128, 76),
    Fore=(128, 0, 128, 42),
    Badge=(128, 42, 56, 86),
    Barrel=(0, 192, 178, 34),
    Rib=(0, 226, 178, 15),
    Latch=(0, 241, 88, 15),
    Top=(88, 241, 90, 15),
)


def atlas():
    image = shared_atlas()
    for name, base in (
        ("Receiver", 54),
        ("Barrel", 48),
        ("Rib", 33),
        ("Top", 62),
        ("Latch", 42),
        ("Stock", 45),
        ("Fore", 49),
        ("Badge", 52),
        ("Bore", 43),
        ("Grip", 36),
    ):
        x, y, w, h = RECT[name]
        tile = image.crop((x, y, x + w, y + h))
        d = ImageDraw.Draw(tile)
        for j in range(h):
            d.line((0, j, w, j), ink(round(base * (1.14 - 0.31 * j / h))))

        def stud(cx, cy, r):
            for radius, k, c in [(r, 1, 77), (r, 0, 17), (r - 2, 0, 47)]:
                d.ellipse((cx - radius, cy + k - radius, cx + radius, cy + k + radius), ink(c))
            d.line((cx - r // 2, cy + r // 2, cx + r // 2, cy - r // 2), ink(20), 2)

        def star(cx, cy, rx, ry):
            for delta, c in [(2, 17), (0, 95)]:
                path = []
                for i in range(10):
                    r = 0.45 if i % 2 else 1
                    a = i * math.pi / 5
                    path.append(
                        (round(cx + rx * r * math.sin(a)), round(cy + delta - ry * r * math.cos(a)))
                    )
                d.polygon(path, ink(c))

        def diamonds(path):
            d.polygon(path, ink(25), ink(78), 2)
            for j in range(4, h - 5, 5):
                for i in range(4 + (j % 2) * 4, w - 5, 8):
                    if tile.getpixel((i, j)) != ink(25):
                        continue
                    d.polygon([(i - 3, j), (i, j - 2), (i + 3, j), (i, j + 2)], ink(46))
                    d.line((i - 2, j, i, j - 1, i + 2, j), ink(61))

        if name == "Stock":
            diamonds([(11, 11), (55, 12), (75, 21), (14, 41)])
            for i in (6, 87, 92):
                d.line((i, 0, i, 51), ink(23), 2)
                d.line((i + 2, 0, i + 2, 51), ink(63))
            stud(27, 23, 7)
            d.line((12, 6, 62, 6, 83, 14), ink(68), 2)
        elif name == "Fore":
            diamonds([(13, 21), (26, 6), (102, 6), (114, 21), (102, 36), (26, 36)])
            for i in (6, 119):
                d.rectangle((i - 3, 0, i + 3, h), ink(23))
                d.line((i + 4, 0, i + 4, h), ink(74), 2)
            stud(62, 20, 6)
        elif name == "Grip":
            diamonds([(17, 9), (33, 12), (24, 70), (6, 68)])
            d.line((0, 74, 36, 74), ink(67), 2)
            d.line((0, 77, 36, 77), ink(18), 3)
        elif name == "Receiver":
            # A dark scalloped recess surrounds the raised medallion.
            for k, c in [(2, 76), (0, 24)]:
                d.polygon(
                    [
                        (8, 28 + k),
                        (49, 32 + k),
                        (108, 34 + k),
                        (119, 42 + k),
                        (107, 53 + k),
                        (57, 62 + k),
                        (15, 56 + k),
                    ],
                    ink(c),
                )
            for i in range(3):
                j = 36 + 6 * i
                for side in (-1, 1):
                    d.line((55 + side * 16, j + 4, 55 + side * (37 - 4 * i), j), ink(76), 3)
            d.ellipse((38, 26, 72, 61), ink(25), ink(77), 2)
            d.ellipse((42, 30, 68, 57), ink(40))
            star(55, 44, 13, 12)
            stud(19, 42, 6)
            stud(104, 43, 7)
            d.line((12, 12, 31, 15, 38, 20), ink(71), 2)
        elif name == "Badge":
            # Only the middle of this projection is visible on the narrow rear.
            d.rounded_rectangle((14, 8, 42, 43), 6, ink(21), ink(77), 2)
            d.ellipse((18, 10, 38, 31), ink(39))
            star(28, 20, 8, 10)
            for k in (32, 36):
                for side in (-1, 1):
                    d.line((28 + side * 6, k + 1, 28 + side * 11, k - 1), ink(71), 2)
        elif name == "Barrel":
            # Paired collar rings, long specular streaks and a subdued muzzle band.
            d.rectangle((0, 0, 41, 33), ink(36))
            d.line((0, 4, w, 4), ink(69), 2)
            d.line((0, 22, w, 22), ink(32), 2)
            for i in (5, 32, 39, 162, 169):
                d.rectangle((i - 2, 0, i + 2, h), ink(20))
                d.line((i + 2, 0, i + 2, h), ink(76), 2)
            for i in range(10, 30, 5):
                d.line((i, 2, i, 31), ink(53), 2)
            d.line((47, 10, 157, 10), ink(57), 2)
        elif name == "Rib":
            for i in range(4, 171, 7):
                d.line((i, 2, i + 2, 7, i, 12), ink(56), 2)
            for j in (2, 12):
                d.line((0, j, w, j), ink(20))
        elif name == "Top":
            for j in (4, 10):
                d.line((0, j, w, j), ink(27), 2)
        elif name == "Latch":
            for i in range(10, 52, 7):
                d.line((i, 0, i, h), ink(19), 3)
                d.line((i + 2, 0, i + 2, h), ink(76), 2)
        elif name == "Bore":
            for pad, c in [(3, 78), (5, 24), (7, 47), (9, 9)]:
                d.ellipse((pad, pad, w - 1 - pad, h - 1 - pad), ink(c))
        image.paste(tile, (x, y))
    return image


def project(name, tri, n, lo, span):
    u, v, z = ((tri - lo) / span).T
    nx, ny, nz = n
    key = name
    a, b = u, 1 - z
    if name in ("LeftTube", "RightTube") and nx > 0.99:
        key, a = "Bore", v
    elif name in ("LeftTube", "RightTube") and abs(nx) < 0.05:
        key = "Barrel"
    elif name == "Receiver" and nx < -0.99:
        key, a = "Badge", 1 - v
    elif name == "Receiver" and abs(ny) > 0.82:
        pass
    elif name == "Receiver" and nz > 0.9:
        key, b = "Top", v
    elif name in ("Rib", "Latch") and nz > 0.9:
        b = v
    elif name in ("Fore", "Stock", "Grip") and abs(ny) > 0.48:
        pass
    elif name in ("Notch", "Bead") and nx < -0.99:
        key, a = ("Notch" if name == "Notch" else "Post"), 1 - v
    else:
        key = "rim" if nz > 0.32 else "olive" if nz < -0.32 else "shell"
        if name in ("Rear", "Notch", "Trigger", "Pad", "Grip", "Bead", "Rib", "Latch"):
            key = "olive" if nz > 0.4 else "shade"
        a = b = np.full(3, 0.5)
    x, y, w, h = RECT[key]
    return np.column_stack((x + 2 + a * (w - 4), y + 2 + b * (h - 4))) / 256
