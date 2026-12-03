#!/bin/sh
set -eu

game_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec "$game_dir/play-portable.sh" +set vid_fullscreen 2 +set r_mode -2 "$@"
