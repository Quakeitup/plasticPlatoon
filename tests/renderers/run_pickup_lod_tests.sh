#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -Wall -Wextra -O2 -g -UNDEBUG ${TEST_CFLAGS:-} \
    -DYQ2OSTYPE='"test"' -DYQ2ARCH='"test"' \
    -D_DEFAULT_SOURCE -ffunction-sections -fdata-sections tests/renderers/pickup_lod_test.c \
    src/client/refresh/files/models.c src/common/shared/shared.c -Wl,--gc-sections -lm -o "$test_build/pickup_lod_test"
"$test_build/pickup_lod_test"
