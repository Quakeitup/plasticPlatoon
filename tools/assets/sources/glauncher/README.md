# Carousel G-8 grenade launcher

The drum rotates about an axis parallel to the barrel. Both
end caps use a star hub. Chamber panels repeat every 45 degrees. Only the drum
rotates through the five frames. The support sleeve passes outside its swept
volume. A raised front post and an open rear notch retain the original
sight and muzzle anchors.

## Rebuild

From the repository root, run with NumPy and Pillow. Use Sculta 0.4.8-dev on
PATH for `--export-sculta` after changing the editable scenes. Omit the flag
to build offline from the two pinned GLBs. The builder validates the scene,
hand and GLB hashes in exports.json. Keep the original procedural version in
`../../glauncher_geometry.py` and the matching `legacy_texture_bytes()` in
the builder for historical comparison.

```sh
python3 tools/assets/build_glauncher.py --export-sculta
python3 tools/assets/build_glauncher.py --verify
python3 tests/assets/test_glauncher.py
```

The builder evaluates world.sculta, then appends ../m16-trial/hands.sculta
and view.sculta for first person. The equivalent Sculta commands from
build/glauncher-export are

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

Before packaging changed meshes, follow the
[attachment, color and release checks](../../../../doc/performance/glauncher-simple-shapes.md).
