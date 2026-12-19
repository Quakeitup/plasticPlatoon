#!/usr/bin/env python3
"""Build the articulated gloves and hand-sized props for VR controllers.

Run with --write to regenerate the MD2s or --verify to check the shipped files.
The controller grip is the origin. X points forward, Y left and Z up, with
32 units per metre. Frame 0 is relaxed and frame 1 is a tight grip.
"""
from __future__ import annotations

import argparse
import math
from pathlib import Path

import numpy as np

from ammo_geometry import atlas_uvs as ammo_uvs, build_ammo
from build_m16 import encode_md2
from flamethrower_geometry import GRIP
from flamethrower_sculta import build_flamethrower
from m16_geometry import Mesh
from md2_assets import MD2, normal_table

BASE = Path(__file__).resolve().parents[2] / "baseq2"
SKIN = "models/weapons/v_machn/skin.png"


def sleeve(mesh):
    """A flattened wrist, a rolled rim and a raised star on the cuff."""
    def section(x, y, z, width, height, exponent=1):
        # Flatten the knuckle sections to meet all four fingers.
        def curve(v):
            return math.copysign(abs(v) ** exponent, v)
        return [(x, y + width * curve(math.cos(i * math.tau / 12)),
                 z + height * curve(math.sin(i * math.tau / 12))) for i in range(12)]

    mesh.loft("cuff", [section(x, -.34, -.12, ry, rz) for x, ry, rz in (
        (-3.34, .81, 1.00), (-3.25, .97, 1.14),
        (-2.40, .94, 1.10), (-2.30, .84, 1.00))], "cuff")
    mesh.loft("rim", [section(x, -.34, -.12, ry, rz) for x, ry, rz in (
        (-2.50, .92, 1.09), (-2.45, .99, 1.15),
        (-2.34, .99, 1.15), (-2.24, .86, 1.01))], "plastic")
    mesh.loft("palm", [section(*row) for row in (
        (-2.54, -.34, -.12, .82, .96), (-2.04, -.35, -.11, .80, .96),
        (-1.52, -.40, -.06, .88, 1.16, .92), (-.74, -.61, -.02, .83, 1.37, .74),
        (-.08, -.79,  .01, .67, 1.40, .61), ( .40, -.88,  .07, .51, 1.33, .67),
        ( .67, -.91,  .16, .30, 1.05, .76))])

    # Low relief, tucked into the curved cuff. The star points forward.
    mesh.part("star")
    points = []
    for i in range(10):
        angle, radius = i * math.pi / 5, .32 if i % 2 == 0 else .155
        y = radius * math.sin(angle)
        points.append((-2.91 + radius * math.cos(angle), -.34 + y, 1.06 - .32 * abs(y)))
    for a, b in zip(points, points[1:] + points[:1]):
        mesh.poly([(-2.91, -.34, 1.13), a, b], "edge", group="top")
        mesh.poly([a, (*a[:2], .86), (*b[:2], .86), b], "plastic")


def digit(mesh, name, joints, radii, up=(0, 0, 1)):
    """A gently flattened, continuous fingertip loft with rounded knuckles."""
    points = np.asarray(joints)
    tip = points[-1] - points[-2]
    points = np.vstack([points, points[-1] + .10 * tip / np.linalg.norm(tip)])
    radii = [*radii, .10]
    loops = []
    for i, (center, radius) in enumerate(zip(points, radii, strict=True)):
        axis = points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]
        axis /= np.linalg.norm(axis)
        u = np.cross(axis, up)
        u /= np.linalg.norm(u)
        v = np.cross(axis, u)
        loops.append([center + radius * (u * math.cos(a) + .90 * v * math.sin(a))
                      for a in np.arange(8) * math.tau / 8])
    mesh.loft(name, loops)


def glove(closed):
    mesh = Mesh()
    sleeve(mesh)
    # Knuckle height, reach, thickness and fraction of the relaxed curl.
    # The little finger wraps more tightly even when the grip is released.
    for name, z, reach, size, opening in (
            ("index",   1.02, .98, 1.00, 1.00),
            ("middle",   .34, 1.05, 1.05, .74),
            ("ring",    -.34, .98, 1.00, .52),
            ("little",  -.96, .80, .90, .38)):
        path = np.array([(-.30, -.89), (.41, -.98), (.90, -.76), (1.20, -.37),
                         (1.29, .13), (1.05, .60), (.60, .78), (.32, .70)])
        if not closed:
            path += opening * np.array([(0, 0), (0, 0), (.04, -.09), (.20, -.24),
                                        (.56, -.47), (1.04, -.51), (1.58, -.24),
                                        (1.80, .09)])
        joints = [(x * reach, y, z * h) for (x, y), h in
                  zip(path, (.94, 1, 1, 1, .99, .97, .94, .91))]
        digit(mesh, name, joints, size * np.array([.36, .45, .42, .40, .41, .38, .35, .25]))

    # The thumb sweeps across the palm and settles over the curled index.
    tip = ([(.28, 1.12, 1.08), (.73, 1.19, .80), (.90, 1.15, .55)] if closed else
           [(.18, 1.16, 1.32), (.64, 1.28, 1.44), (.91, 1.28, 1.39)])
    digit(mesh, "thumb", [(-1.94, -.20, -.03), (-1.37, .17, .26),
                          (-.86, .54, .79), (-.36, .86, 1.05), *tip],
          [.50, .76, .65, .49, .43, .37, .25], up=(0, 1, 0))
    return mesh.finish("vr")


def models():
    poses = [glove(False), glove(True)]
    if poses[0]["faces"] != poses[1]["faces"]:
        raise ValueError("Grip motion changed glove topology")
    positions = np.array([pose["vertices"] for pose in poses])
    normals = np.array([pose["normals"] for pose in poses])
    # VR shares the first-person M16 pigment override. Use the smooth palm
    # swatch and plain plastic strips so no rifle graphics land on a glove.
    faces = np.array(poses[0]["faces"])
    from m16_finish import TILES
    swatches = {"hand": (128, 128, 64, 64), "plastic": TILES["shell"],
                "cuff": TILES["shade"], "edge": TILES["glint"]}
    rects = np.asarray([swatches[key] for key in poses[0]["materials"]])[:, None, :]
    uvs = (rects[:, :, :2] + 2.5 + np.asarray(poses[0]["uvs"]) * (rects[:, :, 2:] - 5)) / 256
    for hand, scale, winding in (("r", (1, 1, 1), [0, 1, 2]), ("l", (1, -1, 1), [0, 2, 1])):
        data, _ = encode_md2(positions * scale, normals * scale, faces[:, winding],
                             uvs[:, winding], [SKIN], ["relaxed", "grip"])
        yield BASE / "models/vr" / f"hand_{hand}.md2", data

    # The player version includes a backpack and hose which must not rotate
    # around the wrist. Reuse just the wand at the soldier's authored scale.
    wand = build_flamethrower("world")
    grenade = build_ammo("grenades")
    for name, mesh, pivot, scale, uvs, skin in (
        ("wand", wand, GRIP, .30, wand["uvs"], "models/weapons/v_hyperb/skin.png"),
        ("grenade", grenade, (0, 0, -7.5), .28, ammo_uvs(grenade),
         "models/items/ammo/grenades/medium/skin.png"),
    ):
        points = (np.asarray(mesh["vertices"]) - pivot) * scale
        data, _ = encode_md2(points[None], np.asarray(mesh["normals"])[None],
                             mesh["faces"], uvs, [skin], ["held"])
        yield BASE / "models/vr" / f"{name}.md2", data


def check_grip(model):
    """Check MD2 winding and the interpolated poses used by the renderer."""
    normals = normal_table()[model.normals]
    faces = model.faces[:, [0, 2, 1]]
    for t in np.linspace(0, 1, 9):
        vertices = (1 - t) * model.positions[0] + t * model.positions[1]
        directions = (1 - t) * normals[0] + t * normals[1]
        a, b, c = vertices[faces].transpose(1, 0, 2)
        area = np.cross(b - a, c - a)
        if np.any(np.sum(area * directions[faces].mean(axis=1), axis=1) <= 0):
            raise ValueError(f"Collapsed or reversed glove face at grip {t}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if not (BASE / SKIN).is_file():
        raise SystemExit(f"Missing VR hand skin {SKIN}")
    for path, data in models():
        if args.write:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit(f"Stale or missing {path}, regenerate with --write")
        model = MD2.read(data)
        if path.name.startswith("hand_"):
            check_grip(model)
        if not all((BASE / skin).is_file() for skin in model.skins):
            raise SystemExit(f"Missing skin for {path}")
        print(f"{path.relative_to(BASE)}  {len(model.faces)} triangles  {len(data)} bytes")


if __name__ == "__main__":
    main()
