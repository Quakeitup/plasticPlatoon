# K-1 Scout knife

The original generator remains available as `legacy_assets()` in ../../build_knife.py.
The pickup and 198 held poses use the same 172-triangle mesh. The first-person
version has 516 triangles and uses a right-handed grip. The fingers sweep
around the far side of the handle with the thumb crossing the near side.
The cutting edge rotates 35 degrees away from the camera relative to the
first K-1 draft (roll -8 to -43 degrees). The 0.95-unit lift is unchanged.
All three swings reuse the existing shoulder motion, frame
order and recovery. The atlas uses the M16 hand and cuff artwork.

## Installed assets

Run from the repository root with NumPy, Pillow and the project source
archive. The generator checks exports.json and reads the pinned GLBs.
Add `--export-sculta` to the first command after editing the Sculta
sources, with Sculta 0.4.8-dev on PATH.

```sh
python3 tools/assets/build_knife.py
python3 tools/assets/build_knife.py --verify
make -j4 all
python3 tools/assets/build_overlay.py --verify
```

## Optional comparison

Compare future edits against the installed weapon before refreshing the
pinned exports. Use Sculta 0.4.8-dev, a current release and fresh capture
directories. Omit `--review-package` to build only the overlay and previews.

```sh
s=tools/assets/sources/knife-trial
d=build/knife-trial
python3 "$s/build.py" --review-package
python3 "$s/check.py"
```

The builder combines world.sculta with a grip scale of 1.0 for the world or
0.71 plus view.sculta for first person. It writes assembled sources, GLBs,
inspection reports and previews to the build directory. Equivalent Sculta
commands from that directory are

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

The builder verifies budgets, color coverage, skin paths, names, winding,
triangle areas and positional error. The checker tests packed edges, coplanar
overlaps and recovery to the ready pose. To try the overlay, place knife-trial.pkz
next to plastic-platoon.pk3 in a test copy of the game and restart. Remove
the overlay and restart to revert. Omit --review-package for the overlay alone.

## Comparison sheets

Use Blender 5.3, Ubuntu and Ubuntu Mono fonts, a current host release and
fresh before/after directories. Blender reads each exported MD2. The GL1
captures use the same map and record the ready pose, frames 3, 9 and 15
during real swings, third person and the pickup. The sheets use matching
crops of ready and overhead shots. Host screenshots do not measure Gamebird FPS.

```sh
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- world grip
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    pack=release/baseq2/plastic-platoon.pk3
    if [ "$tag" = after ]; then pack="$d/review.pk3"; fi
    python3 tools/performance/capture_m16.py --file-controls --weapon Knife \
        --map-file "$d/pp_m16_review.bsp" --label "$tag" --output "$d/$tag" --package "$pack"
done
python3 "$s/compare.py"
```


For an optional comparison to the first K-1 draft, place that trial's
baseq2, stats.json and after/screenshots under build/knife-trial/draft.
The following commands create revision.png and swing.png.

```sh
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- revision
python3 "$s/compare.py" --revision
```
