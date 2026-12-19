"""Diffuse artwork and projections for the Sculta M16. The third row is the shared hands."""

import io
import math

import numpy as np


# Tile rectangles include a gutter. Coordinates for painted details are tile-local.
TILES = {
    "Stock": (0, 0, 128, 42),
    "Handguard": (128, 0, 128, 42),
    "Upper": (0, 42, 128, 34),
    "Lower": (0, 76, 128, 34),
    "Latch": (0, 110, 128, 18),
    "Magazine": (128, 42, 56, 86),
    "Grip": (184, 42, 36, 86),
    "Dial": (220, 42, 36, 36),
    "Notch": (220, 78, 36, 32),
    "Post": (220, 110, 36, 18),
    "Handle": (0, 192, 128, 48),
    "Tip": (0, 240, 128, 16),
    "Badge": (128, 192, 50, 64),
    "Bore": (178, 192, 38, 38),
    "Catch": (216, 192, 40, 38),
}
VALUES = {"shade": 24, "olive": 39, "shell": 51, "rim": 64, "glint": 76}
for i, key in enumerate(VALUES):
    TILES[key] = (180 + i * 15, 231, 15, 24)


def ink(v):
    return round(v * 0.69), v, round(v * 0.32)


def atlas():
    from PIL import Image, ImageDraw
    from build_m16 import texture_bytes

    image = Image.open(io.BytesIO(texture_bytes())).convert("RGB")
    for name, (x, y, w, h) in TILES.items():
        base = VALUES.get(name, 51)
        tile = Image.new("RGB", (w, h))
        d = ImageDraw.Draw(tile)
        for j in range(h):
            d.line((0, j, w, j), ink(round(base * (1.18 - 0.38 * j / h))))

        def star(cx, cy, rx, ry, v):
            points = []
            for i in range(10):
                r = 0.44 if i % 2 else 1
                a = math.pi * i / 5
                points.append((round(cx + rx * r * math.sin(a)), round(cy - ry * r * math.cos(a))))
            d.polygon(points, ink(v))

        def bolt(cx, cy, r):
            for offset, radius, value in [(1, r, 74), (0, r, 19), (-1, r - 1, 43)]:
                k = cy + offset
                d.ellipse((cx - radius, k - radius, cx + radius, k + radius), ink(value))
            d.line((cx - 1, cy - 1, cx + 1, cy - 1), ink(73))

        if name == "Stock":
            for a in (40, 46):
                d.polygon([(a, 0), (a + 3, 0), (a - 3, 41), (a - 6, 41)], ink(71))
            star(21, 19, 12, 10, 29)
            star(21, 18, 12, 10, 90)
            d.line((3, 5, 125, 5), ink(73))
            d.line((6, 0, 6, 41), ink(26), 2)
        elif name == "Handguard":
            d.rectangle((0, 0, 127, 10), ink(35))
            d.line((0, 11, 127, 11), ink(78), 2)
            for i in range(10, 124, 10):
                d.rounded_rectangle((i - 3, 6, i + 2, 13), 2, ink(12))
                d.line((i - 2, 14, i + 1, 14), ink(81))
                d.line((i - 3, 17, i - 3, 33), ink(67), 2)
                d.line((i, 17, i, 33), ink(32), 2)
            for a in (0, 119):
                d.rectangle((a, 0, a + 8, 41), ink(28))
                d.line((a + 6, 0, a + 6, 41), ink(59))
        elif name == "Upper":
            d.rectangle((0, 4, 127, 9), ink(73))
            d.line((0, 10, 127, 10), ink(27))
            d.rounded_rectangle((24, 14, 105, 27), 4, ink(69))
            d.rounded_rectangle((24, 13, 105, 25), 4, ink(26))
            d.rounded_rectangle((26, 14, 102, 22), 3, ink(41))
            for i in (32, 36, 40, 44, 48):
                d.line((i, 16, i, 21), ink(27), 2)
            for i in (13, 115):
                bolt(i, 20, 4)
        elif name == "Lower":
            d.rectangle((0, 0, 127, 6), ink(32))
            d.line((1, 7, 126, 7), ink(70))
            for i in (16, 54, 112):
                bolt(i, 12, 3)
            d.rounded_rectangle((72, 10, 105, 22), 2, ink(29))
            d.rectangle((74, 11, 103, 20), ink(45))
            for k in (79, 84, 89, 94, 99):
                d.line((k, 13, k - 2, 18), ink(74), 2)
            d.line((28, 12, 40, 12), ink(22), 4)
            bolt(29, 12, 4)
        elif name == "Magazine":
            d.rectangle((0, 0, 55, 85), ink(34))
            for i in (11, 22, 33, 44):
                d.rounded_rectangle((i - 3, 10, i + 3, 74), 3, ink(53))
                d.rounded_rectangle((i - 2, 10, i + 3, 73), 2, ink(20))
            d.rectangle((0, 76, 55, 85), ink(18))
            d.line((0, 77, 55, 77), ink(68), 2)
        elif name == "Grip":
            d.rectangle((0, 0, 35, 85), ink(34))
            for j in range(19, 74, 6):
                d.line((4, j, 32, j), ink(15), 2)
                d.line((4, j + 2, 32, j + 2), ink(53))
            d.rectangle((0, 77, 35, 85), ink(22))
        elif name == "Handle":
            d.line((0, 5, 127, 5), ink(79), 2)
            d.line((0, 7, 127, 7), ink(31))
            d.rounded_rectangle((39, 10, 99, 13), 1, ink(30))
            for a in (46, 51, 56):
                d.line((a, 9, a - 2, 13), ink(72), 2)
            bolt(114, 35, 4)
        elif name == "Badge":
            d.rectangle((0, 0, 49, 63), ink(43))
            d.rounded_rectangle((5, 7, 44, 58), 6, ink(26), ink(67), 2)
            star(25, 29, 17, 10, 17)
            star(25, 28, 17, 10, 82)
            for k in (44, 49):
                d.line((15, k, 34, k), ink(65), 2)
        elif name == "Latch":
            d.rectangle((0, 0, 127, 17), ink(25))
            d.rectangle((2, 3, 125, 5), ink(61))
            for k in range(9, 120, 6):
                d.line((k, 7, k, 14), ink(16), 3)
                d.line((k + 2, 7, k + 2, 14), ink(51))
        elif name == "Dial":
            d.rectangle((0, 0, 35, 35), ink(31))
            for i in range(12):
                a = i * math.pi / 6
                d.line([(17.5 + r * math.cos(a), 17.5 + r * math.sin(a)) for r in (10, 16)], ink(80), 2)
            bolt(17, 17, 8)
            d.line((14, 20, 21, 13), ink(18), 2)
        elif name == "Notch":
            d.rectangle((0, 0, 35, 31), ink(26))
            for cx in (7, 28):
                d.rectangle((cx - 3, 8, cx + 3, 14), ink(14))
                d.rectangle((cx - 2, 10, cx + 2, 12), ink(101))
            d.rectangle((16, 23, 19, 27), ink(74))
        elif name == "Post":
            d.rectangle((0, 0, 35, 17), ink(18))
            d.rectangle((0, 0, 35, 7), ink(193))
        elif name == "Tip":
            d.rectangle((0, 0, 127, 15), ink(43))
            d.rounded_rectangle((34, 5, 102, 10), 2, ink(14))
            for i in (14, 22, 112):
                d.line((i, 0, i, 15), ink(22), 4)
        elif name == "Bore":
            d.ellipse((6, 6, 31, 31), ink(12), ink(23), 2)
        elif name == "Catch":
            for j in range(6, 34, 5):
                d.line((4, j, 35, j), ink(22), 3)
                d.line((4, j + 2, 35, j + 2), ink(69))
        image.paste(tile, (x, y))
    return image


def project(name, points, normal, low, span):
    """Choose a projection per face so narrow edges never stretch the side art."""
    u, v, z = ((points - low) / span).T
    nx, ny, nz = normal
    tile = name
    s, t = u, 1 - z
    if name == "Magazine" and abs(ny) > 0.99:
        # Follow the bend, keeping grooves parallel to both sides.
        s = (u > np.where(z > 0.5, 0.35, 0.58)).astype(float)
        t = np.where(z > 0.8, 0.0, np.where(z < 0.25, 1.0, 0.48))
    elif name == "Grip" and abs(ny) > 0.99:
        s = (points[:, 0] > 32.5 + 0.4 * (points[:, 2] + 7)).astype(float)
    elif name in ("Stock", "Handguard") and abs(ny) > 0.5:
        if name == "Handguard":
            t = np.choose(
                np.argmin(abs(z[:, None] - np.array([1, 0.845, 0.288, 0.242, 0, 0.14])), axis=1),
                [0.0, 0.0, 0.74, 0.74, 1.0, 1.0],
            )
    elif name in ("Handle", "Upper", "Lower", "Dial", "Catch") and abs(ny) > 0.99:
        pass
    elif name == "Handle" and nx < -0.99 and points[:, 0].max() < 30:
        tile, s = "Badge", 1 - v
    elif name in ("Notch", "Post") and nx < -0.99:
        s = 1 - v
    elif name == "Tip" and nx > 0.99:
        tile, s = "Bore", v
    elif name == "Tip" and abs(nx) < 0.1:
        t = ((points - points.mean(0)) @ np.array([0.0, -nz, ny]) > 0).astype(float)
    elif name == "Latch" and nx < -0.99:
        s = v
    elif name == "Latch" and nz > 0.99:
        s, t = v, u
    else:
        tile = "rim" if nz > 0.4 else "olive" if nz < -0.4 else "shell"
        if name in (
            "Pad",
            "Barrel",
            "Grip",
            "Ferrule",
            "Rear",
            "Trigger",
            "Latch",
            "Notch",
            "Magazine",
            "Post",
        ):
            tile = "olive" if nz > 0.4 else "shade"
        elif name in ("Dial", "Catch", "Hood", "Tower"):
            tile = "rim" if nz > 0.4 else "olive"
        elif name == "Handle" and nz > 0.99 and points[:, 2].mean() < 4:
            tile = "shade"
        s = np.full(3, 0.5)
        t = np.full(3, 0.5)
    x, y, w, h = TILES[tile]
    return np.column_stack((x + 2.5 + s * (w - 5), y + 2.5 + t * (h - 5))) / 256


def paint():
    from PIL import ImageDraw

    image = atlas()
    d = ImageDraw.Draw(image)
    # Unwrap each sleeve around the first half of the reserved hand row.
    # Let the flared mesh define the rim. Broad shading avoids a hard stripe
    # across the near-facing cuff when the sleeve fills the hip-fire view.
    for x in range(128):
        value = np.interp(
            x,
            [0, 8, 31, 60, 68, 78, 90, 102, 110, 119, 127],
            [36, 41, 49, 43, 39, 47, 44, 48, 39, 50, 54],
        )
        d.line((x, 128, x, 191), ink(round(value)))
    for y in (144, 174):
        d.line((1, y, 67, y), ink(38), 2)
        d.line((1, y + 2, 67, y + 2), ink(49))
    for y in (143, 173):
        d.rounded_rectangle((81, y - 5, 101, y + 5), 3, ink(46), ink(37))
        d.ellipse((87, y - 4, 95, y + 4), ink(31))
        d.ellipse((88, y - 3, 94, y + 2), ink(58))
        d.line((89, y, 93, y), ink(34))
    # Palm gradient, compressed finger joints and three curled fingers.
    for y in range(64):
        d.line((128, 128 + y, 191, 128 + y), ink(round(57 - 16 * y / 63)))
        d.line((192, 128 + y, 255, 128 + y), ink(round(54 - 12 * y / 63)))
    for y in (151, 169):
        d.line((192, y, 255, y), ink(23), 3)
        d.line((192, y + 3, 255, y + 3), ink(67), 2)
    return image
