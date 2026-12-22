"""Render contact sheets from the decoded game assets with the shared CPU rasterizer."""

from dataclasses import replace
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from build_zombie import ROOT, PREVIEW, SKIN
from md2_assets import MD2, raster


def sheet(filename, rows):
    background = (171, 180, 192)
    canvas = Image.new("RGB", (len(rows[0])*244, len(rows)*258), background)
    draw = ImageDraw.Draw(canvas)
    models = {}
    texture = Image.open(ROOT / "baseq2" / SKIN)
    for y, row in enumerate(rows):
        for x, (key, frame, angle) in enumerate(row):
            if key not in models:
                models[key] = MD2.read((ROOT / f"baseq2/models/zombie/{key}.md2").read_bytes())
            model = models[key]
            pose = replace(model, positions=model.positions[frame:frame+1],
                           normals=model.normals[frame:frame+1])
            points = pose.positions[0]
            center = (points.max(axis=0) + points.min(axis=0)) / 2
            radius = np.linalg.norm(points-center, axis=1).max()
            image, mask = raster(pose, texture, angle, 480, (center, radius),
                                 elevation=9, cull_front=True)
            cell = Image.new("RGB", image.size, background)
            cell.paste(image, mask=Image.fromarray(mask))
            canvas.paste(cell.resize((240, 240), Image.Resampling.LANCZOS), (x*244, y*258))
            draw.text((x*244+12, y*258+234), f"{key}   {frame}   {model.stats()['frame_names'][frame]}",
                      fill="#242634")
    PREVIEW.mkdir(parents=True, exist_ok=True)
    canvas.save(PREVIEW / filename)


def strikes():
    """Perspective framing check at 90 degrees horizontal, 16:9."""
    texture = Image.open(ROOT / "baseq2" / SKIN)
    rows = (("claws", (0, 3, 9, 15)), ("fists", (0, 3, 9, 15)),
            ("claws", (1, 2, 3, 4)), ("claws", (7, 8, 9, 10)),
            ("claws", (13, 14, 15, 16)), ("fists", (19, 20, 21, 22)))
    canvas = Image.new("RGB", (4*416, len(rows)*264), "#abb4c0")
    draw = ImageDraw.Draw(canvas)
    for row, (key, frames) in enumerate(rows):
        model = MD2.read((ROOT / f"baseq2/models/zombie/{key}.md2").read_bytes())
        for col, frame in enumerate(frames):
            # Pre-project positions for the shared orthographic rasterizer.
            # The offscreen ends of the sleeves extend behind the eye.
            local = model.positions[frame:frame+1].copy()
            depth = np.maximum(1., local[:, :, 0])
            local[:, :, 0] = -1/depth
            local[:, :, 1:] /= depth[:, :, None]
            pose = replace(model, positions=local, normals=model.normals[frame:frame+1])
            image, mask = raster(pose, texture, 180, 800, (0, .86), elevation=0, cull_front=True)
            cell = Image.new("RGB", image.size, "#abb4c0")
            cell.paste(image, mask=Image.fromarray(mask))
            cell = cell.crop((0, 175, 800, 625)).resize((400, 225), Image.Resampling.LANCZOS)
            x, y = col*416+8, row*264+8
            canvas.paste(cell, (x, y))
            draw.rectangle((x, y, x+400, y+225), outline="#8193a9")
            draw.ellipse((x+198, y+110, x+202, y+114), fill="#ffffff", outline="#172135")
            draw.text((x+4, y+232), f"{key}   {model.stats()['frame_names'][frame]}", fill="#242634")
    PREVIEW.mkdir(parents=True, exist_ok=True)
    canvas.save(PREVIEW / "strikes.png")


if __name__ == "__main__":
    strikes()
    for key in ("body", "monster"):
        sheet(key + "-poses.png", [[(key, i, angle) for i, angle in row] for row in (
            ((0, 0), (0, -43), (0, -90), (0, 155), (42, -60)),
            ((47, -46), (49, -47), (49, -86), (68, -62), (135, -43)),
            ((199, -38), (200, -38), (200, -90), (183, -81), (197, -42)),
        )])
    sheet("attacks.png", [
        [(key, base + i, angle) for i in range(1, 6)]
        for key, base, angle in (("body", 214, -24), ("body", 46, -24), ("body", 206, -24),
                                 ("monster", 46, -24), ("monster", 206, -24),
                                 ("monster", 214, -24), ("monster", 198, -52))
    ])
    sheet("deaths.png", [
        [(key, frame, angle) for frame in frames]
        for angle, frames in ((-76, (178, 180, 181, 182, 183)),
                              (8, (184, 186, 187, 188, 189)),
                              (-59, (190, 193, 195, 196, 197)),
                              (-70, range(173, 178)))
        for key in ("body", "monster")
    ])
    sheet("powers.png", [
        [("wings", i, -23) for i in (0, 2, 4, 6)],
        [("claws", i, -143) for i in (0, 3, 9, 15)],
        [(hand, frame, -49) for hand in ("left", "right") for frame in (0, 1)],
        [("fists", i, -143) for i in (0, 3, 9, 15)],
        [(hand, frame, -49) for hand in ("fist_l", "fist_r") for frame in (0, 1)],
        [("tentacle", 0, -68), ("grabber", 3, -60), ("spore", 0, 35), ("boulder", 0, -35)],
        [("climbing_claw", 0, angle) for angle in (180, -143, -90)] + [("sinew", 47, -90)],
    ])
