"""Build an isolated S-12 trial. No writes to baseq2 or release."""

import argparse
import io
import json
from pathlib import Path
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import build_m16 as m16
import build_color_variants as colors
from sculta_mesh import scene
import build_shotgun as shotgun
from shotgun_finish import atlas
from shotgun_sculta import convert, source, posed
from shotgun_geometry import pump_fractions

HERE = Path(__file__).resolve().parent
OUT = m16.ROOT / "build/shotgun-trial"


def model(detail):
    base = convert(detail, scene(source(detail), OUT / f"{detail}.sculta"))
    poses = {}
    for amount in set(
        pump_fractions("view", 40) + pump_fractions("player", 198) + pump_fractions("enemy", 475)
    ):
        mesh = posed(base, amount)
        poses[amount] = (mesh["vertices"], mesh["normals"])
    return poses, base[0]["faces"], base[0]["uvs"]


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    meshes = {key: model(key) for key in ("world", "view")}
    image = atlas()
    raw = io.BytesIO()
    image.save(raw, format="PNG")
    files = dict.fromkeys(shotgun.TEXTURES, raw.getvalue())
    palette, _ = colors.supported_palette()
    inventory = json.loads(m16.ORIGINALS.read_text())
    stats = {}
    for path, role in shotgun.MODELS.items():
        poses, faces, uv = meshes["view" if role == "view" else "world"]
        current = m16.MD2.read((m16.BASE / path).read_bytes())
        matrix, offset, rotation = shotgun.placement(role)
        names = current.names
        skin = current.skins[0]
        amounts = pump_fractions(role, len(names))
        positions = np.array([poses[i][0] @ matrix + offset for i in amounts])
        lighting = np.array([poses[i][1] @ rotation for i in amounts])
        if role in ("player", "enemy"):
            original = m16.MD2.read(m16.source_bytes(inventory, "baseq2/" + path), source_compat=True)
            rots, shifts, _ = m16.rigid_transforms(original)
            assert names == original.names
            positions = positions @ rots + shifts[:, None, :]
            lighting = lighting @ rots
        files[path], validation = m16.encode_md2(positions, lighting, faces, uv, [skin], names)
        if role != "pickup":
            for color in ["red"] if role == "enemy" else palette:
                variant, mask, _ = colors.recolor(
                    image, skin, "enemy" if role == "enemy" else "player", color, palette
                )
                assert mask.getextrema() == (255, 255)
                files[colors.variant_path(path, color)] = colors.png_bytes(variant)
        new = m16.MD2.read(files[path])
        assert new.names == current.names and new.skins == current.skins
        stats[path] = {"validation": validation}
        for label, md2 in [("current", current), ("trial", new)]:
            metrics = md2.stats()
            stats[path][label] = {
                k: metrics[k]
                for k in ("triangles", "position_vertices", "render_vertices", "frames", "file_bytes")
            }
        print(path, stats[path]["trial"])
        for key in ("triangles", "position_vertices", "render_vertices"):
            assert stats[path]["trial"][key] <= stats[path]["current"][key], (path, key)
        assert new.command_triangles == len(faces)
        assert all(skin in files for skin in new.skins)
        # Each packed corner must stay within half a quantization step per axis.
        assert np.all(np.abs(new.positions - positions) <= new.scales[:, None, :] / 2 + 1e-5)
    from build_soldier_height import CONFIG, transform_model

    config = json.loads(CONFIG.read_text())
    files["models/monsters/soldier/tall/weapon_shotgun.md2"] = transform_model(
        files["models/monsters/soldier/weapon_shotgun.md2"], config["scale"], config["foot_z"]
    )
    with ZipFile(OUT / "shotgun-trial.pkz", "w", ZIP_DEFLATED) as pack:
        for path, data in sorted(files.items()):
            target = OUT / "baseq2" / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            pack.writestr(ZipInfo(path), data, compress_type=ZIP_DEFLATED)
    (OUT / "stats.json").write_text(json.dumps(stats, indent=2) + "\n")


def review_package(directory=OUT, name="shotgun-trial.pkz"):
    # capture_m16.py takes a full main package, not the optional overlay.
    with (
        ZipFile(m16.ROOT / "release/baseq2/plastic-platoon.pk3") as base,
        ZipFile(directory / name) as trial,
        ZipFile(directory / "review.pk3", "w") as pack,
    ):
        assert set(trial.namelist()) <= set(base.namelist())
        for name in base.namelist():
            if name in trial.namelist():
                assert base.read(name) == (m16.BASE / name).read_bytes(), f"Stale release: {name}"
                pack.writestr(name, trial.read(name))
            else:
                pack.writestr(name, base.read(name))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--review-package", action="store_true", help="also stage a full package for engine captures"
    )
    args = parser.parse_args()
    build()
    if args.review_package:
        review_package()
