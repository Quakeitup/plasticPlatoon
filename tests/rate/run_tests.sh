#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -O2 -g -UNDEBUG -Wall ${TEST_CFLAGS:-} \
    tests/rate/rate_test.c -o "$test_build/rate_test"
"$test_build/rate_test"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -Wall -fno-strict-aliasing -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/rate/motion_test.c src/common/shared/shared.c -Wl,--gc-sections -lm -o "$test_build/motion_test"
"$test_build/motion_test"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -Wall -fno-strict-aliasing -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/rate/prediction_test.c src/common/shared/shared.c -Wl,--gc-sections -lm -o "$test_build/prediction_test"
"$test_build/prediction_test"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DDEDICATED_ONLY -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/rate/dedicated_test.c -Wl,--gc-sections -lm -o "$test_build/dedicated_test"
"$test_build/dedicated_test"
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DDEDICATED_ONLY -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -Wall -fno-strict-aliasing -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/rate/transport_test.c src/server/sv_entities.c src/common/netchan.c \
    src/common/movemsg.c src/common/szone.c src/common/shared/shared.c \
    -Wl,--gc-sections -lm -o "$test_build/transport_test"
"$test_build/transport_test"
