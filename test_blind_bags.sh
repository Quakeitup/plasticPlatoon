#!/bin/sh
set -eu
cd "$(dirname "$0")"
make -s -j4 QUIET=1 all
exec python3 tools/blind_bags/trial.py "$@"
