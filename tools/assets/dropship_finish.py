"""T-07 pad printing, trim, glass and UV placement on a single 256 px skin."""
import io
import math

import numpy as np
from PIL import Image, ImageDraw

OLIVE = (109, 142, 68)
EDGE = (160, 182, 96)
SHADE = (61, 86, 45)
GREEN = (83, 112, 54)
INK = (255, 246, 196)
AMBER = (255, 194, 54)
STEEL = (95, 108, 100)
RUBBER = (47, 54, 52)
BLACK = (26, 34, 31)
GLINT = (132, 192, 195)
REGIONS = {
    'cargo': (0, 0, 128, 64), 'windshield': (128, 0, 256, 64),
    'glass': (0, 64, 96, 128), 'hatch': (96, 64, 160, 128),
    'engine': (160, 64, 256, 128), 'boom': (0, 128, 128, 176),
    'shroud': (128, 128, 192, 192), 'jet': (192, 128, 256, 192),
    'blade': (0, 176, 128, 194), 'step': (0, 194, 128, 216),
    'brow': (0, 216, 128, 240),
    'lamp': (128, 192, 192, 256), 'hub': (192, 192, 256, 256),
    'plastic': (0, 240, 24, 256), 'edge': (24, 240, 48, 256),
    'green': (48, 240, 72, 256), 'dark': (72, 240, 96, 256),
    'metal': (96, 240, 112, 256), 'black': (112, 240, 128, 256),
}


def star(d, x, y, radius, color=INK):
    pts = []
    for i in range(10):
        r = radius if i % 2 == 0 else radius*.45
        pts.append((x+r*math.sin(i*math.pi/5), y-r*math.cos(i*math.pi/5)))
    d.polygon(pts, color)


def disc(d, x, y, r, color):
    d.ellipse((x-r, y-r, x+r, y+r), color)


def bolt(d, x, y):
    disc(d, x, y+1, 2, EDGE)
    disc(d, x, y, 2, SHADE)
    d.line((x-1, y-1, x+1, y-1), OLIVE)


def window(d, left, top, right, bottom):
    d.rounded_rectangle((left, top, right, bottom), 6, BLACK)
    l, t, r, b = left+3, top+3, right-3, bottom-3
    w, h = r-l, b-t
    d.rounded_rectangle((l, t, r, b), 4, (32, 59, 70))
    d.polygon([(l+1, t+1), (r-2, t+1), (r-2, t+h*.6), (l+1, t+h*.41)], (59, 103, 117))
    d.polygon([(l+w*.43, t+1), (l+w*.72, t+1), (l+w*.28, b-2), (l+2, b-2)], (81, 135, 145))
    d.line((l+w*.46, t+2, l+4, b-2), GLINT, 2)
    d.line((l+2, t+1, r-2, t+1), (147, 182, 164), 2)
    d.polygon([(l+1, b-h*.2), (l+w*.3, b-h*.29), (r-1, b-h*.16), (r-1, b-1), (l+1, b-1)], (24, 46, 58))


def paint(name, w, h):
    colors = dict(plastic=OLIVE, edge=EDGE, green=GREEN, dark=SHADE, metal=RUBBER, black=BLACK,
                  jet=RUBBER, blade=RUBBER, lamp=BLACK, shroud=OLIVE, hub=GREEN, step=GREEN)
    image = Image.new('RGB', (w, h), colors.get(name, OLIVE))
    d = ImageDraw.Draw(image)
    if name == 'cargo':
        d.rounded_rectangle((4, 3, 123, 60), 7, SHADE)
        d.rounded_rectangle((7, 5, 120, 57), 6, EDGE)
        d.rounded_rectangle((9, 7, 118, 54), 5, GREEN)
        d.rectangle((10, 36, 117, 40), INK)
        for x in (14, 82):
            window(d, x, 10, x+31, 30)
            d.rounded_rectangle((x+3, 44, x+28, 50), 2, SHADE)
            d.line((x+6, 46, x+23, 46), EDGE, 2)
        disc(d, 64, 31, 22, GREEN)
        disc(d, 64, 31, 20, INK)
        disc(d, 64, 31, 18, SHADE)
        star(d, 64, 31, 16)
        for x in (9, 118):
            for y in (10, 51):
                bolt(d, x, y)
    elif name == 'windshield':
        window(d, 3, 4, 61, 59)
        window(d, 66, 4, 124, 59)
        d.line((63, 4, 63, 59), EDGE, 2)
        for x in (8, 71):
            d.line((x+3, 56, x+36, 36), BLACK, 3)
            d.line((x+2, 54, x+32, 36), STEEL)
    elif name == 'glass':
        window(d, 2, 3, 92, 60)
        d.line((49, 4, 39, 59), BLACK, 9)
        d.line((49, 3, 39, 60), GREEN, 5)
        d.line((48, 3, 38, 60), EDGE, 2)
    elif name == 'hatch':
        d.rounded_rectangle((4, 4, 59, 59), 5, GREEN, SHADE, 2)
        d.line((7, 49, 56, 49), AMBER, 4)
        d.line((8, 53, 55, 53), SHADE, 2)
        for y in (12, 20, 28, 36):
            d.line((17, y, 46, y), BLACK, 4)
            d.line((17, y+3, 46, y+3), EDGE, 2)
        for x in (10, 53):
            for y in (10, 42):
                bolt(d, x, y)
    elif name == 'engine':
        d.rounded_rectangle((5, 4, 90, 59), 6, SHADE, EDGE, 2)
        d.rounded_rectangle((11, 10, 84, 53), 5, BLACK)
        for x in range(20, 84, 9):
            d.line((x-5, 46, x, 16), STEEL, 5)
            d.line((x-6, 46, x-1, 16), (146, 153, 121), 2)
        for x in (8, 87):
            bolt(d, x, 32)
    elif name == 'boom':
        d.rectangle((0, 6, 127, 41), GREEN)
        d.rectangle((0, 20, 127, 27), INK)
        for x in (11, 106):
            d.rectangle((x-4, 0, x+15, 47), SHADE)
            d.line((x, 0, x, 47), AMBER, 5)
            d.line((x+8, 0, x+8, 47), INK, 4)
        d.rectangle((39, 4, 88, 44), GREEN)
        d.rounded_rectangle((45, 7, 60, 40), 5, INK)
        d.rounded_rectangle((50, 13, 55, 34), 2, GREEN)
        d.polygon([(65, 7), (83, 7), (83, 14), (72, 40),
                   (66, 40), (77, 13), (65, 13)], INK)
    elif name == 'shroud':
        for r, c in [(27, SHADE), (25, INK), (22, EDGE), (21, AMBER), (18, BLACK)]:
            disc(d, 32, 32, r, c)
        for i in range(8):
            a = i*math.pi/4
            bolt(d, round(32+27*math.cos(a)), round(32+27*math.sin(a)))
        # The fan maps into the unused center of the open shroud.
        disc(d, 32, 32, 15, AMBER)
        disc(d, 32, 32, 11, STEEL)
        disc(d, 32, 32, 5, BLACK)
        disc(d, 32, 32, 3, INK)
    elif name == 'jet':
        for r, c in [(29, GREEN), (26, STEEL), (23, BLACK)]:
            disc(d, 32, 32, r, c)
        for i in range(10):
            a = i*math.pi/5
            d.line((32+6*math.cos(a), 32+6*math.sin(a), 32+20*math.cos(a+.38), 32+20*math.sin(a+.38)), STEEL, 4)
        disc(d, 32, 32, 8, BLACK)
        disc(d, 32, 32, 5, EDGE)
    elif name == 'step':
        d.rectangle((4, 2, 123, 19), SHADE)
        d.rectangle((6, 4, 121, 17), BLACK)
        d.line((10, 4, 116, 4), STEEL, 2)
        for x in range(16, 118, 9):
            d.line((x-5, 15, x, 7), STEEL, 4)
    elif name == 'brow':
        d.rectangle((0, 0, 127, 23), GREEN)
        d.line((30, 17, 98, 17), EDGE, 2)
        d.rounded_rectangle((24, 6, 103, 16), 4, SHADE)
        d.line((37, 9, 91, 9), INK, 3)
        for x in (19, 108):
            d.rounded_rectangle((x-10, 6, x+10, 16), 3, BLACK)
            d.rounded_rectangle((x-7, 8, x+7, 14), 2, AMBER)
            d.line((x-6, 9, x+6, 9), INK, 2)
    elif name == 'blade':
        for x, width, c in ((0, 17, STEEL), (18, 3, BLACK), (95, 5, INK), (106, 17, AMBER)):
            d.rectangle((x, 0, x+width, 17), c)
        d.line((17, 4, 94, 4), (160, 171, 165), 2)
        d.line((13, 13, 106, 13), BLACK, 2)
    elif name == 'lamp':
        for r, c in [(30, STEEL), (25, BLACK), (22, AMBER), (18, INK)]:
            disc(d, 32, 32, r, c)
        disc(d, 27, 27, 10, (255, 255, 242))
    elif name == 'hub':
        for r, c in [(29, BLACK), (25, EDGE), (23, GREEN), (20, SHADE), (16, OLIVE)]:
            disc(d, 32, 32, r, c)
        star(d, 32, 32, 15)
    rgb = np.asarray(image, dtype=float)
    if name in ('plastic', 'green', 'dark', 'edge', 'metal', 'black'):
        return image
    shade = np.linspace(1.1, .84, h)[:, None, None]
    return Image.fromarray(np.minimum(255, np.where((rgb == INK).all(axis=2, keepdims=True),
                                                  rgb, rgb*shade)).astype('uint8'))


def texture_bytes():
    atlas = Image.new('RGB', (256, 256), OLIVE)
    for name, (x, y, X, Y) in REGIONS.items():
        atlas.paste(paint(name, X-x, Y-y), (x, y))
    data = io.BytesIO()
    atlas.save(data, 'PNG', compress_level=9)
    return data.getvalue()


def project(name, points, tri, n):
    """Keep the door, window reflections and tip bands continuous across facets."""
    axis = int(np.argmax(abs(n)))
    x, y, z = tri.mean(axis=0)
    lo, extent = points.min(axis=0), np.ptp(points, axis=0)
    local = (tri-lo)/extent
    i, j = ((1, 2), (0, 2), (0, 1))[axis]
    u, v = local[:, i], 1-local[:, j]
    if axis == 1 and n[1] > 0:
        u = 1-u
    paint = 'plastic'

    if name == 'transport_fuselage':
        if abs(n[0]) > .999:
            paint = 'brow' if n[0] > 0 else 'dark'
            if paint == 'brow':
                u = .5+tri[:, 1]/28
                v = (60-tri[:, 2])/8
        elif n[2] < -.35:
            paint = 'dark' if n[2] < -.85 else 'green'
        elif -31 < x < 16 and abs(n[1]) > .9:
            paint = 'cargo'
            u = (tri[:, 0]+31)/47
            v = (71.3-tri[:, 2])/(71.3-49.7)
        elif x < -31 and abs(n[1]) > .6:
            paint = 'hatch'
            u = (tri[:, 0]+51)/20
            v = np.where(tri[:, 0] == -51, (67-tri[:, 2])/8, (71.3-tri[:, 2])/21.6)
        elif 16 < x < 53:
            rings = [points[points[:, 0] == px] for px in tri[:, 0]]
            high = np.array([r[:, 2].max() for r in rings])
            sill = np.array([np.unique(r[:, 2])[2] for r in rings])
            if np.all(tri[:, 2] == high):
                if x > 34:
                    paint = 'windshield'
                    u = np.array([.5+.5*p[1]/r[r[:, 2] == z0, 1].max() for p, r, z0 in zip(tri, rings, high)])
                    v = (tri[:, 0]-34)/19
                else:
                    paint = 'edge'
            elif np.all(tri[:, 2] >= sill):
                paint = 'glass'
                u = (tri[:, 0]-16)/37
                v = (high-tri[:, 2])/(high-sill)
            else:
                paint = 'green'
        elif 53 < x < 65 and n[2] > .8:
            paint = 'step'
            u = .5+.5*tri[:, 1]/20
            v = (tri[:, 0]-53)/12
        elif -31 < x < 16 and n[2] > .95:
            paint = 'hub'
            u, v = (tri[:, 0]+31)/47, .5-tri[:, 1]/44
        elif n[2] > .35:
            paint = 'edge'
        else:
            paint = 'plastic'
    elif name.startswith('engine_'):
        if abs(n[0]) > .999:
            paint = 'jet'
            half = np.abs(points[points[:, 0] == tri[0, 0], 1])
            vert = points[points[:, 0] == tri[0, 0], 2]
            u = (abs(tri[:, 1])-half.min())/np.ptp(half)
            v = (vert.max()-tri[:, 2])/np.ptp(vert)
        elif -36 < x < -5 and (abs(n[1]) > .85 or n[2] > .95):
            paint = 'engine'
            u = (tri[:, 0]+36)/31
            if abs(n[1]) > .85:
                v = np.where(tri[:, 2] > 78, 0., 1.)
        else:
            paint = 'edge' if n[2] > .3 else 'green'
    elif name == 'mast_socket':
        paint = 'metal'
    elif name == 'nose_searchlight':
        paint = 'lamp' if n[0] > .99 else 'metal'
    elif name == 'rising_tail_boom':
        if abs(n[1]) > .9 and x > -89:
            paint = 'boom'
            u = (tri[:, 0]+89)/46
            if n[1] > 0:
                u = 1-u
            v = np.array([float(c < points[points[:, 0] == a, 2].mean()) for a, b, c in tri])
        else:
            paint = 'edge' if n[2] > .25 else 'green'
    elif name == 'vertical_tail_fin':
        if abs(n[1]) > .95:
            paint = 'shroud'
            u = .5+(tri[:, 0]+103)/27
            v = .5-(tri[:, 2]-81.6)/28
        else:
            paint = 'dark'
    elif name == 'tail_fan':
        if axis == 1:
            paint = 'shroud'
            u = .5+(tri[:, 0]+103)/27
            v = .5-(tri[:, 2]-81.6)/27
        else:
            paint = 'metal'
    elif name == 'horizontal_tailplane':
        paint = 'green' if n[2] < .4 else 'edge'
    elif name.startswith('stub_wing_'):
        paint = 'step' if n[2] > .99 else 'metal'
    elif name.startswith('wing_pod_'):
        if n[2] > .95:
            paint = 'step'
        elif n[0] > .99:
            paint = 'lamp'
            u = .5+(abs(tri[:, 1])-37.2)/6.8
            v = (50.3-tri[:, 2])/4
        elif abs(n[1]) > .99:
            paint = 'blade'
            u = (tri[:, 0]+21)/34
            v = (51-tri[:, 2])/3.3
        else:
            paint = 'edge' if n[2] > -.1 else 'dark'
    elif name.startswith('skid_rail_'):
        paint = 'metal' if n[2] < -.5 else ('edge' if n[2] > .5 else 'green')
    elif name.startswith('skid_support_'):
        paint = 'edge' if n[2] > .3 else 'green'
    elif name.startswith('rotor_blade_'):
        if axis == 2:
            paint = 'blade'
            u = local[:, extent.argmax()]
            if abs(lo[extent.argmax()]) > extent.max():
                u = 1-u
            v = local[:, 1-extent.argmax()]
        else:
            paint = 'metal'
    elif name == 'rotor_hub':
        paint = 'hub' if n[2] > .95 else ('edge' if n[2] > 0 else 'green')
        if paint == 'hub':
            u = .5+(tri[:, 0])/8.
            v = .5-(tri[:, 1]-.25)/9.
    else:
        raise ValueError(name)
    x0, y0, x1, y1 = REGIONS[paint]
    coords = np.stack((u, v), axis=1)
    if coords.min() < -.001 or coords.max() > 1.001:
        raise ValueError((name, paint, tri, n, coords))
    return paint, (np.array([x0, y0])+3.5+coords*[x1-x0-7, y1-y0-7])/256
