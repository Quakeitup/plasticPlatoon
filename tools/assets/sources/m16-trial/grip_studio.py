"""Blender studio views of both decoded MD2s. Render from the same angle per row."""

from pathlib import Path
import sys
from types import SimpleNamespace
from mathutils import Vector
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import render_m16 as studio

ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / "build/m16-trial"
DEST = OUT / "grip"
table = "src/client/refresh/constants/anorms.h"
for folder in (OUT, DEST):
    (folder / table).parent.mkdir(exist_ok=True, parents=True)
    (folder / table).write_bytes((ROOT / table).read_bytes())
# Camera centers in art coordinates.
views = {
    "support": ((59.4, 0, -2.3), (48, -130, -44), 29, 460),
    "trigger": ((31.7, -1.2, -8.1), (39, -155, -29), 26, 460),
    "thumb": ((55.8, 2, -3.5), (-60, 140, 36), 32, 460),
    "arm": ((47, 0, -10.4), (-84, 160, 48), 99, 423),
}
args = SimpleNamespace(samples=5, scale=100)
request = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else views
for key in request:
    pivot, offset, field, height = views[key]
    width = 800
    s, c = studio.setup_scene("Grip " + key, args, width, height)
    s.cycles.use_denoising = True
    s.render.film_transparent = True
    s.render.image_settings.color_mode = "RGBA"
    s.view_settings.look = "None"
    s.view_settings.exposure = 1.15
    s.world.node_tree.nodes["Background"].inputs[0].default_value = (0.86, 0.92, 1.0, 1.0)
    s.world.node_tree.nodes["Background"].inputs[1].default_value = 0.58
    center = Vector(pivot) * 0.6555958086 + Vector((-9.061456, -7.95, -5.778338))
    c.location = center + Vector(offset)
    studio.look_at(c, center)
    c.data.type = "ORTHO"
    c.data.ortho_scale = field * 0.6555958086
    side = 1 if offset[1] > 0 else -1
    for i, (pos, power, radius, tint) in enumerate(
        [
            ((-24, side * 60, 68), 93000, 70, (1, 0.96, 0.88)),
            ((49, side * 44, -32), 39000, 55, (0.78, 0.9, 1)),
            ((18, -side * 45, 40), 76000, 54, (0.93, 1, 0.82)),
        ]
    ):
        studio.light(s, str(i), center + Vector(pos), power, radius, center, tint)
    for name, folder in [("original", OUT), ("revised", DEST)]:
        obj = studio.load_model(s, folder, "models/weapons/v_machn/tris.md2", name + key)
        bsdf = obj.data.materials[0].node_tree.nodes.get("Principled BSDF")
        bsdf.inputs["Roughness"].default_value = 0.44
        bsdf.inputs["Specular IOR Level"].default_value = 0.18
        s.render.filepath = str(DEST / f"{key}-{name}.png")
        bpy.ops.render.render(scene=s.name, write_still=True)
        obj.hide_render = True
