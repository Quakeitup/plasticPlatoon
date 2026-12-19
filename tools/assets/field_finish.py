"""Paint the field pickups at native texture resolution using simple pad prints."""
import io
import math

import numpy as np
from PIL import Image, ImageDraw

INK = (23, 33, 29)
GREEN = (65, 90, 46)
SAGE = (115, 135, 75)
STEEL = (133, 156, 148)
GOLD = (246, 167, 37)
CREAM = (243, 235, 190)
BLUE = (46, 137, 175)
ORANGE = (228, 97, 18)
COPPER = (164, 65, 21)
COLORS = dict(dark=INK, olive=GREEN, rim=SAGE, silver=STEEL, gold=GOLD, cream=CREAM,
              blue=BLUE, orange=ORANGE, copper=COPPER, red=(214, 47, 18))
RECT = dict(front=(0, 0, 160, 208), band=(160, 0, 96, 104), small=(160, 104, 96, 104))
RECT.update({name: (25*i, 208, 25, 48) for i, name in enumerate(COLORS)})
GLYPHS = {
    'M': (17, 27, 31, 21, 17, 17, 17), '8': (14, 17, 17, 14, 17, 17, 14),
    'L': (16, 16, 16, 16, 16, 16, 31), 'I': (31, 4, 4, 4, 4, 4, 31),
    'G': (15, 16, 16, 23, 17, 17, 15), 'H': (17, 17, 17, 31, 17, 17, 17),
    'T': (31, 4, 4, 4, 4, 4, 4), 'P': (30, 17, 17, 30, 16, 16, 16),
}


def stamp(d, text, x, y, w, h, color=CREAM):
    for i, letter in enumerate(text):
        for j, row in enumerate(GLYPHS[letter]):
            for k in range(5):
                if row & (16 >> k):
                    a, b = x + (i*6+k)*w, y + j*h
                    d.rectangle((a, b, a+w-1, b+h-1), color)


def screw(d, x, y, r=5):
    for offset, radius, value in ((2, r+1, SAGE), (0, r+1, INK), (-1, r-1, STEEL)):
        d.ellipse((x-radius, y-radius+offset, x+radius, y+radius+offset), value)
    d.line((x-2, y-2, x+2, y), INK, 2)


def bands(d, x, y, width, steps):
    for start, end, color in steps:
        d.rectangle((x, y+start, x+width-1, y+end), color)


def mortar(d):
    # Side and end projections share vertical bands even across UV seams.
    stripes = [(0, 18, STEEL), (9, 11, INK), (16, 19, INK), (20, 22, SAGE),
               (32, 35, CREAM), (39, 53, CREAM), (54, 55, INK),
               (107, 109, SAGE), (110, 114, INK), (115, 117, SAGE),
               (142, 207, INK), (145, 150, STEEL), (189, 191, STEEL)]
    bands(d, 0, 0, 160, stripes)
    stamp(d, 'M8', 47, 68, 6, 4)
    for x in (39, 116):
        d.rectangle((x, 70, x+3, 93), SAGE)
    bands(d, 160, 0, 96, [(0, 103, STEEL), (5, 10, CREAM), (15, 17, INK),
                          (75, 89, INK), (90, 93, CREAM), (94, 103, INK)])
    d.polygon([(168, 29), (181, 29), (242, 68), (229, 68)], (81, 105, 99))


def light(d):
    d.rounded_rectangle((12, 17, 141, 91), 7, SAGE, INK, 3)
    d.rounded_rectangle((17, 21, 136, 86), 5, (32, 52, 39))
    stamp(d, 'LIGHT', 19, 31, 4, 4)
    for x in (27, 56, 85, 114):
        d.rounded_rectangle((x, 66, x+11, 78), 6, INK, STEEL, 2)
    for x in (42, 70, 98):
        d.line((x, 97, x+3, 145, x+10, 195), SAGE, 15)
        d.line((x, 97, x+3, 145, x+10, 193), INK, 12)
        d.line((x+1, 99, x+4, 145, x+11, 192), GREEN, 8)
    bands(d, 160, 0, 96, [(0, 103, BLUE), (10, 15, CREAM), (84, 89, INK)])
    for x in (177, 193, 209):
        d.polygon([(x, 25), (x+9, 25), (x+17, 50), (x+9, 75),
                   (x, 75), (x+8, 50)], CREAM)
    d.rectangle((160, 104, 255, 207), GOLD)
    for x, c in ((170, INK), (174, CREAM), (211, COPPER), (214, CREAM)):
        d.line((x, 104, x, 207), c, 3)


def power(d):
    d.rounded_rectangle((20, 12, 139, 190), 10, INK, SAGE, 3)
    d.rounded_rectangle((28, 23, 131, 149), 8, (44, 60, 49), (9, 17, 14), 5)
    d.polygon([(79, 34), (110, 34), (85, 76), (111, 76), (57, 140),
               (71, 93), (49, 93)], GOLD)
    d.polygon([(79, 34), (107, 34), (65, 77)], CREAM)
    for x in (37, 61, 85, 109):
        d.rectangle((x, 160, x+14, 174), (172, 232, 67))
    for x in (34, 125):
        for y in (24, 181):
            screw(d, x, y)
    d.rectangle((160, 0, 255, 103), GOLD)
    for y in range(15, 91, 16):
        d.rectangle((168, y, 247, y+7), COPPER)
        d.line((168, y+7, 247, y+7), CREAM, 2)
    d.rectangle((160, 104, 255, 207), INK)
    for x in (186, 230):
        d.ellipse((x-19, 130, x+19, 181), GREEN, STEEL, 2)


def mines(d):
    for r, color in [(77, INK), (72, SAGE), (69, GREEN), (58, INK), (54, SAGE), (47, INK)]:
        d.ellipse((80-r, 104-1.3*r, 80+r, 104+1.3*r), color)
    for i in range(8):
        a = i*math.pi/4
        d.polygon([(80+r*math.cos(a+t), 104+1.3*r*math.sin(a+t))
                   for r,t in [(48,0), (66,-.2), (66,.2)]], GOLD)
        screw(d, 80+61*math.cos(a+.393), 104+79*math.sin(a+.393), 4)
    bands(d, 160, 0, 96, [(0, 103, INK), (9, 15, SAGE), (18, 79, GOLD), (83, 89, SAGE)])
    for x in range(143, 249, 30):
        d.polygon([(max(x,160), 18), (max(x+12,160), 18), (min(x+29,255), 79),
                   (min(x+17,255), 79)], INK)
    for r,c in [(50, INK), (43, STEEL), (38, INK), (31, (205, 54, 11)), (24, GOLD), (17, (255, 213, 81))]:
        d.ellipse((208-r, 156-r, 208+r, 156+r), c)
    d.ellipse((196, 140, 203, 152), CREAM)


def sprues(d):
    d.rectangle((0, 0, 159, 207), ORANGE)
    d.rounded_rectangle((7, 8, 152, 199), 26, outline=(255, 183, 54), width=4)
    d.rounded_rectangle((13, 16, 146, 191), 21, outline=COPPER, width=3)
    for x,y in ((26, 34), (134, 34), (26, 174), (134, 174)):
        d.ellipse((x-6, y-8, x+6, y+8), GOLD, COPPER, 2)
    d.rectangle((160, 0, 255, 103), GOLD)
    d.rounded_rectangle((172, 16, 244, 87), 10, COPPER)
    # A painted bevel lets the loose, frequently dropped hub keep its
    # single 64-triangle ring at all distances.
    for radius, color in [(61, COPPER), (58, CREAM), (54, GOLD), (40, ORANGE), (37, COPPER)]:
        d.polygon([(80+radius*math.cos(a),104+1.3*radius*math.sin(a))
                   for a in [(i+.5)*math.pi/4 for i in range(8)]], color)
    stamp(d, 'PP', 181, 28, 5, 7, CREAM)
    d.rectangle((160, 104, 255, 207), GOLD)
    d.rounded_rectangle((166, 110, 249, 201), 18, outline=ORANGE, width=5)
    d.rounded_rectangle((170, 116, 245, 196), 15, outline=(255, 219, 98), width=3)


def texture(kind):
    image = Image.new('RGB', (256, 256), GREEN)
    d = ImageDraw.Draw(image)
    dict(mortar=mortar, flight=mortar, mines=mines, power=power,
         pack=sprues, sprue=sprues, light=light)[kind](d)
    for name, color in COLORS.items():
        x, y, w, h = RECT[name]
        d.rectangle((x, y, x+w-1, y+h-1), color)
    pixels = np.array(image, dtype=float)
    for x, y, w, h in RECT.values():
        pixels[y:y+h, x:x+w] *= np.linspace(1.14, .82, h)[:, None, None]
    data = io.BytesIO()
    Image.fromarray(np.clip(pixels, 0, 255).astype('uint8')).save(data, 'PNG', compress_level=9)
    return data.getvalue()


def surface(name, points, tri, n):
    axis = int(np.argmax(abs(n)))
    z = tri[:, 2].mean()
    if name == 'bomb':
        tile = 'front' if abs(n[2]) < .99 else ('silver' if z > 0 else 'dark')
        axis = 1 if abs(n[1]) > 1e-4 else 0
    elif name.startswith('fin_'):
        tile = 'band' if axis != 2 else 'dark'
    elif name in ('case', 'cell'):
        tile = 'front' if abs(n[1]) > .99 else ('rim' if axis == 2 else 'olive')
    elif name in ('left', 'right', 'tape'):
        tile = 'band' if axis != 2 else 'dark'
    elif name == 'cartridge':
        tile = 'small' if axis != 0 else 'copper'
    elif name in ('upper', 'lower'):
        level = z - points[:, 2].min()
        if n[2] > .99:
            tile = 'front'
        elif abs(n[2]) < .01:
            tile = 'band'
        else:
            tile = 'dark' if level < 1 else ('rim' if level > 5.8 else 'olive')
    elif name == 'sensor':
        tile = 'small' if n[2] > .5 else 'dark'
    elif name in ('loose', 'hub', 'frame'):
        tile = 'front' if axis == 1 else ('orange' if axis == 2 else 'copper')
    elif name == 'wrench':
        tile = 'small' if axis == 1 else 'orange'
    elif name == 'tab':
        tile = 'band' if axis == 1 else 'orange'
    else:
        tile = {'positive': 'gold', 'negative': 'silver', 'cap': 'dark', 'bumper': 'dark',
                'shoe': 'dark', 'lip_a': 'dark', 'lip_b': 'dark', 'runner': 'orange',
                'gate_a': 'orange', 'gate_b': 'orange'}[name]
        if name == 'cap' and n[2] > .99:
            tile = 'small'
    u, v = ((1, 2), (0, 2), (0, 1))[axis]
    low, span = points.min(0), np.ptp(points, axis=0)
    # The hazard stripe spans each side panel and the concentric detector
    # graphic uses the small upper face's projected footprint.
    if name in ('upper', 'lower') and tile == 'band':
        low[u], span[u] = tri[:, u].min(), np.ptp(tri[:, u])
        low[v], span[v] = tri[:, v].min(), np.ptp(tri[:, v])
    if name in ('upper', 'lower') and tile == 'front':
        low[:2] += (span[:2]-14)/2
        span[:2] = 14
    st = (tri[:, [u, v]] - low[[u, v]]) / span[[u, v]]
    if (axis == 0 and n[0] < 0) or (axis == 1 and n[1] > 0):
        st[:, 0] = 1 - st[:, 0]
    if name == 'bomb' and axis == 0:
        # Keep the side panel clear between the two opposed M8 stamps.
        st[:, 0] *= .18
    st[:, 1] = 1 - st[:, 1]
    x, y, w, h = RECT[tile]
    return tile, (np.clip(st, 0, 1) * [w-9, h-9] + [x+4.5, y+4.5]) / 256
