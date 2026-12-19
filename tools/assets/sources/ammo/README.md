# Sculta ammo pickups

Each scene appends one pickup to the shared shape and material helpers
in `common.sculta`. The coordinates use positive Z up, with the original
pickup pivot, floor height and first frame name. Every item uses one
256 by 256 atlas. Labels, cartridge emblems, colored bands and tank straps
are painted by `../../ammo_finish.py`. The first row keeps the original
VR grenade swatches.

| Scene | Triangles | Identifying features |
| --- | ---: | --- |
| shells | 116 | Short red-lidded case, squared shell markings |
| bullets | 116 | Tall green chest, gold latches and brass cartridge markings |
| grenades | 144 | Open pull ring, folded safety lever and a star on a segmented body |
| gl_ammo | 76 | Two flat yellow caps above a green GL ROUNDS holder |
| rockets | 124 | Red nose, checker band and four swept fins |
| cells | 176 | Twin tanks with the M1 flame stamp and a NAPALM strap |
| slugs | 200 | Four brass rounds on a blue-striped SNIPER clip |

The generator writes identical distant siblings for shells, bullets and
grenades. It leaves the projectile and hand-view generators untouched.
The original procedural geometry and palette remain available in
`ammo_geometry.py` and `build_ammo.texture_bytes()`.

## Build and test

From the repository root use Python with NumPy, Pillow and the checked
source archive. The builder verifies the pinned GLBs and source hashes
in `exports.json`. Add `--export-sculta` to the first command after editing
a scene, with Sculta 0.4.8-dev on PATH. Offline builds use the checked GLBs.

```sh
python3 tools/assets/build_ammo.py
python3 tools/assets/build_ammo.py --verify
python3 -S tools/assets/verify_ammo_runtime.py
python3 -S tools/assets/build_pickup_lods.py --refresh-authored
python3 tests/assets/test_ammo.py
python3 tests/assets/test_pickup_lods.py
make -j4 all
python3 tools/assets/build_overlay.py --verify
```

Scene export writes assembled sources, previews and inspection reports
to `build/ammo-export/`. The equivalent export commands in that directory are

```sh
for name in shells bullets grenades gl_ammo rockets cells slugs; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

See the [pickup notes](../../../../doc/performance/ammo-simple-shapes.md)
for asset ownership and verification.
