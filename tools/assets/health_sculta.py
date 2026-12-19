"""Editable Sculta medical pickups. Scene parts become independent shading islands."""

import hashlib
import json
from pathlib import Path

import numpy as np

from health_geometry import KINDS, LABELS
from m16_geometry import Mesh
from pickup_normals import PickupNormals
from sculta_mesh import read_parts, scene

HERE = Path(__file__).resolve().parent / "sources/health"
INPUTS = ("materials.sculta", *(k + ext for k in KINDS for ext in (".sculta", ".glb")))
DEPENDENCIES = (
    "health_sculta.py",
    "sculta_mesh.py",
    *("sources/health/" + name for name in (*INPUTS, "exports.json")),
)


def hashes():
    return {name: hashlib.sha256((HERE / name).read_bytes()).hexdigest() for name in INPUTS}


def export():
    folder = HERE.parents[3] / "build/health-export"
    folder.mkdir(parents=True, exist_ok=True)
    materials = (HERE / "materials.sculta").read_text()
    for kind in KINDS:
        name = kind + ".sculta"
        list(scene(materials + (HERE / name).read_text(), folder / name))
    for kind in KINDS:
        name = kind + ".glb"
        (HERE / name).write_bytes((folder / name).read_bytes())
    (HERE / "exports.json").write_text(json.dumps(hashes(), indent=2) + "\n")


def project(name, points, normal, low, span):
    """Face-local UVs keep both printed sides upright and free from mirroring."""
    x, y, z = normal
    u, v, h = ((points - low) / span).T
    face = u if y < 0 else 1 - u
    side = v if x > 0 else 1 - v
    if name in ("case_body", "boost_body", "medical_canister", "injector_barrel"):
        if abs(y) > 0.999:
            # The printed panel ends where the corner bevel starts.
            return ("injector" if name == "injector_barrel" else "label"), (face > 0.5), 1 - h
        if abs(x) > 0.999:
            return "roll_end", (side > 0.5), 1 - h
    if name in ("top_rail", "lid_marking", "medical_patch", "case_lid") and z > 0.999:
        return ("label" if name == "medical_patch" else "cross"), u, 1 - v
    if name.startswith("bandage_roll"):
        if abs(x) > 0.999:
            return "roll_end", side, 1 - h
        return "cream", u, np.full(3, 0.5)
    if name.startswith("capsule_"):
        if abs(z) > 0.999:
            return "plastic", u, 1 - v
        return "cream", np.full(3, 0.5), 1 - h
    if name.startswith("latch_") and y < -0.95:
        return "cream", u, 1 - h
    if name == "thumb_pad" and z > 0.999:
        return "plastic", u, 1 - v
    if name == "bundle_strap" and abs(y) > 0.95:
        return "plastic", (face > 0.5), 1 - h
    if (
        name
        in (
            "base_rim",
            "sealed_lid",
            "case_lid",
            "medical_patch",
            "base_rail",
            "top_rail",
            "nozzle",
            "thumb_pad",
            "finger_flange",
        )
        and abs(z) < 0.74
    ):
        return "edge", np.full(3, 0.5), 1 - h
    if name in (
        "carry_handle",
        "plunger_stem",
        "lid_seam",
        "base_rail",
        "base_rim",
        "bundle_strap",
    ):
        material = "dark"
    elif name == "needle":
        material = "cream"
    elif name in ("case_body", "medical_canister", "boost_body", "injector_barrel"):
        material = "plastic"
    else:
        material = "edge"
    return material, np.full(3, 0.05), np.full(3, 0.5)


def build_health(kind):
    if kind not in KINDS:
        raise ValueError(kind)
    if hashes() != json.loads((HERE / "exports.json").read_text()):
        raise ValueError("Stale health GLBs. Run build_health.py --export-sculta.")
    mesh = Mesh()
    for name, points, faces in read_parts(HERE / (kind + ".glb")):
        mesh.part(name)
        low, span = points.min(0), np.ptp(points, axis=0)
        top = points[points[:, 2] == points[:, 2].max()]
        for triangle in points[faces]:
            a, b, c = triangle
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            if n[2] > 0.999 and name in ("medical_patch", "case_lid"):
                base, size = top.min(0), np.ptp(top, axis=0)
                size[2] = span[2]
            else:
                base, size = low, span
            material, u, v = project(name, triangle, n, base, size)
            mesh.poly(triangle, material, uv=np.column_stack((u, v)))
    result = mesh.finish("pickup")
    result.pop("rifle_bounds")
    result.update(kind=kind, label=LABELS[kind], anchors={})
    shading = PickupNormals(result)
    for part in mesh.parts:
        name = part["name"]
        if name.startswith("bandage_roll"):
            shading.rounded_sides(name, axis=0)
        elif name.startswith("capsule_") or name in (
            "nozzle",
            "plunger_stem",
            "thumb_pad",
            "needle",
            "base_rim",
            "sealed_lid",
        ):
            shading.rounded_sides(name)
        elif name in ("injector_barrel", "case_body", "medical_canister", "boost_body"):
            shading.flat(shading.part(name))
            shading.bevel_box(name)
        elif name in ("case_lid", "medical_patch"):
            shading.rounded_sides(name)
        else:
            shading.flat(shading.part(name))
    return shading.finish()
