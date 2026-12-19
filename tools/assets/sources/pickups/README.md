# Field pickups and M-8 shell

These editable Sculta scenes use game units and Z up. Each MD2 has one
static frame and a single 256 × 256 RGB skin. The pad prints and UV layouts
live in [field_finish.py](../../field_finish.py).

| Item | Scene | Triangles | Recognition cue |
| --- | --- | ---: | --- |
| Light bullets | light | 152 | Curved magazine, blue tape and exposed brass |
| Proximity mines | mines | 212 | Two striped discs with an amber sensor |
| Power cube | power | 140 | Battery terminals, lightning bolt and gauge |
| Loose sprue | sprue | 64 | Stamped open hub |
| Sprue pack | pack | 236 | Breakaway hub and miniature spanner |
| Mortar pickup | mortar | 156 | Pinched waist, twin cream stripes and four fins |
| Mortar in flight | mortar | 128 | Six-sided shell with the same four fins and atlas |

The two mortar exports share a profile. The pickup stands upright on the
fins. The flight export uses six radial segments in place of eight and
rotates the nose to local +X. This puts the fins below the shell on ascent
and above it during the strike. The GL holder has a separate
[scene](../ammo/gl_ammo.sculta). Each ammo slot keeps its own class,
quantity and rules, including deathmatch item substitutions.

## Build

Run from the repository root with NumPy and Pillow. The first command
needs Sculta 0.4.8-dev on PATH. Omit the flag to use the pinned GLBs
offline. The script assembles the shared definitions in `common.sculta`
with each scene and checks the source and export hashes in `exports.json`.

```sh
python3 tools/assets/build_field_pickups.py --export-sculta
python3 tools/assets/build_field_pickups.py --verify
python3 -S tools/assets/verify_field_pickups.py
python3 tests/assets/test_field_pickups.py
sh tests/projectiles/run_tests.sh
sh tests/hud/run_tests.sh
make -j4 all
python3 tools/assets/build_overlay.py --verify
```

Review the PNGs and inspection reports in `build/field-pickups`. The
equivalent commands in that directory are

```sh
for name in light mines power pack sprue mortar flight; do
    sculta eval --strict --scene --out "$name.glb" --render "$name.png" --size 1200 "$name.sculta"
    sculta inspect "$name.glb"
done
```

The existing light bullet, mine and sprue generators retain their original
source geometry. Their normal commands write the Sculta pickups, and
continue to build the icons, placed mine, armed mine skin and shop art.
The sprue icons use the new profiles. The generator synchronizes the pack,
its skin and its icon inside Sandbox Assault and checks that all other
archive members retain their content. The power key's original battery
recipe and HUD icon remain in the support generator.

```sh
python3 tools/assets/build_light_bullets.py
python3 tools/assets/build_proximity_mine.py
python3 tools/assets/build_sprues.py
python3 tools/assets/build_support_models.py
python3 tools/assets/build_field_pickups.py
```

## Before and after

Unpack the original game archive under `build/pickup-review/before/baseq2`
before rebuilding the game. Render the original MD2s and current files
with Blender, then compose the comparison sheets with Pillow and the
Ubuntu fonts.

```sh
mkdir -p build/pickup-review/before/baseq2
unzip -oq release/baseq2/plastic-platoon.pk3 'models/*' -d build/pickup-review/before/baseq2
# Rebuild the pickups, then render from the repository root.
blender -b --factory-startup -noaudio -t 6 --python-exit-code 1 -P tools/assets/render_pickups.py
python3 tools/assets/compare_pickups.py
```

Both sheets use studio lighting. The previous mortar slot shares the GL
model. Only that pair is framed separately to show both silhouettes.
For a live test, place `ammo_gl_rounds` and `ammo_mortar_rounds` in a review
map and use [the projectile capture tool](../../../performance/capture_projectiles.py)
with `--cases mortar launcher` to inspect both shots.
