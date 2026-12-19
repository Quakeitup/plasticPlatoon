"""Compile the four editable armor scenes with independent rigid and smooth surfaces."""

import hashlib
import json
from pathlib import Path

import numpy as np

from armor_geometry import KINDS
from armor_finish import project
from m16_geometry import Mesh
from pickup_normals import PickupNormals
from sculta_mesh import read_parts, scene

BASE = Path(__file__).resolve().parent
SOURCE = BASE / "sources/armor"
FILES = tuple(f"{kind}.{ext}" for kind in KINDS for ext in ("sculta", "glb"))
DEPENDENCIES = (
    "armor_sculta.py",
    "armor_finish.py",
    "sculta_mesh.py",
    *(f"sources/armor/{name}" for name in (*FILES, "exports.json")),
)


def hashes():
    return {name: hashlib.sha256((SOURCE / name).read_bytes()).hexdigest() for name in FILES}


def export():
    out = BASE.parents[1] / "build/armor-export"
    out.mkdir(parents=True, exist_ok=True)
    for kind in KINDS:
        name = f"{kind}.sculta"
        list(scene((SOURCE / name).read_text(), out / name))
    for kind in KINDS:
        name = f"{kind}.glb"
        (SOURCE / name).write_bytes((out / name).read_bytes())
    (SOURCE / "exports.json").write_text(json.dumps(hashes(), indent=2) + "\n")


def build_armor(kind):
    if kind not in KINDS:
        raise ValueError(kind)
    if hashes() != json.loads((SOURCE / "exports.json").read_text()):
        raise ValueError("Stale armor GLBs. Run build_armor.py --export-sculta")
    mesh = Mesh()
    for name, points, faces in read_parts(SOURCE / f"{kind}.glb"):
        mesh.part(name)
        low, span = points.min(0), np.ptp(points, axis=0)
        islands = {}
        for tri in points[faces]:
            a, b, c = tri
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            material, uv = project(name, tri, n, low, span)
            islands.setdefault(material, []).append((tri, uv))
        # Adjacent triangles can join a GL strip in a different order.
        # Keep each material contiguous for the decoded face inventory.
        for material, triangles in islands.items():
            for tri, uv in triangles:
                mesh.poly(tri, material=material, uv=uv)
    result = mesh.finish("pickup")
    result.pop("rifle_bounds")
    result.update(anchors={}, kind=kind)
    shading = PickupNormals(result)
    for part in result["parts"]:
        name = part["name"]
        faces = shading.part(name)
        if name.startswith(("Sleeve", "Cuff", "Dome")):
            # Smooth across atlas seams while keeping the annular edge distinct.
            materials = np.array(result["materials"])[faces]
            inside = materials == "lining"
            lip = materials == "edge"
            shading.smooth(faces[~(inside | lip)])
            shading.smooth(faces[inside])
            shading.flat(faces[lip])
        elif name.startswith("Foot"):
            bottom = shading.face_normals[faces, 2] < -0.99
            shading.smooth(faces[~bottom])
            shading.flat(faces[bottom])
        elif name.startswith("Tread"):
            shading.rounded_sides(name)
        else:
            shading.flat(faces)
    return shading.finish()
