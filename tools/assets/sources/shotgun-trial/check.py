"""Verify the isolated packed shotgun against the release and pump schedule."""

from pathlib import Path
import sys
from zipfile import ZipFile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "tests/assets"))
from build_shotgun import MODELS, ROOT, placement
from md2_assets import MD2
from shotgun_geometry import PUMP_TRAVEL, VIEW_PUMP_FRACTIONS
from test_viewmodel_depth import depth_conflicts


def check_view(view):
    scale = placement("view")[0][0, 0]
    delta = view.positions - view.positions[0]
    expected = -PUMP_TRAVEL * scale * np.array(VIEW_PUMP_FRACTIONS)
    # Independently measure movement from the packed coordinates. The sleeve
    # tapers toward the elbow and is the only partially moving surface.
    moved = np.isclose(delta[13, :, 0], expected[13], atol=view.scales[0, 0])
    static = np.isclose(delta[13, :, 0], 0, atol=view.scales[0, 0])
    assert moved.sum() > 100 and static.sum() > 200
    tolerance = view.scales[0, 0] + 1e-5
    assert np.max(np.abs(delta[:, moved, 0] - expected[:, None])) < tolerance
    assert np.max(np.abs(delta[:, static, 0])) < tolerance
    assert np.max(np.abs(delta[:, :, 1:])) < 1e-5
    for frame, points in enumerate(view.positions):
        packed = np.rint((points - view.translations[frame]) / view.scales[frame]).astype(np.int64)
        conflicts = list(depth_conflicts(packed[view.faces]))
        assert not conflicts, (frame, conflicts)
    print(f"Verified {len(delta)} frames and {moved.sum()} moving vertices at full travel")


def main():
    folder = ROOT / "build/shotgun-trial"
    with (
        ZipFile(folder / "shotgun-trial.pkz") as trial,
        ZipFile(ROOT / "release/baseq2/plastic-platoon.pk3") as live,
    ):
        for name in trial.namelist():
            assert live.read(name) == (ROOT / "baseq2" / name).read_bytes()
            assert trial.read(name) == (folder / "baseq2" / name).read_bytes()
            if not name.endswith(".md2"):
                continue
            md2 = MD2.read(trial.read(name))
            current = MD2.read(live.read(name))
            assert md2.names == current.names and md2.skins == current.skins
            assert md2.command_triangles == len(md2.faces)
            if MODELS.get(name) == "view":
                check_view(md2)
        print(f"Verified {len(trial.namelist())} trial files against their loose and release paths")


if __name__ == "__main__":
    main()
