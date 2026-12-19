"""Reproduce a Thunderhead review overlay without modifying the installed version."""

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from automatic_sculta import export, meshes
from weapon_trial import package
import build_thunderhead as th

OUT = th.ROOT / "build/thunderhead-trial"

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--review-package", action="store_true")
    args = parser.parse_args()
    export(th.SOURCE, OUT)
    files, _ = th.model_files(*meshes(OUT, th.project))
    package(OUT, files, args.review_package)
