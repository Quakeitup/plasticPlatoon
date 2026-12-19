# Comet R-4 rocket launcher

The launch tube is a single hollow revolved profile. Its side art follows
the radius, with a separate projection for the ranging marks on the top flat.
The player view retains both flares and the open bore. The left hand sits
lower to keep the fingers out of the bore. The world model also drives the
normal and tall enemy versions through all 475 poses.

## Rebuild

From the repository root, run with NumPy and Pillow. Use Sculta 0.4.8-dev on
PATH for `--export-sculta` after changing the editable scenes. Omit the flag
to build offline from the two pinned GLBs. The builder validates the scene,
hand and GLB hashes in exports.json. Keep the original procedural version in
`../../rlauncher_geometry.py` and the matching `legacy_texture_bytes()` in
the builder for historical comparison.

```sh
python3 tools/assets/build_rlauncher.py --export-sculta
python3 tools/assets/build_rlauncher.py --verify
python3 tests/assets/test_rlauncher.py
```

The builder evaluates world.sculta, then appends ../m16-trial/hands.sculta
and view.sculta for first person. The equivalent Sculta commands from
build/rlauncher-export are

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

Before packaging changed meshes, follow the
[attachment, color and release checks](../../../../doc/performance/rlauncher-simple-shapes.md).
