"""Shared Sculta importer and MD2 animation builder for the installed insects."""

from pathlib import Path
import hashlib
import io
import json
import numpy as np
from md2_assets import ROOT, MD2, normal_table
from sculta_mesh import scene, read_parts
from insect_trial_pose import pose, deform, corpse, LEGS
from build_m16 import encode_md2


SRC = Path(__file__).parent / "sources/insect-trial"
OUT = ROOT / "build/insect-review"
MODELS = Path("models/monsters")
BUILDERS = ("ant", "spider")


def assembly(bug, rest):
    source = (SRC / "common.sculta").read_text() + (SRC / (bug + "-body.sculta")).read_text()
    lines = [source, "# Articulated assemblies in the rest pose."]
    for name, (_, origin, length, pitch, yaw) in rest[1].items():
        part = "upper" if name.startswith("Upper") else "lower"
        move = ",".join(f"{v:.6f}" for v in origin)
        lines.append(
            f'{name} = {part}({length:.6f}) | rot(0,{pitch:.6f},{yaw:.6f}) | move({move}) | mat("{name}",color=(0.18,0.19,0.21))'
        )
    for side, s in [("L", 1), ("R", -1)]:
        for i, (*_, x, y) in enumerate(LEGS[bug]):
            tag = f"Toe{side}{i}"
            z = -22.5 if bug == "ant" else -22.1
            lines.append(f'{tag} = toe({s}) | move({x},{s * y},{z}) | mat("{tag}",color=(0.12,0.13,0.15))')
    return "\n".join(lines) + "\n"


def geometry(bug, export=False):
    rest = pose(bug)
    source = assembly(bug, rest)
    inputs = ["common.sculta", f"{bug}-body.sculta", f"{bug}.sculta", f"{bug}.glb"]
    manifest = SRC / "exports.json"
    if export:
        OUT.mkdir(exist_ok=True, parents=True)
        list(scene(source, OUT / f"{bug}.sculta"))
        for name in inputs[2:]:
            (SRC / name).write_bytes((OUT / name).read_bytes())
    hashes = {name: hashlib.sha256((SRC / name).read_bytes()).hexdigest() for name in inputs}
    pinned = json.loads(manifest.read_text())
    if export:
        pinned.update(hashes)
        manifest.write_text(json.dumps(pinned, sort_keys=True, indent=2) + "\n")
    if source != (SRC / f"{bug}.sculta").read_text() or any(pinned.get(k) != v for k, v in hashes.items()):
        raise ValueError(f"Stale {bug} source or GLB. Rebuild with --export-sculta.")
    parts = read_parts(SRC / f"{bug}.glb")
    merged = []
    for name, p, f in parts:
        points, indices = np.unique(p, axis=0, return_inverse=True)
        merged.append((name, points, indices.reshape(-1)[f]))
    return rest, merged


def normals(p, faces, caps):
    tri = p[faces]
    n = np.zeros_like(p)
    for i in range(3):
        a = tri[:, (i + 1) % 3] - tri[:, i]
        b = tri[:, (i + 2) % 3] - tri[:, i]
        cross = np.cross(a, b)
        length = np.linalg.norm(cross, axis=1)
        angle = np.arctan2(length, (a * b).sum(axis=1))
        angle[caps] *= 1.13
        np.add.at(n, faces[:, i], cross * (angle / length)[:, None])
    return n / np.linalg.norm(n, axis=1)[:, None]


def bake(bug, frames, skin_path, export=False):
    from insect_trial_skin import texture, unwrap

    rest, parts = geometry(bug, export)
    faces = []
    uvs = []
    caps = []
    start = 0
    for name, points, tris in parts:
        uv, cap = unwrap(name, points, tris, rest[1])
        # Start strips at the underside seam.
        order = np.lexsort((uv[:, :, 1].mean(axis=1), uv[:, :, 0].min(axis=1), cap))
        tris, uv, cap = tris[order], uv[order], cap[order]
        faces.extend(tris + start)
        caps.extend(cap)
        uvs.extend(uv)
        start += len(points)
    faces = np.array(faces)
    names = []
    positions = []
    directions = []
    for kind, count in frames:
        for i in range(count):
            frame = pose(bug, kind, i, count)
            p = np.vstack([deform(name, xyz, rest, frame) for name, xyz, _ in parts])
            if kind == "death":
                p = corpse(bug, p, i)
            names.append(f"{kind}{i:02}")
            positions.append(p)
            directions.append(normals(p, faces, np.array(caps)))
    raw, _ = encode_md2(positions, directions, faces, uvs, [skin_path], names)
    trial = MD2.read(raw)
    limits = {"ant": (1350, 1688), "spider": (1562, 1848)}
    max_vertices, max_faces = limits[bug]
    if trial.header[6] > max_vertices or trial.header[8] > max_faces:
        raise ValueError(f"{bug} exceeds its original geometry budget")
    # Check outward lighting on the decoded, quantized pose, including
    # the very small caps at the end of each antenna and claw.
    table = normal_table()
    for i, (vertices, norms) in enumerate(zip(trial.positions, trial.normals)):
        t = vertices[trial.faces]
        cross = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        light = table[norms][trial.faces].mean(axis=1)
        if np.any((cross * light).sum(axis=1) >= 0):
            raise ValueError(f"{bug} normal mismatch in frame {i}")
    assert np.allclose(trial.positions[:, :, 2].min(axis=1), -24, atol=0.15)
    output = io.BytesIO()
    texture(bug).save(output, format="PNG")
    return raw, output.getvalue()


if __name__ == "__main__":
    # Optional local review export using the same data as the production builders.
    import build_ant
    import build_spider
    from PIL import Image

    for bug, generator in zip(BUILDERS, (build_ant, build_spider)):
        raw, png = bake(bug, generator.FRAMES, generator.SKIN)
        out = OUT / "preview/baseq2" / MODELS / bug
        (out / "colors").mkdir(parents=True, exist_ok=True)
        (out / "tris.md2").write_bytes(raw)
        (out / "skin.png").write_bytes(png)
        Image.open(io.BytesIO(png)).convert("RGBA").save(out / "colors/tris_red.png")
