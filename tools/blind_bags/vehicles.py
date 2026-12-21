#!/usr/bin/env python3
"""Bake vehicle finishes and render their collection portraits.

Run python3 tools/blind_bags/vehicles.py after rebuilding the stock jeep,
helicopter or cockpit. The existing MD2s, UVs and base paint remain intact.
"""
import numpy as np
from PIL import Image, ImageFilter

from build import BASE, SERIES, material_mask, pattern, rgb, studio, tile
from build_color_variants import HELICOPTER_DIRECTORY, HELICOPTER_MODELS, HELICOPTER_SOURCE
from build_helicopter import MAIN_PIVOT, TAIL_PIVOT
import build_jeep as jeep
from cockpit_finish import RECT


def gunship(index):
    # Both rotors share the same atlas. Preserve the signal bands on the
    # blades, cockpit glass, lamps, engine intakes, H-17 stencils and badges.
    source = Image.open(BASE/HELICOPTER_SOURCE).convert('RGB')
    paint = np.asarray(material_mask(source, HELICOPTER_SOURCE, 'pilot')[0]) != 0
    pixels = np.array(source)
    y, x = np.nonzero(paint)
    # The thin fuselage trim uses four 16-pixel strips in the first tile.
    u = np.where((x < 64) & (y < 64), (x % 16 - 4)*5, x % 64)
    values = pattern(index, u, y % 64)
    level = pixels[paint, 0] / 217.
    pixels[paint] = np.clip(values * level[:, None], 0, 255)
    return Image.fromarray(pixels)


def truck(index):
    # Comparing the stock palettes identifies only the colorable areas,
    # including hub rings, grille trim and fenders, down to individual texels.
    skins = BASE/jeep.DIRECTORY/'colors'
    red = np.asarray(Image.open(skins/'tris_red.png'))
    green = np.asarray(Image.open(skins/'tris_green.png'))
    paint = (red != green).any(axis=-1)
    pixels = np.array(Image.open(BASE/jeep.SKIN).convert('RGB'))
    y, x = np.nonzero(paint)
    size = jeep.TILE_SIZE
    values = pattern(index, x % size, y % size)
    # Leave a solid color on the narrow tubing and hubs and a contrasting
    # keyline around the unpainted hood star so it survives at tile scale.
    panels = x // size + 4 * (y // size)
    values[np.isin(panels, (jeep.EDGE, jeep.HUB))] = rgb(SERIES[index][2])
    border = Image.fromarray(paint.astype('uint8')).filter(ImageFilter.MinFilter(5))
    values[(panels == jeep.HOOD) & (np.asarray(border)[y, x] == 0)] = rgb(SERIES[index][3])
    level = pixels[paint, 0] / 200.
    pixels[paint] = np.clip(values * level[:, None], 0, 255)
    return Image.fromarray(pixels)


def cabin(index):
    # The fullbright cockpit should frame the view without outshining the
    # controls. Keep dials, needles, switches, seal strips and lights exact.
    pixels = np.array(Image.open(BASE/'models/vr/cockpit.png').convert('RGB'))
    for part in ('Mast', 'Plate', 'Door', 'beam', 'field', 'sage', 'rim', 'slate'):
        x, y, w, h = RECT[part]
        panel = pixels[y:y+h, x:x+w]
        r, g, b = panel.astype(int).transpose(2, 0, 1)
        paint = (g > r+9) & (g > b+10)
        v, u = np.nonzero(paint)
        values = pattern(index, u, v)
        panel[paint] = np.clip(values * (g[paint, None] / 164.), 0, 255)
    return Image.fromarray(pixels)


def build():
    helicopter = studio(HELICOPTER_MODELS, 57, 14, offsets=[0, MAIN_PIVOT, TAIL_PIVOT])
    jeep_view = studio([jeep.MODEL], -49, 24)
    cockpit = BASE/'models/vr/colors'
    cockpit.mkdir(exist_ok=True)
    gallery = BASE/'pics/bags'
    gallery.mkdir(parents=True, exist_ok=True)
    for index in range(1, len(SERIES)):
        suffix = f'_bag{index:02d}.png'
        cabin(index).save(cockpit/('cockpit'+suffix))
        for slot, atlas, render, path in (
                (4, gunship(index), helicopter, HELICOPTER_DIRECTORY+'/colors/pilot'),
                (5, truck(index), jeep_view, jeep.DIRECTORY+'/colors/tris')):
            atlas.save(BASE/(path+suffix))
            portrait = render(atlas)
            portrait.save(gallery/f'item{slot}_{index}.png')
            thumb = portrait.resize((160, 160), Image.Resampling.LANCZOS)
            tile(thumb, index).save(gallery/f'tile{slot}_{index}.png')


if __name__ == '__main__':
    build()
