#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' -O2 -g -UNDEBUG ${TEST_CFLAGS:-} \
    tests/fire_predict/fire_predict_test.c -lm -o "$test_build/fire_predict_test"
"$test_build/fire_predict_test"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' -O2 -g -UNDEBUG \
    -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} tests/fire_predict/view_motion_test.c \
    src/common/shared/shared.c -Wl,--gc-sections -lm -o "$test_build/view_motion_test"
"$test_build/view_motion_test"
