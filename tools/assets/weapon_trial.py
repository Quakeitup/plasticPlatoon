"""Stage weapon exports for isolated engine comparisons."""

import io
import json
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from PIL import Image

import build_color_variants as colors
from build_m16 import ROOT, BASE
from md2_assets import MD2


def package(out, files, review=False):
    files = dict(files)
    palette, _ = colors.supported_palette()
    stats = {}
    for path in list(files):
        if not path.endswith(".md2"):
            continue
        current = MD2.read((BASE / path).read_bytes())
        trial = MD2.read(files[path])
        assert trial.names == current.names and trial.skins == current.skins
        assert trial.command_triangles == len(trial.faces)
        (skin,) = trial.skins
        image = Image.open(io.BytesIO(files[skin])).convert("RGB")
        assert image.size == (256, 256)
        if not path.startswith("models/weapons/g_"):
            for color in palette:
                variant, mask, _ = colors.recolor(image, skin, "player", color, palette)
                assert mask.getextrema() == (255, 255)
                files[colors.variant_path(path, color)] = colors.png_bytes(variant)
        keys = ("triangles", "position_vertices", "render_vertices", "frames", "file_bytes")
        stats[path] = {}
        for label, model in (("current", current), ("trial", trial)):
            metrics = model.stats()
            stats[path][label] = {key: metrics[key] for key in keys}
        print(path, stats[path]["trial"])
        for key in keys[:3]:
            assert stats[path]["trial"][key] <= stats[path]["current"][key], (path, key)
    out.mkdir(exist_ok=True, parents=True)
    with ZipFile(out / (out.name + ".pkz"), "w") as overlay:
        for name, data in sorted(files.items()):
            target = out / "baseq2" / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            overlay.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED)
    (out / "stats.json").write_text(json.dumps(stats, indent=2) + "\n")
    if review:
        # Capture tools expect the main pack in a private runtime directory.
        with (
            ZipFile(ROOT / "release/baseq2/plastic-platoon.pk3") as base,
            ZipFile(out / "review.pk3", "w") as staged,
        ):
            assert set(files) <= set(base.namelist())
            for name in base.namelist():
                if name in files:
                    assert base.read(name) == (BASE / name).read_bytes(), f"Stale release: {name}"
                    staged.writestr(name, files[name])
                else:
                    staged.writestr(name, base.read(name))
