"""Export the project's Sculta scenes and read their named Z-up triangle meshes."""

import json
import struct
import subprocess

import numpy as np


def scene(source, path):
    path.write_text(source)
    glb = path.with_suffix(".glb")
    subprocess.run(
        [
            "sculta",
            "eval",
            "--strict",
            "--scene",
            "--out",
            glb,
            "--render",
            path.with_suffix(".png"),
            "--size",
            "1200",
            path,
        ],
        check=True,
        stdout=subprocess.DEVNULL,
    )
    report = subprocess.check_output(["sculta", "inspect", glb], text=True)
    path.with_suffix(".txt").write_text(report)
    print(report.splitlines()[1])
    yield from read_parts(glb)


def read_parts(glb):
    # Sculta writes flat scene nodes, with contiguous Y-up float32 positions.
    data = glb.read_bytes()
    (size,) = struct.unpack_from("<I", data, 12)
    doc = json.loads(data[20 : 20 + size])

    def read(index):
        a = doc["accessors"][index]
        b = doc["bufferViews"][a["bufferView"]]
        dtype = {5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
        offset = 28 + size + b.get("byteOffset", 0) + a.get("byteOffset", 0)
        count = a["count"] * {"SCALAR": 1, "VEC3": 3}[a["type"]]
        return np.frombuffer(data, dtype, count, offset).reshape(-1, 3)

    for node in doc["nodes"]:
        assert node["extras"]["sculta"]["watertight"]
        assert not set(node).intersection(("matrix", "rotation"))
        (prim,) = doc["meshes"][node["mesh"]]["primitives"]
        xyz = read(prim["attributes"]["POSITION"]) * node.get("scale", 1.0) + node.get("translation", 0.0)
        points = xyz[:, [0, 2, 1]] * [1, -1, 1]
        yield node["name"], np.round(points, 5), read(prim["indices"])
