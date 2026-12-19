"""Approved Sculta rifle and posed hands. GLBs are checked conversion inputs."""

import hashlib
import json
import math
from pathlib import Path

import numpy as np

from m16_geometry import Mesh, add_hands
from m16_finish import project
from sculta_mesh import read_parts, scene

BASE = Path(__file__).resolve().parent
HERE = BASE / "sources/m16-trial"
INPUTS = ("world.sculta", "view.sculta", "hands.sculta")
DEPENDENCIES = (
    "sculta_mesh.py",
    "m16_sculta.py",
    "m16_finish.py",
    *("sources/m16-trial/" + name for name in (*INPUTS, "world.glb", "view.glb", "hands.glb")),
)


def export():
    """Run only when reauthoring. Distribution and verification need no Sculta."""
    dest = BASE.parents[1] / "build/m16-export"
    dest.mkdir(parents=True, exist_ok=True)
    world, view, hands = [(HERE / f).read_text() for f in INPUTS]
    for name, source in (("world", world), ("view", world + view), ("hands", hands)):
        list(scene(source, dest / (name + ".sculta")))
        (HERE / (name + ".glb")).write_bytes((dest / (name + ".glb")).read_bytes())
    (HERE / "exports.json").write_text(json.dumps(export_hashes(), indent=2) + "\n")


def export_hashes():
    return {
        p.name: hashlib.sha256(p.read_bytes()).hexdigest()
        for p in (BASE / f for f in DEPENDENCIES if f.endswith((".glb", ".sculta")))
    }


def build_m16(detail="world"):
    if detail not in ("view", "world"):
        raise ValueError(detail)
    if export_hashes() != json.loads((HERE / "exports.json").read_text()):
        raise ValueError("Stale M16 GLBs. Rebuild with build_m16.py --export-sculta")
    mesh = Mesh()
    coords = []
    add_rifle(mesh, coords, read_parts(HERE / (detail + ".glb")))
    if detail == "view":
        add_grip(mesh, coords, read_parts(HERE / "hands.glb"))
    result = mesh.finish(detail)
    result["uvs"] = np.asarray(coords)
    if not np.isfinite(coords).all() or np.min(coords) <= 0 or np.max(coords) >= 1:
        raise ValueError("Invalid M16 atlas coordinates")
    result["rifle_bounds"] = [[0, -3.68, -20.1], [100, 3.68, 9.32 if detail == "view" else 8.66]]
    return result


def add_rifle(mesh, coords, parts):
    for name, points, faces in parts:
        mesh.part({"Handguard": "handguard", "Tip": "flash_hider"}.get(name, name))
        low = points.min(0)
        span = np.ptp(points, axis=0)
        axis = (
            0
            if name in ("Notch", "Hood", "Barrel", "Tip", "Ferrule", "Handguard", "Stock", "Pad", "Upper")
            else 1
        )
        for triangle in points[faces]:
            a, b, c = triangle
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            # Preserve broad side planes. Share normals around narrow edges.
            cap = abs(n[axis]) > 0.999 and name not in (
                "Trigger",
                "Bow",
                "Post",
                "Pad",
                "Ferrule",
                "Rear",
                "Latch",
                "Catch",
            )
            mesh.poly(triangle, group="face" if cap else "edge")
            coords.append(project(name, triangle, n, low, span))


def hand_uv(name, points):
    low, span = points.min(0), np.ptp(points, axis=0)
    u, v, h = ((points - low) / span).T
    if name.endswith("Sleeve"):
        a = math.radians(25 if name == "LeftSleeve" else 41)
        axis = points @ np.array([math.cos(a), 0, math.sin(a)])
        # Ring coordinates remain distinct after the GLB float32 conversion.
        rings = np.searchsorted(
            np.flatnonzero(np.diff(np.sort(axis)) > 0.25) + 1, np.argsort(np.argsort(axis)), side="right"
        )
        along = np.array([4, 32, 68, 79, 104, 111, 124])[rings]
        return along, rings
    if name == "RightFingers":
        return np.column_stack((195 + 57 * u, 131 + 57 * (1 - h)))
    return np.column_stack((131 + 57 * u, 131 + 57 * (1 - h)))


def add_grip(mesh, coords, parts, *, match_bounds=True):
    # Match the previous MD2 compression bounds exactly. Only the elbow ends
    # change, leaving the actual grip and all sight coordinates untouched.
    old = Mesh()
    add_hands(old)
    previous = np.array(old.vertices)
    for name, p, faces in parts:
        mesh.part(("arm_" if name.endswith("Sleeve") else "hand_") + name)
        uv = hand_uv(name, p)
        sleeve = name.endswith("Sleeve")
        if sleeve:
            along, rings = uv
            left = name == "LeftSleeve"
            direction = 1 if left else -1
            outer = rings < 2
            if match_bounds:
                p[outer, 1] *= (direction * previous[:, 1]).max() / (direction * p[:, 1]).max()
            if match_bounds and not left:
                p[rings == 0, 2] += previous[:, 2].min() - p[:, 2].min()
            # Center the angular unwrap on the exposed outer side of each cuff.
            angle = np.empty(len(p))
            for ring in range(7):
                ids = rings == ring
                center = np.unique(p[ids], axis=0).mean(0)
                _, dy, dz = (p[ids] - center).T
                angle[ids] = np.arctan2(direction * dy, dz) / math.tau
        for face in faces:
            if sleeve:
                a = angle[face].copy()
                if np.ptp(a) > 0.5:
                    a[a < 0] += 1
                st = np.column_stack((along[face], 159 + 55 * a))
            else:
                st = uv[face]
            mesh.poly(p[face])
            coords.append(st / 256)
