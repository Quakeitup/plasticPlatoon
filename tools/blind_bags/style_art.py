#!/usr/bin/env python3
"""Draw the Style Locker medals, badges and effect icons at menu and HUD scales."""
import math
from pathlib import Path
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parents[2] / 'baseq2/pics/bags'
PAPER = '#fffae3'
BRASS = '#ffca36'
MINT = '#62ffdc'
INK = '#0c222b'


def icon(key):
    image = Image.new('RGBA', (256, 256))
    d = ImageDraw.Draw(image)

    def star(x, y, radius, fill, points=5, ratio=.47):
        edges = []
        for i in range(2 * points):
            a = i*math.pi/points
            r = radius * (ratio if i % 2 else 1)
            edges.append((x + math.sin(a) * r, y - math.cos(a) * r))
        d.polygon(edges, fill)

    def disk(x, y, r, fill):
        d.ellipse((x-r, y-r, x+r, y+r), fill)

    if key == 3:
        for x, y, color in [(161, 62, '#548aff'), (225, 62, MINT), (220, 129, BRASS)]:
            d.polygon([(x-158, y+102), (x-8, y-13), (x+9, y+12)], color)
            disk(x, y, 15, color)
            d.line([(x-61, y+41), (x, y)], PAPER, 7)
            disk(x, y, 8, PAPER)
        star(222, 57, 31, PAPER, 4, .22)
    if key == 4:
        for i in range(15):
            a = i*math.pi*2/15
            x, y = math.cos(a), math.sin(a)
            length = 110 if i % 3 else 92
            d.line((128+67*x, 128+67*y, 128+x*length, 128+y*length), [MINT, BRASS, '#fb6077'][i % 3], 8)
        star(128, 128, 97, '#fb4941', 8)
        star(128, 128, 79, BRASS)
        star(128, 128, 53, PAPER)
    if key == 5:
        for x, y, r in [(75, 154, 56), (137, 172, 47), (165, 125, 42), (208, 87, 21), (226, 56, 12)]:
            for k, color in [(1, '#4054bc'), (.85, '#25afe4'), (.63, MINT), (.38, PAPER)]:
                disk(x + r*(1-k)*.92, y-r*(1-k)*.58, r*k, color)
        star(82, 63, 40, BRASS, 4, .3)
        star(196, 203, 23, PAPER, 4, .27)
    if key in (6, 7):
        metal = BRASS if key == 7 else MINT
        dark = '#9c581d' if key == 7 else '#4366b6'
        for side in (-1, 1):
            for i in range(3):
                p = [(128+side*x, y+i*28) for x, y in [(38, 90), (124-12*i, 60), (103-12*i, 95), (38, 116)]]
                d.polygon([(x, y+5) for x, y in p], dark)
                d.polygon(p, metal)
                d.line(p[:2], PAPER, 3)
        for size, color in [(1, dark), (.96, metal), (.84, INK)]:
            d.polygon([(128+size*x, 130+size*y) for x, y in
                       [(0,-89), (69,-52), (62,36), (0,98), (-62,36), (-69,-52)]], color)
        for i, color in enumerate([metal, PAPER]):
            y = 142+i*15
            d.line([(89,y), (128,y+25), (167,y)], color, 7)
        if key == 6:
            for x, color in enumerate(['#7767ff', '#f352ce', '#54f3ff']):
                star(122+x*6, 109, 49, color)
        else:
            star(128, 109, 53, BRASS)
        star(128, 109, 31, PAPER)
        for x in (91, 128, 165):
            star(x, 28 if x == 128 else 43, 17 if x == 128 else 12, metal)
    return image


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    for key in range(3, 8):
        image = icon(key)
        image.save(OUT / f'style{key}.png')
        if key >= 6:
            image.resize((64, 64), Image.Resampling.LANCZOS).save(OUT / f'badge{key}.png')


if __name__ == '__main__':
    build()
