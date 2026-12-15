#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
# Exercise the actual spawn callbacks, rocket implementation and save tables.
make -s -j4 DEBUG=1 QUIET=1 game
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -O2 -g -UNDEBUG ${TEST_CFLAGS:-} \
    -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' -DDEDICATED_ONLY \
    -ffunction-sections -fdata-sections -Wl,--gc-sections \
    tests/heavy_tank/game_test.c tests/heavy_tank/terrain.c $(find build/debug/baseq2 -name '*.o' -print) \
    -lm -o "$test_build/game_test"
"$test_build/game_test" "$test_build/tank.sav"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/heavy_tank/client_test.c src/client/cl_entities.c src/common/shared/shared.c \
    -Wl,--gc-sections -lm -o "$test_build/client_test"
"$test_build/client_test"
