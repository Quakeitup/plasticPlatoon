# Heavy weapon comparisons

The comparison uses two release archives and the actual MD2 meshes. The studio
renders use the same camera per pair, framed on the earlier weapon. GL1
screenshots use a single green player in the review room. The hip view is
captured after returning from aim so the weapon has finished rising. The
sniper shows the existing scope mask when fully aimed.

Use fresh output directories, a host build with symbols, NumPy, Pillow,
Blender 5.3 and the Ubuntu and Ubuntu Mono fonts. From the repository root,
save the original package **before** installing a revision.

```sh
d=build/arsenal
mkdir -p "$d/before/baseq2"
cp release/baseq2/plastic-platoon.pk3 "$d/before.pk3"
unzip -q "$d/before.pk3" 'models/weapons/*' -d "$d/before/baseq2"
```

After following the individual weapon rebuild instructions, verify the
attachments, team colors and release. The map compiler path can be set
through `Q2TOOL`.

```sh
python3 tools/assets/build_player_muzzle_points.py --check
make -j4 all
python3 tools/assets/build_overlay.py --verify
cp release/baseq2/plastic-platoon.pk3 "$d/after.pk3"
python3 tools/performance/compile_map.py --source maps/fixtures/pp_m16_review.map \
    --tool "${Q2TOOL:-build/map-compiler/q2tool-lightmap-fixed}" --rad-ambient 55 \
    --profile release --build-dir "$d/compiler" --output-dir "$d"
for tag in before after; do
    while read -r code weapon; do
        python3 tools/performance/capture_m16.py --file-controls --ads --weapon "$weapon" \
            --label "$tag-$code" --package "$d/$tag.pk3" --output "$d/$tag-$code" \
            --map-file "$d/pp_m16_review.bsp" </dev/null
    done <<'WEAPONS'
chain Heavy Machinegun
rail Sniper Rifle
launch Grenade Launcher
rocket Rocket Launcher
hyperb M1 Flamethrower
bfg Mortar Cannon
WEAPONS
done
blender -b --factory-startup -noaudio -t 4 --python-exit-code 1 -P tools/assets/render_arsenal.py -- both
blender -b --factory-startup -noaudio -t 4 --python-exit-code 1 -P tools/assets/render_arsenal.py -- both --grip
python3 tools/assets/compare_arsenal.py --gallery
```

Open `build/arsenal/compare.html` locally or use the four PNG sheets
`world.png`, `grips.png`, `game.png` and `sights.png`. The comparison checks
mesh and skin bytes against the archives and verifies screenshot hashes.
`stats.json` records per-model counts. The two studio views show the
uncropped assets outside the game camera. Neither the studio renders nor
the desktop GL1 captures measure GameBird performance.
