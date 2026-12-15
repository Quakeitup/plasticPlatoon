"""Animated deathmatch props, packed by build_loadout.py. GPL-2.0-or-later."""
import math

import numpy as np
from PIL import ImageDraw

from ammo_geometry import atlas_uvs, turned
from build_m16 import encode_md2
from build_proximity_mine import image_bytes, model_bytes, skin
from m16_geometry import Mesh


def animated(poses, texture):
    first = poses[0]
    assert all(p['faces'] == first['faces'] and p['materials'] == first['materials'] for p in poses)
    return encode_md2([p['vertices'] for p in poses], [p['normals'] for p in poses],
                      first['faces'], atlas_uvs(first), [texture],
                      [f'pose{i:02}' for i in range(len(poses))])[0]


def rope():
    """Three wound strands. CL_AddRope chooses a length in whole game units."""
    m = Mesh()
    for strand, shade in enumerate(('plastic', 'brass', 'edge')):
        rings = []
        for step in range(25):
            phase = math.tau * (step / 6 + strand / 3)
            y, z = .40 * math.cos(phase), .40 * math.sin(phase)
            rings.append([(step * 2, y + .42 * math.cos(a * math.tau / 5),
                           z + .42 * math.sin(a * math.tau / 5)) for a in range(5)])
        m.loft('strand', rings, shade)
    mesh = m.finish('rope')
    poses = []
    for length in range(1, 49):
        vertices = np.array(mesh['vertices'])
        vertices[:, 0] *= length / 48
        poses.append(dict(mesh, vertices=vertices))
    return animated(poses, 'models/objects/grapple/hemp.png')


HOOK_COLORS = {'plastic': (119, 119, 51), 'edge': (161, 157, 72),
               'band': (255, 172, 34), 'dark': (68, 65, 30)}


def hook():
    """Three swept claws and a rope eye, with the crown at the +X endpoint."""
    m = Mesh()
    m.limb('stem', (-12, 0, 0), (-1, 0, 0), 1.25, 1.65, 'plastic', 8)
    m.limb('collar', (-12, 0, 0), (-10.5, 0, 0), 1.8, 1.8, 'edge', 8)
    eye = []
    for i in range(13):
        a = math.tau * i / 12
        eye.append([(-14 + (2.2 + .8 * math.cos(t)) * math.cos(a), .8 * math.sin(t),
                     (2.2 + .8 * math.cos(t)) * math.sin(a)) for t in np.arange(6) * math.tau / 6])
    m.loft('eye', eye, 'plastic')
    for i in range(3):
        a = math.tau * i / 3
        radial = np.array([0, math.cos(a), math.sin(a)])
        side = np.array([0, -math.sin(a), math.cos(a)])
        rings = []
        for x, r, angle, width in [(-1.65, 0, 0, 1.6), (-1.65, 4, 0, 1.48),
                                   (-2.5, 6.2, .8, 1.4), (-4.5, 7, 1.57, 1.4),
                                   (-6, 6.65, 2, 1.35), (-8.6, 5.1, 2.35, .32)]:
            center = np.array([x, 0, 0]) + r * radial
            axis = np.array([math.cos(angle), 0, 0]) + math.sin(angle) * radial
            rings.append([center + width * (math.cos(t) * axis + math.sin(t) * side)
                          for t in np.arange(6) * math.tau / 6])
        m.loft('claw', rings[:4], 'plastic')
        m.loft('tip', rings[3:], 'band')
    return m.finish('hook')


def firecracker(frame):
    m = Mesh()
    turned(m, 'paper roll', [(0, 3.9), (.5, 4.2), (1.2, 4.2), (1.6, 4.15),
           (2.1, 4.15), (3, 4.15), (15, 4.15), (15.9, 4.15), (16.4, 4.15),
           (17, 4.2), (17.6, 4.2), (18, 3.8)], 16, 'edge',
           ['dark', 'plastic', 'edge', 'dark', 'band', 'plastic',
            'band', 'dark', 'edge', 'plastic', 'dark'])
    # Four repeats keep the star visible from all sides.
    for i in range(16):
        # Use only 40 of the label's 240 texels so the vertical and
        # horizontal pixel densities match when selecting mip levels.
        u = ((i + 2) % 4) / 24
        a = (5 * 16 + i) * 2
        m.materials[a:a+2] = ['label'] * 2
        m.uvs[a:a+2] = [[(u, 1), (u + 1/24, 1), (u + 1/24, 0)],
                        [(u, 1), (u + 1/24, 0), (u, 0)]]
    turned(m, 'paper collar', [(17.8, 1.65), (18.5, 1.25)], 10, 'dark')
    # The tip follows the same quadratic arc as the client light.
    t = 1 - .9 * frame / 13
    rings = []
    for i in range(5):
        s = i * t / 4
        x, y, z = 3.6 * s * s, 4.8 * s * s, 18 + 11 * s - 3 * s * s
        angle = math.atan2(12 * s, 11 - 6 * s)
        normal = np.array([.6 * math.cos(angle), .8 * math.cos(angle), -math.sin(angle)])
        side = np.array([-.8, .6, 0])
        rings.append([(x, y, z) + .56 * (math.cos(a) * normal + math.sin(a) * side)
                      for a in np.arange(6) * math.tau / 6])
    m.loft('cord', rings, 'dark')
    turned(m, 'ember', [(z - .85, .6), (z, 1.12), (z + .82, .55)], 8,
           'brass', ['band', 'brass'], center=(x, y))
    for i in range(5):
        a = math.tau * i / 5
        r = 1.7 + .55 * ((frame + 2 * i) % 4)
        tip = (x + r * math.cos(a), y + r * math.sin(a), z + .5 + i % 3)
        m.limb('spark', (x, y, z), tip, .29, .16, 'brass' if i % 2 else 'band', 4)
    return m.finish('firecracker')


def props():
    cord = skin({'plastic': (110, 73, 36), 'brass': (63, 39, 18), 'edge': (148, 109, 60)})
    paper = skin({'plastic': (148, 19, 12), 'edge': (160, 120, 82), 'dark': (59, 39, 26),
                  'band': (231, 126, 19), 'brass': (255, 249, 158)})
    d = ImageDraw.Draw(paper)
    for x in range(256):
        value = round(112 + 30 * math.cos((x - 128) * .023) + (x * 13 % 7))
        d.line((x, 68, x, 144), (value, 24, 22))
    # One panel wraps 6.5 game units horizontally and 12 vertically.
    for y in (79, 81, 131, 133):
        d.line((0, y, 255, y), '#eca747')
    for r, ink in ((17, '#fac26d'), (15, '#691a12'), (13, '#13232b')):
        d.ellipse((28-r, 106-r, 28+r, 106+r), ink)
    d.polygon([(28 + r * math.sin(a * math.pi / 5), 106 - r * math.cos(a * math.pi / 5))
               for a, r in enumerate([12, 5] * 5)], '#ffdd90')
    folder = 'models/objects/firecracker'
    return {
        f'{folder}/tris.md2': animated([firecracker(i) for i in range(14)], f'{folder}/skin.png'),
        f'{folder}/skin.png': image_bytes(paper, 'PNG'),
        'models/objects/grapple/hook.md2': model_bytes(hook(), ['models/objects/grapple/hook.png']),
        'models/objects/grapple/hook.png': image_bytes(skin(HOOK_COLORS), 'PNG'),
        'models/objects/grapple/rope.md2': rope(),
        'models/objects/grapple/hemp.png': image_bytes(cord, 'PNG'),
    }
