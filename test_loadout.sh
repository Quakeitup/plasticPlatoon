#!/bin/sh
# Local Tile Tide playtest. Keep the test binds and match settings out of config.cfg.
set -eu
cd "$(dirname "$0")"
if [ ! -f release/baseq2/plastic-platoon.pk3 ] || [ ! -f release/baseq2/operation-tile-tide.pk3 ]; then
    make -s -j4 QUIET=1 all
else
    make -s -j4 QUIET=1 client game ref_gl3
fi

# Portable mode reads the release assets and settings but writes next to this copy.
release=$PWD/release
runtime=$(mktemp -d "$PWD/build/loadout.XXXXXX")
trap 'rm -rf "$runtime"' EXIT
mkdir "$runtime/baseq2"
cp "$release/quake2" "$runtime/"
ln -s "$release"/ref_*.so "$runtime/"
cd "$runtime"
cat >baseq2/loadout_test.cfg <<'EOF'
set deathmatch 1
set coop 0
set singleplayer 0
set spectator 0
set sv_team_deathmatch 0
set maxclients 9
set bot_fill 0
set bot_max 8
set dmflags 528
set fraglimit 0
set timelimit 0
set sv_test_loadout 1
bind q ultimate
bind F1 "cmd testult 1"
bind F2 "cmd testult 2"
bind F3 "cmd testult 3"
bind F4 "cmd testult 4"
bind F5 "cmd testult 5"
bind F6 "cmd testult 6"
bind F7 "cmd testult 7"
bind F8 "cmd testult 8"
bind F9 "cmd testult 9"
bind F10 "cmd testult 10"
bind F11 "cmd testult"
map pp_tile_tide 8
EOF
./quake2 -portable -datadir "$release" +set ip 127.0.0.1 +set public 0 "$@" +exec loadout_test.cfg
