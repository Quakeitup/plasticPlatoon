#!/usr/bin/env python3
"""Rebuild the parachute and mounted M60 skins and collection art."""
import numpy as np
from PIL import Image, ImageOps

from build import BASE, SERIES, material_mask, md2_skins, pattern, rgb, studio, texture, tile, variant_path
from ammo_geometry import REGIONS
from build_parachute import COLORS, MODEL as CANOPY, SKIN as CANVAS
from build_proximity_mine import skin
from m16_finish import TILES


M60 = 'models/weapons/g_chain/tris.md2'
STAND = 'models/objects/field_stand/tris.md2'


def canopy(index):
    """The stock canopy has two alternating gores, a lining and suspension lines.

    Each gore repeats a single UV triangle five times. Borders measured from
    the three edges meet cleanly even where adjacent faces reverse winding.
    """
    base, dark, ink, _, gun, light = map(rgb, SERIES[index][2:])
    alt = [None, ink, gun, base, rgb('85aac5'), gun, dark, dark, light][index] if index < 9 else ink
    y, x = np.indices((256, 256))
    panel = x // 64
    u, v = (x % 64 - 32)/26., (y - 6)/240.
    edge = np.minimum(v, (1-v-abs(u))*.5)
    lining = dark*.55 + base*.45
    cords = (dark+base)*.5
    paint = np.array([base, alt, lining, cords])[panel]
    if index == 1:
        dunes = np.cos(6*u + 5*v) + np.sin(9*v - 3*u)
        paint[dunes > 1.25] = dark
        paint[dunes < -1] = base
    elif index == 2:
        wave = v + .095*np.sin(7*u) + .055*np.sin(14*u)
        paint[wave < .24] = dark
        paint[(wave > .24) & (wave < .33)] = ink
    elif index == 3:
        stripe = (u + .45*v + .11*np.sin(11*v)) % .67
        paint[stripe < .19 + .10*np.sin(8*v)] = dark
        paint[stripe > .60] = ink
    elif index == 4:
        paint[(edge > .10) & (panel != 2)] = ink
        paint[edge < .028] = dark
    elif index == 5:
        paint[edge < .045] = light
        paint[(u*u + (v-.33)**2) < .026] = ink
    elif index == 6:
        paint[edge < .026] = light
        paint[(edge > .115) & (edge < .19)] = ink
    elif index == 7:
        paint[(edge > .035) & (edge < .071)] = ink
        paint[edge > .24] = light
    elif index == 8:
        paint *= (.86 + .25*np.cos(6*u + 5*v))[..., None]
        paint[edge < .042] = dark
        paint[(edge > .06) & (edge < .088)] = ink
    else:
        paint = pattern(index, x % 64, v*84)
        paint[panel == 1] *= .83
        paint[edge < .024] = dark
        paint[(edge > .024) & (edge < .047)] = ink

    paint[panel == 2] *= .78
    paint[panel == 3] = cords
    paint[(panel == 3) & (v > .66)] = light
    # Keep the weave of the original canvas on all four swatches.
    grain = np.asarray(Image.open(BASE/CANVAS), np.float32)[:, :, 1] - np.array(COLORS)[panel, 1]
    return texture(paint*.71 + grain[..., None])


def tripod(index):
    base, dark, ink, _, gun, light = map(rgb, SERIES[index][2:])
    colors = {'plastic': base*.67, 'dark': dark*.57, 'edge': ink*.74, 'band': light*.84}
    image = skin({part: tuple(np.uint8(color)) for part, color in colors.items()})
    # The three legs share one lengthwise UV strip. Stripe the lower cuffs,
    # keeping the original molded highlights on the shafts and feet.
    x, y, right, bottom = REGIONS['plastic']
    pixels = np.array(image)
    legs = pixels[y:bottom, x:right]
    if index >= 9:
        v, u = np.indices(legs.shape[:2])
        legs[:] = np.clip(pattern(index, u, v)*.74, 0, 255)
    legs[6:18] = dark*.72
    legs[8:12] = (gun if index == 5 else light)*.86
    legs[14:16] = ink*.85
    return Image.fromarray(pixels)


def machinegun(index):
    """Paint broad surfaces while retaining vents, rivets and raised stars."""
    source = md2_skins(BASE/M60)[0]
    stock = Image.open(BASE/source).convert('RGB')
    mask, _ = material_mask(stock, source, 'player')
    level = np.asarray(stock, np.float32)[:, :, 1]
    base, dark, ink, _, gun, light = map(rgb, SERIES[index][2:])
    paint = np.broadcast_to(base, (*level.shape, 3)).copy()
    for name in ('Stock', 'Handguard', 'Upper', 'Lower', 'Handle', 'Magazine', 'Tip'):
        x, y, w, h = TILES[name]
        v, u = np.indices((h, w))
        paint[y:y+h, x:x+w] = pattern(index, u*.78, v*.78)
    # The shared M16 atlas calls the feed belt 'Dial'. Highlight the links,
    # barrel ridges and stamped badges independently of the printed patterns.
    x, y, w, h = TILES['Dial']
    paint[y:y+h, x:x+w] = gun
    paint[level < 31] = dark
    paint[level >= 70] = ink
    paint[level >= 86] = light
    relief = np.minimum(level/52, 1.28)**1.2
    return Image.composite(texture(paint*(.76*relief)[..., None]), stock, mask)


def build():
    chute = studio([CANOPY.as_posix()], -76, 18)
    # CL_AddMount positions both parts at the same origin at zero pitch.
    mount = studio([STAND, M60], -123, 21)
    gallery = BASE/'pics/bags'
    gallery.mkdir(parents=True, exist_ok=True)
    for index in range(1, len(SERIES)):
        silk, legs, gun = canopy(index), tripod(index), machinegun(index)
        for model, atlas in ((CANOPY, silk), (STAND, legs), (M60, gun)):
            path = BASE/variant_path(str(model), f'bag{index:02d}')
            path.parent.mkdir(parents=True, exist_ok=True)
            atlas.save(path)
        mounted = Image.alpha_composite(mount(legs, 0), mount(gun, 1))
        for slot, portrait in ((6, chute(silk)), (7, mounted)):
            portrait.save(gallery/f'item{slot}_{index}.png')
            thumb = ImageOps.expand(portrait.resize((148, 148), Image.Resampling.LANCZOS), 6)
            tile(thumb, index).save(gallery/f'tile{slot}_{index}.png')


if __name__ == '__main__':
    build()
