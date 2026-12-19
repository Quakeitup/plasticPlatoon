# D-2 double-barrel shotgun

The pickup and held models share the 320-triangle world mesh. The 860-triangle
first-person model includes both M16 hands and sleeves. The import shifts
the curled trigger fingers 0.18 art units forward to preserve the knuckle
triangles after MD2 packing. The original grip, two muzzle centers and
sight anchors stay fixed. There is one view frame and 198 held poses.

## Installed assets

Run from the repository root with NumPy, Pillow and the project source
archive. The generator checks exports.json and reads the pinned GLBs.
Add `--export-sculta` to the first command after editing the Sculta
sources, with Sculta 0.4.8-dev on PATH.

If the held geometry changes, review the rim indices and hash in
../../build_player_muzzle_points.py before rebuilding the muzzle table.

```sh
python3 tools/assets/build_sshotgun.py
python3 tools/assets/build_sshotgun.py --verify
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tools/assets/build_overlay.py --verify
```

## Optional comparison

Compare future edits against the installed weapon before refreshing the
pinned exports. Use Sculta 0.4.8-dev, a current release and fresh capture
directories. Omit `--review-package` to build only the overlay and previews.

```sh
s=tools/assets/sources/sshotgun-trial
d=build/sshotgun-trial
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
The importer keeps the existing shotgun scale, grip placement, single view frame and archived poses.
It checks triangle and vertex budgets, frame names, skin links, pigment
coverage, GL command counts and quantization error. The optional test
overlay is **sshotgun-trial.pkz**. Put it beside plastic-platoon.pk3 in a
test copy of the release and restart. Remove the PKZ and restart to revert.
The sleeve and hand sample the shared M16 material row.

## Matched comparisons

Use Blender 5.3, Ubuntu and Ubuntu Mono fonts and fresh capture directories.
The studio views use the packed MD2s. The two GL1 crops use the same fixture,
settings and camera. The host captures do not measure Gamebird frame rate.

```sh
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- world
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- grip
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- twin
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    pack=release/baseq2/plastic-platoon.pk3
    if [ "$tag" = after ]; then pack="$d/review.pk3"; fi
    python3 tools/performance/capture_m16.py --file-controls --ads --weapon "Double Barrel Shotgun" \
        --map-file "$d/pp_m16_review.bsp" --label "$tag" --output "$d/$tag" --package "$pack"
done
python3 "$s/compare.py"
```

The comparison sheets are models.png and game.png. The trial uses the installed muzzle table. Review the w_sshotgun.md2 rim indices and hash before promoting the model.
