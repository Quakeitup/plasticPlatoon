#!/usr/bin/env python3
"""Validate armored boss export, bores, clearance, colors and retained legacy files."""
from collections import Counter
import io,json,sys,unittest,subprocess
from pathlib import Path
import numpy as np
from PIL import Image
ROOT=Path(__file__).resolve().parents[2];sys.path.insert(0,str(ROOT/'tools/assets'))
import build_boss_helicopter as b
from md2_assets import MD2,normal_table
from build_color_variants import material_mask,variant_path


class BossHelicopter(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.assets,cls.manifest=b.build_assets()

    def test_assets_are_reproducible_and_all_skin_paths_fit(self):
        self.assertEqual(json.loads(b.MANIFEST.read_text()),self.manifest)
        for name,raw in self.assets.items():self.assertEqual((ROOT/'baseq2'/name).read_bytes(),raw)
        for name,kind in b.MODELS.items():
            m=MD2.read(self.assets[name]);self.assertEqual(m.skins,b.SKINS if kind=='body' else b.SKINS[:1])
            for i in range(len(m.skins)):self.assertLess(len(variant_path(name,'red',i)),64)
        subprocess.run([sys.executable,'-S',str(ROOT/'tools/assets/verify_boss_helicopter_runtime.py')],check=True,capture_output=True)

    def test_closed_quantized_surfaces_normals_and_clearance(self):
        total=0
        for entry in self.manifest['models']:
            m=MD2.read(self.assets[entry['path']]);total+=len(m.faces)
            self.assertEqual(m.command_triangles,len(m.faces));self.assertEqual(len(m.positions),1)
            t=m.positions[0,m.faces];cross=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])
            n=normal_table()[m.normals[0,m.faces]].mean(axis=1)
            self.assertTrue(np.all(np.sum(cross*n,axis=1)<0))
            self.assertGreater(np.linalg.norm(cross,axis=1).min(),1e-6)
            for part in entry['parts']:
                a=part['first_triangle'];z=a+part['triangle_count'];edges=Counter()
                for tri in t[a:z]:
                    p=[tuple(v) for v in tri]
                    for x,y in zip(p,p[1:]+p[:1]):edges[(x,y)]+=1
                self.assertTrue(all(count==1 and edges[(y,x)]==1 for (x,y),count in edges.items()),part['name'])
            low,high=m.stats()['bounds']
            if entry['kind']=='body':
                self.assertTrue(np.all(np.array(low)>=[-114,-50,36]))
                self.assertTrue(np.all(np.array(high)<=[68,50,96]))
                anchors=entry['anchors'];self.assertEqual(anchors['guns'],[[60,-15,50],[60,15,50]])
                self.assertEqual(anchors['rockets'],[[0,45,45],[0,40,45],[0,-40,45],[0,-45,45]])
                mouths=[p for p in entry['parts'] if p['name'].startswith(('heavy_cannon','rocket_tube'))]
                self.assertEqual(len(mouths),6)
        self.assertLessEqual(total, 992)
        self.assertLess(total, self.manifest['baseline_triangles']*.34)
        for key, old in (('position_vertices', 1680), ('render_vertices', 1864)):
            self.assertLessEqual(sum(entry['after'][key] for entry in self.manifest['models']), old)

    def packed_parts(self, kind):
        entry = next(e for e in self.manifest['models'] if e['kind'] == kind)
        model = MD2.read(self.assets[entry['path']])
        self.assertEqual(model.stats()['frame_names'], ['stand02'])
        parts = {}
        for item in entry['parts']:
            first = item['first_triangle']
            faces = model.faces[first:first+item['triangle_count']]
            parts[item['name']] = np.unique(model.positions[0, faces].reshape(-1, 3), axis=0)
        return parts

    def test_actual_recessed_lips_line_up_with_sandkeep_muzzles(self):
        parts = self.packed_parts('body')
        for label, side in [('L', 1), ('R', -1)]:
            for name, target in [('heavy_cannon_'+label, [60, 15*side, 50]),
                                 ('rocket_tube_'+label+'0', [0, 40*side, 45]),
                                 ('rocket_tube_'+label+'1', [0, 45*side, 45])]:
                with self.subTest(part=name):
                    points = parts[name]
                    planes = np.unique(points[:, 0])
                    lip = points[points[:, 0] == planes[-1]]
                    self.assertEqual(len(lip), 12)  # Outer and inner six-sided rings.
                    np.testing.assert_allclose(lip.mean(axis=0), target, atol=.36)
                    self.assertGreater(planes[-1]-planes[-2], 1.)
                    self.assertLess(planes[-1]-planes[-2], 2.5)

    def test_six_blades_reach_hub_and_clear_airframe_at_every_phase(self):
        rotor = self.packed_parts('main_rotor')
        body = self.packed_parts('body')
        hub = rotor['Hub']
        blades = [part for name, part in rotor.items() if name.startswith('Blade')]
        self.assertEqual(len(blades), 6)
        np.testing.assert_allclose(hub[:, :2].mean(axis=0), [0, .25], atol=66/255)
        np.testing.assert_allclose(body['Mast'][:, :2].mean(axis=0), [-3.9, .5], atol=89/255)
        self.assertLess(hub[:, 2].min(), body['Mast'][:, 2].max())
        for blade in blades:
            radii = np.linalg.norm(blade[:, :2]-[0, .25], axis=1)
            self.assertLess(radii.min(), 5)
            self.assertTrue(65 < radii.max() < 67)
        bottom = np.vstack(blades)[:, 2].min()
        for name, xyz in body.items():
            # Only the twin fins rise above the disc. They lie aft of its
            # full sweep around the socket at X = -3.9.
            self.assertTrue(xyz[:, 2].max() < bottom or xyz[:, 0].max() < -3.9-67, name)

    def test_red_paint_glass_mechanics_and_boss_markings(self):
        for name in b.SKINS:
            image=Image.open(io.BytesIO(self.assets[name]));mask,_=material_mask(image,name,'enemy')
            red,green,blue=image.getpixel((50,20));self.assertGreater(red,green*2)
            self.assertEqual(mask.getpixel((50,20)),255)
            self.assertEqual(mask.getpixel((220,20)),0) # Dark cockpit.
            self.assertEqual(mask.getpixel((140,145)),0) # Pale boss chevron.
            self.assertEqual(mask.getpixel((150,87)),0) # Black vent detail.
        self.assertNotEqual(self.assets[b.SKINS[0]],self.assets[b.SKINS[1]])
        subprocess.run([sys.executable,'-S',str(ROOT/'tools/assets/verify_dropship_runtime.py')],check=True,capture_output=True)


if __name__=='__main__':unittest.main()
