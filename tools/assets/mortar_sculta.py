"""M-8 Sculta importer, paint and projections in the mortar's local coordinates."""

import hashlib
import io
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from m16_finish import TILES, ink, paint
from m16_geometry import Mesh
from m16_sculta import add_grip
from mortar_geometry import MUZZLE, REAR_SIGHT, FRONT_SIGHT, GRIP, PICKUP_ROTATION, deployed_point
from sculta_mesh import read_parts, scene

SOURCE = Path(__file__).resolve().parent / "sources/mortar"
HANDS = "../m16-trial/hands.sculta"
CORE = {
    "Tube": "mortar_tube",
    "Housing": "receiver",
    "Grip": "grip",
    "Mount": "bipod_mount",
    "Rear": "rear_sight",
    "Front": "front_sight",
    "Guard": "trigger_guard",
    "FinA": "rear_sight_left",
    "FinB": "rear_sight_right",
}
SUPPORT = {
    "Plate": "baseplate",
    "Joint": "baseplate_hinge",
    "Port": "bipod_left",
    "Starboard": "bipod_right",
    "LeftPad": "bipod_foot_left",
    "RightPad": "bipod_foot_right",
    "Brace": "bipod_crossbrace",
}
FILES = (
    "core.sculta",
    "world.sculta",
    "pickup.sculta",
    "view.sculta",
    "support.sculta",
    "world.glb",
    "pickup.glb",
    "view.glb",
)


def hashes():
    return {f: hashlib.sha256((SOURCE / f).read_bytes()).hexdigest() for f in (*FILES, HANDS)}


def export():
    out = SOURCE.parents[3] / "build/mortar-export"
    out.mkdir(exist_ok=True, parents=True)
    for kind in ("world", "pickup", "view"):
        config = "pickup.sculta" if kind == "pickup" else "world.sculta"
        names = [config, "core.sculta", "support.sculta"]
        if kind == "view":
            names.extend((HANDS, "view.sculta"))
        list(scene("".join((SOURCE / f).read_text() for f in names), out / f"{kind}.sculta"))
    for filename in ("world.glb", "pickup.glb", "view.glb"):
        (SOURCE / filename).write_bytes((out / filename).read_bytes())
    (SOURCE / "exports.json").write_text(json.dumps(hashes(), indent=2) + "\n")


def star(draw, x, y, radius, tone):
    points = []
    for i in range(10):
        r = radius * (0.46 if i % 2 else 1)
        a = math.pi * i / 5
        points.append((round(x + r * math.sin(a)), round(y - r * math.cos(a))))
    draw.polygon(points, ink(tone))


def texture_bytes():
    image = paint()
    d = ImageDraw.Draw(image)
    # The seamless tube unwrap runs from the bottom across both sides and crown.
    for y in range(128):
        v = 52 + round(10 * math.cos((y - 64) * math.pi / 61))
        d.line((0, y, 255, y), ink(v))
    for x, width in [(0, 15), (49, 6), (139, 10), (205, 15), (242, 14)]:
        d.rectangle((x, 0, x + width, 127), ink(21))
        d.rectangle((x + 2, 0, x + width - 2, 127), ink(38))
        d.line((x + 3, 0, x + 3, 127), ink(71), 2)
    for y in range(4, 122, 10):
        d.polygon([(222, y + 5), (227, y), (240, y), (235, y + 5)], ink(26))
        d.line((223, y + 6, 235, y + 6), ink(85))
    for y in (33, 95):
        d.ellipse((19, y - 14, 47, y + 14), ink(28), ink(93), 2)
        star(d, 33, y, 11, 105)
        for delta in (-12, 12):
            d.line((60, y + delta, 132, y + delta), ink(28), 2)
            d.line((60, y + delta + 2, 132, y + delta + 2), ink(76))
        for x in range(99, 135, 7):
            d.line((x - 4, y + 7, x + 2, y - 7), ink(77), 4)
            d.line((x - 4, y + 6, x + 2, y - 8), ink(29), 3)
        for j in (-5, 5):
            d.rounded_rectangle((153, y + j - 2, 200, y + j + 3), 2, ink(79))
            d.rounded_rectangle((153, y + j - 3, 200, y + j + 1), 2, ink(20))
        d.rounded_rectangle((59, y - 9, 90, y + 9), 3, ink(26))
        for col, rows in enumerate(("10001", "11011", "10101", "10001", "10001")):
            for bit, flag in enumerate(rows):
                if flag == "1":
                    d.rectangle(
                        (62 + bit * 2, y - 5 + col * 2, 63 + bit * 2, y - 4 + col * 2), ink(93)
                    )
        d.line((74, y, 77, y), ink(93), 2)
        for k in (-5, -1):
            d.rectangle((80, y + k, 86, y + k + 5), outline=ink(93), width=2)
    image.paste(image.crop((59, 24, 91, 43)).transpose(Image.Transpose.ROTATE_180), (59, 24))
    # Graduations and chevrons read from the rear at the raised hip angle.
    d.rounded_rectangle((63, 55, 132, 73), 4, ink(24), ink(80))
    d.line((68, 64, 126, 64), ink(62))
    for x in range(68, 129, 6):
        length = 5 if (x - 68) % 12 == 0 else 2
        d.line((x, 64 - length, x, 64 + length), ink(94), 2)
    for x in (157, 172, 187):
        d.line((x, 55, x + 8, 64, x, 73), ink(25), 6)
        d.line((x, 55, x + 8, 64, x, 73), ink(95), 3)
    # Circular relief on the carried plate and on the deployed foot.
    d.rectangle((0, 192, 177, 255), ink(34))
    for radius, value in ((31, 70), (29, 18), (26, 49), (19, 32), (11, 69), (9, 24)):
        d.ellipse((32 - radius, 224 - radius, 32 + radius, 224 + radius), ink(value))
    for i in range(8):
        a = math.pi * i / 4

        def rim(r):
            return round(32 + r * math.cos(a)), round(224 + r * math.sin(a))

        d.line((*rim(12), *rim(26)), ink(20), 4)
        d.line((*rim(12), *rim(26)), ink(67), 2)
    star(d, 32, 224, 8, 99)
    for y in range(192, 256):
        d.line((66, y, 127, y), ink(50 if y % 14 < 9 else 20))
    d.rectangle((69, 202, 124, 212), ink(86))
    d.rectangle((69, 234, 124, 239), ink(81))
    d.rectangle((128, 192, 177, 255), ink(12))
    out = io.BytesIO()
    image.save(out, format="PNG", compress_level=9)
    return out.getvalue()


def project(name, tri, n, lo, size, deployed):
    x, y, z = tri.T
    u, v, h = ((tri - lo) / np.maximum(size, 1e-6)).T
    tile = "olive" if n[2] > -0.4 else "shade"
    s = t = np.full(3, 0.5)
    group = "cap" if abs(n[1]) > 0.995 else "side"
    if name == "Tube":
        radius = np.hypot(y, z - 2.8)
        if radius.max() < 3.52:
            return np.tile((150 / 256, 220 / 256), (3, 1)), "bore"
        if abs(n[0]) > 0.99:
            group = "rim"
            tile = "glint" if n[0] > 0 else "olive"
        else:
            t = 0.5 - np.arctan2(y, z - 2.8) / math.tau
            if np.ptp(t) > 0.5:
                t[t < 0.5] += 1
            return np.column_stack((2.5 + 251 * (x - 18) / 68, 2.5 + 123 * t)) / 256, "tube"
    elif name == "Plate":
        if abs(n[2 if deployed else 0]) > 0.99:
            return np.column_stack(
                (3 + 58 * (u if deployed else v), 195 + 58 * (1 - v if deployed else 1 - h))
            ) / 256, "disc"
    elif name in ("Port", "Starboard"):
        return np.column_stack((70 + 52 * v, 195 + 57 * h)) / 256, "leg"
    elif name in ("Grip", "Housing", "Mount") and abs(n[1]) > 0.99:
        return np.column_stack((70 + 52 * (1 - h), 195 + 57 * u)) / 256, "panel"
    elif name in ("LeftPad", "RightPad", "Brace", "Guard", "Joint"):
        tile = "shade"
    elif name in ("Front", "FinA", "FinB", "Rear"):
        tile = "glint" if n[0] < -0.5 else "shade"
    x0, y0, w, height = TILES[tile]
    return np.column_stack((x0 + 2.5 + s * (w - 5), y0 + 2.5 + t * (height - 5))) / 256, group


def build_mortar(detail):
    if hashes() != json.loads((SOURCE / "exports.json").read_text()):
        raise ValueError("Re-export the mortar with --export-sculta")
    deployed = detail == "pickup"
    mesh = Mesh()
    uv = []
    parts = {name: (p, f) for name, p, f in read_parts(SOURCE / f"{detail}.glb")}
    for name, label in {**CORE, **SUPPORT}.items():
        if name not in parts:
            continue
        points, faces = parts.pop(name)
        mesh.part("baseplate_socket" if deployed and name == "Joint" else label)
        local = (
            (points - [0, 0, 4]) @ PICKUP_ROTATION.T + [18, 0, 2.8]
            if deployed and name in CORE
            else points
        )
        lo, size = local.min(axis=0), np.ptp(local, axis=0)
        for face in faces:
            a, b, c = tri = local[face]
            n = np.cross(b - a, c - a)
            coords, group = project(name, tri, n / np.linalg.norm(n), lo, size, deployed)
            mesh.poly(points[face], "bore" if group == "bore" else "plastic", group=group)
            uv.append(coords)
    if parts:
        add_grip(mesh, uv, [(name, *pair) for name, pair in parts.items()], match_bounds=True)
    result = mesh.finish(detail)
    result["atlas_uvs"] = np.array(uv)
    anchors = dict(
        muzzle=MUZZLE,
        rear_sight=REAR_SIGHT,
        front_sight=FRONT_SIGHT,
        grip=GRIP,
        support=(62.0, 0.0, -2.0),
    )
    result["anchors"] = {
        k: deployed_point(v).tolist() if deployed else list(v) for k, v in anchors.items()
    }
    return result
