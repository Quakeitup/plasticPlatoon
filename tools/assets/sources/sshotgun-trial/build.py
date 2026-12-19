"""Build a standalone sshotgun review package from editable sources."""

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import build_sshotgun as weapon
from weapon_trial import package
from sculta_exports import export_scenes

OUT = weapon.ROOT / "build/sshotgun-trial"

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--review-package", action="store_true")
    args = parser.parse_args()
    export_scenes(weapon.SOURCE, OUT, weapon.INPUTS)
    package(OUT, weapon.build_assets(OUT)[0], args.review_package)
