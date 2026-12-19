"""Import the Thunderhead and SMG with the M16 hands and moving bolt."""

import numpy as np

from m16_geometry import Mesh
from m16_sculta import add_grip
from sculta_mesh import read_parts
from sculta_exports import HANDS, export_scenes, verify

INPUTS = ("world.sculta", HANDS, "view.sculta")


def export(here, out, *, pin=False):
    export_scenes(here, out, INPUTS, pin=pin)


def meshes(directory, project, *, pinned=False):
    if pinned:
        verify(directory, INPUTS)
    return [
        convert(detail, read_parts(directory / f"{detail}.glb"), project)
        for detail in ("world", "view")
    ]


def convert(detail, parts, project):
    mesh = Mesh()
    hands = []
    uv = []
    for name, points, faces in parts:
        if name.startswith(("Left", "Right")) or name in (
            "Middle",
            "Ring",
            "Little",
            "Pointer",
            "Index",
        ):
            hands.append((name, points, faces))
            continue
        mesh.part({"Bolt": "bolt", "Tab": "charging_tab"}.get(name, name))
        lo, span = points.min(0), np.ptp(points, axis=0)
        for tri in points[faces]:
            a, b, c = tri
            n = np.cross(b - a, c - a)
            n /= np.linalg.norm(n)
            axis = (
                0 if name in ("Receiver", "Drum", "Barrel", "Fore", "Notch", "Bead", "Rear") else 1
            )
            cap = abs(n[axis]) > 0.999
            mesh.poly(tri, group="cap" if cap else "side")
            uv.append(project(name, tri, n, lo, span))
    if hands:
        add_grip(mesh, uv, hands, match_bounds=False)
    result = mesh.finish(detail)
    uv = np.array(uv)
    assert uv.shape == (len(mesh.faces), 3, 2) and uv.min() > 0 and uv.max() < 1
    result["atlas_uvs"] = uv
    return result
