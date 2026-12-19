"""Pad print and project the two Sandkeep boss skins on a shared 256 px layout."""
import io
import math

import numpy as np
from PIL import Image, ImageDraw

# Slots 2, 3, 7, 11, 12, 13, 15 are exempt from enemy pigment overrides.
TILES = ('paint', 'jaw', 'blade', 'glass',
         'crest', 'boom', 'intake', 'turbine',
         'fin', 'panel', 'rank', 'barrel',
         'sensor', 'mechanism', 'wing', 'windscreen')
RED = (197, 43, 31)
LIT = (234, 67, 44)
RIM = (254, 110, 73)
EDGE = (118, 29, 21)
SHADE = (83, 23, 15)
IRON = (53, 57, 65)
SLATE = (102, 106, 112)
INK = (19, 22, 28)
DEEP = (8, 11, 17)
CREAM = (255, 231, 178)
GOLD = (255, 172, 51)


def disc(d, x, y, radius, color):
    d.ellipse((x-radius, y-radius, x+radius, y+radius), fill=color)


def bolts(d, xs, ys):
    for x in xs:
        for y in ys:
            disc(d, x, y+1, 2, RIM)
            disc(d, x, y, 2, SHADE)
            disc(d, x, y, 1, SLATE)
            d.point((x, y-1), CREAM)


def skull(d, x, y, scale, aspect=1):
    # Wide brow, pointed sockets and three distinct teeth, even on the fin.
    def shape(color, points):
        d.polygon([(round(x+a*scale*aspect), round(y+b*scale)) for a,b in points], color)
    shape(CREAM, [(-12,-4), (-10,-10), (-6,-13), (6,-13), (10,-10), (12,-4),
                  (11,5), (7,7), (6,12), (-6,12), (-7,7), (-11,5)])
    for s in (-1, 1):
        shape(INK, [(s*10,-5), (s*2,-1), (s*3,3), (s*8,3), (s*10,0)])
        shape(INK, [(s*3,13), (s,13), (s*2,7)])
    shape(INK, [(0,2), (2,6), (-2,6)])


def glass(d, side):
    for y in range(64):
        d.line((0, y, 63, y), (17+y//3, 36+y//2, 52+y//2))
    d.polygon([(0,43),(27,35),(42,38),(63,33),(63,63),(0,63)], (12, 25, 35))
    d.polygon([(19,3),(46,3),(18,35),(0,37)], (60, 105, 127))
    d.line((29,4,6,31), (138, 193, 203), 3)
    d.line((53,8,34,29), (74, 117, 134), 4)
    d.rounded_rectangle((4,4,59,59), 5, outline=DEEP, width=3)
    if side:
        d.line((24,0,20,63), INK, 7)
        d.line((24,0,20,63), SLATE, 3)
        d.line((5,44,59,50), INK, 2)
    else:
        d.line((32,3,32,61), DEEP, 6)
        d.line((1,20,63,20), INK, 4)
        d.line((1,18,63,18), SLATE, 1)


def surface(tile):
    swatch = Image.new('RGB', (64,64), RED)
    d = ImageDraw.Draw(swatch)
    if tile == 'paint':
        for i, color in enumerate((RED, LIT, EDGE, SHADE)):
            d.rectangle((i*16,0,i*16+15,63), color)
    elif tile == 'jaw':
        # The short lower nose facet narrows towards the lights. Four bold
        # teeth keep the shark mouth legible under the engine's mip filters.
        d.polygon([(0,5),(34,15),(63,10),(63,60),(25,53)], EDGE)
        d.polygon([(1,10),(29,19),(63,12),(63,56),(27,48)], INK)
        for x, top in [(7,14), (20,18), (33,18), (46,15)]:
            d.polygon([(x,top),(x+12,top+1),(x+9,top+21)], CREAM)
        for x in (22,35,48):
            d.polygon([(x,48),(x+11,50),(x+5,37)], CREAM)
    elif tile == 'blade':
        d.rectangle((0,0,63,63), IRON)
        d.rectangle((0,0,13,63), SLATE)
        for x,w,color in [(12,3,INK),(16,2,SLATE),(43,2,CREAM),(48,7,RED),(55,7,GOLD)]:
            d.rectangle((x,0,x+w-1,63), color)
        d.rectangle((0,0,43,9), SLATE)
        d.rectangle((0,53,43,63), INK)
    elif tile in ('glass', 'windscreen'):
        glass(d, tile == 'glass')
    elif tile == 'crest':
        d.rounded_rectangle((4,4,59,59), 6, LIT, SHADE, 2)
        d.rounded_rectangle((7,7,56,56), 4, RED, EDGE, 2)
        for x in [9, 45]:
            for y in range(17,49,7):
                d.line((x,y,x+9,y-2), INK, 4)
                d.line((x,y+2,x+9,y), RIM)
        shield = [(22,11),(42,11),(42,41),(32,54),(22,41)]
        d.polygon(shield, INK)
        d.line(shield+[shield[0]], CREAM, 2)
        skull(d, 32, 31, 1.04, .54)
        bolts(d, (11,52), (11,52))
    elif tile == 'boom':
        d.rectangle((0,5,63,58), EDGE)
        d.rectangle((0,9,63,55), RED)
        d.rectangle((0,13,63,51), SHADE)
        # Port and starboard use the same upright 01 stencil.
        for x in (8,12,39,43):
            d.rectangle((x,3,x+1,60), CREAM)
        d.rectangle((18,18,26,45), CREAM)
        d.rectangle((21,23,23,40), SHADE)
        d.polygon([(29,22),(32,18),(34,18),(34,41),(36,41),(36,45),
                   (29,45),(29,41),(31,41),(31,25),(29,27)], CREAM)
    elif tile == 'intake':
        d.rounded_rectangle((3,6,60,57), 5, EDGE, SHADE, 2)
        d.rounded_rectangle((7,9,56,51), 4, DEEP, INK, 3)
        for x in range(14,55,8):
            d.line((x-4,46,x+1,13), IRON, 4)
            d.line((x-4,46,x+1,13), SLATE, 1)
        d.line((11,53,53,53), LIT, 2)
    elif tile == 'turbine':
        d.rectangle((0,0,63,63), IRON)
        for r,c in [(29,SLATE),(25,INK),(21,DEEP),(10,SLATE),(8,IRON),(5,INK)]:
            disc(d, 32, 32, r, c)
        for a in range(0,360,30):
            b = math.radians(a)
            d.line((32+10*math.cos(b),32+10*math.sin(b),32+20*math.cos(b+.34),32+20*math.sin(b+.34)), IRON, 3)
    elif tile == 'fin':
        d.rectangle((0,0,63,13), INK)
        d.line((0,14,63,14), CREAM, 3)
        d.polygon([(7,21),(36,21),(50,46),(7,46)], SHADE)
        skull(d, 23, 33, .83)
        d.line((8,50,52,50), CREAM, 3)
        d.line((9,56,55,56), EDGE, 3)
    elif tile == 'panel':
        d.rounded_rectangle((4,4,59,59), 5, LIT, SHADE, 3)
        d.rounded_rectangle((7,7,56,56), 4, RED, EDGE, 2)
        for y in (18,28,38):
            d.line((17,y,46,y), SHADE, 6)
            d.line((17,y+2,46,y+2), LIT, 2)
        bolts(d, (12,51), (12,50))
    elif tile == 'rank':
        d.rounded_rectangle((4,4,59,59), 5, EDGE, SHADE, 2)
        d.rectangle((7,7,56,56), RED)
        for y in (13,32):
            d.line([(9,y),(32,y+14),(55,y)], SHADE, 11)
            d.line([(9,y),(32,y+14),(55,y)], CREAM, 7)
        bolts(d, (11,52), (51,))
    elif tile == 'barrel':
        d.rectangle((0,0,63,63), IRON)
        for x in (10,39,55):
            d.rectangle((x,0,x+4,63), INK)
            d.line((x,0,x,63), SLATE, 2)
        for x in (18,26,33):
            d.line((x,17,x,46), DEEP, 4)
    elif tile == 'sensor':
        d.rectangle((0,0,63,63), IRON)
        d.rounded_rectangle((4,5,59,58), 8, INK, SLATE, 3)
        for x in (18,45):
            for r,c in [(12,DEEP),(9,RED),(6,GOLD),(4,CREAM)]:
                disc(d, x, 32, r, c)
    elif tile == 'mechanism':
        d.rectangle((0,0,63,63), DEEP)
        for x,c in enumerate((DEEP, INK, IRON, SLATE)):
            d.rectangle((x*16,0,x*16+15,63), c)
    elif tile == 'wing':
        d.rectangle((5,5,58,58), outline=EDGE, width=3)
        d.rectangle((10,10,53,53), outline=LIT, width=2)
        for y in (14,23):
            d.rectangle((2,y,62,y+4), CREAM)
        bolts(d, (15,47), (46,))
    else:
        raise ValueError(tile)
    return swatch


def battle_damage(name, swatch):
    d = ImageDraw.Draw(swatch)
    if name in ('glass', 'windscreen'):
        x, y = (39,26) if name == 'glass' else (16,43)
        for i in range(8):
            a = 2*math.pi*i/8
            r = [13, 8, 15, 12, 10, 19, 11, 17][i]
            pts = [(x,y), (x+5*math.cos(a+.4),y+5*math.sin(a+.4)),
                   (x+r*math.cos(a),y+r*math.sin(a))]
            d.line(pts, INK, 3)
            d.line(pts, (169, 200, 201))
        disc(d,x,y,3,DEEP)
    elif name == 'intake':
        for x in (12,24,33,42):
            d.line((x,44,x+6,24+x%11), (242,65,14), 4)
            d.line((x,43,x+4,35), GOLD, 2)
    elif name == 'sensor':
        disc(d,45,32,11,INK)
        d.line((34,23,53,39), SLATE, 2)
    else:
        hits = {'crest':[(44,43,9),(13,18,4)], 'rank':[(48,37,7),(17,43,5)],
                'fin':[(32,24,6)], 'panel':[(24,22,11),(37,38,6)],
                'boom':[(14,36,7)], 'wing':[(27,27,10)], 'jaw':[(44,19,6)]}
        for x,y,r in hits.get(name, []):
            d.line((x-12,y-8,x+7,y+8), SHADE, 6)
            for radius,c in [(r+2,INK),(r,SLATE),(r-1,IRON),(r-2,DEEP)]:
                disc(d,x,y,radius,c)
            d.arc((x-r,y-r,x+r,y+r), 25, 138, GOLD, 2)
            d.line((x-10,y-12,x-4,y-3), CREAM, 1)
            d.line((x-14,y+6,x-6,y+2), INK, 2)


def texture(damaged=False):
    atlas = Image.new('RGB', (256,256))
    for i,name in enumerate(TILES):
        tile = surface(name)
        pixels = np.asarray(tile, dtype=float)
        # Molded edges catch light. Keep bright stencils pale so that runtime
        # pigment changes leave their colors alone.
        ramp = np.linspace(1.09,.84,64)[:,None,None]
        if damaged and name not in ('blade', 'barrel', 'mechanism', 'turbine'):
            ramp *= .65
        shaded = np.where(pixels.min(axis=2,keepdims=True) >= 175, pixels, pixels*ramp)
        tile = Image.fromarray(np.clip(shaded,0,255).astype('uint8'))
        if damaged:
            battle_damage(name,tile)
        atlas.paste(tile,(i%4*64,i//4*64))
    output = io.BytesIO()
    atlas.save(output,'PNG',compress_level=9)
    return output.getvalue()


def project(name, points, tri, n):
    """Use section-height UVs on the tapered fuselage, canopy and engine pods."""
    x,y,z = tri.mean(axis=0)
    axis = int(np.argmax(abs(n)))
    local = (tri-points.min(axis=0))/np.ptp(points,axis=0)
    i,j = ((1,2),(0,2),(0,1))[axis]
    u,v = local[:,i], 1-local[:,j]
    if axis == 1 and n[1] > 0:
        u = 1-u

    def side(left,right):
        s = (tri[:,0]-left)/(right-left)
        t = np.array([float(c < points[points[:,0] == a,2].mean()) for a,b,c in tri])
        return s,t

    paint = 'red'
    if name == 'Hull':
        if n[0] > .99:
            paint = 'sensor'
            u = (tri[:,1]+7.7)/15.4
            v = (60-tri[:,2])/8.4
        elif abs(n[1]) > .84:
            if x > 49:
                paint = 'jaw'
                u,v = side(49,66)
            elif x > 22:
                paint = 'edge'
            elif -27 < x < 6:
                paint = 'panel'
                u,v = side(-27,6)
            else:
                paint = 'edge'
        elif n[2] < -.4:
            paint = 'low' if n[2] < -.85 else 'edge'
        elif n[2] > .45:
            paint = 'lit'
    elif name == 'Canopy':
        sections = [points[points[:,0] == a] for a in tri[:,0]]
        if abs(n[1]) > .77:
            paint = 'glass'
            u = local[:,0]
            v = np.array([(p[:,2].max()-c)/np.ptp(p[:,2]) for p,c in zip(sections,tri[:,2])])
        elif n[2] > .25:
            paint = 'windscreen'
            u = .5 + .5*tri[:,1]/[abs(p[:,1]).max() for p in sections]
            v = local[:,0]
        else:
            paint = 'trim'
    elif name == 'Brow':
        paint = 'lit' if n[2] > .2 else 'edge'
    elif name.startswith('Engine'):
        if abs(n[0]) > .97:
            paint = 'intake'
        elif abs(n[1]) > .87 and x > -34:
            paint = 'crest'
            u,v = side(-34,1)
        elif n[2] > .94 and x > -34:
            paint = 'intake'
            u = (tri[:,0]+34)/35
            v = (local[:,1]-.19)/.62
        else:
            paint = 'lit' if n[2] > .3 else 'edge'
    elif name.startswith('Exhaust'):
        paint = 'turbine' if axis == 0 else 'barrel'
    elif name.startswith(('rocket_tube','heavy_cannon')):
        # Separate the inside wall and recessed cap from the circular rim.
        center = (points.max(axis=0)+points.min(axis=0))*.5
        if n[0] > .99:
            paint = 'silver' if abs(x-points[:,0].max()) < .01 else 'void'
        elif n[0] < -.99 or n[1:] @ ([y,z]-center[1:]) < 0:
            paint = 'ink'
        else:
            paint = 'barrel'
    elif name.startswith('Fairing'):
        paint = 'intake' if axis == 1 else ('lit' if n[2] > 0 else 'low')
    elif name.startswith('Cassette'):
        paint = 'rank' if abs(n[1]) > .9 else ('trim' if axis == 0 else 'edge')
    elif name.startswith('Fin'):
        paint = 'fin' if axis == 1 else 'edge'
        u = local[:,0]
    elif name == 'Tail':
        if abs(n[1]) > .9 and x > -84:
            paint = 'boom'
            u,v = side(-84,-42)
            # Move the number aft of the exhaust from either side.
            u = 1-u if n[1] > 0 else u
            u = .18+.81*u if n[1] < 0 else .65*u
        else:
            paint = 'edge' if n[2] < .1 else 'red'
    elif name.startswith('Wing') or name == 'Bridge':
        paint = 'wing' if n[2] > .9 else ('low' if n[2] < -.9 else 'edge')
        if y < 0:
            v = 1-v
    elif name.startswith(('Rear','Front')):
        paint = 'red' if n[2] > 0 else 'edge'
    elif name.startswith('Shoe'):
        paint = 'trim' if axis == 1 else ('silver' if n[2] > 0 else 'ink')
    elif name.startswith('Blade'):
        paint = 'blade' if axis == 2 else 'ink'
        if axis == 2:
            angle = (ord(name[-1])-ord('A')) * math.pi/3
            direction = np.array([math.cos(angle),math.sin(angle)])
            xy = tri[:,:2]-[0,.25]
            u = (xy @ direction-3.8)/62.2
            width = xy @ [-direction[1],direction[0]]
            v = (width+1.89+3.85*u)/(3.78+1.36*u)
    elif name == 'Hub':
        paint = 'turbine' if axis == 2 else ('red' if n[2] > 0 else 'trim')
    elif name == 'Mast':
        paint = 'trim'
    else:
        raise ValueError(name)

    u,v = np.clip(u,0,1), np.clip(v,0,1)
    for tile, colors in [('paint', ('red','lit','edge','low')),
                         ('mechanism', ('void','ink','trim','silver'))]:
        if paint in colors:
            u = (colors.index(paint)*16+7*u)/55
            break
    else:
        tile = paint
    idx = TILES.index(tile)
    origin = np.array([idx%4,idx//4])*64+4.5
    return paint,(origin+np.stack((u,v),axis=1)*55)/256
