"""Green Army quarters, concourse and paired shooting galleries for Sandstorm."""
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from build_m16 import encode_md2
from generate_helicopter_test import box
from generate_sandkeep_materials import write_wal
from platoon_palette import load_palette
from sandstorm_briefing_art import AMBER, TEAL, INK, font, pane, plate, star

# North / south pairs from the entrance. Last two columns are usable depth and
# height of the bottom of the pickup mesh relative to its MD2 origin.
BAYS = (
    ('Pistol', 'weapon_blaster', 460, 5),
    ('Knife', 'weapon_knife', 66, 7),
    ('SMG', 'weapon_smg', 380, 8),
    ('Shotgun', 'weapon_shotgun', 265, 8),
    ('Rifle', 'weapon_machinegun', 740, 7),
    ('Double Barrel', 'weapon_supershotgun', 205, 10),
    ('Heavy Machinegun', 'weapon_chaingun', 630, 6),
    ('Thunderhead', 'weapon_thunderhead', 310, 8),
    ('Flamethrower', 'weapon_hyperblaster', 205, 6),
    ('Proximity Mines', 'ammo_prox_mines', 315, -15),
    ('Grenade Launcher', 'weapon_grenadelauncher', 420, 8),
    ('Hand Grenades', 'ammo_grenades', 370, -12),
    ('Sniper Rifle', 'weapon_railgun', 1960, 5),
    ('Mortar Cannon', 'weapon_bfg', 780, -15),
    ('Rocket Launcher', 'weapon_rocketlauncher', 880, 6),
)

DETAIL = 0x08000000
TARGET = 'models/briefing/range/'
TARGET_FILES = [TARGET + name for name in ('face.png', 'plate.md2', 'pad.md2')]


def target_art(assets):
    (assets / TARGET).mkdir(parents=True, exist_ok=True)
    face = Image.new('RGB', (256, 256), '#162126')
    draw = ImageDraw.Draw(face)
    draw.rounded_rectangle((3, 3, 252, 252), 18, fill='#24383a', outline=TEAL, width=6)
    for r, color in ((119, INK), (96, '#253037'), (78, INK), (63, '#253037'),
                     (47, '#ea4a25'), (32, AMBER), (13, '#fff7d0')):
        draw.ellipse((128-r, 128-r, 128+r, 128+r), fill=color)
    face.save(assets / TARGET_FILES[0])
    # The reverse uses an unmarked corner of the atlas. Separate normals
    # give each plate a sharp rim, even when it turns edge-on.
    for radius, path in zip((24, 13), TARGET_FILES[1:]):
        points, normals, faces, uv = [], [], [], []
        for axis in range(3):
            for sign in (-1, 1):
                n = np.eye(3)[axis] * sign
                u = np.eye(3)[(axis+2) % 3]
                v = np.cross(n, u)
                for a, b in ((-1,-1), (1,-1), (1,1), (-1,1)):
                    points.append((n + a*u + b*v) * (radius, 2, radius))
                    normals.append(n)
                for tri in ((0,1,2), (0,2,3)):
                    faces.append([len(points)-4+i for i in tri])
                    uv.append([((.01,.99),(.99,.99),(.99,.01),(.01,.01))[i]
                               if n[1] == -1 else (.01,.01) for i in tri])
        data, _ = encode_md2([points], [normals], faces, uv, [TARGET_FILES[0]], ['ready'])
        (assets / path).write_bytes(data)


def base_art(assets: Path, fonts):
    target_art(assets)
    signs = {
        'left': ('<  TRAINING', 'WEAPON TRIALS', TEAL),
        'right': ('BRIEFING  >', 'OPERATION SANDSTORM', AMBER),
        'hq': ('GREEN ARMY', 'BASE OF OPERATIONS', TEAL),
        'quarters': ('BARRACKS', 'USE A FOOTLOCKER TO SHOP', AMBER),
        'command': ('BRIEFING', 'APPROACH THE TABLE', AMBER),
        'return': ('<  BASE', 'BARRACKS  /  BRIEFING', TEAL),
        'bank': ('BANK SHOT', 'TARGET BEHIND COVER', AMBER),
    }
    for i, (name, *_) in enumerate(BAYS, 1):
        signs[f'bay{i}'] = (name.upper(), f'{i:02}   /   USE DISPLAY TO TRAIN', TEAL if i % 2 else AMBER)
    materials = {key: plate(fonts, title, sub, accent, min(51, 680//len(title)))
                 for key, (title, sub, accent) in signs.items()}
    for i in range(4):
        banner = Image.new('RGB', (256,256), '#1e332f')
        draw = ImageDraw.Draw(banner)
        draw.rectangle((6,6,249,249), outline='#98ad83', width=4)
        draw.rectangle((14,14,241,241), outline='#506553', width=2)
        star(draw,128,75,49,AMBER)
        for x in (31,187):
            for y in (59,70,81):
                draw.rectangle((x,y,x+38,y+5), AMBER)
        draw.text((128,160), f'0{i+1}', font=font(fonts, 95), anchor='mm', fill=INK)
        draw.text((128,218), 'GREEN PLATOON', font=font(fonts, 22), anchor='mm', fill=TEAL)
        materials[f'bunk{i}'] = banner
    for row in range(2):
        board = Image.new('RGB', (512,512), '#172424')
        draw = ImageDraw.Draw(board)
        draw.rectangle((4,4,507,507), outline='#768a73', width=4)
        draw.text((28,25), 'TRAINING   /   ' + ('NORTH' if not row else 'SOUTH'),
                  font=font(fonts,40), fill=INK)
        accent = TEAL if not row else AMBER
        for j in range(row,len(BAYS),2):
            y = 92+48*(j//2)
            draw.rectangle((24,y,488,y+42), fill='#213332')
            draw.text((38,y+21), f'{j+1:02}', font=font(fonts,30), anchor='lm', fill=accent)
            draw.text((102,y+21), BAYS[j][0].upper(), font=font(fonts,30), anchor='lm', fill=INK)
        materials[f'roster{row}'] = board
    materials['linen'] = pane('linen', (194,184,144), '', '')
    materials['olive'] = pane('olive', (84,105,53), '', '')
    lid = pane('lid', (57,82,53), '', '')
    star(ImageDraw.Draw(lid), 64, 64, 44, INK)
    materials['lid'] = lid
    palette = load_palette()
    for name, image in materials.items():
        prefix = assets / 'textures/briefing' / name
        image.convert('RGBA').save(prefix.with_suffix('.png'))
        write_wal(prefix.with_suffix('.wal'), 'briefing/'+name, image, palette)


def headquarters(prop, point, light):
    wall, floor = 'briefing/wall', 'briefing/floor'
    dark, trim, brass = 'briefing/black', 'briefing/edge', 'briefing/paint'

    def slab(x, y, X, Y, z=0, Z=152):
        prop((x,y,z), (X,Y,Z), wall, 0)

    def shell(x, y, X, Y):
        prop((x,y,-16), (X,Y,0), floor, 0)
        slab(x,y,X,Y,152,168)

    def panel(x, y, z, name, width, side=1):
        prop((x-width//2, min(y,y-4*side),z), (x+width//2,max(y,y-4*side),z+width//4),
             dark, panel=(2 if side == 1 else 3, name, (512,128), 18))

    def fixture(x,y):
        prop((x-44,y-10,146),(x+44,y+10,152),dark)
        prop((x-40,y-6,144),(x+40,y+6,146),'briefing/lamp')
        light((x,y,125), 282, '1 .94 .81')

    # North-facing spawn aisle, four cots with rails, pillows and latched trunks.
    shell(-840,-888,-300,-424)
    slab(-840,-888,-300,-868)
    slab(-840,-868,-820,-424)
    slab(-320,-868,-300,-424)
    for i in range(4):
        side = 1 if i % 2 == 0 else -1
        y = -758 + 196*(i//2)

        def bed(a,b,z,A,B,Z,mat,art=None):
            x, X = sorted((-570+side*a, -570+side*A))
            prop((x,y+b,z),(X,y+B,Z),mat,panel=art)

        for b in (-27,23):
            bed(121,b,12,236,b+4,17,trim)
            for a in (121,232):
                bed(a,b,0,a+4,b+4,33 if a == 121 else 44,dark)
        bed(232,-26,24,236,27,42,trim)
        bed(246,-34,58,250,34,126,dark,
            (0 if side==1 else 1,f'bunk{i}',(256,256),20))
        # Personal gear locker on the headwall.
        bed(214,44,0,246,84,92,dark)
        bed(212,46,4,214,82,90,trim)
        bed(210,50,36,212,53,53,brass)
        for z in range(68,83,5):
            bed(211,53,z,212,75,z+2,dark)
        bed(124,-25,14,232,25,22,'briefing/linen')
        bed(124,-26,19,199,26,25,'briefing/olive')
        bed(137,-26,25,141,26,26,brass)
        bed(205,-19,22,228,19,29,'briefing/linen')
        bed(78,-26,0,115,26,22,'briefing/olive')
        bed(77,-27,21,116,27,28,dark,(5,'lid',(128,128),0))
        for b in (-24,19):
            bed(76,b,2,117,b+5,29,trim)
            bed(74,b,16,76,b+5,24,brass)
        bed(75,-7,11,78,7,15,dark)
        point('misc_base_station', (-570+side*94,y,30))
        point('info_player_coop' if i else 'info_player_start', (-570+side*34,y-36,24), angle=90)
        fixture(-570+side*139,y)
    for x in (-795,-422):
        prop((x,-435,0),(x+75,-424,38),dark)
        prop((x,-430,38),(x+75,-424,42),brass)
        prop((x+8,-431,53),(x+67,-424,112),trim,panel=(2,'lid',(128,128),18))
        light((x+38,-473,89),170,'1 .88 .59')
    for y in (-820,-648,-472):
        prop((-820,y,143),(-320,y+8,152),'briefing/steel')
    panel(-570,-868,58,'quarters',224,-1)
    panel(-570,-424,98,'hq',180)
    for x in (-635,-511):
        prop((x,-430,0),(x+6,-407,98),trim)
        prop((x,-432,18),(x+6,-430,84),'briefing/armed')
    for y in range(-820,-435,40):
        for x in (-620,-523):
            prop((x,y,0),(x+3,y+21,.5),brass)

    # T junction. East arm turns north directly into the original room.
    shell(-900,-424,124,-216)
    slab(-900,-424,-630,-408)
    slab(-510,-424,124,-408)
    slab(-630,-424,-510,-408,98)
    slab(-900,-232,-64,-216)
    slab(64,-232,124,-216)
    slab(108,-408,124,-232)
    shell(-64,-216,64,-192)
    slab(-64,-232,64,-192,100)
    slab(-80,-216,-64,-192)
    slab(64,-216,80,-192)
    for row, x in enumerate((-882,-754)):
        prop((x,-408,14),(x+116,-403,130),dark,panel=(3,f'roster{row}',(512,512),22))
    panel(-668,-232,48,'left',184)
    panel(-472,-232,48,'right',184)
    panel(0,-232,103,'command',138)
    for x in (-810,-570,-302,0):
        fixture(x,-320)
    for x in range(-880,65,40):
        prop((x,-294,0),(x+24,-290,.5),brass if x > -570 else 'briefing/armed')

    # Each bay is enclosed separately to keep the visibility set small.
    columns = (len(BAYS)+1)//2
    end = -900-320*columns
    shell(end-16,-440,-900,-200)
    slab(end-16,-440,end,-200)
    # The last bay's return wall narrows the end wall by 16 units.
    return_wall = -424
    margin = 8
    size = (-200 - return_wall - 3*margin)//2
    for row in (0,1):
        y = return_wall + margin + row*(size+margin)
        prop((end,y,22),(end+4,y+size,22+size),dark,panel=(1,f'roster{row}',(512,512),25))
    light((end+72,-320,95),205,'.65 .96 1')
    # Close the step down to the narrower junction.
    slab(-916,-440,-900,-424)
    slab(-916,-216,-900,-200)
    for i, (name, item, distance, bottom) in enumerate(BAYS):
        x = -1060-320*(i//2)
        side = 1 if i%2 == 0 else -1

        def bay(a,b,z,A,B,Z,mat=wall,detail=0):
            y,Y = sorted((-320+side*b, -320+side*B))
            prop((x+a,y,z),(x+A,Y,Z),mat,detail)

        if side == 1:
            fixture(x,-320)
            for y in (-412,-232):
                prop((x-158,y,0),(x+158,y+4,.5),brass)
            for dx in (-148,136):
                prop((x+dx,-439,138),(x+dx+12,-201,152),trim)
            if i == len(BAYS)-1:
                slab(x-160,-440,x+160,return_wall)
                panel(x,return_wall,52,'return',176,-1)
        back = 248+distance
        bay(-160,120,-16,160,back+16,0,floor)
        bay(-160,120,152,160,back+16,168)
        bay(-160,back,0,160,back+16,152)
        for a in (-160,144):
            bay(a,120,0,a+16,back,152)
        bay(-144,120,107,144,136,152)
        for a in (-144,116):
            bay(a,120,0,a+28,136,107)
            bay(a+10,117,12,a+17,120,99,'briefing/armed' if side==1 else brass,DETAIL)
        panel(x,-320+side*120,108,f'bay{i+1}',168,side)
        # Repeated placard at eye level for players inside the opening.
        panel(x+side*96,-320+side*200,70,f'bay{i+1}',88,side)
        bay(96*side-3,201,0,96*side+3,205,73,trim,DETAIL)
        light((x+side*86,-320+side*152,78),175,'1 .86 .57')
        # Display pedestal is to the right of a clear firing mark.
        for a in (39,119):
            bay(a*side,159,0,a*side+8,190,29,dark,DETAIL)
        bay(-50+80*side,155,26,50+80*side,194,31,trim,DETAIL)
        bay(-48+80*side,157,31,48+80*side,192,33,dark,DETAIL)
        point('misc_base_station', (x+80*side,-320+side*174,33-bottom),
              message=item, count=distance, angle=0 if side==1 else 180)
        bay(-144,206,0,144,210,152,dark,65536)  # player clip
        bay(-143,201,0,143,206,.5,brass,DETAIL)
        for d in range(180,back,276):
            light((x,-320+side*d,112), 316, '.73 .92 1')
            if item != 'weapon_bfg':
                bay(-100,d-7,145,100,d+7,152,dark,DETAIL)
                bay(-91,d-4,143,91,d+4,145,'briefing/lamp',DETAIL)
            for a in (-144,139):
                bay(a,d-6,24,a+5,d+6,123,trim,DETAIL)
                bay(a-1,d-7,78,a+6,d+7,86,'briefing/armed',DETAIL)
        for a in (-112,108):
            bay(a,210,0,a+4,back,.5,trim,DETAIL)
        bay(-144,back-5,0,144,back,120,dark,DETAIL)
        bay(-142,back-6,44,142,back-5,50,brass,DETAIL)
        if item == 'weapon_bfg':
            point('func_mortar_sky', brush=box((x-144,-320-back,140),(x+144,-440,150),dark))
        if item in ('weapon_grenadelauncher', 'ammo_grenades'):
            panel(x,-320+side*(174+int(.70*distance)),33,'bank',96,side)
            bay(-50,174+int(.70*distance),0,50,186+int(.70*distance),74,trim)
            bay(-50,174+int(.70*distance),74,50,186+int(.70*distance),79,brass)
