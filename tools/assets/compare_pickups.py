"""Compose the two pickup comparison sheets from render_pickups.py output."""

import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(__file__).resolve().parents[2] / 'build/pickup-review'
SHADE = '#122423'
PANEL = '#223937'
WHITE = '#f9f6df'
GOLD = '#ffcb62'
MINT = '#bdd5ce'


def font(size, mono=False):
    name = 'UbuntuMono-B' if mono else 'Ubuntu-B'
    return ImageFont.truetype(f'/usr/share/fonts/truetype/ubuntu/{name}.ttf', size)


def page(src, stats, start, stop, title, note, output):
    w, h = src.width // 4, src.height // (len(stats)//2)
    rows = (stop-start)//2
    step = h+87
    image = Image.new('RGBA', (src.width+96, rows*step+214), SHADE)
    d = ImageDraw.Draw(image)
    d.text((40, 28), 'PLASTIC PLATOON    /    PICKUP MODELS', GOLD, font(24, True))
    d.text((40, 55), title, WHITE, font(54))
    d.text((image.width-40, 93), 'BEFORE   /   AFTER', MINT, font(27, True), anchor='rs')
    for i in range(start, stop):
        label, old, new = stats[i]
        x, y = 36 + i%2*(2*w+24), 134+(i-start)//2*step
        d.rounded_rectangle((x, y, x+w*2-1, y+step-19), 16, PANEL)
        d.text((x+20, y+11), label, WHITE, font(26))
        counts = f'{old}  to  {new} triangles'
        d.text((x+2*w-20, y+15), counts, MINT, font(20, True), anchor='rt')
        d.line((x+w, y+50, x+w, y+h+38), '#39534d', width=2)
        for col in (0, 1):
            u = w * (2*(i%2)+col)
            v = h * (i//2)
            piece = src.crop((u, v, u+w, v+h))
            left, top, right, bottom = piece.getchannel('A').getbbox()
            assert min(left, top, w-right, h-bottom) > 4, label
            a = x+col*w
            shadow = Image.new('RGBA', piece.size, (0, 8, 10))
            shadow.putalpha(piece.getchannel('A').filter(ImageFilter.GaussianBlur(10)).point(lambda k: k*.52))
            image.alpha_composite(shadow, (a+2, y+48))
            image.alpha_composite(piece, (a, y+36))
            footer = ('BEFORE' if i != 1 else 'BEFORE   /   SHARED GL MODEL', 'AFTER')[col]
            d.text((a+w//2, y+h+46), footer, GOLD if col else MINT, font(19, True), anchor='mm')
    d.text((40, image.height-49), note, MINT, font(22), anchor='lm')
    image.convert('RGB').save(OUT / output)


if __name__ == '__main__':
    with Image.open(OUT / 'sheet.png') as source:
        counts = json.loads((OUT / 'counts.json').read_text())
        page(source, counts, 0, 10, 'Ammunition',
             'Game meshes in studio lighting. The mortar pair is framed individually to show the new fins and markings.',
             'ammunition.png')
        page(source, counts, 10, 22, 'Armor, health & supplies',
             'Game meshes in studio lighting. Each pair uses the same camera angle and scale.',
             'equipment.png')
