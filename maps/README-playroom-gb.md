# Playroom for GameBird

This layout was promoted to [the official Playroom](README-playroom.md) after testing. The standalone `pp_playroom_gb` remains available. In the original plan and measurements below, “official” refers to the baseline at `52fc7b6` and “copy” refers to the layout now installed as `pp_playroom`.

## Optimization plan

1. **Target the views that cost the most.** The Pi Zero 2 W averaged 9.02 FPS under bot pressure and 19.07 FPS while moving and firing. The TV and lamp spawn views accounted for 67% of the first capture’s render submission time. Each saw over 15,000 world triangles before counting pickups, combatants or weapons. Measure again from those same positions, with the same FOV.
2. **Break the long floor-level sightlines.** Test small pieces of cover that fit beneath the existing furniture. Leave routes on either side, preserve access to the shotgun and train, and fit invisible occluders entirely inside real, opaque brushwork.
3. **Reduce work across the whole room.** Test structural furniture and hint planes with full VIS. Compare the faces visible from the player starts, since a lower percentage of visible clusters alone can be misleading. Simplify repeated trim, rail and train details where the texture already carries the design.
4. **Check playability and measure.** Keep every spawn, pickup, pad and moving platform. Check collision, soft landings, sounds, the basket, train cargo and baked lighting. Compare all 18 starts and repeat the four-player, four-bot test on the handheld with isolated saves.

## What changed

- Two upright books under the TV, a picture book at the floor lamp and a pair of alphabet blocks under the table break up the long views at player height. These are solid props. Players can use them for cover and must step around them. The room outline and major furniture stay in place. The three new TrenchBroom groups are 152–154.
- Twelve more `func_occluder` volumes fit inside visible solids, including the new cover, table, bookcase and couch. GL1 loaded all 64. Selected shelf brushes now participate in the structural BSP. Extra hint cuts increased work in some views, so the copy keeps the simpler split.
- The painted track surface replaces the separate thin rails at the same top height. The dollhouse sills, curtain folds and train trim use fewer brushes. The train keeps its route, carrying surfaces and cargo.
- The map was rebuilt with full VIS and RAD. Its 170 clusters expose an average of 11,902 world faces before frustum culling, down from 12,981 across the original 131 clusters. The visible fraction rose from 63.4% to 67.7% as the cluster boundaries changed. Actual render counts below are more useful for assessing the result.

| Compiled map | Official | GameBird copy |
|---|---:|---:|
| Faces | 15,796 | 14,301 |
| Triangles across all BSP faces | 44,842 | 40,855 |
| BSP nodes | 10,324 | 9,464 |
| Authored occluders | 52 | 64 |

## Play and rebuild

The local release build can load the copy with `exec playroom_gb_dm.cfg` in the console. This starts deathmatch with the current local player setup, farthest spawns, a 20-frag limit and a ten-minute timer. Use `map pp_playroom_gb` to keep existing match rules. On a different Plastic Platoon installation, put [the test pack](../baseq2/operation-playroom-gb.pk3) alongside the game files in `baseq2/`. The pack has its own map and config names. Shared resources match the official pack byte for byte.

Edit [pp_playroom_gb.map](source/pp_playroom_gb.map) in TrenchBroom. From the repository root, run

```sh
python3 tools/maps/build_playroom_gb.py
python3 tools/maps/verify_playroom_gb.py
```

The builder uses the existing q2tool setup and copies the pack to `release/baseq2/` when that directory exists. The verifier compares the compiled map with the archived pre-optimization Playroom. It checks player starts, pickups and their supports, eight walking lanes around the new props, moving platforms, jump pads, the basket rim, soft landings, the seven sound files, lighting, VIS and the packaged assets.

## Results on December 17, 2026

The biggest gain came from blocking the long floor-level views. At the original four starting positions, bot pressure ran **33% faster**. The moving test showed fewer long stalls in both runs. The matched-start run had about the same moving average as the official map. Both phases remain below the 25 FPS goal.

### GameBird stress test

A Pi Zero 2 W ran the same `52fc7b6` GL1 engine and handheld settings for all three matches. Four local views each occupied 120 × 120 pixels on the 240 × 240 display. There were four normal bots, a 10 Hz server, a 30 FPS cap, audio, forced respawn and no match limits. Players stood still under bot pressure for 15 seconds, then all four moved forward, turned and fired for five seconds of warmup and 60 measured seconds. FPS uses elapsed time across completed frame intervals for the whole screen.

| Phase | Map and starting views | FPS | 95th percentile frame | Frames over 100 ms |
|---|---|---:|---:|---:|
| Bot pressure | Official | 9.02 | 147.4 ms | 118 |
| Bot pressure | Copy, matching starts | 11.99 | 103.8 ms | 11 |
| Bot pressure | Copy, automatic starts | 12.31 | 96.4 ms | 9 |
| Moving combat | Official | 19.07 | 92.4 ms | 30 |
| Moving combat | Copy, matching starts | 19.08 | 83.9 ms | 15 |
| Moving combat | Copy, automatic starts | 21.57 | 77.1 ms | 7 |

The first copy run picked three different starting views. For the second, the local benchmark command placed all four players at the official run’s original positions and headings before adding bots. This controls the initial views only. Combat, respawns and movement paths still varied. The matched pressure run averaged 500 draw calls per frame, down from 710. During the moving phase it averaged 268, up from 250. Neither test copy triggered thermal throttling. The peak sampled temperature was 57.5 °C. Both used isolated game directories and saves. The installed game and saves passed before-and-after file checks.

### Matched views

The desktop GL1 test used the same 480 × 480 view on both maps, with no bots. The first set used each deathmatch start at standing eye height. The second set sampled all four player cameras every three seconds from the original moving run, starting at 1.5 seconds. It reproduced position, pitch and yaw without combat effects or camera roll. Counts are per-view medians at the matching pose, averaged over the set. These are work counts, independent of handheld timing.

| Sample | Measure | Official | Copy | Reduction |
|---|---|---:|---:|---:|
| 18 starts | World triangles | 10,427 | 7,952 | 23.7% |
| 18 starts | Model triangles | 6,532 | 5,359 | 18.0% |
| 18 starts | Draw calls | 292 | 246 | 15.6% |
| 80 moving views | World triangles | 3,809 | 3,228 | 15.3% |
| 80 moving views | Model triangles | 2,312 | 2,161 | 6.5% |
| 80 moving views | Draw calls | 120.7 | 109.9 | 9.0% |

World triangle counts fell at every spawn, including from 15,412 to 7,701 at the TV and from 15,926 to 6,569 at the lamp. The books now fill part of the view at those two spawns. Four starts required slightly more draw calls. The high shelf still exposes much of the room, with 14,032 world triangles and 395 draws from the highest spawn. That view is a useful next test for reducing overhead without adding more floor cover.
