#!/usr/bin/env python3
"""Build the GameBird Playroom test map without changing the official map pack."""

from build_bathroom import build_arena
from playroom_sounds import FILES as PLAYROOM_SOUNDS
from toy_room_crossing import BELL


if __name__ == '__main__':
    build_arena('playroom_gb', 'pp_window_yard*.png', __doc__, rad_subdiv=128,
                extra_files=('sound/' + BELL, *PLAYROOM_SOUNDS))
