"""Import the M1 wand, including its recessed nozzle and shared rifle hands."""

from pathlib import Path

import numpy as np

from flamethrower_finish import project
from flamethrower_geometry import GRIP, MUZZLE, INLET, FRONT_SIGHT, REAR_SIGHT
from m16_geometry import Mesh
from m16_sculta import add_grip
from sculta_exports import HANDS, export_scenes, verify
from sculta_mesh import read_parts

SOURCE = Path(__file__).resolve().parent / "sources/flamethrower"
INPUTS = ("world.sculta", HANDS, "view.sculta")
DEPENDENCIES = (
    "flamethrower_sculta.py",
    "flamethrower_finish.py",
    "m16_finish.py",
    "m16_sculta.py",
    "sculta_exports.py",
    "sculta_mesh.py",
    "sources/m16-trial/hands.sculta",
    *(
        f"sources/flamethrower/{name}"
        for name in ("world.sculta", "view.sculta", "world.glb", "view.glb", "exports.json")
    ),
)


def export():
    export_scenes(SOURCE, SOURCE.parents[3] / "build/flamethrower-export", INPUTS, pin=True)


def build_flamethrower(detail="world"):
    if detail not in ("world", "view"):
        raise ValueError(detail)
    verify(SOURCE, INPUTS)
    mesh, hands, uv = Mesh(), [], []
    for name, p, faces in read_parts(SOURCE / (detail + ".glb")):
        if name.startswith(("Left", "Right")) or name in (
            "Pointer",
            "Little",
            "Middle",
            "Ring",
            "Index",
        ):
            hands.append((name, p, faces))
            continue
        mesh.part("front_sight" if name == "Bead" else name.lower())
        lo, span = p.min(0), np.ptp(p, axis=0)
        for tri in p[faces]:
            a, b, c = tri
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            # Keep the dial and nozzle lip flat and the inner walls dark.
            axis = (
                0
                if name in ("Receiver", "Fore", "Nozzle", "Barrel", "Gauge", "Rear", "Notch")
                else 1
            )
            group = "cap" if abs(n[axis]) > 0.999 else "side"
            if name == "Nozzle" and n[1:] @ a[1:] < 0:
                group = "bore"
            mesh.poly(tri, group=group)
            uv.append(project(name, tri, n, lo, span))
    if hands:
        add_grip(mesh, uv, hands)
    result = mesh.finish(detail)
    result.pop("rifle_bounds")
    result["anchors"] = dict(
        muzzle=list(MUZZLE),
        rear_sight=list(REAR_SIGHT),
        front_sight=list(FRONT_SIGHT),
        grip=list(GRIP),
        inlet=list(INLET),
        support=[62.0, 0.0, -2.0],
    )
    result["uvs"] = np.asarray(uv)
    return result
