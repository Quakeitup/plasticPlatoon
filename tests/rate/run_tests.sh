#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -O2 -g -UNDEBUG -Wall ${TEST_CFLAGS:-} \
    tests/rate/rate_test.c -o "$test_build/rate_test"
"$test_build/rate_test"
