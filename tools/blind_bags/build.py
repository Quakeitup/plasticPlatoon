#!/usr/bin/env python3
"""Rebuild the shipped Series 01 skins and shop art from the stock UVs."""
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
]


def rgb(code):
    return np.array(ImageColor.getrgb('#' + code), np.float32)


def raster(coords, faces, attributes, w, h):
    """Barycentric bake. The same visibility pass serves all nine materials."""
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
    # Molded recesses and seams use the existing body generator's cavity channel.
    cavity = np.asarray(Image.open(BASE/'players/soldier/skin.png').convert('RGB')
                         .resize((512, 512)), np.float32)[:, :, 1]/141
    return texture(a * cavity[..., None] * .76)


def weapon(im, source, index):
    mask, _ = material_mask(im, source, 'player')
    a = np.array(im.convert('RGBA'))
    pigment = np.asarray(mask) != 0
    if not pigment.any():
        return im
    g = a[pigment, 1].astype(np.float32)
    base, shade, ink, _, gun, hi = map(rgb, SERIES[index][2:])
    k = np.clip(g/max(1, np.median(g)), 0, 2)
    y, x = np.nonzero(pigment)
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
            if not hand_grenade:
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
    base, shade, ink, _, _, hi = map(rgb, SERIES[index][2:])
    for name, target in [('Drill', base), ('Webbing', shade), ('Gaiter', shade), ('Pocket', ink)]:
        tile = PALETTE.index(name)
        y, x = divmod(tile, 4)
        material = atlas[64*y:64*y+64, 64*x:64*x+64]
        v, u = np.mgrid[-1:1:64j, -1:1:64j]
        k = finish(name, u, v)
        tint = k[..., None]*target*.80
        if name == 'Drill':
            v, u = np.indices(k.shape)
            stripe = (v + u*.4 + 4*np.sin(u*.22)) % 28 < (8 if index == 3 else 3)
            tint[stripe] = (hi if index in (6, 7, 8) else shade)*k[stripe, None]
        material[:] = np.clip(tint, 0, 255)
    return Image.fromarray(atlas)


def studio(paths, angle, tilt, size=720):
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


def card(index=None, slot=None):
    """Printed backing for the counter and single-slot reveals."""
    name, rarity, *colors = SERIES[index or 0]
    accent = rgb(colors[-1]) if index is not None else rgb('ffca36')
    if index == 5:
        accent = rgb('ff72bb')
    y, x = np.ogrid[:832, :1280]
    dx, dy = (x-364), (y-398)
    radius = np.sqrt(dx**2+dy**2)
    strength = np.clip(1-radius/850, 0, 1)
    rays = np.cos(np.arctan2(dy, dx)*26)
    screen = ((x % 14-7)**2+(y % 14-7)**2 < 11)
    a = [.038, .073, .075] * np.full((832, 1280, 1), 255.)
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
    title(draw, sx+150, 83, 'SERIES 01', 250, 44, bright)
    draw.line((sx, 145, 1208, 145), fill=tuple(np.uint8(accent*.62)), width=3)
    if index is None:
        title(draw, sx-6, 184, 'BLIND', 515, 170, paper, True)
        title(draw, sx-6, 334, 'BAG', 516, 170, bright, True)
        title(draw, sx, 503, '1 RANDOM FINISH', 531, 57, paper)
        title(draw, sx, 562, '32 skins to collect', 548, 48, paper)
        title(draw, sx, 666, '25 SPRUES', 531, 84, bright, True)
    else:
        words = name.upper().split()
        for i, s in enumerate(words):
            title(draw, sx-5, 212+140*i if len(words) > 1 else 265, s, 518, 151, paper, True)
        draw.polygon([(sx+15, 504), (1196, 504), (1181, 591), (sx, 591)], bright)
        title(draw, sx+36, 524, rarity.upper(), 413, 58, dark, True)
        title(draw, sx, 652, SLOTS[slot]+' SKIN', 535, 49, paper)
        title(draw, sx, 724, 'NO.  %02d  /  32' % (slot*8+index), 523, 40, bright)
    return page



SLOTS = ('SOLDIER', 'WEAPON', 'TANK', 'ZOMBIE')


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
    header = Image.new('RGB', (1280, 164), '#0b1c1f')
    d = ImageDraw.Draw(header)
    star(d, 82, 71, 46, '#ffca36')
    title(d, 150, 34, 'COLLECTION', 594, 99, '#fff5cf', True)
    title(d, 154, 119, 'S E R I E S   0 1', 395, 37, '#ffca36')
    put('pics/bags/header.png', header)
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

    def put(name, im):
        target = BASE / name
        target.parent.mkdir(parents=True, exist_ok=True)
        if name.endswith('.jpg'):
            im.save(target, 'JPEG', quality=94, subsampling=0)
        else:
            im.save(target, 'PNG', compress_level=6)

    put('pics/bags/pack.jpg', card())
    gallery_art(put)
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
        portraits = [Image.alpha_composite(body_layer, stock_gun), gun(rifle), tank(armor), zombie(undead)]
        for slot, portrait in enumerate(portraits):
            put(f'pics/bags/card{slot}_{i}.jpg', card(i, slot))
            if slot:
                put(f'pics/bags/item{slot}_{i}.png', portrait)
            if slot in (0, 3):
                # A close-up of the head and upper uniform reads better in a small square.
                l, t, r, b = portrait.getbbox()
                w = (b-t)*.57
                x = (r+l-w)/2
                portrait = portrait.crop((x, t-w*.03, x+w, t+w*.97))
            if slot == 1:
                portrait = portrait.rotate(31, resample=Image.Resampling.BICUBIC)
            thumb = portrait.resize((160, 160), Image.Resampling.LANCZOS)
            put(f'pics/bags/tile{slot}_{i}.png', tile(thumb, i))
    for path in sorted((BASE/'models/weapons').glob('v_*/tris.md2')):
        view_paints(path, put)


if __name__ == '__main__':
    build()
