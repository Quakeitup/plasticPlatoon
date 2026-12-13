#!/bin/sh
# Run from a Linux development host. Pass an APK path to test data installation.
set -eu
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
if [ -n "${OPENXR_PATH:-}" ]; then
    xr="-I$OPENXR_PATH/prefab/modules/headers/include"
else
    xr=-I/usr/include
fi
for test in vr_input_test vr_math_test vr_join_test; do
    "${CC:-cc}" -O2 -std=c11 -D_DEFAULT_SOURCE "$xr" "tests/vr/$test.c" -lm -o "$tmp/$test"
    "$tmp/$test"
done
for test in vr_vehicle_test vr_hands_test; do
    "${CC:-cc}" -O2 -std=gnu11 "$xr" -DPP_VR -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
        -ffunction-sections -fdata-sections "tests/vr/$test.c" src/client/cl_entities.c \
        src/common/shared/shared.c -Wl,--gc-sections -lm -o "$tmp/$test"
    "$tmp/$test"
done
"${CC:-cc}" -O2 -std=gnu11 $(sdl2-config --cflags) \
    -Isrc/client/refresh/gl3/glad-gles3/include -DPP_VR -DYQ2_GL3_GLES3 \
    -DYQ2_GL3_GLES -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -ffunction-sections -fdata-sections tests/vr/vr_projection.c \
    src/common/shared/shared.c src/client/refresh/files/surf.c \
    -Wl,--gc-sections -lm -o "$tmp/vr_projection"
"$tmp/vr_projection"
sh tests/splitscreen/run_state_tests.sh
if [ "$#" -gt 0 ]; then
    if command -v javac >/dev/null; then
        javac -d "$tmp" android/GameData.java tests/vr/GameDataTest.java
    else
        java -m jdk.compiler/com.sun.tools.javac.Main -d "$tmp" android/GameData.java tests/vr/GameDataTest.java
    fi
    java -ea -cp "$tmp" org.plasticplatoon.vr.GameDataTest "$1" "$tmp/files"
fi
