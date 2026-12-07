#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -O2 -g -UNDEBUG ${TEST_CFLAGS:-} \
    tests/jump_sound/jump_sound_test.c -lm -o "$test_build/jump_sound_test"
"$test_build/jump_sound_test"
echo "jump sound: footstep-level volume and minimum gap passed"
