#!/usr/bin/env python3
"""Compile the optimized Pine Loop Playroom and install its separate map pack."""

from build_bathroom import build_arena
from toy_room_crossing import BELL


if __name__ == '__main__':
    build_arena('playroom_opt', 'pp_window_yard*.png', __doc__, rad_subdiv=128,
                extra_files=('sound/' + BELL,))
