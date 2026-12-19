"""M1 dial, shield, fluted bell, fuel tanks and ribbed hose on one 256px atlas."""

import math

import numpy as np
from PIL import Image, ImageDraw

from m16_finish import TILES, ink, paint

RECT = dict(
    TILES,
    Receiver=(0, 0, 146, 42),
    Spine=(0, 42, 146, 26),
    Fore=(0, 68, 104, 60),
    Gauge=(146, 0, 72, 72),
    Grip=(220, 0, 36, 78),
    Badge=(165, 72, 53, 56),
    Nozzle=(104, 68, 42, 60),
    Pilot=(146, 72, 19, 56),
    Tank=(0, 192, 128, 64),
    Hose=(128, 192, 50, 64),
    Barrel=(178, 192, 78, 38),
)


def flame(d, x, y, scale):
    """A molded flame with a darker cutout."""

    def stamp(path, value):
        d.polygon([(round(x + scale * i), round(y + scale * j)) for i, j in path], ink(value))

    stamp(
        [
            (-6, 14),
            (-12, 8),
            (-13, 0),
            (-10, -6),
            (-7, -2),
            (-2, -10),
            (-3, -17),
            (4, -12),
            (7, -4),
            (10, -8),
            (13, 1),
            (11, 9),
            (6, 14),
        ],
        109,
    )
    stamp([(-2, 15), (-6, 10), (-6, 4), (-4, 6), (2, -4), (2, 3), (5, 2), (6, 8), (2, 15)], 21)


def atlas():
    image = paint()
    for key, level in (
        ("Receiver", 53),
        ("Spine", 42),
        ("Badge", 46),
        ("Fore", 39),
        ("Gauge", 23),
        ("Grip", 39),
        ("Nozzle", 63),
        ("Tank", 50),
        ("Hose", 27),
        ("Barrel", 42),
        ("Notch", 23),
        ("Pilot", 42),
    ):
        x, y, w, h = RECT[key]
        tile = Image.new("RGB", (w, h))
        d = ImageDraw.Draw(tile)
        for j in range(h):
            d.line((0, j, w, j), ink(round(level * (1.16 - 0.36 * j / h))))

        def disk(cx, cy, r, value):
            d.ellipse((cx - r, cy - r, cx + r, cy + r), ink(value))

        def bolt(cx, cy):
            disk(cx, cy + 1, 4, 77)
            disk(cx, cy, 4, 17)
            disk(cx, cy, 3, 47)
            d.line((cx - 1, cy + 1, cx + 1, cy - 1), ink(20), 2)

        if key == "Receiver":
            d.rounded_rectangle((5, 6, 140, 36), 6, ink(76))
            d.rounded_rectangle((5, 5, 140, 34), 6, ink(19))
            d.rounded_rectangle((8, 7, 138, 32), 5, ink(41))
            for i in (15, 130):
                bolt(i, 20)
            # Leave the label clear of the gauge housing on the left.
            for i in (95, 103, 111):
                d.line((i, 27, i + 7, 12), ink(77), 5)
                d.line((i, 26, i + 7, 11), ink(13), 5)
            disk(71, 20, 14, 84)
            disk(71, 20, 13, 15)
            flame(d, 71, 20, 0.67)
            d.rounded_rectangle((23, 9, 54, 30), 2, ink(19))
            d.line([(28, 26), (28, 14), (33, 20), (37, 14), (37, 26)], ink(84), 3)
            d.line([(43, 17), (47, 14), (47, 26)], ink(84), 3)
        elif key == "Spine":
            for j in (4, 21):
                d.line((0, j, w, j), ink(21), 3)
                d.line((0, j - 1, w, j - 1), ink(72))
            for i in range(53, 113, 10):
                d.rounded_rectangle((i, 8, i + 5, 19), 2, ink(67))
                d.rounded_rectangle((i, 7, i + 5, 17), 2, ink(13))
            bolt(126, 13)
        elif key == "Grip":
            for j in range(16, 68, 7):
                d.line((0, j, w, j), ink(18), 4)
                d.line((0, j + 2, w, j + 2), ink(62))
            d.rectangle((0, 69, w, h), ink(17))
        elif key == "Badge":
            d.rounded_rectangle((5, 5, 47, 50), 9, ink(20), ink(76), 2)
            flame(d, 26, 25, 0.93)
            d.line((17, 43, 35, 43), ink(78), 2)
        elif key == "Gauge":
            for r, k in ((35, 16), (33, 70), (31, 27), (28, 12)):
                disk(36, 36, r, k)
            d.arc((11, 11, 61, 61), 15, 46, ink(109), 4)
            for i in range(21):
                angle = math.radians(132 + 14.4 * i)
                r0 = 17 if i % 5 == 0 else 21
                d.line(
                    [(36 + math.cos(angle) * r, 36 + math.sin(angle) * r) for r in (r0, 25)],
                    ink(103 if i % 5 == 0 else 66),
                    2,
                )
            d.polygon([(28, 40), (33, 45), (51, 19)], ink(146))
            disk(36, 36, 5, 23)
            disk(36, 36, 3, 89)
            d.line((29, 51, 43, 51), ink(81), 2)
        elif key == "Notch":
            for i in (6, 29):
                disk(i, 6, 3, 10)
                disk(i, 6, 2, 134)
            d.polygon([(12, 18), (18, 13), (24, 18)], ink(94))
        elif key == "Fore":
            for i in range(10, 80, 9):
                d.rectangle((i, 0, i + 4, h), ink(18))
                d.line((i + 5, 0, i + 5, h), ink(63), 2)
            d.rectangle((82, 0, 97, h), ink(64))
            for j in range(-10, 69, 14):
                d.line((82, j, 97, j + 9), ink(16), 7)
        elif key == "Nozzle":
            for j in (4, 11, 18, 25, 32, 39, 46, 53):
                d.rounded_rectangle((7, j, 24, j + 4), 2, ink(86))
                d.rounded_rectangle((7, j, 23, j + 3), 1, ink(16))
            d.rectangle((26, 0, 30, h), ink(15))
            d.line((31, 0, 31, h), ink(85), 2)
        elif key == "Barrel":
            for i in (9, 24, 58, 64):
                d.line((i, 0, i, h), ink(19), 4)
                d.line((i + 2, 0, i + 2, h), ink(69), 2)
            # The recessed nozzle floor shares this dark barrel band.
            d.rectangle((14, 0, 23, h), ink(11))
        elif key == "Pilot":
            d.rectangle((4, 0, 10, h), ink(21))
        elif key == "Tank":
            for i in (6, 16, 107, 117):
                d.line((i, 0, i, h), ink(21), 4)
                d.line((i + 2, 0, i + 2, h), ink(73), 2)
            for j in (15, 48):
                d.line((0, j + 3, w, j + 3), ink(73), 2)
                d.line((0, j, w, j), ink(18), 6)
            for cx in (26, 58, 90):
                disk(cx, 32, 14, 82)
                disk(cx, 32, 13, 17)
                flame(d, cx, 32, 0.65)
        elif key == "Hose":
            for i in range(4, 49, 4):
                d.line((i, 0, i, h), ink(13), 2)
                d.line((i + 1, 0, i + 1, h), ink(40))
        image.paste(tile, (x, y))
    return image


def uv(key, u, v):
    x, y, w, h = RECT[key]
    return np.stack((x + 2 + u * (w - 4), y + 2 + v * (h - 4)), axis=-1) / 256


def project(name, tri, n, lo, span):
    x, y, z = ((tri - lo) / span).T
    nx, ny, nz = n
    if name == "Receiver":
        if abs(ny) > 0.96:
            return uv(name, 1 - x if ny > 0 else x, 1 - z)
        if nx < -0.99:
            return uv("Badge", 1 - y, 1 - z)
        if nz > 0.98:
            return uv("Spine", x, y)
    if name == "Gauge" and nx < -0.99:
        return uv(name, 1 - y, 1 - z)
    if name == "Notch" and nx < -0.99:
        return uv(name, 1 - y, 1 - z)
    if name == "Bead" and nx < -0.9:
        return uv("Post", 1 - y, 1 - z)
    if name == "Grip" and abs(ny) > 0.99:
        side = (tri[:, 0] > 31.0 + 0.3 * (tri[:, 2] + 10)).astype(float)
        return uv(name, side, 1 - z)
    if name == "Nozzle":
        if n[1:] @ tri[0, 1:] < 0 or (nx > 0.99 and tri[0, 0] < 91):
            return uv("Bore", 0.5 + 0.19 * (y - 0.5), 0.5 + 0.19 * (z - 0.5))
        if abs(nx) < 0.99:
            angle = np.arctan2(tri[:, 1], tri[:, 2]) / math.tau + 0.5
            if np.ptp(angle) > 0.5:
                angle[angle < 0.5] += 1
            return uv(name, x, np.clip(angle - 0.0625, 0, 1))
    if name in ("Barrel", "Fore", "Pilot") and abs(nx) < 0.7:
        return uv(name, x, 1 - z if abs(ny) > 0.5 else y)
    key = "rim" if nz > 0.45 else "olive" if nz < -0.45 else "shell"
    if name in ("Gauge", "Rear", "Notch", "Trigger", "Bow", "Socket", "Bead"):
        key = "olive" if nz > 0.45 else "shade"
    if name == "Nozzle":
        key = "glint" if nx > 0.99 else "shade"
    plain = np.full(3, 0.5)
    return uv(key, plain, plain)


def accessories(mesh):
    """Repack the original tank, valve and flexible hose UVs around the new wand."""
    local = np.asarray(mesh["uvs"])
    mapped = np.empty_like(local)
    for key in set(mesh["materials"]):
        mask = np.array(mesh["materials"]) == key
        u, v = np.moveaxis(local[mask], -1, 0)
        if key == "magazine":
            mapped[mask] = uv("Tank", v, 1 - u)
        elif mesh["parts"][0]["name"] == "fuel_hose":
            mapped[mask] = uv("Hose", u, v)
        else:
            tile = {
                "plastic": "shell",
                "dark": "shade",
                "grip": "olive",
                "edge": "rim",
                "receiver": "glint",
            }
            mapped[mask] = uv(tile[key], u, v)
    return dict(mesh, uvs=mapped)
