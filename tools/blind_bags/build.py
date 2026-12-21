#!/usr/bin/env python3
"""Rebuild the shipped finishes and shop art from the stock UVs."""
from pathlib import Path
import sys
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageColor

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
from md2_assets import MD2, normal_table
from build_color_variants import md2_skins, variant_path, material_mask

BASE = ROOT / 'baseq2'
# title, rarity, plastic, shadow, print, helmet, weapon, highlight
SERIES = [
    ('Army Green', 'Standard', '488120', '214b0d', '75a53b', '488120', '488120', 'b6dd6b'),
    ('Dust Patrol', 'Common', 'ce924e', '683e29', 'f9dda2', '7a5235', 'c18550', 'ffe3ad'),
    ('Deep Sea', 'Common', '247b9b', '113450', '5fe6ee', '184769', '28a2be', '7af4eb'),
    ('Tiger Stripe', 'Uncommon', 'f77912', '211f2a', 'ffcd51', 'ff9a1d', 'ff7813', 'ffd536'),
    ('Alpine', 'Uncommon', 'c8d9e3', '3b5566', 'e3ffff', 'eeeeee', 'cfe5e9', '57d9fc'),
    ('Bubblegum', 'Rare', 'fa3d93', '821968', 'ffb3db', 'ff56ad', '28cddd', 'a6fffe'),
    ('Arcade', 'Rare', '6343c4', '19153c', 'fb419e', '5637ca', 'ec369c', '38e8ff'),
    ('Night Ops', 'Epic', '1c3144', '091321', '80f826', '152532', '69db26', 'b1ff43'),
    ('Gold Rush', 'Legendary', 'edac22', '713b0a', 'fff1a6', 'ffbb26', 'ffb719', 'ffdc62'),
    ('Toy Box', 'Common', '145aea', '0e2866', 'ffcc16', 'e62134', 'ec2939', 'ffd440'),
    ('Sea Glass', 'Common', '21cfac', '045e67', 'adefdc', '58dfbd', '23dec0', '89ffdd'),
    ('Afterglow', 'Uncommon', 'b8fa53', '0b4541', 'eaffb2', 'caff66', '7afb69', 'bcff47'),
    ('Magma', 'Uncommon', 'c7310b', '24142a', 'ffce2b', '942613', 'ff5215', 'ff6b24'),
    ('Chrome', 'Rare', 'c6d9ef', '253854', 'f8fdff', 'e4edff', 'a4bddd', 'e1edff'),
    ('Cosmic', 'Legendary', '5921b6', '100e3f', 'f556cc', '312585', '6847f9', 'dc87ff'),
    ('Holographic', 'Series 01 reward', '78e7ff', '4137a2', 'fff8b7', 'ecacff', 'ff82dc', '8ceaff'),
    ('Prestige', '100% reward', '191625', '080812', 'f6ba45', '231e28', 'd39428', 'ffd361'),
]


def rgb(code):
    return np.array(ImageColor.getrgb('#' + code), np.float32)


def raster(coords, faces, attributes, w, h):
    """Barycentric bake. The same visibility pass serves all materials."""
    surface = np.zeros((h, w, attributes.shape[-1]), np.float32)
    z = np.full((h, w), -np.inf)
    for triangle, attr in zip(coords[faces], attributes):
        x0, y0 = np.maximum(0, np.floor(triangle[:, :2].min(0)).astype(int))
        x1, y1 = np.minimum([w, h], np.ceil(triangle[:, :2].max(0)).astype(int))
        if x1 <= x0 or y1 <= y0:
            continue
        a, b, c = triangle
        den = (b[1]-c[1])*(a[0]-c[0]) + (c[0]-b[0])*(a[1]-c[1])
        if abs(den) < 1e-8:
            continue
        reg = np.s_[y0:y1, x0:x1]
        y, x = np.ogrid[reg]
        u = ((b[1]-c[1])*(x+.5-c[0]) + (c[0]-b[0])*(y+.5-c[1])) / den
        v = ((c[1]-a[1])*(x+.5-c[0]) + (a[0]-c[0])*(y+.5-c[1])) / den
        weights = np.stack((u, v, 1-u-v), -1)
        depth = weights @ triangle[:, 2]
        take = (weights.min(-1) >= -1e-6) & (depth > z[reg])
        z[reg][take] = depth[take]
        surface[reg][take] = weights[take] @ attr
    return surface, np.isfinite(z)


def model(path):
    return MD2.read((BASE / path).read_bytes())


def pigment_map():
    m = model('models/experimental/soldier/player.md2')
    uv = m.uvs.reshape(-1, 2) * 512
    xyz = np.column_stack((m.positions[0], normal_table()[m.normals[0]]))
    a, mask = raster(np.column_stack((uv, np.ones(len(uv)))),
                     np.arange(len(uv)).reshape(-1, 3), xyz[m.faces], 512, 512)
    # Bleed across the seams for bilinear filtering / alternative body LODs.
    for _ in range(6):
        prev = mask.copy()
        for axis, sign in ((0, 1), (1, 1), (0, -1), (1, -1)):
            take = ~mask & np.roll(prev, sign, axis)
            a[take] = np.roll(a, sign, axis)[take]
            mask |= take
    return a.transpose(2, 0, 1)


def texture(a):
    return Image.fromarray(np.uint8(np.clip(a, 0, 255)))


def star_mask(x, y, size):
    """Five-pointed insignia, specified by its center and tip radius."""
    a = abs((np.arctan2(x, -y) + np.pi/5) % (2*np.pi/5) - np.pi/5)
    return np.hypot(x, y) * (np.cos(a) + 2.58*np.sin(a)) < size


def pattern(index, u, v):
    """Shared pad prints evaluated in the local UVs of each painted panel."""
    base, dark, ink, _, gun, light = map(rgb, SERIES[index][2:])
    if index >= 9:
        u, v = np.broadcast_arrays(np.asarray(u, np.float32), np.asarray(v, np.float32))
    else:
        paint = np.broadcast_to(base, (*u.shape, 3)).copy()
    if index == 1:  # Dust Patrol, overlapping sand and umber patches
        sand = np.cos(u*.22 + v*.14) + np.sin(u*.13-v*.31) + .65*np.cos(v*.51)
        paint[sand > 1] = ink
        paint[sand < -.77] = dark
    elif index == 2:  # Deep Sea, dark wave troughs with bright crests
        swell = (v + 4*np.sin(u*.16) + 2*np.sin(u*.31+v*.13)) % 28
        paint[swell < 10] = dark
        paint[(swell > 10) & (swell < 13)] = ink
    elif index == 3:  # Tiger Stripe, alternately tapering slashes
        stripe = u + v*.46 + 3*np.sin(.21*v + .14*u)
        paint[stripe % 21 < 6 + 3*np.cos(v*.13)] = dark
        paint[stripe % 42 > 39] = ink
    elif index == 4:  # Alpine, two scales of block camo
        x, y = u//5, v//5
        snow = np.sin(.9*x + .6*y) + np.cos(1.7*y - 1.1*x) + .5*np.sin(4*y + 3*x)
        paint[snow > .86] = ink
        paint[snow < -.6] = rgb('8babc5')
        paint[snow < -1.28] = dark
    elif index == 5:  # Bubblegum, two sweeping ribbon stripes
        stripe = (v - u*.43 + 6*np.sin(u*.08)) % 52
        paint[stripe < 19] = dark
        paint[stripe < 16] = light
        paint[stripe < 10] = rgb('2dc5de')
        paint[(stripe > 21) & (stripe < 25)] = ink
    elif index == 6:  # Arcade, violet grid and pink lightning
        stripe = (u + v*.42 - abs(v % 32 - 16)*.53) % 40
        paint[(u % 15 < 1) | (v % 15 < 1)] = light
        paint[stripe < 18] = dark
        paint[stripe < 11] = ink
        paint[stripe < 3] = light
    elif index == 7:  # Night Ops, luminous twin bands
        stripe = (u + v*.35) % 54
        paint[stripe < 20] = dark
        paint[((stripe > 4) & (stripe < 7)) | ((stripe > 10) & (stripe < 15))] = ink
    elif index == 8:  # Gold Rush, bronze recesses and polished reflections
        reflection = np.cos((u*.58 + v)*.15)
        paint = base*(.94+.24*reflection[..., None])
        paint[reflection < -.87] = rgb('b46b12')
        paint[reflection > .94] = light
        paint[reflection > .985] = ink
    elif index == 9:  # Overlapping toy-plastic camouflage with sparse molded studs.
        u, v = u*.9, v*.9
        x = u + 2.7*np.sin(.28*v+.8*np.cos(.13*u)) + 1.1*np.sin(.51*v+.34*u)
        y = v + 2.1*np.cos(.34*u+.14*v) + 1.3*np.sin(.61*u-.21*v)
        paint = np.broadcast_to(base, (*u.shape, 3)).copy()
        blue = np.cos(.18*x+.29*y)+np.sin(.34*x-.16*y)+.55*np.sin(.54*y)
        red = np.cos(.17*x-.23*y)+np.sin(.31*y+.07*x)+.53*np.cos(.36*x+.17*y)
        yellow = np.sin(.26*x+.29*y)+np.cos(.35*y-.17*x)+.59*np.sin(.39*x-.07*y)
        paint[blue > .87] = dark
        paint[red > .37] = gun
        paint[yellow > .75] = ink
        x, y = (u+17*np.floor(v/32)) % 36-18, v % 32-16
        stud = np.hypot(x, y)
        paint[(stud >= 3.5) & (stud < 4.5) & (x+y > 0)] *= .48
        paint[(stud < 3.5) & (x+y < -2)] += 74
    elif index == 10:  # Thick mint glass, internal ripples and bright refractions.
        ripples = np.cos(.13*u+.15*v)+np.sin(.26*v-.06*u)+.42*np.cos(.41*u+.09*v)
        edge = abs(np.sin(.14*u+.063*v+.53*ripples))
        paint = base*(.94+.22*ripples)[..., None] + ink*((1-edge)**3)[..., None]
        paint += 87*(np.maximum(0, np.cos(.3*v+.45*ripples-.14*u))**15)[..., None]
        paint[edge > .93] *= .76
    elif index == 11:  # Phosphorescent mold with a recessed honeycomb.
        x, y = abs(u % 18-9), abs(v % 31.18-15.59)
        d = np.minimum(np.maximum(x, .5*x+.866*y),
                       np.maximum(9-x, .5*(9-x)+.866*(15.59-y)))
        paint = base + ((1-d/9)**2)[..., None]*[61, 35, 103]
        paint[d > 6] = gun
        paint[d > 7.4] = rgb('228368')
        paint[d > 8.1] = dark
    elif index == 12:  # Distance between neighboring basalt cells traces the molten seams.
        x = (u + 1.5*np.sin(v*.37) + .7*np.sin(.65*u+.4*v))/21
        y = (v + 2*np.sin(.28*u+.14*v))/21
        near = second = np.full_like(x, 8)
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                a, b = np.floor(x)+i, np.floor(y)+j
                dx = a+.5+.31*np.sin(a*13.7+b*27.3)-x
                dy = b+.5+.33*np.cos(a*24.3-b*8.1)-y
                dist = dx*dx+dy*dy
                second = np.minimum(second, np.maximum(near, dist))
                near = np.minimum(near, dist)
        d = (second-near)*.76
        paint = dark + np.exp(-4.5*d)[..., None]*[250, 34, -6]
        paint += np.exp(-14*d)[..., None]*[175, 158, 9]
        paint[d < .034] = ink
    elif index == 13:  # A hard reflected horizon below a bright sky.
        t = (v + .51*u + 3*np.sin(u*.14)) % 47
        paint = ink - (t/47)[..., None]*[100, 80, 50]
        paint[(t > 15) & (t < 19)] = 255
        paint[(t > 22) & (t < 24)] = gun
        ground = t > 24
        paint[ground] = dark + (t[ground, None]-24)*[9, 8, 7]
        paint[(t > 32) & (t < 34)] = ink
    elif index == 14:  # Blue and magenta nebulae with pinpricks and diffraction spikes.
        gas = np.sin(.097*u+.079*v+.66*np.sin(.14*u-.21*v))
        dust = np.cos(.21*u-.17*v)+np.sin(.43*v+.12*u)+np.cos(.33*u)
        paint = dark + (1-gas**2)[..., None]*(base+(.32*dust)[..., None]*gun)
        paint += np.exp(-16*gas**2)[..., None]*[120, 31, 51]
        a, b = np.floor(u/27), np.floor(v/26)
        x = abs(u % 27-13-6*np.sin(a*5.3+b*7.1))
        y = abs(v % 26-13-7*np.cos(a*3.7-b*8.4))
        paint += (np.exp(-.14*(x*x+y*y)))[..., None]*[100, 122, 147]
        paint[(x+.12*y < .62) | (y+.12*x < .62)] = rgb('d9ffff')
        paint[np.cos(u*17.72+v*3.31)*np.sin(u*42.53+v*14.87) > .957] = 255
    elif index == 15:  # Diffractive foil with a fine embossed diamond lattice.
        t = (.095*u+.13*v+1.42*np.sin(.102*u-.046*v))
        paint = 165 + 87*np.cos(t[..., None]+[0, -2.094, 2.094])
        paint += (np.cos(3*t)**14)[..., None]*66
        paint[((u+v) % 12 < 1.2) | ((u-v) % 12 < 1.2)] += 33
    elif index == 16:  # Black lacquer with gilt double pinstripes and die-cut stars.
        w = v + .32*u
        shine = .5+.5*np.cos(u*.31-.13*v)
        paint = base + shine[..., None]*[18, 21, 28]
        trim = (w % 30 < 3) | ((w % 30 > 5) & (w % 30 < 6.4))
        crest = star_mask((u+13*np.floor(w/30)) % 25-12, w % 30-18, 8.6)
        paint[trim | crest] = rgb('cc7c1a')+shine[trim | crest, None]*[81, 123, 74]
    else:
        raise ValueError(f'Unsupported finish {index}')
    return paint


def uniform(index, xyz):
    x, y, z, nx, ny, nz = xyz
    base, shade, ink, helmet, _, hi = map(rgb, SERIES[index][2:])
    a = np.broadcast_to(base, (*x.shape, 3)).copy()
    wave = np.sin(1.9*x+.6*y+2*z) + np.sin(.7*x+2*y-z) + np.cos(1.3*z+.3*x)
    belt = (z < 5.2) & (z > 1.2)
    boot = z < -16
    cap = z > (24 + x*.27)
    stripe = (z-.27*x-24.2)
    if index in (1, 2, 4):
        a[wave > 1.18] = shade
        a[wave < -1.15] = ink
    if index == 3:
        a[(z*.66 + .28*y + .15*x + .42*wave) % 2.9 < 1] = shade
        a[wave > 1.94] = ink
    if index == 5:
        a += np.sin((x+y+z)*.8)[..., None]*np.array([12, 23, 27])
        a[wave > 2.23] = ink
    if index in (6, 7):
        a[wave > 1.05] = shade
        a[(z+.5*y-.4*x) % 9 < .36] = ink
        a[(z > 15.2) & (z < 15.95) & (abs(y) > 5.8)] = hi
        a[(z > -14.2) & (z < -13.6)] = ink
    a[boot | belt] = shade
    a[z > 19.7] = base
    a[cap] = helmet
    a[(stripe > .2) & (stripe < .88)] = ink
    a[(stripe > .2) & (abs(y) < .42)] = hi
    a[(z > 2.2) & (z < 2.65) & (abs(y) < 2)] = hi
    if index in (6, 7):
        a[(z > 23.7) & (z < 24.2) & (x > .3)] = hi
    if index == 8:
        a = base * (.79+.28*nz+.08*nx+.12*np.cos(z*1.3))[..., None]
        a[boot | belt] *= .6
        a += (np.maximum(0, nx*.58-ny*.55+nz*.6)**12)[..., None]*[90, 153, 215]
        a += (np.maximum(0, np.cos(nz*7+.8))**12)[..., None]*[55, 76, 67]
    if index >= 9:
        # Project across UV seams in bind space. Glossy finishes also reflect
        # the surface orientation so helmets read as curved plastic or metal.
        u, v = 3.9*(y+.58*x), -3.9*z
        if index in (10, 13, 15):
            v = v*.34 + nz*33 + nx*6
            u = u*.45 + ny*15
        a = pattern(index, u, v)
        if index == 9:
            a[cap] = helmet
            a[z < -1] = base
            a[(z > 19.7) & ~cap] = ink
        if index in (9, 11, 16):
            a[boot | belt] = shade
            a[(stripe > .06) & (stripe < .83)] = ink
            a[(z > 2.2) & (z < 2.84)] = ink
            a[(z > -16.4) & (z < -15.7)] = ink
        else:
            a[boot | belt] *= .6
        if index == 16:
            a[cap] = helmet
            a[(x > .7) & star_mask(y, 26.45-z, 1.53)] = hi
            a[(z > 13.8) & (z < 14.68) & (abs(y) > 5.8)] = ink
        shine = np.maximum(0, nx*.58-ny*.55+nz*.6)**12
        a += shine[..., None] * (108 if index in (10, 13, 15) else 53)
    # Molded recesses and seams use the existing body generator's cavity channel.
    cavity = np.asarray(Image.open(BASE/'players/soldier/skin.png').convert('RGB')
                         .resize((512, 512)), np.float32)[:, :, 1]/141
    return texture(a * cavity[..., None] * .76)


def weapon(im, source, index, mask=None):
    if mask is None:
        mask, _ = material_mask(im, source, 'player')
    a = np.array(im.convert('RGBA'))
    pigment = np.asarray(mask) != 0
    if not pigment.any():
        return im
    g = a[pigment, 1].astype(np.float32)
    base, shade, ink, _, gun, hi = map(rgb, SERIES[index][2:])
    k = np.clip(g/max(1, np.median(g)), 0, 2)
    y, x = np.nonzero(pigment)
    if index >= 9:
        scale = 256 / im.width
        paint = pattern(index, x*scale, y*scale)
        relief = np.clip(k, 0, 1.55)**1.2
        paint *= (.76*relief)[..., None]
        paint[k < .57] *= .54
        paint += (np.maximum(0, k-1.28)**2)[..., None]*hi
        a[pigment, :3] = np.clip(paint, 0, 255)
        return Image.fromarray(a)
    v = (x + y*.4) * (256 / im.width)
    if index == 8:
        k *= .88 + .36 * np.cos(v*.17) + .11 * np.sin(v*.38)
    color = gun * ((k**1.45)*.65)[..., None]
    color[k < .57] *= .41
    color += hi * (np.maximum(0, k-1.3)**2)[..., None]
    if index in (1, 2, 3, 4, 6):
        paint = (v + 6*np.sin(y*42/im.height) + 2*np.sin(v*.35)) % 34 < 9
        color[paint] = shade * k[paint, None]
    if index == 7:
        color[(k < .86) | (v % 64 < 20)] *= .13
    a[pigment, :3] = np.clip(color, 0, 255)
    return Image.fromarray(a)


def view_paints(path, put):
    """The stock view models use one atlas for the hands and the weapon.
    The renderer combines two of these atlases on demand for mixed kits.
    """
    source = md2_skins(path)[0]
    original = Image.open(BASE/source).convert('RGBA')
    hand_grenade = source == 'models/support/plastic_atlas.tga'
    if hand_grenade:
        # build_support_models.grenade_view uses tiles 2, 9 and 10 for the glove.
        boxes = [(64, 0, 96, 32), (32, 64, 96, 96)]
    else:
        # m16_finish.paint reserves y=128..191 for the shared grip, fingers and cuff.
        assert original.size == (256, 256), source
        boxes = [(0, 128, 256, 192)]
    for i in range(1, len(SERIES)):
        key = 'bag%02d' % i
        atlas = weapon(original, source, i)
        base, shade, ink = map(rgb, SERIES[i][2:5])
        a = np.array(original)
        for left, top, right, bottom in boxes:
            piece = a[top:bottom, left:right, :3]
            level = piece[:, :, 1].astype(np.float32)
            k = level/max(1, np.median(level))
            tint = base * (.70*k)[..., None]
            if i >= 9:
                y, x = np.indices(k.shape)
                tint = pattern(i, x, y)*(.74*k)[..., None]
            elif not hand_grenade:
                y, x = np.indices(k.shape)
                wave = x*.55+y+5*np.sin(.22*x)+3*np.cos(.4*y)
                if i in (1, 2, 3, 4, 6, 7):
                    tint[wave % 29 < 8] = shade*.65
                if i in (6, 7):
                    tint[(wave % 34 < 1.8) | (abs(x-101) < 2)] = ink*.88
                if i == 8:
                    tint *= (.91+.31*np.sin(x*.19+y*.12))[..., None]
            piece[:] = np.clip(tint, 0, 255)
        hand = Image.fromarray(a)
        for box in boxes:
            atlas.paste(hand.crop(box), box)
        put(variant_path(path.relative_to(BASE).as_posix(), key), atlas)


def infected(index):
    """Tint the uniform tiles from build_zombie while retaining the eyes, teeth and skin."""
    from build_zombie import PALETTE, finish
    atlas = np.array(Image.open(BASE/'models/zombie/plastic.png').convert('RGB'))
    base, shade, ink, _, gun, hi = map(rgb, SERIES[index][2:])
    colors = {'Drill': base, 'Webbing': shade, 'Gaiter': shade, 'Pocket': ink}
    if index >= 9:
        # Body, fists and claws sample the center of one tile per pigment.
        # Deliberately color-block those pieces, keeping dark eye sockets.
        colors.update(Resin=shade*.51, Webbing=gun, Gaiter=shade)
    for name, target in colors.items():
        tile = PALETTE.index(name)
        y, x = divmod(tile, 4)
        material = atlas[64*y:64*y+64, 64*x:64*x+64]
        v, u = np.mgrid[-1:1:64j, -1:1:64j]
        k = finish(name, u, v)
        tint = k[..., None]*target*.80
        if name == 'Drill' and index < 9:
            v, u = np.indices(k.shape)
            stripe = (v + u*.4 + 4*np.sin(u*.22)) % 28 < (8 if index == 3 else 3)
            tint[stripe] = (hi if index in (6, 7, 8) else shade)*k[stripe, None]
        material[:] = np.clip(tint, 0, 255)
    return Image.fromarray(atlas)


def appendages(index, uniform):
    """Hand and mutation models share the face resin. Tint those separately
    so the body retains its expression and every existing uniform stays intact.
    """
    from build_zombie import PALETTE, finish
    atlas = np.array(uniform)
    v, u = np.mgrid[-1:1:64j, -1:1:64j]
    print_color = pattern(index, 32*(u+1), 32*(v+1))
    base, shade, ink, _, gun, hi = map(rgb, SERIES[index][2:])
    resin = hi if index in (8, 13, 16) else gun
    # Bile, Pupil, Fever and Ivory carry the warning spots, eyes and teeth.
    for name, tint in [('Resin', resin), ('Stone', print_color), ('Ink', print_color),
                       ('Slime', print_color), ('Tar', shade), ('Ash', ink), ('Gum', base)]:
        y, x = divmod(PALETTE.index(name), 4)
        light = finish(name, u, v)
        paint = tint*(.79*light)[..., None]
        atlas[y*64:y*64+64, x*64:x*64+64] = np.clip(paint, 0, 255)
    return Image.fromarray(atlas)


def studio(paths, angle, tilt, size=720, offsets=None):
    """Render existing MD2s. A shared depth pass lets us composite any rifle with any uniform."""
    meshes = [model(path) for path in paths]
    angle, tilt = np.deg2rad([angle, tilt])
    f = np.array([np.cos(angle)*np.cos(tilt), np.sin(angle)*np.cos(tilt), np.sin(tilt)])
    r = np.array([-np.sin(angle), np.cos(angle), 0])
    basis = np.stack([r, -np.cross(f, r), f], -1)
    points, triangles, attributes = [], [], []
    start = 0
    for i, (path, m) in enumerate(zip(paths, meshes)):
        offset = [0, 0, 24] if path.endswith('/turret.md2') else 0
        if offsets is not None:
            offset = offsets[i]
        points.append((m.positions[0] + offset) @ basis)
        triangles.append(m.faces + start)
        start += len(m.positions[0])
        normals = normal_table()[m.normals[0]] @ basis
        material = np.full((*m.faces.shape, 1), i)
        attributes.append(np.concatenate([normals[m.faces], m.uvs, material], -1))
    coords = np.vstack(points)
    coords -= (coords.min(0)+coords.max(0))*.5
    coords[:, :2] = coords[:, :2]*(size*1.92/np.ptp(coords[:, :2], axis=0).max()) + size
    surface, visible = raster(coords, np.vstack(triangles), np.vstack(attributes), size*2, size*2)
    n = surface[visible, :3]
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), .001)
    key = np.maximum(0, n @ [-.46, -.58, .67])
    spec = np.maximum(0, n @ [-.27, -.33, .90])**24
    rim = np.maximum(0, n @ [.83, -.47, -.22])
    ids = np.rint(surface[visible, 5]).astype(int)
    uv = surface[visible, 3:5]

    def render(im, part=None):
        rgba = np.zeros((*visible.shape, 4), np.uint8)
        u, v = (uv*im.size).astype(int).T
        values = np.asarray(im)[v % im.height, u % im.width, :3]
        lit = (values*(.57+key*1.03+rim*1.12)[:, None] +
               spec[:, None]*[96, 110, 121] + rim[:, None]**4*[140, 176, 193])
        rgba[visible, :3] = np.clip(lit, 0, 255)
        rgba[visible, 3] = 255 if part is None else (ids == part)*255
        return Image.fromarray(rgba).resize((size, size), Image.Resampling.LANCZOS)
    return render


def font(size, style='Bold'):
    path = Path('/usr/share/fonts/truetype/liberation') / ('LiberationSansNarrow-'+style+'.ttf')
    return ImageFont.truetype(str(path if path.exists() else 'DejaVuSans-Bold.ttf'), size)


def title(draw, x, y, text, w, h, fill, slant=False):
    size = min(h, 180)
    while size > 16:
        f = font(size, 'BoldItalic' if slant else 'Bold')
        if draw.textlength(text, font=f) < w:
            break
        size -= 2
    draw.text((x, y), text, fill, font=f, anchor='lt', stroke_width=max(0, size//60))


def star(draw, x, y, r, color):
    points = []
    for i in range(10):
        a = i*math.pi/5
        radius = r if i % 2 == 0 else r*.43
        points.append((x+math.sin(a)*radius, y-math.cos(a)*radius))
    draw.polygon(points, fill=color)


def card(index=None, slot=None, series=1):
    """Printed backing for the counter and single-slot reveals."""
    name, rarity, *colors = SERIES[index or 0]
    if index is not None:
        series = 1 if index <= 8 else 2
    reward = index is not None and index > 14
    per_slot = 8 if series == 1 else 6
    accent = rgb(colors[-1]) if index is not None else rgb('ffca36' if series == 1 else '62ffdc')
    if index == 5:
        accent = rgb('ff72bb')
    y, x = np.ogrid[:832, :1280]
    dx, dy = (x-364), (y-398)
    radius = np.sqrt(dx**2+dy**2)
    strength = np.clip(1-radius/850, 0, 1)
    rays = np.cos(np.arctan2(dy, dx)*26)
    screen = ((x % 14-7)**2+(y % 14-7)**2 < 11)
    a = [.038, .073, .075] * np.full((832, 1280, 1), 255.)
    if series == 2:
        a += [10, -3, 26]
    a += (strength**1.7*(.53 + .075*(rays > 0)+.095*screen))[..., None]*accent
    a += np.random.default_rng(22).normal(0, 2.2, radius.shape)[..., None]
    page = texture(a)
    draw = ImageDraw.Draw(page)
    bright = tuple(np.uint8(accent))
    dark = (9, 25, 23)
    paper = (252, 246, 213)
    for r in [302, 310]:
        draw.ellipse((364-r, 397-r, 364+r, 397+r), outline=tuple(np.uint8(accent*.61)), width=3)
    for i in range(35):
        x = i*39
        draw.polygon([(x, 0), (x+22, 0), (x+13, 11), (x-9, 11)], bright)
    if index is not None:
        draw.ellipse((115, 731, 575, 799), fill=(8, 16, 19))
        draw.ellipse((115, 722, 575, 788), fill=tuple(np.uint8(accent*.35)), outline=bright, width=3)
    sx = 700
    for i in range(3):
        star(draw, sx+14+43*i, 100, 17, bright)
    title(draw, sx+150, 83, 'REWARD' if reward else f'SERIES {series:02d}', 250, 44, bright)
    draw.line((sx, 145, 1208, 145), fill=tuple(np.uint8(accent*.62)), width=3)
    if index is None:
        title(draw, sx-6, 184, 'BLIND', 515, 170, paper, True)
        title(draw, sx-6, 334, 'BAG', 516, 170, bright, True)
        title(draw, sx, 503, '1 RANDOM FINISH', 531, 57, paper)
        title(draw, sx, 562, f'{len(SLOTS)*per_slot} skins to collect', 548, 48, paper)
        title(draw, sx, 666, '25 SPRUES', 531, 84, bright, True)
    else:
        words = name.upper().split()
        for i, s in enumerate(words):
            title(draw, sx-5, 212+140*i if len(words) > 1 else 265, s, 518, 151, paper, True)
        draw.polygon([(sx+15, 504), (1196, 504), (1181, 591), (sx, 591)], bright)
        title(draw, sx+36, 524, rarity.upper(), 413, 58, dark, True)
        title(draw, sx, 652, SLOTS[slot]+' SKIN', 535, 49, paper)
        number = slot*per_slot + index - (8 if series == 2 else 0)
        caption = 'COLLECTION COMPLETE' if reward else f'NO.  {number:02d}  /  {len(SLOTS)*per_slot:02d}'
        title(draw, sx, 724, caption, 523, 40, bright)
    return page



SLOTS = ('SOLDIER', 'WEAPON', 'TANK', 'ZOMBIE', 'HELICOPTER', 'JEEP', 'PARACHUTE', 'MOUNTED M60')


def tile(portrait=None, index=0):
    """A blind tile or a lit specimen on its trading-card backing."""
    side = 160
    accent = rgb(SERIES[index][-1]) if index else rgb('658589')
    if index == 5:
        accent = rgb('ff72bb')
    y, x = np.ogrid[:side, :side]
    t = np.clip(1-np.hypot(x-80, y-98)/105, 0, 1)
    dots = ((x % 10-5)**2+(y % 10-5)**2 < 5)
    a = [16, 30, 34]+(.14+.42*t+.06*dots)[..., None]*accent*(1 if index else .39)
    icon = texture(a)
    draw = ImageDraw.Draw(icon)
    color = tuple(np.uint8(accent))
    draw.rectangle((0, 0, 159, 159), outline=color, width=4 if index else 3)
    if portrait:
        icon.paste(portrait, mask=portrait)
        draw.rectangle((0, 152, 159, 159), fill=color)
    else:
        draw.text((80, 81), '?', (174, 197, 193), font=font(135, 'BoldItalic'),
                  anchor='mm', stroke_width=2)
    return icon


def gallery_art(put):
    for series, accent in ((1, '#ffca36'), (2, '#62ffdc')):
        header = Image.new('RGB', (1280, 164), '#0b1c1f')
        d = ImageDraw.Draw(header)
        star(d, 82, 71, 46, accent)
        title(d, 150, 34, 'COLLECTION', 594, 99, '#fff5cf', True)
        title(d, 154, 119, f'S E R I E S   0 {series}', 395, 37, accent)
        put('pics/bags/header.png' if series == 1 else 'pics/bags/header2.png', header)
    put('pics/bags/locked.png', tile())
    check = Image.new('RGBA', (72, 72))
    d = ImageDraw.Draw(check)
    d.ellipse((2, 2, 69, 69), fill='#75f9af', outline='#0b201d', width=5)
    d.line([(17, 34), (31, 48), (54, 22)], fill='#082a22', width=10)
    put('pics/bags/check.png', check)
    for slot, label in enumerate(SLOTS):
        plate = Image.new('RGB', (260, 128), '#12282b')
        d = ImageDraw.Draw(plate)
        title(d, 12, 14, label, 231, 50, '#fff5cf', True)
        put('pics/bags/label%d.png' % slot, plate)


def series_seal():
    """An overprint registered to the original wrapper at four times HUD size."""
    seal = Image.new('RGBA', (548, 732))
    draw = ImageDraw.Draw(seal)
    mint, dark = '#62ffdc', '#101339'
    draw.polygon([(147, 625), (415, 625), (399, 672), (131, 672)], fill='#09493f')
    draw.polygon([(146, 622), (414, 622), (398, 669), (130, 669)], fill=mint)
    draw.polygon([(149, 625), (410, 625), (396, 666), (135, 666)], fill=dark)
    for x in (167, 377):
        star(draw, x, 646, 12, '#ffdc62')
    draw.text((272, 644), 'SERIES 02', mint, font=font(38, 'BoldItalic'), anchor='mm', stroke_width=1)
    return seal


def put(name, im):
    target = BASE / name
    target.parent.mkdir(parents=True, exist_ok=True)
    if name.endswith('.jpg'):
        im.save(target, 'JPEG', quality=94, subsampling=0)
    else:
        im.save(target, 'PNG', compress_level=6)


def counter_art():
    put('pics/bags/pack.jpg', card())
    put('pics/bags/pack2.jpg', card(series=2))
    put('pics/bags/foil2.png', series_seal())
    gallery_art(put)
    for slot in range(len(SLOTS)):
        for i in range(1, len(SERIES)):
            put(f'pics/bags/card{slot}_{i}.jpg', card(i, slot))


def gallery_item(slot, index, portrait):
    if slot:
        put(f'pics/bags/item{slot}_{index}.png', portrait)
    if slot in (0, 3):
        # A close-up of the head and upper uniform reads better in a small square.
        l, t, r, b = portrait.getbbox()
        w = (b-t)*.57
        x = (r+l-w)/2
        portrait = portrait.crop((x, t-w*.03, x+w, t+w*.97))
    if slot == 1:
        portrait = portrait.rotate(31, resample=Image.Resampling.BICUBIC)
    thumb = portrait.resize((160, 160), Image.Resampling.LANCZOS)
    put(f'pics/bags/tile{slot}_{index}.png', tile(thumb, index))


def build():
    soldier = 'models/experimental/soldier/player.md2'
    held = 'players/soldier/w_machinegun.md2'
    tanks = ['models/monsters/plastic_tank/'+name+'.md2' for name in ('hull', 'turret')]
    render = studio([soldier, held], -46, 4)
    gun = studio([held], -78, 9)
    tank = studio(tanks, -47, 21)
    zombie = studio(['models/zombie/body.md2'], -26, 5)
    xyz = pigment_map()
    models = sorted((BASE/'players/soldier').glob('w*.md2'))

    counter_art()
    for i in range(len(SERIES)):
        key = 'bag%02d' % i
        if i:
            body = uniform(i, xyz)
            put('players/soldier/colors/body_'+key+'.png', body)
            for path in models:
                source = md2_skins(path)[0]
                paint = weapon(Image.open(BASE/source), source, i)
                put(variant_path(path.relative_to(BASE).as_posix(), key), paint)
                if path == BASE/held:
                    rifle = paint
        else:
            body = Image.open(BASE/'players/soldier/colors/body_green.png')
            rifle = Image.open(BASE/variant_path(held, 'green'))
        body_layer = render(body, 0)
        gun_layer = render(rifle, 1)
        put('pics/bags/body%d.png' % i, body_layer)
        put('pics/bags/gun%d.png' % i, gun_layer)
        if not i:
            stock_gun = gun_layer
            continue
        source = md2_skins(BASE/tanks[0])[0]
        armor = weapon(Image.open(BASE/source), source, i)
        for path in tanks:
            put(variant_path(path, key), armor)
        undead = infected(i)
        put('models/zombie/colors/plastic_'+key+'.png', undead)
        put('models/zombie/colors/appendages_'+key+'.png', appendages(i, undead))
        portraits = [Image.alpha_composite(body_layer, stock_gun), gun(rifle), tank(armor), zombie(undead)]
        for slot, portrait in enumerate(portraits):
            gallery_item(slot, i, portrait)
    for path in sorted((BASE/'models/weapons').glob('v_*/tris.md2')):
        view_paints(path, put)
    import accessories, armory, equipment, projectiles, style_art, vehicles
    for module in (vehicles, equipment, armory, projectiles, accessories, style_art):
        module.build()


if __name__ == '__main__':
    build()
