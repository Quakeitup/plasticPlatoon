"""Kestrel-9 painted molding, shared hand row and UV projections."""

import math
import numpy as np
from PIL import ImageDraw
from m16_finish import TILES, ink, paint

RECT = dict(
    TILES,
    Receiver=(0, 0, 178, 46),
    Action=(0, 46, 178, 46),
    Spine=(0, 92, 178, 36),
    Magazine=(178, 0, 42, 128),
    Grip=(220, 0, 36, 76),
    Notch=(220, 76, 36, 32),
    Post=(220, 108, 36, 20),
    Fore=(0, 192, 62, 64),
    Stock=(62, 192, 116, 28),
    Barrel=(62, 220, 66, 36),
    Badge=(128, 220, 50, 36),
)


def atlas():
    image = paint()
    for name, base in (
        ("Receiver", 53),
        ("Action", 52),
        ("Spine", 57),
        ("Magazine", 40),
        ("Grip", 38),
        ("Notch", 27),
        ("Post", 26),
        ("Fore", 50),
        ("Stock", 44),
        ("Barrel", 39),
        ("Badge", 44),
        ("Bore", 45),
        ("Catch", 48),
    ):
        x, y, w, h = RECT[name]
        tile = image.crop((x, y, x + w, y + h))
        d = ImageDraw.Draw(tile)
        for j in range(h):
            d.line((0, j, w, j), ink(round(base * (1.2 - 0.41 * j / h))))

        def disk(i, j, r, v):
            d.ellipse((i - r, j - r, i + r, j + r), ink(v))

        def stud(i, j, r):
            disk(i, j + 1, r, 73)
            disk(i, j, r, 17)
            disk(i, j, r - 2, 48)
            d.line((i - r // 2, j + r // 2, i + r // 2, j - r // 2), ink(18), 2)

        def star(i, j, rx, ry):
            for dy, v in [(2, 15), (0, 102)]:
                pts = []
                for m in range(10):
                    a = m * math.pi / 5
                    r = 0.44 if m % 2 else 1
                    pts.append(
                        (i + round(rx * r * math.sin(a)), j + dy - round(ry * r * math.cos(a)))
                    )
                d.polygon(pts, ink(v))

        if name in ("Receiver", "Action"):
            for i in (5, 40):
                d.line((2, i, 175, i), ink(27), 3)
                d.line((2, i + 2, 175, i + 2), ink(72))
            stud(12, 22, 6)
            stud(165, 22, 6)
            if name == "Receiver":
                # A winged star over a recessed plaque and a small K-9 stamp.
                d.polygon(
                    [(24, 11), (100, 11), (114, 23), (100, 35), (24, 35), (31, 23)],
                    ink(23),
                    ink(74),
                    2,
                )
                for j in range(3):
                    for side in (-1, 1):
                        i = 69 + side * 14
                        d.polygon(
                            [
                                (i, 17 + 5 * j),
                                (i + side * (19 - 4 * j), 13 + 6 * j),
                                (i + side * (15 - 4 * j), 18 + 6 * j),
                                (i, 20 + 5 * j),
                            ],
                            ink(78),
                        )
                disk(69, 23, 16, 81)
                disk(69, 23, 14, 30)
                star(69, 23, 12, 12)
                d.rounded_rectangle((115, 13, 154, 33), 4, ink(30), ink(73))
                for i, row in enumerate(
                    [
                        "100010000011111",
                        "100100000010001",
                        "101000000010001",
                        "110000111011111",
                        "101000000000001",
                        "100100000000001",
                        "100010000011111",
                    ]
                ):
                    for j, b in enumerate(row):
                        if b == "1":
                            d.rectangle((120 + j * 2, 16 + i * 2, 121 + j * 2, 17 + i * 2), ink(91))
            else:
                d.rounded_rectangle((86, 8, 159, 23), 4, ink(19), ink(75), 2)
                d.rounded_rectangle((91, 11, 155, 20), 2, ink(12))
                d.line((92, 28, 150, 28), ink(25), 3)
                d.line((92, 30, 150, 30), ink(68), 2)
                for i in range(31, 70, 10):
                    d.polygon([(i, 30), (i + 6, 13), (i + 11, 13), (i + 5, 30)], ink(26))
                    d.line((i + 6, 30, i + 12, 13), ink(76))
                stud(76, 25, 6)
        elif name == "Spine":
            for j in [5, 29]:
                d.line((0, j, 177, j), ink(20), 3)
                d.line((0, j + 2, 177, j + 2), ink(74))
            d.rounded_rectangle((51, 10, 165, 25), 5, ink(29), ink(81))
            for i in range(56, 157, 12):
                d.polygon([(i, 22), (i + 5, 13), (i + 11, 13), (i + 6, 22)], ink(61))
            stud(15, 17, 6)
        elif name == "Magazine":
            for i in [6, 15, 30]:
                d.rounded_rectangle((i, 7, i + 5, 119), 2, ink(19))
                d.line((i + 5, 10, i + 5, 116), ink(76), 2)
            for j in range(29, 115, 16):
                disk(25, j, 3, 71)
                disk(25, j - 1, 3, 17)
            for j in (15, 107):
                d.rectangle((0, j, w, j + 6), ink(28))
                d.line((1, j + 2, w, j + 2), ink(62), 2)
        elif name == "Grip":
            for j in range(10, 70, 7):
                d.line((0, j, 35, j - 5), ink(18), 4)
                d.line((0, j + 2, 35, j - 3), ink(63), 2)
            stud(11, 62, 5)
        elif name == "Fore":
            for i in range(8, 52, 9):
                d.rounded_rectangle((i, 6, i + 5, 20), 2, ink(16))
                d.line((i + 1, 21, i + 5, 21), ink(83), 2)
                d.line((i + 4, 28, i - 1, 62), ink(23), 5)
                d.line((i + 7, 28, i + 2, 62), ink(82), 2)
            d.rectangle((51, 0, 56, 63), ink(30))
            d.line((57, 0, 57, 63), ink(78), 2)
        elif name == "Stock":
            for i in range(17, 65, 9):
                d.line((i, 16, i + 7, 6), ink(23), 4)
                d.line((i + 3, 16, i + 10, 6), ink(69), 2)
            for i in (83, 90, 97):
                d.line((i, 1, i, 24), ink(19), 3)
                d.line((i + 2, 1, i + 2, 24), ink(76))
        elif name == "Barrel":
            for i in (8, 15, 39, 56):
                d.line((i, 0, i, 35), ink(19), 4)
                d.line((i + 3, 0, i + 3, 35), ink(76), 2)
            d.rounded_rectangle((43, 10, 52, 25), 2, ink(15))
        elif name == "Notch":
            for i in (6, 29):
                disk(i, 6, 4, 14)
                disk(i, 6, 2, 122)
            d.line((3, 17, 32, 17), ink(61), 2)
            d.polygon([(12, 27), (18, 20), (24, 27)], ink(87))
        elif name == "Post":
            d.rectangle((0, 0, w, 8), ink(169))
        elif name == "Badge":
            d.rounded_rectangle((8, 3, 41, 22), 4, ink(22), ink(79))
            star(25, 9, 8, 5)
            for j in (7, 10):
                for i in (11, 34):
                    d.line((i, j, i + 5, j), ink(72), 2)
        elif name == "Bore":
            for r, c in [(17, 78), (14, 21), (12, 52), (10, 9)]:
                disk(18, 18, r, c)
        elif name == "Catch":
            for i in range(4, 36, 7):
                d.line((i, 0, i, 37), ink(21), 4)
                d.line((i + 2, 0, i + 2, 37), ink(82), 2)
        image.paste(tile, (x, y))
    return image


def project(name, t, n, lo, span):
    u, v, z = ((t - lo) / span).T
    nx, ny, nz = n
    key = name
    a, b = u, 1 - z
    if name == "Receiver" and abs(ny) > 0.96:
        if ny > 0:
            a = 1 - u
        else:
            key = "Action"
    elif name == "Receiver" and nx < -0.99:
        key, a = "Badge", 1 - v
    elif name == "Receiver" and nz > 0.96:
        key, b = "Spine", v
    elif name == "Magazine" and abs(ny) > 0.99:
        # Map the two rails of the curved profile to constant atlas columns.
        a = (t[:, 0] > np.interp(t[:, 2], [-22, -16, -11, -5.5], [51.1, 48.3, 47, 46.6])).astype(
            float
        )
    elif name in ("Grip", "Stock") and abs(ny) > 0.99:
        pass
    elif name == "Fore" and abs(ny) > 0.75:
        pass
    elif name == "Bolt" and abs(ny) > 0.99:
        key = "Catch"
    elif name == "Barrel" and nx > 0.99:
        key, a = "Bore", v
    elif name == "Barrel" and abs(nx) < 0.1:
        pass
    elif name in ("Notch", "Bead") and nx < -0.99:
        key, a = ("Notch" if name == "Notch" else "Post"), 1 - v
    else:
        key = "rim" if nz > 0.35 else "olive" if nz < -0.35 else "shell"
        if name in (
            "Rear",
            "Notch",
            "Hood",
            "Trigger",
            "Pad",
            "Grip",
            "Bead",
            "Brace",
            "Floor",
            "Barrel",
            "Tab",
        ):
            key = "olive" if nz > 0.55 else "shade"
        a = b = np.full(3, 0.5)
    x, y, w, h = RECT[key]
    return np.column_stack((x + 2 + a * (w - 4), y + 2 + b * (h - 4))) / 256
