"""Blender studio views of both decoded MD2s. Render from the same angle per row."""

from pathlib import Path
import sys
from types import SimpleNamespace
from mathutils import Vector
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import render_m16 as studio

ROOT = Path(__file__).resolve().parents[4]
DEST = ROOT / "build/sshotgun-trial"
table = "src/client/refresh/constants/anorms.h"
for folder in (DEST,):
    (folder / table).parent.mkdir(exist_ok=True, parents=True)
    (folder / table).write_bytes((ROOT / table).read_bytes())
views = {
    "world": ((0, 0, 15.19), (-25, 150, 34), 48.8, 325),
    "grip": ((24.85, -7.2, -12.57), (-62, 150, 43), 44.5, 480),
    "twin": ((46.1, -7.2, -10.0), (195, -99, 60), 29.5, 464),
}
args = SimpleNamespace(samples=4, scale=100)
request = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else views
for key in (k for k in request if k in views):
    pivot, offset, field, height = views[key]
    width = 1000
    s, c = studio.setup_scene("Grip " + key, args, width, height)
    s.cycles.use_denoising = True
    s.render.film_transparent = True
    s.render.image_settings.color_mode = "RGBA"
    s.view_settings.look = "None"
    s.view_settings.exposure = 1.15
    s.world.node_tree.nodes["Background"].inputs[0].default_value = (0.86, 0.92, 1.0, 1.0)
    s.world.node_tree.nodes["Background"].inputs[1].default_value = 0.58
    center = Vector(pivot)
    c.location = center + Vector(offset)
    studio.look_at(c, center)
    c.data.type = "ORTHO"
    c.data.ortho_scale = field
    side = 1 if offset[1] > 0 else -1
    for i, (pos, power, radius, tint) in enumerate(
        [
            ((-24, side * 60, 68), 93000, 70, (1, 0.96, 0.88)),
            ((49, side * 44, -32), 39000, 55, (0.78, 0.9, 1)),
            ((18, -side * 45, 40), 76000, 54, (0.93, 1, 0.82)),
        ]
    ):
        studio.light(s, str(i), center + Vector(pos), power, radius, center, tint)
    for name, folder in [("original", ROOT), ("revised", DEST)]:
        if "revised-only" in sys.argv and name == "original":
            continue
        if "original-only" in sys.argv and name == "revised":
            continue
        code = "g_shotg2" if key == "world" else "v_shotg2"
        obj = studio.load_model(s, folder, f"models/weapons/{code}/tris.md2", name + key)
        bsdf = obj.data.materials[0].node_tree.nodes.get("Principled BSDF")
        bsdf.inputs["Roughness"].default_value = 0.44
        bsdf.inputs["Specular IOR Level"].default_value = 0.18
        s.render.filepath = str(DEST / f"{key}-{name}.png")
        bpy.ops.render.render(scene=s.name, write_still=True)
        obj.hide_render = True
