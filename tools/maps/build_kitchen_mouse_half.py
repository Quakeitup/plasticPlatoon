#!/usr/bin/env python3
"""Compile the Kitchen experiment with half-size mouse holes and package it for the portable game."""

from build_bathroom import build_arena


if __name__ == '__main__':
    # Skip negligible light transfers between the many small kitchen props.
    build_arena('kitchen_mouse_half', 'pp_window_yard*.png', __doc__, include_dm_config=False,
                rad_subdiv=160, rad_min=0.0005)
