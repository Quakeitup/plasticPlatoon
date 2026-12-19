"""Audit the packed H-17 cabin, pilot sightlines and both live dial sweeps."""
from collections import Counter
from pathlib import Path
import sys
import unittest

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/assets'))
import cockpit_finish
import cockpit_sculta
from md2_assets import MD2, normal_table

VR = ROOT / 'baseq2/models/vr'


def minimum_distance(triangles):
    """Minimum distance of the seat origin to faces and edges, including the roof."""
    a, b, c = triangles.transpose(1, 0, 2)
    n = np.cross(b-a, c-a)
    n /= np.linalg.norm(n, axis=1)[:, None]
    closest = np.full(len(a), np.inf)
    inside = np.ones(len(a), dtype=bool)
    for p, q in ((a, b), (b, c), (c, a)):
        edge = q-p
        t = np.clip(-(p*edge).sum(1)/(edge*edge).sum(1), 0, 1)
        closest = np.minimum(closest, np.linalg.norm(p + t[:, None]*edge, axis=1))
        inside &= (np.cross(p, q)*n).sum(1) >= -1e-7
    return np.where(inside, abs((a*n).sum(1)), closest).min()


def first_hit(triangles, ray):
    """Return the distance along the supplied (possibly unnormalized) ray."""
    a, b, c = triangles.transpose(1, 0, 2)
    e, f = b-a, c-a
    h = np.cross(ray, f)
    det = (e*h).sum(1)
    inv = np.divide(1, det, where=abs(det) > 1e-9, out=np.zeros_like(det))
    q = np.cross(-a, e)
    u = -(a*h).sum(1)*inv
    v = (q*ray).sum(1)*inv
    t = (f*q).sum(1)*inv
    hits = t[(u >= 0) & (v >= 0) & (u+v <= 1) & (t > 0)]
    return hits.min(initial=np.inf)


class CabinTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.meshes = {k: cockpit_sculta.build(k) for k in cockpit_sculta.MODELS}
        cls.models = {k: MD2.read((VR / (k+'.md2')).read_bytes()) for k in cls.meshes}
        model = cls.models['cockpit']
        cls.cabin = model.positions[0, model.faces]

    def test_offline_rebuild_and_total_pilot_budget(self):
        with Image.open(VR / 'cockpit.png') as skin:
            self.assertEqual(skin.size, (256, 256))
            self.assertEqual(skin.tobytes(), cockpit_finish.atlas().tobytes())
        for key, model in self.models.items():
            self.assertEqual(model.data, cockpit_sculta.encode(self.meshes[key]))
            self.assertEqual(model.stats()['frame_names'], ['pilot'])
            self.assertEqual(model.skins, ['models/vr/cockpit.png'])
            self.assertTrue(np.all((model.uvs > 0) & (model.uvs < 1)))
            self.assertEqual(model.command_triangles, len(model.faces))
        for metric, old in (('triangles', 1426), ('render_vertices', 2428)):
            cost = self.models['cockpit'].stats()[metric] + 2*self.models['needle'].stats()[metric]
            self.assertLessEqual(cost, old)

    def test_packed_parts_closed_and_correct_winding(self):
        for kind, model in self.models.items():
            triangles = model.positions[0, model.faces]
            a, b, c = triangles.transpose(1, 0, 2)
            normals = normal_table()[model.normals[0, model.faces]].mean(axis=1)
            self.assertTrue(np.all((np.cross(b-a, c-a)*normals).sum(1) < 0))
            for part in self.meshes[kind]['parts']:
                start = part['first_triangle']
                edges = Counter()
                for tri in triangles[start:start+part['triangle_count']]:
                    corners = list(map(tuple, tri))
                    for p, q in zip(corners, corners[1:]+corners[:1]):
                        edges[tuple(sorted((p, q)))] += 1
                self.assertEqual(set(edges.values()), {2}, part['name'])

    def test_seat_clearance_and_chin_window(self):
        # Leave the full 12-unit head lean plus the default 4-unit world near clip.
        self.assertGreater(minimum_distance(self.cabin), 16)
        for pitch in np.radians(range(-22, 91, 2)):
            for yaw in np.radians((-14, 0, 14)):
                ray = [np.cos(yaw)*np.cos(pitch), np.sin(yaw)*np.cos(pitch), -np.sin(pitch)]
                self.assertEqual(first_hit(self.cabin, ray), np.inf, (pitch, yaw))

    def test_needles_stay_clear_through_both_live_sweeps(self):
        # CL_AddHelicopterCockpit positions and limits. Check the visible tips
        # in addition to clearance from the glass, hood and metal lip.
        hand = self.models['needle'].positions[0]
        radius = np.linalg.norm(hand[:, 1:], axis=1).max()
        self.assertGreater(radius, 2.4)
        self.assertLess(radius, 3)
        for name, y, angles in [('Speed', 13, range(-120, 121, 5)), ('Climb', -13, range(10, 171, 5))]:
            part = next(p for p in self.meshes['cockpit']['parts'] if p['name'] == name)
            start = part['first_triangle']
            triangles = self.cabin[start:start+part['triangle_count']]
            # The inner dial is a flat cap surrounded by a recessed bezel.
            face = triangles[(np.ptp(triangles[:, :, 0], axis=1) < 1e-6) &
                             (abs(triangles[:, 0, 0]-21.42) < .12)]
            self.assertGreater(len(face), 0)
            center = (face.min((0, 1)) + face.max((0, 1)))*.5
            np.testing.assert_allclose(center[1:], [y, -12.5], atol=.1)
            self.assertGreater(center[0], 21 + hand[:, 0].max() + .18)
            for angle in np.radians(angles):
                tip = [21, y-radius*np.sin(angle), -12.5+radius*np.cos(angle)]
                self.assertGreater(first_hit(self.cabin, tip), 1, (name, angle))


if __name__ == '__main__':
    unittest.main()
