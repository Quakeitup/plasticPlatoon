"""Pad prints and UVs for the H-17 cabin. All graphics use the 256 px game atlas."""
import math
import numpy as np
from PIL import Image, ImageDraw

INK = '#0e1919'
SEAL = '#202c29'
FIELD = '#51733e'
SAGE = '#698348'
CHALK = '#fff3c7'
STEEL = '#65776b'
MINT = '#79ffd5'
RED = '#ff482d'
GOLD = '#ffc444'
COLORS = {
    'field': FIELD, 'sage': SAGE, 'rim': '#394d2a', 'black': INK,
    'seal': SEAL, 'slate': '#3c5246', 'metal': STEEL, 'chrome': '#81907c',
    'gold': GOLD, 'red': RED, 'jade': MINT, 'rust': '#9d4517',
}
# Origin, dimensions including the gutter.
RECT = {
    'Speed': (0, 0, 96, 96), 'Climb': (96, 0, 96, 96),
    'Mast': (192, 0, 32, 232), 'sealStrip': (224, 0, 32, 232),
    'Console': (0, 96, 84, 104), 'Plate': (84, 96, 108, 40),
    'Door': (84, 136, 108, 64), 'beam': (0, 200, 128, 32),
    'grip': (128, 200, 64, 32),
    **{key: (21*i, 232, 21, 24) for i, key in enumerate(COLORS)},
}
GLYPHS = {
    'H': (17, 17, 17, 31, 17, 17, 17), '-': (0, 0, 0, 14, 0, 0, 0),
    '1': (4, 12, 4, 4, 4, 4, 14), '7': (31, 1, 2, 4, 8, 8, 8),
    'S': (15, 16, 16, 14, 1, 1, 30), 'P': (30, 17, 17, 30, 16, 16, 16),
    'D': (30, 17, 17, 17, 17, 17, 30), 'V': (17, 17, 17, 17, 17, 10, 4),
    '/': (1, 1, 2, 4, 8, 16, 16),
}


def stamp(d, text, x, y, w, h, ink):
    for i, letter in enumerate(text):
        for j, row in enumerate(GLYPHS[letter]):
            for k in range(5):
                if row & (16 >> k):
                    a, b = x+(6*i+k)*w, y+j*h
                    d.rectangle((a, b, a+w-1, b+h-1), ink)


def star(d, x, y, rx, ry, ink):
    d.polygon([(x+r*rx*math.sin(i*math.pi/5), y-r*ry*math.cos(i*math.pi/5))
               for i, r in enumerate((1, .44)*5)], ink)


def bolt(d, x, y, radius=4):
    for dy, r, ink in ((1, radius, SAGE), (0, radius, INK), (-1, radius-1, STEEL)):
        d.ellipse((x-r, y+dy-r, x+r, y+dy+r), ink)
    d.line((x-1, y-2, x+1, y), SEAL, 1)


def dial(d, speed):
    def polar(deg, r):
        a = math.radians(deg)
        return round(47.5 + r*math.sin(a)), round(47.5 - r*math.cos(a))

    for r, ink in ((48, INK), (42, STEEL), (40, '#112124')):
        d.ellipse((48-r, 48-r, 47+r, 47+r), ink)
    d.arc((10, 10, 85, 85), -210 if speed else -80, 30 if speed else 80, '#527770', 2)
    if speed:
        d.arc((9, 9, 86, 86), -3, 30, RED, 6)
        d.arc((9, 9, 86, 86), -210, -33, MINT, 3)
    else:
        d.pieslice((11, 11, 84, 84), -80, 0, '#245852')
        d.pieslice((11, 11, 84, 84), 0, 80, '#763e24')
        d.arc((9, 9, 86, 86), -80, -3, MINT, 3)
        d.arc((9, 9, 86, 86), 3, 80, GOLD, 3)
        d.line((51, 47, 87, 47), CHALK, 3)
    ticks = range(-120, 121, 10) if speed else range(10, 171, 10)
    for angle in ticks:
        major = angle % 30 == 0 if speed else angle % 40 == 10
        d.line((polar(angle, 35), polar(angle, 24 if major else 30)), CHALK,
               3 if major else 1)
    if speed:
        stamp(d, 'SPD', 39, 60, 1, 1, CHALK)
        for x in (39, 48):
            d.line((x, 70, x+5, 74, x, 78), MINT, 3)
    else:
        stamp(d, 'V/S', 18, 44, 1, 1, CHALK)
        d.line((23, 35, 30, 28, 37, 35), MINT, 4)
        d.line((23, 58, 30, 65, 37, 58), GOLD, 4)


def mast(d):
    d.rectangle((0, 0, 31, 231), FIELD)
    for x, color in ((4, SAGE), (6, '#345029'), (25, '#345029'), (27, SAGE)):
        d.line((x, 0, x, 231), color)
    for y in (26, 166):
        d.rounded_rectangle((7, y, 24, y+43), 6, '#395529', SAGE)
        for sy in (y+9, y+33):
            bolt(d, 15, sy, 5)
    for y in (13, 212):
        d.rectangle((0, y, 31, y+10), SEAL)
        d.rectangle((0, y+2, 31, y+6), GOLD)
    d.rounded_rectangle((7, 90, 24, 144), 5, '#486635')
    star(d, 16, 117, 12, 9, '#3c522e')
    star(d, 16, 115, 11, 8, CHALK)


def seal_strip(d):
    d.rectangle((0, 0, 31, 231), SEAL)
    for x in (5, 11, 20, 26):
        d.line((x, 0, x, 231), '#35463c', 2)
    for y in (12, 211):
        d.rectangle((0, y, 31, y+8), '#41503c')


def console(d):
    d.rectangle((0, 0, 83, 103), '#30433a')
    d.rounded_rectangle((4, 5, 79, 98), 7, outline='#748674', width=2)
    d.ellipse((9, 0, 74, 66), INK, STEEL, 2)
    for x in (11, 72):
        for y in (15, 57):
            bolt(d, x, y)
    d.rounded_rectangle((11, 65, 72, 86), 4, INK, '#637060', 2)
    for x in (20, 38, 56):
        d.line((x, 68, x+7, 68), CHALK)
    d.rectangle((10, 89, 73, 96), INK)
    for x in range(11, 68, 10):
        d.line((x, 95, x+5, 90), GOLD, 4)


def plate(d):
    d.rectangle((0, 0, 107, 39), FIELD)
    d.rounded_rectangle((4, 4, 103, 35), 6, SEAL, SAGE, 2)
    star(d, 26, 23, 11, 10, GOLD)
    stamp(d, 'H-17', 41, 16, 2, 2, CHALK)
    for x in (10, 97):
        bolt(d, x, 20, 3)


def door(d):
    d.rectangle((0, 0, 107, 63), '#405b32')
    d.rounded_rectangle((5, 5, 102, 58), 7, '#374b34', SAGE, 2)
    d.rounded_rectangle((14, 12, 93, 50), 6, SEAL, INK, 2)
    for y in range(16, 46, 6):
        d.rectangle((20, y, 87, y+3), '#4a604a')
        d.line((20, y, 87, y), '#748873')
    for x in (10, 97):
        for y in (10, 53):
            bolt(d, x, y, 3)


def beam(d):
    d.rectangle((0, 0, 127, 31), FIELD)
    d.rectangle((0, 16, 127, 28), '#3c552d')
    d.line((0, 6, 127, 6), SAGE, 2)
    d.line((0, 25, 127, 25), INK, 3)
    for x in (12, 33, 63, 94, 115):
        bolt(d, x, 15, 4)


def atlas():
    image = Image.new('RGB', (256, 256), FIELD)
    paintings = {'Mast': mast, 'sealStrip': seal_strip, 'Console': console, 'Plate': plate,
                 'Door': door, 'beam': beam}
    for name, (x, y, w, h) in RECT.items():
        tile = Image.new('RGB', (w, h), COLORS.get(name, INK))
        d = ImageDraw.Draw(tile)
        if name in ('Speed', 'Climb'):
            dial(d, name == 'Speed')
        elif name in paintings:
            paintings[name](d)
        elif name == 'grip':
            for row in (6, 13, 20):
                d.rectangle((0, row, w, row+4), '#2b3b30')
                d.line((0, row, w, row), '#485447')
        else:
            for j in range(h):
                value = .81 + .24 * math.sin((j+1)*math.pi/h) + .1 * (1-j/h)
                d.line((0, j, w, j), tuple(min(255, round(c*value)) for c in tile.getpixel((0, j))))
        image.paste(tile, (x, y))
    return image.point(lambda c: round(c*.77))


def region(part, tri, normal):
    n = normal
    if part in ('Speed', 'Climb'):
        radius = np.linalg.norm(tri[:, 1:]-[13 if part == 'Speed' else -13, -12.5], axis=1)
        if n[0] < -.99:
            return part if radius.max() < 3.39 else 'chrome'
        if radius.max() < 3.5:
            return 'black'
        return 'metal' if radius.max() <= 4.19 else 'seal'
    if part.startswith('Mast'):
        return 'Mast' if n[0] < -.9 else ('sage' if n[0] < -.5 else 'rim')
    if part.startswith('Seal'):
        return 'sealStrip'
    if part.startswith('Console'):
        return 'Console' if n[0] < -.99 else 'seal'
    if part == 'Plate':
        return 'Plate' if n[0] < -.99 else 'sage'
    if part == 'Brow' or part.startswith(('Sill', 'Rail')):
        return 'beam' if abs(n[2]) > .7 else 'field'
    if part == 'Rear' or part.startswith(('Door', 'Stand')):
        return 'Door' if abs(n[1]) > .9 or part == 'Rear' else 'slate'
    if part.startswith('Hood'):
        return 'sage' if n[0] < -.99 else ('rim' if n[2] > 0 else 'black')
    if part.startswith('Switch'):
        color = {'1': 'gold', '2': 'jade', '3': 'red'}[part[6]]
        return color if n[0] < -.95 else 'black'
    if part.startswith(('Chin', 'Rib', 'Pod')):
        return 'field' if n[0] < -.7 or n[2] > .5 else 'rim'
    if part.startswith('Lever'):
        return 'metal'
    if part.startswith('Button') or part == 'Hand':
        return 'red'
    if part.startswith(('Grip', 'Boot')):
        return 'grip'
    if part == 'Hub':
        return 'gold' if n[0] < -.9 else 'rust'
    if part.startswith(('Foot', 'Bench')):
        return 'seal'
    if part in ('Overhead', 'Roof'):
        return 'slate'
    raise ValueError(part)


def uv(part, vertices, tri, n):
    tile = region(part, tri, n)
    axis = np.argmax(abs(n))
    u, v = ((1, 2), (0, 2), (0, 1))[axis]
    if tile == 'beam' and part == 'Brow':
        u, v = 1, 0
    low, span = vertices.min(axis=0), np.ptp(vertices, axis=0)
    if tile in ('Speed', 'Climb'):
        # Match the engine's pivots. Both instruments face the seat at -X.
        low[1:] = [13 if tile == 'Speed' else -13, -12.5] - np.array([3.32, 3.32])
        span[1:] = 6.64
    st = (tri[:, [u, v]] - low[[u, v]]) / span[[u, v]]
    if tile == 'Mast':
        # Follow the sloped pillar center line from its foot to the roof.
        f = st[:, 1]
        center = (18.85-3.18*f) * (1 if part.endswith('L') else -1)
        st[:, 0] = .5+(tri[:, 1]-center)/(2*(1.02-.19*f))
    if axis == 0 or (axis == 1 and n[1] > 0):
        st[:, 0] = 1-st[:, 0]
    st[:, 1] = 1-st[:, 1]
    x, y, w, h = RECT[tile]
    return tile, (np.clip(st, 0, 1)*[w-7, h-7]+[x+3.5, y+3.5])/256
