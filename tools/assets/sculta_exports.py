"""Keep the editable scenes and the GLBs for offline weapon builds in sync."""

import hashlib
import json

from sculta_mesh import scene

HANDS = "../m16-trial/hands.sculta"
SOURCES = ("world.sculta", "view.sculta")
DETAILS = ("world", "view")


def hashes(here, inputs):
    files = (*inputs, "world.glb", "view.glb")
    return {name: hashlib.sha256((here / name).read_bytes()).hexdigest() for name in files}


def verify(here, inputs):
    if hashes(here, inputs) != json.loads((here / "exports.json").read_text()):
        raise ValueError(f"Stale {here.name} exports. Rebuild with --export-sculta.")


def export_scenes(here, out, inputs, *, pin=False, grip=False):
    out.mkdir(parents=True, exist_ok=True)
    for detail in DETAILS:
        source = (here / inputs[0]).read_text()
        if grip:
            scale = 0.71 if detail == "view" else 1.0
            source += f"Grip = leaf(handle({scale}))\n"
        if detail == "view":
            source += "".join((here / name).read_text() for name in inputs[1:])
        list(scene(source, out / f"{detail}.sculta"))
    if pin:
        for detail in DETAILS:
            name = f"{detail}.glb"
            (here / name).write_bytes((out / name).read_bytes())
        (here / "exports.json").write_text(json.dumps(hashes(here, inputs), indent=2) + "\n")
