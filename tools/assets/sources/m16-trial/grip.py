"""Make the hand comparison against the Sculta trial. Preserve its rifle and world files."""

import argparse
import io
import json
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

import numpy as np

import build
from build import HERE, OUT, colors, m16
from m16_finish import paint
from m16_sculta import add_grip as pose_hands

DEST = OUT / "grip"
VIEW = "models/weapons/v_machn/tris.md2"


def add_grip(mesh, coords):
    parts = build.scene((HERE / "hands.sculta").read_text(), DEST / "hands.sculta")
    pose_hands(mesh, coords, parts)


def main(review):
    DEST.mkdir(exist_ok=True, parents=True)
    with ZipFile(OUT / "m16-trial.pkz") as source:
        files = {path: source.read(path) for path in source.namelist()}
    baseline = m16.MD2.read(files[VIEW])
    v, n, f, uv = build.model("view", add_grip)
    matrix, offset, rotation = m16.placement("view")
    files[VIEW], checks = m16.encode_md2(
        (v @ matrix + offset)[None], (n @ rotation)[None], f, uv, baseline.skins, baseline.names
    )
    new = m16.MD2.read(files[VIEW])
    arm = build.Mesh()
    build.add_hands(arm)
    rifle_vertices = baseline.positions.shape[1] - len(arm.vertices)
    rifle_faces = len(baseline.faces) - len(arm.faces)
    assert np.array_equal(new.positions[:, :rifle_vertices], baseline.positions[:, :rifle_vertices])
    assert np.array_equal(new.normals[:, :rifle_vertices], baseline.normals[:, :rifle_vertices])
    assert np.array_equal(new.faces[:rifle_faces], baseline.faces[:rifle_faces])
    assert np.array_equal(new.uvs[:rifle_faces], baseline.uvs[:rifle_faces])
    assert len(f) <= 960 and len(v) < 1024
    skin = baseline.skins[0]
    image = paint()
    data = io.BytesIO()
    image.save(data, format="PNG")
    files[skin] = data.getvalue()
    palette, _ = colors.supported_palette()
    for color in palette:
        variant, mask, _ = colors.recolor(image, skin, "player", color, palette)
        assert mask.getextrema() == (255, 255)
        files[colors.variant_path(VIEW, color)] = colors.png_bytes(variant)
    stats = {}
    for label, md2 in [("original", baseline), ("revised", new)]:
        meta = md2.stats()
        stats[label] = {
            key: meta[key]
            for key in ("triangles", "render_vertices", "position_vertices", "frames", "file_bytes")
        }
        stats[label]["arms_and_hands"] = len(md2.faces) - rifle_faces
    stats["validation"] = checks
    print(stats)
    (DEST / "stats.json").write_text(json.dumps(stats, indent=2) + "\n")
    with ZipFile(DEST / "m16-grip.pkz", "w") as pack:
        for path, data in sorted(files.items()):
            target = DEST / "baseq2" / path
            target.parent.mkdir(exist_ok=True, parents=True)
            target.write_bytes(data)
            pack.writestr(ZipInfo(path), data, compress_type=ZIP_DEFLATED)
    if review:
        build.review_package(DEST, "m16-grip.pkz")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--review-package", action="store_true")
    main(parser.parse_args().review_package)
