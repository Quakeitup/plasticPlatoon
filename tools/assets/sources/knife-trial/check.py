"""Validate the packaged K-1 meshes and all three swing recoveries."""

from collections import Counter
from pathlib import Path
import sys
from zipfile import ZipFile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "tests/assets"))
from build import OUT
from build_knife import MODELS
from md2_assets import MD2
from test_viewmodel_depth import depth_conflicts


def check_geometry(m, role):
    for frame, points in enumerate(m.positions):
        packed = np.rint((points - m.translations[frame]) / m.scales[frame]).astype(
            np.int64
        )
        triangles = packed[m.faces]
        conflicts = list(depth_conflicts(triangles))
        assert not conflicts, (role, frame, conflicts)
        # Weld lighting splits before checking the paired edges of every part.
        edges = Counter(
            (tuple(a), tuple(b))
            for tri in triangles
            for a, b in zip(tri, np.roll(tri, 1, axis=0))
        )
        assert all(
            count == 1 and edges[b, a] == 1 for (a, b), count in edges.items()
        ), (role, frame)
    if role == "view":
        for frame in (6, 12, 18):
            np.testing.assert_array_equal(m.positions[0], m.positions[frame])


def main():
    out = OUT
    ROOT = OUT.parents[1]
    with (
        ZipFile(out / "knife-trial.pkz") as trial,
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
            check_geometry(m, role)
            print(role, len(m.faces), "triangles", len(m.names), "frames")
        print(len(trial.namelist()), "trial files verified")


if __name__ == "__main__":
    main()
