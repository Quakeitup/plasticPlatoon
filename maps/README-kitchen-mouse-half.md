# Kitchen — Half-size mouse holes

Run `map pp_kitchen_mouse_half` to play this copy. To compare with the
larger openings, run `map pp_kitchen_mouse`. Both maps use the same
[route and landmarks](README-kitchen-mouse.md).

The openings are 56 units wide and 64 units tall at the crown. The arch
has higher shoulders relative to its width so the 32 × 56 standing player
can walk through. The boards, ramp, landings and plumbing retain their
original dimensions.

Edit [pp_kitchen_mouse_half.map](source/pp_kitchen_mouse_half.map) in
TrenchBroom. The two wall surrounds and the fragments on the ground are
in **Passage | openings**. The comparison soldiers only appear in the
screenshots.

From the project root, adjust the q2tool path as needed and run

```sh
python3 tools/maps/build_kitchen_mouse_half.py --tool ../q2tools-220/build/q2tool
python3 tools/maps/verify_kitchen_mouse_half.py
```

The builder packages this version as `operation-kitchen-mouse-half.pk3`
and copies it to an existing portable release.
