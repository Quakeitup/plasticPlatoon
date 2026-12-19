"""Build an isolated M16 experiment. No writes to baseq2 or release."""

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
from m16_geometry import Mesh, add_hands
from m16_finish import atlas
from m16_sculta import add_rifle
from sculta_mesh import scene

HERE = Path(__file__).resolve().parent
OUT = m16.ROOT / "build/m16-trial"


def sculta(detail):
    source = (HERE / "world.sculta").read_text()
    if detail == "view":
        source += (HERE / "view.sculta").read_text()
    yield from scene(source, OUT / f"{detail}.sculta")


def model(detail, hands=None):
    mesh = Mesh()
    coords = []
    add_rifle(mesh, coords, sculta(detail))
    if detail == "view":
        if hands is None:
            add_hands(mesh)
        else:
            hands(mesh, coords)
    result = mesh.finish(detail)
    uv = m16.atlas_uvs(result)
    uv[: len(coords)] = coords
    assert np.isfinite(uv).all() and uv.min() >= 0 and uv.max() <= 1
    return np.array(mesh.vertices), np.array(result["normals"]), np.array(mesh.faces), uv


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    meshes = {key: model(key) for key in ("world", "view")}
    image = atlas()
    raw = io.BytesIO()
    image.save(raw, format="PNG")
    files = dict.fromkeys(m16.TEXTURES, raw.getvalue())
    palette, _ = colors.supported_palette()
    inventory = json.loads(m16.ORIGINALS.read_text())
    stats = {}
    for path, role in m16.MODELS.items():
        vertices, normals, faces, uv = meshes["view" if role == "view" else "world"]
        original = m16.MD2.read(m16.source_bytes(inventory, "baseq2/" + path), source_compat=True)
        matrix, offset, rotation = m16.placement(role)
        pose = vertices @ matrix + offset
        directions = normals @ rotation
        skin = m16.TEXTURES[{"pickup": 1, "view": 2}.get(role, 0)]
        if role in ("player", "enemy"):
            rots, shifts, _ = m16.rigid_transforms(original)
            positions = pose @ rots + shifts[:, None, :]
            lighting = directions @ rots
            names = original.names
        else:
            positions, lighting, names = pose[None], directions[None], original.names[:1]
        files[path], validation = m16.encode_md2(positions, lighting, faces, uv, [skin], names)
        if role != "pickup":
            for color in ["red"] if role == "enemy" else palette:
                variant, mask, _ = colors.recolor(
                    image, skin, "enemy" if role == "enemy" else "player", color, palette
                )
                assert mask.getextrema() == (255, 255)
                files[colors.variant_path(path, color)] = colors.png_bytes(variant)
        current = m16.MD2.read((m16.BASE / path).read_bytes())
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
        # Original pre-Sculta budgets. The installed rifle now includes the second hand study.
        limits = (892, 750, 1151) if role == "view" else (364, 348, 543)
        for key, limit in zip(("triangles", "position_vertices", "render_vertices"), limits):
            assert stats[path]["trial"][key] <= limit, (path, key)
        assert new.command_triangles == len(faces)
        assert all(skin in files for skin in new.skins)
        # Each packed corner must stay within half a quantization step per axis.
        assert np.all(np.abs(new.positions - positions) <= new.scales[:, None, :] / 2 + 1e-5)
    from build_soldier_height import CONFIG, transform_model

    config = json.loads(CONFIG.read_text())
    files["models/monsters/soldier/tall/weapon_machinegun.md2"] = transform_model(
        files["models/monsters/soldier/weapon_machinegun.md2"], config["scale"], config["foot_z"]
    )
    with ZipFile(OUT / "m16-trial.pkz", "w", ZIP_DEFLATED) as pack:
        for path, data in sorted(files.items()):
            target = OUT / "baseq2" / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            pack.writestr(ZipInfo(path), data, compress_type=ZIP_DEFLATED)
    (OUT / "stats.json").write_text(json.dumps(stats, indent=2) + "\n")


def review_package(directory=OUT, name="m16-trial.pkz"):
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
