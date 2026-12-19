# M16 Sculta production sources

The game uses world.sculta for the pickup and attachments, world.sculta
plus view.sculta for the first-person rifle, and hands.sculta for the
grip and sleeves. The directory name preserves the original trial paths.
From the repository root, with Sculta 0.4.8-dev, NumPy and Pillow installed,
run the following after editing a scene.

```sh
python3 tools/assets/build_m16.py --export-sculta
python3 tools/assets/build_vr_hands.py --write
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tools/assets/build_m16.py --verify
python3 tests/assets/test_m16.py
python3 tests/assets/test_authored_hands.py
```

Inspect the PNGs and reports under build/m16-export and keep the three GLBs
and exports.json with their sources. The exporter runs the strict scene
commands below for world, view and hands. Omit --export-sculta to reuse
the checked GLBs. The game package verifies the input and runtime hashes
without running Sculta. Review the pinned held muzzle indices if changing
the world mesh. The VR gloves sample plain areas of the view atlas.

## Reproducing the earlier rifle-only trial

This is a standalone experiment. The live M16 generator, release package,
muzzle table and shipped assets stay in place. Run from the repository root
with Sculta 0.4.8-dev on PATH, Python with NumPy and Pillow, and the existing
source archive. The optional studio step uses Blender 5.3 and the comparison
sheets use the Ubuntu and Ubuntu Mono fonts.

```sh
s=tools/assets/sources/m16-trial
d=build/m16-trial
python3 "$s/build.py"
```

The output includes a standalone **m16-trial.pkz** for testing in a copy of
the release. Put it in that copy's baseq2 directory beside plastic-platoon.pk3
and restart. Remove the trial PKZ and restart to revert. Avoid older weapon
overlays that compete for the same paths. The trial keeps the original muzzle
position and sight line. The baseline in new comparisons is the installed M16.

## Editable scenes

Edit world.sculta for the profile shared by both models. view.sculta is
a suffix that replaces the rear block and adds the front ears and controls.
The builder assembles both complete sources under build/m16-trial and runs
the equivalent of these commands there.

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

The GLBs show the rifles before skinning. The importer restores Z-up and
applies the node transforms. m16_finish.py paints the 256×256 atlas and maps each
part. The view MD2 adds the shared 428-triangle mitten and arm geometry. The
existing exporter supplies the original transforms, animated pose transfer,
normal encoding, quantization checks and player colors. stats.json compares
decoded MD2 counts against the local baseq2 models.

## Matched review

The studio sheet uses the textured, quantized MD2s. The game sheets use
matching crops from the GL1 captures. The commands below assume a current
release build and fresh before and after capture directories. Set Q2TOOL
to the local map compiler if needed.

```sh
python3 "$s/build.py" --review-package
blender -b -t 8 --factory-startup --python-exit-code 1 -P "$s/studio.py"
python3 "$s/compare.py" studio
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    pack=release/baseq2/plastic-platoon.pk3
    if [ "$tag" = after ]; then pack="$d/review.pk3"; fi
    python3 tools/performance/capture_m16.py --file-controls --ads \
        --map-file "$d/pp_m16_review.bsp" --label "$tag" --output "$d/$tag" --package "$pack"
done
python3 "$s/compare.py" game
```

The screenshots use the host software GL driver. No Gamebird frame rate
was measured. The view model remains a single static frame.

## Optional hand study

The second experiment keeps the Sculta rifle from the first trial and
replaces the first-person arms and hands. Its standalone package includes
the same pickup, player and enemy attachments. Use **m16-grip.pkz** alone
in a test copy of the game. The two PKZs supply the same asset paths.

The editable source is [hands.sculta](hands.sculta). The grip builder uses
Sculta 0.4.8-dev to export the twelve closed parts, then unwraps the sleeve
rings and paints the reserved third row of the original 256 by 256 atlas.
The forearm ends set the same packed bounds as the earlier view model, so
the rifle and sights retain their decoded positions. This is a static M16
pose. No other weapon uses these hands.

Run the first trial build above before building the grip study. From the
repository root, the following commands build both packages and show the
standalone geometry export used by grip.py.

```sh
s=tools/assets/sources/m16-trial
d=build/m16-trial
python3 "$s/build.py"
python3 "$s/grip.py"
sculta eval --strict --scene --out "$d/grip/hands.glb" --render "$d/grip/hands.png" --size 1200 "$d/grip/hands.sculta"
sculta inspect "$d/grip/hands.glb"
```

The 428 triangles in the original hands and arms become 496. The total
changes from 888 to 956 triangles, with 919 render vertices and one frame.
See grip/stats.json for measurements from the packed MD2s.

For comparisons, first capture the trial's after screenshots using the
matched review steps above. The original hands are on the left in each
hand study image. Use a fresh grip/after capture directory.

```sh
python3 "$s/grip.py" --review-package
python3 tools/performance/capture_m16.py --file-controls --ads \
    --map-file "$d/pp_m16_review.bsp" --label grip --output "$d/grip/after" \
    --package "$d/grip/review.pk3"
blender -b -t 8 --factory-startup --python-exit-code 1 -P "$s/grip_studio.py"
python3 "$s/grip_compare.py"
```

The grips.png and arms.png sheets use studio lighting on the decoded MD2
models. The game.png sheet uses identical crops of unadjusted GL1 screenshots.
