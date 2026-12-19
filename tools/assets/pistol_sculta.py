"""Convert the checked P-7 Sculta scenes to the shared MD2 mesh format."""

import hashlib
import json
from pathlib import Path

import numpy as np

from m16_geometry import Mesh
from m16_sculta import add_grip
from pistol_finish import project
from pistol_geometry import GRIP, FRONT_SIGHT, REAR_SIGHT, MUZZLE
from sculta_mesh import read_parts, scene

BASE = Path(__file__).resolve().parent
HERE = BASE / "sources/pistol-trial"
INPUTS = ("world.sculta", "view.sculta", "hand.sculta", "world.glb", "view.glb")
DEPENDENCIES = (
    "pistol_sculta.py",
    "pistol_finish.py",
    "sculta_mesh.py",
    "m16_sculta.py",
    "m16_finish.py",
    *("sources/pistol-trial/" + name for name in (*INPUTS, "exports.json")),
)
HANDS = {"RightSleeve", "Thumb", "Palm", "Index", "Little", "Ring", "Middle"}


def hashes():
    return {name: hashlib.sha256((HERE / name).read_bytes()).hexdigest() for name in INPUTS}


def source(detail):
    if detail not in ("world", "view"):
        raise ValueError(detail)
    return "".join((HERE / name).read_text() for name in INPUTS[: 3 if detail == "view" else 1])


def export():
    out = BASE.parents[1] / "build/pistol-export"
    out.mkdir(exist_ok=True, parents=True)
    for detail in ("world", "view"):
        list(scene(source(detail), out / f"{detail}.sculta"))
        (HERE / f"{detail}.glb").write_bytes((out / f"{detail}.glb").read_bytes())
    (HERE / "exports.json").write_text(json.dumps(hashes(), indent=2) + "\n")


def build_pistol(detail):
    if detail not in ("world", "view"):
        raise ValueError(detail)
    if hashes() != json.loads((HERE / "exports.json").read_text()):
        raise ValueError("Stale pistol GLBs. Run build_pistol.py --export-sculta")
    return convert(detail, read_parts(HERE / f"{detail}.glb"))


def convert(detail, parts):
    mesh = Mesh()
    coords = []
    for name, points, faces in parts:
        if name in HANDS:
            add_grip(mesh, coords, [(name, points, faces)], match_bounds=False)
            mesh.parts[-1]["name"] = (
                "arm_right" if name == "RightSleeve" else "hand_right_" + name.lower()
            )
            continue
        mesh.part(
            {"Bow": "trigger_guard", "Notch": "rear_sight", "Post": "front_sight"}.get(name, name.lower())
        )
        lo, span = points.min(0), np.ptp(points, axis=0)
        for tri in points[faces]:
            a, b, c = tri
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            axis = 0 if name in ("Slide", "Notch", "Rear", "Post", "Plate", "Tip") else 1
            mesh.poly(
                tri,
                group="cap"
                if abs(n[axis]) > 0.999 and name not in ("Trigger", "Heel", "Catch", "Rear")
                else "sides",
            )
            coords.append(project(name, tri, n, lo, span))
    result = mesh.finish(detail)
    uv = np.array(coords)
    assert np.isfinite(uv).all() and uv.min() >= 0 and uv.max() <= 1
    result["uvs"] = uv
    result["anchors"] = dict(
        muzzle=list(MUZZLE), grip=list(GRIP), rear_sight=list(REAR_SIGHT), front_sight=list(FRONT_SIGHT)
    )
    result.pop("rifle_bounds")
    return result
