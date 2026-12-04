#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
test_build=$(mktemp -d)
trap 'rm -rf "$test_build"' EXIT HUP INT TERM
build_test()
{
    ${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -DYQ2ARCH='"test"' -DYQ2OSTYPE='"test"' \
        ${CFLAGS:--O2} -fno-strict-aliasing -UNDEBUG -ffunction-sections -fdata-sections \
        $(sdl2-config --cflags) "$@" src/common/shared/shared.c -Wl,--gc-sections -lm
}
build_test tests/renderers/model_occluder_test.c src/client/refresh/files/surf.c \
    -o "$test_build/occluder-test"
"$test_build/occluder-test"
build_test tests/renderers/model_occluder_loader_test.c src/client/refresh/files/models.c \
    -o "$test_build/loader-test"
"$test_build/loader-test"
