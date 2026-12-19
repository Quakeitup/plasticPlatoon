"""Find overlapping, same-facing triangles after MD2 vertex quantization."""
from collections import defaultdict
from pathlib import Path
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/assets"))
from md2_assets import MD2


def overlap(a, b):
    """2D separating axes. Shared edges and single-point contacts are fine."""
    for triangle, other in ((a, b), (b, a)):
        for i, (x, y) in enumerate(triangle):
            dx, dy = triangle[i-1][0] - x, triangle[i-1][1] - y

            def side(point):
                return dx * (point[1] - y) - dy * (point[0] - x)

            inside = side(triangle[i-2])
            if all(side(point) * inside <= 0 for point in other):
                return False
    return True


def depth_conflicts(triangles):
    # The packed grid is an invertible affine transform of each decoded frame.
    # Integer plane equations avoid tolerances and keep opposite windings apart.
    a, b, c = triangles.transpose(1, 0, 2)
    normals = np.cross(b - a, c - a)
    divisors = np.gcd.reduce(normals, axis=1)
    normals //= np.maximum(divisors, 1)[:, None]
    distances = (normals * a).sum(axis=1)
    planes = defaultdict(list)
    for i, normal in enumerate(normals.tolist()):
        if not divisors[i]:
            continue
        axis = max(range(3), key=lambda k: abs(normal[k]))
        projected = [(p[axis-1], p[axis-2]) for p in triangles[i].tolist()]
        group = planes[(*normal, distances[i])]
        for j, other in group:
            if overlap(projected, other):
                yield j, i
        group.append((i, projected))


class ViewModelDepthTests(unittest.TestCase):
    def test_shared_edges_and_backfaces(self):
        triangles = np.array([
            [(0, 0, 0), (4, 0, 4), (0, 4, 4)],
            [(4, 0, 4), (4, 4, 8), (0, 4, 4)],
            [(0, 0, 0), (0, 4, 4), (4, 0, 4)],
            [(1, 1, 2), (2, 1, 3), (1, 2, 3)],
        ])
        self.assertEqual(list(depth_conflicts(triangles)), [(0, 3)])

    def test_packed_view_models(self):
        base = ROOT / "baseq2"
        views = sorted(base.glob("models/weapons/v_*/*.md2"))
        views.extend(sorted(base.glob("models/vr/*.md2")))
        # VR_RegisterHands uses frame zero of the soldier attachments, with
        # a standalone wand replacing the backpack-equipped flamethrower.
        held = sorted(base.glob("players/soldier/w_*.md2"))
        held.remove(base / "players/soldier/w_hyperblaster.md2")
        for path in views + held:
            model = MD2.read(path.read_bytes())
            for frame in range(1 if path in held else len(model.positions)):
                points = (model.positions[frame] - model.translations[frame]) / model.scales[frame]
                packed = np.rint(points).astype(np.int64)
                with self.subTest(model=path.relative_to(base), frame=frame):
                    self.assertEqual(list(depth_conflicts(packed[model.faces])), [])


if __name__ == "__main__":
    unittest.main()
