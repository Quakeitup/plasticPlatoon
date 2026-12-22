# Zombie models

The infected rifleman and the Monstrosity share the platoon’s steel pot
helmet, field jacket, pouches, trousers and boots. `uniform.sculta` defines
the common shapes, solid black plastic and bright red eyes. The
rifleman reaches with three hooked claws. The Monstrosity has torn sleeves,
crossed straps, curled fists and tusks around a wider jaw.

The builder stores the Sculta pigments in one 256×256 skin,
`models/zombie/plastic.png`, slot 0. The bodies and hands use pure black
including the teeth, tusks and claws. Only `HeadEyeL` and `HeadEyeR` use
the red `Fever` tile. The client applies `RF_FULLBRIGHT` to the body so
the eyes stay bright in shadow. The Climbing Claw and its cord share the
soldier's black Resin tile. Other ability models use their own tiles.

## Rebuild and verify

Run from the repository root with Python, NumPy and Pillow. The normal
rebuild uses the eleven checked GLBs, each pinned with its editable sources
in `exports.json`. The animation rig is in
[`zombie_animation.py`](../../zombie_animation.py). Its joint names use
prefixes on Sculta parts, such as `LFore` for the left forearm and hand.
Each continuous trouser leg has a ring at the knee pivot (Z = −8.3 for
the rifleman and −10 for the Monstrosity). That ring rotates halfway
between the thigh and the shin.

```sh
python3 tools/assets/build_zombie.py
python3 tools/assets/build_zombie.py --verify
python3 tools/assets/sources/zombie/review.py
make -j4 assets
python3 tools/assets/build_overlay.py --verify
```

The builder checks each part's dimensions after expanding GLB instances,
then tests the MD2 topology, quantized faces, skin path, frame counts,
floor contact, strike recovery, aim, VR grip interpolation and tentacle
reach. The review command uses the project's CPU rasterizer to show decoded
game poses in `build/zombie/body-poses.png`, `monster-poses.png`,
`attacks.png`, `deaths.png` and `powers.png`. Those sheets fit each pose individually.
`strikes.png` compares the guards, claw swings and overhand throw from the eye
at a fixed horizontal field of view of 90 degrees.

## Edit the geometry

The checked exports use [Sculta 0.4.8-dev](https://github.com/wrong-nebula/sculta/tree/bdf85539a2b458ba50e2acd92ec8a15d3bbc048b)
with its Node.js WASM CLI. With `sculta` on PATH, refresh the pinned inputs
and game assets after editing any scene.

```sh
sculta --version
python3 tools/assets/build_zombie.py --export-sculta
```

Review the four-view PNGs and geometry reports in `build/zombie/`, then
repeat verification and the pose review above. The export starts with
`common.sculta`, adds `uniform.sculta` for body, monster, claws, gauntlets,
climbing_claw and sinew, then appends the named scene. It runs the following command
per assembly from the preview directory.

```sh
sculta eval --strict --scene --out body.glb --render body.png --size 1200 body.sculta
```

The native CLI also runs `sculta inspect body.glb`. The WASM CLI provides
per-part manifold and bounding box diagnostics during strict evaluation.
The builder reads back the GLB and verifies the watertight flags and
dimensions in either case.

## Animation and pivots

Game coordinates use +X forward, +Y left and +Z up. All fifteen MD2s install
under `baseq2/models/zombie/`. Frame numbers below are zero-based.

The live rig solves knee and hip angles from boot targets in `plant()`.
For falls, edit the 10 Hz keys in `falls()`. The Monstrosity shares the
initial motions and has its own contact and recovery keys. The last frame
of each clip also serves as the stationary corpse in the body queue.

| Frames | Fall |
| --- | --- |
| 173–177 | Crouch collapse over folded knees |
| 178–183 | Back slam, leg kick and rebound |
| 184–189 | Shoulder roll onto the right arm |
| 190–197 | Knees buckle, last reach and forward fall |

`AttackPose()` in `src/game/player/zombie.c` pairs each six-frame hand
sequence with the inner six keys of an eight-frame body clip. Held attacks
cycle through all three strikes. Rage advances both views two keys at a
time. The throw starts at 19 in the hands and 199 on the body. The rock
launches immediately and the arms reach full extension one tick later.

After changing animation selection, run `sh tests/sandstorm/run_tests.sh`
and `sh tests/performance/run_effects_tests.sh`, then rebuild with
`make -j2 game client`.

| Model | Triangles | Frames and placement |
| --- | ---: | --- |
| body | 2,052 | Player origin with feet at −24. Paired rake 214–221, right slash 46–53, left slash 206–213. |
| monster | 2,792 | Same origin, standing top near +48. Cross 46–53, jab 206–213, uppercut 214–221, throw 198–205. |
| claws | 968 | First person. Ready at 0, paired cut framing the reticle at 3, single cuts at 9 and 15, recovery at 6, 12 and 18. |
| left, right | 484 each | Each hand from the claws assembly shortened at its cuff. Controller grip at origin, 32 units per metre. Ready at 0, strike at 1. |
| fists | 1,152 | First person. Guard at 0, cross at 3, jab at 9, uppercut at 15. Throw 19–24 with extension at 20. |
| fist_l, fist_r | 576 each | Monstrosity controller grips. Guard at 0, strike at 1. |
| wings | 392 | Player origin. Eight-frame flap loop with the tips trailing the roots. |
| climbing_claw | 380 | Three curved talons meet the impact plane at X=0. The wrist joins the cord at X=−16. |
| sinew | 20 | Taut black cord. Frame 0 spans 1 unit and frame 47 spans 48 units. |
| tentacle | 104 | One link from X=0 to X=16. Place at intervals up to 14 units. |
| grabber | 548 | Six-frame jaw cycle. Latch at 3 with the tips about 14 units ahead. |
| boulder | 160 | Centered, about 10 units radius. Spin via the projectile entity. |
| spore | 224 | Centered, about 4 units radius. Shared by the spore abilities. |

The fists share the `LFore` and `RFore` parts of `monster.sculta`.
`gauntlets.sculta` adds cuff rings and four raised knuckle ridges per hand
to the first-person and VR meshes. The `Mount` on `wings.sculta` stays
fixed between the flapping halves and extends into the tunic, including
when the client lowers the wings by 12 units for crouching.
