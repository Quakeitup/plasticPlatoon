#!/bin/sh
# Check the native Android output before packaging. The engine dlopens the
# renderer and game, so the linker alone won't catch missing entry points.
set -eu
export LC_ALL=C
libs=${1:-"$(dirname "$0")/../../android/libs/arm64-v8a"}
if [ -z "${READELF:-}" ] && [ -n "${ANDROID_NDK_HOME:-}" ]; then
    for tool in "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin/llvm-readelf; do
        if [ -x "$tool" ]; then READELF=$tool; break; fi
    done
fi
: "${READELF:=readelf}"

fail() {
    echo "Android check failed: $*" >&2
    exit 1
}

check_library() {
    lib=$libs/lib$1.so
    [ -s "$lib" ] || fail "missing $lib"
    "$READELF" -h "$lib" | grep -Eq 'Machine:.*AArch64' || fail "$lib requires arm64"
    "$READELF" --dyn-syms --wide "$lib" | awk -v symbol="$2" '
        $4 == "FUNC" && $5 == "GLOBAL" && $6 == "DEFAULT" && $7 != "UND" && $8 == symbol { found = 1 }
        END { exit !found }' || fail "$lib does not export $2"
}

check_library main SDL_main
check_library game GetGameAPI
check_library ref_gles3 GetRefAPI
check_library SDL2 SDL_Init
check_library openxr_loader xrGetInstanceProcAddr

for dep in SDL2 openxr_loader; do
    "$READELF" -d "$libs/libmain.so" | grep -Fq "[lib$dep.so]" ||
        fail "libmain.so does not link lib$dep.so"
done
if "$READELF" -d "$libs/libgame.so" | grep -Fq '[libopenxr_loader.so]'; then
    fail 'libgame.so must be independent of OpenXR'
fi
echo 'Quest arm64 libraries, entry points and dependencies passed'
