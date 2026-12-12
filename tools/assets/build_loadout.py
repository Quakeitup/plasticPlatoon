#!/usr/bin/env python3
"""Pack deathmatch artwork and build the toy props and sound cues."""

import argparse
from io import BytesIO
import math
from pathlib import Path
import struct
import wave

from PIL import Image

from ammo_geometry import turned
from build_proximity_mine import image_bytes, model_bytes, skin
from m16_geometry import Mesh


BASE = Path(__file__).resolve().parents[2] / 'baseq2'

SOURCE = Path(__file__).resolve().parent / 'sources' / 'quartermaster'
# The second sheet's horizontal divide sits 40 pixels above the midpoint.
# List each sheet's four sprites in reading order.
SHEETS = (
    ('perks-1', 627, 'perk_magnet perk_spree perk_boots perk_salvage'),
    ('perks-2', 587, 'perk_parachute perk_strapped perk_grenadier perk_hook'),
    ('perks-ultimates', 627, 'perk_pistols perk_crackshot ult_resupply ult_medic'),
    ('ultimates-1', 627, 'ult_speed ult_mounted ult_shell ult_shockwave'),
    ('ultimates-2', 627, 'ult_surge ult_air ult_tank ult_heli'),
)


def loadout_art():
    """Pack the Quartermaster portraits and small menu/HUD thumbnails."""
    for sheet, divider, names in SHEETS:
        with Image.open(SOURCE / f'{sheet}.png') as atlas:
            if atlas.size != (1254, 1254):
                raise ValueError(f'Check quadrant bounds for {sheet}')
            for index, name in enumerate(names.split()):
                # Square tiles centered within each column. Keep the bottom
                # pair at full width, even on the sheet with a shorter top row.
                side = divider if index < 2 else atlas.width // 2
                x = index % 2 * (atlas.width // 2) + (atlas.width // 2 - side) // 2
                y = 0 if index < 2 else divider
                tile = atlas.crop((x, y, x + side, y + side)).convert('RGB')
                portrait = tile.resize((384, 384), Image.Resampling.LANCZOS)
                icon = tile.resize((32, 32), Image.Resampling.LANCZOS)
                yield f'pics/pp_qm_{name}.jpg', image_bytes(portrait, 'JPEG', quality=90)
                yield f'pics/pp_{name}.png', image_bytes(icon, 'PNG')


def ready_sound():
    """A short rising major arpeggio with a soft bell-like decay."""
    data = BytesIO()
    with wave.open(data, 'wb') as output:
        output.setparams((1, 2, 22050, 0, 'NONE', ''))
        samples = []
        for frame in range(16538):
            sample = 0
            for n, frequency in enumerate((659.25, 830.61, 987.77, 1318.51)):
                t = frame / 22050 - n * .082
                if t >= 0:
                    phase = math.tau * t * frequency
                    sample += (math.sin(phase) + .18 * math.sin(phase * 2)) * min(1, t * 250) * math.exp(-10*t)
            samples.append(round(sample * 11600 * min(1, (16537-frame) / 1100)))
        output.writeframes(struct.pack(f'<{len(samples)}h', *samples))
    return data.getvalue()


def shockwave_sound():
    """An elastic downward pitch bend with a short hollow thump."""
    data = BytesIO()
    with wave.open(data, 'wb') as output:
        output.setparams((1, 2, 22050, 0, 'NONE', ''))
        samples = []
        for frame in range(12128):
            t = frame / 22050
            bend = math.tau * (70*t + 23 * (1 - math.exp(-17*t)))
            tone = math.sin(bend) + .35 * math.sin(2.04*bend) + .15 * math.sin(3.92*bend)
            envelope = min(1, t * 500, (12127-frame) / 600) * math.exp(-7*t)
            samples.append(round(tone * envelope * 19400))
        output.writeframes(struct.pack(f'<{len(samples)}h', *samples))
    return data.getvalue()


def build():
    # The world pickup shares this origin. Its underside is at z=15 and
    # the floor of the deployment hull is at z=-15.
    stand = Mesh()
    turned(stand, 'swivel', [(0, 3.2), (3, 5.4), (6, 5.4), (7, 3.5), (13, 3.5),
           (14, 5), (16, 5)], 10, 'dark', ['dark', 'band', 'plastic', 'dark', 'plastic', 'edge'])
    for index, (x, y) in enumerate(((-14, 0), (10, 12), (10, -12))):
        stand.limb(f'leg{index}', (0, 0, 4), (x, y, -13), 2.6, 1.7, 'plastic', 6)
        turned(stand, f'foot{index}', [(-15, 3), (-13, 3), (-11, 2)], 6, 'dark',
               ['dark', 'edge'], center=(x, y))
    tripod = 'models/objects/field_stand'
    green = {'plastic': (68, 119, 71), 'dark': (27, 54, 39), 'edge': (142, 176, 87),
             'band': (255, 187, 52)}

    toy = Mesh()
    turned(toy, 'striped candy shell', [(0, 4), (1, 5), (3, 5), (5, 5), (13, 5),
           (15, 5), (17, 5), (18, 4)], 10, 'dark',
           ['dark', 'plastic', 'band', 'plastic', 'band', 'plastic', 'dark'])
    toy.limb('spark', (0, 0, 18), (3, 0, 23), 1, 1, 'band', 5)
    turned(toy, 'glow', [(21, 1), (23, 3), (25, 1)], 6, 'brass', center=(3, 0))
    folder = 'models/objects/firecracker'
    colors = {'plastic': (226, 48, 37), 'band': (248, 224, 149), 'dark': (114, 29, 26),
              'brass': (255, 173, 12)}
    assets = {
        f'{tripod}/tris.md2': model_bytes(stand.finish('field_stand'), [f'{tripod}/skin.png']),
        f'{tripod}/skin.png': image_bytes(skin(green), 'PNG'),
        f'{folder}/tris.md2': model_bytes(toy.finish('firecracker'), [f'{folder}/skin.png']),
        f'{folder}/skin.png': image_bytes(skin(colors), 'PNG'),
        'sound/misc/ultimate_ready.wav': ready_sound(),
        'sound/misc/shockwave.wav': shockwave_sound(),
    }
    assets.update(loadout_art())
    return assets


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify', action='store_true')
    args = parser.parse_args()
    for name, data in build().items():
        path = BASE / name
        if args.verify:
            if path.read_bytes() != data:
                raise SystemExit(f'Stale asset: {name}')
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
