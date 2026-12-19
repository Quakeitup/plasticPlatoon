# M-8 mortar

The 312-triangle carried assembly has a folded baseplate. The pickup opens
the support legs, lays the plate flat and raises the barrel to 55 degrees.
The 736-triangle first-person model keeps the 45-degree carry angle,
the M16 sleeves and hands, two swept sight ears and the flared barrel.
The rear plate and hinge fall behind the camera and the trigger guard
sits inside the fist, so the view omits them.

The Sculta source uses +X forward and +Z up. The world and pickup
files each define a pose for the same hollow tube and support assembly.
The first-person scene appends the M16 hands and `view.sculta` to the
carried assembly. The 256 × 256 atlas reserves rows 128–191 for the hands.
The barrel unwrap places its seam along the underside.

## Rebuild

Run from the repository root with NumPy and Pillow. The offline generator
verifies the pinned GLBs and source hashes. After editing Sculta inputs, add
`--export-sculta` to the first command with Sculta 0.4.8-dev on PATH.
Review the held model's front rim indices and hash in
`../../build_player_muzzle_points.py` if the geometry changes.

```sh
python3 tools/assets/build_mortar.py
python3 tools/assets/build_mortar.py --verify
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tests/assets/test_mortar.py
sh tests/input/run_mortar_model_ads_tests.sh
python3 tools/assets/build_overlay.py --verify
```

The original procedural geometry is in `../../mortar_geometry.py`. The new
importer and atlas are in `../../mortar_sculta.py`. The export option writes
assembled files, preview PNGs and inspection reports to `build/mortar-export`.
From that directory the individual Sculta commands are

```sh
for name in world pickup view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```
