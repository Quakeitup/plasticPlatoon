#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -Wall ${TEST_CFLAGS:-} tests/input/ads_move_scale_test.c \
    -lm -o "$test_build/ads_move_scale_test"
"$test_build/ads_move_scale_test"
