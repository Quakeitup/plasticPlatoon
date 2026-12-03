#!/usr/bin/env python3
"""Molded toy sidearm and posed soldier hand. X is forward, Y left and Z up."""
import math

import numpy as np

from m16_geometry import Mesh

MUZZLE = (57.1,0.,3.75)
REAR_SIGHT = (27.2,0.,6.7)
FRONT_SIGHT = (54.7,0.,6.7)
GRIP = (32.,0.,-5.5)


def oval_sweep(m, name, sections, sides=6, material='hand', tip_length=0, pointed_root=False):
    """Sweep elliptical rings perpendicular to a posed limb or finger."""
    centers = np.array([section[:3] for section in sections], dtype=float)
    rings = []
    first_ring = 1 if pointed_root else 0
    for i in range(first_ring, len(sections)):
        center, section = centers[i], sections[i]
        axis = centers[min(i + 1, len(centers) - 1)] - centers[max(i - 1, 0)]
        axis /= np.linalg.norm(axis)
        across = np.cross(axis, (0, 0, 1))
        across /= np.linalg.norm(across)
        depth = np.cross(axis, across)
        rings.append([center + section[3] * math.cos(a) * across
                             + section[4] * math.sin(a) * depth
                      for a in (j * math.tau / sides for j in range(sides))])
    m.loft(name, rings, material)
    cap = sides - 2
    if pointed_root:
        # The loft appends its two flat caps after the side faces. Replace
        # the proximal cap with a fan ending at a point buried in the palm.
        start = len(m.faces) - 2*cap
        stop = start + cap
        del m.faces[start:stop], m.uvs[start:stop], m.materials[start:stop]
    if tip_length:
        # Trade the flat end cap for a rounded pad on the last knuckle.
        del m.faces[-cap:], m.uvs[-cap:], m.materials[-cap:]
        tip = centers[-1] + axis * tip_length
        for i, point in enumerate(rings[-1]):
            m.poly([point, rings[-1][(i+1) % sides], tip], 'hand')
    if pointed_root:
        for i, point in enumerate(rings[0]):
            m.poly([point, centers[0], rings[0][(i+1) % sides]], material)


def add_pistol_hand(m):
    """Pose the palm, three curled fingers and opposing thumb around the grip."""
    # A rolled sleeve hem steps down into the exposed wrist. The last ring
    # disappears inside the palm, keeping their junction closed in motion.
    start = len(m.faces)
    sides = 6
    # The wider rear ring sits slightly forward and inward so the MD2 frame
    # keeps its existing bounds and vertex precision around the fingers.
    oval_sweep(m, 'arm_right', [
        (11.1720, -6.5462, -21.6333, 5.45, 4.45),
        (23.31, -2.91, -10.68, 3.80, 3.06),
        (24.67, -2.21, -9.43, 3.86, 3.14),
        (25.10, -1.98, -9.05, 2.74, 2.20),
        (26.37, -.80, -7.16, 1.75, 1.48),
    ], sides)
    for band, material in enumerate(('receiver', 'cuff', 'cuff')):
        for i in range(sides):
            first = start + 2 * (band * sides + i)
            m.materials[first:first + 2] = [material] * 2
            if material == 'cuff':
                # The sweep unwraps length along U. The welt is painted
                # around the cuff, so its length must run along V instead.
                for face in (first, first + 1):
                    m.uvs[face] = [[v, (u - .25) * 2] for u, v in m.uvs[face]]

    def backstrap(z):
        return 27.2 + (30.6 - 27.2) * (z + 9.8) / 9.3

    # The outside runs from the thumb pad around the backstrap to the index
    # knuckle. The two sides rise beside the grip. Between them the web dips
    # below the frame, exposing the rounded outline of the hand on the handle.
    outside = []
    rim_height = (-.86, -.91, -2.44, -3.14, -2.22, -.42, -.61)
    for z, fullness, knuckle, rise in (
            (-9.34, .42, 31.6, 0.), (-7.78, .94, 33.7, .02),
            (-5.72, 1.08, 35.0, .24), (-3.52, .98, 35.2, .60),
            (-.98, .72, 34.35, 1.)):
        height = [z + rise * (top + .98) for top in rim_height]
        back = [backstrap(h) for h in height]
        rear = fullness * (1.0 - .55 * rise**2)
        outer = [(back[0]+(1.03+1.20*rise)*fullness, 2.17+.52*fullness, height[0]),
                 (back[1]-.94*fullness, 2.11+1.18*fullness, height[1]),
                 (back[2]-2.20*rear, 1.64, height[2]),
                 (back[3]-3.16*rear, .18, height[3]),
                 (back[4]-2.57*rear, -1.52, height[4]),
                 (back[5]-.75*fullness, -2.12-1.45*fullness, height[5]),
                 (knuckle, -2.12-1.03*fullness, height[6])]
        outside.append(outer)

    # The lining rests against the sides and sloping rear face of the grip.
    # At the heel it tapers to a straight edge between its two back corners.
    heel = [(backstrap(-9.26)-.13, y, -9.26) for y in (1.90, -1.90)]

    # Sample a half ellipse by angle to keep the turn at each shoulder round.
    # The slight tilt follows the raised index knuckle on the far side.
    arc = []
    angles = (90, 70, 42, 16, 0, -16, -42, -70, -90)
    for angle in angles:
        t = math.radians(angle)
        y = 1.90 * math.sin(t)
        z = -2.99 + 2.14 * (1 - math.cos(t)) - .29 * math.sin(t)
        arc.append((backstrap(z)-.13, y, z))
    lining = [(backstrap(-1.00)+1.90, 1.90, -1.31), *arc, (34.35, -1.90, -.85)]

    def palm_uv(points):
        return [(min(1, max(0, .48 - (.57*(x-28.0) + .82*y)/10)),
                 min(1, max(0, (-z + .2)/10.2))) for x, y, z in points]

    def skin(points):
        m.poly(points, 'palm', uv=palm_uv(points))

    m.part('hand_right_palm')
    for band, (lower, upper) in enumerate(zip(outside, outside[1:])):
        for i in range(6):
            if band in (2, 3) and i in (0, 1):
                continue  # The thumb grows out of this opening.
            skin([lower[i], lower[i+1], upper[i+1], upper[i]])

    def fan_to_edge(rim, start, finish):
        # Join a curved rim to a straight edge on the hidden inside.
        # This also closes the heel and both ends without coplanar extra rings.
        middle = len(rim) // 2
        for i, (a, b) in enumerate(zip(rim, rim[1:])):
            skin([a, b, start if i < middle else finish])
        skin([start, rim[middle], finish])

    # Roll the palm into the contact edge. The intermediate crest shares
    # vertices with both slopes, carrying the highlight around the whole web.
    rim = outside[-1]
    crest = [rim[0]]
    for n, (angle, contact) in enumerate(zip(angles, arc)):
        i = 1 + n // 2
        outer = np.asarray(rim[i])
        if n % 2:
            outer = (outer + rim[i+1]) * .5
        point = .33 * outer + .67 * np.asarray(contact)
        t = math.radians(angle)
        point[2] = -2.73 + 1.65 * (1 - math.cos(t)) - .29 * math.sin(t)
        crest.append(point)
    crest.append(rim[-1])
    for i in range(6):
        j = i+1
        if j == 6:
            skin([rim[i], rim[j], crest[-2]])
            skin([crest[-2], rim[j], lining[-1], lining[-2]])
        elif i >= 2:
            # Two narrow crest panels meet each wider outside panel.
            a = 2*i-1
            skin([rim[i], rim[j], crest[a+1]])
            skin([rim[j], crest[a+2], crest[a+1]])
            skin([rim[i], crest[a+1], crest[a]])
            for n in (a, a+1):
                skin([crest[n], crest[n+1], lining[n+1], lining[n]])
        if i in (0, 5):
            corner = heel[0] if i == 0 else heel[1]
            skin([corner, outside[0][j], outside[0][i]])
            ends = lining[:2] if i == 0 else lining[-2:]
            skin([corner, *ends])
    fan_to_edge(outside[0][1:6][::-1], heel[1], heel[0])
    fan_to_edge(arc, heel[0], heel[1])
    for lower, upper in zip(outside[:2], outside[1:3]):
        skin([lower[0], upper[0], heel[0]])
    skin([heel[0], outside[2][0], lining[0]])
    fan_to_edge([ring[-1] for ring in reversed(outside)], lining[-1], heel[1])

    # This loop shares positions, normals and projected UVs with the palm.
    root = [outside[row][i] for row, i in
            ((2,0),(2,1),(2,2),(3,2),(4,2),(4,1),(4,0),(3,0))]
    previous = root
    stations = [
        (30.07, 3.84, -2.73, 1.31, 1.28),
        (30.96, 3.85, -1.65, 1.08, 1.0),
        (32.38, 3.53, -1.01, 0.94, 0.72),
        (33.92, 2.20, -1.53, 0.50, 0.46),
    ]
    centers = np.asarray([np.mean(root, axis=0)] + [s[:3] for s in stations])
    thumb_rings = []
    for band, (_, _, _, width, height) in enumerate(stations):
        axis = centers[min(band+2, len(centers)-1)] - centers[band]
        axis /= np.linalg.norm(axis)
        across = np.cross((0, 0, 1), axis)
        across /= np.linalg.norm(across)
        up = np.cross(axis, across)
        ring = [centers[band+1] + width*math.cos(angle)*across
                                + height*math.sin(angle)*up
                for angle in ((i-3)*math.tau/8 for i in range(8))]
        thumb_rings.append(ring)
        # Only the free end has a full circumference. The inner half of the
        # other rings opens onto the web that runs along the grip.
        for i in range(4 if band < 3 else 8):
            j = (i+1) % 8
            points = [previous[i], previous[j], ring[j], ring[i]]
            if band == 3 and i in (3, 4):
                u = (i-3)/2
                m.poly(points, 'thumbnail', uv=[(u,0), (u+.5,0), (u+.5,1), (u,1)])
            else:
                m.poly(points, 'palm', uv=palm_uv(points))
        previous = ring
    # One continuous surface spans the thumb mound and grip lining. Both
    # edges share shading vertices with the adjacent skin all the way to the
    # last knuckle, including the underside that closes against the palm.
    base, knuckle, distal = thumb_rings[:3]
    base_pad = (base[4] + lining[2]) * .5 + (-.1, .1, .25)
    knuckle_pad = .57 * knuckle[4] + .43 * np.asarray(lining[1]) + (0, 0, .24)
    web = [(rim[2], crest[3], lining[3]),
           (base[4], base_pad, lining[2]),
           (knuckle[4], knuckle_pad, lining[1])]
    for back, front in zip(web, web[1:]):
        for i in range(2):
            skin([back[i], back[i+1], front[i+1], front[i]])
    skin([knuckle[4], knuckle_pad, distal[5], distal[4]])
    skin([knuckle_pad, lining[1], distal[6], distal[5]])
    skin([lining[1], lining[0], distal[7], distal[6]])
    underside = [root[0], base[0], knuckle[0], distal[0], distal[7]]
    for a, b in zip(underside, underside[1:]):
        skin([lining[0], a, b])

    tip = centers[-1] + .36*axis
    for i, point in enumerate(previous):
        points = [point, previous[(i+1) % 8], tip]
        m.poly(points, 'palm', uv=palm_uv(points))

    # The three fingers curve below the guard and rise along the side of
    # the grip, with progressively smaller pads toward the little finger.
    for name, z, front, tip_x, pad, bend_z, pressure in (
            ('little', -7.47, 34.02, 30.73, .88, -9.65, .53),
            ('ring', -5.49, 34.22, 29.34, 1.02, -8.31, .55),
            ('middle', -3.33, 34.52, 29.87, 1.07, -7.01, .57)):
        first = len(m.faces)
        sides = 5
        oval_sweep(m, 'hand_right_' + name, [
            (front-2.72, -2.84, z-.26),
            (front+1.80, -1.98, bend_z-.06, .74, pressure),
            (front+1.80, 1.52, bend_z+.02, .69, pressure),
            (front-.48, 3.40, (z+bend_z)/2+.18, .93, pad*.84),
            (tip_x, 2.53, z-.25, .54, pad*.61),
        ], sides, 'fingers', tip_length=.48, pointed_root=True)
        for face in range(first, first + 3*sides*2):
            m.uvs[face] = [[v, u] for u, v in m.uvs[face]]

    # The raised index knuckle stays beside the frame. Only the distal pad
    # turns into the open guard, resting immediately forward of the trigger.
    oval_sweep(m, 'hand_right_index', [
        (33.37, -2.89, -1.67, .73, .73),
        (39.63, -2.57, -2.56, .85, .78),
        (39.24, .50, -3.60, .62, .60),
    ], 5, tip_length=.46)


def add_view_slide(m):
    # The broad side flats, roof and receding nose read at different angles
    # from the eye. Give each plane a continuous UV from heel to muzzle.
    section = [(-.80,-1),(.80,-1),(1,-.72),(1,.40),
               (.62,1),(-.62,1),(-1,.40),(-1,-.72)]
    stations = [(25.4,1.83,1.66,5.27,.28), (27.6,2.68,.89,6.15,.12),
                (36.15,2.68,.89,6.15,0), (37.25,2.68,.89,6.15,0),
                (43.8,2.54,1.03,5.89,0), (45.15,2.54,1.03,5.89,0),
                (56.5,1.96,1.60,5.26,-.14)]
    rings = []
    for index,(x,width,bottom,top,rake) in enumerate(stations):
        mid = (top+bottom)/2
        height = (top-bottom)/2
        ring = [(x+rake*z*height, y*width, mid+z*height) for y,z in section]
        if index in (3,4):
            # Recess one shoulder into the crown. The narrow ramp at each end
            # breaks the silhouette and catches light as the pistol recoils.
            ring[3] = (x,width-.38,mid+.12*height)
            ring[4] = (x,.46*width,top-.98)
        rings.append(ring)
    m.part('slide')
    for band,(a,b) in enumerate(zip(rings,rings[1:])):
        for i,material in enumerate(('dark','dark','handguard','edge',
                                     'plastic','edge','handguard','dark')):
            j = (i+1) % len(section)
            points = [a[i],a[j],b[j],b[i]]
            if i == 4:
                uv = [((x-24.8)/32.1, .5-y/3.4) for x,y,z in points]
            else:
                uv = [((x-24.8)/32.1, (6.15-z)/5.26) for x,y,z in points]
            recessed = i in (3,4) and band in (2,3,4)
            if recessed and i == 3:
                material = 'dark' if band == 3 else 'plastic'
            m.poly(points, material, uv=uv, group=f'recess{band}-{i}' if recessed else f'plane{i}')
    for ring,station,direction,material in (
            (rings[0],stations[0],-1,'magazine'), (rings[-1],stations[-1],1,'dark')):
        _,width,bottom,top,_ = station
        uv = [(.5-y/(2*width), (top-z)/(top-bottom)) for _,y,z in ring]
        m.poly(ring, material, [direction,0,0], uv, group='end')


def add_view_sight(m, name, heel, toe, y, half_width, base, tip, material):
    # Flared foot and chamfered corners keep the notch distinct even at low
    # resolution. Only the sloped eye-facing facet carries the painted pip.
    section = [(-1,0), (1,0), (.67,1), (-.67,1)]
    rings = [[(x+rake*h, y+w*half_width, base+h*(tip-base)) for w,h in section]
             for x,rake in ((heel,.35),(toe,-.38))]
    first = len(m.faces)
    m.loft(name,rings,'dark')
    cap_faces = len(section)-2
    for face in range(first+len(section)*2, first+len(section)*2+cap_faces):
        m.materials[face] = material
        m.uvs[face] = [[.5-(m.vertices[i][1]-y)/(2*half_width),
                        (tip-m.vertices[i][2])/(tip-base)] for i in m.faces[face]]


def build_pistol(detail='world'):
    if detail not in ('world', 'view'):
        raise ValueError('detail must be world or view')
    m = Mesh()
    # A shallow frame flows into the grip instead of forming a second tall
    # block under the slide. The long upper body carries the silhouette.
    # Pull the rear forward and narrow it into the backstrap. Beveled lower
    # corners avoid a square shelf directly below the slide's rear face.
    frame_rings=[]
    stations = ((29.0,.8,.0,1.5),(35.5,1.7,-1.4,1.5),(55.5,1.65,.0,1.5))
    if detail == 'view':
        # The swept tang fills the web above the thumb and breaks the square
        # outline of the rear plate where the eye sees the grip in silhouette.
        stations = ((24.1,.66,1.75,2.56),(26.7,.91,.35,1.66),
                    (31.8,2.08,-2.10,1.5),(53.5,1.86,-.06,1.5))
    for x,w,low,top in stations:
        bevel=.4
        if detail == 'view':
            frame_rings.append([(x,-w,top),(x,-w*.74,low),(x,w*.74,low),(x,w,top)])
        else:
            frame_rings.append([(x,-w,top),(x,-w,low+bevel),(x,-w+bevel,low),
                                (x,w-bevel,low),(x,w,low+bevel),(x,w,top)])
    m.loft('frame',frame_rings,'receiver',uv_axes=(0,2))
    m.profile('grip', [(30,-11.2),(27.2,-9.8),(30.6,-.5),(35.3,-.7),
                       (34.5,-3.1),(33.5,-11.2)], 1.8,'grip','grip' if detail == 'view' else 'edge')
    if detail == 'view':
        m.ring_profile('trigger_guard',
                       [(34.4,-1.5),(42.4,-1.0),(42.15,-4.25),(40.25,-6.15),(33.7,-6.2)],
                       [(35.5,-2.5),(41.2,-2.2),(41.0,-3.95),(39.7,-5.05),(34.9,-5.0)], .65)
    else:
        m.ring_profile('trigger_guard', [(34.4,-1.5),(42.4,-1.0),(42.0,-6.1),(33.7,-6.2)],
                       [(35.5,-2.5),(41.2,-2.2),(40.9,-4.9),(34.9,-5.0)], .65)
    rings=[]
    if detail == 'view':
        add_view_slide(m)
        m.profile('trigger', [(38.4,-1.05),(39.5,-1.05),(39.0,-2.7),(37.1,-3.97)],
                  .36,'dark','dark')
    else:
        for x,w,h in ((25.7,1.65,2.0),(27.0,2.05,2.5),
                      (55.5,2.05,2.5),(56.5,1.75,2.15)):
            z=MUZZLE[2]; bevel=.65
            rings.append([(x,-w,z-h+bevel),(x,-w+bevel,z-h),
                          (x,w-bevel,z-h),(x,w,z-h+bevel),
                          (x,w,z+h-bevel),(x,w-bevel,z+h),
                          (x,-w+bevel,z+h),(x,-w,z+h-bevel)])
        m.loft('slide',rings,'handguard',uv_axes=(0,2))
        m.materials[-12:] = ['edge']*12
    m.tube('barrel', [(55.8,0,3.75,.95,.95),(57.1,0,3.75,.95,.95)],
           6, 'dark', caps=(True,True), end_material='bore')
    # A real rear notch and front blade, with an unobstructed common sight ray.
    if detail == 'view':
        for name,y in (('rear_sight_left',1.13),('rear_sight_right',-1.13)):
            add_view_sight(m,name,26.85,29.15,y,.62,5.46,7.03,'rear_dot')
        add_view_sight(m,'front_sight',54.35,55.9,0,.40,5.27,6.70,'front_dot')
        add_pistol_hand(m)
    else:
        m.box('rear_sight_left', (26.4,.55,6.1),(28,1.05,7.0), 'dark')
        m.box('rear_sight_right', (26.4,-1.05,6.1),(28,-.55,7.0), 'dark')
        m.box('front_sight', (54.35,-.25,6.2),(55.05,.25,6.7), 'dark')
    result = m.finish(detail)
    result['anchors'] = dict(muzzle=list(MUZZLE),rear_sight=list(REAR_SIGHT),
                             front_sight=list(FRONT_SIGHT),grip=list(GRIP))
    result.pop('rifle_bounds')
    return result
