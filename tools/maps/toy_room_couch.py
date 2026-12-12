"""Hollow sofa with a fabric ramp under the arm and a split between the seats."""

from math import cos, sin, tau
from random import Random

from PIL import Image, ImageDraw


def materials(save):
    # Paint the coils onto the rear lining. The repeated turns stay readable
    # at handheld resolution without carving the inside into dozens of brushes.
    rng = Random(70)
    lining = Image.new('RGB', (256, 128), '#604537')
    d = ImageDraw.Draw(lining)
    for y in (0, 82):
        for x in range(-24, 280, 22):
            r = rng.randrange(17, 32)
            for offset, color in ((0, '#b79e88'), (5, '#e8d4b9'), (11, '#fff2d3')):
                b = y + offset if not y else y - offset
                d.ellipse((x - r, 127 - b - r, x + r, 127 - b + r), color)
    for _ in range(270):
        x, y = rng.randrange(256), rng.randrange(128)
        if y < 45 or y > 93:
            d.arc((x, y, x + 7, y + 6), 60, 290, '#e9d5b8')
    for x in (64, 192):
        # Dark rear turns, bright front turns and glints on the steel.
        for i in range(4):
            y = 14 + 24 * i
            r = (44, 33, 33, 44)[i]
            d.ellipse((x - r, y - 5, x + r, y + 9), outline='#2c2431', width=8)
            d.arc((x - r + 1, y - 4, x + r - 1, y + 8), 180, 359, '#65768a', 4)
            p, q = (x - r + 4, y + 4), (x + r - 4, y + 24)
            for dy, color, width in ((1, '#251f29', 11), (0, '#83969f', 7), (-2, '#e5f4ed', 3)):
                d.line((p[0], p[1] + dy, q[0], q[1] + dy), color, width)
    for top in (0, 112):
        d.rectangle((0, top, 255, top + 15), '#813e25')
        d.rectangle((0, top, 255, top + 4), '#dd9359')
        for x in range(16, 256, 32):
            d.ellipse((x - 3, top + 6, x + 3, top + 12), '#f2c37e')
    save('springs', lining)

    # A folded webbing strap leads out of the dark lining to the seat.
    strap = Image.new('RGB', (64, 64), '#d67637')
    d = ImageDraw.Draw(strap)
    for x in range(0, 64, 4):
        d.line((x, 0, x, 63), '#bf582e', 2)
    for y in range(0, 64, 8):
        for x in (6, 10, 53, 57):
            d.line((x, y, x, y + 5), '#ffe7ab', 2)
    save('webbing', strap)

    # The top of each small brass token maps to one full repeat.
    coin = Image.new('RGB', (64, 64), '#bd6714')
    d = ImageDraw.Draw(coin)
    for r, color in ((30, '#ffec85'), (27, '#a95010'), (23, '#efa11b')):
        d.ellipse((32 - r, 32 - r, 32 + r, 32 + r), color)
    for j in range(16):
        a = j * tau / 16
        x, y = 32 + 26 * cos(a), 32 + 26 * sin(a)
        d.ellipse((x - 1, y - 1, x + 1, y + 1), '#ffe587')
    for shift, color in ((2, '#a95010'), (-1, '#fff7a7')):
        d.polygon([(32 + r * sin(i * tau / 10), 32 + shift - r * cos(i * tau / 10))
                   for i, r in enumerate((20, 10) * 5)], color)
    save('token', coin.resize((32, 32), Image.Resampling.LANCZOS))


def build(brushes, block, prism, light, slab, cushion):
    brushes.append('// A lost-change trail from the north arm to the split seat\n')
    for x, y in ((-1092, -744), (-840, -744), (-840, -104)):
        slab((x - 17, y - 17, 0, x + 17, y + 17, 80), 5, 'graphite')

    # Preserve the long 80-unit underpass. The fourth foot is the strap
    # climbing behind the backrests. A narrow divider keeps both lanes open.
    slab((-1008, -784, 80, -800, -64, 96), 14, 'slate', structural=True)
    block((-1128, -784, 80, -1008, -224, 96), 'slate', structural=True)
    block((-1128, -224, 0, -1108, -64, 80), 'slate')
    block((-1018, -224, 0, -1008, -64, 152), 'seam')
    section = [(-224, 0), (-224, 96), (-64, 0)]
    prism([(-1108, y, z) for y, z in section], [(-1018, y, z) for y, z in section],
          'webbing', structural=True)
    block((-1108, -120, 152, -992, -64, 248), 'slate', structural=True)
    block((-1108, -120, 146, -1018, -64, 152), 'honey')

    # Hollow back. A tall slot in the partition opens onto the second ramp.
    spring = dict(texture='toyroom/springs', scale=1, shift=(0, 224))
    block((-1128, -784, 80, -1108, -64, 302), 'slate', structural=True, overrides={1: spring})
    block((-1108, -784, 248, -992, -64, 302), 'slate', structural=True)
    block((-1108, -784, 96, -992, -620, 248), 'slate', structural=True,
          overrides={3: dict(spring, shift=(168, 224))})
    block((-1008, -508, 96, -992, -120, 248), 'seam', structural=True, overrides={0: spring})
    block((-1008, -620, 224, -992, -508, 248), 'seam')
    for y in (-784, -120):
        cushion((-992, y, 96, -800, y + 56, 248), 12, 'slate')

    # A dropped seat cushion exposes a broad rising strap. Both ends are
    # flush with their landings, including the turn onto the center seat.
    section = [(-992, 96), (-864, 96), (-864, 174)]
    prism([(x, -620, z) for x, z in section], [(x, -508, z) for x, z in section],
          'webbing')
    block((-864, -620, 96, -796, -508, 174), 'slate')
    for y, end in ((-728, -620), (-508, -322), (-322, -120)):
        block((-992, y, 96, -800, end, 120), 'slate')
        cushion((-992, y + 1, 120, -796, end - 1, 174), 10, 'slate')
        block((-797, y + 14, 143, -794, end - 14, 147), 'seam')
        cushion((-992, y + 1, 164, -940, end - 1, 336), 10, 'slate', lean=-16)
    cushion((-998, -619, 224, -946, -509, 336), 10, 'slate', lean=-10)
    for y in (-720, -256):
        cushion((-952, y, 172, -910, y + 92, 308), 10, 'cord', lean=-20)
    for y in (-704, -328):
        cushion((-916, y, 172, -876, y + 76, 272), 9, 'tufts', lean=-18)

    # Keep the tokens low enough to walk over. Drawing them on the center
    # of a 32-unit grid aligns each star with its octagonal metal rim.
    for x, y in ((-1072, -272), (-1040, -304), (-1072, -496), (-1040, -560)):
        edge = [(x + round(16 * cos(i * tau / 8)), y + round(16 * sin(i * tau / 8)))
                for i in range(8)]
        prism([(a, b, 96) for a, b in edge], [(a, b, 99) for a, b in edge], 'brass',
              top_color='token')

    light(-1060, -70, 78, 258, '1 .81 .54')
    light(-1056, -275, 168, 418, '1 .89 .76')
    light(-1056, -548, 169, 432, '1 .94 .76')
    light(-972, -424, 44, 204, '.83 .91 1')
    light(-824, -392, 372, 325, '.88 .94 1')
