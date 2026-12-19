# Kestrel-9 SMG

The installed 320-triangle world mesh
has a curved magazine, open stock and octagonal front sight. The 820-triangle
view includes the M16 hands and soft cuffs, with the support arm drawn back
3.5 art units to meet the shorter fore-end. It omits the heel and brace
behind the camera and the hidden trigger. The bolt and tab follow the SMG
animation in ../../build_smg.py. The muzzle and sight anchors are unchanged.

## Installed assets

Run from the repository root with NumPy, Pillow and the project source
archive. The generator checks exports.json and reads the pinned GLBs.
Add `--export-sculta` to the first command after editing the Sculta
sources, with Sculta 0.4.8-dev on PATH.

If the held geometry changes, review the rim indices and hash in
../../build_player_muzzle_points.py before rebuilding the muzzle table.

```sh
python3 tools/assets/build_smg.py
python3 tools/assets/build_smg.py --verify
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tools/assets/build_overlay.py --verify
```

## Optional comparison

Compare future edits against the installed weapon before refreshing the
pinned exports. Use Sculta 0.4.8-dev, a current release and fresh capture
directories. Omit `--review-package` to build only the overlay and previews.

```sh
s=tools/assets/sources/smg-trial
d=build/smg-trial
python3 "$s/build.py" --review-package
python3 "$s/check.py"
```

The output in build/smg-trial includes the previews, stats.json, loose
assets, smg-trial.pkz overlay and a separate review.pk3 for captures.
Checks cover all 19 view frames and 198 held poses, triangle and vertex
budgets, skin paths, packed geometry, sight clearance and bolt travel.

To try the overlay, place smg-trial.pkz beside plastic-platoon.pk3 in a
test copy of the game and restart. Remove it and restart to revert.
The builder evaluates world.sculta alone and appends ../m16-trial/hands.sculta
and view.sculta for the first-person scene. The equivalent Sculta commands
from the build output directory are

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

## Matched comparisons

Use Blender 5.3, Ubuntu and Ubuntu Mono fonts, a current host release and
fresh before/after directories. The studio renders read the packed models,
using frame 7 for the first-person battery pose. The GL1 shots capture
hip fire, aiming and firing on frame 5 using the same review fixture.

```sh
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- world left right
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    pack=release/baseq2/plastic-platoon.pk3
    if [ "$tag" = after ]; then pack="$d/review.pk3"; fi
    python3 tools/performance/capture_m16.py --file-controls --weapon SMG --ads \
        --map-file "$d/pp_m16_review.bsp" --label "$tag" --output "$d/$tag" --package "$pack"
done
python3 "$s/compare.py"
```

The sheets are models.png, game.png and fire.png. Software GL1 captures
on the host do not measure Gamebird frame rate.
