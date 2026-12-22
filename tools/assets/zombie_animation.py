"""Bake the molded Sculta parts into the game's MD2 frame sequences."""

from math import acos, atan2, cos, degrees, hypot, pi, sin
from typing import NamedTuple

import numpy as np


# Same slots as src/game/monster/misc/player.h, then the cast and extra strikes.
CLIPS = (
    ("stand", 40), ("run", 6), ("attack", 8), ("pain1", 4), ("pain2", 4),
    ("pain3", 4), ("jump", 6), ("flip", 12), ("salute", 11), ("taunt", 17),
    ("wave", 11), ("point", 12), ("crstnd", 19), ("crwalk", 6), ("crattak", 9),
    ("crpain", 4), ("crdeath", 5), ("death1", 6), ("death2", 6), ("death3", 8),
    ("throw", 8), ("left", 8), ("paired", 8),
)


def turn(points, pivot, roll=0, pitch=0, yaw=0):
    """Right-handed rotations around the original X, Y and Z axes in degrees."""
    x, y, z = np.radians((roll, pitch, yaw))
    a, b, c, d, e, f = cos(x), sin(x), cos(y), sin(y), cos(z), sin(z)
    rotation = np.array(((e*c, e*d*b-f*a, e*d*a+f*b),
                         (f*c, f*d*b+e*a, f*d*a-e*b),
                         (-d, c*b, c*a)))
    return (points - pivot) @ rotation.T + pivot


class Pose(NamedTuple):
    """One server tick. All angles in degrees, relative to the pelvis."""
    pelvis: tuple   # world roll, pitch, yaw
    chest: tuple    # roll, pitch, yaw
    head: tuple     # relative to the chest
    left_leg: tuple  # thigh, shin and boot pitches, outward splay
    right_leg: tuple
    left_arm: tuple  # shoulder lift, forearm pitch, outward spread, yaw
    right_arm: tuple


def falls(heavy):
    # Keep the upper body moving after the hips hit. The big fists land
    # earlier than the claws and the broad shoulders take more of the load.
    clips = {
        # Back slap. Arch first, lose the heels, then kick on impact.
        "death1": (
            Pose((0, 0, 0), (-5, -9, -13), (7, -23, 18),
                 (-17, 1, 0, 0), (5, 18, 0, 0),
                 (47, -45, 24, 7), (11, -29, 27, -17)),
            Pose((0, -12, 2), (-9, -20, -6), (13, -19, 28),
                 (-24, 11, 12, 6), (18, 32, 14, 0),
                 (71, -56, 39, 9), (38, -42, 49, -18)),
            Pose((0, -54, 5), (-6, -10, 6), (10, 12, 13),
                 (-29, 17, 28, 13), (12, 41, 36, 4),
                 (64, -37, 63, 6), (29, -24, 77, -8)),
            Pose((0, -89, 9), (0, -13, 1), (-4, 9, -24),
                 (-44, -12, -2, 19), (-16, 4, 11, 11),
                 (12, 38, 97, 0), (-11, 64, 62, 0)),
            Pose((0, -81, 10), (1, 3, 2), (-10, 15, -42),
                 (-60, 28, 17, 26), (-16, -4, 3, 6),
                 (1, 66, 116, 0), (-5, 72, 45, 0)),
            Pose((0, -88, 10), (-1, -15, -1), (0, -26, -58),
                 (-41, 41, 27, 34), (1, 6, 14, 4),
                 (-8, 93, 122, 1), (-16, 103, 50, -5)),
        ),
        # Corkscrew onto the right shoulder. The lower arm shoots out
        # to break the fall, the other wraps across the ribs.
        "death2": (
            Pose((0, 0, 0), (7, 8, 19), (17, -11, 24),
                 (-19, 3, 0, 0), (0, 18, 0, 1),
                 (13, -17, 32, 25), (38, -42, 11, 26)),
            Pose((9, 0, -8), (17, 14, 27), (21, 4, 8),
                 (-13, 10, 12, 4), (-33, 48, 21, 1),
                 (-15, 18, 61, 6), (49, -17, 5, 24)),
            Pose((37, 0, -17), (16, 17, 19), (9, 19, -15),
                 (-14, 20, 27, 19), (-46, 53, 33, 5),
                 (-21, 47, 89, 2), (66, -4, 3, 6)),
            Pose((69, 0, -13), (26, 11, 8), (4, 12, -18),
                 (-48, 13, 23, 23), (-19, 34, 25, 13),
                 (-5, 26, 71, 0), (77, -6, 0, 1)),
            Pose((77, 0, -10), (26, 9, -4), (-6, 1, -23),
                 (-78, 16, 7, -17), (0, 27, 33, 2),
                 (14, 1, 22, -25), (83, -12, 0, 2)),
            Pose((81, -3, -10), (29, 12, -4), (15, 16, -16),
                 (-69, 19, 22, -49), (-3, 19, 31, 2),
                 (14, 25, -8, -46), (74, -9, -3, 11)),
        ),
        # Knees give way, a last grab, then the bracing arm folds.
        "death3": (
            Pose((0, 0, 0), (4, 21, -14), (-4, 14, -13),
                 (-24, 12, 0, 0), (-3, 25, 5, 0),
                 (25, -7, 18, 3), (-13, 26, 23, -5)),
            Pose((0, 0, 0), (7, 28, -23), (7, 22, -7),
                 (-46, 30, 4, 3), (-6, 54, 23, 4),
                 (8, 32, 21, 4), (-28, 56, 25, -6)),
            Pose((0, 0, 0), (5, 14, -17), (14, -9, 4),
                 (-57, 51, 17, 6), (3, 81, 45, 10),
                 (22, -11, 12, 0), (-9, 22, 24, 0)),
            Pose((0, 10, 0), (-2, -9, -3), (9, -28, 11),
                 (-35, 73, 45, 8), (1, 83, 51, 12),
                 (41, -28, 10, -3), (35, -35, 18, -4)),
            Pose((0, 31, -1), (-7, 1, 13), (-5, -25, -12),
                 (-24, 56, 37, 9), (-6, 65, 40, 15),
                 (51, -5, 6, 3), (74, -29, 18, -6)),
            Pose((0, 56, -2), (-8, 6, 11), (-5, -20, -34),
                 (-15, 40, 26, 13), (1, 56, 29, 18),
                 (30, -30, 23, 5), (118, -51, 22, -7)),
            Pose((0, 78, -4), (-3, 9, 1), (3, 5, -66),
                 (-8, 15, 22, 19), (2, 49, 42, 10),
                 (-2, -76, 63, 16), (144, -86, 14, -6)),
            Pose((2, 77, -5), (0, 13, 0), (1, 0, -79),
                 (-10, 11, 26, 25), (-1, 9, 24, 7),
                 (-8, -80, 64, 17), (142, -85, 7, -9)),
        ),
        # From a crouch fold over the knees, hands trailing behind.
        "crdeath": (
            Pose((0, 0, 0), (-7, 8, -15), (-9, -23, 26),
                 (-60, 53, 2, 4), (-51, 62, 7, 8),
                 (39, -32, 23, 6), (16, -19, 35, -16)),
            Pose((0, 0, 0), (-11, 32, -19), (3, 5, 13),
                 (-55, 74, 32, 8), (-39, 78, 26, 9),
                 (5, 11, 36, 12), (-13, 33, 43, -12)),
            Pose((0, 15, 0), (-14, 44, -20), (8, 14, 23),
                 (-64, 64, 36, 13), (-53, 73, 44, 8),
                 (-27, 57, 42, 5), (-29, 75, 31, -4)),
            Pose((0, 33, 0), (-7, 64, -22), (4, 15, 48),
                 (-76, 49, 24, 10), (-71, 52, 32, 11),
                 (-23, 87, 45, 2), (-8, 75, 42, -1)),
            Pose((2, 30, 0), (-5, 67, -23), (1, 14, 62),
                 (-77, 54, 27, 11), (-75, 56, 35, 13),
                 (-10, 77, 44, 0), (0, 54, 49, 3)),
        ),
    }

    if heavy:
        # A wider, harder landing. The back hits before the heels.
        a, b, c, d, e, _ = clips["death1"]
        clips["death1"] = (
            a._replace(chest=(6, -5, -16), left_arm=(7, -28, 32, 6)),
            b._replace(left_arm=(24, -49, 66, 10), right_arm=(33, -58, 42, -12)),
            c._replace(pelvis=(0, -47, 4), left_arm=(19, -4, 98, 7)),
            d._replace(pelvis=(0, -78, 6), chest=(0, -17, 0),
                       left_leg=(-32, 8, 14, 9), right_leg=(-39, -4, 6, 6)),
            e._replace(chest=(1, -2, 2), left_arm=(4, 42, 90, 0), right_leg=(-47, 21, 15, 17)),
            Pose((5, -69, 9), (0, -23, 0), (10, -30, -51),
                 (-8, 2, 16, 16), (-23, 29, 23, 22),
                 (-15, 87, 84, 2), (-19, 81, 28, -2)),
        )
        # Let the massive shoulder stop the roll while the legs swing down.
        a, b, c, d, e, _ = clips["death2"]
        clips["death2"] = (
            a, b, c._replace(left_arm=(-12, 39, 57, 4)),
            d._replace(pelvis=(57, 0, -9), chest=(26, 11, -5),
                       left_arm=(7, 17, 28, -9), right_arm=(99, -31, 3, 12)),
            e._replace(pelvis=(62, 3, -6), chest=(28, 9, -27), head=(4, -8, -13),
                       left_arm=(26, 3, -4, -29), right_arm=(134, -64, -4, 32)),
            Pose((66, 5, -4), (29, 9, -46), (9, 0, -24),
                 (-59, 8, 25, -36), (0, 17, 28, 0),
                 (29, 12, -21, -31), (160, -90, -3, 48)),
        )
        *kneel, brace, land, rest = clips["death3"]
        clips["death3"] = (
            *kneel, brace._replace(pelvis=(1, 54, -2), chest=(-8, 3, 11), left_arm=(17, -36, 33, 8)),
            land._replace(pelvis=(3, 59, -4), chest=(1, 11, 1), right_arm=(120, -84, 39, -9)),
            rest._replace(pelvis=(2, 64, -5), chest=(0, 14, 0),
                          left_arm=(-2, -70, 64, 16), right_arm=(126, -101, 51, -7)),
        )
        a, b, c, d, e = clips["crdeath"]
        clips["crdeath"] = (
            a, b._replace(left_arm=(-13, 0, 39, 9)),
            c._replace(left_arm=(-33, 61, 50, 4), right_arm=(-8, 48, 47, -5)),
            d._replace(pelvis=(1, 29, 0), chest=(-7, 40, -20), left_arm=(-11, 67, 55, 5),
                       right_arm=(6, 57, 45, 4)),
            e._replace(pelvis=(2, 27, 0), chest=(-4, 42, -22), left_arm=(-9, 70, 54, 5),
                       right_arm=(10, 51, 44, 3)),
        )
    return clips


def plant(hip, knee, ankle, x, drop, toe=0):
    """Solve the two pitches in the stride plane for a target boot position."""
    def segment(a, b):
        dx, dz = b[0]-a[0], a[2]-b[2]
        return hypot(dx, dz), atan2(-dx, dz)

    upper, thigh = segment(hip, knee)
    lower, shin = segment(knee, ankle)
    distance, axis = segment(hip, (ankle[0]+x, 0, ankle[2]+drop))

    def angle(a, b):
        return acos(max(-1, min(1, (a*a + distance*distance - b*b) / (2*a*distance))))

    return degrees(axis-angle(upper, lower)-thigh), degrees(axis+angle(lower, upper)-shin), toe, 0


def action(clip, i, count, heavy, hip, knee, ankle):
    phase = 2*pi*i/count
    gesture = sin(pi*i/(count-1))
    crouch = clip.startswith("cr")
    running = clip in ("run", "crwalk")
    idle = clip in ("stand", "crstnd")
    stride = cos(phase) if running else 0
    breath = sin(phase) if idle else 0
    sway = sin(phase*2) if idle else 0
    # A quick double take between long breaths. Lead with the eyes, let
    # the shoulders follow, and leave the claws hanging for another tick.
    twitch = max(0, sin(phase*2-1.4))**8 if idle else 0
    leap = (0.45, 1, .7, .34, .1, 0)[i] if clip == "jump" else 0
    land = (0, 0, .4, 1, .35, 0)[i] if clip == "jump" else 0
    hit = (.84, 1, .38, 0)[i] if "pain" in clip else 0
    side = {"pain1": -1, "pain2": 1, "crpain": 1}.get(clip, 0)
    strike = clip in ("attack", "crattak", "left", "paired")
    paired = clip == "paired" and not heavy
    uppercut = clip == "paired" and heavy
    lead = 1 if clip == "left" else -1
    cast = clip == "throw"
    drop = 12 if crouch else (0 if heavy else .48)
    drop += (.72 if heavy else .4)*breath**2 + 2*hit + 4*land
    twist = 0 if heavy or crouch else -9
    lean = 22 if crouch else (5 if heavy else 9)
    roll = 0
    if idle:
        lean += 4*breath + 2*twitch
        twist += 6*sway
        roll += (3 if heavy else 5)*breath
    if running:
        drop = (11, 12.5, 11)[i%3] if crouch else (2.6, 4.3 if heavy else 3.5, 2)[i%3]
        twist += (14 if heavy else 10)*stride
        roll += (6 if heavy else 9)*sin(phase+.4)
        lean += (2 if crouch else 8) - 3*cos(2*phase)
    if hit:
        twist += side*24*hit
        roll += side*13*hit
        lean += (-19 if side else 18)*hit
    lean += 8*leap + 13*land
    # Keys 1–6 play with the view model. Hit on 3, then carry the
    # shoulders through the target before the next swing on tick 6.
    if paired:
        drop += (0, 2, 0, 2, 5, 2, .5, 0)[i]
        lean += (0, -15, -23, 11, 29, 15, 4, 0)[i]
        twist += (0, 5, 9, 9, 9, 6, 3, 0)[i]
    elif uppercut:
        drop += (0, 5, 8, 1, 0, 1, .5, 0)[i]
        lean += (0, 12, 21, 6, -12, -6, 0, 0)[i]
        twist += (0, -22, -33, 23, 42, 29, 9, 0)[i]
        roll += (0, 10, 16, 0, -15, -9, -3, 0)[i]
    elif strike:
        drop += (0, 2.5, .5, 1, 3, 2, .7, 0, 0)[i]
        lean += (0, -14, -6, 7, 18-9*crouch, 10, 4, 0, 0)[i]
        twist = -lead*(0, -38, -22, 25, 45, 25, 7, 0, 0)[i] + twist*(1, .5, 0, 0, 0, .5, 1, 1, 1)[i]
        roll -= lead*(0, 12, 6, -4, -12, -6, 0, 0, 0)[i]
    if cast:
        # Coil over the rear foot, snap forward, then let the weight
        # drag the throwing shoulder down and across the opposite knee.
        lean += (0, -23, 10, 31, 39, 24, 7, 0)[i]
        twist += (0, -42, 22, 47, 54, 27, 8, 0)[i]
        roll += (0, -12, -9, 9, 17, 10, 2, 0)[i]
        drop += (0, 3, 0, 4, 6, 3, 1, 0)[i]
    if clip == "taunt":
        lean += 21*gesture*sin(2*phase)
        roll += 8*gesture*cos(phase)

    def leg(s):
        # The thicker pant cuffs limit deep knee flexion on the heavy.
        depth = min(drop, 10) if heavy and crouch else drop
        if running:
            # Contact, compression, toe-off, trailing leg, knee drive, reach.
            j = (i + (3 if s < 0 else 0)) % 6
            x = (10, 0, -10, -14, -6, 6)[j]
            up = (0, 0, 1.6, 6, 10, 5)[j]
            toe = (-7, 0, 18, 38, 26, 4)[j]
            if crouch:
                x, up, toe = x*.55, up*.33, toe*.45
            return plant(hip, knee, ankle, x, depth + up, toe)
        # Keep the feet planted through the weight transfer and recovery.
        x = s*(2.5 if crouch else (3 if heavy else 4))
        if leap:
            x += (4 if s > 0 else -12)*leap
        return plant(hip, knee, ankle, x, depth + (10 if s > 0 else 3)*leap, 28*leap)

    def arm(s):
        if heavy:
            lift, bend, spread, sweep = 4+4*s, -5-34*crouch, 9, s*5
        else:
            lift, bend, spread, sweep = 24+15*s, -19-16*s, 9, -s*4
        if idle:
            lift += 8*breath + 4*s*sway
            bend -= 9*sin(phase-.25) + 8*twitch
            spread += 5*sway + 5*twitch
        if running:
            lift -= (39 if heavy else 31)*s*stride
            bend += (22 if heavy else 19)*s*cos(phase-.6)
            if not heavy and s < 0:
                # Leave the dragging claw a beat behind the lead hand.
                bend += 24*(1-stride)*.5
            spread += 7+6*s*sin(phase)
        lift -= (13+side*s*16)*hit
        bend += (19+side*s*28)*hit
        spread += 23*hit
        lift += (32-20*s)*leap - 14*land
        spread += (24+10*s)*leap + 12*land
        bend -= 14*leap
        if cast and 0 < i < 7:
            if s < 0:
                return ((127, -97, -34, 12), (104, -24, 4, -5),
                        (81, -8, 7, 13), (52, -13, 15, 29),
                        (15, 4, 19, 15), (-6, 0, 13, 2))[i-1]
            return ((65, -13, 11, 28), (23, -8, 33, 29),
                    (-28, 17, 49, 16), (-37, 29, 46, 9),
                    (-19, 17, 26, 5), (2, 2, 14, 5))[i-1]
        if paired and 0 < i < 7:
            lift, bend, spread, sweep = (
                (41, -51, 36, 39), (96, -64, 8, 35),
                (84, -18, 6, -9), (65, 9, 8, -8),
                (27, 16, 24, 5), (21, -12, 16, 2))[i-1]
            return lift, bend, spread, s*sweep
        if uppercut and s < 0 and 0 < i < 7:
            return ((-18, -9, 24, -7), (4, 0, 20, -5),
                    (54, -40, 7, 1), (96, -72, 0, 4),
                    (65, -46, 10, -7), (21, -16, 13, -7))[i-1]
        if strike and s == lead and 0 < i < 7:
            if heavy:
                lift, bend, spread, sweep = (
                    (-36, -33, 29, 21), (20, -31, 21, 13),
                    (76, -11, 5, 2+7*crouch), (64, -2, 9, -6),
                    (33, 11, 17, -9), (8, 3, 14, 2))[i-1]
            else:
                lift, bend, spread, sweep = (
                    (4, -57, 35, 42), (64, -65, 17, 53),
                    (72, -9, 5, 14+11*crouch), (65, 8, 5, -34),
                    (35, 21, 14, -21), (23, -5, 16, -4))[i-1]
            return lift, bend, spread, s*sweep
        elif strike:
            lift += (0, 27, 10, -30, -42, -25, -8, 0, 0)[i]
            bend += (0, -6, 7, 34, 53, 41, 12, 0, 0)[i]
            spread += (0, 11, 19, 31, 20, 8, 2, 0, 0)[i]
        if clip in ("salute", "wave", "point", "flip") and s < 0:
            lift += gesture * (59 if clip == "point" else 88)
            bend += gesture * (13 if clip == "point" else -56)
            sweep += (28*sin(2*phase) if clip == "wave" else 14)*gesture
        if clip == "taunt":
            lift += 49*gesture
            spread += 48*gesture
            bend -= 25*gesture
        return lift, bend, spread, sweep

    tilt = (0 if heavy else -9) - .5*roll + 9*sway - 12*twitch + 10*side*hit
    nod = -.72*lean + 8*twitch + 14*hit - 6*leap
    look = -.72*twist + 13*breath - 20*twitch
    return Pose((0, 0, 0), (roll, lean, twist), (tilt, nod, look),
                leg(1), leg(-1), arm(1), arm(-1))


def player(rest, names, heavy):
    """Two-link legs, shoulder/elbow chains, chest and independent neck."""
    hip, knee, ankle, shoulder, elbow, neck = (
        ((-1, 5.5, 2), (2, 7.14, -10), (-1.71, 8, -19),
         (0, 16, 26), (4, 19, 10), (9, 0, 31)) if heavy else
        ((0, 3, 1), (0.83, 4.45, -8.3), (-1.28, 6.04, -20),
         (0, 6.05, 16.6), (2.38, 7.69, 7.5), (2.6, 0, 21.4))
    )
    groups = {}
    torso = np.ones(len(rest), dtype=bool)
    for side in ("L", "R"):
        for joint in ("Thigh", "Shin", "Boot", "Arm", "Fore"):
            groups[side + joint] = np.char.startswith(names, side + joint)
        leg = names == side + "Leg"
        groups[side + "Thigh"] |= leg & (rest[:, 2] > knee[2])
        groups[side + "Knee"] = leg & (rest[:, 2] == knee[2])
        groups[side + "Shin"] |= leg & (rest[:, 2] < knee[2])
        if not groups[side + "Knee"].any():
            raise ValueError(f"{side} leg is missing its bend ring at {knee[2]}")
        for joint in ("Thigh", "Knee", "Shin", "Boot"):
            torso &= ~groups[side + joint]
    head = np.char.startswith(names, "Head")

    deaths = falls(heavy)
    for clip, count in CLIPS:
        for i in range(count):
            key = (deaths[clip][i] if clip in deaths else
                   action(clip, i, count, heavy, hip, knee, ankle))
            pose = rest.copy()
            for side, s, leg, arm in (("L", 1, key.left_leg, key.left_arm),
                                      ("R", -1, key.right_leg, key.right_arm)):
                def mirror(point):
                    return (point[0], s*point[1], point[2])

                thigh, shin, boot, splay = leg
                for part in ("Boot", "Shin", "Knee", "Thigh"):
                    ids = groups[side + part]
                    if part == "Boot":
                        pose[ids] = turn(pose[ids], mirror(ankle), pitch=boot-shin)
                    if part != "Thigh":
                        # Bisect the bend at the central ring of the continuous trouser leg.
                        flex = (shin-thigh) * (0.5 if part == "Knee" else 1)
                        pose[ids] = turn(pose[ids], mirror(knee), pitch=flex)
                    pose[ids] = turn(pose[ids], mirror(hip), pitch=thigh)
                    if splay:
                        pose[ids] = turn(pose[ids], mirror(hip), roll=s*splay)

                # Pitch first, then swing the entire bent limb out of the
                # sagittal plane. Keep the elbow and cuff together throughout.
                lift, bend, spread, sweep = arm
                fore = groups[side + "Fore"]
                pose[fore] = turn(pose[fore], mirror(elbow), pitch=bend+lift)
                for limb in (fore, groups[side + "Arm"]):
                    shoulder_pivot = mirror(shoulder)
                    local = turn(pose[limb], shoulder_pivot, pitch=-lift)
                    pose[limb] = turn(local, shoulder_pivot, s*spread, yaw=sweep)

            pose[head] = turn(pose[head], neck, *key.head)
            pose[torso] = turn(pose[torso], (0, 0, 1), *key.chest)
            if clip in deaths:
                pose = turn(pose, (0, 0, 1), *key.pelvis)
            # Physics supplies world displacement, including the jump arc.
            pose[:, 2] -= pose[:, 2].min() + 24
            label = "uppercut" if heavy and clip == "paired" else clip
            yield f"{label}{i+1:02d}", pose


def claws(rest, groups):
    """Three six-frame cuts following the knife's contact frames 3, 9 and 15."""
    spread = .65
    rest = rest.copy()
    rest[groups["L"], 1] += spread
    rest[groups["R"], 1] -= spread
    yield "ready", rest
    for cut in range(3):
        for i in range(6):
            pose = rest.copy()
            for side, s in (("L", 1), ("R", -1)):
                ids = groups[side]
                if cut == 0 or (s < 0) == (cut == 1):
                    # Frame the reticle on the paired cut. A single claw can
                    # sweep past it while the other hand pulls out of the way.
                    yaw = s * (10, 17, -8, -14, -6, 0)[i]
                    pitch = (-9, -25, -6, 22, 12, 0)[i]
                    roll = s * (12, 24, 0, -31, -18, 0)[i]
                    if cut:
                        yaw = s * (16, 25, -16, -53, -22, 0)[i]
                        pitch = (-7, -20, -6, 3, 12, 0)[i]
                        roll = s * (17, 37, 0, -38, -19, 0)[i]
                    pose[ids] = turn(pose[ids], (3, s*(9+spread), -12), roll, pitch, yaw)
                    pose[ids] += ((-1, 0, 0), (-2, 0, 1), (7, 0, 2),
                                  (6, 0, 0), (2, 0, -2), (0, 0, 0))[i]
                else:
                    pose[ids, 1] += s * (0, 1, 3, 5, 2.5, 0)[i]
                    pose[ids, 2] -= (1, 3, 5, 5, 2, 0)[i]
            yield f"slash{cut+1}_{i+1}", pose


def fists(rest, names):
    """Raise the Monstrosity's fists into a guard and drive each punch from the elbow."""
    hands = []
    for side, s in (("L", 1), ("R", -1)):
        ids = np.char.startswith(names, side)
        hand = rest[ids] - (17.5, s*17.5, 5.45)
        # Extend the cuff's rear contour below the camera throughout the strike.
        hand[hand[:, 0] < -17] -= (11, 0, 8)
        hands.append((ids, s, hand*.59))

    # Each pose describes the center of the fist, roll, pitch and inward yaw.
    guard = (14.5, 9, -5.87, -25, -44, 28)
    right = ((12, 10, -6, -14, -40, 17), (11, 11, -5, 1, -27, 10),
             (24, 1.4, -1.1, 12, -13, 24), (23, -1.6, -1.6, 3, -11, 29),
             (17, 5, -3.7, -10, -26, 20), guard)
    left = ((12, 10, -5, -13, -36, 18), (14, 10, -3, 0, -22, 12),
            (25, 1, -1, 6, -11, 18), (21, .5, -.4, 8, -19, 21),
            (16, 6, -3.5, -9, -26, 19), guard)
    uppercut = ((12, 8, -8, 16, -42, 11), (14, 6, -10, 69, -46, 14),
                (19, 1, -2, 106, -48, 21), (20, 0, 2.5, 112, -50, 21),
                (16, 5, -1, 45, -44, 20), guard)
    # The left hand sights downrange, then pulls back as the right
    # comes over the shoulder and sweeps across the body.
    throw = ((13, 10, 6, -14, -67, 8), (25, 2, 3, 24, -21, 18),
             (24, -5, -2, 53, -8, 36), (19, -6, -7, 69, 7, 44),
             (15, 2, -9, 10, -18, 21), guard)
    brace = ((22, 6, -2, 11, -24, 22), (16, 10, -6, -5, -32, 19),
             (12, 16, -8, -23, -41, 16), (12, 17, -7, -28, -48, 17),
             (14, 10, -6, -27, -45, 23), guard)
    yield_groups = (("guard", 0, (guard,)), ("cross", -1, right),
                    ("jab", 1, left), ("uppercut", -1, uppercut), ("throw", -1, throw))
    for label, active, sequence in yield_groups:
        for i, key in enumerate(sequence):
            pose = rest.copy()
            for ids, s, hand in hands:
                x, y, z, roll, pitch, yaw = key if active == s else guard
                if label == "throw" and s > 0:
                    x, y, z, roll, pitch, yaw = brace[i]
                elif active and s != active:
                    y += (0, .5, 1.4, 1.3, .6, 0)[i]
                    z -= (0, 1, 1.5, 1, .5, 0)[i]
                pose[ids] = turn(hand, (0, 0, 0), -s*roll, pitch, -s*yaw) + (x, s*y, z)
            yield (f"{label}{i+1}" if active else label), pose


def vr_fist(rest, s):
    """Track the grip center while rolling the knuckles into contact."""
    grip = (0, 0, 0)
    local = (rest - (17.5, s*17.5, 5.45))*.265
    yield "guard", turn(local, grip, -s*90, -5, s*14)
    yield "strike", turn(local, grip, -s*59, -3, s*9)


def vr_hand(rest, names, side):
    """Place one hand at the existing controller grip, thumb up, 32 units/metre."""
    s = 1 if side == "L" else -1
    palm = np.array((14.2, s*8.8, -5.5))
    points = rest.copy()
    # End the forearm at the rolled cuff so it cannot clip the player's elbow.
    back = (names == side+"Arm") & (points[:, 0] < 1)
    points[back] = (points[back] - (0, 9.7*s, -15.8))*.68 + (5.64, 9.2*s, -10.46)
    origin = np.zeros(3)
    local = turn(points - palm, origin, pitch=21)
    local = turn(local, origin, roll=-90*s)*.38 + (0, .47*s, 0)
    yield "ready", local
    attack = local.copy()
    for finger, degrees in (("Index", 23), ("Middle", 30), ("Little", 38), ("Thumb", -19)):
        ids = np.char.startswith(names, side+finger)
        hinge = local[ids][local[ids, 0].argmin()]
        attack[ids] = turn(local[ids], hinge, yaw=-s*degrees,
                           pitch=17 if finger == "Thumb" else 0)
    yield "strike", attack


def animate(model, rest, names):
    if model in ("body", "monster"):
        yield from player(rest, names, model == "monster")
    elif model in ("left", "right"):
        yield from vr_hand(rest, names, "L" if model == "left" else "R")
    elif model in ("fist_l", "fist_r"):
        yield from vr_fist(rest, 1 if model == "fist_l" else -1)
    elif model == "fists":
        yield from fists(rest, names)
    elif model in ("claws", "wings"):
        groups = {side: np.char.startswith(names, side) for side in ("L", "R")}
        if model == "claws":
            yield from claws(rest, groups)
        else:
            for i in range(8):
                phase = 2*pi*i/8
                pose = rest.copy()
                for side, s in (("L", 1), ("R", -1)):
                    ids = groups[side]
                    # Tip lags the inner wing on the recovery stroke.
                    pose[ids] = turn(pose[ids], (-5, 2*s, 13),
                                     s*27*sin(phase), yaw=s*(11+12*cos(phase)))
                    pose[ids, 2] -= cos(phase)*4*(rest[ids, 1]/43)**2
                yield f"flap{i+1}", pose
    elif model == "sinew":
        for length in range(1, 49):
            yield f"cord{length}", rest * (length / 48, 1, 1)
    elif model == "grabber":
        for i, angle in enumerate((-9, -6, 2, 9, 2, -6)):
            pose = rest.copy()
            for j, key in enumerate("ABCD"):
                ids = np.char.startswith(names, key)
                local = turn(rest[ids], (0, 0, 0), roll=-90*j)
                local = turn(local, (3, 0, 3.5), pitch=angle)
                pose[ids] = turn(local, (0, 0, 0), roll=90*j)
            yield f"snap{i+1}", pose
    else:
        yield model, rest
