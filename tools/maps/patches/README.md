# Map compiler for Toy Room and Tile Tide

Use a private build of [q2tools-220](https://github.com/qbism/q2tools-220).
The brush precision patch clips polygons at a scale appropriate for the
map bounds. It also keeps one common corner when a large face splits into
three or more pieces. Those changes close cracks in the two shelf shells
and the top of the Toy Room lamp. The lightmap patch moves the sampling
point back onto an angled face if its texture midpoint falls inside a solid.

From the Plastic Platoon root on Linux, with a local q2tools-220 clone in
`../q2tools-220`, run these commands once. They unpack a clean source copy
into the ignored build directory and leave the compiler checkout untouched.

```sh
mkdir -p build
work=$(mktemp -d "$PWD/build/q2tools-arena.XXXXXXXX")
git -C ../q2tools-220 archive 2e7f08a CMakeLists.txt src | tar -x -C "$work"
patch -d "$work" -p1 < tools/maps/patches/q2tools-lightmap-anchor.patch
patch -d "$work" -p1 < tools/maps/patches/q2tools-brush-precision.patch
cmake -S "$work" -B "$work/build" \
  -DCMAKE_C_FLAGS="-O3 -ffp-contract=off -pthread -DUSE_PTHREADS"
cmake --build "$work/build" --parallel 3
export Q2TOOL="$work/build/q2tool"
```

The export selects the compiler for this shell. For later builds set
`Q2TOOL` to that executable again or pass its path to the map builder
with `--tool`. The builders use the normal 4096-unit bounds for these two
rooms, with `-radmin 0.0002` for bounced light and `-maxlight 192` to limit
the brightest baked samples while preserving their color.

Run `python3 tools/maps/audit_edges.py --csv build/map-edges.csv` after
rebuilding. Each row gives a face, material and both endpoints for
inspection. An unmatched edge can also be an intentional opening or an
overlap, so check the location in the game.
