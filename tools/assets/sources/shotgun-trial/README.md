# S-12 pump shotgun sources

The S-12 is installed in baseq2 and the main package. The pickup and held
models use 324 triangles. The 836-triangle view model adds view.sculta and
the hands from ../m16-trial/hands.sculta. The cuff moves with the wrist,
the elbow stays planted, and the pump and hand follow shotgun_geometry.py's
existing frame schedule. The original primitive generator is retained there.

## Production rebuild

Run from the repository root with Sculta 0.4.8-dev on PATH, Python with
NumPy and Pillow, and the local source archive.

```sh
python3 tools/assets/build_shotgun.py --export-sculta
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tools/assets/build_shotgun.py --verify
python3 tests/assets/test_shotgun.py
bash tests/input/run_shotgun_model_ads_tests.sh
```

Review the renders and inspection reports under build/shotgun-export.
Keep both GLBs and exports.json with the editable sources. If the held
mesh changes, review the w_shotgun.md2 front rim indices and update the
hash in build_player_muzzle_points.py before generating the muzzle table.
Omit --export-sculta to reuse the saved GLBs. Package verification uses
the standard library.

## Reproducing the standalone trial

The baseline for fresh comparisons is the installed S-12. The original
comparison used the previous 388 and 844 triangle models.

Run from the repository root with Sculta 0.4.8-dev on PATH, NumPy, Pillow
and the local source archive. The optional review package needs a current
release. For a standalone overlay only, omit `--review-package`.

```sh
s=tools/assets/sources/shotgun-trial
d=build/shotgun-trial
python3 "$s/build.py" --review-package
python3 "$s/check.py"
```

The builder evaluates world.sculta alone, then appends view.sculta and
../m16-trial/hands.sculta for the first-person scene. The equivalent export commands
from the output directory are below.

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

Review the scene PNGs, inspection reports and packed counts in stats.json.
The importer keeps the existing shotgun scale, grip placement, 40 view frames and archived poses.
It checks triangle and vertex budgets, frame names, skin links, pigment
coverage, GL command counts and quantization error. The optional test
overlay is **shotgun-trial.pkz**. Put it beside plastic-platoon.pk3 in a
test copy of the release and restart. Remove the PKZ and restart to revert.
The sleeve and hand sample the shared M16 material row.

## Matched comparisons

Use Blender 5.3, Ubuntu and Ubuntu Mono fonts and fresh capture directories.
The studio views use the packed MD2s. The two GL1 crops use the same fixture,
settings and camera. The host captures do not measure Gamebird frame rate.

```sh
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- world
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- grip
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- pump
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    pack=release/baseq2/plastic-platoon.pk3
    if [ "$tag" = after ]; then pack="$d/review.pk3"; fi
    python3 tools/performance/capture_m16.py --file-controls --ads --weapon Shotgun \
        --map-file "$d/pp_m16_review.bsp" --label "$tag" --output "$d/$tag" --package "$pack"
done
python3 "$s/compare.py"
```

The comparison sheets are models.png, game.png and stroke.png.
