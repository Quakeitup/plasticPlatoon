#!/usr/bin/env python3
"""Compile the edited Toy Room MAP and package it for the portable game."""

from build_bathroom import build_arena


if __name__ == '__main__':
    build_arena('toy_room', 'pp_window_yard*.png', __doc__)
