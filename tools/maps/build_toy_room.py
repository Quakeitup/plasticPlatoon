#!/usr/bin/env python3
"""Compile the edited Toy Room MAP and package it for the portable game."""

from build_bathroom import build_arena
from build_endline import BASE
from toy_room_crossing import BELL
from verify_sandkeep import BSP


if __name__ == '__main__':
    # Keep the original BSP playable by name without rebuilding the archived map.
    classic = 'maps/pp_toy_room.bsp'
    materials = {info[-2].split(b'\0')[0].decode('ascii')
                 for info in BSP(BASE / classic).texinfo}
    build_arena('toy_room', 'pp_window_yard*.png', __doc__, map_id='pp_playroom',
                rad_subdiv=128, extra_textures=materials, extra_files=(classic, 'sound/' + BELL))
