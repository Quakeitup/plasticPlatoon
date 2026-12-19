"""Comet and Carousel Sculta import, with grip and sleeve projection from the M16."""

from pathlib import Path
import numpy as np

from launcher_finish import project
from m16_geometry import Mesh
from m16_sculta import add_grip
from sculta_exports import HANDS, SOURCES, export_scenes, verify
from sculta_mesh import read_parts

BASE = Path(__file__).resolve().parent
INPUTS = ("world.sculta", HANDS, "view.sculta")
PARTS = {
    "Tube": "launch_tube",
    "Post": "front_sight",
    "Notch": "rear_sight",
    "Saddle": "shoulder_rest",
    "Guard": "trigger_guard",
    "Fore": "fore_grip",
}


def dependencies(weapon):
    return (
        "launcher_finish.py",
        "launcher_sculta.py",
        "sculta_exports.py",
        "sculta_mesh.py",
        "m16_sculta.py",
        "m16_finish.py",
        "sources/m16-trial/hands.sculta",
        *(
            f"sources/{weapon}/{file}"
            for file in (*SOURCES, "world.glb", "view.glb", "exports.json")
        ),
    )


def export(weapon):
    export_scenes(
        BASE / "sources" / weapon,
        BASE.parents[1] / "build" / (weapon + "-export"),
        INPUTS,
        pin=True,
    )


def launcher(weapon, detail, anchors):
    if detail not in ("world", "view"):
        raise ValueError(detail)
    source = BASE / "sources" / weapon
    verify(source, INPUTS)
    mesh, hands, coords = Mesh(), [], []
    for name, points, faces in read_parts(source / (detail + ".glb")):
        if name.startswith(("Left", "Right")) or name in (
            "Middle",
            "Ring",
            "Little",
            "Pointer",
            "Index",
        ):
            hands.append((name, points, faces))
            continue
        mesh.part(PARTS.get(name, name.lower()))
        lo, span = points.min(0), np.ptp(points, axis=0)
        axis = 0 if name in ("Tube", "Barrel", "Drum", "Post", "Notch", "Rear") else 1
        for triangle in points[faces]:
            a, b, c = triangle
            normal = np.cross(b - a, c - a)
            normal /= np.linalg.norm(normal)
            group = "cap" if abs(normal[axis]) > 0.999 else "rim"
            mesh.poly(triangle, group=group)
            coords.append(project(name, triangle, normal, lo, span))
    if hands:
        add_grip(mesh, coords, hands, match_bounds=False)
    result = mesh.finish(detail)
    result.pop("rifle_bounds")
    result["anchors"] = anchors
    result["uvs"] = np.array(coords)
    if not np.isfinite(coords).all() or np.min(coords) <= 0 or np.max(coords) >= 1:
        raise ValueError("Invalid launcher UVs")
    return result
