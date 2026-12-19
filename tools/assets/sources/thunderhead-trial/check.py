"""Validate the packaged Thunderhead, drum clearance, bolt travel and sight alignment."""

from collections import Counter
from pathlib import Path
import sys
from zipfile import ZipFile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "tests/assets"))
from build import OUT, th
from build_knife import rotation
from sculta_mesh import read_parts
from md2_assets import MD2
from test_viewmodel_depth import depth_conflicts


MODELS = {
    th.PICKUP + "/tris.md2": "pickup",
    th.VIEW + "/tris.md2": "view",
    "players/soldier/w_thunderhead.md2": "player",
}
VIEW_PIVOT = th.VIEW_PIVOT
HELD_OFFSET = th.ATTACHMENT - 0.28 * np.array(th.HELD_GRIP)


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


def check_drum(pts, parts):
    drum = pts[np.unique(parts["Drum"])]
    # Twelve vertices per end face, normal along X. Catch a return to side covers.
    for x in (44.08, 54.84):
        cap = np.unique(drum[np.abs(drum[:, 0] - x) < 0.24], axis=0)
        assert len(cap) == 12
        np.testing.assert_allclose(cap.mean(0), (x, 0, -13.05), atol=0.21)
        np.testing.assert_allclose(np.linalg.norm(cap[:, 1:] + (0, 13.05), axis=1), 7.23, atol=0.21)
    if "LeftSleeve" in parts:
        # Each arm triangle must be separated from the entire drum by a plane.
        # Check axes orthogonal to the bore plus diagonals past the front lip.
        axes = np.array(
            [
                (0, 1, 0),
                (1, 0, 0),
                (0, 0, 1),
                (-1, 0, 0),
                (1, 1, 0),
                (1, 1, 1),
                (2, 1, 0),
                (1, 2, 0),
            ]
        )
        limit = (drum @ axes.T).max(0)
        for name in (
            "LeftSleeve",
            "LeftThumb",
            "LeftPalm",
            "Middle",
            "Little",
            "Ring",
            "Pointer",
            "RightSleeve",
            "RightPalm",
            "RightThumb",
            "RightFingers",
            "Index",
        ):
            gap = (pts[parts[name]] @ axes.T).min(1) - limit
            assert (gap.max(1) > 0).all(), (name, np.flatnonzero(gap.max(1) <= 0))


def check_motion(m, role):
    parts = part_map(m, role)
    if role == "pickup":
        pts = (m.positions[0] - (20, 0, 18)) @ np.diag((-1, -1, 1)) / 0.46
    elif role == "player":
        pts = (m.positions[0] - HELD_OFFSET) / 0.28
    else:
        rest = (m.positions[4] - th.VIEW_OFFSET) / th.VIEW_SCALE
        actuator = np.unique(np.vstack([parts["Bolt"], parts["Tab"]]))
        for frame, (_, pitch, back, drop, travel) in enumerate(th.POSES):
            pose = (m.positions[frame] - VIEW_PIVOT - (back, 0, drop)) @ rotation(
                (-pitch, 0, 0)
            ) + VIEW_PIVOT
            pts = (pose - th.VIEW_OFFSET) / th.VIEW_SCALE
            check_drum(pts, parts)
            pts[actuator, 0] += travel
            np.testing.assert_allclose(pts, rest, atol=0.37)
        pts = rest
    check_drum(pts, parts)
    rim = np.unique(pts[pts[:, 0] > 85.65], axis=0)
    assert len(rim) == 8
    np.testing.assert_allclose(rim.mean(0), th.MUZZLE, atol=0.2)
    if role != "view":
        return
    bead = pts[np.unique(parts["Bead"])]
    np.testing.assert_allclose(bead[:, 2].max(), th.SIGHT_LINE[2], atol=0.1)
    # Intersect a forward ray with each triangle, stopping at the front bead.
    start = np.asarray(th.SIGHT_LINE)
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
        & (distance < 74.3 - start[0] - 0.85)
        & (inv != 0)
    )
    assert not hit.any(), np.flatnonzero(hit)


def main():
    out = OUT
    ROOT = OUT.parents[1]
    with (
        ZipFile(out / "thunderhead-trial.pkz") as trial,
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
