"""Paint the first-person pistol's inset 4-by-4 MD2 atlas."""
import io
import math

import numpy as np
from PIL import Image, ImageDraw

from build_m16 import COLORS


TILE = 64
# Paint at double resolution. Coordinates below are final tile pixels;
# the usable area after the model's UV inset is (4.5, 4.5) to (59.5, 59.5).
SCALE = 2
Y, X = np.mgrid[:TILE*SCALE, :TILE*SCALE] / SCALE


def plastic(value, light):
    pixels = value * light
    return Image.fromarray(np.uint8(np.clip(np.rint(pixels), 0, 255)))


def glow(x, y, width, height):
    return np.exp(-((X-x)/width)**2 - ((Y-y)/height)**2)


def line(draw, points, color, width=1):
    draw.line([(round(x*SCALE), round(y*SCALE)) for x, y in points],
              fill=color, width=round(width*SCALE), joint="curve")


def polygon(draw, points, color):
    draw.polygon([(round(x*SCALE), round(y*SCALE)) for x, y in points], fill=color)


def oval(draw, bounds, color):
    draw.ellipse(tuple(round(v*SCALE) for v in bounds), fill=color)


def slide_crown():
    tile = plastic(51, .76 + .42*glow(28, 20, 68, 14) + .12*(1-X/64))
    d = ImageDraw.Draw(tile)
    # A recessed inspection panel interrupts the long crown. Its inset edge
    # stays wide enough to read when the plane foreshortens in the sight view.
    panel = [(27, 12), (39, 12), (42, 17), (42, 47),
             (39, 51), (27, 51), (25.5, 47), (25.5, 17)]
    polygon(d, panel, 29)
    polygon(d, [(28, 15), (38.5, 15), (40, 19), (40, 45.5),
                (38, 48), (28, 48), (27, 45), (27, 19)], 42)
    line(d, [(26, 49), (27.5, 51), (39, 51), (42, 47)], 58)
    line(d, [(27, 18), (28.5, 15), (38, 15)], 52)
    for x in (31, 35):
        line(d, [(x, 22), (x, 41)], 45)
    return tile


def slide_side():
    tile = plastic(50, .68 + .48*(1-Y/64) + .18*glow(32, 16, 44, 9))
    d = ImageDraw.Draw(tile)
    # Dark casts and a light lip give the grooves depth even at low game LOD.
    for x in (8, 12, 16, 20):
        line(d, [(x+2, 12), (x-.5, 42)], 27, 1.8)
        line(d, [(x+3.2, 12), (x+.7, 42)], 57, 1.1)
    line(d, [(6, 50), (52, 50), (57, 44)], 29, 1.5)
    line(d, [(34, 51.5), (52, 51.5), (57.5, 45)], 51, 1)
    # Narrow letterforms compensate for the long side panel's UV aspect.
    stamp = 52
    line(d, [(26, 38), (26, 26), (28.5, 26), (29.5, 28),
             (29.5, 30.5), (28.5, 32), (26, 32)], stamp, 1)
    line(d, [(31, 32), (32.5, 32)], stamp, 1)
    line(d, [(34, 26), (37, 26), (34.5, 38)], stamp, 1)
    return tile


def rear_plate():
    tile = plastic(47, .74 + .41*glow(20, 17, 37, 30))
    d = ImageDraw.Draw(tile)
    border = [(10, 19), (16, 10), (48, 10), (54, 19),
              (53, 46), (46, 54), (18, 54), (11, 47), (10, 19)]
    line(d, border, 34, 2)
    line(d, [(12, 17), (16.5, 10), (47.5, 10), (51, 15)], 51)
    line(d, [(18, 52), (46, 52), (51.5, 46)], 47)
    # Shallow upper facets and a contact shadow give the molded star relief.
    oval(d, (19.5, 18, 44.5, 43), 34)
    oval(d, (20.5, 18.5, 43.5, 41.5), 49)
    oval(d, (21.5, 19.5, 42.5, 40.5), 40)
    center = (32, 30.5)
    points = []
    for i in range(10):
        angle = -math.pi/2 + i*math.pi/5
        radius = 9 if i % 2 == 0 else 4.1
        points.append((center[0]+radius*math.cos(angle), center[1]+radius*math.sin(angle)))
    polygon(d, [(x+.4, y+1) for x,y in points], 32)
    for i, point in enumerate(points):
        color = 57 if i % 2 else 48
        polygon(d, [center, point, points[(i+1) % 10]], color)
    return tile


def grip_panel():
    tile = plastic(40, .86 + .21*glow(24, 23, 35, 40))
    d = ImageDraw.Draw(tile)
    # Only a shallow stipple on the grip under the hand.
    for y in range(10, 57, 5):
        for x in range(11+(y%2)*2, 55, 6):
            line(d, [(x, y+1), (x+1, y)], 34)
            line(d, [(x+1, y+1), (x+2, y)], 44, .5)
    return tile


def muzzle_face():
    tile = plastic(41, .8 + .23*glow(23, 17, 24, 23))
    d = ImageDraw.Draw(tile)
    oval(d, (8, 9, 56, 57), 48)
    oval(d, (9, 9.5, 55, 55), 29)
    oval(d, (15, 15.5, 49, 49), 15)
    return tile


def cuff_band():
    tile = plastic(37, .82 + .24*glow(22, 29, 34, 34))
    d = ImageDraw.Draw(tile)
    line(d, [(0, 49), (64, 49)], 29, 2)
    line(d, [(0, 50.5), (64, 50.5)], 43, 1)
    return tile


def finger_pad():
    crease_y = 39 + .007*(X-30)**2
    crease = np.exp(-((Y-crease_y)/2.4)**2 - ((X-30)/15)**2)
    round_pad = (1 + np.cos((X-29)*math.tau/TILE))/2
    light = .76 + .20*round_pad + .37*glow(28, 25, 18, 15) - .18*crease
    return plastic(52, light)


def thumb_nail():
    # The entire UV island is the distal pad, with the free edge toward v=1.
    boundary = ((X-32)/21)**2 + ((Y-32)/22)**2
    rim = np.exp(-((boundary-1)/.11)**2)
    inside = np.clip((1-boundary)*12, 0, 1)
    free_edge = np.exp(-((Y-49)/2.7)**2 - ((X-32)/13)**2)
    light = .80 + .23*glow(22, 23, 26, 30) + inside*.14 - rim*.18 + free_edge*.15
    return plastic(51, light)


def palm_heel():
    # The UV runs around the outside of the hand and from web to wrist.
    # Two broad volumes meet at the fold below the thumb; the crease fades
    # before it can make a stripe around the hand.
    fold_y = 22 + .45*X + .006*(X-27)**2
    fold = np.exp(-((Y-fold_y)/2.3)**2 - ((X-27)/15)**2)
    thumb_mound = glow(23, 22, 12, 20)
    heel = glow(35, 42, 19, 21)
    return plastic(51, .74 + .36*thumb_mound + .48*heel - .18*fold)


def hand_surface():
    # On the thumb, U follows the length and V goes once around the digit.
    # A continuous circumferential roll avoids a seam at the UV boundary.
    around = (1 + np.cos((Y-35)*math.tau/TILE))/2
    joint = glow(41, 34, 11, 15)
    return plastic(51, .77 + .30*around + .25*joint - .08*glow(50, 23, 3, 13))


def sight_stud(front):
    tile = plastic(36, .78 + .30*glow(21, 16, 43, 43))
    d = ImageDraw.Draw(tile)
    # The shallow dash in each rear wing leaves the front blade distinct.
    # Its narrow lower lip catches light without implying a projecting ball.
    if front:
        oval(d, (22, 11, 42, 35), 29)
        oval(d, (23.5, 13, 40.5, 33), 58)
        line(d, [(27, 15.5), (36, 15.5)], 63)
    else:
        line(d, [(24, 23), (40, 23)], 27, 3.5)
        line(d, [(25, 25), (39, 25)], 51, 2.3)
    return tile


def view_texture_bytes():
    sight = plastic(35, .85 + .22*glow(20, 12, 48, 32))
    shoulder = plastic(54, .77 + .38*(1-Y/64) + .15*glow(29, 13, 56, 10))
    frame = plastic(46, .72 + .33*(1-Y/64) + .20*glow(26, 22, 35, 20))
    tiles = (slide_crown(), sight, shoulder, grip_panel(), slide_side(), rear_plate(),
             frame, muzzle_face(), hand_surface(), cuff_band(), finger_pad(), palm_heel(),
             sight_stud(False), sight_stud(True), thumb_nail(), sight)
    values = Image.new("L", (4*TILE, 4*TILE))
    for index, tile in enumerate(tiles):
        values.paste(tile.resize((TILE, TILE), Image.Resampling.LANCZOS),
                     (index%4*TILE, index//4*TILE))
    # Apply the soldier's green after filtering. Even the deepest bore and
    # smallest molded highlights have the hue the team-color mask expects.
    pigment = COLORS[0]
    channels = [values.point([round(value * component / max(pigment)) for value in range(256)])
                for component in pigment]
    atlas = Image.merge("RGB", channels)
    output = io.BytesIO()
    atlas.save(output, format="PNG", compress_level=9)
    return output.getvalue()
