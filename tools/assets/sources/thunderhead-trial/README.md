# Thunderhead

The installed model is rebuilt by ../../build_thunderhead.py from the two
pinned Sculta GLBs and the shared animation code in ../../build_smg.py.
The original procedural model still supplies the HUD icon.
The pickup and soldier share a 424-triangle
world model. The 980-triangle view includes both hands and sleeves. All
three models use a 256 × 256 atlas with the shared M16 hand artwork.

The drum axis is parallel to the barrel along X. Its round covers face
forward and back. The support arm passes around the outside of the drum.
The hand moves 2.4 art units forward to meet the wrist. The right fingers
move 0.18 units forward to keep the knuckles distinct on the MD2 grid.
The view keeps the original 19 poses, muzzle and sight anchors, including
bolt and charging tab travel. The soldier retains all 198 attachment poses.

## Build and verify

From the repository root, use Python with NumPy and Pillow. Ordinary builds
read the pinned GLBs and check exports.json. Use Sculta 0.4.8-dev on PATH
for --export-sculta after editing the Sculta source or the shared hands.

```sh
python3 tools/assets/build_thunderhead.py --export-sculta
python3 tools/assets/build_thunderhead.py --verify
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tools/assets/build_overlay.py --verify
```

After mesh changes, review and update the held MD2 hash and barrel rim indices
in ../../build_player_muzzle_points.py before regenerating the muzzle points.
For an unchanged export, omit --export-sculta and run the generator with no
arguments. To validate all poses against a rebuilt release, use

```sh
s=tools/assets/sources/thunderhead-trial
d=build/thunderhead-trial
python3 "$s/build.py" --review-package
python3 "$s/check.py"
```

The builder evaluates world.sculta alone and appends ../m16-trial/hands.sculta
and view.sculta for the first-person scene. The equivalent Sculta commands
from the build output directory are

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

The PNG previews, GLBs, inspection reports and stats.json stay in the build
directory. Checks cover packed edges and depth conflicts, bolt motion, drum
orientation and hand clearance, the open sight channel, muzzle location,
frame names, colors, skin paths, quantization and budgets.

The optional comparison overlay rebuilds separately in build/thunderhead-trial.
For a new comparison, capture the baseline before installing any new edits.

## Matched comparisons

Use Blender 5.3, Ubuntu and Ubuntu Mono fonts, a current host release and
fresh before/after directories. The studio renders read the packed models,
using frame 4 for the first-person battery pose. The GL1 shots capture
hip fire, aiming and firing on frame 5 using the same review fixture.

```sh
blender -b -noaudio -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py" -- world cover receiver drum
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    pack=release/baseq2/plastic-platoon.pk3
    if [ "$tag" = after ]; then pack="$d/review.pk3"; fi
    python3 tools/performance/capture_m16.py --file-controls --weapon Thunderhead --ads \
        --map-file "$d/pp_m16_review.bsp" --label "$tag" --output "$d/$tag" --package "$pack"
done
python3 "$s/compare.py"
```

The sheets are models.png, game.png and fire.png. Software GL1 captures
on the host do not measure Gamebird frame rate.
