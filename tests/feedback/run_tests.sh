#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
make -s -j4 DEBUG=1 QUIET=1 game
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -O2 -g -UNDEBUG ${TEST_CFLAGS:-} \
    tests/feedback/feedback_test.c $(find build/debug/baseq2 -name '*.o' -print) \
    -lm -o "$test_build/feedback_test"
"$test_build/feedback_test"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -O2 -g -UNDEBUG -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/feedback/style_test.c src/game/player/pp_feedback.c src/common/shared/shared.c -Wl,--gc-sections -lm \
    -o "$test_build/style_test"
"$test_build/style_test"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/feedback/precache_test.c src/client/cl_feedback.c src/common/shared/shared.c \
    -Wl,--gc-sections -lm -o "$test_build/precache_test"
"$test_build/precache_test" > "$test_build/registered"
sort "$test_build/registered" > "$test_build/sorted"
printf '%s\n' baseq2/pics/fb/*.png baseq2/sound/fb/*.wav | sort | diff -u - "$test_build/sorted"
python3 tools/assets/build_feedback_hud.py --verify
