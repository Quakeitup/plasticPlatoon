#!/usr/bin/env python3
"""Bake the three launcher projectiles. Armory handles thrown grenades and mines."""
import numpy as np
from PIL import Image

from build import BASE, SERIES, md2_skins, put, variant_path, weapon
from ammo_geometry import REGIONS
from field_finish import RECT


def casing(name, stock):
    """Limit weapon paint to the casing, keeping nearby metal and text intact."""
    mask = np.zeros((stock.height, stock.width), dtype=np.uint8)
    if name == 'mortar':
        # The M8 flight model shares the pickup's atlas. Only the olive and
        # sage colors on the forward panel are paint, leaving fins and stencils.
        x, y, w, h = RECT['front']
        r, g, b = np.asarray(stock, dtype=int)[y:y+h, x:x+w].transpose(2, 0, 1)
        mask[y:y+h, x:x+w] = ((g > r + 12) & (g > 1.6*b)) * 255
    else:
        for part in ('plastic', 'edge', 'band'):
            x, y, right, bottom = REGIONS[part]
            mask[y:bottom, x:right] = 255
        if name == 'grenade':
            # The GL round maps its first two loft segments to the first
            # half of the brass tile. Paint a sleeve above the brass rim.
            x, y, right, bottom = REGIONS['brass']
            mask[y:bottom, x+14:x+28] = 255
    return Image.fromarray(mask)


def build():
    for name in ('rocket', 'grenade', 'mortar'):
        model = f'models/objects/{name}/tris.md2'
        source = md2_skins(BASE / model)[0]
        stock = Image.open(BASE / source).convert('RGB')
        mask = casing(name, stock)
        for index in range(1, len(SERIES)):
            paint = weapon(stock, source, index, mask=mask)
            put(variant_path(model, f'bag{index:02d}'), paint)


if __name__ == '__main__':
    build()
