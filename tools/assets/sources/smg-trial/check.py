"""Validate the packaged SMG, hood clearance, bolt travel and sight alignment."""

from collections import Counter
from pathlib import Path
import sys
from zipfile import ZipFile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "tests/assets"))
from build import OUT, smg
from build_knife import rotation
from sculta_mesh import read_parts
from md2_assets import MD2
from test_viewmodel_depth import depth_conflicts


MODELS = {
    smg.PICKUP + "/tris.md2": "pickup",
    smg.VIEW + "/tris.md2": "view",
    "players/soldier/w_smg.md2": "player",
}
VIEW_PIVOT = np.array((10, -7, -13))
HELD_OFFSET = np.array((10.2, -4.75, 12.8)) - 0.28 * np.array((33, 0, -8))


def check_geometry(m, role):
    for frame, points in enumerate(m.positions):
        packed = np.rint((points - m.translations[frame]) / m.scales[frame]).astype(np.int64)
        triangles = packed[m.faces]
        conflicts = list(depth_conflicts(triangles))
        assert not conflicts, (role, frame, conflicts)
        # Weld lighting splits before checking the paired edges of every part.
        edges = Counter(
            (tuple(a), tuple(b)) for tri in triangles for a, b in zip(tri, np.roll(tri, 1, axis=0))
        )
        assert all(count == 1 and edges[b, a] == 1 for (a, b), count in edges.items()), (
            role,
            frame,
        )


def part_map(m, role):
    # The importer packs rigid pieces first, followed by the shared hands.
    detail = "view" if role == "view" else "world"

    def is_hand(part):
        name = part[0]
        return name.startswith(("Left", "Right")) or name in {
            "Middle",
            "Ring",
            "Little",
            "Pointer",
            "Index",
        }

    start = 0
    parts = {}
    for name, _, faces in sorted(read_parts(OUT / f"{detail}.glb"), key=is_hand):
        parts[name] = m.faces[start : start + len(faces)]
        start += len(faces)
    assert start == len(m.faces)
    return parts


def check_motion(m, role):
    parts = part_map(m, role)
    if role == "pickup":
        pts = (m.positions[0] - (19, 0, 19)) @ np.diag((-1, -1, 1)) / 0.49
    elif role == "player":
        pts = (m.positions[0] - HELD_OFFSET) / 0.28
    else:
        rest = (m.positions[7] - smg.VIEW_OFFSET) / smg.VIEW_SCALE
        actuator = np.unique(np.vstack([parts["Bolt"], parts["Tab"]]))
        for frame, (_, pitch, back, drop, travel) in enumerate(smg.POSES):
            pose = (m.positions[frame] - VIEW_PIVOT - (back, 0, drop)) @ rotation(
                (-pitch, 0, 0)
            ) + VIEW_PIVOT
            pts = (pose - smg.VIEW_OFFSET) / smg.VIEW_SCALE
            pts[actuator, 0] += travel
            np.testing.assert_allclose(pts, rest, atol=0.37)
        pts = rest
    rim = np.unique(pts[pts[:, 0] > 71.7], axis=0)
    assert len(rim) == 6
    np.testing.assert_allclose(rim.mean(0), (smg.MUZZLE_X, 0, 0), atol=0.2)
    hood = pts[np.unique(parts["Hood"])]
    radii = np.linalg.norm(hood[:, 1:] - (0, 5.7), axis=1)
    assert radii.min() > 1.84 and radii.max() < 2.95
    if role != "view":
        return
    bead = pts[np.unique(parts["Bead"])]
    np.testing.assert_allclose(bead[:, 2].max(), 5.7, atol=0.1)
    # Intersect a forward ray with each triangle, stopping at the front bead.
    start = np.asarray((31, 0, 5.7))
    axis = np.array([1.0, 0.0, 0.0])
    a, b, c = pts[m.faces].transpose(1, 0, 2)
    p = np.cross(axis, c - a)
    det = np.sum((b - a) * p, axis=1)
    inv = np.divide(1, det, out=np.zeros_like(det), where=np.abs(det) > 1e-9)
    u = np.sum((start - a) * p, axis=1) * inv
    q = np.cross(start - a, b - a)
    v = (q @ axis) * inv
    distance = np.sum((c - a) * q, axis=1) * inv
    hit = (
        (u >= 0)
        & (v >= 0)
        & (u + v <= 1)
        & (distance > -1)
        & (distance < 61.7 - start[0] - 0.85)
        & (inv != 0)
    )
    assert not hit.any(), np.flatnonzero(hit)


def main():
    out = OUT
    ROOT = OUT.parents[1]
    with (
        ZipFile(out / "smg-trial.pkz") as trial,
        ZipFile(ROOT / "release/baseq2/plastic-platoon.pk3") as release,
    ):
        for name in trial.namelist():
            assert trial.read(name) == (out / "baseq2" / name).read_bytes()
            assert release.read(name) == (ROOT / "baseq2" / name).read_bytes()
        for path, role in MODELS.items():
            m = MD2.read(trial.read(path))
            base = MD2.read(release.read(path))
            assert m.skins == base.skins and m.names == base.names
            assert m.command_triangles == len(m.faces)
            assert m.stats()["render_vertices"] <= base.stats()["render_vertices"]
            check_motion(m, role)
            check_geometry(m, role)
            print(role, len(m.faces), "triangles", len(m.names), "frames")
        print(len(trial.namelist()), "trial files verified")


if __name__ == "__main__":
    main()
