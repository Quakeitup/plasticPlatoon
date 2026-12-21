# Soldier accessories

`kit.sculta` places the officer's hatband, sunglasses and field pack in
the standing soldier's coordinate system. The helmet keeps the player's
chosen uniform color visible above the band. The three part prefixes in
the scene correspond to independently selectable models.

The production export uses Sculta 0.4.8-dev (WASM). From the repository
root, rebuild after editing the scene with

```sh
python3 tools/blind_bags/accessories.py --export-sculta
```

Use `--sculta /path/to/sculta.mjs` if the CLI is outside PATH. The
equivalent scene export is

```sh
sculta --version
mkdir -p build/soldier-style
sculta eval --strict --scene --out tools/assets/sources/soldier-style/kit.glb \
  --render build/soldier-style/kit.png --size 1000 tools/assets/sources/soldier-style/kit.sculta
```

Review `build/soldier-style/kit.png` and `build/soldier-style/inspect.txt`.
The WASM CLI prints the inspection during strict evaluation. The importer
also checks the exported GLB for watertight parts and supported transforms.
Keep the scene, GLB and `exports.json` together.

The offline conversion needs Python, NumPy, Pillow and the installed
soldier bodies. The following commands rebuild from the pinned export
and verify the resulting models and portraits.

```sh
python3 tools/blind_bags/accessories.py
python3 tools/blind_bags/accessories.py --verify
```

The generator fits the helmet and glasses to the skull and the pack to
the upper back for each of the 198 poses in both soldier animation sets.
The client copies the body frame and interpolation state to each visible
piece. In `baseq2/models/objects/soldier_style`, the helmet uses 280
triangles, the glasses 172 and the pack 312. Each shares `skin.png`.
The collection icons in `baseq2/pics/bags/style0.png` through `style2.png`
use the same painted meshes.
