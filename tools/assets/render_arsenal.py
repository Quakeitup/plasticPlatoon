"""Render pickup and first-person MD2s on matched cameras for the six remaining heavy weapons."""

from pathlib import Path
import sys
from types import SimpleNamespace

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import render_m16 as studio

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/arsenal"
# Normal table for the unpacked baseline.
table = "src/client/refresh/constants/anorms.h"
(OUT / "before" / table).parent.mkdir(exist_ok=True, parents=True)
(OUT / "before" / table).write_bytes((ROOT / table).read_bytes())
CAMERAS = {
    "chain": ((-23, 165, 30), 340),
    "rail": ((-28, 165, 29), 358),
    "launch": ((-36, 165, 36), 345),
    "rocket": ((-42, 165, 34), 340),
    "hyperb": ((-26, 165, 51), 461),
    "bfg": ((-118, 148, 47), 728),
}


def frame(camera, direction, vertices, aspect):
    # Fit the original pickup, keeping pixel scale fixed in the second render.
    camera.location = Vector(direction)
    studio.look_at(camera, (0, 0, 0))
    rotation = camera.rotation_euler.to_matrix()
    local = [rotation.transposed() @ Vector(v) for v in vertices]
    lo, hi = (Vector(map(f, zip(*local))) for f in (min, max))
    span = hi - lo
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = max(span.x, span.y * aspect) * 1.12
    center = rotation @ ((lo + hi) * 0.5)
    camera.location += center
    return center


def render(tag, item, grip):
    direction, height = CAMERAS[item]
    if grip:
        direction = (-74, 165, 42) if item != "bfg" else (70, 155, 35)
        width, height = 770, 404 if item != "bfg" else 595
    else:
        width = 912
    scene, camera = studio.setup_scene(
        tag + item, SimpleNamespace(samples=3 if grip else 4, scale=100), width, height
    )
    scene.cycles.use_denoising = True
    scene.render.film_transparent = True
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 1.12
    light = scene.world.node_tree.nodes["Background"].inputs
    light[0].default_value = (0.86, 0.92, 1.0, 1.0)
    light[1].default_value = 0.56
    prefix = "v" if grip else "g"
    path = f"models/weapons/{prefix}_{item}/tris.md2"
    baseline, *_ = studio.read_md2(OUT / "before/baseq2" / path, 0)
    center = frame(camera, direction, baseline, width / height)
    obj = studio.load_model(scene, OUT / tag if tag == "before" else ROOT, path, tag + item)
    material = obj.data.materials[0].node_tree.nodes.get("Principled BSDF")
    material.inputs["Roughness"].default_value = 0.44
    material.inputs["Specular IOR Level"].default_value = 0.18
    for i, (pos, power, radius, tint) in enumerate(
        [
            ((-46, 76, 102), 158000, 85, (1, 0.96, 0.88)),
            ((61, 51, -24), 53000, 70, (0.78, 0.9, 1)),
            ((29, -67, 64), 123000, 62, (0.93, 1, 0.82)),
        ]
    ):
        studio.light(scene, str(i), center + Vector(pos), power, radius, center, tint)
    suffix = "-grip" if grip else ""
    scene.render.filepath = str(OUT / f"{tag}-{item}{suffix}.png")
    bpy.ops.render.render(scene=scene.name, write_still=True)


tag, *items = sys.argv[sys.argv.index("--") + 1 :]
grip = "--grip" in items
if grip:
    items.remove("--grip")
for item in items or CAMERAS:
    for version in ("before", "after") if tag == "both" else (tag,):
        render(version, item, grip)
