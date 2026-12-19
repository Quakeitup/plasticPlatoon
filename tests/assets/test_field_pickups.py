"""Audit the packed Sculta pickups and the separate flight-oriented M-8 shell."""
from collections import Counter
import io
import sys
from pathlib import Path
import unittest

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/assets'))
from build_field_pickups import assets, geometry
from md2_assets import MD2, normal_table
from verify_field_pickups import MODELS, verify


class FieldPickupTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.files = assets()
        cls.meshes = {kind: geometry(kind) for kind in MODELS}
        cls.models = {kind: MD2.read(cls.files['models/' + path + '.md2'])
                      for kind, path in MODELS.items()}

    def test_offline_rebuild_matches_release_inputs_and_mission(self):
        verify()
        for name, raw in self.files.items():
            self.assertEqual((ROOT / 'baseq2' / name).read_bytes(), raw, name)

    def test_static_frames_single_atlas_and_triangle_budgets(self):
        limits = dict(light=184, mines=216, pack=260, sprue=64, power=140, mortar=156, flight=128)
        for kind, model in self.models.items():
            with self.subTest(kind=kind):
                self.assertLessEqual(len(model.faces), limits[kind])
                self.assertEqual(len(model.names), 1)
                self.assertEqual(len(model.skins), 1)
                self.assertEqual(model.command_triangles, len(model.faces))
                self.assertTrue(np.all((model.uvs > 0) & (model.uvs < 1)))
                with Image.open(io.BytesIO(self.files[model.skins[0]])) as atlas:
                    self.assertEqual(atlas.size, (256, 256))
                    self.assertEqual(atlas.mode, 'RGB')
        self.assertEqual(self.models['pack'].skins, self.models['sprue'].skins)
        self.assertLessEqual(abs(self.models['sprue'].positions).max(), 6)

    def test_packed_parts_are_closed_and_normals_face_outward(self):
        table = normal_table()
        for kind, model in self.models.items():
            p = model.positions[0]
            faces = p[model.faces]
            crosses = np.cross(faces[:, 1]-faces[:, 0], faces[:, 2]-faces[:, 0])
            stored = table[model.normals[0, model.faces]].mean(axis=1)
            self.assertTrue(np.all(np.sum(crosses * stored, axis=1) < 0), kind)
            for part in self.meshes[kind]['parts']:
                edges = Counter()
                start = part['first_triangle']
                for face in faces[start:start+part['triangle_count']]:
                    vertices = list(map(tuple, face))
                    for a, b in zip(vertices, vertices[1:]+vertices[:1]):
                        edges[tuple(sorted((a, b)))] += 1
                self.assertEqual(set(edges.values()), {2}, (kind, part['name']))

    def test_mortar_has_four_tail_fins_and_the_flight_nose_points_along_x(self):
        for key, axis in [('mortar', 2), ('flight', 0)]:
            model = self.models[key]
            shell = model.positions[0]
            parts = self.meshes[key]['parts']
            fins = [p for p in parts if p['name'].startswith('fin_')]
            self.assertEqual(len(fins), 4)
            for fin in fins:
                start = fin['first_triangle']
                vertices = shell[model.faces[start:start+fin['triangle_count']]]
                self.assertLess(vertices[..., axis].max(), 0)
            nose = shell[shell[:, axis] == shell[:, axis].max()]
            self.assertLess(abs(np.delete(nose, axis, axis=1)).max(), 1.3)
            self.assertAlmostEqual(shell[:, axis].min(), -shell[:, axis].max(), places=4)
        self.assertEqual(self.models['flight'].skins, self.models['mortar'].skins)
        gl = MD2.read((ROOT / 'baseq2/models/items/ammo/gl_ammo/medium/tris.md2').read_bytes())
        self.assertNotEqual(gl.skins, self.models['mortar'].skins)
        self.assertGreater(np.ptp(self.models['mortar'].positions[0, :, 2]),
                           2*np.ptp(gl.positions[0, :, 2]))


if __name__ == '__main__':
    unittest.main()
