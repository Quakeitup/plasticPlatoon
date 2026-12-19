"""Validate the packaged D-2 meshes, muzzle centers and sight channel."""

from collections import Counter
from pathlib import Path
import sys
from zipfile import ZipFile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "tests/assets"))
from build_sshotgun import MODELS, ROOT, placement
from md2_assets import MD2
from sshotgun_geometry import MUZZLE_LEFT, MUZZLE_RIGHT, REAR_SIGHT, FRONT_SIGHT
from test_viewmodel_depth import depth_conflicts


def check_geometry(m, role):
    packed = np.rint((m.positions[0] - m.translations[0]) / m.scales[0]).astype(np.int64)
    conflicts = list(depth_conflicts(packed[m.faces]))
    assert not conflicts, (role, conflicts)
    # Weld lighting splits at identical packed positions.
    edges = Counter(
        (tuple(a), tuple(b)) for tri in packed[m.faces] for a, b in zip(tri, np.roll(tri, 1, axis=0))
    )
    assert all(count == 1 and edges[b, a] == 1 for (a, b), count in edges.items()), role
    matrix, offset, _ = placement(role)
    pts = (m.positions[0] - offset) @ np.linalg.inv(matrix)
    rim = pts[pts[:, 0] == pts[:, 0].max()]
    tolerance = np.max(m.scales[0]) / np.abs(matrix[0, 0]) * 0.51
    for side, target in [(1, MUZZLE_LEFT), (-1, MUZZLE_RIGHT)]:
        circle = np.unique(rim[side * rim[:, 1] > 0], axis=0)
        assert len(circle) == 8
        np.testing.assert_allclose(circle.mean(axis=0), target, atol=tolerance)
    if role != "view":
        return
    # Intersect a forward ray with each triangle, stopping at the front bead.
    start = np.asarray(REAR_SIGHT)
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
        & (distance < FRONT_SIGHT[0] - start[0] - 0.85)
        & (inv != 0)
    )
    assert not hit.any(), np.flatnonzero(hit)


def main():
    out = ROOT / "build/sshotgun-trial"
    with (
        ZipFile(out / "sshotgun-trial.pkz") as trial,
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
            if role in ("view", "pickup"):
                check_geometry(m, role)
            print(role, len(m.faces), "triangles", len(m.names), "frames")
        print(len(trial.namelist()), "trial files verified")


if __name__ == "__main__":
    main()
