"""Sculta conversion and molded relief for the M60 and scoped rifle."""

import io
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from m16_finish import ink, paint, TILES
from m16_geometry import Mesh
from m16_sculta import add_grip
from sculta_exports import export_scenes, HANDS, verify
from sculta_mesh import read_parts

BASE = Path(__file__).resolve().parent
INPUTS = ("world.sculta", HANDS, "view.sculta")


def dependencies(gun):
    return (
        "m60_sniper_sculta.py",
        "m16_sculta.py",
        "m16_finish.py",
        "sculta_mesh.py",
        "sculta_exports.py",
        "sources/m16-trial/hands.sculta",
        *(
            f"sources/{gun}/{name}"
            for name in ("world.sculta", "view.sculta", "world.glb", "view.glb", "exports.json")
        ),
    )


def export(gun):
    dest = BASE.parents[1] / "build" / (gun + "-export")
    export_scenes(BASE / "sources" / gun, dest, INPUTS, pin=True)


def model(gun, detail, anchors):
    directory = BASE / "sources" / gun
    verify(directory, INPUTS)
    mesh, hands, coords = Mesh(), [], []
    for name, points, faces in read_parts(directory / (detail + ".glb")):
        if name.startswith(("Left", "Right")) or name in (
            "Index",
            "Little",
            "Middle",
            "Pointer",
            "Ring",
        ):
            hands.append((name, points, faces))
            continue
        mesh.part(name)
        low, span = points.min(0), np.ptp(points, axis=0)
        axis = (
            0
            if name
            in (
                "receiver",
                "scope",
                "barrel",
                "muzzle_brake",
                "flash_hider",
                "front_sight",
                "feed_belt",
                "rear_sight",
                "handguard",
            )
            else 1
        )
        # Share edge normals around narrow pieces of hardware. Keep broad
        # panels and optic walls separated from their end caps.
        smooth = name.startswith(("folded_bipod_", "scope_mount_", "reticle_")) or name in (
            "guard", "trigger", "pad", "brace", "gas_tube", "bolt_handle", "comb", "lid"
        )
        for tri in points[faces]:
            a, b, c = tri
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            cap = not smooth and abs(n[axis]) > 0.999
            mesh.poly(tri, group="cap" if cap else "side")
            coords.append(project(name, tri, n, low, span))
    if detail == "view":
        add_grip(mesh, coords, hands)
    result = mesh.finish(detail)
    result.pop("rifle_bounds")
    result["anchors"] = dict(
        muzzle=list(anchors.MUZZLE),
        rear_sight=list(anchors.REAR_SIGHT),
        front_sight=list(anchors.FRONT_SIGHT),
        grip=list(anchors.GRIP),
        support=[62.0, 0.0, -2.0],
    )
    result["uvs"] = np.array(coords)
    assert np.min(coords) > 0 and np.max(coords) < 1
    return result


def texture(gun):
    image = paint()
    heavy = gun == "m60"
    for key in ("Upper", "Handguard", "Handle", "Magazine", "Dial", "Latch", "Lower"):
        x, y, w, h = TILES[key]
        tile = Image.new("RGB", (w, h))
        d = ImageDraw.Draw(tile)
        for j in range(h):
            d.line((0, j, w, j), ink(round(59 - 16 * j / h)))

        def rivet(a, b):
            for offset, r, color in [(1, 4, 76), (0, 4, 18), (0, 3, 45)]:
                d.ellipse((a - r, b - r + offset, a + r, b + r + offset), ink(color))
            d.line((a - 2, b + 1, a + 2, b - 1), ink(17))

        def star(a, b, rx, ry):
            for yoff, value in [(2, 14), (0, 96)]:
                d.polygon(
                    [
                        (
                            a + rx * r * math.sin(i * math.pi / 5),
                            b - ry * r * math.cos(i * math.pi / 5) + yoff,
                        )
                        for i, r in enumerate([1, 0.46] * 5)
                    ],
                    ink(value),
                )

        if key == "Upper":
            d.rounded_rectangle((21, 6, 107, 27), 4, ink(76))
            d.rounded_rectangle((21, 5, 107, 25), 4, ink(22))
            for j in (9, 14, 19):
                d.line((28, j, 45, j), ink(62), 2)
                d.line((81, j, 99, j), ink(62), 2)
            star(63, 15, 12, 9)
            rivet(12, 16)
            rivet(116, 16)
        elif key == "Lower":
            d.rounded_rectangle((39, 8, 107, 24), 3, ink(87))
            d.rounded_rectangle((39, 7, 107, 22), 3, ink(16))
            d.rectangle((42, 9, 69, 19), ink(39))
            for i in range(49, 68, 5):
                d.line((i, 9, i - 3, 18), ink(79), 2)
            d.line((11, 15, 30, 15), ink(20), 4)
            rivet(12, 15)
            rivet(116, 15)
        elif key == "Handle" and heavy:
            # Wide fold-over cover with raised rails and the star on top.
            for j in (6, 40):
                d.line((0, j, w, j), ink(17), 3)
                d.line((0, j + 2, w, j + 2), ink(88), 2)
            star(58, 23, 10, 14)
            for i in range(80, 109, 7):
                d.line((i, 12, i, 33), ink(21), 4)
                d.line((i + 3, 12, i + 3, 33), ink(71), 2)
        elif key == "Handle":
            # Each tick is perpendicular to the knurled focusing ring.
            d.rectangle((0, 0, w, h), ink(38))
            for i in (4, 19, 42, 92, 106, 121):
                d.line((i, 0, i, h), ink(16), 4)
                d.line((i + 2, 0, i + 2, h), ink(85), 2)
            for j in range(0, h, 5):
                d.line((6, j, 16, j), ink(74), 2)
                d.line((95, j, 103, j), ink(86), 2)
            d.rounded_rectangle((48, 12, 86, 35), 4, ink(19), ink(75))
            for j in (15, 20, 25):
                d.line((55, j, 66, j + 6, 78, j), ink(83), 2)
        elif key == "Dial" and heavy:
            # Linked rounds stretch across the top and over the outer fold.
            for j in range(0, h, 8):
                d.rectangle((0, j, w, j + 7), ink(13))
                d.rounded_rectangle((2, j, 30, j + 5), 2, ink(70))
                d.line((3, j + 2, 30, j + 2), ink(97), 2)
                d.rectangle((10, j, 14, j + 6), ink(29))
                d.line((5, j, 5, j + 5), ink(32))
        elif key == "Dial":
            for i in range(16):
                a = math.pi * i / 8
                d.line(
                    [(17.5 + r * math.cos(a), 17.5 + r * math.sin(a)) for r in (10, 16)], ink(24), 2
                )
            star(18, 17, 9, 8)
        elif key == "Magazine":
            d.rounded_rectangle((4, 8, 51, 81), 5, ink(29), ink(72), 2)
            for i in range(9, 48, 7):
                d.line((i, 19, i, 70), ink(16), 4)
                d.line((i + 2, 19, i + 2, 70), ink(52), 2)
            if heavy:
                d.rounded_rectangle((17, 24, 38, 65), 4, ink(51), ink(78))
                star(28, 44, 9, 17)
        elif key == "Handguard":
            for i in range(12, 120, 12):
                d.rounded_rectangle((i - 5, 7, i + 2, 15), 2, ink(11))
                d.line((i - 4, 16, i + 2, 16), ink(89), 2)
                lean = 3 if heavy else 8
                d.line((i, 20, i - lean, 36), ink(21), 5)
                d.line((i + 4, 20, i + 4 - lean, 36), ink(75), 2)
            for i in (2, 122):
                d.rectangle((i, 0, i + 4, h), ink(26))
        elif key == "Latch":
            d.rectangle((0, 0, w, h), ink(30))
            for i in range(6, 122, 8):
                d.line((i, 3, i, 14), ink(72), 3)
                d.line((i + 2, 3, i + 2, 14), ink(13), 2)
        image.paste(tile, (x, y))
    stream = io.BytesIO()
    image.save(stream, "PNG")
    return stream.getvalue()


def project(name, p, n, low, span):
    u, v, z = ((p - low) / span).T
    nx, ny, nz = n
    a, b = u, 1 - z
    key = None
    if name == "receiver":
        if abs(ny) > 0.99:
            key = "Upper" if ny > 0 else "Lower"
        elif nx < -0.99:
            key, a = "Badge", 1 - v
    elif name == "feed_belt":
        if nx < -0.99:
            key, a = "Latch", v
        elif nz > 0:
            key, b = "Dial", np.where(v < 0.5, 0.03, np.where(z > 0.75, 0.4, 1))
    elif name == "feed_cover":
        if nz > 0.99:
            key, b = "Handle", v
        elif abs(ny) > 0.99:
            key = "Latch"
    elif name == "handguard":
        if abs(ny) > 0.92:
            key = "Handguard"
        elif nz > 0.95:
            key, b = "Latch", v
    elif name in ("stock", "grip", "magazine", "ammo_box") and abs(ny) > 0.99:
        key = "Magazine" if name == "ammo_box" else name.capitalize()
    elif name == "ammo_box" and nx < -0.95:
        key, a = "Badge", 1 - v
    elif name == "scope":
        radial = p[:, 1:].mean(axis=0) - (0, 12)
        if abs(nx) > 0.99:
            key = "rim"
        elif radial @ n[1:] > 0:
            key = "Handle"
        else:
            key = "shade"
    elif name == "scope_turret" and nz > 0.99:
        key, b = "Dial", v
    elif name in ("muzzle_brake", "flash_hider"):
        if nx > 0.99 and name == "flash_hider":
            key, a = "Bore", v
        elif abs(nx) > 0.99:
            key = "rim" if u.mean() > 0.9 else "shade"
        elif np.dot(n[1:], p[:, 1:].mean(0) - low[1:] - span[1:] / 2) > 0:
            key = "Tip"
            b = ((p - p.mean(0)) @ np.array([0.0, -nz, ny]) > 0).astype(float)
    elif name in ("rear_sight", "front_sight") and nx < -0.99:
        key, a = ("Notch" if name == "rear_sight" else "Post"), 1 - v
    if key is None:
        key = "olive" if nz > 0.45 else "shade"
        if name in (
            "stock",
            "receiver",
            "handguard",
            "guard",
            "feed_cover",
            "gas_tube",
            "bolt_handle",
            "scope_turret",
        ):
            key = "rim" if nz > 0.35 else "olive" if nz < -0.35 else "shell"
    if key in ("shade", "olive", "rim", "shell"):
        a = b = np.full(3, 0.5)
    x, y, w, h = TILES[key]
    return np.column_stack((x + 2.5 + a * (w - 5), y + 2.5 + b * (h - 5))) / 256
