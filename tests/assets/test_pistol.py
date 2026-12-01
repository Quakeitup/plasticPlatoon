#!/usr/bin/env python3
"""Pistol silhouette, fitted grip, pose transfer and exact shipped assets."""
from collections import Counter
import io
import json
from pathlib import Path
import sys
import unittest
import numpy as np
from PIL import Image
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/assets'))
import build_pistol as builder
from asset_sources import source_bytes
from md2_assets import MD2
from m16_geometry import build_m16
from pistol_geometry import build_pistol
from build_m16 import rigid_transforms


def ray_depths(triangles, origins, directions):
    """Positive distances to the exported triangles, one row per test ray."""
    a,b,c = triangles.transpose(1,0,2)
    normal = np.cross(b-a,c-a)
    offsets = origins[:,None,:] - a
    denom = directions @ normal.T
    depth = np.divide(-np.einsum('rtj,tj->rt', offsets, normal), denom,
                      out=np.full_like(denom, np.inf), where=np.abs(denom)>1e-9)
    hits = np.isfinite(depth) & (depth>0)
    for start,end in ((a,b),(b,c),(c,a)):
        inward = np.cross(normal, end-start)
        side = np.einsum('rtj,tj->rt', origins[:,None,:]-start, inward)
        # Parallel rays cannot hit this triangle. Keep 0 * infinity out of
        # the edge tests for its neighbours on the same plane.
        hits &= side + np.where(hits,depth,0)*(directions @ inward.T) >= -1e-9
    return np.where(hits,depth,np.inf)


def deeply_inside(points, solid, clearance):
    """Points inside a closed mesh and beyond the contact/quantization margin."""
    low,high = solid.min(axis=(0,1)),solid.max(axis=(0,1))
    points = points[np.all((points>low+clearance) & (points<high-clearance), axis=1)]
    if not len(points):
        return points
    ray = np.broadcast_to((.42,.57,1.), points.shape)
    hits = ray_depths(solid,points,ray)
    points = points[np.count_nonzero(np.isfinite(hits),axis=1)%2 == 1]
    if not len(points):
        return points
    near = np.zeros(len(points),dtype=bool)
    for a,b,c in solid:
        normal = np.cross(b-a,c-a)
        normal /= np.linalg.norm(normal)
        over_face = np.ones(len(points),dtype=bool)
        for start,end in ((a,b),(b,c),(c,a)):
            edge,relative = end-start,points-start
            over_face &= (relative @ np.cross(normal,edge))>=0
            fraction = np.clip(relative@edge/(edge@edge),0,1)
            to_edge = relative-fraction[:,None]*edge
            near |= np.einsum('ij,ij->i',to_edge,to_edge)<=clearance**2
        near |= over_face & (np.abs((points-a)@normal)<=clearance)
    return points[~near]


class PistolTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.assets,cls.manifest,cls.header=builder.build_assets()
        cls.meshes={kind:build_pistol(kind) for kind in ('world','view')}

    @staticmethod
    def part_vertices(mesh, name):
        part=next(p for p in mesh['parts'] if p['name']==name)
        start=part['first_triangle'];stop=start+part['triangle_count']
        return np.asarray(mesh['vertices'])[np.asarray(mesh['faces'][start:stop])].reshape(-1,3)

    def test_exact_shipped_models_atlas_manifest_and_sight_header(self):
        for path,raw in self.assets.items():
            with self.subTest(path=path):self.assertEqual((ROOT/'baseq2'/path).read_bytes(),raw)
        self.assertEqual(json.loads(builder.MANIFEST.read_text()),self.manifest)
        self.assertEqual(builder.ADS_HEADER.read_bytes(),self.header)

    def test_budgets_frames_and_skin_closure(self):
        frames={'view':1,'pickup':1,'player':198,'enemy':475,'enemy_tall':475}
        for entry in self.manifest['models']:
            model=MD2.read(self.assets[entry['path']])
            with self.subTest(role=entry['role']):
                self.assertLess(len(model.faces),650 if entry['role']=='view' else 220)
                self.assertEqual(model.header[10],frames[entry['role']])
                self.assertEqual(model.command_triangles,len(model.faces))
                self.assertEqual(model.header[4],40+4*model.header[6])
                for skin in model.skins:self.assertIn(skin,self.assets)

    def test_fitted_right_hand_keeps_army_man_scale_and_style(self):
        pistol=self.meshes['view'];rifle=build_m16('view')
        hand_parts={p['name'] for p in pistol['parts']
                    if p['name'].startswith(('arm_','cuff_','hand_'))}
        self.assertEqual(hand_parts, {'arm_right', 'hand_right_palm', 'hand_right_little',
                                     'hand_right_ring', 'hand_right_middle', 'hand_right_index'})
        from build_m16 import placement
        np.testing.assert_array_equal(builder.placement('view')[0],placement('view')[0])
        # A new fit may move and reshape the mitten, while its width/height
        # should still belong to the same soldier as the rifle's hand.
        palm=self.part_vertices(pistol,'hand_right_palm')
        rifle_palm=self.part_vertices(rifle,'hand_right_palm')
        ratios=np.ptp(palm,axis=0)/np.ptp(rifle_palm,axis=0)
        self.assertTrue(np.all((ratios>.65)&(ratios<1.35)))
        self.assertFalse(any(p['name'].startswith(('arm_','hand_','cuff_')) for p in self.meshes['world']['parts']))

    def test_thumb_and_palm_share_exported_shading_vertices(self):
        mesh = self.meshes['view']
        palm = next(p for p in mesh['parts'] if p['name'] == 'hand_right_palm')
        model = MD2.read(self.assets['models/weapons/v_blast/tris.md2'])
        table = np.frombuffer(model.data, dtype='<u2', count=model.header[8]*6,
                              offset=model.header[13]).reshape(-1, 6)
        start = palm['first_triangle']
        stop = start + palm['triangle_count']
        neighbors = {}
        for a,b,c in table[start:stop,:3]:
            neighbors.setdefault(a, set()).update((b,c))
            neighbors.setdefault(b, set()).update((c,a))
            neighbors.setdefault(c, set()).update((a,b))
        nail = [i for i in range(start,stop) if mesh['materials'][i] == 'thumbnail']
        self.assertTrue(nail)
        reached = set()
        pending = [table[nail[0],0]]
        while pending:
            vertex = pending.pop()
            if vertex not in reached:
                reached.add(vertex)
                pending.extend(neighbors[vertex] - reached)
        # MD2 stores a single lighting normal for each position index. A cap
        # pushed into the palm (or coincident vertices split at the join)
        # would leave the nail disconnected from the heel in this graph.
        self.assertEqual(reached, set(neighbors))
        palm_uv = {}
        for i in range(start,stop):
            if mesh['materials'][i] == 'palm':
                for vertex,uv in zip(table[i,:3], table[i,3:]):
                    # A single atlas position per shared shading vertex keeps
                    # the highlight continuous across the thumb mound.
                    self.assertEqual(uv, palm_uv.setdefault(vertex, uv))

    def test_long_beveled_slide_and_shallow_rear_frame(self):
        mesh=self.meshes['world']
        slide=self.part_vertices(mesh,'slide');frame=self.part_vertices(mesh,'frame')
        height=np.ptp(slide[:,2])
        self.assertGreater(np.ptp(slide[:,0])/height,5.5)
        rear=slide[np.isclose(slide[:,0],slide[:,0].min())]
        self.assertLess(np.ptp(rear[:,1]),np.ptp(slide[:,1])*.9,
                        'rear shoulders must taper into the long upper body')
        rear_frame=frame[frame[:,0]<=frame[:,0].min()+1.0]
        self.assertLess(np.ptp(rear_frame[:,2]),height*.65,
                        'rear frame must not form a second slide-sized tier')

    def test_hand_web_is_tucked_under_the_rear_of_the_slide(self):
        mesh=self.meshes['view']
        slide=self.part_vertices(mesh,'slide')
        palm=self.part_vertices(mesh,'hand_right_palm')
        thumb=palm[(palm[:,1]>2.5) & (palm[:,0]>31.)]
        self.assertGreater(len(thumb),0)
        height=np.ptp(slide[:,2]);bottom=slide[:,2].min()
        self.assertLess(bottom-palm[:,2].max(),height*.75,
                        'low palm exposes an excessively long neck beneath the slide')
        self.assertLess(bottom-thumb[:,2].max(),height*.55,
                        'thumb web must sit high against the backstrap')

    def exported_view_triangles(self):
        mesh = self.meshes['view']
        model = MD2.read(self.assets['models/weapons/v_blast/tris.md2'])
        faces = np.frombuffer(model.data, dtype='<u2', count=model.header[8]*6,
                              offset=model.header[13]).reshape(-1,6)[:,:3]
        names = np.array([part['name'] for part in mesh['parts']
                          for _ in range(part['triangle_count'])])
        return model.positions[0,faces], names

    def test_thumb_web_has_one_continuous_pad_beside_the_grip(self):
        triangles,names = self.exported_view_triangles()
        matrix,offset,_ = builder.placement('view')
        palm = (triangles[names=='hand_right_palm']-offset) @ np.linalg.inv(matrix)
        # Probe the former crease between the base of the thumb and the
        # web. A folded flap adds a second entry and exit through the skin.
        x,y = np.meshgrid(np.linspace(30.05,31.30,9),np.linspace(2.64,2.90,7))
        origins = np.column_stack((x.ravel(),y.ravel(),np.full(x.size,4.)))
        rays = np.broadcast_to((0.,0.,-1.), origins.shape)
        for hits in ray_depths(palm,origins,rays):
            depths = np.unique(np.round(hits[np.isfinite(hits)],6))
            self.assertEqual(len(depths),2,'thumb web must form one thickness of skin')

    def test_exported_hand_wrap_stays_outside_the_pistol(self):
        triangles,names = self.exported_view_triangles()
        matrix,offset,_ = builder.placement('view')
        triangles = (triangles-offset) @ np.linalg.inv(matrix)
        hand = np.array([name.startswith(('hand_','arm_','cuff_')) for name in names])
        # A tenth of an authored unit permits contact across the MD2 byte
        # lattice. Sample whole faces so a buried bridge between outside
        # corners cannot slip through a test which only checks vertices.
        clearance = .12
        for name in ('grip','frame','slide','trigger_guard','trigger'):
            solid = triangles[names==name]
            # Check edge crossings in both directions at the exported vertex
            # precision, including a shallow crossing at the end of the wrist.
            for edges, surface in ((triangles[hand], solid), (solid, triangles[hand])):
                starts = edges.reshape(-1,3)
                vectors = (np.roll(edges,-1,axis=1)-edges).reshape(-1,3)
                hits = ray_depths(surface,starts,vectors)
                self.assertFalse(np.any((hits>1e-7) & (hits<1-1e-7)),
                                 f'hand and {name} have crossing surfaces')
            low,high = solid.min(axis=(0,1)),solid.max(axis=(0,1))
            for idx in np.flatnonzero(hand):
                tri = triangles[idx]
                if np.any(tri.max(0)<low) or np.any(tri.min(0)>high):
                    continue
                longest = np.linalg.norm(tri-np.roll(tri,1,axis=0),axis=1).max()
                steps = max(1,int(np.ceil(longest/clearance)))
                i,j = np.triu_indices(steps+1)
                points = tri[0]+i[:,None]/steps*(tri[1]-tri[0])+(j-i)[:,None]/steps*(tri[2]-tri[0])
                bad = deeply_inside(points,solid,clearance)
                if len(bad):
                    self.fail(f'{names[idx]} face {idx} enters {name} at {bad[0].tolist()}')

    def test_rear_grip_is_visible_in_a_saddle_between_thumb_and_index(self):
        triangles,names = self.exported_view_triangles()
        grip = triangles[names=='grip']
        low,high = grip.min(axis=(0,1)),grip.max(axis=(0,1))
        width,height = high[1]-low[1],high[2]-low[2]
        # Put a grid on the actual back of the handle, across its width and
        # down its upper half. Each ray starts behind the grip and travels +X.
        ys = np.linspace(low[1]+.02*width, high[1]-.02*width, 15)
        zs = np.linspace(high[2]-.03*height, high[2]-.55*height, 33)
        samples = np.array([(low[0]-width,y,z) for z in zs for y in ys])
        forward = np.broadcast_to((1.,0.,0.),samples.shape)
        depths = ray_depths(grip,samples,forward).min(axis=1)
        self.assertTrue(np.isfinite(depths).all())
        samples += depths[:,None]*forward

        matrix,offset,_ = builder.placement('view')
        rear = np.array(self.meshes['view']['anchors']['rear_sight']) @ matrix + offset
        for pose,eye in (('hip',np.zeros(3)), ('sights',rear-[9.5,0,0])):
            with self.subTest(pose=pose):
                # Cast from the real eye to those handle points and keep the
                # first surface. This includes occlusion by the gun frame.
                origins = np.broadcast_to(eye,samples.shape)
                nearest = np.argmin(ray_depths(triangles,origins,samples-eye),axis=1)
                surface = names[nearest].reshape(len(zs),len(ys))
                depth = np.max(np.where(surface=='grip',high[2]-zs[:,None],0),axis=0)
                middle = np.median(depth[5:10])
                self.assertGreater(middle, .4*width, 'palm hides the upper backstrap')
                self.assertLess(middle, .8*width, 'web sits too low beneath the slide')
                for edge in (depth[:3],depth[-3:]):
                    self.assertGreater(middle-np.median(edge), .18*width,
                                       'hand must rise around both sides of the grip')
                self.assertTrue(np.all(surface[-1,5:10]=='hand_right_palm'),
                                'palm must close around the lower backstrap')

    def test_hand_fits_around_the_back_and_both_sides_of_the_grip(self):
        triangles,names = self.exported_view_triangles()
        grip = triangles[names=='grip']
        hand = triangles[np.char.startswith(names,'hand_')]
        low,high = grip.min(axis=(0,1)),grip.max(axis=(0,1))
        extent = high-low
        # Probe inside-out across the lower gripping area. A palm could
        # cover the handle in projection while floating away from it.
        offsets,heights = np.meshgrid(np.linspace(.22,.78,5),np.linspace(.15,.70,9))
        for side in ((-1,0,0),(0,1,0),(0,-1,0)):
            across = 1 if side[0] else 0
            origins = np.tile((low+high)/2,(offsets.size,1))
            origins[:,across] = low[across]+extent[across]*offsets.ravel()
            origins[:,2] = low[2]+extent[2]*heights.ravel()
            directions = np.broadcast_to(side,origins.shape)
            exits = ray_depths(grip,origins,directions)
            inside = np.count_nonzero(np.isfinite(exits),axis=1)%2 == 1
            skin = ray_depths(hand,origins[inside],directions[inside]).min(axis=1)
            gap = skin - exits[inside].min(axis=1)
            with self.subTest(side=side):
                self.assertGreaterEqual(np.count_nonzero(np.abs(gap)<extent[1]/8),2,
                                        'hand must hug the handle on this side')

    def test_every_solid_part_including_hand_arm_and_cuff_is_closed(self):
        for detail,mesh in self.meshes.items():
            vertices=np.round(np.asarray(mesh['vertices']),7)
            for part in mesh['parts']:
                with self.subTest(detail=detail,part=part['name']):
                    a=part['first_triangle'];b=a+part['triangle_count'];edges=Counter()
                    for face in mesh['faces'][a:b]:
                        p=[tuple(vertices[i]) for i in face]
                        for x,y in zip(p,p[1:]+p[:1]):edges[tuple(sorted((x,y)))]+=1
                    self.assertTrue(edges)
                    self.assertTrue(all(n==2 for n in edges.values()),'open surface exposes background')

    def test_sights_have_clear_center_channel_above_slide(self):
        mesh=self.meshes['view'];rear=np.array(mesh['anchors']['rear_sight']);front=np.array(mesh['anchors']['front_sight'])
        np.testing.assert_array_equal(rear[1:],front[1:])
        self.assertGreater(front[0]-rear[0],20)
        # The slide is below the sight ray and the rear wings straddle it.
        for part in mesh['parts']:
            if part['name'] not in ('slide','rear_sight_left','rear_sight_right'):continue
            a=part['first_triangle'];b=a+part['triangle_count']
            pts=np.asarray(mesh['vertices'])[np.asarray(mesh['faces'][a:b])].reshape(-1,3)
            if part['name']=='slide':self.assertLess(pts[:,2].max(),rear[2])
            else:self.assertTrue(pts[:,1].min()>0 or pts[:,1].max()<0)

    def test_all_held_poses_follow_original_rigid_motion_without_collapses(self):
        originals=json.loads((ROOT/'tools/assets/platoon-originals.json').read_text())
        for path,role in builder.MODELS.items():
            if role not in ('player','enemy'):continue
            with self.subTest(role=role):
                source=MD2.read(source_bytes(originals,'baseq2/'+path),source_compat=True)
                out=MD2.read(self.assets[path]);self.assertEqual(out.names,source.names)
                r,t,errors=rigid_transforms(source);self.assertLess(errors.max(),.03)
                matrix,offset,_=builder.placement(role)
                posed=np.asarray(self.meshes['world']['vertices'])@matrix+offset
                expected=np.asarray([posed@a+b for a,b in zip(r,t)])
                distance=np.linalg.norm(out.positions-expected,axis=2)
                limit=np.linalg.norm(out.scales,axis=1)/2+1e-5
                self.assertTrue(np.all(distance<=limit[:,None]))
                p=out.positions[:,out.faces]
                self.assertGreater(np.linalg.norm(np.cross(p[:,:,1]-p[:,:,0],p[:,:,2]-p[:,:,0]),axis=2).min(),1e-9)

    def test_tall_variant_and_existing_color_material_are_preserved(self):
        a=MD2.read(self.assets['models/monsters/soldier/weapon_blaster.md2'])
        b=MD2.read(self.assets['models/monsters/soldier/tall/weapon_blaster.md2'])
        self.assertEqual(a.names,b.names)
        expected=a.positions*1.2;expected[:,:,2]+=4.8
        np.testing.assert_allclose(b.positions,expected,atol=8e-6)
        pistol=np.asarray(Image.open(io.BytesIO(self.assets[builder.TEXTURES[1]])).convert('RGB'))
        from build_m16 import texture_bytes as shared_texture_bytes
        rifle=np.asarray(Image.open(io.BytesIO(shared_texture_bytes())).convert('RGB'))
        self.assertEqual(pistol.shape,rifle.shape)
        # Local serrations, rear stamp and creases may change. Other hand and
        # cuff tiles retain the existing soldier's material values exactly.
        for index in range(16):
            row,col=divmod(index,4)
            a=pistol[row*64:(row+1)*64,col*64:(col+1)*64]
            b=rifle[row*64:(row+1)*64,col*64:(col+1)*64]
            with self.subTest(atlas_tile=index):
                if index not in (4,5,10,11):np.testing.assert_array_equal(a,b)
                else:
                    np.testing.assert_allclose(np.median(a,axis=(0,1)),
                                               np.median(b,axis=(0,1)),atol=1)
        self.assertEqual(self.assets[builder.TEXTURES[0]],self.assets[builder.TEXTURES[1]])

    def test_entire_first_person_skin_accepts_the_selected_player_pigment(self):
        from build_color_variants import material_mask
        model = MD2.read(self.assets['models/weapons/v_blast/tris.md2'])
        self.assertEqual(model.skins, [builder.VIEW_SKIN])
        with Image.open(io.BytesIO(self.assets[builder.VIEW_SKIN])) as skin:
            mask,_ = material_mask(skin, builder.VIEW_SKIN, 'player')
            self.assertEqual(mask.getextrema(), (255,255))

    def test_legacy_rebuild_cannot_restore_old_pistol(self):
        import build_platoon
        config=json.loads(build_platoon.CONFIG.read_text())
        owned=build_platoon.procedural_paths(config)
        self.assertTrue(set(builder.MODELS)<=owned)
        manifest=json.loads(build_platoon.MANIFEST.read_text())
        self.assertFalse(set(builder.MODELS)&{e['path'] for e in manifest['models']})


if __name__=='__main__':unittest.main(verbosity=2)
