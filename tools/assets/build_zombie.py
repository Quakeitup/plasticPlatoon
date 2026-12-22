#!/usr/bin/env python3
"""Build the infection models and shared skin from the reviewed Sculta exports."""

import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import struct
import subprocess

import numpy as np
from PIL import Image

from build_m16 import ATLAS_SIZE, encode_md2
from md2_assets import MD2
from zombie_animation import animate


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "tools/assets/sources/zombie"
PREVIEW = ROOT / "build/zombie"
MODELS = ("body", "monster", "claws", "wings", "tentacle", "grabber", "boulder", "spore",
          "climbing_claw", "sinew")
SCENES = (*MODELS, "gauntlets")
# Existing Sculta assemblies also provide the articulated first-person hands.
HANDS = {
    "left": ("claws", "L"), "right": ("claws", "R"),
    "fists": ("monster", ("LFore", "RFore")),
    "fist_l": ("monster", "LFore"), "fist_r": ("monster", "RFore"),
}
SKIN = "models/zombie/plastic.png"
UNIFORM = ("Resin", "Drill", "Webbing", "Pocket", "Gaiter", "Ivory", "Fever")
PALETTE = ("Tar", "Ink", "Ash", "Horn", "Pupil", "Bile", "Slime", "Gum", "Stone", *UNIFORM)


def hashes():
    files = ["common.sculta", "uniform.sculta"]
    files += [model + ext for model in SCENES for ext in (".sculta", ".glb")]
    return {name: sha256((SOURCE / name).read_bytes()).hexdigest() for name in files}


def export():
    PREVIEW.mkdir(parents=True, exist_ok=True)
    common = (SOURCE / "common.sculta").read_text()
    uniform = (SOURCE / "uniform.sculta").read_text()
    native = "inspect" in subprocess.check_output(["sculta", "--help"], text=True)
    for model in SCENES:
        scene = PREVIEW / f"{model}.sculta"
        library = uniform if model in ("body", "monster", "claws", "gauntlets", "climbing_claw", "sinew") else ""
        scene.write_text(common + library + (SOURCE / scene.name).read_text())
        glb = scene.with_suffix(".glb")
        report = subprocess.check_output(
            ["sculta", "eval", "--strict", "--scene", "--out", glb, "--render",
             scene.with_suffix(".png"), "--size", "1200", scene], text=True)
        # The WASM CLI ships strict assembly diagnostics with eval but no inspect.
        if native:
            report = subprocess.check_output(["sculta", "inspect", glb], text=True)
        scene.with_suffix(".txt").write_text(report)
        print(f"{model}: {report.splitlines()[0]}", flush=True)
        list(parts(glb, {}))
    for model in SCENES:
        glb = PREVIEW / f"{model}.glb"
        (SOURCE / glb.name).write_bytes(glb.read_bytes())
    (SOURCE / "exports.json").write_text(json.dumps(hashes(), indent=2) + "\n")


def parts(path, colors):
    """Sculta flat GLB nodes, including instances with TRS and named pigment."""
    data = path.read_bytes()
    size, = struct.unpack_from("<I", data, 12)
    doc = json.loads(data[20:20+size])

    def array(index):
        accessor = doc["accessors"][index]
        view = doc["bufferViews"][accessor["bufferView"]]
        start = 28 + size + view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        dtype = {5123: "<u2", 5125: "<u4", 5126: "<f4"}[accessor["componentType"]]
        count = accessor["count"] * {"VEC3": 3, "SCALAR": 1}[accessor["type"]]
        return np.frombuffer(data, dtype, count, start).reshape(-1, 3)

    for node in doc["nodes"]:
        name = node["name"]
        if not node["extras"]["sculta"]["watertight"] or "matrix" in node or "children" in node:
            raise ValueError(f"Expected one watertight rigid part for {name}")
        prim, = doc["meshes"][node["mesh"]]["primitives"]
        mat = doc["materials"][prim["material"]]
        base = np.array(mat["pbrMetallicRoughness"]["baseColorFactor"][:3])
        srgb = np.where(base < .0031308, base * 12.92, 1.055 * base**(1/2.4) - .055)
        rgb = tuple(np.rint(srgb * 255).astype(int))
        if colors.setdefault(mat["name"], rgb) != rgb:
            raise ValueError(f"Conflicting colors for {mat['name']}")
        # glTF uses scale, quaternion rotation, translation, then convert Y-up to Z-up.
        xyz = array(prim["attributes"]["POSITION"]).astype(float) * node.get("scale", 1)
        x, y, z, w = node.get("rotation", (0, 0, 0, 1))
        axis = np.array((x, y, z))
        xyz += 2*np.cross(axis, np.cross(axis, xyz) + w*xyz)
        xyz += node.get("translation", 0)
        xyz = np.round(xyz[:, [0, 2, 1]] * (1, -1, 1), 5)
        points, indices = np.unique(xyz, axis=0, return_inverse=True)
        faces = indices.reshape(-1)[array(prim["indices"])]
        if not np.allclose(np.ptp(points, axis=0), node["extras"]["sculta"]["size"], atol=.001):
            raise ValueError(f"{name} scale or orientation changed")
        yield name, points, faces, PALETTE.index(mat["name"])


def finish(name, x, y):
    """Cast the smaller surface details into the pigment tiles in bind space."""
    def ridge(distance, width):
        return np.exp(-(distance / width)**2)

    # Highlights on the dark plastic break up the broad faces in flat lighting.
    gloss = 1 - .16*y - .22*x*x + .28*ridge(x+.29, .34)*ridge(y+.41, .58)
    if name == "Resin":
        return gloss + .27*ridge(x+.36, .12)*ridge(y+.37, .33)
    if name == "Drill":
        fold = y-.22*x
        return gloss - .14*ridge(fold-.55, .08) + .11*ridge(fold-.43, .07)
    if name == "Webbing":
        return gloss - .43*ridge(abs(y)-.59, .065) + .24*ridge(abs(y)-.48, .07)
    if name == "Pocket":
        flap = y+.21+.38*abs(x)
        stud = np.hypot(x, y+.42)
        return (gloss - .58*ridge(flap, .07) + .26*ridge(flap+.11, .053)
                - .34*ridge(abs(x)-.68, .04) - .48*ridge(stud-.12, .037)
                + .69*ridge(stud, .092))
    if name == "Gaiter":
        lace = np.remainder(y+.47*abs(x), .29)-.145
        return gloss + (abs(x) < .43)*(.34*ridge(lace, .044)-.39*ridge(lace-.09, .045))
    if name == "Ivory":
        # Teeth occupy the top half. Taper the tips into the dark mouth.
        height = (y+.84)/.72
        gap = np.remainder(x*3.9 + .5, 1) - .5
        tips = np.clip((1.07-height-.94*ridge(gap, .24))*5, 0, 1)
        teeth = .08 + .97*tips*(1-.82*ridge(gap, .12)-.34*ridge(height, .25))
        return np.where(y < 0, teeth, 1.07-.45*y-.28*x*x)
    if name == "Fever":
        return np.ones_like(x)
    return 1 - .13*y - .12*x*x + .16*np.exp(-((x+.26)**2 + (y+.4)**2)*5)


def atlas(colors):
    """One 64-pixel tile per pigment with gutters for mipmapping."""
    image = Image.new("RGB", (ATLAS_SIZE, ATLAS_SIZE))
    y, x = np.mgrid[-1:1:64j, -1:1:64j]
    for i, name in enumerate(PALETTE):
        shading = finish(name, x, y)
        pixels = np.clip(np.rint(shading[:, :, None] * colors[name]), 0, 255).astype("uint8")
        image.paste(Image.fromarray(pixels), (i % 4 * 64, i // 4 * 64))
    buf = BytesIO()
    image.save(buf, format="PNG")
    return buf.getvalue()


def geometry(path, colors, prefix=""):
    vertices, names, faces, uvs = [], [], [], []
    meshes = list(parts(path, colors))
    # The software renderer resolves equal depth in draw order. At distance
    # the sockets can share the eyes' depth, so draw the eyes last.
    meshes.sort(key=lambda part: part[0].startswith("HeadEye"))
    if path.stem == "monster" and prefix:
        meshes.extend(parts(SOURCE / "gauntlets.glb", colors))
    for name, points, tris, pigment in meshes:
        if not name.startswith(prefix):
            continue
        faces.extend(tris + len(vertices))
        names.extend([name] * len(points))
        vertices.extend(points)
        coords = (points - points.min(axis=0)) / np.ptp(points, axis=0)
        # Continuous projections for the uniform keep the highlights intact
        # where a surface turns away from the camera, e.g. the helmet dome.
        material = PALETTE[pigment]
        if material in UNIFORM:
            axes = np.tile((1, 2), (len(tris), 1))
        else:
            a, b, c = points[tris].transpose(1, 0, 2)
            axis = np.abs(np.cross(b-a, c-a)).argmax(axis=1)
            axes = np.array(((1, 2), (0, 2), (0, 1)))[axis]
        if material == "Pocket":
            # Wrap the flap along the wider horizontal axis of each rotated pouch.
            _, axes_xy = np.linalg.eigh(np.cov(points[:, :2].T))
            axis_xy = axes_xy[:, 1]
            across = points[:, :2] @ axis_xy * np.sign(axis_xy[np.argmax(abs(axis_xy))])
            coords[:, 1] = np.round((across - across.min()) / np.ptp(across), 6)
        elif material == "Gaiter":
            # Map the heels to the plain sides of the lace tile.
            axes[points[tris, 0].mean(axis=1) < points[:, 0].mean()] = (0, 2)
        elif material == "Ivory":
            if name in ("HeadLower", "HeadUpper"):
                height = coords[:, 2] if name == "HeadLower" else 1 - coords[:, 2]
                coords[:, 2] = 1 - .42*height
            else:
                coords[:, 2] *= .42
        local = np.take_along_axis(coords[tris], axes[:, None, :], axis=2)
        local[:, :, 1] = 1 - local[:, :, 1]
        offset = np.array((pigment % 4, pigment // 4)) * 64
        # Sample solid colors at the tile center so distant silhouettes never
        # pick up the adjacent ability colors from a coarser mip level.
        if colors[material] == (0, 0, 0) or material == "Fever":
            local.fill(.5)
        uvs.extend((offset + 5.5 + 53*local) / ATLAS_SIZE)
    return np.array(vertices), np.array(names), np.array(faces), np.array(uvs)


def check_model(model, parsed, groups):
    """Check placement, frame and attachment assumptions against the decoded MD2."""
    points = parsed.positions
    expected = {"body": 222, "monster": 222, "claws": 19, "wings": 8, "grabber": 6, "sinew": 48,
                "left": 2, "right": 2, "fists": 25, "fist_l": 2, "fist_r": 2}
    if parsed.skins != [SKIN] or len(parsed.names) != expected.get(model, 1):
        raise ValueError(f"{model} frame or skin mismatch")
    if model in ("body", "monster"):
        if not np.allclose(points[:, :, 2].min(axis=1), -24):
            raise ValueError(f"{model} feet or corpse off floor")
        # A low fist must not lift the boots off the floor during a crouch.
        live = [b"death" not in frame for frame in parsed.names]
        soles = np.isin(groups, ("LBoot", "RBoot"))
        if not np.allclose(points[live][:, soles, 2].min(axis=1), -24):
            raise ValueError(f"{model} boots off floor in a live pose")
        # Allow for per-frame MD2 quantization, but no sliding in place.
        if np.ptp(points[:40, soles], axis=0).max() > .35:
            raise ValueError(f"{model} boots drift in the idle loop")
        if not np.allclose(points[[46, 160, 198, 206, 214]], points[[53, 168, 205, 213, 221]]):
            raise ValueError(f"{model} attack or throw does not recover")
        # A single low point can hide a floating body. Each final pose
        # needs support at both ends, even on the wide-shouldered form.
        upper = np.char.startswith(groups, "Head") | np.char.startswith(groups, "RFore")
        for frame in (177, 183, 189, 197):
            if points[frame, soles, 2].min() > -23 or points[frame, upper, 2].min() > -23:
                raise ValueError(f"{model} unsupported death pose at {frame}")
        tip = "ForeClaw" if model == "body" else "ForeKnuckle"
        for side, frame in (("R", 49), ("L", 209)):
            contact = points[frame, np.char.startswith(groups, side + tip)].mean(axis=0)
            if not (contact[0] > 25 and abs(contact[1]) < 3 and contact[2] > 6):
                raise ValueError(f"{model} missed the centerline at {frame}")
        right = points[:, np.char.startswith(groups, "R" + tip)].mean(axis=1)
        if model == "body":
            left = points[:, np.char.startswith(groups, "L" + tip)].mean(axis=1)
            if min(left[217, 0], right[217, 0]) < 25 or not right[217, 1] < 0 < left[217, 1]:
                raise ValueError("Paired cut must reach with both claws")
        else:
            if right[218, 2] - right[216, 2] < 50:
                raise ValueError("Uppercut lost its rising arc")
            if not (right[199, 2] > 48 and right[200, 0] > 40 and right[202, 2] < 0):
                raise ValueError("Rock throw lost its overhead reach or follow-through")
        if abs(points[0, :, 2].max() - (29 if model == "body" else 48)) > 1:
            raise ValueError(f"{model} stance height changed")
        for frame, clip in ((40, b"run"), (46, b"attack"), (66, b"jump"), (135, b"crstnd"),
                            (173, b"crdeath"), (190, b"death3"), (198, b"throw")):
            if not parsed.names[frame].startswith(clip):
                raise ValueError(f"{model} missing {clip!r} at {frame}")
    elif model in ("claws", "fists"):
        if not np.allclose(points[6::6], points[0]):
            raise ValueError(f"{model} did not return to the ready pose")
        if model == "claws":
            # A separating plane at every key also keeps the linearly
            # interpolated MD2 vertices apart between keys. +Y is left.
            left = points[:, np.char.startswith(groups, "L"), 1].min(axis=1)
            right = points[:, np.char.startswith(groups, "R"), 1].max(axis=1)
            if (left - right).min() < 1:
                raise ValueError(f"Claws too close at frame {(left - right).argmin()}")
        # Distance from the optical axis in a 90-degree horizontal field of view.
        radius = np.linalg.norm(points[:, :, 1:], axis=2) / np.maximum(points[:, :, 0], .01)
        if radius[0].min() < .12 or np.any(radius[[3, 9, 15]].min(axis=1) > .05):
            raise ValueError(f"{model} blocked the reticle at rest or missed it on contact")
        if model == "fists":
            right = points[:, groups == "RForeFist"].mean(axis=1)
            if not (right[19, 2] > 5 and right[20, 0] > 23 and right[22, 1] > 4):
                raise ValueError("First-person throw must rise, extend and cross the body")
    elif model in ("left", "right", "fist_l", "fist_r"):
        from build_vr_hands import check_grip
        check_grip(parsed)
    elif model == "tentacle":
        if not np.allclose([points[0, :, 0].min(), points[0, :, 0].max()], [0, 16]):
            raise ValueError("Tentacle no longer matches the link spacing")
    elif model == "grabber" and abs(points[3, :, 0].max() - 14) > .5:
        raise ValueError("Grabber tips no longer reach the latch point")
    elif model == "climbing_claw":
        if not np.allclose([points[0, :, 0].min(), points[0, :, 0].max()], [-16, 0], atol=.01):
            raise ValueError("Climbing Claw must join the cord 16 units behind the impact")
    elif model == "sinew":
        if not np.allclose(points[:, :, 0].min(axis=1), 0) or not np.allclose(
                points[:, :, 0].max(axis=1), np.arange(1, 49)):
            raise ValueError("Climbing Claw cord lengths changed")


def build(model, colors):
    scene, prefix = HANDS.get(model, (model, ""))
    rest, groups, faces, uv = geometry(SOURCE / f"{scene}.glb", colors, prefix)
    names, frames = zip(*animate(model, rest, groups))
    frames = np.array(frames)
    normals = np.zeros_like(frames)
    for pose, out in zip(frames, normals):
        a, b, c = pose[faces].transpose(1, 0, 2)
        normal = np.cross(b-a, c-a)
        normal /= np.linalg.norm(normal, axis=1, keepdims=True)
        for corner in faces.T:
            np.add.at(out, corner, normal)
        out /= np.linalg.norm(out, axis=1, keepdims=True)
    raw, _ = encode_md2(frames, normals, faces, uv, [SKIN], names)
    parsed = MD2.read(raw)
    check_model(model, parsed, groups)
    print(f"{model:10} {len(rest):4} verts {len(faces):4} tris {len(names):3} frames "
          f"{np.round(frames[0].min(axis=0), 1)} .. {np.round(frames[0].max(axis=0), 1)}")
    return raw


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--export-sculta", action="store_true", help="render, inspect and pin fresh GLBs")
    mode.add_argument("--verify", action="store_true", help="compare generated bytes without writing")
    args = parser.parse_args()
    if args.export_sculta:
        export()
    if hashes() != json.loads((SOURCE / "exports.json").read_text()):
        raise ValueError("Stale zombie scenes. Rebuild with --export-sculta.")
    colors = {}
    assets = {f"models/zombie/{model}.md2": build(model, colors) for model in (*MODELS, *HANDS)}
    assets[SKIN] = atlas(colors)
    for name, data in assets.items():
        dest = ROOT / "baseq2" / name
        if args.verify:
            if dest.read_bytes() != data:
                raise ValueError(f"{name} is stale")
        else:
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)


if __name__ == "__main__":
    main()
