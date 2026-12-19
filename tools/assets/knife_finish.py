"""K-1 molded plastic atlas, sharing the M16's sleeve and hand pigments."""

import math
import numpy as np
from PIL import ImageDraw
from m16_finish import ink, paint


def atlas():
    image = paint()
    d = ImageDraw.Draw(image)
    # Smooth flank, recessed fuller with a highlighted lip, raised star and stripes.
    for y in range(100):
        d.line(
            (0, y, 255, y), ink(round(np.interp(y, [0, 18, 52, 95], [50, 71, 53, 32])))
        )
    for k, c in [(3, 89), (0, 23)]:
        d.polygon(
            [
                (62, 28 + k),
                (159, 28 + k),
                (211, 39 + k),
                (162, 49 + k),
                (62, 49 + k),
                (56, 44 + k),
                (56, 33 + k),
            ],
            ink(c),
        )
    d.polygon(
        [(64, 34), (155, 34), (193, 39), (158, 45), (64, 45), (60, 41), (60, 38)],
        ink(39),
    )
    d.line((61, 43, 158, 43, 186, 40), ink(54), 2)
    for x in (59, 70, 81):
        d.polygon([(x, 59), (x + 6, 59), (x + 12, 50), (x + 6, 50)], ink(88))
    for x in range(32, 98, 11):
        d.line((x, 0, x + 5, 17), ink(30), 5)
        d.line((x + 4, 0, x + 9, 17), ink(89), 2)
    d.ellipse((14, 24, 52, 62), ink(22), ink(91), 2)
    d.ellipse((18, 28, 48, 58), ink(41))
    for dy, v in [(2, 12), (0, 107)]:
        d.polygon(
            [
                (
                    33 + round((6 if i % 2 else 15) * math.sin(i * math.pi / 5)),
                    43 + dy - round((6 if i % 2 else 15) * math.cos(i * math.pi / 5)),
                )
                for i in range(10)
            ],
            ink(v),
        )
    for y in range(100, 128):
        d.line(
            (0, y, 255, y),
            ink(round(np.interp(y, [100, 106, 121, 127], [70, 81, 107, 88]))),
        )
    # Grip ribs with diagonal checkering and a molded eyelet on the pommel.
    d.rectangle((0, 192, 255, 255), ink(34))
    for i in range(-60, 185, 9):
        d.line((i, 192, i + 63, 255), ink(48), 2)
        d.line((i, 255, i + 63, 192), ink(21), 2)
    for x in (29, 49, 69, 89, 109, 129, 149):
        d.rectangle((x, 192, x + 7, 255), ink(17))
        d.line((x + 2, 192, x + 2, 255), ink(53), 3)
    d.rectangle((0, 192, 25, 255), ink(39))
    d.ellipse((6, 216, 22, 232), ink(15), ink(77), 2)
    d.ellipse((10, 220, 18, 228), ink(29))
    # Guard, projected down the length of its two wings.
    d.rectangle((170, 192, 255, 255), ink(34))
    for x in (183, 238):
        d.rectangle((x - 3, 192, x + 4, 255), ink(17))
        d.line((x + 5, 192, x + 5, 255), ink(67), 2)
    for y in (201, 243):
        d.line((170, y, 255, y), ink(56), 3)
    return image


def projection(name, p, face, normal):
    t = p[face]
    u, v, h = ((t - p.min(0)) / np.ptp(p, axis=0)).T
    if name == "Blade":
        if abs(normal[1]) > 0.999:
            return "face", np.column_stack((3 + 250 * u, 4 + 88 * (1 - h)))
        if np.max(np.abs(t[:, 1])) < 0.14:
            return "rim", np.column_stack((3 + 250 * u, 103 + 20 * v))
        return "bevel", np.column_stack((3 + 250 * u, 103 + 20 * (1 - abs(2 * v - 1))))
    if name == "Grip":
        return "grip", np.column_stack((3 + 160 * u, 195 + 57 * (1 - h)))
    if name == "Guard":
        return "guard", np.column_stack((174 + 76 * h, 195 + 57 * u))
    if name == "Sleeve":
        # Compute the seam relative to each sleeve section, including the bent wrist.
        levels, rings = np.unique(p[:, 2], return_inverse=True)
        centers = np.array(
            [np.unique(p[rings == i, :2], axis=0).mean(0) for i in range(len(levels))]
        )
        ring = rings[face]
        dx, dy = (t[:, :2] - centers[ring]).T
        a = np.arctan2(dx, dy) / math.tau
        if np.ptp(a) > 0.5:
            a[a < 0] += 1
        return "arm", np.column_stack(
            (np.array([124, 111, 104, 79, 68, 32, 4])[ring], 159 + 50 * a)
        )
    return "hand", np.column_stack((131 + 57 * u, 131 + 57 * (1 - h)))
