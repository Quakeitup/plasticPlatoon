"""H-07 pad prints, deck plates and rubber details on one 256 px toy tank skin."""

import io
import math

import numpy as np
from PIL import Image, ImageDraw

TAN = (196, 157, 102)
LIGHT = (218, 182, 129)
EDGE = (151, 106, 59)
SHADE = (112, 78, 46)
HIGHLIGHT = (234, 198, 139)
INK = (38, 38, 36)
DARK = (51, 48, 42)
TRACK = (77, 69, 57)
LINK = (114, 100, 80)
IVORY = (248, 230, 189)
OIL = (26, 27, 26)

# Preserve the vehicle pigment tile mask (tracks, metal, lenses and lamps).
REGION = {
    'glacis': (0, 0, 128, 64), 'belt': (128, 0, 64, 64), 'lens': (192, 0, 64, 32),
    'brake': (192, 32, 64, 32), 'star': (0, 64, 128, 40), 'slope': (0, 104, 128, 24),
    'grille': (128, 64, 64, 64), 'shoe': (192, 64, 64, 64),
    'hub': (0, 128, 64, 64), 'hatch': (64, 128, 64, 64), 'plate': (128, 128, 64, 36),
    'tube': (128, 164, 64, 28), 'bore': (192, 128, 64, 16), 'viewport': (192, 144, 64, 24),
    'stripes': (192, 168, 64, 24), 'lamp': (0, 192, 64, 64),
    'tread': (64, 192, 32, 32), 'rubber': (96, 192, 32, 32), 'iron': (64, 224, 32, 32),
    'black': (96, 224, 32, 32), 'roof': (128, 192, 64, 48),
    'sand': (128, 240, 16, 16), 'cream': (144, 240, 16, 16),
    'edge': (160, 240, 16, 16), 'shadow': (176, 240, 16, 16), 'exhaust': (192, 192, 64, 64),
}


def tile(name, w, h):
    paint = {'tread': TRACK, 'rubber': DARK, 'iron': LINK, 'black': OIL,
             'sand': TAN, 'cream': LIGHT, 'edge': EDGE, 'shadow': SHADE,
             'brake': DARK, 'bore': (17, 19, 18), 'belt': TRACK, 'shoe': TRACK,
             'hub': DARK, 'lamp': TRACK, 'plate': LIGHT, 'lens': INK, 'exhaust': DARK,
             'grille': EDGE, 'slope': EDGE}
    image = Image.new('RGB', (w, h), paint.get(name, TAN))
    d = ImageDraw.Draw(image)

    def bolt(x, y, r=2):
        d.ellipse((x-r, y-r, x+r, y+r), SHADE)
        d.ellipse((x-r+1, y-r, x+r-1, y+r-2), HIGHLIGHT)

    def disk(x, y, r, color):
        d.ellipse((x-r, y-r, x+r, y+r), color)

    def star(x, y, r, color):
        d.polygon([(round(x+f*r*math.sin(i*math.pi/5)), round(y-f*r*math.cos(i*math.pi/5)))
                   for i in range(10) for f in [.43 if i%2 else 1]], color)

    if name == 'glacis':
        d.polygon([(0, 4), (25, 4), (47, 56), (89, 56), (107, 0), (127, 0), (127, 64), (0, 64)], EDGE)
        d.polygon([(30, 2), (43, 2), (63, 56), (50, 56)], LIGHT)
        for x in (20, 90):
            d.rounded_rectangle((x, 11, x+17, 44), 3, SHADE)
            d.rectangle((x+2, 13, x+15, 41), TAN)
            for y in range(18, 39, 5):
                d.line((x+4, y, x+13, y), INK, 2)
            bolt(x+8, 52)
        d.line((3, 59, 124, 59), SHADE, 3)
        disk(64, 31, 23, SHADE)
        disk(64, 30, 22, IVORY)
        disk(64, 30, 19, EDGE)
        star(64, 30, 19, IVORY)
    elif name == 'star':
        d.rectangle((0, 2, 127, 36), EDGE)
        d.polygon([(4, 4), (86, 4), (74, 33), (4, 33)], SHADE)
        d.line((3, 4, 124, 4), LIGHT, 2)
        d.line((3, 34, 124, 34), SHADE, 2)
        star(28, 19, 15, IVORY)
        glyphs = {'H': (17,17,17,31,17,17,17), '0': (14,17,17,17,17,17,14),
                  '7': (31,1,2,4,4,8,8)}
        for i, letter in enumerate('H07'):
            for j, bits in enumerate(glyphs[letter]):
                for k in range(5):
                    if bits & (16 >> k):
                        x, y = 48+i*12+k*2, 11+j*2
                        d.rectangle((x, y, x+1, y+1), IVORY)
        for x in (87, 99):
            d.polygon([(x+9, 7), (x+15, 7), (x+6, 31), (x, 31)], HIGHLIGHT)
        for x in (9, 118):
            bolt(x, 10)
            bolt(x, 28)
    elif name == 'plate':
        d.rounded_rectangle((5, 4, 58, 31), 4, TAN, EDGE, 2)
        d.line((9, 6, 54, 6), HIGHLIGHT, 2)
        for x in (12, 51):
            bolt(x, 11, 3)
        d.rectangle((22, 6, 41, 14), SHADE)
        d.rectangle((24, 6, 39, 12), EDGE)
        d.line((24, 6, 39, 6), LIGHT)
        d.line((12, 26, 51, 26), EDGE, 2)
    elif name == 'slope':
        for x in (3, 43, 83):
            d.rounded_rectangle((x+1, 3, x+40, 20), 3, TAN, SHADE, 2)
            d.line((x+5, 5, x+36, 5), HIGHLIGHT, 2)
            for bx in (x+6, x+35):
                bolt(bx, 14)
            d.rectangle((x+15, 3, x+26, 7), SHADE)
            d.line((x+15, 5, x+26, 5), EDGE, 2)
            d.line((x+13, 15, x+28, 15), EDGE, 2)
    elif name == 'roof':
        d.rounded_rectangle((5, 4, 58, 43), 10, outline=EDGE, width=2)
        d.line((8, 29, 28, 29), EDGE, 2)
        d.rounded_rectangle((11, 31, 27, 41), 2, EDGE)
        for x in range(14, 27, 3):
            d.line((x, 33, x, 39), SHADE, 2)
        d.polygon([(36, 0), (43, 0), (55, 43), (49, 43)], LIGHT)
        d.polygon([(43, 0), (45, 0), (57, 43), (55, 43)], HIGHLIGHT)
        disk(45, 17, 11, SHADE)
        disk(45, 17, 10, EDGE)
        star(45, 17, 9, IVORY)
        for x in (9, 54):
            for y in (9, 38):
                bolt(x, y, 2)
    elif name == 'tube':
        for x, width, color in [(6, 5, EDGE), (13, 2, LIGHT), (37, 9, IVORY),
                                (48, 4, IVORY), (55, 4, SHADE)]:
            d.rectangle((x, 0, x+width, h), color)
    elif name == 'viewport':
        d.rectangle((0, 0, 63, 23), DARK)
        for x in (8, 34):
            d.rounded_rectangle((x, 5, x+21, 18), 2, INK, LINK, 1)
            d.rectangle((x+2, 8, x+19, 14), (55, 88, 91))
            d.polygon([(x+2, 8), (x+13, 8), (x+4, 14), (x+2, 14)], (120, 171, 172))
            d.line((x+3, 8, x+18, 8), (179, 211, 198), 1)
    elif name == 'stripes':
        d.rectangle((0, 0, 63, 23), TRACK)
        for x in range(0, 57, 14):
            d.polygon([(x+9, 3), (min(x+16,63), 3), (x+7, 20), (x, 20)], IVORY)
    elif name == 'lens':
        d.rectangle((5, 5, 58, 26), LINK)
        d.rectangle((7, 7, 56, 24), OIL)
        d.rectangle((10, 10, 53, 21), (45, 89, 94))
        d.polygon([(10, 10), (39, 10), (12, 21), (10, 21)], (99, 170, 174))
        d.line((11, 11, 50, 11), (194, 225, 210), 2)
        d.polygon([(44, 11), (49, 11), (38, 21), (33, 21)], (120, 193, 183))
    elif name == 'brake':
        for x in (9, 25, 41):
            d.polygon([(x+5, 5), (x+15, 5), (x+10, 26), (x, 26)], LINK)
            d.polygon([(x+5, 6), (x+14, 6), (x+9, 24), (x, 24)], (10, 13, 14))
    elif name == 'lamp':
        for r, c in [(27, INK), (24, LINK), (21, OIL), (19, (243, 198, 98)), (15, IVORY)]:
            disk(32, 32, r, c)
        d.arc((20, 19, 45, 44), 203, 319, 'white', 5)
        for x in (10, 54):
            for y in (10, 54):
                bolt(x, y)
    elif name == 'belt':
        d.rounded_rectangle((3, 4, 60, 59), 9, DARK, LINK, 2)
        for x in range(7, 60, 5):
            for y in (8, 54):
                d.line((x, y-3, x, y+3), INK, 1)
                d.line((x+1, y-1, x+1, y+1), LINK, 2)
    elif name == 'shoe':
        for y in range(6, 60, 14):
            d.rectangle((3, y, 60, y+9), INK)
            d.polygon([(4, y), (20, y), (32, y+3), (45, y), (59, y), (59, y+5),
                       (46, y+5), (32, y+8), (20, y+5), (4, y+5)], LINK)
            d.line((5, y, 21, y), (169, 147, 115))
    elif name == 'hub':
        for r, c in [(27, TRACK), (24, OIL), (22, LIGHT), (20, TAN), (17, EDGE), (14, SHADE)]:
            disk(32, 32, r, c)
        for i in range(8):
            a = i*math.pi/4
            x, y = round(32 + 14*math.cos(a)), round(32 + 14*math.sin(a))
            disk(x, y+1, 3, LIGHT)
            disk(x, y, 3, INK)
        disk(32, 32, 9, TAN)
        disk(32, 32, 6, SHADE)
        bolt(32, 32, 5)
    elif name == 'hatch':
        for r, c in [(28, EDGE), (26, HIGHLIGHT), (24, SHADE), (21, TAN)]:
            disk(32, 32, r, c)
        for i in range(8):
            a = i*math.pi/4
            bolt(round(32+17*math.cos(a)), round(32+17*math.sin(a)))
        d.rectangle((16, 27, 48, 37), EDGE)
    elif name in ('grille', 'exhaust'):
        if name == 'exhaust':
            d.rectangle((6, 5, 57, 16), INK)
            for x in (10, 26, 42):
                d.rectangle((x, 7, x+11, 13), (217, 63, 30))
                d.line((x+1, 8, x+10, 8), (254, 186, 114))
        y0 = 20 if name == 'exhaust' else 7
        d.rounded_rectangle((6, y0, 57, 57), 4, INK, TRACK, 2)
        for y in range(y0+4, 54, 7):
            d.rectangle((10, y, 53, y+2), LINK)
            d.line((10, y, 53, y), TAN)
    rgb = np.array(image, dtype=float)
    rgb *= np.linspace(1.08, .86, h)[:, None, None]
    return Image.fromarray(np.clip(np.rint(rgb), 0, 255).astype('uint8'))


def texture():
    image = Image.new('RGB', (256,256))
    for key, (x, y, w, h) in REGION.items():
        image.paste(tile(key, w, h), (x, y))
    out = io.BytesIO()
    image.save(out, 'PNG', compress_level=9)
    return out.getvalue()


def surface(name, points, tri, n):
    """Project each plate in local axes so both side stencils read upright."""
    nx, ny, nz = n
    x, y, z = tri.mean(0)
    axis = int(np.argmax(np.abs(n)))
    key = 'sand'
    local = False
    bounds = None
    if name == 'tub':
        if nx > .45 and 10.4 < z < 19.25 and abs(ny) < .01:
            key, axis, bounds = 'viewport', 0, (-19.4, 19.4, 10.4, 19.25)
        elif nx > .9 and -4 < z < 4:
            key, local = 'slope', True
        elif nx > .25 and 4 < z < 10.4 and abs(ny) < .1:
            key, axis, bounds = 'glacis', 0, (-25, 25, 4, 10.4)
        elif z < 4:
            key = 'shadow'
        elif abs(ny) > .6:
            key = 'edge'
    elif name.startswith('belt'):
        key = 'belt' if axis == 1 else 'shoe'
        if axis != 1:
            if abs(nx) > .1:
                # The molded grooves run across each track, also on the ramps.
                axis = 0
            local = True
    elif name.startswith('shoe'):
        key = 'iron' if abs(nx) > .7 else 'tread'
    elif name.startswith(('drive', 'wheel')):
        key = 'hub' if axis == 1 else 'rubber'
    elif name.startswith('hub'):
        key = 'cream' if axis == 1 else 'edge'
    elif name.startswith('plate'):
        key = 'plate' if axis == 1 else ('cream' if nz > .8 else 'edge')
    elif name.startswith('lamp'):
        key = 'lamp' if nx > .999 else ('edge' if nz < .5 else 'cream')
    elif name.startswith('duct'):
        key = 'grille' if nz > .99 else 'edge'
    elif name.startswith('tow'):
        key = 'iron' if nx > .99 else 'tread'
    elif name.startswith('muffler'):
        key = 'exhaust' if nx < -.999 else 'iron'
        local = True
    elif name.startswith('skirt'):
        if nz > .99:
            key, local = 'slope', True
        elif abs(nx) > .51 and nz > .7:
            key, axis, local = 'stripes', 2, True
        else:
            key = 'edge' if abs(nz) < .8 else 'sand'
    elif name in ('race', 'bearing'):
        key = 'tread' if name == 'bearing' or nz > .2 else 'edge'
    elif name == 'casting':
        if nz > .99:
            key, bounds = 'roof', (-21, 19, -18, 18)
        elif abs(ny) > .95:
            key, bounds = 'star', (-21, 17, 5.6, 16.4)
        elif z < 5.6:
            key = 'edge'
        elif 16.4 < z < 19.2:
            key = 'cream'
    elif name == 'barrel':
        # The last ring turns back into the barrel to form the recessed bore.
        if abs(x-72) < .001:
            key = 'bore'
        elif x > 71 and ny*y+nz*(z-8) < -.01:
            key = 'black'
        elif 67.34 < x < 78.38:
            key = 'brake' if abs(ny) > .99 else 'tread'
            local = True
        elif x > 65:
            key = 'iron' if nx < .99 else 'edge'
        elif x > 49.23:
            key, axis, bounds = 'tube', 1, (49.23, 64.8, 4.5, 11.5)
        elif x < 38.55:
            key = 'rubber'
        elif x < 40.57:
            key = 'edge'
        else:
            key = 'cream'
    elif name == 'coax':
        key = 'black' if nx > .9 else ('iron' if x > 46 else 'rubber')
    elif name in ('optic', 'visor'):
        key = 'lens' if nx > .99 else 'edge'
        local = True
    elif name == 'cupola':
        key = 'hatch' if nz > .99 else ('cream' if nz > .1 else 'edge')
    elif name == 'bustle':
        key = 'plate' if nx < -.99 else 'edge'
        local = True
    elif name in ('mantlet', 'coaxMount', 'handle'):
        key = 'edge' if nz < .5 else 'cream'
    else:
        raise ValueError('Unknown tank part ' + name)

    u, v = ((1, 2), (0, 2), (0, 1))[axis]
    if bounds is None:
        domain = tri if local else points
        limits = domain[:, [u, v]]
        low, span = limits.min(0), np.ptp(limits, 0)
    else:
        left, right, bottom, top = bounds
        low, span = (left, bottom), (right-left, top-bottom)
    st = np.clip((tri[:, [u, v]] - low) / span, 0, 1)
    if (axis == 0 and nx < 0) or (axis == 1 and ny > 0 and name != 'barrel'):
        st[:, 0] = 1-st[:, 0]
    st[:, 1] = 1-st[:, 1]
    ox, oy, w, h = REGION[key]
    return (st * [w-7, h-7] + [ox+3.5, oy+3.5]) / 256
