# Pine Loop Playroom — Optimized

Load `map pp_playroom_opt` or run `exec playroom_opt_dm.cfg` for Deathmatch.
This standalone copy was promoted to the [official Playroom](README-playroom.md)
with the original wicker basket restored in both versions. Use the Toy Room
menu entry or `map pp_playroom` for the official level. The pre-optimization
backup is available with `map pp_playroom_backup`.

## Edit and rebuild

Open [pp_playroom_opt.map](source/pp_playroom_opt.map) in TrenchBroom's
Quake 2 configuration. This copy has its own editable source. From the
repository root, with q2tools-220 and Pillow installed, run

```sh
python3 tools/maps/build_playroom_opt.py
python3 tools/maps/verify_playroom_opt.py
./release/play-portable.sh +exec playroom_opt_dm.cfg
```

Use `--tool /path/to/q2tool` on the build command to select a compiler.
The builder runs full VIS and baked lighting, writes
`baseq2/operation-playroom-opt.pk3` and installs it in an existing portable
release. The verifier compares gameplay placements, support heights and
train cargo against the original BSP and checks the occluders and package.
