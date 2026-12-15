#!/usr/bin/env python3
"""Build provisional combat-feedback icons and sounds (src/client/cl_feedback.c).

Everything is drawn from geometry and synthesized from oscillators and a seeded
noise generator; no image, recording or game data is read. These are temporary
placeholders in the style of the other generated interface art, meant to be
replaced by authored artwork with the same names and sizes.

Outputs: baseq2/pics/fb/*.png (RGBA) and baseq2/sound/fb/*.wav (22050 Hz mono).
The authored damage indicator and low-health vignette are maintained separately.
--verify compares decoded pixels and samples, so a different zlib build cannot
fail it. Code and generated output: SPDX-License-Identifier: GPL-2.0-or-later.
"""
from __future__ import annotations

import argparse
import io
import math
from pathlib import Path
import struct
import sys
import wave
import zlib

ROOT = Path(__file__).resolve().parents[2]
RATE = 22050

WHITE = (250, 246, 236)
AMBER = (255, 184, 48)
RED = (232, 44, 30)
OUTLINE = (20, 18, 14)

# Player plastic colours: tools/assets/color-variants-manifest.json medians,
# brightened so a 24-pixel silhouette reads on any background.
PLAYER_COLORS = {
    'blue': (40, 70, 225), 'gray': (150, 150, 150), 'green': (60, 175, 50),
    'orange': (235, 120, 30), 'pink': (235, 90, 215), 'purple': (135, 60, 220),
    'red': (215, 40, 35), 'skin': (205, 170, 120), 'tan': (200, 175, 95),
    'white': (235, 235, 230),
}


# ---------------------------------------------------------------- drawing

class Canvas:
    """Float RGBA canvas; shapes are coverage functions sampled SxS per pixel."""

    def __init__(self, size, samples=3):
        self.size = size
        self.samples = samples
        self.pixels = [[0.0, 0.0, 0.0, 0.0] for _ in range(size * size)]

    def paint(self, inside, color, alpha=1.0, bounds=None):
        n = self.samples
        x0, y0, x1, y1 = bounds or (0, 0, self.size, self.size)
        x0, y0 = max(0, int(x0)), max(0, int(y0))
        x1, y1 = min(self.size, int(math.ceil(x1))), min(self.size, int(math.ceil(y1)))
        for y in range(y0, y1):
            for x in range(x0, x1):
                hits = 0
                for sy in range(n):
                    for sx in range(n):
                        if inside(x + (sx + .5) / n, y + (sy + .5) / n):
                            hits += 1
                if not hits:
                    continue
                a = alpha * hits / (n * n)
                p = self.pixels[y * self.size + x]
                out = a + p[3] * (1 - a)
                for c in range(3):
                    p[c] = (color[c] / 255 * a + p[c] * p[3] * (1 - a)) / out
                p[3] = out

    def rgba(self):
        data = bytearray()
        for p in self.pixels:
            data += bytes(max(0, min(255, round(v * 255))) for v in p)
        return bytes(data)


def segment(ax, ay, bx, by, width):
    dx, dy = bx - ax, by - ay
    length2 = dx * dx + dy * dy

    def inside(x, y):
        t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / length2))
        px, py = ax + t * dx - x, ay + t * dy - y
        return px * px + py * py <= (width / 2) ** 2
    return inside


def circle(cx, cy, r):
    return lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def ellipse(cx, cy, rx, ry):
    return lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1


def rect(x0, y0, x1, y1):
    return lambda x, y: x0 <= x <= x1 and y0 <= y <= y1


def union(*shapes):
    return lambda x, y: any(s(x, y) for s in shapes)


def grow(shape, amount):
    """Approximate outline: the shape sampled at 8 offsets around each point."""
    offsets = [(math.cos(a) * amount, math.sin(a) * amount)
               for a in (i * math.pi / 4 for i in range(8))]
    return lambda x, y: shape(x, y) or any(shape(x + ox, y + oy) for ox, oy in offsets)


def outlined(canvas, shape, color, width=1.2, alpha=1.0):
    canvas.paint(grow(shape, width), OUTLINE, alpha * .85)
    canvas.paint(shape, color, alpha)


def hit_marks(color, inner, outer, width):
    canvas = Canvas(32, 4)
    ticks = []
    for sx, sy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        d = math.sqrt(.5)
        ticks.append(segment(16 + sx * inner * d, 16 + sy * inner * d,
                             16 + sx * outer * d, 16 + sy * outer * d, width))
    outlined(canvas, union(*ticks), color, 1.0)
    return canvas


def soldier_shape():
    return union(
        circle(15, 6.5, 3.4),                       # head
        ellipse(15, 4.2, 4.6, 1.6),                 # helmet brim
        segment(15, 10, 14.5, 19, 6.2),             # torso
        segment(13.5, 18.5, 10.5, 28, 3.2),         # rear leg
        segment(16, 18.5, 19.5, 28, 3.2),           # front leg
        segment(16, 12, 22, 15, 2.6),               # arm
        segment(10, 11, 28, 15, 2.0),               # rifle
    )


def kill_icon(color):
    canvas = Canvas(32, 3)
    outlined(canvas, soldier_shape(), color, 1.3)
    cross = union(segment(7, 7, 25, 25, 2.0), segment(25, 7, 7, 25, 2.0))
    outlined(canvas, cross, WHITE, 1.0)
    return canvas


def monster_icon():
    canvas = Canvas(32, 3)
    body = union(ellipse(8, 17, 5, 4), ellipse(16, 17, 3.5, 3), ellipse(24.5, 16, 5.5, 4.5),
                 *[segment(14 + i * 2.5, 18, 10 + i * 5, 27, 1.4) for i in range(3)],
                 *[segment(14 + i * 2.5, 16, 11 + i * 5, 8, 1.4) for i in range(3)],
                 segment(28, 13, 31, 9, 1.2))
    outlined(canvas, body, (150, 140, 120), 1.2)
    cross = union(segment(7, 7, 25, 25, 2.0), segment(25, 7, 7, 25, 2.0))
    outlined(canvas, cross, WHITE, 1.0)
    return canvas


def spider_icon():
    canvas = Canvas(32, 3)
    legs = []
    for offset in (-1, 1):
        for root, joint, tip in ((11, 7, 4), (14, 12, 9), (18, 21, 23), (21, 25, 29)):
            legs.append(segment(root, 16, joint, 16 + 6 * offset, 1.7))
            legs.append(segment(joint, 16 + 6 * offset, tip, 16 + 10 * offset, 1.7))
    outlined(canvas, union(ellipse(12, 16, 6, 5.5), ellipse(20, 16, 4, 3.8), *legs),
             (150, 140, 120))
    cross = union(segment(7, 7, 25, 25, 2.0), segment(25, 7, 7, 25, 2.0))
    outlined(canvas, cross, WHITE, 1.0)
    return canvas


def generic_kill_icon():
    canvas = Canvas(32, 3)

    def ring(x, y):
        return 8 ** 2 <= (x - 16) ** 2 + (y - 16) ** 2 <= 11 ** 2

    outlined(canvas, ring, (150, 150, 150))
    cross = union(segment(10, 10, 22, 22, 2.2), segment(22, 10, 10, 22, 2.2))
    outlined(canvas, cross, WHITE, 1.0)
    return canvas


def sprue_icon():
    """A small model-kit sprue: amber frame, runners and round parts."""
    canvas = Canvas(24, 3)
    frame = union(rect(2, 3, 22, 5), rect(2, 19, 22, 21), rect(2, 3, 4, 21), rect(20, 3, 22, 21),
                  rect(11, 3, 13, 21), rect(2, 11, 22, 13))
    parts = union(circle(7.5, 8, 2.2), circle(16.5, 8, 2.2), circle(7.5, 16, 2.2), circle(16.5, 16, 2.2))
    outlined(canvas, union(frame, parts), AMBER, 1.0)
    return canvas


def streak_icon():
    canvas = Canvas(24, 3)
    ribbon = union(segment(8, 2, 11, 12, 3.4), segment(16, 2, 13, 12, 3.4))
    outlined(canvas, ribbon, (200, 40, 40), .9)
    outlined(canvas, circle(12, 15.5, 6.2), AMBER, 1.0)
    canvas.paint(circle(12, 15.5, 3.6), (255, 226, 140))
    return canvas


def hull_heading():
    c = Canvas(64)
    c.paint(circle(32, 32, 31), OUTLINE, .86)
    c.paint(circle(32, 32, 29), (77, 86, 70))
    c.paint(circle(32, 32, 27), (24, 33, 30))
    for x in (16, 42):
        c.paint(rect(x, 23, x + 6, 46), WHITE)
        for y in range(27, 46, 5):
            c.paint(rect(x, y, x + 6, y + 2), (130, 142, 121))
    c.paint(rect(24, 25, 40, 44), (136, 154, 112))
    c.paint(union(segment(32, 11, 32, 35, 6),
                  segment(22, 19, 32, 10, 6), segment(42, 19, 32, 10, 6)), AMBER)
    return c


def low_ammo_icon():
    canvas = Canvas(16, 4)
    round_ = union(rect(6, 6, 10, 14), circle(8, 6, 2), rect(5.5, 13, 10.5, 14.5))
    outlined(canvas, round_, AMBER, 1.0)
    return canvas


def png(canvas):
    size = canvas.size
    raw = canvas.rgba()
    rows = b''.join(b'\0' + raw[y * size * 4:(y + 1) * size * 4] for y in range(size))

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b''))


def png_pixels(data):
    """Decode the PNGs this script writes (one IDAT, filter 0) to compare pixels."""
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        return None
    pos, header, idat = 8, None, b''
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b'IHDR':
            header = body
        elif kind == b'IDAT':
            idat += body
        pos += 12 + length
    try:
        return header, zlib.decompress(idat)
    except zlib.error:
        return None


# ---------------------------------------------------------------- sound

def noise_source(seed):
    state = seed

    def next_noise():
        nonlocal state
        state = (state * 1103515245 + 12345) & 0x7fffffff
        return state / 0x3fffffff - 1
    return next_noise


def tone(t, partials, decay):
    return sum(a * math.sin(2 * math.pi * f * t) for f, a in partials) * math.exp(-t * decay)


def synthesize(kind):
    noise = noise_source(sum(map(ord, kind)))
    if kind == 'hit':
        length = .075
        sample = lambda t: tone(t, ((2350, .45), (3720, .22), (5100, .08)), 70) + \
            (noise() * .35 if t < .003 else 0)
    elif kind == 'hit_armor':
        length = .09
        sample = lambda t: tone(t, ((1380, .38), (2090, .22), (2950, .1)), 55) + \
            noise() * .18 * math.exp(-t * 90)
    elif kind == 'kill':
        length = .095
        sample = lambda t: tone(t, ((155, .26), (435, .22)), 57) + \
            tone(t, ((780, .17), (1680, .10)), 105) + noise() * .38 * math.exp(-t * 200)
    elif kind == 'heartbeat':
        length = .42
        sample = lambda t: tone(t, ((58, .7), (116, .15)), 22) + \
            (tone(t - .17, ((50, .55), (100, .12)), 24) if t >= .17 else 0)
    elif kind == 'low_ammo':
        length = .05
        sample = lambda t: noise() * .4 * math.exp(-t * 160) + tone(t, ((920, .25),), 120)
    else:
        raise ValueError(kind)
    count = int(RATE * length)
    fade = int(RATE * .004)
    frames = bytearray()
    for i in range(count):
        v = sample(i / RATE)
        if i >= count - fade:
            v *= (count - i) / fade
        frames += struct.pack('<h', max(-32767, min(32767, round(v * 32767))))
    out = io.BytesIO()
    with wave.open(out, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(bytes(frames))
    return out.getvalue()


def wav_samples(data):
    try:
        with wave.open(io.BytesIO(data)) as w:
            if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, RATE):
                return None
            raw = w.readframes(w.getnframes())
    except (wave.Error, EOFError):
        return None
    return struct.unpack(f'<{len(raw) // 2}h', raw)


# ---------------------------------------------------------------- build

def build_assets():
    pics = {
        'hit': hit_marks(WHITE, 6, 12, 2.2),
        'hit_armor': hit_marks(AMBER, 6, 12, 2.2),
        'hit_kill': hit_marks(RED, 5, 15, 3.0),
        'kill_monster': monster_icon(),
        'kill_spider': spider_icon(),
        'kill_generic': generic_kill_icon(),
        'sprue': sprue_icon(),
        'streak': streak_icon(),
        'low_ammo': low_ammo_icon(),
    }
    for name, color in PLAYER_COLORS.items():
        pics[f'kill_{name}'] = kill_icon(color)
    assets = {f'pics/fb/{name}.png': png(canvas) for name, canvas in pics.items()}
    assets['pics/tank_heading.png'] = png(hull_heading())
    for kind in ('hit', 'hit_armor', 'kill', 'heartbeat', 'low_ammo'):
        assets[f'sound/fb/{kind}.wav'] = synthesize(kind)
    return assets


def matches(name, existing, built):
    if existing == built:
        return True
    if name.endswith('.png'):
        return png_pixels(existing) is not None and png_pixels(existing) == png_pixels(built)
    a, b = wav_samples(existing), wav_samples(built)
    # libm sin() may differ in the last bit between platforms.
    return a is not None and len(a) == len(b) and all(abs(x - y) <= 1 for x, y in zip(a, b))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'baseq2', help='asset base directory')
    parser.add_argument('--verify', action='store_true', help='compare existing files without writing')
    args = parser.parse_args()
    mismatches = []
    assets = build_assets()
    for name, data in sorted(assets.items()):
        path = args.output / name
        existing = path.read_bytes() if path.is_file() else None
        if existing is not None and matches(name, existing, data):
            continue
        if args.verify:
            mismatches.append(name)
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    if mismatches:
        parser.error('Missing or changed feedback assets: ' + ', '.join(mismatches))
    print(f'{"Verified" if args.verify else "Built"} {len(assets)} provisional feedback HUD files')
    return 0


if __name__ == '__main__':
    sys.exit(main())
