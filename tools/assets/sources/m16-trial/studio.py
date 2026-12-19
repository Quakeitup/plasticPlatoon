"""Render the two exported MD2 sets with matching studio lighting in Blender."""

from pathlib import Path
import sys
from types import SimpleNamespace
from mathutils import Vector
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import render_m16 as studio

ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / "build/m16-trial"

# Supply the repository normal table to the stock MD2 reader.
table = "src/client/refresh/constants/anorms.h"
(OUT / table).parent.mkdir(exist_ok=True, parents=True)
(OUT / table).write_bytes((ROOT / table).read_bytes())
args = SimpleNamespace(samples=6, scale=82)
for name, base in [("current", ROOT), ("new", OUT)]:
    for view in ("profile", "hands"):
        hands = view == "hands"
        width, height = (1400, 780) if hands else (1400, 530)
        s, c = studio.setup_scene(name + view, args, width, height)
        s.cycles.use_denoising = True
        s.render.film_transparent = True
        s.render.image_settings.color_mode = "RGBA"
        s.view_settings.look = "None"
        s.view_settings.exposure = 1.18
        s.world.node_tree.nodes["Background"].inputs[0].default_value = (0.86, 0.92, 1.0, 1.0)
        s.world.node_tree.nodes["Background"].inputs[1].default_value = 0.52
        model = "v_machn" if hands else "g_machn"
        obj = studio.load_model(s, base, f"models/weapons/{model}/tris.md2", name + view)
        bsdf = obj.data.materials[0].node_tree.nodes.get("Principled BSDF")
        bsdf.inputs["Roughness"].default_value = 0.43
        bsdf.inputs["Specular IOR Level"].default_value = 0.17
        if hands:
            center = Vector((22, -7.95, -12.4))
            offset = (-89, 140, 44)
            scale = 67
        else:
            center = Vector((0, -0.25, 16.25))
            offset = (0, 155, 12)
            scale = 78
        c.location = center + Vector(offset)
        studio.look_at(c, center)
        c.data.type = "ORTHO"
        c.data.ortho_scale = scale
        for i, (pos, power, radius, tint) in enumerate(
            [
                ((-30, 55, 80), 103000, 65, (1, 0.96, 0.87)),
                ((55, 45, 6), 34000, 52, (0.78, 0.88, 1)),
                ((22, -45, 40), 60000, 50, (0.93, 1, 0.82)),
            ]
        ):
            studio.light(s, str(i), center + Vector(pos), power, radius, center, tint)
        s.render.filepath = str(OUT / f"plate-{name}-{view}.png")
        bpy.ops.render.render(scene=s.name, write_still=True)
