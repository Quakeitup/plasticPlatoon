#!/usr/bin/env python3
"""Check the standalone optimization copy against the archived Playroom."""

from verify_playroom import verify


if __name__ == '__main__':
    verify('pp_playroom_opt', 'operation-playroom-opt.pk3', 'playroom_opt_dm.cfg')
