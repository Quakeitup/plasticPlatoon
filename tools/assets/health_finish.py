"""Relief, case hardware and screen printing for the Sculta health set."""

import io
import math

import numpy as np
from PIL import Image, ImageDraw

from health_geometry import REGIONS


def green(level):
    return round(0.67 * level), level, round(0.45 * level)


SHADOW = green(18)
RIM = green(99)
CREAM = (178, 185, 142)
CLOTH = (197, 201, 159)


def detail_panel(kind, original, ink):
    width, height = original.size
    panel = Image.new("RGB", original.size)
    d = ImageDraw.Draw(panel)
    for y in range(height):
        d.line((0, y, width, y), green(round(73 - 25 * y / height)))
    d.rounded_rectangle((0, 0, width - 1, height - 1), 4, outline=green(34), width=2)
    if kind == "stimpack":
        d.rectangle((1, 32, 26, 36), fill=green(27))
        d.rectangle((1, 33, 26, 33), fill=RIM)
        d.rounded_rectangle((2, 39, 25, 63), 3, fill=green(35))
    elif kind == "medium":
        d.rounded_rectangle((13, 43, 68, 66), 3, fill=green(32), outline=RIM)
        for x in (13, 59):
            for y in (15, 22, 29):
                d.line((x, y, x + 9, y), CREAM, 3)
    elif kind == "mega":
        d.rounded_rectangle((6, 8, 89, 89), 12, fill=green(41), outline=RIM, width=3)
        d.rounded_rectangle((4, 99, 91, 145), 3, fill=green(27), outline=green(108), width=3)
        for x in (10, 78):
            for y in (17, 68):
                d.rectangle((x, y, x + 7, y + 11), fill=green(106))
    else:
        d.rounded_rectangle((53, 5, 125, 63), 10, fill=green(38), outline=RIM, width=2)
        d.rounded_rectangle((14, 66, 163, 105), 5, fill=green(31), outline=RIM, width=2)
        for sign in (-1, 1):
            if kind == "adrenaline":
                for x in (43, 55, 67):
                    d.line(
                        [(89 + sign * (x + 9), 18), (89 + sign * x, 35), (89 + sign * (x + 9), 52)],
                        CREAM,
                        6,
                    )
            else:
                for i in (18, 44):
                    d.line((89 + sign * 44, i, 89 + sign * 71, i), SHADOW, 4)
                    d.line((89 + sign * 44, i + 3, 89 + sign * 71, i + 3), RIM, 2)
                for i in (49, 58, 67):
                    d.line((89 + sign * i, 24, 89 + sign * i, 38), green(28), 4)
    # Preserve exact letter and cross masks. The shadow is baked into the atlas.
    mask = Image.fromarray(np.all(np.asarray(original) == ink, axis=2))
    panel.paste(SHADOW, (0, 2, width, height + 2), mask)
    panel.paste(ink, (0, 0, width, height), mask)
    return panel


def tile(kind, name, size):
    w, h = size
    image = Image.new("RGB", size, green(67))
    d = ImageDraw.Draw(image)
    if name == "dark":
        d.rectangle((0, 0, w, h), green(29))
    elif name == "edge":
        for y, value in [(0, 67), (4, 112), (8, 82), (31, 39), (39, 65), (44, 29)]:
            d.rectangle((0, y, w, h), green(value))
    elif name == "plastic":
        if kind == "medium":
            d.rounded_rectangle((3, 3, 52, 52), 4, fill=green(31), outline=RIM, width=3)
            d.rectangle((12, 22, 43, 33), CLOTH)
            d.rectangle((22, 12, 33, 43), CLOTH)
        else:
            for radius, color in [(22, SHADOW), (19, RIM), (16, green(42)), (12, green(76))]:
                d.ellipse((28 - radius, 28 - radius, 28 + radius, 28 + radius), color)
            d.line((18, 28, 37, 28), CREAM, 5)
            d.line((28, 18, 28, 37), CREAM, 5)
    elif name == "cream":
        d.rectangle((0, 0, w, h), CLOTH)
        if kind == "medium":
            for x in (4, 46):
                d.line((x, 0, x, h), green(50), 4)
                d.line((x + 4, 0, x + 4, h), green(134), 2)
            for x in range(12, 46, 4):
                d.line((x, 0, x, h), CREAM, 1)
        elif kind == "large":
            d.rounded_rectangle((4, 2, 51, 53), 5, fill=green(124), outline=SHADOW, width=4)
            d.rectangle((11, 9, 44, 24), green(37))
            d.rectangle((17, 11, 38, 25), CREAM)
            d.line((13, 40, 42, 40), green(56), 5)
        elif kind == "adrenaline":
            for y, value in (
                (0, 31),
                (5, 90),
                (9, 49),
                (14, 78),
                (16, 139),
                (20, 43),
                (23, 69),
                (43, 36),
                (46, 103),
                (49, 29),
            ):
                d.rectangle((0, y, w, h), green(value))
            for y in (27, 33, 39):
                d.line((0, y, w, y), CLOTH, 2)
    elif name == "roll_end":
        if kind == "medium":
            d.rectangle((0, 0, w, h), CREAM)
            d.ellipse((9, 2, 86, 77), CLOTH, outline=green(84), width=3)
            d.line(
                [
                    (48 + 0.026 * i * math.cos(i / 72), 40 + 0.026 * i * math.sin(i / 72))
                    for i in range(1290)
                ],
                green(93),
                width=3,
            )
        else:
            d.rounded_rectangle((6, 4, 89, 75), 8, fill=green(36), outline=green(108), width=3)
            if kind == "stimpack":
                d.rectangle((42, 11, 76, 69), SHADOW)
                d.rectangle((49, 29, 69, 63), green(166))
                for i in range(7):
                    d.line((15, 16 + i * 8, 33 if i % 2 == 0 else 25, 16 + i * 8), CREAM, 3)
            elif kind == "mega":
                for i in range(5):
                    d.rectangle((29, 14 + i * 11, 66, 20 + i * 11), green(168 - 13 * i))
            else:
                for x in (22, 39, 56, 73):
                    d.rounded_rectangle(
                        (x - 4, 14, x + 4, 65), 4, fill=SHADOW, outline=green(92), width=2
                    )
    elif name == "cross":
        d.rounded_rectangle((3, 4, w - 4, h - 5), 9, fill=green(41), outline=RIM, width=3)
        if kind in ("large", "adrenaline"):
            for x in (11, 61):
                for y in range(18, 66, 11):
                    d.line((x, y, x + 7, y), green(92), 4)
    return image


def texture_bytes(kind, medical_panel, ink, cross):
    image = Image.new("RGB", (256, 256), green(55))
    for name, (x, y, X, Y) in REGIONS.items():
        size = X - x, Y - y
        if name in ("label", "injector"):
            label = "stimpack" if name == "injector" else kind
            panel = detail_panel(label, medical_panel(label), ink)
        elif name == "cross":
            w, h = (200, 91) if kind in ("large", "adrenaline") else (80, 80)
            panel = tile(kind, name, size).resize((w, h), Image.Resampling.NEAREST)
            cross(ImageDraw.Draw(panel), w // 2, h // 2, round(min(w, h) * 0.34))
        else:
            panel = tile(kind, name, size)
        image.paste(panel.resize(size, Image.Resampling.NEAREST), (x, y))
    out = io.BytesIO()
    image.save(out, format="PNG", compress_level=9)
    return out.getvalue()
