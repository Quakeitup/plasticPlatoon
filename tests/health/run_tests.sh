#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
    -O2 -g -UNDEBUG -ffunction-sections -fdata-sections ${TEST_CFLAGS:-} \
    tests/health/health_test.c src/game/g_utils.c src/game/player/deathmatch.c src/game/player/quartermaster.c src/game/player/campaign.c src/game/player/coop_rescue.c \
    src/common/shared/shared.c src/common/pp_rules.c src/common/pp_json.c -Wl,--gc-sections -lm -o "$test_build/health_test"
"$test_build/health_test"
