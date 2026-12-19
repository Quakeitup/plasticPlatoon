# M1 Ember flamethrower

The pickup and soldier share a 688-triangle assembly. The wand has a
left-side pressure gauge facing the operator, a shield ahead of the
support hand and a flared octagonal bell with a recessed opening.
The soldier's original independent tank and hose motion remains in
`../../build_flamethrower.py`. The 884-triangle view includes the shared
M16 hands, full sleeves, a notched rear sight and the hose. VR takes
only the 292-triangle world wand, centered on its grip.

## Rebuild

Use Python with NumPy, Pillow and the local project source archive.
The normal generator checks the world and view GLBs against the source
hashes in exports.json. It also builds offline without Sculta. Add
`--export-sculta` on the first command after editing these scenes or
the shared hands. Use Sculta 0.4.8-dev on PATH for that step.

From the repository root, run the following. When the held mesh changes,
review the nozzle rim indices and update its pinned MD2 hash in
`tools/assets/build_player_muzzle_points.py` before regenerating the table.

```sh
python3 tools/assets/build_flamethrower.py
python3 tools/assets/build_vr_hands.py --write
python3 tools/assets/build_player_muzzle_points.py --review
make -j4 all
python3 tools/assets/build_flamethrower.py --verify
python3 tools/assets/build_vr_hands.py --verify
python3 tests/assets/test_flamethrower.py
python3 tests/assets/test_viewmodel_depth.py
sh tests/input/run_flamethrower_model_ads_tests.sh
python3 tools/assets/build_overlay.py --verify
```

The export step assembles world.sculta by itself, then appends
../m16-trial/hands.sculta and view.sculta for the view model. It keeps
the assembled scenes, previews and inspection reports in
`build/flamethrower-export/`. The equivalent commands in that directory
are

```sh
for name in world view; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

The previous procedural wand and painter are retained as
`flamethrower_geometry.build_flamethrower` and
`build_flamethrower.legacy_texture_bytes`. See the
[performance notes](../../../../doc/performance/flamethrower-simple-shapes.md)
for the full capture procedure.
