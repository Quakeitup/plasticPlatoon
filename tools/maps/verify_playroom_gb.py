#!/usr/bin/env python3
"""Check the standalone GameBird copy against the archived Playroom."""

from verify_playroom import verify


if __name__ == '__main__':
    verify('pp_playroom_gb', 'operation-playroom-gb.pk3', 'playroom_gb_dm.cfg', occluders=64)
