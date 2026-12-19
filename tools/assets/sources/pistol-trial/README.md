# P-7 Sculta production sources

The approved P-7 is installed in baseq2 and the main package. Edit
world.sculta for the shared silhouette, view.sculta for the near details,
and hand.sculta for the grip and sleeve. The player and enemy animations
reuse the archived pose transforms. The pickup and held models use 196
triangles. The single-frame view model uses 622 including the arm and hand.

Use Sculta 0.4.8-dev on PATH, Python with NumPy and Pillow, and the local
source archive. Run these commands from the repository root after editing.

```sh
python3 tools/assets/build_pistol.py --export-sculta
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tools/assets/build_pistol.py --verify
python3 tests/assets/test_pistol.py
python3 tests/assets/test_authored_hands.py
bash tests/input/run_pistol_model_ads_tests.sh
```

Review the PNGs and inspection reports in build/pistol-export. Keep the two
GLBs and exports.json with the scenes. After any geometry change to the held
pistol, review the front rim and update the w_blaster.md2 hash and indices in
build_player_muzzle_points.py before regenerating the table. Omit
--export-sculta to use the saved GLBs. Ordinary package verification uses
the standard library. The previous primitive generator in pistol_geometry.py
remains available for the original HUD icon.

## Standalone trial workflow

The scripts here also reproduce the standalone package under build/pistol-trial.
The baseline for new captures is now the installed P-7. The original comparison
used the previous 200 and 624 triangle models.

## Build and inspect

Run from the repository root with Sculta 0.4.8-dev on PATH, NumPy, Pillow
and the local source archive. The optional review package needs a current
release. For a standalone overlay only, omit `--review-package`.

```sh
s=tools/assets/sources/pistol-trial
d=build/pistol-trial
python3 "$s/build.py" --review-package
```

The builder evaluates world.sculta alone, then appends view.sculta and
hand.sculta for the first-person scene. The equivalent export commands
from the output directory are below.

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

Review the scene PNGs, inspection reports and packed counts in stats.json.
The importer keeps the P-7 scale, grip placement and archived rigid poses.
It checks triangle and vertex budgets, frame names, skin links, pigment
coverage, GL command counts and quantization error. The optional test
overlay is **pistol-trial.pkz**. Put it beside plastic-platoon.pk3 in a
test copy of the release and restart. Remove the PKZ and restart to revert.
The sleeve and hand sample the shared M16 material row.

## Matched comparisons

Use Blender 5.3, Ubuntu and Ubuntu Mono fonts and fresh capture directories.
The studio views use the packed MD2s. The two GL1 crops use the same fixture,
settings and camera. The host captures do not measure Gamebird frame rate.

```sh
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- world
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- grip
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    pack=release/baseq2/plastic-platoon.pk3
    if [ "$tag" = after ]; then pack="$d/review.pk3"; fi
    python3 tools/performance/capture_m16.py --file-controls --ads --weapon Pistol \
        --map-file "$d/pp_m16_review.bsp" --label "$tag" --output "$d/$tag" --package "$pack"
done
python3 "$s/compare.py"
```

The final comparison sheets are models.png and game.png.
