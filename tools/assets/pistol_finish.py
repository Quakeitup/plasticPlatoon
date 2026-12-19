"""Paint the toy sidearm and place the details in a single 256px atlas."""

import math
import numpy as np
from PIL import Image, ImageDraw
from m16_finish import paint, ink, TILES

RECT = {
    "Slide": (0, 0, 208, 36),
    "Frame": (0, 36, 208, 28),
    "Rail": (0, 64, 208, 24),
    "Heel": (0, 88, 80, 16),
    "Notch": (0, 104, 62, 24),
    "Post": (62, 104, 21, 24),
    "Catch": (83, 91, 63, 28),
    "Plate": (148, 88, 46, 40),
    "Grip": (208, 0, 48, 78),
    "End": (208, 78, 48, 50),
}


def atlas():
    image = paint()
    for name, (x, y, w, h) in RECT.items():
        tile = Image.new("RGB", (w, h))
        d = ImageDraw.Draw(tile)
        base = {
            "Grip": 37,
            "Frame": 45,
            "Heel": 38,
            "Plate": 37,
            "Notch": 30,
            "Post": 29,
            "Rail": 56,
        }.get(name, 56)
        for j in range(h):
            d.line((0, j, w, j), ink(round(base * (1.13 - 0.29 * j / h))))

        def badge(cx, cy, r):
            for radius, delta, c in [(r + 2, 1, 67), (r + 2, 0, 19), (r, 0, 44)]:
                d.ellipse((cx - radius, cy - radius + delta, cx + radius, cy + radius + delta), ink(c))
            for delta, c in [(2, 17), (0, 90)]:
                pts = []
                for i in range(10):
                    a = math.pi * i / 5
                    t = r * (0.9 if i % 2 == 0 else 0.4)
                    pts.append((round(cx + math.sin(a) * t), round(cy + delta - math.cos(a) * t)))
                d.polygon(pts, ink(c))

        def pin(cx, cy, r):
            for size, delta, c in [(r, 1, 76), (r, 0, 17), (r - 1, 0, 48)]:
                d.ellipse((cx - size, cy - size + delta, cx + size, cy + size + delta), ink(c))
            d.line((cx - 1, cy + 1, cx + 1, cy - 1), ink(22))

        if name == "Slide":
            d.rectangle((0, 28, w, 35), ink(29))
            d.line((0, 27, w, 27), ink(75))
            d.line((0, 7, w, 7), ink(78), 2)
            for k in [*range(15, 52, 7), *range(166, 188, 7)]:
                d.polygon([(k, 10), (k + 4, 10), (k - 1, 26), (k - 5, 26)], ink(23))
                d.line((k + 5, 10, k, 26), ink(80))
            d.polygon([(56, 24), (60, 12), (156, 12), (152, 24)], ink(72))
            d.polygon([(56, 23), (60, 11), (156, 11), (152, 23)], ink(28))
            d.polygon([(60, 21), (63, 13), (153, 13), (150, 21)], ink(46))
            # Small raised P-7 stamp and long stepped ribs either side of it.
            for i, row in enumerate(
                (
                    "11110000011111",
                    "10001000000001",
                    "10001000000010",
                    "11110011000100",
                    "10000000001000",
                    "10000000001000",
                    "10000000001000",
                )
            ):
                for j, b in enumerate(row):
                    if b == "1":
                        d.point((68 + j, 14 + i), ink(88))
            d.line((88, 16, 146, 16), ink(67), 2)
            d.line((88, 18, 146, 18), ink(25))
            pin(195, 18, 4)
        elif name == "Rail":
            for v in [4, 18]:
                d.line((0, v, w, v), ink(36), 2)
                d.line((0, v + 2, w, v + 2), ink(76))
            d.rounded_rectangle((53, 2, 98, 21), 3, ink(24), ink(78))
            d.rounded_rectangle((56, 4, 96, 19), 2, ink(40))
            d.line((59, 6, 92, 6), ink(56), 2)
            for k in range(114, 179, 8):
                d.rounded_rectangle((k, 8, k + 4, 15), 1, ink(37))
        elif name == "Frame":
            d.line((0, 6, w, 6), ink(20), 2)
            d.line((0, 8, w, 8), ink(72))
            for k in (37, 63, 103):
                pin(k, 15, 5)
            d.line((126, 13, 193, 13), ink(23), 2)
            d.line((126, 15, 193, 15), ink(64))
        elif name == "Grip":
            path = [(20, 7), (42, 7), (33, 69), (6, 69)]
            d.polygon(path, ink(19))
            d.polygon([(22, 10), (40, 10), (31, 66), (9, 66)], ink(51))
            for j in range(14, 65, 4):
                for k in range(24 - (j - 12) // 5, 38 - (j - 12) // 6, 4):
                    d.rectangle((k, j, k + 1, j + 1), ink(25))
                    d.line((k, j + 2, k + 1, j + 2), ink(68))
            badge(26, 31, 10)
            pin(21, 59, 4)
        elif name in ("Plate", "End"):
            d.rounded_rectangle((3, 2, w - 4, h - 3), 6, ink(27), ink(70))
            badge(w // 2, h // 2 - 2, h // 4)
            d.line((w // 2 - 6, h - 7, w // 2 + 6, h - 7), ink(64), 2)
        elif name in ("Notch", "Post"):
            for cx in [14, 47] if name == "Notch" else [10]:
                cy = 9 if name == "Notch" else 8
                d.ellipse((cx - 5, cy - 5, cx + 5, cy + 5), ink(12))
                d.ellipse((cx - 3, cy - 3, cx + 3, cy + 3), ink(102 if name == "Notch" else 137))
        elif name == "Heel":
            d.rectangle((0, 0, w, 5), ink(21))
            d.line((0, 6, w, 6), ink(69))
            for k in range(14, 68, 5):
                d.line((k, 8, k, 12), ink(21), 2)
        elif name == "Catch":
            for k in range(6, 55, 6):
                d.line((k, 4, k, 23), ink(24), 3)
                d.line((k + 2, 4, k + 2, 23), ink(77), 2)
        image.paste(tile, (x, y))
    return image


def project(name, tri, n, lo, span):
    u, v, h = ((tri - lo) / span).T
    side = abs(n[1]) > 0.95
    end = abs(n[0]) > 0.99
    key = "olive"
    a, b = u, 1 - h
    if name == "Slide":
        if end:
            key, a = "End", v
        elif n[2] > 0.94:
            key, b = "Rail", v
        elif side:
            key = name
        else:
            key = "rim" if n[2] > 0.25 else "shade"
    elif name in ("Frame", "Grip", "Heel", "Catch") and side:
        key = name
        if name == "Frame" and n[1] > 0:
            a = 1 - u
    elif name in ("Plate", "Post", "Notch") and n[0] < -0.99:
        key, a = name, 1 - v
    elif name == "Tip" and n[0] > 0.99:
        key, a = "Bore", v
    elif name in ("Tip", "Trigger", "Post", "Notch", "Rear", "Grip", "Heel"):
        key = "shade"
    elif name == "Bow" and side:
        key = "shell"
    elif n[2] > 0.7:
        key = "rim"
    if name == "Slide" and side and n[1] > 0:
        a = 1 - u
    x, y, w, t = RECT[key] if key in RECT else TILES[key]
    return np.column_stack((x + 2 + a * (w - 4), y + 2 + b * (t - 4))) / 256
