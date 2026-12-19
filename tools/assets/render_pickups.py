"""Render the MD2s in build/pickup-review/before/baseq2 and baseq2 using Blender."""
import json
import math
from pathlib import Path
import sys
from types import SimpleNamespace

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import render_m16 as studio

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'build/pickup-review'
BEFORE = OUT / 'before'
ROWS = [
    ('GL rounds', 'ammo/gl_ammo/medium'), ('Mortar rounds', 'ammo/mortar'),
    ('Hand grenades', 'ammo/grenades/medium'), ('Proximity mines', 'ammo/prox_mines'),
    ('Light bullets', 'ammo/light_bullets'), ('Heavy bullets', 'ammo/bullets/medium'),
    ('Shotgun shells', 'ammo/shells/medium'), ('Sniper rounds', 'ammo/slugs/medium'),
    ('Rockets', 'ammo/rockets/medium'), ('Flame fuel', 'ammo/cells/medium'),
    ('Armor shard', 'armor/shard'), ('Jacket armor', 'armor/jacket'),
    ('Combat armor', 'armor/combat'), ('Body armor', 'armor/body'),
    ('Small health', 'healing/stimpack'), ('Medium health', 'healing/medium'),
    ('Large health', 'healing/large'), ('Mega health', 'mega_h'),
    ('Adrenaline', 'adrenal'), ('Power cube', 'keys/power'),
    ('Sprue', 'sprues/single.md2'), ('Sprue pack', 'sprues'),
]
TABLE = 'src/client/refresh/constants/anorms.h'
(BEFORE / TABLE).parent.mkdir(exist_ok=True, parents=True)
(BEFORE / TABLE).write_bytes((ROOT / TABLE).read_bytes())

width, height = 396, 290
scene, camera = studio.setup_scene('Pickups', SimpleNamespace(samples=3, scale=100),
                                   4*width, len(ROWS)//2*height)
scene.cycles.use_denoising = True
scene.render.film_transparent = True
scene.render.image_settings.color_mode = 'RGBA'
scene.view_settings.look = 'None'
scene.view_settings.exposure = .42
light = scene.world.node_tree.nodes['Background'].inputs
light[0].default_value = (.89, .94, 1., 1.)
light[1].default_value = .56
camera.data.type = 'ORTHO'
camera.data.ortho_scale = len(ROWS)//2 * height/10
camera.location = (0, -460, 0)
studio.look_at(camera, (0, 0, 0))
for name, pos, power, color in [('Key', (-3,-5,6), 2.25, (1,.95,.85)),
                                ('Rim', (4,2,4), 2.3, (.75,.86,1.))]:
    data = bpy.data.lights.new(name, 'SUN')
    data.energy = power
    data.color = color
    data.angle = math.radians(25)
    sun = bpy.data.objects.new(name, data)
    scene.collection.objects.link(sun)
    sun.location = pos
    studio.look_at(sun, (0,0,0))
stats = []
for index, (label, stem) in enumerate(ROWS):
    path = 'models/items/' + (stem if stem.endswith('.md2') else stem + '/tris.md2')
    old = path.replace('ammo/mortar/', 'ammo/gl_ammo/medium/')
    objects = []
    for root, file in [(BEFORE, old), (ROOT, path)]:
        obj = studio.load_model(scene, root, file, label)
        shader = obj.data.materials[0].node_tree.nodes['Principled BSDF']
        shader.inputs['Roughness'].default_value = .47
        shader.inputs['Specular IOR Level'].default_value = .19
        elevation = 35 if stem in ('ammo/prox_mines', 'healing/medium') else 19
        yaw = 67 if stem == 'ammo/cells/medium' else 23
        view = Matrix.Rotation(math.radians(elevation), 3, 'X') @ Matrix.Rotation(math.radians(yaw), 3, 'Z')
        obj.rotation_euler = view.to_euler()
        points = [obj.rotation_euler.to_matrix() @ v.co for v in obj.data.vertices]
        lo, hi = [Vector([fn(axis) for axis in zip(*points)]) for fn in (min, max)]
        size = hi - lo
        factor = min(width/size.x, height/size.z)*.083
        objects.append((obj, (lo+hi)*.5, factor))
    stats.append([label, *[len(item[0].data.polygons) for item in objects]])
    for col, (obj, center, factor) in enumerate(objects):
        # Fit the two designs together. The old mortar slot used the much
        # smaller GL cartridge, so frame that one independently.
        if stem != 'ammo/mortar':
            factor = min(x[-1] for x in objects)
        obj.scale = (factor,)*3
        x = (2*(index%2)+col-1.5)*width/10
        z = ((len(ROWS)//2-1)/2-index//2)*height/10
        obj.location = Vector((x, 0, z)) - center*factor
(OUT / 'counts.json').write_text(json.dumps(stats, indent=2))
scene.render.filepath = str(OUT / 'sheet.png')
bpy.ops.render.render(write_still=True, scene=scene.name)
