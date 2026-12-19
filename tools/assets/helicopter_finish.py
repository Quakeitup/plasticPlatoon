"""Pad printing and UV projection for the H-17 shared 256-pixel atlas."""
import io
import math

import numpy as np
from PIL import Image, ImageDraw

# Preserve the material slots in build_color_variants.material_mask. Gray
# mechanics, lenses, bore holes, signal paint and pale insignia stay fixed.
TAN = (196, 157, 102)
SAND = (218, 182, 129)
EDGE = (151, 106, 59)
SHADE = (105, 73, 43)
INK = (38, 38, 36)
RIM = (107, 114, 112)
CREAM = (248, 230, 189)
AMBER = (255, 190, 44)
RUBBER = (50, 55, 56)
GLASS = (29, 52, 67)
TILES = ('paint', 'door', 'blade', 'side', 'sleeve', 'star', 'intake', 'grille',
         'fin', 'hub', 'wing', 'port', 'lamp', 'gun', 'boom', 'screen')


def circle(d, x, y, r, color):
    d.ellipse((x-r, y-r, x+r, y+r), color)


def bolt(d, x, y):
    circle(d, x, y+1, 2, SAND)
    circle(d, x, y, 2, SHADE)
    circle(d, x, y, 1, EDGE)
    d.point((x, y-1), CREAM)


def number(d, x, y, size):
    for i, letter in enumerate(((5, 5, 7, 5, 5), (0, 0, 7, 0, 0),
                                (2, 6, 2, 2, 7), (7, 1, 2, 2, 2))):
        for j, row in enumerate(letter):
            for k in range(3):
                if row & (4 >> k):
                    a, b = x+(i*4+k)*size, y+j*size
                    d.rectangle((a, b, a+size-1, b+size-1), CREAM)


def star(d, x, y, r, color):
    pts = []
    for i in range(10):
        length = r if not i % 2 else r*.44
        pts.append((x+length*math.sin(i*math.pi/5), y-length*math.cos(i*math.pi/5)))
    d.polygon(pts, color)


def window(d, side):
    for y in range(64):
        d.line((0, y, 63, y), (25+y//4, 46+y//2, 58+y//2))
    d.polygon([(1, 44), (21, 36), (46, 39), (63, 32), (63, 63), (0, 63)], (20, 39, 48))
    d.polygon([(34, 5), (51, 5), (17, 38), (5, 40)], (71, 114, 133))
    d.line((38, 8, 11, 35), (125, 173, 183), 2)
    d.line((57, 11, 33, 35), (72, 105, 118), 3)
    d.rounded_rectangle((4, 4, 59, 59), 6, outline=(14, 26, 30), width=3)
    if side:
        d.line((25, 4, 20, 59), (12, 26, 33), 7)
        d.line((25, 4, 20, 59), (120, 135, 131), 3)
        d.line((5, 47, 59, 46), (18, 27, 26), 2)
    else:
        d.line((32, 3, 32, 60), (13, 28, 35), 7)
        d.line((4, 23, 59, 23), (18, 32, 36), 4)
        d.line((6, 22, 58, 22), (105, 133, 142), 1)


def tile(name):
    swatch = Image.new('RGB', (64, 64), TAN)
    d = ImageDraw.Draw(swatch)
    if name in ('screen', 'side'):
        window(d, name == 'side')
    elif name == 'paint':
        # Solid strips for thin edges, pillars, wheel-free landing gear and seals.
        for x, c in enumerate((TAN, SAND, EDGE, SHADE)):
            d.rectangle((16*x, 0, 16*x+15, 63), c)
    elif name == 'door':
        d.rounded_rectangle((5, 5, 58, 58), 7, SAND, SHADE, 2)
        d.rounded_rectangle((8, 8, 55, 54), 5, TAN, EDGE, 2)
        d.rectangle((16, 16, 47, 23), SHADE)
        d.line((20, 18, 43, 18), SAND, 2)
        for x in (12, 51):
            for y in (12, 49):
                bolt(d, x, y)
        for y in (32, 38, 44):
            d.line((20, y, 43, y), SHADE, 3)
            d.line((20, y+2, 43, y+2), SAND)
    elif name == 'blade':
        d.rectangle((0, 0, 63, 63), RUBBER)
        d.rectangle((0, 0, 14, 63), RIM)
        for x, w, c in ((12, 2, INK), (18, 2, RIM), (46, 2, CREAM), (51, 8, AMBER)):
            d.rectangle((x, 0, x+w-1, 63), c)
        d.line((0, 8, 62, 8), (171, 171, 148), 3)
        d.line((0, 56, 63, 56), INK, 4)
    elif name == 'sleeve':
        for x in (9, 47):
            d.rectangle((x, 0, x+7, 63), SHADE)
            d.rectangle((x+1, 0, x+5, 63), SAND)
            d.line((x+2, 0, x+2, 63), CREAM)
        for y in (9, 53):
            d.line((18, y, 45, y), EDGE, 2)
            for x in (21, 43):
                bolt(d, x, y)
        for x in (22, 31):
            d.polygon([(x, 20), (x+7, 20), (x+14, 31), (x+7, 42),
                       (x, 42), (x+7, 31)], CREAM)
    elif name == 'star':
        d.rounded_rectangle((4, 3, 59, 59), 6, fill=TAN, outline=EDGE, width=2)
        d.rectangle((5, 21, 58, 32), SHADE)
        d.rectangle((6, 24, 57, 29), CREAM)
        circle(d, 32, 26, 18, SAND)
        circle(d, 32, 26, 16, SHADE)
        star(d, 32, 27, 14, CREAM)
        for x in (10, 53):
            bolt(d, x, 10)
            bolt(d, x, 49)
        d.line((21, 52, 43, 52), SHADE, 2)
    elif name in ('intake', 'grille'):
        d.rounded_rectangle((4, 6, 59, 57), 6, fill=INK, outline=EDGE if name == 'intake' else RIM, width=3)
        for x in range(13, 56, 7):
            d.line((x-3, 47, x+2, 16), (84, 87, 82), 4)
            d.line((x-3, 47, x+2, 16), RIM)
        if name == 'intake':
            d.rectangle((7, 46, 56, 58), TAN)
            d.line((9, 46, 54, 46), SAND, 2)
            for x in (12, 51):
                bolt(d, x, 51)
        else:
            d.rectangle((0, 0, 63, 5), RUBBER)
            d.rectangle((0, 58, 63, 63), RUBBER)
    elif name == 'fin':
        d.rectangle((0, 0, 63, 12), SHADE)
        d.rectangle((0, 9, 63, 12), CREAM)
        d.line((12, 15, 12, 60), EDGE, 2)
        d.line((14, 15, 14, 60), SAND)
        d.polygon([(15, 17), (39, 17), (48, 38), (15, 38)], SHADE)
        star(d, 29, 28, 11, CREAM)
        d.line((17, 43, 49, 43), CREAM, 3)
        d.line((18, 48, 53, 48), SHADE, 2)
    elif name == 'hub':
        for r, c in [(28, SHADE), (24, SAND), (22, EDGE), (16, INK), (12, SAND), (9, TAN)]:
            circle(d, 32, 32, r, c)
        for i in range(8):
            a = i*math.pi/4
            bolt(d, round(32+20*math.cos(a)), round(32+20*math.sin(a)))
    elif name == 'wing':
        d.rectangle((6, 6, 57, 57), outline=EDGE, width=2)
        d.rectangle((10, 10, 53, 53), outline=SAND)
        d.rectangle((16, 7, 24, 56), CREAM)
        d.rectangle((27, 7, 31, 56), SHADE)
        for y in (14, 29, 44):
            bolt(d, 48, y)
    elif name == 'port':
        d.rectangle((0, 0, 63, 63), INK)
        for r, c in [(29, RIM), (25, (160, 152, 129)), (22, INK), (16, (12, 16, 17))]:
            circle(d, 32, 32, r, c)
        d.arc((11, 12, 53, 54), 20, 160, (77, 70, 57), 3)
    elif name == 'lamp':
        d.rectangle((0, 0, 63, 63), RUBBER)
        for r, c in [(29, INK), (25, RIM), (23, INK), (20, AMBER), (15, CREAM)]:
            circle(d, 32, 32, r, c)
        circle(d, 27, 26, 9, (255, 255, 225))
        for y in (26, 31, 36):
            d.line((17, y, 46, y), (240, 211, 135))
    elif name == 'gun':
        d.rectangle((0, 0, 63, 63), RUBBER)
        for x in (12, 41, 55):
            d.rectangle((x, 0, x+3, 63), INK)
            d.line((x+4, 0, x+4, 63), RIM, 2)
        for x in (21, 28, 35):
            d.line((x, 14, x, 49), (23, 27, 28), 3)
    elif name == 'boom':
        d.rectangle((0, 4, 63, 9), SAND)
        d.rectangle((0, 54, 63, 59), SHADE)
        d.rectangle((7, 0, 13, 63), SHADE)
        d.rectangle((9, 0, 11, 63), CREAM)
        d.rectangle((15, 0, 17, 63), CREAM)
        d.rectangle((15, 12, 48, 51), SHADE)
        number(d, 17, 17, 2)
        # Extend lettering vertically along the long, tapered boom.
        patch = swatch.crop((17, 17, 47, 27)).resize((30, 25), Image.Resampling.NEAREST)
        swatch.paste(patch, (17, 17))
        d.line((17, 46, 46, 46), SAND, 2)
    else:
        raise ValueError(name)
    pixels = np.asarray(swatch, dtype=float)
    fade = np.linspace(1.09, .84, 64)[:, None, None]
    pixels = np.where(np.min(pixels, axis=2, keepdims=True) >= 180, pixels, pixels * fade)
    return Image.fromarray(np.clip(pixels, 0, 255).astype('uint8'))


def texture_bytes():
    image = Image.new('RGB', (256, 256))
    for index, name in enumerate(TILES):
        image.paste(tile(name), (index%4*64, index//4*64))
    output = io.BytesIO()
    image.save(output, 'PNG', compress_level=9)
    return output.getvalue()


def project(name, points, tri, n):
    """Continuous projections across the canopy, angled armor and blade roots."""
    axis = int(np.argmax(abs(n)))
    x, y, z = tri.mean(axis=0)
    lo, extent = points.min(axis=0), np.ptp(points, axis=0)
    local = (tri-lo)/extent
    i, j = ((1, 2), (0, 2), (0, 1))[axis]
    u, v = local[:, i], 1-local[:, j]
    if axis == 1 and n[1] > 0:
        u = 1-u
    paint = 'base'
    if name == 'Keel':
        if n[0] > .99:
            paint = 'grille'
        elif abs(n[1]) > .84:
            # A separate door or service panel on each broad side facet.
            paint = 'star' if -24 < x < 1 else ('base' if 1 < x < 17 else 'door')
            u = (tri[:, 0]-tri[:, 0].min())/np.ptp(tri[:, 0])
            v = np.array([float(c < points[points[:, 0] == a, 2].mean()) for a, b, c in tri])
            if n[1] > 0:
                u = 1-u
        elif n[2] < -.3:
            paint = 'shade' if n[2] < -.87 else 'edge'
        else:
            paint = 'lit'
    elif name == 'Canopy':
        # Normalize each station to the height at its own sill and roof.
        # This keeps the painted gasket continuous as the hood narrows.
        ends = [points[points[:, 0] == a] for a in tri[:, 0]]
        low = np.array([p[:, 2].min() for p in ends])
        high = np.array([p[:, 2].max() for p in ends])
        if abs(n[1]) > .67:
            paint = 'side'
            u = local[:, 0]
            v = (high-tri[:, 2])/(high-low)
        elif n[2] > .25:
            paint = 'screen'
            u = .5 + .5*tri[:, 1]/[abs(p[:, 1]).max() for p in ends]
            v = local[:, 0]
        else:
            paint = 'shade'
    elif name.startswith('Engine'):
        if n[0] > .95:
            paint = 'grille'
        elif (abs(n[1]) > .86 or n[2] > .9) and -21 < x < 1:
            paint = 'intake'
            u = (tri[:, 0]+21)/22
            if abs(n[1]) > .86:
                v = np.array([float(c < points[points[:, 0] == a, 2].mean()) for a, b, c in tri])
        else:
            paint = 'lit' if n[2] > 0 else 'edge'
    elif name.startswith('Exhaust'):
        paint = 'port' if axis == 0 else 'gun'
    elif name in ('MainHub', 'TailHub'):
        paint = 'hub' if axis == (2 if name == 'MainHub' else 1) else 'edge'
    elif name.startswith(('Blade', 'Paddle')):
        if axis == (2 if name.startswith('Blade') else 1):
            paint = 'blade'
            # Use radial length for all four appearances of a striped tip.
            u, v = (local[:, i], local[:, j]) if extent[i] > extent[j] else (local[:, j], local[:, i])
            if abs(lo[extent.argmax()]) > extent.max():
                u = 1-u
        else:
            paint = 'rubber'
    elif name.startswith('Cannon'):
        paint = 'port' if n[0] > .99 else 'gun'
    elif name.startswith('Cradle'):
        paint = 'grille' if axis == 1 else 'edge'
    elif name.startswith('Pod'):
        paint = 'sleeve' if abs(n[0]) < .01 else ('rubber' if n[0] > .99 else 'edge')
        if paint == 'sleeve':
            u = local[:, 0]
            v = 1-local[:, 2]
    elif name.startswith('Tube'):
        paint = 'port' if n[0] > .99 else 'lit'
    elif name == 'Chin':
        paint = 'lamp' if n[0] > .99 else 'rubber'
    elif name == 'Rudder':
        paint = 'fin' if axis == 1 else 'edge'
        # Forward stripe and star lie within the sloping outline on both sides.
        u = local[:, 0]
    elif name == 'Boom':
        if abs(n[1]) > .9 and x > -68:
            paint = 'boom'
            # Keep the ID clear of both the stabilizer and the engine cowls.
            u = .15 + (tri[:, 0]+68)/33 * .85
            if n[1] > 0:
                u = 1-u
            v = np.array([.02 if c > points[points[:, 0] == a, 2].mean() else .98
                          for a, b, c in tri])
        elif n[2] < 0:
            paint = 'edge'
    elif name.startswith('Wing') or name == 'Tailplane':
        paint = 'wing' if axis == 2 else 'edge'
    elif name.startswith('Rail'):
        paint = 'rubber' if n[2] < -.7 else ('lit' if n[2] > .6 else 'edge')
    elif name in ('Mast', 'Axle'):
        paint = 'rubber' if z > 38 or name == 'Axle' else 'edge'
    elif name == 'Spine' or name.startswith(('Front', 'Rear')):
        paint = 'lit' if n[2] > 0 or name == 'Spine' else 'base'
    else:
        raise ValueError(name)

    # The four masked paint strips and dark blade edge never touch another
    # region at either the near scale or the first mip levels.
    strips = ('base', 'lit', 'edge', 'shade')
    if paint in strips:
        u = (strips.index(paint)*16+4+7*u+.5)/64
        v = (4.5+55*v)/64
        return paint, np.stack((u, v), axis=1)/4
    if paint == 'rubber':
        return paint, np.stack((150.5+13*u, 13.5+37*v), axis=1)/256
    index = TILES.index(paint)
    origin = np.array([index%4, index//4])*64 + 4.5
    return paint, (origin + np.stack((u, v), axis=1)*55)/256
