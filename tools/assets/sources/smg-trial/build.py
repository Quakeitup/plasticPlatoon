"""Export the SMG comparison without touching the installed models."""

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from automatic_sculta import export, meshes
from weapon_trial import package
import build_smg as smg
from smg_finish import atlas, project

HERE = Path(__file__).resolve().parent
OUT = smg.ROOT / "build/smg-trial"

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--review-package", action="store_true")
    args = parser.parse_args()
    export(HERE, OUT)
    files, frames = smg.model_files(*meshes(OUT, project), smg.png_bytes(atlas()))
    assert (
        smg.alignment_header(frames)
        == (smg.ROOT / "src/client/header/smg_model_ads.h").read_bytes()
    )
    package(OUT, files, args.review_package)
