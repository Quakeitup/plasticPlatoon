# Ant and spider

The installed models use the pinned Sculta exports in this directory. The
original generators remain available through `--legacy`. All isolated review
outputs live under `build/insect-review`.

## Edit and export

Use Sculta 0.4.8-dev. The common profiles and the two body files define the
editable geometry. The builder places the limbs using the rest joints from
`insect_trial_pose.py`. The full ant and spider scenes in this directory are
assembled snapshots. Their GLBs have simple preview materials. Game shading
comes from the separate 256 × 256 atlases in `insect_trial_skin.py`.

From the repository root, use Python with NumPy and Pillow. Normal builds
read the pinned GLBs without a Sculta installation. After editing the source
profiles or the limb placement, add `--export-sculta` to each affected builder.
This refreshes the assembled scene, GLB and checksums. Add `--review` to
regenerate the decoded pose sheets.

```sh
for bug in ant spider; do
    python3 tools/assets/build_${bug}.py
    python3 tools/assets/build_${bug}.py --verify
    python3 tools/maps/generate_${bug}_test.py --verify
    python3 tools/maps/package_${bug}_test.py
done
python3 tools/assets/build_color_variants.py
python3 tools/assets/build_overlay.py
python3 tools/assets/build_overlay.py --verify
```

With `--export-sculta` the builder stages the scene and runs these export
commands there for each assembly.

```sh
for bug in ant spider; do
    sculta eval --strict --scene --out "$bug.glb" --render "$bug.png" --size 1200 "$bug.sculta"
    sculta inspect "$bug.glb"
done
```

The game models go to `baseq2/models/monsters`. Coordinates use +X forward and a ground plane at Z = -24. Animation
keeps the original frame names and skin paths, including attack04 at index 36.
The builder checks triangle and vertex budgets, decoded normals, floor contact
and MD2 quantization. The ant retains 50 frames and the spider retains 54.

## Matched captures

Use a release build with symbols and the helicopter range package. The two
output folders `current` and `proposed` must be fresh. The capture tool stages a
private copy of the engine and test controller for each run. The legacy run
replaces only the two MD2s and their four skin files in its temporary pack.

```sh
python3 tools/assets/build_ant.py --legacy
python3 tools/assets/build_spider.py --legacy
python3 tools/performance/capture_insect_trial.py --legacy
python3 tools/performance/capture_insect_trial.py
python3 tools/assets/compare_insect_trial.py
```

The comparison checks the model, frame, actor origin and camera across all
46 pairs of captures. The GIF shows two walk cycles and a bite at 100 ms per
pose with a pause at the end. The actors are held in place for photography.
Death fragments, sound, AI and collision remain unchanged. The screenshots
use desktop GL3 and provide no GameBird timing data.
