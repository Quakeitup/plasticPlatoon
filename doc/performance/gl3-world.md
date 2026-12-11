# GL3 world rendering measurements

The GL3 and GLES3 renderers now [group visible surfaces and skip unused lighting layers](renderer.md#persistent-world-resources).
This pass targets two costs that scale with the number of cameras or pixels.
It keeps the original geometry, culling, texture quality, dynamic lights and simulation.

## Toy Room on the software renderer

Each row summarizes three runs at 640×480 total. Each run captured 140 complete
display frames and discarded the first 40. The table gives the median of the
three run medians and the median of the three run P95 values. Lower is better.

| Players | Median before → after | Reduction | P95 before → after | GL calls before → after |
| --- | ---: | ---: | ---: | ---: |
| 1 | 60.10 → 41.28 ms | 31.3% | 80.95 → 55.98 ms | 5,503 → 42 |
| 2 | 95.59 → 66.60 ms | 30.3% | 118.28 → 90.37 ms | 12,660 → 85 |

The captures used the same camera coordinates, angles and entity counts
after warmup. The solo view submitted 15,541 world triangles and 624 model
triangles per frame. The two views together submitted 35,552 world triangles
and 2,624 model triangles. The new code did not stream world indices in either
case. A multi-draw counts as one API call even if the driver executes many
individual draws. Process RSS fell by 9.1–9.8 MiB in these captures.

The test used an x86-64 Linux host with Mesa 25.2.8 llvmpipe, LLVM 20.1.2,
two software rasterizer threads and SDL's offscreen driver. Frame intervals
include the client and server work, renderer and offscreen swap. The cameras
were stationary with no active combat during the measured intervals.
These numbers do not predict hardware GPU, Game Bird, GL1 or combat performance.

## Reproduction

The baseline GL3 renderer was built from `f0c136c`. Both versions used the
same client, game module and asset packages. The local Toy Room alpha pack
`operation-toy-room.pk3` had SHA-256
`b85727154183a400ef7cb20753e96637bf56bf9f4b1a3d589e4e2f97fbd7fba9`.
The archive is a work-in-progress map and may differ across checkouts.

Build the client, game and renderer in release mode. Copy the binaries,
tuning directory and PK3s into an isolated runtime so portable mode writes
only there. Compare the two renderer builds by swapping only `ref_gl3.so`
between launches. Use a fresh label for each capture and run them serially.
The order here was baseline, optimized, optimized, baseline, baseline, optimized,
each with the solo capture first.

```sh
runtime=$(mktemp -d)
mkdir "$runtime/baseq2"
cp release/quake2 release/ref_gl3.so "$runtime/"
cp -r release/baseq2/game.so release/baseq2/tuning release/baseq2/*.pk3 "$runtime/baseq2/"
export SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2

capture_toy_room() {
    label=$1
    shift
    python3 tools/performance/run_benchmark.py \
        --binary "$runtime/quake2" --data "$runtime" --label "$label" \
        --renderer gl3 --map pp_toy_room --size 640x480 \
        --frames 140 --warmup 40 --pose 0 -816 -752 272 21 48 \
        --set cl_gun 1 --set viewsize 100 --set gl3_colorlight 1 \
        --set gl3_static_world 1 --set gl3_batch_world 1 "$@"
}
capture_toy_room solo-1
capture_toy_room split-1 --players 2 --pose 1 -724 -540 32 0 90
```

The runner enables per-view counters, particles, lights and entities.
It disables VSync, MSAA, anisotropy, shadows and sound for both builds.
The timing comparison includes both optimizations. Setting
`gl3_batch_world 0` disables only batching.

## Correctness checks

Separate before/after screenshot comparisons used `cl_gun 0` to remove
foreground idle motion. The timed runs kept the first-person model visible.
The 640×480 TGA files matched byte for byte for Toy Room in GL3 color,
grayscale and streaming modes and GLES3 color, and for GL3 Attic and Tile Tide
at their starts. Those last two comparisons used `fixedtime 30` for the
screenshots. In the Attic capture, batching inline brush models as well as
the world brought 2,683 API calls down to 424 for the same 7,539 world triangles.

An isolated copy of the release files also completed a four-player GL3 check
on Toy Room with shadows enabled. All 36 frames after warmup contained four
320×240 views with distinct player slots. This check verified rendering only.

The previous GLES3 grayscale shader assigned an integer to a float output.
Mesa rejected it at startup and the engine selected GL1. The fixed shader
uses a floating-point literal. Check the GL version and shader log as well as
the requested renderer. GLES3 grayscale ran successfully on two launches.

Run `python3 tests/run_renderer_tests.py --sanitize` for the headless GL
regression tests, including changes in per-view light masks, fallback
rendering, animated and translucent surfaces, and map changes.
