"""S-12 Sculta import and weighted sleeve animation for the shared pump schedule."""

from functools import lru_cache
import hashlib
import json
from pathlib import Path
import numpy as np

from build_m16 import vertex_normals
from m16_geometry import Mesh
from m16_sculta import add_grip, hand_uv
from sculta_mesh import read_parts, scene
from shotgun_finish import project
from shotgun_geometry import GRIP, FRONT_SIGHT, REAR_SIGHT, MUZZLE, PUMP_TRAVEL

BASE = Path(__file__).resolve().parent
HERE = BASE / "sources/shotgun-trial"
INPUTS = ("world.sculta", "view.sculta", "../m16-trial/hands.sculta", "world.glb", "view.glb")
DEPENDENCIES = (
    "shotgun_sculta.py",
    "shotgun_finish.py",
    "sculta_mesh.py",
    "m16_sculta.py",
    "m16_finish.py",
    "sources/m16-trial/hands.sculta",
    *("sources/shotgun-trial/" + name for name in (*INPUTS, "exports.json") if "/" not in name),
)
MOVING = {"Pump", "LeftBar", "RightBar", "LeftThumb", "LeftPalm", "Little", "Ring", "Middle", "Pointer"}
FIXED_HAND = {"RightSleeve", "RightPalm", "RightFingers", "RightThumb", "Index"}


PARTS = {
    "Bow": "trigger_guard",
    "Bead": "front_sight",
    "Notch": "rear_sight",
    "arm_LeftSleeve": "arm_left",
    "arm_RightSleeve": "arm_right",
    "hand_LeftPalm": "hand_left_palm",
    "hand_LeftThumb": "hand_left_thumb",
    "hand_RightPalm": "hand_right_palm",
    "hand_RightThumb": "hand_right_thumb",
}


def hashes():
    return {name: hashlib.sha256((HERE / name).read_bytes()).hexdigest() for name in INPUTS}


def source(detail):
    if detail not in ("world", "view"):
        raise ValueError(detail)
    return "".join((HERE / name).read_text() for name in INPUTS[: 3 if detail == "view" else 1])


def export():
    out = BASE.parents[1] / "build/shotgun-export"
    out.mkdir(exist_ok=True, parents=True)
    for detail in ("world", "view"):
        list(scene(source(detail), out / f"{detail}.sculta"))
        (HERE / f"{detail}.glb").write_bytes((out / f"{detail}.glb").read_bytes())
    (HERE / "exports.json").write_text(json.dumps(hashes(), indent=2) + "\n")


def convert(detail, parts):
    mesh = Mesh()
    coords = []
    weights = []
    hands = []
    for name, points, faces in parts:
        if name in FIXED_HAND or name in MOVING - {"Pump", "LeftBar", "RightBar"} or name == "LeftSleeve":
            hands.append((name, points, faces))
            continue
        mesh.part(name)
        first = len(mesh.vertices)
        lo, span = points.min(0), np.ptp(points, axis=0)
        for tri in points[faces]:
            a, b, c = tri
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            cap = (
                abs(n[0]) > 0.999
                if name in ("Barrel", "Pump", "Stock", "Receiver", "Notch", "Bead")
                else (name == "Grip" and abs(n[1]) > 0.999)
            )
            mesh.poly(tri, group="face" if cap else "sides")
            coords.append(project(name, tri, n, lo, span))
        weights.extend([float(name in MOVING)] * (len(mesh.vertices) - first))
    if hands:
        add_grip(mesh, coords, hands, match_bounds=False)
    result = mesh.finish(detail)
    v = np.array(mesh.vertices)
    f = np.array(mesh.faces)
    # The elbow stays put. Only the long sleeve section shortens, preserving
    # the shape of the cuff, wrist and fingers through the full stroke.
    for name, _, _ in hands:
        part = next(p for p in mesh.parts if p["name"].endswith("_" + name))
        i = part["first_triangle"]
        ids = np.unique(f[i : i + part["triangle_count"]])
        assert ids[0] == len(weights) and ids[-1] == len(weights) + len(ids) - 1
        if name == "LeftSleeve":
            _, rings = hand_uv(name, v[ids])
            weights.extend(np.array([0.0, 0.12, 1.0, 1.0, 1.0, 1.0, 1.0])[rings])
        else:
            weights.extend([float(name in MOVING)] * len(ids))
    uv = np.asarray(coords)
    assert uv.shape == (len(f), 3, 2) and uv.min() > 0 and uv.max() < 1
    for part in mesh.parts:
        name = part["name"]
        part["name"] = PARTS.get(name, name.lower())
    result.pop("rifle_bounds")
    result.update(vertices=v, faces=f, uvs=uv)
    return result, np.asarray(weights)


def posed(base, pump):
    if not 0 <= pump <= 1:
        raise ValueError(pump)
    mesh, weights = base
    pos = mesh["vertices"].copy()
    pos[:, 0] -= weights * PUMP_TRAVEL * pump
    anchors = dict(
        muzzle=list(MUZZLE),
        rear_sight=list(REAR_SIGHT),
        front_sight=list(FRONT_SIGHT),
        grip=list(GRIP),
        support=[60.1 - PUMP_TRAVEL * pump, 0.0, -2.0],
    )
    return dict(mesh, vertices=pos, normals=vertex_normals(pos, mesh["faces"]), anchors=anchors)


@lru_cache(maxsize=2)
def _checked_mesh(detail, digest):
    # Convert once per GLB, then reuse the same topology for every pose.
    return convert(detail, read_parts(HERE / f"{detail}.glb"))


def build_shotgun(detail="world", pump=0.0):
    if detail not in ("world", "view"):
        raise ValueError(detail)
    verified = hashes()
    if verified != json.loads((HERE / "exports.json").read_text()):
        raise ValueError("Stale S-12 GLBs. Run build_shotgun.py --export-sculta")
    return posed(_checked_mesh(detail, verified[detail + ".glb"]), pump)
