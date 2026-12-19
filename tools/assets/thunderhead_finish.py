"""Thunderhead molded details. Preserve the shared M16 hand and sleeve row."""

import math
import numpy as np
from PIL import ImageDraw
from m16_finish import TILES, ink, paint

RECT = dict(
    TILES,
    Receiver=(0, 0, 160, 52),
    Fore=(0, 52, 112, 42),
    Stock=(0, 94, 112, 34),
    Badge=(112, 52, 48, 76),
    Action=(216, 192, 40, 20),
    Comb=(216, 212, 40, 18),
    Cover=(160, 0, 96, 96),
    Notch=(160, 96, 44, 32),
    Post=(204, 96, 20, 32),
    Bolt=(224, 96, 32, 32),
    Barrel=(0, 192, 90, 32),
    Rail=(0, 224, 90, 16),
    Tab=(0, 240, 90, 16),
    Belt=(90, 192, 54, 64),
    Grip=(144, 192, 34, 64),
    Bore=(178, 192, 38, 38),
)


def atlas():
    image = paint()
    for name, base in [
        ("Receiver", 55),
        ("Cover", 41),
        ("Belt", 38),
        ("Badge", 42),
        ("Action", 53),
        ("Comb", 48),
        ("Fore", 50),
        ("Grip", 34),
        ("Barrel", 48),
        ("Stock", 53),
        ("Notch", 27),
        ("Post", 24),
        ("Rail", 44),
        ("Bore", 45),
        ("Bolt", 61),
        ("Tab", 50),
    ]:
        x, y, w, h = RECT[name]
        tile = image.crop((x, y, x + w, y + h))
        d = ImageDraw.Draw(tile)
        for j in range(h):
            d.line((0, j, w, j), ink(round(base * (1.19 - 0.38 * j / h))))

        def disk(x, y, r, c):
            d.ellipse((x - r, y - r, x + r, y + r), ink(c))

        def stud(x, y, r):
            for dy, rad, c in [(1, r, 79), (0, r, 16), (0, r - 2, 49)]:
                disk(x, y + dy, rad, c)
            d.line((x - r // 2, y + r // 2, x + r // 2, y - r // 2), ink(18), 2)

        def spark(x, y, rx, ry):
            for k, c in [(2, 15), (0, 102)]:
                d.polygon(
                    [
                        (x + round(a * rx), y + k + round(b * ry))
                        for a, b in [
                            (0, -1),
                            (0.97, -1),
                            (0.13, -0.12),
                            (0.9, -0.12),
                            (-0.55, 1),
                            (-0.13, 0.15),
                            (-0.94, 0.15),
                        ]
                    ],
                    ink(c),
                )

        def star(x, y, r):
            path = []
            for i in range(10):
                a = i * math.pi / 5
                size = r if i % 2 == 0 else r * 0.45
                path.append((x + round(size * math.sin(a)), y - round(size * math.cos(a))))
            d.polygon(path, ink(100))

        if name == "Cover":
            for r, c in [
                (46, 20),
                (44, 79),
                (42, 40),
                (39, 20),
                (29, 75),
                (27, 26),
                (24, 53),
                (21, 30),
            ]:
                disk(47, 47, r, c)
            for i in range(12):
                a = i * math.pi / 6

                def polar(radius, delta=0):
                    return (
                        47 + round(radius * math.cos(a + delta)),
                        47 + round(radius * math.sin(a + delta)),
                    )

                d.polygon(
                    [polar(31, -0.16), polar(38, -0.19), polar(38, 0.18), polar(31, 0.14)], ink(58)
                )
                d.line((polar(31, -0.16), polar(38, -0.19)), ink(79), 2)
                if i % 3 == 0:
                    stud(*polar(35), 5)
            spark(47, 47, 16, 17)
        elif name == "Belt":
            for j in range(0, 64, 16):
                d.rounded_rectangle((7, j + 2, 46, j + 13), 3, ink(19))
                d.rounded_rectangle((8, j + 4, 45, j + 12), 2, ink(54))
                d.line((10, j + 5, 43, j + 5), ink(76), 2)
            for i in (4, 48):
                d.line((i, 0, i, 63), ink(20), 3)
                d.line((i + 2, 0, i + 2, 63), ink(79))
        elif name == "Receiver":
            d.line((4, 9, 155, 9), ink(25), 3)
            d.line((8, 11, 153, 11), ink(79))
            d.rounded_rectangle((28, 16, 135, 37), 4, ink(28), ink(74), 2)
            for i in range(3):
                for side in (-1, 1):
                    d.line(
                        (78 + side * 16, 22 + i * 5, 78 + side * (38 - 4 * i), 19 + i * 5),
                        ink(77),
                        3,
                    )
            disk(78, 26, 17, 80)
            disk(78, 26, 15, 23)
            disk(78, 26, 12, 39)
            star(78, 26, 11)
            for i in (19, 142):
                stud(i, 26, 6)
            for i in (35, 121):
                spark(i, 26, 5, 7)
            d.line((26, 42, 56, 42, 61, 46, 99, 46, 104, 42, 135, 42), ink(21), 2)
        elif name == "Badge":
            # Fit the lightning stamp between the top edge and the raised comb.
            d.rounded_rectangle((6, 3, 41, 24), 4, ink(20), ink(77), 2)
            d.rectangle((10, 6, 37, 21), ink(35))
            spark(24, 11, 5, 5)
            for j in (8, 11, 14):
                for i in (12, 30):
                    d.line((i, j, i + 5, j), ink(65), 2)
        elif name == "Action":
            d.line((5, 5, 42, 5), ink(29), 2)
            d.line((5, 18, 42, 18), ink(67), 2)
            for i in (11, 14, 17):
                d.line((i, 14, i + 1, 8), ink(26), 2)
            d.rounded_rectangle((22, 6, 39, 13), 2, ink(31))
            d.line((19, 15, 38, 15), ink(22), 2)
        elif name == "Comb":
            for i in (3, 13):
                d.line((2, i, 46, i), ink(29), 2)
                d.line((2, i + 1, 46, i + 1), ink(63))
            for i in (26, 30, 34):
                d.line((i, 6, i, 11), ink(36), 2)
                d.line((i + 1, 6, i + 1, 11), ink(61))
        elif name == "Stock":
            d.rounded_rectangle((12, 9, 91, 24), 4, ink(25), ink(77), 2)
            for i in range(20, 81, 10):
                d.line((i, 20, i + 5, 13), ink(61), 4)
            stud(96, 17, 6)
        elif name == "Grip":
            for i in range(-60, 40, 9):
                d.line((i, 0, i + 63, 63), ink(59), 2)
                d.line((i, 63, i + 63, 0), ink(19), 2)
            d.line((0, 56, 33, 56), ink(19), 4)
        elif name == "Fore":
            for i in range(13, 91, 13):
                d.rounded_rectangle((i, 7, i + 8, 15), 3, ink(16))
                d.line((i + 1, 16, i + 7, 16), ink(73), 2)
                d.line((i + 5, 22, i, 39), ink(22), 6)
                d.line((i + 8, 22, i + 3, 39), ink(75), 2)
            for i in (7, 96, 102):
                d.line((i, 0, i, 42), ink(24), 3)
                d.line((i + 2, 0, i + 2, 42), ink(73))
        elif name == "Barrel":
            for i in (9, 29, 41, 46, 77, 82):
                d.line((i, 0, i, 31), ink(18), 3)
                d.line((i + 2, 0, i + 2, 31), ink(78))
            for i in (51, 60, 69):
                d.rounded_rectangle((i, 6, i + 5, 24), 2, ink(14))
                d.line((i + 5, 8, i + 5, 23), ink(72))
        elif name in ("Rail", "Tab", "Bolt"):
            for i in range(5, w - 2, 7):
                d.line((i, 1, i, h - 2), ink(23), 3)
                d.line((i + 2, 1, i + 2, h - 2), ink(78), 2)
            if name == "Rail":
                d.line((3, 8, 87, 8), ink(50), 3)
        elif name == "Notch":
            for i in (9, 34):
                disk(i, 7, 4, 13)
                disk(i, 7, 2, 117)
            d.line((5, 20, 38, 20), ink(73), 2)
            for i in range(10, 36, 5):
                d.line((i, 24, i - 2, 28), ink(52), 2)
        elif name == "Post":
            d.rectangle((0, 0, 20, 12), ink(156))
        elif name == "Bore":
            for r, c in [(17, 78), (15, 19), (13, 54), (11, 9)]:
                disk(18, 18, r, c)
        image.paste(tile, (x, y))
    return image


def project(name, tri, n, lo, span):
    u, v, z = ((tri - lo) / span).T
    nx, ny, nz = n
    key = name
    a, b = u, 1 - z
    if name == "Drum" and abs(nx) > 0.999:
        key, a = "Cover", v if nx > 0 else 1 - v
        # Fit the circular artwork to the smaller faces inside the raised rims.
        a, b = (a - 0.5) * 1.11 + 0.5, (b - 0.5) * 1.11 + 0.5
    elif name == "Drum" and abs(nx) < 0.01:
        key = "Belt"
        a = (tri[:, 0] - 45.31) / (53.6 - 45.31)
        angle = np.arctan2(tri[:, 1], tri[:, 2] + 13.05) / math.tau
        if np.ptp(angle) > 0.5:
            angle[angle < 0] += 1
        b = angle * 3 + 0.125
        b -= np.floor(b.mean())
        b = np.clip(b, 0, 1)
    elif name == "Barrel" and nx > 0.99:
        key, a, b = "Bore", 0.5 + (v - 0.5) * 1.21, 0.5 + (b - 0.5) * 1.21
    elif name == "Barrel" and abs(nx) < 0.1:
        pass
    elif name == "Receiver" and nx < -0.999:
        key, a, b = "Badge", 1 - v, (4.33 - tri[:, 2]) / 7.9
    elif name == "Receiver" and abs(ny) > 0.9:
        if ny > 0:
            a = 1 - u
        else:
            key = "Action"
    elif name == "Stock" and nz > 0.95:
        key, b = "Comb", v
    elif name in ("Stock", "Grip", "Bolt") and abs(ny) > 0.98:
        pass
    elif name == "Fore" and abs(ny) > 0.77:
        pass
    elif name in ("Rail", "Tab", "Fore") and nz > 0.92:
        b = v
    elif name in ("Notch", "Bead") and nx < -0.99:
        key, a = ("Notch" if name == "Notch" else "Post"), 1 - v
    else:
        key = "rim" if nz > 0.3 else "olive" if nz < -0.3 else "shell"
        if name in (
            "Pad",
            "Rear",
            "Notch",
            "Ramp",
            "Bead",
            "Neck",
            "Port",
            "Trigger",
            "Grip",
            "Brace",
            "Drum",
            "Rail",
            "Barrel",
        ):
            key = "olive" if nz > 0.4 and name != "Port" else "shade"
        a = b = np.full(3, 0.5)
    x, y, w, h = RECT[key]
    return np.column_stack((x + 2 + a * (w - 4), y + 2 + b * (h - 4))) / 256
