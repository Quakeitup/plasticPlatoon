#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -O2 -g -UNDEBUG -Wall ${TEST_CFLAGS:-} \
    tests/stringcmd/stringcmd_test.c -o "$test_build/stringcmd_test"
"$test_build/stringcmd_test"
