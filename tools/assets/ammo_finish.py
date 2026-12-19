"""Stencil panels and molded pickup surfaces. The first row stays VR compatible."""

import io
import math

import numpy as np
from PIL import ImageDraw, Image

from flamethrower_finish import atlas as wand_atlas, RECT as WAND_RECT

ROUNDS = (
    "grenade_body",
    "rocket_body",
    "rocket_nozzle",
    "sniper_round_",
    "round_left",
    "round_right",
    "fuel_tank_",
)
CASES = ("shells", "bullets")
COLORS = {
    "dark": (26, 39, 22),
    "rim": (100, 123, 65),
    "olive": (59, 82, 36),
    "pin": (161, 147, 79),
    "gold": (227, 171, 38),
    "red": (171, 49, 22),
    "copper": (159, 81, 44),
    "steel": (91, 106, 96),
    "ink": (13, 22, 14),
    "bright": (214, 215, 176),
}
RECT = {
    "label": (0, 64, 158, 159),
    "lid_label": (0, 159, 158, 240),
    "end": (158, 64, 256, 162),
    "edge": (158, 162, 256, 193),
    "latch": (158, 193, 208, 240),
    "strap": (208, 193, 256, 240),
    "wrap": (0, 64, 256, 240),
    "tank": (0, 64, 128, 128),
    "round": (0, 64, 256, 167),
    "card": (0, 167, 164, 240),
    "cap": (164, 167, 256, 240),
    **{key: (25 * i, 240, 25 * i + 25, 256) for i, key in enumerate(COLORS)},
}
ACCENTS = {
    "shells": (177, 51, 27),
    "bullets": (194, 149, 51),
    "slugs": (86, 145, 164),
    "cells": (181, 67, 28),
    "gl_ammo": (226, 178, 31),
}
DARK = COLORS["dark"]
EDGE = COLORS["rim"]
OLIVE = COLORS["olive"]
CREAM = COLORS["bright"]


def star(draw, x, y, r, color):
    points = []
    for i in range(10):
        a = i * math.pi / 5
        size = r * (0.43 if i % 2 else 1)
        points.append((round(x + size * math.sin(a)), round(y - size * math.cos(a))))
    draw.polygon(points, color)


def stamp(draw, text, box, glyphs, pigment):
    x0, y0, x1, y1 = box
    columns = len(text) * 6 - 1
    for i, letter in enumerate(text):
        for j, row in enumerate(glyphs[letter]):
            for k, on in enumerate(row):
                if on == "1":
                    a = i * 6 + k
                    x = x0 + round(a * (x1 - x0) / columns)
                    y = y0 + round(j * (y1 - y0) / 7)
                    draw.rectangle(
                        (
                            x,
                            y,
                            x0 + round((a + 1) * (x1 - x0) / columns) - 1,
                            y0 + round((j + 1) * (y1 - y0) / 7) - 1,
                        ),
                        pigment,
                    )


# Rectangles relative to the panel. Tall cases carry two readable lines.
MARKS = {
    "shells": (("SHELLS", (18, 35, 140, 62)),),
    "bullets": (("HEAVY", (33, 23, 125, 42)), ("BULLETS", (15, 49, 143, 68))),
    "gl_ammo": (("GL", (45, 15, 119, 43)), ("ROUNDS", (28, 48, 136, 58))),
    "slugs": (("SNIPER", (36, 14, 128, 59)),),
    "cells": (("NAPALM", (18, 19, 146, 55)),),
}


def case_tile(kind, name, d, w, h):
    accent = ACCENTS[kind]
    body = (56, 80, 40)
    d.rectangle((0, 0, w, h), body)
    if name in ("label", "lid_label"):
        d.rounded_rectangle((6, 10, w - 7, h - 9), 8, EDGE)
        d.rounded_rectangle((6, 8, w - 7, h - 11), 8, DARK)
        if kind == "shells":
            for j in (21, 65):
                d.line((28, j, 130, j), accent, 5)
        for j in (2, h - 7):
            d.line((0, j, w, j), accent, 5)
        for x in (10, w - 11):
            for y in (14, h - 16):
                d.ellipse((x - 2, y - 2, x + 2, y + 2), EDGE)
    elif name == "end":
        d.rounded_rectangle((6, 8, 91, 89), 6, DARK, EDGE, 3)
        d.rounded_rectangle((12, 13, 85, 83), 7, body)
        # Three casings on the end panels identify each box at oblique angles.
        for x in (28, 49, 70):
            z = 27 if kind == "shells" else 39
            d.rectangle((x - 7, z, x + 7, 66), DARK)
            d.rectangle((x - 6, z + 1, x + 6, 65), accent)
            d.rectangle((x - 4, z + 1, x - 2, 64), CREAM)
            if kind == "bullets":
                d.polygon([(x - 5, z), (x - 4, 29), (x, 19), (x + 4, 29), (x + 5, z)], CREAM)
            d.rectangle((x - 8, 61, x + 8, 69), COLORS["pin"])
            d.line((x - 7, 66, x + 7, 66), DARK, 2)
        d.rectangle((0, 1, w, 6), accent)
    elif name == "edge":
        d.rectangle((0, 0, w, h), DARK)
        d.rectangle((0, 3, w, 21), accent if kind == "shells" else OLIVE)
        d.line((0, 5, w, 5), EDGE, 3)
        for x in range(3, 100, 12):
            d.line((x, 19, x + 5, 8), DARK, 4)
        d.line((0, 28, w, 28), EDGE, 3)
    elif name == "latch":
        d.rectangle((0, 0, w, h), DARK)
        d.rectangle((5, 5, 44, 39), accent)
        d.rectangle((8, 12, 41, 28), DARK)
        d.rectangle((11, 15, 38, 25), EDGE)
        d.line((7, 7, 42, 7), CREAM, 2)
    else:
        d.rectangle((0, 0, w, h), DARK)
        for x in range(4, 46, 5):
            d.line((x, 0, x, h), OLIVE, 2)


def round_tile(kind, d, w, h):
    def band(a, b, color):
        d.rectangle((0, a, w, b), color)

    if kind == "grenades":
        for i in range(12):
            for j in range(5):
                x = 2 + 21 * i
                y = 5 + 33 * j
                d.rounded_rectangle((x, y, x + 18, y + 29), 3, OLIVE)
                d.line((x + 2, y + 2, x + 16, y + 2), EDGE, 3)
                d.line((x + 2, y + 5, x + 2, y + 26), EDGE, 1)
        band(10, 20, COLORS["gold"])
        band(22, 24, DARK)
        for x in (64, 190):
            d.ellipse((x - 27, 62, x + 27, 116), DARK)
            star(d, x, 89, 24, CREAM)
    elif kind == "rockets":
        band(0, 41, COLORS["red"])
        band(42, 61, CREAM)
        for i in range(16):
            y = 42 + (i % 2) * 10
            d.rectangle((16 * i, y, 16 * i + 15, y + 9), DARK)
        band(62, 63, DARK)
        band(64, 138, OLIVE)
        for x in (64, 192):
            d.ellipse((x - 22, 83, x + 22, 104), DARK)
            star(d, x, 93, 10, CREAM)
            for j in range(3):
                for side in (-1, 1):
                    d.line(
                        (x + side * 15, 90 + j * 3, x + side * (49 - 5 * j), 90 + j * 3), CREAM, 2
                    )
        band(118, 126, COLORS["red"])
        band(142, 147, EDGE)
    elif kind == "gl_ammo":
        band(0, 31, COLORS["gold"])
        band(20, 22, (252, 218, 91))
        band(32, 65, (73, 87, 58))
        band(43, 55, COLORS["gold"])
        band(56, 58, CREAM)
        band(68, h, (164, 110, 42))
    elif kind == "slugs":
        band(0, 29, COLORS["copper"])
        band(1, 9, (211, 138, 68))
        band(30, 32, DARK)
        band(33, h, (172, 125, 44))
        band(36, 39, (236, 193, 95))
        band(46, 49, (111, 76, 26))
        band(64, 67, (219, 177, 82))
        for i in range(6):
            x = 14 + 42 * i
            d.rectangle((x, 51, x + 6, 63), (213, 162, 67))


def texture(kind, legacy, glyphs, pigment):
    # The legacy first row also serves the VR grenade and is left intact.
    image = Image.open(io.BytesIO(legacy)).convert("RGB")
    d = ImageDraw.Draw(image)
    d.rectangle((0, 64, 255, 255), DARK)
    for key, color in COLORS.items():
        x, y, X, Y = RECT[key]
        d.rectangle((x, y, X - 1, Y - 1), color)
    if kind in CASES:
        parts = ("label", "lid_label", "end", "edge", "latch", "strap")
    elif kind in ("rockets", "grenades"):
        parts = ("wrap",)
    else:
        parts = ("tank" if kind == "cells" else "round", "card", "cap")
    for name in parts:
        x, y, X, Y = RECT[name]
        w, h = X - x, Y - y
        tile = Image.new("RGB", (w, h), DARK)
        d = ImageDraw.Draw(tile)
        if kind in CASES:
            case_tile(kind, name, d, w, h)
        elif name == "tank":
            a, b, c, e = WAND_RECT["Tank"]
            tile = wand_atlas().crop((a, b, a + c, b + e))
        elif name == "card":
            d.rounded_rectangle((5, 3, w - 6, h - 4), 7, OLIVE, EDGE, 2)
            d.rounded_rectangle((11, 8, w - 12, h - 9), 6, DARK)
            for j in (3, h - 7):
                d.rectangle((0, j, w, j + 3), ACCENTS[kind])
            for i in (6, w - 7):
                d.rectangle((i - 3, 20, i + 3, 51), ACCENTS[kind])
        elif name == "cap":
            d.rectangle((0, 0, w, h), ACCENTS[kind])
            for r, c in ((31, DARK), (28, ACCENTS[kind]), (17, (171, 112, 24)), (14, CREAM)):
                d.ellipse((46 - r, 36 - r, 46 + r, 36 + r), c)
        else:
            round_tile(kind, d, w, h)
        if name in ("label", "lid_label", "card"):
            for word, (u, v, U, V) in MARKS[kind]:
                lift = 6 if name == "lid_label" else 0
                stamp(d, word, (u, v - lift, U, V - lift), glyphs, pigment)
        image.paste(tile, (x, y))
    out = io.BytesIO()
    image.save(out, format="PNG", compress_level=9)
    return out.getvalue()


def project(kind, name, triangle, n, low, span):
    x, y, z = ((triangle - low) / span).T
    nx, ny, nz = n

    def coords(key, u=None, v=None):
        if u is None:
            u = v = np.full(3, 0.5)
        a, b, A, B = RECT[key]
        return key, np.column_stack((a + 2 + u * (A - a - 4), b + 2 + v * (B - b - 4))) / 256

    def panel(key):
        return coords(key, x if ny < 0 else 1 - x, 1 - z)

    if name.startswith(ROUNDS):
        if abs(nz) > 0.999:
            if kind == "gl_ammo" and nz > 0:
                return coords("cap", x, 1 - y)
            if name.startswith("sniper_round_") or name == "rocket_body":
                return coords("copper" if nz > 0 else "dark")
            return coords("dark" if nz < 0 else "olive")
        # The six-sided round shares the seam on its first ring vertex.
        rays = triangle - (low + span * 0.5)
        angles = np.arctan2(rays[:, 1], rays[:, 0]) / math.tau
        index = np.rint(angles * 6 - 0.5) % 6
        if np.ptp(index) > 1:
            index[index == 0] = 6
        if name == "rocket_nozzle":
            return coords("dark")
        key = "wrap" if kind in ("grenades", "rockets") else "tank" if kind == "cells" else "round"
        return coords(key, index / 6, 1 - z)
    if name == "case_body":
        # Use the full width between chamfers on both the tapered and straight tin.
        if abs(ny) > 0.98:
            return coords(
                "label", (x > 0.5).astype(float) if ny < 0 else (x < 0.5).astype(float), 1 - z
            )
        if abs(nx) > 0.98:
            return coords(
                "end", (y > 0.5).astype(float) if nx > 0 else (y < 0.5).astype(float), 1 - z
            )
        return coords("olive")
    if name == "case_lid":
        if nz > 0.99:
            return coords("lid_label", x, 1 - y)
        if nz < -0.99:
            return coords("dark")
        if abs(ny) > 0.94 or abs(nx) > 0.94:
            return coords("edge", x if abs(ny) > 0.94 else y, 1 - z)
        return coords("red" if kind == "shells" else "dark")
    if name.startswith("latch_"):
        return panel("latch") if ny < -0.99 else coords("dark")
    if name == "carry_handle":
        return panel("strap") if abs(ny) > 0.99 else coords("dark")
    if name in ("holder", "rounds_clip") and abs(ny) > 0.99:
        return panel("card")
    if name == "tank_label_strap" and abs(nx) > 0.99:
        return coords("card", y if nx > 0 else 1 - y, 1 - z)
    if name.startswith("rocket_fin_"):
        return coords("red" if name[-1] in "02" else "dark")
    if name.startswith("tank_valve_") or name == "pull_ring":
        return coords("pin")
    if name == "safety_lever":
        return coords("steel")
    if name in ("fuse", "tank_manifold", "clip_back"):
        return coords("dark")
    return coords("olive" if nz >= 0 else "dark")
