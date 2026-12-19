"""Render matched views from the previous and installed vehicle MD2s in Blender."""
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
AIRCRAFT = '--aircraft' in sys.argv
OUT = ROOT / ('build/aircraft-review' if AIRCRAFT else 'build/vehicle-review')
BEFORE = OUT / 'before'
TABLE = 'src/client/refresh/constants/anorms.h'
(BEFORE / TABLE).parent.mkdir(exist_ok=True, parents=True)
(BEFORE / TABLE).write_bytes((ROOT / TABLE).read_bytes())


def rotation(axis, angle):
    return Matrix.Rotation(math.radians(angle), 3, axis)


# Transform only at the pivots used by the client. No mesh, UV or skin edits.
TANK = [('hull', (0, 0, 0), Matrix.Identity(3)),
        ('turret', (0, 0, 24), rotation('Z', -6) @ rotation('Y', -4))]
HELI = [('body', (0, 0, 0), Matrix.Identity(3)),
        ('main_rotor', (0, 0, 48), rotation('Z', 9)),
        ('tail_rotor', (-88, 8, 16), rotation('Y', 24))]
ROWS = [('tank', TANK, -40, 19), ('helicopter', HELI, -148, 14)]

def linked_rotor(phase):
    # PP_Boss2RotorTransform maps the offset model axle onto the body socket.
    spin = rotation('Z', phase)
    offset = Vector((-3.9, .5, 81.3)) - spin @ Vector((0, .25, 81.3))
    return [('body', (0, 0, 0), Matrix.Identity(3)), ('main_rotor', offset, spin)]


if AIRCRAFT:
    ROWS = [('boss', linked_rotor(16), -32, 14), ('dropship', linked_rotor(18), -150, 15)]

width, height = 872, 504
scene, camera = studio.setup_scene('Vehicles', SimpleNamespace(samples=5, scale=100),
                                   width*2, height*2)
scene.cycles.use_denoising = True
scene.render.film_transparent = True
scene.render.image_settings.color_mode = 'RGBA'
scene.view_settings.look = 'None'
scene.view_settings.exposure = .46
light = scene.world.node_tree.nodes['Background'].inputs
light[0].default_value = (.89, .94, 1., 1.)
light[1].default_value = .62
camera.data.type = 'ORTHO'
camera.data.ortho_scale = width*2/10
camera.location = (0, -460, 0)
studio.look_at(camera, (0, 0, 0))
for name, pos, power, color in [('Key', (-3,-5,6), 2.5, (1.,.95,.85)),
                                ('Rim', (4,2,4), 2.3, (.75,.86,1.))]:
    data = bpy.data.lights.new(name, 'SUN')
    data.energy = power
    data.color = color
    data.angle = math.radians(24)
    sun = bpy.data.objects.new(name, data)
    scene.collection.objects.link(sun)
    sun.location = pos
    studio.look_at(sun, (0, 0, 0))

stats = {}
for row, (kind, parts, yaw, elevation) in enumerate(ROWS):
    view = rotation('X', elevation) @ rotation('Z', yaw)
    vehicles = []
    for root in (BEFORE, ROOT):
        pieces, points = [], []
        for stem, pivot, spin in parts:
            directory = 'vehicles/platoon_dropship' if kind == 'dropship' else f'monsters/plastic_{kind}'
            path = f'models/{directory}/{stem}.md2'
            obj = studio.load_model(scene, root, path, stem)
            shader = obj.data.materials[0].node_tree.nodes['Principled BSDF']
            shader.inputs['Roughness'].default_value = .44
            shader.inputs['Specular IOR Level'].default_value = .22
            obj.rotation_euler = (view @ spin).to_euler()
            offset = view @ Vector(pivot)
            pieces.append((obj, offset))
            points.extend(view @ spin @ v.co + offset for v in obj.data.vertices)
        lo, hi = [Vector([fn(axis) for axis in zip(*points)]) for fn in (min, max)]
        size = hi - lo
        vehicles.append((pieces, (lo+hi)*.5, min(width/size.x, height/size.z)*.092))
    factor = min(v[-1] for v in vehicles)
    stats[kind] = []
    for col, (pieces, center, _) in enumerate(vehicles):
        origin = Vector(((col-.5)*width/10, 0, (.5-row)*height/10))
        for obj, offset in pieces:
            obj.scale = (factor,)*3
            obj.location = origin + (offset-center)*factor
        stats[kind].append(sum(len(obj.data.polygons) for obj, _ in pieces))
(OUT / 'counts.json').write_text(json.dumps(stats, indent=2))
scene.render.filepath = str(OUT / 'sheet.png')
bpy.ops.render.render(write_still=True, scene=scene.name)
