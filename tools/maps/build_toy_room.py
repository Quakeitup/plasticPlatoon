#!/usr/bin/env python3
"""Compile the edited Toy Room MAP and package it for the portable game."""

from build_bathroom import build_arena
from build_endline import BASE
from playroom_sounds import FILES as PLAYROOM_SOUNDS
from toy_room_crossing import BELL
from verify_sandkeep import BSP


if __name__ == '__main__':
    # Keep both archived levels playable without recompiling either BSP.
    archives = ('maps/pp_toy_room.bsp', 'maps/pp_playroom_backup.bsp')
    materials = {info[-2].split(b'\0')[0].decode('ascii')
                 for path in archives for info in BSP(BASE / path).texinfo}
    build_arena('toy_room', 'pp_window_yard*.png', __doc__, map_id='pp_playroom',
                rad_subdiv=128, extra_textures=materials,
                large_bounds=False, rad_maxlight=192, rad_min=0.0002,
                extra_files=(*archives, 'sound/' + BELL, *PLAYROOM_SOUNDS))
