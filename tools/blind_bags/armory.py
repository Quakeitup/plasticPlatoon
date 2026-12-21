#!/usr/bin/env python3
"""Bake the armory portraits and swatches from the playable weapon skins."""
import numpy as np
from PIL import Image, ImageOps

if __package__:
    from . import build as skins
else:
    import build as skins

from build_color_variants import tile_mask


# Stable index in the weapon customization menu. Use the soldier attachments
# without first-person arms, including the fuel tank on the flamethrower.
WEAPONS = (
    'blaster', 'machinegun', 'smg', 'shotgun', 'sshotgun', 'thunderhead',
    'chaingun', 'railgun', 'glauncher', 'rlauncher', 'hyperblaster', 'bfg',
    'knife', 'grenade', 'mine', 'hook',
)

PROPS = {
    'grenade': 'models/vr/grenade.md2',
    'mine': 'models/objects/prox_mine/tris.md2',
    'hook': 'models/objects/grapple/hook.md2',
}

# Azimuth, elevation, and rotation on the card. Frame unusual silhouettes
# separately so the pack, blade, bipod and grenade lever stay recognizable.
ANGLES = {
    'blaster': (-64, 12, 23),
    'hyperblaster': (-69, 9, 27),
    'bfg': (-57, 18, 27),
    'knife': (-71, 7, 9),
    'grenade': (-75, 15, -18),
    'mine': (-48, 0, 78),
    'hook': (-123, 38, 22),
}


def bake_props():
    # These models share ammo_geometry.REGIONS. The first three tiles are
    # molded plastic, shadows and edges, including the hook's olive plastic.
    # Preserve the amber bands and the detector in both states of the mine.
    for model in (*PROPS.values(), 'models/objects/grenade2/tris.md2'):
        for state, source in enumerate(skins.md2_skins(skins.BASE / model)):
            with Image.open(skins.BASE / source) as original:
                mask = tile_mask(original.size, {0, 1, 2})
                for finish in range(1, len(skins.SERIES)):
                    atlas = skins.weapon(original, source, finish, mask)
                    target = skins.BASE / skins.variant_path(model, f'bag{finish:02d}', state)
                    target.parent.mkdir(parents=True, exist_ok=True)
                    atlas.save(target, compress_level=7)

    # Color the three strands individually, leaving the grapple tips alone.
    rope = 'models/objects/grapple/rope.md2'
    source = skins.md2_skins(skins.BASE / rope)[0]
    with Image.open(skins.BASE / source) as cord:
        strands = tile_mask(cord.size, {0, 2, 3})
        for finish in range(1, len(skins.SERIES)):
            paint = skins.weapon(cord, source, finish, strands)
            skins.put(skins.variant_path(rope, f'bag{finish:02d}'), paint)


def firecrackers():
    """Print only the paper roll and casing. The fuse, sparks and star badge
    use the original prop artwork even on the brightest finishes.
    """
    model = 'models/objects/firecracker/tris.md2'
    source = skins.md2_skins(skins.BASE / model)[0]
    stock = Image.open(skins.BASE / source).convert('RGB')
    y, x = np.indices((stock.height, stock.width))
    # perk_props.firecracker packs four label repeats into the first 40 pixels.
    label = (y >= 68) & (y <= 144) & (np.hypot(x-28, y-106) > 17.5)
    label &= np.asarray(stock)[..., 1] == 24
    mask = label | (np.asarray(tile_mask(stock.size, {0, 2})) != 0)
    level = np.asarray(stock)[mask, 0]/151
    for finish in range(1, len(skins.SERIES)):
        paper = np.array(stock)
        paint = skins.pattern(finish, x[mask], y[mask])
        paper[mask] = np.clip(paint*level[:, None], 0, 255)
        skins.put(skins.variant_path(model, f'bag{finish:02d}'), Image.fromarray(paper))


def build():
    bake_props()
    firecrackers()
    out = skins.BASE / 'pics/bags/armory'
    out.mkdir(parents=True, exist_ok=True)
    for index, name in enumerate(WEAPONS):
        model = PROPS.get(name, f'players/soldier/w_{name}.md2')
        angle, tilt, roll = ANGLES.get(name, (-52, 14, 41))
        render = skins.studio([model], angle, tilt, size=560)
        for finish in range(len(skins.SERIES)):
            color = f'bag{finish:02d}' if finish else 'green'
            atlas = skins.variant_path(model, color)
            if name in PROPS and not finish:
                atlas = skins.md2_skins(skins.BASE / model)[0]
            with Image.open(skins.BASE / atlas) as paint:
                portrait = render(paint.convert('RGB'))
            rotated = portrait.rotate(roll, resample=Image.Resampling.BICUBIC, expand=True)
            fitted = ImageOps.pad(rotated.crop(rotated.getbbox()), (412, 412), Image.Resampling.LANCZOS)
            preview = ImageOps.expand(fitted, 18)
            filename = f'{index}_{finish}.png'
            preview.save(out / filename, compress_level=7)
            if finish:
                icon = preview.resize((160, 160), Image.Resampling.LANCZOS)
                skins.tile(icon, finish).save(out / ('t' + filename), compress_level=7)


if __name__ == '__main__':
    build()
