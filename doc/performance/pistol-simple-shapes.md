# Pistol and first-person hand

## Current P-7

The [Sculta sources and rebuild guide](../../tools/assets/sources/pistol-trial/README.md)
cover the installed model. The pickup and held versions use 196 triangles
and 236 render vertices, previously 200 and 276. The first-person version
uses 622 triangles and 525 render vertices, previously 624 and 706.
All roles share the same 256 by 256 artwork. A molded palm covers the
backstrap, with a separate thumb tip, three curled fingers, an index finger
and a seven-ring sleeve. The hand overlaps the grip internally. The two
rear dots and front bead retain the existing sight alignment.

## Previous procedural P-7

The first-person P-7 has broad slide bevels, a recessed shoulder, a swept rear
tang and a tapered nose. The real front blade sits between two sloped rear
sight ears. The hip pose shows the gripping fingers, palm and rolled cuff.
The entire 256 by 256 first-person atlas uses molded soldier green, including
the sight marks and stamped star. All ten player pigments cover the entire
pistol and hand. The pickup and held pistols use the original world artwork.

| Version | Previous triangles | Current triangles | Reduction |
| --- | ---: | ---: | ---: |
| First person with right hand and arm | 1,400 | 624 | 55.4% |
| Player-held | 1,580 | 200 | 87.3% |
| Enemy-held, including taller variant | 1,616 | 200 | 87.6% |
| New world/pickup mesh | No prior mesh | 200 | — |

`pistol_geometry.add_pistol_hand` fits the hand to the grip at the same
uniform scale as the M16. The index finger curls into the guard. Three
separately tapered fingers wrap the front of the grip. The thumb grows from
the upper edge of the palm. A rounded ridge joins the thumb pad to the index
knuckle and cups the back of the handle just below the slide. The stippled
backstrap stays visible inside that curve from the hip and over the sights. The thumb shares
vertices, lighting normals and texture coordinates with the palm.
The complete hand, sleeve and pistol draw together
as a single MD2 with the `v_blast/sidearm.png` atlas.

The real rear notch and front blade move onto the eye's center ray over the
shared 0.18-second aim transition. Each local player owns its own state; each
weapon supplies its own sight and muzzle offsets. Switching weapons resets
the transition. Releasing aim returns to the hip pose, with normal procedural
recoil and raising. Unsupported weapons retain their image overlays.

The first-person mesh remains one frame for the static renderer cache. All
198 player and 475 enemy attachment poses retain their original frame names
and follow rigid motion fitted to the archived pistol. The held grip center
stays at the previous attachment point while the longer muzzle follows the
new silhouette. Tall attachments retain
the existing foot-anchored 1.2 scale. The muzzle table follows the new barrel
rim through every player pose. All gun, hand and forearm components have closed
surfaces. Tests on the exported triangles check for hand and wrist crossings
through the grip, frame, slide, guard and trigger. Rays from both eye positions
check the shape of the exposed backstrap. Rays from inside the handle check how closely the hand
fits its back and sides.

The pistol remains the always-owned starting weapon. Its new world-model
reference enables review/editor placement without changing pickup/drop rules.
The legacy converter and optional Pi overlay omit the replaced models, so
neither can restore the old pistol over the new main package.

## Rebuild and verify

```sh
.venv/bin/python tools/assets/build_pistol.py
python3 tools/assets/build_soldier_height.py
python3 tools/assets/build_player_muzzle_points.py
python3 tools/assets/build_color_variants.py
make -j4 all
python3 tools/assets/build_overlay.py --output baseq2/plastic-platoon.pk3

.venv/bin/python tests/assets/test_pistol.py
.venv/bin/python tests/assets/test_authored_hands.py
.venv/bin/python tools/assets/render_pistol_hand.py --output build/pistol-hand-qa
sh tests/input/run_pistol_model_ads_tests.sh
.venv/bin/python tests/assets/test_player_muzzle_points.py
.venv/bin/python tests/assets/test_color_variants.py
python3 tools/assets/verify_pistol_runtime.py
.venv/bin/python tools/assets/build_platoon.py verify
python3 tools/assets/build_overlay.py --verify --output baseq2/plastic-platoon.pk3
```

`pistol-manifest.json` records exact assets, source archive, generator
dependencies, triangle counts, all-pose validation and sight anchors. The
generated `pistol_model_ads.h` binds the runtime alignment to those anchors.
Normal builds verify the checked outputs using only the Python standard
library. Reauthoring needs NumPy and Pillow.

`capture_m16.py --weapon Pistol --ads` captures actual first-person, sight,
firing, release, held and world views in an isolated game. Add `--four` and
`--mixed-weapons` to check pistol/M16 aiming independently across four players.
`--weapon Shotgun` selects the authored pump shotgun and its model sights.
The double-barrel shotgun also uses this model-ADS path with its own offsets.
The geometry reduction is measured; a Raspberry Pi frame-rate improvement
requires a separate target-device comparison.

`render_pistol_hand.py` generates six paired diagnostics from the actual
exported MD2: the player's eye, both rear three-quarter angles, both sides,
and a lower rear view of the wrist. Temporary contrasting gun/hand colors
expose contact and occlusion; hand-only silhouettes show the mitten without
the gun masking its shape. These are geometry checks, not game screenshots.
