"""Solid miniature toys built in shelf coordinates for Toy Room."""

from math import cos, sin, tau

from PIL import Image

from generate_switchyard import convex


def materials(save):
    for name, color in (
        ('toffee', '#c88554'),
        ('blush', '#ef9ba2'),
        ('berry', '#ae435e'),
        ('lilac', '#978ac9'),
        ('fleece', '#ffedcf'),
        ('skyblue', '#88cbd8'),
    ):
        save(name, Image.new('RGB', (64, 64), color))


class Shelf:
    """u increases along the wall, v points into the room from the shelf backing."""

    def __init__(self, wall, brushes, block, prism):
        self.wall = wall
        self.brushes = brushes
        self.block = block
        self.prism = prism

    def point(self, u, v, z):
        if self.wall == 'west':
            return (-1128 + v, u, z)
        if self.wall == 'east':
            return (1128 - v, u, z)
        return (u, -872 + v, z)

    def box(self, u, v, z, U, V, Z, paint, **options):
        a, b = self.point(u, v, z), self.point(U, V, Z)
        self.block((*map(min, a, b), *map(max, a, b)), paint, **options)

    def profile(self, outline, v, V, paint):
        self.prism(
            [self.point(u, v, h) for u, h in outline], [self.point(u, V, h) for u, h in outline], paint
        )

    def disc(self, u, v, z, w, d, h, paint):
        n = 8 if min(w, h) < 10 else 12
        outline = [(u + round(w * cos(tau * i / n)), z + round(h * sin(tau * i / n))) for i in range(n)]
        self.profile(outline, v, v + d, paint)

    def plush(self, u, v, z, size, fur, scarf, animal='bear'):
        # Round the stuffed pieces with three bands of bevels. The cut at
        # each corner is shared by both axes so the side planes stay flat.
        def p(x, y, h):
            return (u + round(x * size), v + round(y * size), z + round(h * size))

        def stuffed(x, y, h, w, d, height, color):
            cx, cy, cz = p(x, y, h)
            a, b, c = (round(t * size) for t in (w, d, height))
            r = min(a, b, c)
            rings = []
            for dz, inset, cut in (
                (-c, 0.50, 0.20),
                (-round(0.68 * c), 0.14, 0.46),
                (0, 0, 0.56),
                (round(0.68 * c), 0.14, 0.46),
                (c, 0.50, 0.20),
            ):
                A, B, k = a - round(r * inset), b - round(r * inset), round(r * cut)
                rings.append(
                    [
                        self.point(cx + i, cy + j, cz + dz)
                        for i, j in (
                            (-A + k, -B),
                            (A - k, -B),
                            (A, -B + k),
                            (A, B - k),
                            (A - k, B),
                            (-A + k, B),
                            (-A, B - k),
                            (-A, -B + k),
                        )
                    ]
                )
            sides = [
                [lo[i - 1], lo[i], hi[i], hi[i - 1]]
                for lo, hi in zip(rings, rings[1:])
                for i in range(8)
            ]
            self.brushes.append(convex([rings[0], *sides, rings[-1]], 'toyroom/' + color, detail=True))

        def patch(x, y, h, w, depth, height, color):
            self.disc(*p(x, y, h), round(w * size), round(depth * size), round(height * size), color)

        paws = 'slate' if animal == 'panda' else fur
        stuffed(0, 0, 36, 36, 29, 36, fur)
        patch(0, 19, 34, 22, 11, 25, 'fleece')
        for s in (-1, 1):
            stuffed(s * 34, 6, 43, 14, 15, 21, paws)
            stuffed(s * 26, 22, 17, 18, 19, 17, paws)
            patch(s * 26, 36, 17, 10, 6, 11, 'blush' if fur == 'fleece' else 'fleece')
            if animal == 'bunny':
                stuffed(s * 21, -4, 132, 13, 12, 35, fur)
                patch(s * 21, 3, 137, 7, 6, 22, 'berry' if fur == 'blush' else 'blush')
            else:
                stuffed(s * 38, 2, 118, 17, 14, 17, paws)
                patch(s * 38, 11, 119, 10, 6, 10, 'blush' if animal != 'panda' else 'seam')
        stuffed(0, 0, 62, 36, 30, 9, scarf)
        stuffed(0, 2, 92, 46, 35, 33, fur)
        for s in (-1, 1):
            if animal == 'panda':
                patch(s * 21, 28, 94, 11, 10, 13, 'slate')
            patch(s * 19, 32, 95, 6, 8, 7, 'graphite')
            self.box(*p(s * 19 - 3, 40, 95), *p(s * 19, 42, 99), 'porcelain')
            if animal != 'panda':
                patch(s * 29, 26, 85, 7, 10, 4, 'blush')
        stuffed(0, 33, 83, 17, 10, 12, 'fleece')
        patch(0, 41, 87, 7, 4, 5, 'graphite')
        self.box(*p(-1, 42, 79), *p(1, 44, 85), 'graphite')

    def stacker(self, u, v, z, r):
        # Turned wood rings on a peg, widest at the bottom.
        def ring(h, radius):
            return [
                self.point(
                    u + round(radius * cos(tau * i / 8), 3), v + round(radius * sin(tau * i / 8), 3), h
                )
                for i in range(8)
            ]

        for i, color in enumerate(('birch', 'lilac', 'ocean', 'mint', 'honey', 'coral')):
            radius = r - i * (r // 7)
            self.prism(ring(z, radius), ring(z + 13, radius), color)
            z += 13
            self.prism(ring(z, radius), ring(z + 2, radius - 3), color)
            z += 2
        self.prism(ring(z, 7), ring(z + 12, 7), 'birch')

    def blocks(self, u, v, z, rows, side=40):
        scale = side / 256
        for i, row in enumerate(rows):
            for j, letter in enumerate(row):
                x = u + (2 * j - len(row)) * side // 2
                y = v - side // 2
                h = z + i * side
                # Quake projects vertical textures along +X or +Y and -Z.
                # Reverse S for the two walls viewed toward decreasing u.
                sign = 1 if self.wall == 'west' else -1
                # The shared F artwork is already mirrored.
                if letter == 'f':
                    sign *= -1
                front = {'west': 1, 'south': 3, 'east': 0}[self.wall]
                face = dict(
                    texture='sandbox/abc_block_' + letter,
                    scale=(sign * scale, scale),
                    shift=(-sign * x / scale, h / scale),
                )
                self.box(x, y, h, x + side, y + side, h + side, 'birch', overrides={front: face})

    def books(self, u, v, z, count):
        for i in range(count):
            paint = ('moss', 'clay', 'ochre', 'dusk', 'lilac', 'berry', 'cord')[i % 7]
            x = u + (2 * i - count) * 9
            h = z + (76, 90, 82, 94, 70)[i % 5]
            y = v - (i * 5 % 11)
            self.box(x, y - 68, z, x + 17, y, h, paint)
            for a in (z + 9, h - 14):
                self.box(x, y, a, x + 17, y + 1, a + 3, 'cream')

    def robot(self, u, v, z, paint):
        def part(x, y, h, X, Y, H, color):
            self.box(u + x, v + y, z + h, u + X, v + Y, z + H, color)

        for s in (-1, 1):
            x = s * 17
            part(x - 13, -18, 0, x + 13, 24, 13, 'dusk')
            part(x - 8, -10, 13, x + 8, 10, 27, 'trim')
            x = s * 40
            part(x - 9, -13, 46, x + 9, 13, 65, paint)
            part(x - 7, -8, 32, x + 7, 8, 46, 'trim')
            part(x - 9, -10, 23, x + 9, 10, 33, 'dusk')
        part(-30, -17, 24, 30, 17, 69, paint)
        part(-23, 17, 34, 23, 20, 59, 'cream')
        for dx, color in ((-14, 'coral'), (0, 'honey'), (14, 'mint')):
            self.disc(u + dx, v + 20, z + 47, 5, 3, 5, color)
        part(-13, -11, 69, 13, 11, 76, 'trim')
        part(-36, -19, 76, 36, 19, 114, paint)
        part(-31, 19, 81, 31, 22, 108, 'graphite')
        for s in (-1, 1):
            self.disc(u + 15 * s, v + 22, z + 95, 7, 3, 7, 'skyblue')
        part(-3, -3, 114, 3, 3, 123, 'brass')
        part(-6, -6, 123, 6, 6, 130, 'coral')

    def vehicle(self, u, v, z, paint, kind):
        def part(x, y, h, X, Y, H, color):
            self.box(u + x, v + y, z + h, u + X, v + Y, z + H, color)

        part(-67, -23, 13, 67, 23, 30, paint)
        part(-70, -24, 15, 70, 24, 21, 'cream')
        for x in (u - 42, u + 42):
            self.disc(x, v - 30, z + 15, 15, 60, 15, 'graphite')
            self.disc(x, v + 30, z + 15, 8, 3, 8, 'honey' if kind == 'engine' else 'birch')
        if kind == 'car':
            self.profile(
                [(u + x, z + h) for x, h in ((-47, 30), (-21, 58), (26, 58), (47, 30))],
                v - 20,
                v + 20,
                paint,
            )
            for outline in (
                ((-38, 32), (-19, 53), (-3, 53), (-3, 32)),
                ((3, 32), (3, 53), (23, 53), (39, 32)),
            ):
                self.profile([(u + x, z + h) for x, h in outline], v + 20, v + 22, 'dusk')
            part(-67, -21, 25, -56, 24, 31, 'honey')
        elif kind == 'bus':
            part(-65, -22, 30, 65, 22, 68, paint)
            part(-67, -24, 68, 67, 24, 74, 'cream')
            for x in range(-60, 60, 24):
                part(x, 22, 41, x + 20, 24, 63, 'dusk')
            part(-66, -18, 41, -65, 19, 63, 'dusk')
            part(-65, 22, 33, 65, 24, 37, 'graphite')
        elif kind == 'truck':
            part(-65, -20, 30, -22, 20, 73, 'honey')
            part(-60, 20, 46, -28, 22, 68, 'dusk')
            part(-66, -16, 46, -65, 16, 68, 'dusk')
            part(-69, -22, 73, -18, 22, 78, 'honey')
            self.profile(
                [(u + x, z + h) for x, h in ((-15, 30), (-15, 60), (74, 60), (62, 30))],
                v - 24,
                v + 24,
                paint,
            )
            part(-19, -25, 60, 76, 25, 67, paint)
        elif kind == 'engine':
            part(-61, -20, 30, 9, 20, 54, paint)
            part(-49, -9, 54, -33, 9, 74, 'graphite')
            part(-53, -12, 74, -29, 12, 82, 'graphite')
            part(-16, -10, 54, 0, 10, 64, 'brass')
            part(9, -21, 30, 60, 21, 79, 'ocean')
            part(18, 21, 47, 51, 23, 72, 'skyblue')
            part(32, 23, 47, 37, 24, 72, 'ocean')
            part(3, -25, 79, 66, 25, 87, paint)
            part(-59, 20, 35, 9, 21, 40, 'honey')
        elif kind == 'wagon':
            part(-64, -21, 30, 64, 21, 49, paint)
            part(-67, -24, 49, 67, 24, 54, 'birch')
            self.blocks(u, v, z + 54, ['abc'], 34)


def build(brushes, block, prism):
    # Keep the center of the walk-in bottom bays clear on all three walls.
    brushes.append('// West cubbies and wooden railway\n')
    west = Shelf('west', brushes, block, prism)
    west.vehicle(214, 84, 16, 'mint', 'truck')
    west.blocks(338, 92, 16, ['b', 'a'])
    west.blocks(446, 70, 16, ['d', 'e', 'f'], 36)
    west.vehicle(566, 67, 16, 'honey', 'bus')
    west.stacker(212, 71, 168, 49)
    west.robot(390, 82, 168, 'coral')
    west.blocks(568, 82, 168, ['def', 'bc', 'a'])
    west.vehicle(213, 86, 316, 'coral', 'engine')
    west.vehicle(371, 86, 316, 'mint', 'wagon')
    west.box(280, 80, 333, 304, 92, 340, 'brass')
    west.plush(558, 68, 316, 1.28, 'blush', 'mint', 'bunny')

    brushes.append('// South picture books, stacking toys and stuffed animals\n')
    south = Shelf('south', brushes, block, prism)
    south.books(403, 126, 16, 4)
    south.blocks(565, 117, 16, ['e', 'd', 'c'], 48)
    south.vehicle(735, 102, 16, 'coral', 'truck')
    south.books(694, 133, 212, 8)
    south.blocks(808, 106, 212, ['b', 'a'])
    south.vehicle(510, 111, 212, 'ocean', 'car')
    south.books(400, 111, 212, 3)
    south.vehicle(695, 103, 328, 'mint', 'engine')
    south.blocks(806, 124, 328, ['d', 'f'])
    south.books(482, 142, 328, 11)
    south.plush(444, 92, 460, 1.19, 'toffee', 'mint')
    south.stacker(557, 103, 460, 40)
    south.plush(682, 99, 460, 0.99, 'fleece', 'berry', 'bunny')
    south.plush(798, 85, 460, 1.00, 'skyblue', 'honey')
    south.plush(736, 88, 656, 1.34, 'fleece', 'coral', 'panda')
    south.robot(536, 122, 656, 'mint')
    south.blocks(426, 92, 656, ['cb', 'a'], 52)
    south.plush(463, 92, 864, 1.67, 'fleece', 'lilac', 'bunny')
    south.plush(629, 76, 864, 1.44, 'blush', 'berry')
    south.plush(777, 98, 864, 1.30, 'toffee', 'ocean')

    brushes.append('// East media console, toy garage and plush collection\n')
    east = Shelf('east', brushes, block, prism)
    east.vehicle(-612, 104, 16, 'coral', 'car')
    east.blocks(-465, 86, 16, ['a', 'c'])
    east.books(-321, 130, 16, 3)
    east.vehicle(-172, 96, 16, 'mint', 'bus')
    east.plush(-660, 92, 240, 1.05, 'skyblue', 'berry')
    east.plush(-530, 80, 240, 0.83, 'blush', 'mint', 'bunny')
    east.stacker(-397, 101, 240, 45)
    east.plush(-280, 90, 240, 1.02, 'toffee', 'coral')
    east.plush(-152, 78, 240, 1.03, 'fleece', 'honey', 'panda')
