"""Local articulation for the ant and spider studies. X forward, ground Z=-24."""

from math import sin, cos, tau, atan2, degrees, hypot
import numpy as np
from insect_mesh import rotation, stride

# Coxa, high joint, planted toe. The rear legs fan out past the abdomen.
LEGS = {
    "ant": [(8, 5, 17, 16, 4, 24, 23), (2, 6, 1, 21, 5, 1, 29), (-4, 4, -17, 17, 4, -24, 24)],
    "spider": [
        (17, 10, 36, 26, 11, 51, 37),
        (10, 13, 20, 37, 15, 26, 54),
        (0, 13, -11, 38, 14, -15, 56),
        (-9, 9, -32, 28, 11, -48, 42),
    ],
}


def turn(pivot, angles, offset=(0, 0, 0)):
    mat = rotation(*angles)
    return mat, np.asarray(pivot) + offset - mat @ pivot


def apply(frame, p):
    mat, delta = frame
    return np.asarray(p) @ mat.T + delta


def chain(parent, child):
    return parent[0] @ child[0], apply(parent, child[1])


def bone(a, b):
    x, y, z = b - a
    pitch, yaw = degrees(atan2(hypot(x, y), z)), degrees(atan2(y, x))
    return rotation(0, pitch, yaw), a, np.linalg.norm(b - a), pitch, yaw


def pose(bug, kind="rest", i=0, count=1):
    ant = bug == "ant"
    run = kind == "run"
    moving = kind == "walk" or run
    phase = (2 if run else 1) * i / count if kind != "death" else 0
    wave = tau * phase
    sway = sin(wave)
    roll = pitch = lateral = reach = gape = flinch = 0
    bob = sin(wave)
    if moving:
        bob = -(1.8 if run else 1.05) * cos(2 * wave)
        roll = (6 if run else 3) * sway
        lateral = (2.25 if run else 1.3) * sway
        pitch = (4 if run else 2.5) * sin(2 * wave)
    if kind == "attack":
        # Gameplay damage is on frame 36 (attack04).
        # Account for the hooked spider fangs when winding up before the hit.
        reach = (0, -1.6, -3.8, -5 if ant else -6.6, 7.5, 4, 0.7, 0)[i]
        gape = (0, 0.38, 0.8, 1, 0, 0.12, 0.06, 0)[i]
        bob = (0, 0.45, 1.7, 3, -1.8, -0.8, 0.15, 0)[i]
        pitch = (0, -4, -10, -16, 10, 6, -2, 0)[i]
    if kind == "pain":
        flinch = (0, 1, -0.46, 0)[i]
        roll, pitch, lateral, bob = 13 * flinch, -7 * flinch, 3 * flinch, -3 * abs(flinch)
        reach = -4 * abs(flinch)
    shift = reach * (0.43 if ant else 1)
    body = turn((0, 0, 0), (roll, pitch, 0), (shift, lateral, bob))
    rear = turn(
        (-9, 0, -3),
        (-roll * 0.48, -pitch * 0.4 + (5 if ant else 2.5) * sway, (-7 if ant else -4) * sway + 10 * flinch),
    )
    scan = (10 if kind == "idle" else -4) * sway
    head = turn((12, 0, -1), (-roll * 0.38, -1.36 * reach, scan - 16 * flinch), (reach - shift, 0, 0))
    face = chain(body, head) if ant else body
    solid = {"Body": body, "Head": face, "Hind": chain(body, rear)}
    bones = {}
    for side, s in [("L", 1), ("R", -1)]:
        pivot = (24, s * 5, -4) if ant else (23, s * 5.6, -4)
        solid["Bite" + side] = chain(face, turn(pivot, (0, -6 * gape, s * (36 if ant else 28) * gape)))
        if ant:
            sweep = sin(wave + s * 1.05) if kind != "rest" else 0
            flick = sin(2 * wave + s * 1.3 - 0.5) if kind != "rest" else 0
            solid["Antenna" + side] = chain(
                face, turn((22, s * 4.7, 5.4), (0, -10 * flick + 3 * reach, s * (12 * sweep + 9 * gape)))
            )
        else:
            feel = sin(2 * wave + s * 0.8) if kind != "rest" else 0
            solid["Palp" + side] = chain(
                face, turn((18, s * 10, -4), (0, 8 * feel, s * (12 * gape + 5 * feel)))
            )
        for idx, (x, y, kx, ky, kz, fx, fy) in enumerate(LEGS[bug]):
            step = lift = flare = 0
            if moving:
                t = phase + 0.5 * ((idx + (s == 1)) % 2) - (0 if ant else 0.055 * idx)
                step, lift = stride(
                    t,
                    (30 if run else 21) if ant else (38 if run else 25),
                    (10 if run else 6.8) - 0.4 * idx,
                    stance=0.58 if ant else 0.63,
                )
            if idx == 0:
                lift += gape * (6 if ant else 17)
                step += reach * 0.8
                flare += gape * (2 if ant else 7)
            if idx == 1:
                flare += gape * 2
            flare += 2.5 * abs(flinch)
            lift += 4 * max(0, s * flinch)
            root = apply(body, [x, s * y, -3])
            joint = np.array(
                [
                    kx + 0.55 * step + 0.26 * shift,
                    s * (ky + 0.55 * flare) + 0.52 * lateral,
                    kz + 0.5 * bob + 0.39 * lift + s * flinch,
                ]
            )
            foot = np.array([fx + step, s * (fy + flare), (-22.5 if ant else -22.1) + lift])
            tag = side + str(idx)
            bones["Upper" + tag] = bone(root, joint)
            bones["Lower" + tag] = bone(joint, foot)
            solid["Toe" + tag] = (np.eye(3), foot - [fx, s * fy, -22.5 if ant else -22.1])
    return solid, bones


def name_key(name, transforms):
    return max((s for s in transforms if name.startswith(s)), key=len)


def deform(name, xyz, rest, current):
    solid, bones = current
    if name not in bones:
        return apply(solid[name_key(name, solid)], xyz)
    ref, origin, span, *_ = rest[1][name]
    mat, offset, length, *_ = bones[name]
    local = (xyz - origin) @ ref
    local[:, 2] *= length / span
    return local @ mat.T + offset


def corpse(bug, xyz, index):
    t = min(index / 5, 1)
    p = xyz @ rotation(180 * t * t * (3 - 2 * t)).T
    p[:, 2] += -24 - p[:, 2].min()
    return p
