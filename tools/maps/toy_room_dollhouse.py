"""The walk-in dollhouse on Toy Room's east floor. West is the open play side."""

from PIL import Image, ImageDraw


def materials(save):
    # The house uses a smaller pattern repeat than the full-size room.
    siding = Image.new('RGB', (128, 128), '#f3d396')
    d = ImageDraw.Draw(siding)
    for y in range(0, 128, 16):
        d.line((0, y, 127, y), '#c49464', 2)
        d.line((0, y + 2, 127, y + 2), '#ffeaba')
    save('lapboard', siding)

    roof = Image.new('RGB', (128, 128), '#284654')
    d = ImageDraw.Draw(roof)
    for j in range(-1, 8):
        for i in range(-1, 5):
            x, y = i * 32 + j % 2 * 16, j * 16
            tint = ('#426579', '#476f80', '#557e8b', '#4e7383')[(i + 3 * j) % 4]
            d.rounded_rectangle((x, y - 8, x + 30, y + 15), 8, tint, outline='#2c4b5d')
            d.line((x + 3, y + 1, x + 27, y + 1), '#7799a2')
    save('shingle', roof)

    # Three distinct wallpapers make the floors identifiable from the fort.
    for name, background in (('rose', '#eda29e'), ('aqua', '#8ccac5'), ('custard', '#f1d492')):
        paper = Image.new('RGB', (128, 128), background)
        d = ImageDraw.Draw(paper)
        for x in range(0, 128, 16):
            d.line(
                (x, 0, x, 127), '#ffe7c6' if name == 'aqua' else '#fce0be', 3 if name == 'aqua' else 1
            )
        for j in range(4):
            for i in range(4):
                x, y = 12 + 32 * i + (j % 2) * 8, 16 + 32 * j
                if name == 'rose':
                    for dx, dy in ((0, -4), (4, 0), (0, 4), (-4, 0)):
                        d.ellipse((x + dx - 3, y + dy - 3, x + dx + 3, y + dy + 3), '#fff4dd')
                    d.ellipse((x - 2, y - 2, x + 2, y + 2), '#ae574d')
                elif name == 'custard':
                    d.polygon(
                        [
                            (x, y - 8),
                            (x + 2, y - 2),
                            (x + 6, y),
                            (x + 2, y + 2),
                            (x, y + 8),
                            (x - 2, y + 2),
                            (x - 6, y),
                            (x - 2, y - 2),
                        ],
                        '#fff8dd',
                    )
        save(name, paper)

    floor = Image.new('RGB', (128, 128), '#95613f')
    d = ImageDraw.Draw(floor)
    for i in range(4):
        for j in range(4):
            for k in range(4):
                x, y = 32 * i, 32 * j
                a, b = (8 * k, 0) if (i + j) % 2 else (0, 8 * k)
                d.rectangle(
                    (
                        x + a,
                        y + b,
                        x + a + (6 if (i + j) % 2 else 30),
                        y + b + (30 if (i + j) % 2 else 6),
                    ),
                    ('#dfad7c', '#d09a69', '#c99060', '#ebb783')[(i + 3 * j + k) % 4],
                )
    save('parquet', floor)


def build(block, prism, light):
    # Each storey has 100 units of clear height. Stairs hug the east wall
    # so the rooms stay open all the way to the west edge of the floorboards.
    floors = (12, 124, 236)
    top = {5: {'texture': 'toyroom/parquet', 'scale': 0.75}}
    block((448, -520, 0, 800, -56, 12), 'porcelain', overrides=top)
    for z in floors[1:]:
        for x, y, X, Y in ((456, -500, 668, -76), (668, -500, 780, -372), (668, -204, 780, -76)):
            block((x, y, z - 12, X, Y, z), 'porcelain', overrides=top, structural=x == 456)
        block((452, -512, z - 12, 456, -64, z - 8), 'brass')

    # Construct the solid panels around real window and door openings.
    # u runs along a facade, v points towards its outside face.
    def facade(side, z, paper, openings):
        def wall(u, v, h, U, V, H, color, inside=False):
            if side == 'north':
                bounds = (u, -76 + v, z + h, U, -76 + V, z + H)
                face = 2
            elif side == 'south':
                bounds = (u, -500 - V, z + h, U, -500 - v, z + H)
                face = 3
            else:
                bounds = (780 + v, u, z + h, 780 + V, U, z + H)
                face = 0
            override = {face: {'texture': 'toyroom/' + paper, 'scale': 0.75}} if inside else None
            # Keep only the large solid spans between the east windows structural.
            solid_span = side == 'east' and (u, U) == (-408, -168)
            block(bounds, color, overrides=override, structural=solid_span)

        start, end = (-512, -64) if side == 'east' else (456, 780)
        height = 100
        cursor = start
        for left, right, sill, head in openings:
            wall(cursor, 0, 0, left, 12, height, 'lapboard', True)
            wall(left, 0, head, right, 12, height, 'lapboard', True)
            if sill:
                wall(left, 0, 0, right, 12, sill, 'lapboard', True)
                # One upright crossbar and a projecting sill.
                m = (left + right) // 2
                wall(m - 2, 5, sill, m + 2, 9, head, 'porcelain')
                wall(left - 9, -3, sill - 5, right + 9, 21, sill, 'cream')
            else:
                for u in (left - 5, right):
                    wall(u, 12, sill, u + 5, 18, head, 'porcelain')
                wall(left - 6, 12, head, right + 6, 19, head + 5, 'porcelain')
            cursor = right
        wall(cursor, 0, 0, end, 12, height, 'lapboard', True)
        for u in (start, end - 8):
            wall(u, 12, 0, u + 8, 17, height, 'porcelain')
        if z < 236 and side == 'east':
            wall(start, 0, height, end, 12, 112, 'porcelain')
        # Skirting stops at the thresholds.
        left = start
        for a, b, sill, _ in openings:
            if not sill:
                wall(left, -3, 0, a, 0, 8, 'cream')
                left = b
        wall(left, -3, 0, end, 0, 8, 'cream')

    for z, paper in zip(floors, ('rose', 'aqua', 'custard')):
        entry = (528, 616, 0, 86) if z < 236 else (520, 592, 24, 84)
        facade('north', z, paper, [entry, (664, 736, 24, 84)])
        # Two attic windows open onto the rulers from the tall shelves.
        sill, head = (0, 86) if z == 236 else (24, 84)
        facade('south', z, paper, [(512, 584, 24, 84), (664, 736, sill, head)])
        facade('east', z, paper, [(-480, -408, sill, head), (-168, -96, 24, 84)])
        # Floor edge trim on the two end walls.
        if z < 236:
            for y in (-512, -76):
                block((456, y, z + 100, 780, y + 12, z + 112), 'porcelain')
        # The cutaway has no front wall or posts. Two short dividing walls
        # frame wide cased passages to rooms on either side of the stairs.
        if z < 236:
            for x, X in ((456, 506), (622, 664)):
                block((x, -294, z, X, -282, z + 100), paper, scale=0.75)
            block((506, -294, z + 84, 622, -282, z + 100), 'cream')
            for x in (506, 616):
                block((x, -296, z, x + 6, -280, z + 84), 'porcelain')
        for y in (-408, -162):
            light(564, y, z + 72, 172, '1 .88 .73')
        light(712, -252, z + 86, 162, '1 .91 .80')

    # A pair of stacked flights with an open landing at each end. Individual
    # thin treads leave headroom along the flight below.
    for z in floors[:2]:
        for i in range(7):
            y = -204 - 24 * i
            h = z + 16 * (i + 1)
            block((668, y - 24, h - 16, 780, y, h), 'cream', overrides={5: {'texture': 'toyroom/birch'}})
        for x in (668, 768):
            section = [(-372, z + 96), (-204, z - 16), (-204, z), (-372, z + 112)]
            prism([(x, a, b) for a, b in section], [(x + 12, a, b) for a, b in section], 'birch')
        for y in range(-364, -203, 48):
            block((660, y, z + 112, 668, y + 6, z + 144), 'porcelain')
        block((657, -372, z + 144, 670, -204, z + 150), 'birch')

    # Open green front door with recessed panels and a brass knob.
    block((528, -164, 12, 534, -76, 98), 'moss')
    for h in (22, 60):
        block((534, -154, h, 536, -86, h + 28), 'dusk')
        block((536, -150, h + 3, 538, -90, h + 25), 'moss')
    block((534, -156, 51, 544, -148, 59), 'brass')
    block((518, -56, 0, 626, -32, 6), 'birch')

    # Balcony over the front door. No ground-floor support posts in the
    # east/west crossing. The two corbels sit against the exterior wall.
    block((486, -64, 112, 656, 48, 124), 'porcelain', overrides=top, structural=True)
    for x in (492, 638):
        triangle = [(-64, 76), (-64, 112), (-16, 112)]
        prism([(x, y, h) for y, h in triangle], [(x + 12, y, h) for y, h in triangle], 'birch')
    for x in (486, 648):
        for y in range(-60, 41, 25):
            block((x, y, 124, x + 8, y + 6, 160), 'porcelain')
        block((x - 2, -64, 160, x + 10, 42, 166), 'moss')
    for x in range(514, 641, 31):
        block((x, 40, 124, x + 6, 48, 160), 'porcelain')
    block((484, 40, 160, 658, 50, 166), 'moss')

    # A vaulted top storey, two shingled roof halves and a brick chimney.
    gable = [(-512, 336), (-288, 448), (-64, 336)]
    prism([(780, y, h) for y, h in gable], [(792, y, h) for y, h in gable], 'lapboard')
    for y in (-528, -48):
        section = [(y, 328), (-288, 448), (-288, 462), (y, 342)]
        for x, X, top_color in ((440, 450, None), (450, 798, 'shingle'), (798, 808, None)):
            prism(
                [(x, a, b) for a, b in section],
                [(X, a, b) for a, b in section],
                'porcelain',
                top_color=top_color,
            )
    block((438, -296, 458, 810, -280, 468), 'dusk')
    section = [(-418, 389), (-378, 409), (-378, 474), (-418, 474)]
    prism([(694, y, h) for y, h in section], [(734, y, h) for y, h in section], 'clay')
    block((688, -424, 474, 740, -372, 484), 'cream')
    block((698, -414, 484, 730, -382, 486), 'graphite')
    light(592, -288, 370, 216, '1 .87 .69')
