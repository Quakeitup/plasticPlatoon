"""Shared shield insignia and molded armor details for the 256-pixel pickup skins."""

import io
import math
import numpy as np
from PIL import Image, ImageDraw

# All bounds include two pixels of gutter for bilinear sampling.
REGIONS = {
    "tier": (132, 4, 252, 124),
    "cuff": (4, 4, 124, 124),
    "panel": (4, 132, 124, 252),
    "webbing": (132, 132, 186, 219),
    "pouch": (190, 132, 252, 219),
    "edge": (132, 224, 152, 252),
    "lining": (156, 224, 176, 252),
    "plastic": (180, 224, 200, 252),
    "shade": (204, 224, 224, 252),
    "trim": (228, 224, 252, 252),
}
INK = (179, 188, 139)


def atlas_uvs(mesh):
    local = np.asarray(mesh["uvs"])
    if not np.isfinite(local).all() or local.min() < 0 or local.max() > 1:
        raise ValueError("Armor UV outside tile")
    rects = np.asarray([REGIONS[m] for m in mesh["materials"]])[:, None, :]
    return (rects[:, :, :2] + 2.5 + local * (rects[:, :, 2:] - rects[:, :, :2] - 5)) / 256.0


def project(name, p, n, lo, span):
    u, v, z = ((p - lo) / span).T
    nx, ny, nz = n
    s, t = u, 1 - z
    tile = "plastic"
    if name in ("Dome", "Sleeve", "CuffL", "CuffR"):
        center = lo + 0.5 * span
        radial = p[:, :2] - center[:2]
        if name == "Dome":
            if nz < -0.999 and p[:, 2].max() < -2:
                tile = "edge"
            elif nz < 0:
                tile = "lining"
            else:
                tile = "cuff"
                # Wrap the band from rear to front. Above the band the
                # camouflage closes around a solid crown.
                s = np.arctan2(np.abs(radial[:, 0]), radial[:, 1]) / math.pi
        elif abs(nz) > 0.99:
            tile = "edge"
        elif radial.mean(0) @ n[:2] < 0:
            tile = "lining"
        elif name == "Sleeve":
            tile = "cuff"
            s = ((p - p.mean(0)) @ np.array([-ny, nx, 0]) > 0).astype(float)
        elif ny < -0.99:
            tile = "cuff"
            s = (p[:, 0] > center[0]).astype(float)
        else:
            tile = "panel"
            s = np.arctan2(np.abs(radial[:, 0]), radial[:, 1]) / math.pi
    elif name.startswith(("Plate", "Shield", "PocketC", "Crest")):
        tile = "tier" if ny < -0.99 else ("edge" if nz > 0.5 else "shade")
    elif name in ("Chest", "Back"):
        if ny < -0.999 and name == "Chest":
            tile = "cuff"
        elif ny > 0.999 and name == "Back":
            tile = "panel"
        else:
            tile = "edge" if nz > 0.6 else "shade"
    elif name.startswith("Pocket"):
        tile = "pouch" if ny < -0.99 else ("trim" if nz > 0.5 else "shade")
    elif name.startswith("Side"):
        tile = "webbing" if abs(nx) > 0.99 else "shade"
        s = v
    elif name.startswith("Shoulder"):
        tile = "webbing" if nz > 0.5 else "trim"
        t = v
    elif name == "Strap":
        tile = "webbing" if abs(ny) > 0.99 else "shade"
    elif name.startswith("Tread"):
        if abs(nz) > 0.99:
            tile = "lining"
        else:
            tile = "pouch"
            s = u if abs(ny) > 0.9 else v
    elif name.startswith("Foot"):
        if nz > 0.95:
            tile = "webbing"
            t = v
        elif nz < -0.95:
            tile = "lining"
        else:
            tile = "plastic"
    if tile in ("edge", "shade", "trim", "plastic", "lining"):
        s = t = np.full(3, 0.5)
    return tile, np.column_stack((s, t))


def pigment(v):
    return round(0.69 * v), v, round(0.39 * v)


def texture_bytes(kind):
    image = Image.new("RGB", (256, 256), pigment(47))
    for name, (x, y, X, Y) in REGIONS.items():
        w, h = X - x, Y - y
        value = {
            "lining": 18,
            "shade": 32,
            "edge": 88,
            "trim": 76,
            "plastic": 59,
            "tier": 66,
            "cuff": 61,
            "panel": 57,
            "pouch": 67,
            "webbing": 56,
        }[name]
        tile = Image.new("RGB", (w, h))
        d = ImageDraw.Draw(tile)
        for row in range(h):
            d.line((0, row, w - 1, row), fill=pigment(round(value * (1.12 - 0.24 * row / h))))

        def rivet(cx, cy, r=4):
            for dy, radius, color in [(1, r, 103), (0, r, 19), (-1, r - 2, 71)]:
                d.ellipse(
                    (cx - radius, cy + dy - radius, cx + radius, cy + dy + radius),
                    fill=pigment(color),
                )
            d.line((cx - 1, cy - 1, cx + 1, cy + 1), fill=pigment(24), width=2)

        def bar(y0, y1):
            d.rectangle((0, y0, w - 1, y1), fill=pigment(29))
            d.rectangle((0, y0 + 3, w - 1, y1 - 3), fill=(76, 84, 47))
            d.line((0, y0 + 3, w - 1, y0 + 3), fill=(118, 127, 71), width=2)
            for k in range(2, w, 7):
                d.line((k, y1 - 5, k + 3, y1 - 5), fill=(48, 55, 30), width=2)

        def star(cx, cy, r):
            points = []
            for i in range(10):
                a = i * math.pi / 5
                s = r if i % 2 == 0 else 0.45 * r
                points.append((cx + round(s * math.sin(a)), cy - round(s * math.cos(a))))
            d.polygon(points, fill=INK)

        if name == "tier":
            for r, v in [(49, 21), (45, 96), (42, 35)]:
                d.polygon(
                    [
                        (60 - r, 56 - r * 0.83),
                        (60 + r, 56 - r * 0.83),
                        (60 + 0.87 * r, 56 + 0.31 * r),
                        (60, 56 + r),
                        (60 - 0.87 * r, 56 + 0.31 * r),
                    ],
                    fill=pigment(v),
                )
            d.line((24, 25, 96, 25), fill=pigment(84), width=2)
            if kind == "shard":
                d.rectangle((52, 32, 68, 78), fill=INK)
                d.rectangle((37, 47, 83, 63), fill=INK)
            else:
                count = {"jacket": 1, "combat": 2, "body": 3}[kind]
                d.line((60 - count * 10, 35, 60 + count * 10, 35), fill=INK, width=6)
                d.line((60 - count * 10, 73, 60 + count * 10, 73), fill=INK, width=6)
                for i in range(count):
                    cx = 60 + 20 * i - 10 * (count - 1)
                    d.rectangle((cx - 5, 35, cx + 5, 73), fill=INK)
            for cx in (10, 110):
                rivet(cx, 52, 5)
        elif name == "cuff" and kind == "shard":
            bar(9, 31)
            bar(87, 109)
            d.rounded_rectangle((33, 37, 87, 81), 8, fill=pigment(29), outline=pigment(92), width=3)
            for k in range(44, 79, 12):
                d.line((k + 6, 47, k - 2, 71), fill=pigment(68), width=7)
        elif name == "cuff" and kind == "combat":
            for k in range(0, 121, 30):
                d.polygon(
                    [(k, 28), (k + 9, 28), (k + 19, 15), (k + 31, 16), (k + 11, 48), (k, 48)],
                    fill=pigment(48),
                )
            for k in range(3, 121, 30):
                d.polygon(
                    [(k, 52), (k + 13, 33), (k + 17, 39), (k + 17, 56), (k + 4, 69)],
                    fill=pigment(77),
                )
            bar(69, 93)
            d.rectangle((0, 99, 119, 119), fill=pigment(34))
            d.line((0, 100, 119, 100), fill=pigment(87), width=3)
            star(61, 52, 13)
            for k in (11, 45, 77, 106):
                rivet(k, 81, 5)
        elif kind == "jacket":
            if name in ("panel", "cuff"):
                bar(0, 16)
                bar(31, 45)
                bar(95, 111)
                if name == "cuff":
                    for k in (61, 78):
                        for a, b in ((18, 101), (101, 18)):
                            d.line((a, k - 8, b, k + 8), fill=pigment(22), width=10)
                            d.line((a, k - 8, b, k + 8), fill=(137, 145, 92), width=5)
                            rivet(a, k - 8, 6)
                            rivet(b, k + 8, 6)
                else:
                    d.rounded_rectangle(
                        (36, 54, 86, 86), 5, fill=pigment(27), outline=pigment(97), width=2
                    )
                    for k in (45, 58, 71):
                        d.line((k, 78, k + 7, 61), fill=pigment(70), width=6)
            elif name == "pouch":
                d.rectangle((0, 0, w, h), fill=pigment(28))
                d.rectangle((0, 6, w, 19), fill=pigment(65))
                for k in range(3, w, 10):
                    d.rectangle((k, 37, k + 3, h), fill=pigment(11))
            elif name == "webbing":
                d.line((0, 14, w, 14), fill=pigment(31), width=6)
                d.line((0, 18, w, 18), fill=pigment(93), width=2)
                for k in (27, 36):
                    d.line((9, k, 45, k), fill=pigment(33), width=4)
        elif kind == "body":
            if name in ("cuff", "panel"):
                for k in (31, 89):
                    d.rectangle((k - 11, 0, k + 11, 56), fill=pigment(23))
                    d.rectangle((k - 9, 0, k + 9, 52), fill=(83, 92, 50))
                    d.rounded_rectangle(
                        (k - 10, 22, k + 10, 37), 3, fill=pigment(30), outline=INK, width=3
                    )
                    rivet(k, 43)
                bar(89, 108)
                for k in (5, 21, 87, 103):
                    d.rectangle(
                        (k, 87, k + 10, 110), fill=pigment(46), outline=pigment(29), width=2
                    )
                d.rounded_rectangle((44, 86, 76, 110), 3, outline=pigment(18), width=5)
                d.rounded_rectangle((45, 87, 75, 107), 3, outline=(134, 144, 94), width=3)
                if name == "panel":
                    d.rounded_rectangle(
                        (25, 43, 95, 82), 5, fill=pigment(36), outline=pigment(88), width=3
                    )
                    for k in (51, 60, 69):
                        d.rectangle((33, k, 86, k + 4), fill=(124, 138, 81))
                    star(60, 62, 16)
                else:
                    d.line((60, 35, 60, 85), fill=pigment(25), width=4)
                    star(60, 39, 9)
            elif name == "pouch":
                d.rounded_rectangle((5, 5, 56, 81), 6, outline=pigment(28), width=4)
                d.polygon([(0, 0), (61, 0), (61, 25), (31, 43), (0, 25)], fill=pigment(26))
                d.polygon([(0, 0), (61, 0), (61, 19), (31, 37), (0, 19)], fill=(91, 101, 56))
                d.rectangle((21, 8, 40, 68), fill=pigment(37))
                rivet(31, 43, 7)
        if name == "webbing" and kind in ("combat", "body"):
            for k in (7, 35, 63):
                bar(k, k + 21)
            if kind == "body":
                d.rectangle((17, 0, 37, h), fill=pigment(36))
                rivet(27, 45, 6)
        image.paste(tile, (x, y))
    output = io.BytesIO()
    image.save(output, format="PNG", compress_level=9)
    return output.getvalue()
