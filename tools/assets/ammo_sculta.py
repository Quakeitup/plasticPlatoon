"""Seven Sculta pickup assemblies with MD2-ready normals and painted UVs."""

import hashlib
import json
from pathlib import Path

import numpy as np

from ammo_geometry import KINDS, LABELS
from ammo_finish import project, ROUNDS
from m16_geometry import Mesh
from sculta_mesh import read_parts, scene

SOURCE = Path(__file__).resolve().parent / "sources/ammo"
FILES = ("common.sculta", *(kind + ext for kind in KINDS for ext in (".sculta", ".glb")))
DEPENDENCIES = (
    "ammo_sculta.py",
    "ammo_finish.py",
    "sculta_mesh.py",
    "flamethrower_finish.py",
    "m16_finish.py",
    *("sources/ammo/" + name for name in (*FILES, "exports.json")),
)


def hashes():
    return {name: hashlib.sha256((SOURCE / name).read_bytes()).hexdigest() for name in FILES}


def export():
    out = SOURCE.parents[3] / "build/ammo-export"
    out.mkdir(exist_ok=True, parents=True)
    common = (SOURCE / "common.sculta").read_text()
    for kind in KINDS:
        name = kind + ".sculta"
        list(scene(common + (SOURCE / name).read_text(), out / name))
    for kind in KINDS:
        name = kind + ".glb"
        (SOURCE / name).write_bytes((out / name).read_bytes())
    (SOURCE / "exports.json").write_text(json.dumps(hashes(), indent=2) + "\n")


def build_ammo(kind):
    if kind not in KINDS:
        raise ValueError(kind)
    if hashes() != json.loads((SOURCE / "exports.json").read_text()):
        raise ValueError("Stale ammo GLBs. Rebuild with build_ammo.py --export-sculta")
    mesh = Mesh()
    for name, points, faces in read_parts(SOURCE / (kind + ".glb")):
        mesh.part(name)
        low = points.min(0)
        span = np.ptp(points, axis=0)
        for tri in points[faces]:
            a, b, c = tri
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            # Round bodies share normals around the sides, split caps shade flat.
            if name.startswith(ROUNDS):
                group = "cap" if abs(n[2]) > 0.999 else "side"
            elif name.startswith(
                (
                    "latch_",
                    "carry_handle",
                    "rocket_fin_",
                    "tank_valve_",
                    "pull_ring",
                    "safety_lever",
                    "tank_manifold",
                )
            ):
                # Share narrow edge highlights around molded trim.
                axis = (
                    1
                    if name
                    in ("carry_handle", "pull_ring", "safety_lever", "rocket_fin_0", "rocket_fin_2")
                    else 0
                )
                group = "face" if abs(n[axis]) > 0.999 else "trim"
            else:
                group = tuple(np.rint(n * 2).astype(int))
            material, uv = project(kind, name, tri, n, low, span)
            mesh.poly(tri, material=material, uv=uv, group=group)
    result = mesh.finish("pickup")
    result.pop("rifle_bounds")
    result.update(kind=kind, label=LABELS[kind], anchors={})
    return result
