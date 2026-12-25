"""The Matriarch: about 17 metres tall, 8 legs, 10 arms, a neck like a swan's, and a face that is almost human.

From her left she is a mother: two gigantic human limbs, a belly with her young in it, and arms that hold it.
From her right she is a spider: five legs like sticks, ribs, a spine, and small arms that never stop feeling around.

X is to her right, Y is ahead, Z is up. The origin is on the ground below the middle of her legs. This is not how
she stands around: every limb is kept clear of the others here, so that the skin doesn't grow together.
"""

import math
import sys

import numpy as np

from Limbs import Skeleton, arm, ball, begin, between, hand, nail, rolls, smooth, stilt
from Sculpt import CREASE, CUT, GROOVE, LIPS, RIDGE, Sculpture, along, noise, spline, turn, unit

# The opening of the belly, on her left. It is a drop that lies on its side: round behind, and pointed at the front.
POUCH = np.array([-2.20, -4.35, 11.05])                            # The middle of the round part
POUCH_LONG = unit([0.0, -math.cos(0.16), math.sin(0.16)])          # From the tip to the round part
POUCH_HIGH = unit([0.0, math.sin(0.16), math.cos(0.16)])
POUCH_ROUND, POUCH_TIP, POUCH_FRONT = 2.20, 0.42, 3.70             # How large the two ends are, and how far apart

HEAD = np.array([0.0, 9.86, 10.92])       # The middle of the skull
HEAD_UP = unit([0.0, -0.13, 0.99])        # From the chin to where the neck comes in
FACE = unit([0.0, 0.99, 0.13])            # Where she looks
HEAD_SIZE = 1.60                           # Half of its height

NECK = [(0, 1.0, 13.55), (0, 2.7, 14.15), (0, 4.3, 15.00), (0, 5.9, 15.48), (0, 7.4, 15.32), (0, 8.6, 14.60), (0, 9.35, 13.60), (0, 9.72, 12.55), (0, 9.84, 11.6)]
NECK_WIDTH = [1.95, 1.74, 1.46, 1.28, 1.20, 1.12, 1.03, 0.98, 0.82]


def head(p):
    """From the face to the world: x to her right, y up, z out of the face. 1 is half the height of the head."""
    p = np.asarray(p, float) * HEAD_SIZE
    return HEAD + p[..., 0:1] * np.array([1.0, 0, 0]) + p[..., 1:2] * HEAD_UP + p[..., 2:3] * FACE


def pouch(angle, size=1.0, out=0.0):
    """A place on the edge of the belly's opening. 0 is behind, a quarter turn is above, half a turn is the tip."""
    angle = np.asarray(angle, float)
    # Two circles, and the two lines that touch both
    lean = math.asin((POUCH_ROUND - POUCH_TIP) / POUCH_FRONT)
    grow = (size - 1.0) * 2.5
    flip = np.mod(angle + math.pi, 2 * math.pi) - math.pi
    side, a = np.sign(flip) + (flip == 0), np.abs(flip)
    straight = POUCH_FRONT * math.cos(lean)
    big, small = POUCH_ROUND * (math.pi / 2 + lean), POUCH_TIP * (math.pi / 2 - lean)
    way = a / math.pi * (big + straight + small)
    on_big, on_line = way <= big, (way > big) & (way <= big + straight)
    turned = np.where(on_big, way / POUCH_ROUND, np.where(on_line, math.pi / 2 + lean, math.pi / 2 + lean + (way - big - straight) / POUCH_TIP))
    t = np.where(on_big, 0.0, np.where(on_line, (way - big) / straight, 1.0))
    radius = POUCH_ROUND * (1 - t) + POUCH_TIP * t + grow
    l, h = np.cos(turned) * radius - POUCH_FRONT * t, np.sin(turned) * radius * side
    places = POUCH + POUCH_LONG * l[..., None] + POUCH_HIGH * h[..., None]
    places[..., 0] -= out
    return places


def make_trunk(art, bones):
    begin(art, bones, "Trunk")
    art.part("Trunk")
    # Ribs and back
    art.tube("Trunk", [(0, 3.1, 13.35), (0, 1.5, 13.70), (0, -0.7, 13.95), (0, -3.0, 13.80), (0, -5.2, 13.40), (0, -7.1, 12.95)],
             [(1.80, 1.85), (2.50, 2.45), (2.88, 2.72), (2.98, 2.68), (2.62, 2.42), (1.85, 1.90)], k=0.6, tag="Back")
    # The belly hangs below.
    art.egg("Trunk", (-0.15, -3.05, 11.15), (3.45, 4.60, 3.55), k=0.9, tag="Belly")
    art.egg("Trunk", (-0.05, -6.6, 13.0), (2.15, 1.95, 2.05), k=0.7, tag="Rump")
    # Loose skin at the chest, one fold over the other
    soft = len(art.shapes)
    art.egg("Trunk", (-0.2, 0.60, 10.05), (2.55, 1.60, 1.55), k=0.34, tag="Fold")
    art.egg("Trunk", (-0.2, 2.05, 10.90), (2.25, 1.35, 1.50), k=0.30, tag="Fold")
    art.egg("Trunk", (-1.10, 3.05, 11.65), (1.25, 1.05, 1.60), k=0.26, tag="Breast", axes=[unit((1, 0.2, 0)), unit((-0.2, 1, 0.25)), unit((0.05, -0.25, 1))])
    art.egg("Trunk", (1.10, 2.90, 11.75), (1.18, 1.00, 1.45), k=0.26, tag="Breast", axes=[unit((1, -0.2, 0)), unit((0.2, 1, 0.25)), unit((-0.05, -0.25, 1))])
    # The shoulder above the giant arm, and the hip above the giant leg
    shoulder = art.tube("Trunk", [(-0.5, 0.2, 14.9), (-1.7, 0.9, 14.75), (-2.65, 1.6, 14.15), (-3.05, 2.05, 13.45)], [1.25, 1.35, 1.12, 0.82], k=0.55, tag="Shoulder")
    hip = art.tube("Trunk", [(-0.2, -5.7, 13.6), (-1.1, -6.7, 14.3), (-1.7, -7.4, 14.8)], [1.9, 1.85, 1.6], k=0.6, tag="Hip")
    # Her right is thinner: skin that is stretched over bones
    art.egg("Trunk", (3.80, -2.2, 12.8), (0.95, 4.8, 1.8), k=0.7, op=CUT, tag="Flank")

    bones.add("Body", None, (0, -2.4, 12.4), (0, -1.0, 12.4))
    bones.add("Hips", "Body", (0, -4.6, 13.2), (0, -7.2, 13.0))
    bones.add("Spine", "Body", (0, -2.4, 13.4), (0, 0.4, 13.6))
    bones.add("Chest", "Spine", (0, 0.4, 13.6), (0, 3.0, 13.6))
    # Soft parts hang on bones of their own: from where they are attached to their lowest place.
    ahead = (0, 1, 0)
    bones.add("Belly", "Body", (0, -2.9, 13.0), (-0.2, -3.0, 10.4), ahead)
    bones.add("Belly.Low", "Belly", (-0.2, -3.0, 10.4), (-0.2, -3.05, 7.6), ahead)
    bones.add("Lip", "Belly", (-2.5, -3.7, 10.3), (-3.1, -3.7, 8.6), ahead)
    bones.add("Curtain", "Body", (-1.7, -3.5, 15.4), (-3.2, -3.4, 13.2), ahead)
    bones.add("Fold.1", "Spine", (-0.2, 0.8, 11.7), (-0.2, 0.5, 8.7), ahead)
    bones.add("Fold.2", "Chest", (-0.2, 1.9, 12.5), (-0.2, 2.2, 9.6), ahead)
    bones.add("Breast.L", "Chest", (-1.0, 2.6, 13.0), (-1.15, 3.2, 10.3), ahead)
    bones.add("Breast.R", "Chest", (1.0, 2.5, 13.0), (1.15, 3.0, 10.5), ahead)
    # Move these out and in, and she breathes.
    bones.add("Breath.L", "Spine", (-1.2, -1.3, 13.7), (-2.9, -1.3, 13.7), ahead)
    bones.add("Breath.R", "Spine", (1.2, -1.3, 13.5), (2.9, -1.3, 13.5), ahead)
    for i, name in enumerate(("Fold.1", "Fold.2", "Breast.L", "Breast.R")):
        bones.bind(soft + i, [name], [0.0], 0.0)
    bones.bind(shoulder, ["Chest", "Giant.Arm.Shoulder"], [0.0, 1.9], [0.0, 2.2])
    bones.bind(hip, ["Hips", "Giant.Leg.Hip"], [0.0, 1.4], [0.0, 1.8])


def make_belly(art, bones):
    """The opening in her side, with skin that hangs over it like a curtain"""
    middle = np.array([0.9, -3.15, 11.80])

    def on_skin(places, out=0.0):
        return art.cast(middle, np.asarray(places) - [0.55, 0, 0] - middle, "Trunk", out)

    t = np.linspace(0, 1, 25)
    folds, creases = [], []

    def drape(size, begin, end, spread):
        angles = np.pi * (begin + (end - begin) * t)
        return [pouch(a, 1.03 + (size - 1.03) * (0.22 + 0.78 * u ** 0.75) + spread * max(u - 0.55, 0.0) ** 2) for a, u in zip(angles, t)]

    # The curtain: thin folds that begin close together at the tip, run over the opening and spread out behind it.
    for i, (size, begin, end, radius) in enumerate(((1.02, 1.05, 0.02, 0.150), (1.120, 1.02, 0.05, 0.175), (1.235, 0.99, 0.10, 0.180), (1.355, 0.95, 0.16, 0.165), (1.48, 0.90, 0.23, 0.140))):
        folds.append((on_skin(drape(size, begin, end, 0.45 * i), 0.0), radius * (0.30 + 0.85 * np.sin(np.pi * np.clip(t * 0.96 + 0.04, 0, 1)) ** 0.6), "Curtain"))
    for i, (size, begin, end) in enumerate(((1.070, 1.02, 0.05), (1.178, 0.99, 0.09), (1.295, 0.95, 0.15), (1.418, 0.91, 0.21), (1.56, 0.86, 0.28))):
        creases.append(on_skin(drape(size, begin, end, 0.45 * (i + 0.5)), 0.05))
    # The lower lip, and two more folds that sag below it
    for size, begin, end, radius in ((1.05, 0.98, 2.03, 0.24), (1.30, 1.05, 1.95, 0.33), (1.62, 1.14, 1.86, 0.30)):
        angles = np.pi * (begin + (end - begin) * t)
        folds.append((on_skin([pouch(a, size) for a in angles], 0.03), radius * (0.18 + 0.97 * np.sin(np.pi * t) ** 0.7), "Lip"))
    creases.append(on_skin([pouch(a, 1.165) for a in np.pi * (1.04 + 0.94 * t)], 0.05))
    creases.append(on_skin([pouch(a, 1.46) for a in np.pi * (1.12 + 0.78 * t)], 0.05))
    tip = POUCH - POUCH_LONG * POUCH_FRONT
    art.tube("Trunk", [tip + [0.25, 0, 0], between(tip, POUCH, 0.5) + [-0.05, 0, 0], POUCH + [-0.35, 0, 0]],
             [(0.85, POUCH_TIP), (1.45, (POUCH_TIP + POUCH_ROUND) / 2), (1.95, POUCH_ROUND)], k=0.10, up=POUCH_HIGH, op=CUT, tag="Pouch", smooth=True)
    for places, radius, tag in folds:
        out = unit(places.mean(0) - middle)
        fold = art.tube("Trunk", places, np.stack([radius * 1.15, radius * 1.10], 1), k=0.13, up=out, tag=tag)
        long = along(art.shapes[fold]['points'])[-1]
        if tag == "Curtain":
            bones.bind(fold, ["Belly", "Curtain", "Hips"], [0.0, 0.30 * long, 0.82 * long], [0.0, 0.45 * long, 0.35 * long])
        else:
            bones.bind(fold, ["Belly", "Lip", "Belly"], [0.0, 0.22 * long, 0.80 * long], [0.0, 0.40 * long, 0.40 * long])
    for places in creases:
        art.line("Trunk", places, 0.075, 0.13, snap=False)
    # Skin that is pulled towards the opening
    for i in range(7):
        a = math.pi * (0.16 + 0.10 * i)
        line = on_skin([pouch(a + 0.05 * k, 1.58 + 0.12 * k) for k in range(4)])
        art.line("Trunk", line, 0.045, 0.13)


def make_bones_under_skin(art, bones):
    """Ribs and the spine. Soft on her left, and sharp on her right"""
    middle = np.array([0.0, 13.80])

    def rib(side, y, low, high, back, height, width):
        t = np.linspace(low, high, 9)
        places = np.stack([side * 3.05 * np.sin(t), y - back * np.sin((t - low) / (high - low) * math.pi * 0.62) ** 1.2, middle[1] + 2.8 * np.cos(t)], 1)
        art.line("Trunk", places, height, width, kind=RIDGE)

    random = np.random.default_rng(5)
    for i in range(5):
        rib(-1, 0.10 - 0.86 * i, 0.42, 1.50 - 0.125 * i, 0.62, 0.30 * (1 - 0.06 * i), 0.34)
    for i in range(11):
        rib(1, 1.35 - 0.74 * i + random.uniform(-0.10, 0.10), 0.20 + random.uniform(0, 0.12), 1.90 - 0.045 * abs(i - 4) + random.uniform(-0.18, 0.12), 0.60 + random.uniform(-0.12, 0.12),
            0.23 * (1 - 0.05 * abs(i - 4)), 0.25)
    # Vertebrae
    back = np.array([(0, 2.6, 16.2), (0, 1.5, 16.6), (0, -0.7, 17.0), (0, -3.0, 16.9), (0, -5.2, 16.2), (0, -7.0, 15.3), (0, -8.2, 13.8)], float)
    places, _ = spline(back, 19)
    places = art.onto(places, "Trunk")
    for i, place in enumerate(places):
        size = 0.24 * (0.8 + 0.3 * math.sin(math.pi * i / 18))
        art.egg("Trunk", place + [0, 0, -0.03], (size * 0.95, size * 0.80, size), k=0.16, tag="Spine")
    # Holes that she breathes through, like an insect
    for i in range(5):
        y = 0.6 - 1.45 * i
        around = np.linspace(0, 2 * math.pi, 13)
        oval = np.stack([np.full(13, 3.1), y + 0.13 * np.cos(around), 11.35 + 0.24 * np.sin(around) - 0.05 * i], 1)
        art.line("Trunk", oval, 0.10, 0.12, kind=LIPS, smooth=False, fade=False)


def make_neck(art, bones):
    begin(art, bones, "Neck")
    art.part("Neck", 0.42)
    neck = art.tube("Neck", NECK, NECK_WIDTH, k=0.3, tag="Neck")
    # Folds that hang where the neck leaves the body
    dewlap = len(art.shapes)
    art.egg("Neck", (0.0, 3.30, 12.75), (1.38, 0.88, 0.98), k=0.17, axes=[(1, 0, 0), unit((0, 1, 0.55)), unit((0, -0.55, 1))], tag="Dewlap")
    art.egg("Neck", (0.0, 4.22, 13.52), (1.18, 0.72, 0.82), k=0.15, axes=[(1, 0, 0), unit((0, 1, 0.45)), unit((0, -0.45, 1))], tag="Dewlap")
    art.egg("Neck", (0.0, 5.05, 14.10), (0.96, 0.56, 0.62), k=0.14, axes=[(1, 0, 0), unit((0, 1, 0.3)), unit((0, -0.3, 1))], tag="Dewlap")
    make_head(art, bones)

    tube = art.shapes[neck]
    total = tube['s'][-1]
    # Wrinkles: deep ones below, near the body; fine ones where it bends down; a lot of them behind the head
    for i, (s, deep, wide) in enumerate(((2.35, 0.10, 0.20), (2.95, 0.11, 0.20), (3.55, 0.10, 0.18), (4.2, 0.08, 0.15), (4.9, 0.07, 0.14), (5.6, 0.075, 0.14), (6.2, 0.08, 0.14), (6.8, 0.07, 0.13))):
        art.ring(neck, s, deep, wide, middle=math.pi, reach=1.75 - 0.04 * i, tilt=0.18, wobble=0.10, seed=60 + i)
    for i in range(9):
        art.ring(neck, 1.7 + 0.30 * i, 0.05, 0.13, middle=0.9 * (-1) ** i, reach=1.0 + 0.06 * (i % 4), tilt=0.1, wobble=0.12, seed=80 + i)
    for i in range(12):
        art.ring(neck, total - 1.05 - 0.20 * i, 0.050 * (1.1 - 0.05 * i), 0.095, middle=0.3 * math.sin(i * 2.1), reach=1.5 + 0.5 * math.sin(i * 1.3), tilt=0.10, wobble=0.06, seed=100 + i)

    points, _ = spline(np.array(NECK[1:8], float), 13)
    names = [f"Neck.{i + 1:02d}" for i in range(12)]
    bones.chain(names, "Chest", points)
    marks = [float(tube['s'][np.argmin(np.linalg.norm(tube['points'] - q, axis=1))]) for q in points]
    bones.add("Head", names[-1], points[-1], HEAD - HEAD_UP * HEAD_SIZE * 0.9, FACE)
    bones.bind(neck, ["Chest"] + names + ["Head"], [0.0] + marks, np.full(14, 0.8))
    for i, (parent, start, end) in enumerate((("Chest", (0, 2.8, 13.6), (0, 3.6, 11.9)), (names[1], (0, 3.8, 14.2), (0, 4.5, 12.8)), (names[3], (0, 4.8, 14.6), (0, 5.3, 13.6)))):
        bones.add(f"Dewlap.{i + 1}", parent, start, end, (0, 1, 0))
        bones.bind(dewlap + i, [f"Dewlap.{i + 1}"], [0.0], 0.0)
    # The jaw turns around its joint, and each lid around the eyeball.
    bones.add("Jaw", "Head", head((0, -0.17, -0.05)), head((0, -0.72, 0.52)), HEAD_UP)
    for side, x in (("L", -1), ("R", 1)):
        for lid in ("Upper", "Lower"):
            bones.add(f"Lid.{lid}.{side}", "Head", head(EYE * [x, 1, 1]), head(EYE * [x, 1, 1] + [0, 0, 0.3]), HEAD_UP)


EYE = np.array([0.345, 0.105, 0.440])      # The middle of the right eyeball, on the scale of the head
EYE_BALL = 0.185


def make_head(art, bones):
    s = HEAD_SIZE
    axes = [(1, 0, 0), HEAD_UP, FACE]

    def egg(p, r, k, op=0, tilt=0.0, tag="Head"):
        frame = [turn(np.array([1.0, 0, 0]), FACE, tilt), turn(HEAD_UP, FACE, tilt), FACE] if tilt else axes
        art.egg("Neck", head(np.array(p)), np.array(r) * s, k=k * s, axes=frame, op=op, tag=tag)

    def tube(points, r, k, op=0, tag="Head", up=FACE):
        art.tube("Neck", head(np.array(points)), np.array(r) * s, k=k * s, op=op, tag=tag, up=up)

    def crease(points, depth, width, kind=CREASE):
        art.line("Neck", head(np.array(points)), depth * s, width * s, kind=kind)

    egg((0, 0.16, -0.14), (0.800, 0.985, 0.775), 0.24)                # The skull
    egg((0, -0.43, 0.02), (0.640, 0.560, 0.600), 0.30)                # The jaw, broad and soft
    egg((0, -0.86, 0.22), (0.240, 0.130, 0.200), 0.24)                # The chin
    egg((0, -0.42, 0.365), (0.330, 0.210, 0.180), 0.26)               # Around the mouth
    for x in (-1, 1):
        egg((x * 0.42, -0.16, 0.34), (0.26, 0.24, 0.20), 0.22)          # Cheeks
        tube([(x * 0.10, 0.315, 0.560), (x * 0.33, 0.345, 0.525), (x * 0.56, 0.265, 0.370)], [0.035, 0.050, 0.035], 0.26)   # The brow
        egg((x * EYE[0], EYE[1] + 0.010, 0.815), (0.250, 0.190, 0.180), 0.18, op=CUT, tilt=x * 0.12)      # The face falls back around the eyes
    # The nose: hardly there
    tube([(0, 0.27, 0.520), (0, 0.09, 0.572), (0, -0.070, 0.655), (0, -0.125, 0.672)], [(0.052, 0.050), (0.038, 0.042), (0.048, 0.050), (0.044, 0.040)], 0.100)
    for x in (-1, 1):
        egg((x * 0.056, -0.128, 0.612), (0.042, 0.036, 0.050), 0.040)
        tube([(x * 0.034, -0.186, 0.655), (x * 0.036, -0.130, 0.640)], [(0.0130, 0.0100), (0.0100, 0.0090)], 0.010, op=CUT, tag="Nostril", up=HEAD_UP)
    # Lids are skin over a ball.
    for x in (-1, 1):
        c, n = math.cos(0.13), math.sin(0.13)     # The outer corner hangs a little.

        def eye(u, v, z=0.0):
            u, v = np.asarray(u, float), np.asarray(v, float)
            return np.stack([x * (EYE[0] + u * c + v * n), EYE[1] - u * n + v * c, np.broadcast_to(EYE[2] + z, u.shape)], -1)

        egg((x * EYE[0], EYE[1], EYE[2]), (EYE_BALL, EYE_BALL * 0.96, EYE_BALL), 0.070)
        # The opening: pointed at both ends, higher on the inside, with a lower lid that hangs a little
        u = np.array([-0.150, -0.105, -0.045, 0.030, 0.102, 0.160])
        middle_line = np.array([-0.018, -0.002, 0.007, 0.004, -0.012, -0.040])
        half = np.array([0.014, 0.060, 0.094, 0.097, 0.062, 0.014])
        art.tube("Neck", head(eye(u, middle_line, 0.16)), np.stack([half, np.full(6, 0.17)], 1) * s, k=0.022 * s, op=CUT, tag="Eye", up=FACE, step=0.018)
        egg((x * EYE[0], EYE[1], EYE[2] - 0.02), (EYE_BALL * 0.95, EYE_BALL * 0.82, EYE_BALL * 0.88), 0.014, op=CUT, tag="Eye")
        fold = np.linspace(-0.185, 0.215, 9)
        crease(eye(fold, 0.142 - 2.2 * (fold - 0.01) ** 2, 0.15), 0.014, 0.030)
        for i in range(3):       # Tired skin below
            bag = np.linspace(-0.150 + 0.02 * i, 0.190 - 0.02 * i, 9)
            crease(eye(bag, -0.140 - 0.040 * i + 1.8 * (bag - 0.02) ** 2, 0.14), 0.009 - 0.002 * i, 0.028)
        crease([(x * 0.120, -0.150, 0.60), (x * 0.215, -0.255, 0.58), (x * 0.300, -0.385, 0.50), (x * 0.325, -0.500, 0.43)], 0.007, 0.075)
    # The mouth is only a line, but there is room behind it.
    smile = np.array([(-0.182, -0.420, 0.525), (-0.105, -0.435, 0.565), (0.0, -0.438, 0.580), (0.105, -0.435, 0.565), (0.182, -0.420, 0.525)])
    tube(smile + [0, 0.034, 0.0], [(0.010, 0.020), (0.020, 0.030), (0.023, 0.034), (0.020, 0.030), (0.010, 0.020)], 0.055)
    tube(smile * [0.92, 1, 1] + [0, -0.042, -0.004], [(0.012, 0.022), (0.026, 0.034), (0.032, 0.038), (0.026, 0.034), (0.012, 0.022)], 0.055)
    egg((0, -0.43, 0.20), (0.225, 0.110, 0.260), 0.03, op=CUT, tag="Mouth")
    tube(smile - [0, 0, 0.08], [(0.0125, 0.17), (0.0145, 0.20), (0.0150, 0.22), (0.0145, 0.20), (0.0125, 0.17)], 0.012, op=CUT, tag="Mouth")
    for x in (-1, 1):
        crease([(x * 0.170, -0.420, 0.55), (x * 0.204, -0.412, 0.53), (x * 0.226, -0.398, 0.51)], 0.008, 0.020)
    egg((0, -0.560, 0.780), (0.190, 0.055, 0.200), 0.10, op=CUT)
    crease([(0, -0.200, 0.66), (0, -0.330, 0.64)], 0.008, 0.034, kind=GROOVE)
    # An old crease in the forehead
    crease([(0.12, 0.500, 0.64), (0.25, 0.545, 0.60), (0.40, 0.500, 0.50)], 0.012, 0.032)
    crease([(0.22, 0.600, 0.55), (0.34, 0.625, 0.50), (0.46, 0.575, 0.42)], 0.009, 0.026)
    # Loose skin of the neck around the back of the jaw, like a hood
    for i, (depth, thick, low) in enumerate(((-0.36, 0.040, 1.75), (-0.50, 0.062, 2.25))):
        around = np.linspace(-low, low, 23)
        ways = np.stack([np.sin(around), -np.cos(around) * 1.05, np.full(23, depth)], 1)
        ways[:, 2] -= 0.10 * np.abs(around) ** 1.5
        places = art.cast(HEAD - HEAD_UP * 0.1 * s, ways @ np.array([(1, 0, 0), HEAD_UP, FACE]), "Neck", -0.02 * s)
        t = np.linspace(-1, 1, 23)
        art.tube("Neck", places, np.stack([thick * s * np.clip(1.05 - 0.9 * t ** 4, 0.12, 1) * 1.35, thick * s * np.clip(1.05 - 0.9 * t ** 4, 0.12, 1)], 1), k=0.040 * s,
                 up=FACE, tag="Hood")


def make_giant_arm(art, bones):
    """The front left leg: thin as a bone above, a club below, and a human hand"""
    begin(art, bones, "Giant.Arm")
    art.part("Giant.Arm", 0.30)
    shoulder, elbow = np.array([-2.95, 1.95, 13.55]), np.array([-4.20, 4.45, 8.75])
    sleeve = art.tube("Giant.Arm", [(-2.55, 1.5, 14.1), (-3.0, 2.0, 13.4), (-3.33, 2.55, 12.55), (-3.52, 2.95, 11.8)], [1.02, 0.80, 0.52, 0.375], k=0.20, tag="Sleeve")
    upper = art.tube("Giant.Arm", [(-3.1, 2.15, 13.2), (-3.50, 2.90, 11.85), (-3.86, 3.62, 10.35), (-4.12, 4.22, 9.25), elbow], [0.44, 0.36, 0.315, 0.35, 0.44], k=0.12, tag="Bone")
    art.egg("Giant.Arm", elbow + [0.02, 0.05, 0.02], (0.50, 0.55, 0.60), k=0.16, tag="Knob")
    art.egg("Giant.Arm", elbow + [0.10, -0.32, 0.10], (0.30, 0.28, 0.36), k=0.16, tag="Knob")
    wrist = np.array([-4.70, 6.72, 1.28])
    fore = art.tube("Giant.Arm", [elbow, (-4.30, 4.80, 7.95), (-4.42, 5.22, 6.85), (-4.50, 5.60, 5.75), (-4.56, 5.86, 4.95), (-4.58, 5.98, 4.52)],
                    [0.43, 0.50, 0.80, 1.10, 1.26, 1.14], k=0.14, tag="Fat", cap=0.55)
    fat, long = rolls(art, "Giant.Arm", "Fat", [(-4.575, 5.96, 4.62), (-4.60, 6.08, 4.0), (-4.64, 6.25, 3.2), (-4.67, 6.46, 2.34), (-4.69, 6.60, 1.75), wrist],
                      [1.02, 0.92, 0.88, 0.72, 0.64, 0.62],
                      ((0.045, 1.12, 0.30, 0.10), (0.31, 1.07, 0.90, 0.05), (0.560, 0.92, 0.36, 0.13), (0.710, 0.82, 0.33, 0.11), (0.845, 0.745, 0.29, 0.14)), k=0.09, seed=1)
    cuff = fat[0]
    names = ["Giant.Arm.Shoulder", "Giant.Arm.Upper", "Giant.Arm.Fore", "Giant.Arm.Wrist"]
    joints = [np.array([-2.6, 1.55, 14.0]), shoulder, elbow, np.array([-4.59, 6.02, 4.35]), wrist]
    bones.chain(names, "Chest", joints, (0, 1, 0))
    bones.bind(sleeve, names[:2], [0.0, 0.9], [0.0, 1.4])
    bones.bind(upper, names[:3], [0.0, 0.2, along(art.shapes[upper]['points'])[-1]], [0.0, 0.8, 0.9])
    bones.bind(sleeve + 2, names[1:3], [0.0, -0.01], [0.0, 0.02])
    bones.bind(sleeve + 3, names[1:3], [0.0, -0.01], [0.0, 0.02])
    bones.bind(fore, names[1:4], [0.0, 0.0, along(art.shapes[fore]['points'])[-1] + 0.1], [0.0, 0.9, 1.0])
    # The hand lies on the ground, turned a little outwards.
    ahead = unit((-0.42, 0.90, -0.20))
    palm = hand(art, bones, "Giant.Arm", "Giant.Hand", names[3], wrist, ahead, (0, 0.25, 1), +1, 3.05, style="giant", curl=0.16, wrist_radius=0.215, flat_on=0.0, seed=1, fan=1.25)
    begin(art, bones, "Giant.Arm")
    bones.bind(cuff, [names[2], names[3], palm], [0.0, 0.25, long - 0.15], [0.0, 0.8, 0.6])
    for shape in fat[1:]:
        bones.bind(shape, [names[2], names[3]], [0.0, -0.01 if shape > fat[1] else 0.01], [0.0, 0.02])
    for i, at in enumerate((0.10, 0.475, 0.640, 0.780, 0.915)):
        art.ring(cuff, long * at, 0.070, 0.085, tilt=0.05 * (-1) ** i, wobble=0.035, seed=260 + i)
    # Skin like a sleeve that is too long
    for i in range(9):
        art.ring(sleeve, 0.55 + 0.20 * i, 0.055, 0.095, middle=0.4 * (-1) ** i, reach=2.2 + 0.5 * math.sin(i * 1.7), tilt=0.06, wobble=0.05, seed=200 + i)
    end = along(art.shapes[upper]['points'])[-1]
    art.rings(upper, end - 0.45, 6, 0.42, 0.045, 0.075, seed=21, reach=(1.2, 2.8))
    art.rings(fore, 0.50, 6, 0.45, 0.055, 0.090, seed=22, reach=(1.0, 2.0))
    for i in range(12):
        art.ring(cuff, long * (0.12 + 0.075 * i), 0.030, 0.065, middle=2.1 * i, reach=1.1 + 0.5 * math.sin(i * 1.9), tilt=0.10 * math.sin(i * 2.7), wobble=0.05, seed=240 + i)
    return dict(foot=palm, sole=wrist * [1, 1, 0] + ahead * [1, 1, 0] * 1.3)


def make_giant_leg(art, bones):
    """The back left leg: a baby's leg, twelve metres long"""
    begin(art, bones, "Giant.Leg")
    art.part("Giant.Leg", 0.34)
    hip, knee = np.array([-1.35, -7.0, 14.45]), np.array([-2.95, -8.95, 15.05])
    thigh = art.tube("Giant.Leg", [(-1.0, -6.5, 14.1), (-1.75, -7.45, 14.85), (-2.45, -8.35, 15.15), (-2.90, -8.95, 14.95)], [1.72, 1.68, 1.58, 1.45], k=0.3, tag="Fat")
    drum = art.tube("Giant.Leg", [(-2.95, -8.95, 15.0), (-3.25, -9.15, 13.75), (-3.42, -9.15, 12.2), (-3.52, -9.00, 10.6), (-3.60, -8.80, 9.2), (-3.66, -8.62, 8.15), (-3.70, -8.52, 7.55)],
                    [1.44, 1.52, 1.56, 1.60, 1.74, 1.86, 1.66], k=0.10, tag="Fat", cap=0.50)
    # Fat hangs lower in front than behind.
    art.egg("Giant.Leg", (-4.20, -7.95, 8.75), (1.35, 1.40, 1.55), k=0.45, tag="Fat")
    art.egg("Giant.Leg", (-3.05, -9.75, 9.75), (1.25, 1.15, 1.60), k=0.50, tag="Fat")
    art.egg("Giant.Leg", (-4.05, -8.75, 12.9), (1.10, 1.25, 1.50), k=0.55, tag="Fat")
    ankle = np.array([-4.18, -7.92, 2.05])
    fat, long = rolls(art, "Giant.Leg", "Fat", [(-3.68, -8.52, 8.0), (-3.78, -8.42, 6.9), (-3.90, -8.26, 5.6), (-4.02, -8.12, 4.4), (-4.12, -7.99, 2.9), (-4.18, -7.92, 1.9)],
                      [1.24, 1.22, 1.20, 1.06, 1.05, 1.10],
                      ((0.045, 1.42, 0.50, 0.12), (0.33, 1.49, 1.85, 0.04), (0.635, 1.26, 0.72, 0.15), (0.800, 1.20, 0.50, 0.16), (0.935, 1.27, 0.62, 0.12)), k=0.10, seed=2)
    calf = fat[0]
    ahead = unit((-0.72, 0.69, 0.0))
    aside = np.array([ahead[1], -ahead[0], 0.0])
    sole = np.array([-4.35, -7.70, 0.0])
    foot = len(art.shapes)
    begin(art, bones, "Giant.Foot")
    art.tube("Giant.Leg", [ankle + [0, 0, 0.25], ankle + ahead * 0.10 + [0, 0, -0.45], ankle + ahead * 0.42 + [0, 0, -1.05]], [1.14, 1.20, 1.28], k=0.10, tag="Foot")
    art.egg("Giant.Leg", sole + ahead * 0.55 + [0, 0, 0.72], (1.42, 1.55, 0.72), k=0.35, axes=[aside, ahead, (0, 0, 1)], tag="Foot")
    art.egg("Giant.Leg", sole - ahead * 0.75 + [0, 0, 0.62], (0.92, 0.72, 0.62), k=0.35, axes=[aside, ahead, (0, 0, 1)], tag="Foot")
    names = ["Giant.Leg.Hip", "Giant.Leg.Thigh", "Giant.Leg.Drum", "Giant.Leg.Calf", "Giant.Foot"]
    bones.limb = "Giant.Leg"
    bones.chain(names, "Hips", [np.array([-0.7, -6.1, 13.9]), hip, knee, np.array([-3.70, -8.50, 7.7]), ankle, sole + [0, 0, 0.0]], (0, 1, 0))
    bones.bind(thigh, names[:3], [0.0, 0.7, 3.4], [0.0, 1.4, 1.5])
    bones.bind(drum, names[1:4], [0.0, 0.0, 7.2], [0.0, 1.8, 1.6])
    for shape in (drum + 1, drum + 2, drum + 3):
        bones.bind(shape, [names[2]], [0.0], 0.0)
    bones.bind(calf, names[2:5], [0.0, 0.3, long - 0.4], [0.0, 1.0, 1.0])
    for i, shape in enumerate(fat[1:]):
        bones.bind(shape, names[2:4] if i == 0 else names[3:5], [0.0, 0.01 if i in (0, 3) else -0.01 if i == 4 else 0.02], [0.0, 0.02])
    for shape in range(foot, foot + 3):
        bones.bind(shape, [names[4]], [0.0], 0.0)
    bones.limb = "Giant.Foot"
    bones.bones[names[4]]["limb"] = "Giant.Foot"
    # Three enormous toes and a small one behind
    for i, (angle, length, thick, start) in enumerate(((0.86, 2.55, 0.50, 0.90), (0.04, 2.80, 0.57, 1.15), (-0.74, 2.60, 0.52, 0.95), (2.65, 1.25, 0.42, 0.75))):
        begin(art, bones, f"Giant.Foot{i + 1}")
        way = turn(ahead, (0, 0, 1), angle)
        base = sole + ahead * 0.35 * (i != 3) + way * start
        lift = 0.10
        path = [base - way * 0.55 + [0, 0, 0.80], base + [0, 0, 0.78], base + way * length * 0.36 + [0, 0, 0.74 + lift], base + way * length * 0.70 + [0, 0, 0.60], base + way * length + [0, 0, thick * 0.78]]
        toe = art.tube("Giant.Leg", path, np.array([(1.22, 1.05), (1.12, 1.02), (1.05, 1.0), (1.03, 0.98), (0.92, 0.84)]) * thick, k=0.20, tag="Toe", cap=1.10)
        tube = art.shapes[toe]
        marks = [float(tube['s'][np.argmin(np.linalg.norm(tube['points'] - q, axis=1))]) for q in path]
        toe_names = [f"Giant.Toe{i + 1}.1", f"Giant.Toe{i + 1}.2"]
        bones.chain(toe_names, names[4], [path[1], path[3], path[4]])
        bones.bind(toe, [names[4]] + toe_names, [0.0, marks[1], marks[3]], np.array([0.0, 1.3, 0.9]) * thick)
        for joint, count in ((2, 4), (3, 4)):
            for j in range(count):
                art.ring(toe, marks[joint] + (j - 1.5) * 0.24 * thick, 0.055 * thick, 0.13 * thick, reach=1.6 + 0.4 * math.sin(j * 2 + i), wobble=0.06 * thick, seed=300 + i * 10 + joint * 4 + j)
        nail(art, "Giant.Leg", path[3], path[4], np.array([0, 0, 1.0]), thick * 0.95, thick * 0.90, 0.80, 0.9)
        bones.bind(len(art.shapes) - 1, [toe_names[-1]], [0.0], 0.0)
    for i, at in enumerate((0.105, 0.535, 0.725, 0.868)):
        art.ring(calf, long * at, 0.110, 0.125, tilt=0.09 * (-1) ** i, wobble=0.05, seed=350 + i)
    begin(art, bones, "Giant.Leg")
    # Creases: where the thigh folds over, and between the rolls
    for i, (s, deep, wide, middle, reach) in enumerate(((2.35, 0.16, 0.26, 2.6, 1.5), (4.2, 0.10, 0.22, 2.2, 1.2), (5.6, 0.10, 0.22, -2.4, 1.25), (6.6, 0.08, 0.18, 1.6, 1.4))):
        art.ring(drum, s, deep, wide, middle=middle, reach=reach, tilt=0.35, wobble=0.16, seed=320 + i)
    for i in range(6):
        art.ring(thigh, 0.7 + 0.42 * i, 0.075, 0.17, middle=math.pi + 0.5 * (-1) ** i, reach=1.5, tilt=0.18, wobble=0.10, seed=330 + i)
        art.ring(calf, 0.75 + 0.62 * i, 0.050, 0.12, middle=1.9 * i, reach=1.1, tilt=0.22 * math.sin(2.3 * i), wobble=0.12, seed=340 + i)
    return dict(foot=names[4], sole=sole)


def make_stilts(art, bones):
    art.part("Stilts", 0.20)
    legs = []
    thin = np.array([0.30, 0.215, 0.20, 0.155, 0.150, 0.120])
    # Five on her right, from front to back, and one behind on her left
    for i, (parent, hip, knee, second, ankle, ahead) in enumerate((
            ("Chest", (1.75, 2.30, 12.60), (3.60, 6.20, 14.70), (4.35, 7.80, 8.90), (4.75, 8.70, 1.25), (0.45, 1, 0)),
            ("Chest", (2.35, 0.90, 11.90), (5.40, 2.75, 13.90), (6.75, 3.60, 8.10), (7.35, 4.05, 1.25), (0.9, 0.7, 0)),
            ("Spine", (2.55, -1.55, 11.45), (5.95, -1.55, 13.70), (7.45, -1.60, 7.80), (8.05, -1.55, 1.25), (1, 0.1, 0)),
            ("Spine", (2.45, -3.75, 11.55), (5.55, -5.05, 13.80), (6.95, -5.95, 8.00), (7.50, -6.35, 1.25), (0.95, -0.45, 0)),
            ("Hips", (1.75, -6.40, 12.40), (3.75, -9.90, 14.60), (4.65, -11.60, 8.50), (5.00, -12.45, 1.25), (0.6, -0.9, 0)),
            ("Hips", (-0.85, -7.75, 12.70), (-2.55, -11.70, 14.50), (-3.60, -13.30, 8.40), (-4.00, -14.05, 1.25), (-0.6, -0.9, 0)))):
        legs.append(stilt(art, bones, "Stilts", f"Stilt{i + 1}", parent, (hip, knee, second, ankle), thin * (1.0 + 0.05 * math.sin(i * 2.4)), seed=i + 1, ahead=ahead, foot=1.55))
    return legs


def make_arms(art, bones):
    """Two that hold her belly, one that lies on it, a baby's arm, one for roofs, one for windows, and four small ones"""
    art.part("Arms", 0.22)
    done = {}

    def one(name, parent, points, radii, up, ahead, back, side, size, style, curl, seed, **more):
        lower, way, shape = arm(art, bones, "Arms", name, parent, points, radii, up=up, seed=seed, fat=more.pop("fat", 0.0), folds=more.pop("folds", 1.0))
        palm = hand(art, bones, "Arms", f"{name}.Hand", lower, points[2], ahead, back, side, size, style=style, curl=curl, seed=seed, wrist_radius=radii[4] / size * 0.98, **more)
        names, starts, soft = bones.chains[shape]
        bones.chains[shape] = (names + [palm], np.append(starts, along(art.shapes[shape]['points'])[-1]), np.append(soft, radii[4] * 1.6))
        done[name] = palm

    one("Cradle.A", "Spine", ((-2.55, 0.55, 12.30), (-5.10, 0.95, 11.45), (-7.75, 0.05, 11.15)), (0.80, 0.62, 0.50, 0.44, 0.215), (0, 0, 1),
        (-0.95, -0.28, -0.05), (0.1, 0.2, 1), -1, 1.95, "slender", 0.22, 11, fat=0.5)
    one("Cradle.B", "Spine", ((-2.25, 0.05, 10.55), (-4.70, 0.35, 9.35), (-7.10, -0.55, 8.85)), (0.76, 0.58, 0.46, 0.40, 0.200), (0, 0, 1),
        (-0.93, -0.34, -0.05), (0.1, 0.2, 1), -1, 1.85, "slender", 0.22, 12, fat=0.5)
    one("Vestige", "Chest", ((-1.75, 1.95, 10.75), (-2.70, 2.60, 8.95), (-2.85, 3.35, 7.45)), (0.92, 0.80, 0.62, 0.56, 0.34), (0, 1, 0),
        (-0.05, 0.30, -0.95), (0, 1, 0.3), -1, 1.25, "baby", 0.35, 13, fat=0.8, folds=1.4)
    one("Dorsal", "Hips", ((-1.10, -5.10, 15.45), (-2.60, -4.60, 17.10), (-4.30, -3.90, 16.35)), (0.72, 0.60, 0.47, 0.44, 0.30), (0, 0, 1),
        (-0.85, 0.25, -0.45), (-0.3, 0.1, 1), 1, 1.70, "gripping", 0.35, 14, fat=0.4, fingers=4)
    one("Eave", "Chest", ((1.25, 2.55, 14.10), (3.10, 6.05, 16.95), (3.35, 9.85, 16.30)), (0.62, 0.42, 0.34, 0.34, 0.215), (0, 0, 1),
        (0.0, 0.97, -0.22), (0, 0.2, 1), -1, 2.25, "gripping", 0.30, 15)
    one("Feeler", "Chest", ((-0.55, 3.20, 12.05), (-1.75, 5.95, 9.60), (-1.95, 9.60, 8.60)), (0.42, 0.205, 0.215, 0.170, 0.125), (0, 0, 1),
        (0.0, 0.98, -0.12), (0, 0.1, 1), -1, 1.85, "bony", 0.30, 16)
    for i in range(4):
        y = 0.05 - 1.75 * i
        lift = 0.12 * math.sin(i * 2.0)
        one(f"Small{i + 1}", "Chest" if i == 0 else "Spine" if i < 3 else "Hips", ((2.72, y, 12.95), (4.05, y + 0.45, 13.45 + lift), (5.10, y + 0.95, 12.80 + lift)), (0.27, 0.155, 0.145, 0.125, 0.082),
            (0, 0, 1), (0.88, 0.42, -0.20), (0.1, 0.1, 1), -1 if i % 2 else 1, 0.92, "bony" if i % 2 else "slender", 0.30, 17 + i, fingers=4, joints=2)
    return done


def follow(names, points):
    """How much the places without a tube of their own follow each bone: her body, and her face"""
    pulls = {}
    x, y, z = points.T
    body = 1.0 - smooth(6.0, 8.0, y)
    left = body.copy()

    def take(name, share):
        nonlocal left
        pulls[name] = pulls.get(name, 0.0) + left * share
        left = left * (1.0 - share)
    inside = smooth(-7.2, -5.4, y) * (1 - smooth(-0.4, 1.0, y))
    take("Belly.Low", smooth(10.9, 8.7, z) * inside * 0.95)
    take("Belly", smooth(13.0, 11.0, z) * inside * 0.90)
    for side, mirror in (("L", -1), ("R", 1)):
        away = np.linalg.norm((points - [mirror * 2.7, -1.3, 13.3]) / [1.3, 2.6, 1.9], axis=1)
        take(f"Breath.{side}", 0.75 * (1 - smooth(0.25, 1.0, away)))
    take("Hips", 1 - smooth(-6.4, -4.0, y))
    take("Chest", smooth(-0.6, 1.6, y))
    take("Spine", smooth(-3.2, -1.0, y))
    take("Body", 1.0)

    # The face
    left = 1.0 - body
    local = (points - HEAD) / HEAD_SIZE
    u, v, w = local[:, 0], local @ HEAD_UP, local @ FACE
    for side, mirror in (("L", -1), ("R", 1)):
        a, b = (u - mirror * EYE[0]) * mirror, v - EYE[1]
        around = (1 - smooth(0.17, 0.25, np.abs(a))) * smooth(0.28, 0.38, w)
        middle = -0.004 - 0.10 * np.maximum(a, 0.0)
        take(f"Lid.Upper.{side}", around * np.where(b > middle, 1 - smooth(0.095, 0.215, b), 0.0))
        take(f"Lid.Lower.{side}", around * np.where(b <= middle, 1 - smooth(0.105, 0.235, -b), 0.0) * 0.9)
    corner = np.maximum(np.abs(u) - 0.165, 0.0)
    half = 0.004 + corner * 0.95
    lower = smooth(-0.437 + half, -0.437 - half, v)
    take("Jaw", lower * smooth(-0.50, 0.02, w + 0.25 * np.minimum(v + 0.6, 0.0)))
    take("Head", 1.0)
    result = np.zeros((len(points), len(names)))
    for name, pull in pulls.items():
        result[:, names.index(name)] = pull
    return result


# ---------------------------------------------------------------- How the skin is laid flat and coloured

def charts(art, points, limb, half, bone):
    """Which patch of the textures each place belongs to"""
    # Legs are cut at the knee, because their patches could not lie flat around such a sharp bend.
    part = np.array([".Shin" if name.endswith((".Shin", ".Shank")) else ".Drum" if name.endswith((".Drum", ".Calf")) else "" for name in bone])
    label = np.array([f"{name}{section}{'+' if back else '-'}" for name, section, back in zip(limb, part, half)], dtype=object)
    x, y, z = points.T
    trunk, neck = limb == "Trunk", limb == "Neck"
    label[trunk & (x < 0.42)] = "Trunk+"
    label[trunk & (x >= 0.42)] = "Trunk-"
    # Along the neck the outer half goes on into the face, and the inner half into the back of the head.
    line, _ = spline(np.array(NECK, float), 60)
    way = unit(np.gradient(line, axis=0))
    p = points[neck]
    nearest = np.argmin(((p[:, None] - line[None]) ** 2).sum(2), axis=1)
    outer = np.cross(np.array([1.0, 0, 0]), way)[nearest]
    front = ((p - line[nearest]) * outer).sum(1) > 0
    local = (p - HEAD) / HEAD_SIZE
    below, w = smooth(1.15, 0.65, local @ HEAD_UP), local @ FACE
    label[neck] = np.where(np.where(front, 0.35, -0.35) * (1 - below) + (w + 0.22) * below > 0, "Neck+", "Neck-")
    # The walls of the pouch are only wet and glowing behind the membrane, which lies a little below where her side would be.
    inside = trunk & (np.abs(art.to(points, "Pouch")) < 0.05)
    inside[inside] = bare_trunk().distance(points[inside]) < -0.15
    label[inside] = "Womb"
    for tag, name in (("Eye", "Socket"), ("Mouth", "Mouth")):
        close = np.flatnonzero(neck)[np.abs(art.to(points[neck], tag)) < 0.035]
        label[close] = [f"{name}{'+' if tag == 'Mouth' or points[i, 0] > 0 else '-'}" for i in close]
    return label


def share(label):
    """How much larger than their size the patches are drawn: more for what the player sees from close by"""
    if label.startswith(("Socket", "Mouth")):
        return 0.45
    for start, value in (("Neck+", 1.55), ("Neck-", 0.95), ("Trunk+", 0.86), ("Trunk-", 0.74), ("Giant.Hand", 1.35), ("Giant.Foot", 1.05), ("Giant.Leg", 0.84), ("Giant.Arm", 0.95),
                         ("Small", 1.5), ("Stilt", 0.80)):
        if label.startswith(start):
            return value
    return 1.45 if ".Hand" in label else 1.05


CARE = 0.012


def importance(art, points):
    """Where triangles are worth more: around the eyes and the mouth, and in the hands"""
    limb = np.array(["Hand" in shape['limb'] for shape in art.shapes])[art.probe(points, 1)[0][:, 0, 1]]
    result = np.where(limb, 0.35, 0.0)
    near = (points[:, 1] > 8.5) & (points[:, 2] < 13.0)
    local = (points[near] - HEAD) / HEAD_SIZE
    u, v, w = np.abs(local[:, 0]), local @ HEAD_UP, local @ FACE
    away = np.minimum(np.hypot(u - EYE[0], v - EYE[1]) - 0.16, np.hypot(np.maximum(u - 0.2, 0), v + 0.44) - 0.08)
    result[near] = np.where(w > 0.1, 0.25 + 0.65 * smooth(0.22, 0.0, away), 0.0)
    return np.round(result, 1)


def picture_of(label):
    """Three sets of textures: her body and head, her limbs, and the inside of the pouch"""
    return 2 if label == "Womb" else 0 if label.startswith(("Trunk", "Neck", "Socket", "Mouth", "Cradle", "Vestige")) else 1


COLORS = np.array([(0.880, 0.765, 0.680), (0.872, 0.690, 0.590), (0.880, 0.790, 0.640), (0.800, 0.430, 0.370), (0.520, 0.320, 0.390),
                   (0.440, 0.235, 0.215), (0.560, 0.545, 0.650), (0.800, 0.700, 0.580), (0.035, 0.016, 0.022), (0.300, 0.245, 0.205)])
LOOK = np.array([1.0, 0.85, 0.85, 0.75])       # Size of the patterns, veins, dirt, and up to which height there is dirt


def blood(art):
    """Places where blood shows through the skin: joints, knuckles, toes, the nose"""
    spots = []
    for name, bone in art.bones.bones.items():
        long = np.linalg.norm(bone['end'] - bone['start'])
        last = name.rsplit(".", 1)[-1]
        if last in ("1", "2", "3") and (".Hand." in name or "Toe" in name):
            spots.append((*bone['start'], 0.42 * long, 0.42))
            if last == "3" or "Toe" in name and last == "2":
                spots.append((*bone['end'], 0.55 * long, 0.50))
        elif last in ("Lower", "Fore", "Shin", "Shank", "Foot", "Hand"):
            spots.append((*bone['start'], min(0.30 * long, 0.75), 0.34))
    for p, radius, much in (((0, -0.12, 0.66), 0.16, 0.45), ((-0.42, -0.20, 0.50), 0.26, 0.24), ((0.42, -0.20, 0.50), 0.26, 0.24), ((0, -0.44, 0.60), 0.24, 0.22),
                            ((-0.345, 0.08, 0.60), 0.26, 0.42), ((0.345, 0.08, 0.60), 0.26, 0.42)):
        spots.append((*head(np.array(p, float)), radius * HEAD_SIZE, much))
    return np.array(spots)


def marks(art, points):
    """Nails, the dark inside of eyes and mouth, their rims, and what is wet (0 to 1)"""
    result = np.zeros((len(points), 4))
    result[:, 0] = smooth(0.012, 0.0, art.to(points, "Nail"))
    near = points[:, 1] > 7.5
    if near.any():
        p = points[near]
        for tag, rim, full in (("Eye", 0.13, 1.0), ("Mouth", 0.075, 0.8), ("Nostril", 0.05, 0.6)):
            away = np.abs(art.to(p, tag))
            result[near, 1] = np.maximum(result[near, 1], smooth(0.022, 0.006, away))
            result[near, 2] = np.maximum(result[near, 2], smooth(rim, 0.02, away) * full)
    side = (points[:, 0] < -1.0) & (points[:, 1] < 0.8) & (points[:, 1] > -8.0)
    if side.any():
        result[side, 3] = smooth(0.55, 0.05, np.abs(art.to(points[side], "Pouch"))) * 0.8
    return result


# ---------------------------------------------------------------- What is not skin

def bare_trunk():
    """Her body without the opening"""
    bare = Sculpture((-11.5, -17.5, -0.6), (11.5, 14.0, 18.8))
    make_trunk(bare, Skeleton())
    return bare


def membrane(art, rings=30, around=96):
    """The skin of the pouch, that light shines through: where her side would be if it wasn't open"""
    bare = bare_trunk()
    middle = np.array([0.9, -3.15, 11.80])
    angles = np.linspace(0, 2 * math.pi, around, endpoint=False)
    center = POUCH - POUCH_LONG * 1.15
    # Its edge has to end inside her flesh, however the folds lie there: the first size from which on it does.
    sizes = np.linspace(0.90, 1.70, 41)
    tries = bare.cast(middle, np.stack([pouch(angles, size) for size in sizes]).reshape(-1, 3) - [0.55, 0, 0] - middle, "Trunk")
    inside = (art.distance(tries - unit(tries - middle) * 0.20) < -0.10).reshape(len(sizes), around)
    inside = inside & np.roll(inside, -1, 0) & np.roll(inside, -2, 0)
    inside[-3:] = True
    first = sizes[np.argmax(inside, axis=0)]
    first = np.max([np.roll(first, i) for i in range(-3, 4)], axis=0)       # Then an even line, never inside of it
    first = np.mean([np.roll(first, i) for i in range(-3, 4)], axis=0)
    edge = np.stack([pouch(np.array([a]), size)[0] for a, size in zip(angles, first)])
    t = np.linspace(0, 1, rings) ** 0.85
    flat = center + (edge[None] - center) * t[:, None, None]
    places = bare.cast(middle, flat.reshape(-1, 3) - [0.55, 0, 0] - middle, "Trunk").reshape(rings, around, 3)
    way = unit(places - middle)
    # It is held at its edge, inside the folds, and bulges in the middle.
    lift = 0.16 * (1 - t ** 2.5) - 0.20 * smooth(0.80, 1.0, t)
    places = places + way * lift[:, None, None]
    points = np.concatenate([places[:1, 0], places[1:].reshape(-1, 3)])

    def at(ring, i):
        return 0 if ring == 0 else 1 + (ring - 1) * around + i % around
    triangles = []
    for ring in range(rings - 1):
        for i in range(around):
            a, b, c, d = at(ring, i), at(ring, i + 1), at(ring + 1, i + 1), at(ring + 1, i)
            if ring:
                triangles.append((a, b, c))
            triangles.append((a, c, d))
    triangles = np.array(triangles)
    normal = np.cross(points[triangles[:, 1]] - points[triangles[:, 0]], points[triangles[:, 2]] - points[triangles[:, 0]])
    if (normal * (points[triangles].mean(1) - middle)).sum() < 0:
        triangles = triangles[:, ::-1]
    flat = points - POUCH
    span = np.stack([flat @ POUCH_LONG, flat @ POUCH_HIGH], 1)
    uv = np.stack([(span[:, 0] + 4.35) / 6.9, (span[:, 1] + 2.45) / 4.9], 1)
    depth = np.concatenate([[0.0], np.repeat(t[1:], around)])
    return points, triangles, uv, depth


# Where the young lie in the pouch (along it, above its middle, out of it), and how they are turned
YOUNG = ((-2.45, -0.05, 0.10, 0.4, 0.90), (-1.25, 0.62, 0.25, 2.1, 1.12), (-0.75, -0.80, 0.10, -0.7, 1.18), (0.45, 0.85, 0.20, 3.6, 1.22), (0.75, -0.62, 0.05, 1.2, 1.15))
# Places where they can push the skin out from the inside
PUSHES = ((-1.9, 0.35), (-0.4, -0.75), (0.75, 0.55))
# Where her hands lie on it, as bones that point away from the skin
HOLDS = {"Cradle.A": (-1.25, 0.10), "Cradle.B": (-0.85, -1.40)}


def make_young():
    """One that isn't born yet: a big head, a small bent body, and six thin limbs. A metre long, facing -X."""
    art, bones = Sculpture((-1.2, -1.2, -1.2), (1.2, 1.2, 1.2)), Skeleton()
    art.part("Young")
    begin(art, bones, "Young")
    bones.add("Body", None, (0.10, 0, -0.05), (0.12, 0, -0.45), (1, 0, 0))
    bones.add("Head", "Body", (0.04, 0, 0.02), (-0.06, 0, 0.42), (1, 0, 0))
    spine = art.tube("Young", [(0.02, 0, 0.10), (0.12, 0, -0.08), (0.13, 0, -0.28), (0.02, 0, -0.42)], [0.085, 0.125, 0.135, 0.085], k=0.06)
    bones.bind(spine, ["Head", "Body"], [0.0, 0.14], [0.0, 0.14])
    for p, r in (((-0.02, 0, 0.27), (0.215, 0.195, 0.235)), ((-0.12, 0, 0.17), (0.13, 0.125, 0.115))):
        bones.bind(art.egg("Young", p, r, k=0.09), ["Head"], [0.0], 0.0)
    for y in (-1, 1):
        art.egg("Young", (-0.225, y * 0.085, 0.20), (0.04, 0.050, 0.038), k=0.02, op=CUT, tag="Eye")
        for i, (start, knee, end) in enumerate((((0.03, 0.09, -0.02), (-0.17, 0.33, 0.05), (-0.34, 0.20, -0.10)), ((0.08, 0.10, -0.14), (0.00, 0.42, -0.10), (-0.24, 0.40, -0.26)),
                                                ((0.08, 0.08, -0.34), (-0.16, 0.24, -0.44), (0.05, 0.36, -0.62)))):
            path = np.array([start, between(start, knee, 0.5), knee, between(knee, end, 0.5), end]) * [1, y, 1]
            limb = art.tube("Young", path, [0.045, 0.032, 0.034, 0.024, 0.026], k=0.035)
            name = f"Limb.{'R' if y > 0 else 'L'}{i + 1}"
            bones.add(name, "Body", path[0], path[2], (0, 0, 1))
            bones.bind(limb, ["Body", name], [0.0, 0.05], [0.0, 0.08])
            way = unit(path[-1] - path[2])
            across = unit(np.cross(way, [0.3, 0.2, 1.0]))
            for spread in (-0.55, 0.0, 0.55):
                tip = path[-1] + (way * math.cos(spread) + across * math.sin(spread)) * 0.11
                bones.bind(art.tube("Young", [path[-1], between(path[-1], tip, 0.5), tip], [0.016, 0.012, 0.007], k=0.012), [name], [0.0], 0.0)
    art.bones = bones
    art.feel = [0.010, 0.0, 0.0, 0.3]
    return art


def make():
    art = Sculpture((-11.5, -17.5, -0.6), (11.5, 14.0, 18.8))
    bones = Skeleton()
    make_trunk(art, bones)
    make_belly(art, bones)
    make_bones_under_skin(art, bones)
    make_neck(art, bones)
    art.legs = [make_giant_arm(art, bones), make_giant_leg(art, bones)] + make_stilts(art, bones)
    art.hands = make_arms(art, bones)
    art.bones = bones
    art.feel = [0.050, 0.0, 0.0045, 1.0]
    art.calm = [*(HEAD + FACE * 0.7), 2.2, 0.08]
    art.dark = [("Eye", 0.03), ("Mouth", 0.015), ("Nostril", 0.02)]
    return art


def membrane_picture(size, path):
    """Orange skin that light comes through: thin in the middle, with veins, and thicker at its edge"""
    from PIL import Image
    from scipy.ndimage import gaussian_filter
    x, y = np.meshgrid((np.arange(size) + 0.5) / size, (np.arange(size) + 0.5) / size)
    l, h = x * 6.9 - 4.35, y * 4.9 - 2.45
    points = np.stack([np.zeros(size * size), l.ravel(), h.ravel()], 1)

    def waves(scale, seed):
        return _noises(points * scale, seed).reshape(size, size)
    a, b = waves(0.8, 5), waves(1.9, 6)
    veins = np.zeros((size, size))
    for scale, thick, much, seed in ((0.75, 20.0, 1.0, 11), (1.5, 15.0, 0.6, 12), (3.1, 11.0, 0.35, 13)):
        bent = _noises((points + np.stack([np.zeros(size * size), a.ravel() * 0.4, b.ravel() * 0.3], 1)) * scale, seed).reshape(size, size)
        veins = np.maximum(veins, np.clip(1 - np.abs(bent) * thick, 0, 1) * much * np.clip(0.75 + a, 0.2, 1))
    # How far from the edge, in metres
    t = np.clip(-l / POUCH_FRONT, 0, 1)
    edge = POUCH_ROUND * (1 - t) + POUCH_TIP * t - np.hypot(l + t * POUCH_FRONT, h)
    rim, wide = smooth(0.60, -0.05, edge), smooth(1.75, 0.35, edge)       # So that it seems to be lit from its middle
    wrinkles = np.clip(1 - np.abs(waves(4.0, 21)) * 6, 0, 1) * rim
    color = np.array([1.0, 0.70, 0.30]) * (1 + 0.14 * a + 0.07 * b)[..., None]
    color = color * (1 - rim[..., None]) + np.array([0.84, 0.50, 0.32]) * rim[..., None]
    color = color * (1 - 0.75 * veins[..., None]) + np.array([0.50, 0.15, 0.09]) * 0.75 * veins[..., None]
    color = color * (1 - 0.30 * wide[..., None])
    alpha = np.clip(0.10 + 0.05 * b + 0.30 * wide + 0.50 * rim + 0.36 * veins + 0.2 * wrinkles, 0, 0.97)
    image = np.concatenate([np.clip(color, 0, 1), alpha[..., None]], 2)
    Image.fromarray((image[::-1] * 255 + 0.5).astype(np.uint8)).save(path)
    high = gaussian_filter(0.6 * veins - 0.8 * wrinkles + 0.35 * a, size / 700)
    up, right = np.gradient(high, axis=0) * size * 0.010, np.gradient(high, axis=1) * size * 0.010
    long = np.sqrt(1 + up ** 2 + right ** 2)
    normal = np.stack([-right / long, -up / long, 1 / long], 2) * 0.5 + 0.5
    Image.fromarray((normal[::-1] * 255 + 0.5).astype(np.uint8)).save(path.with_name(path.name.replace("Color", "Normal")))


def _noises(points, seed):
    from numba import njit, prange
    global _many
    if "_many" not in globals():
        @njit(parallel=True)
        def _many(points, seed):
            out = np.empty(len(points))
            for i in prange(len(points)):
                out[i] = noise(points[i, 0], points[i, 1], points[i, 2], seed)
            return out
    return _many(points, seed)


def build(folder, blender, quick, make_):
    """Called by Make.py"""
    from PIL import Image
    import Bake
    import Glb
    import Mesh
    art = make()
    make_.say(f"{len(art.shapes)} solids, {len(art.lines)} lines, {len(art.bones.bones)} bones")
    parts, files, names = make_.make_skin(art, sys.modules[__name__], folder, blender, 0.05 if quick else 0.032, 50000 if quick else 130000,
                                          names=("Skin", "Limbs", "Womb"), size=1024 if quick else 4096, small=512 if quick else 1024)
    glb = Glb.Glb("Matriarch")
    bones = {name: dict(bone) for name, bone in art.bones.bones.items()}

    # The membrane, and places where something can push it from the inside
    points, triangles, uv, depth = membrane(art)
    weights = Mesh.weigh(art, points, triangles, follow(names, points), 1)[1]
    normals = np.zeros_like(points)
    flat = np.cross(points[triangles[:, 1]] - points[triangles[:, 0]], points[triangles[:, 2]] - points[triangles[:, 0]])
    for i in range(3):
        np.add.at(normals, triangles[:, i], flat)
    pushes = []
    for i, (l, h) in enumerate(PUSHES):
        place = points[np.argmin(np.linalg.norm(points - (POUCH + POUCH_LONG * l + POUCH_HIGH * h), axis=1) + 0.0 * depth)]
        near = points[np.argmin(np.hypot((points - POUCH) @ POUCH_LONG - l, (points - POUCH) @ POUCH_HIGH - h))]
        out = unit(near - [0.9, -3.15, 11.8])
        bones[f"Push.{i + 1}"] = dict(parent="Belly", start=near - out * 0.35, end=near, up=(0, 1, 0))
        pushes.append(0.85 * np.exp(-1.5 * (np.linalg.norm(points - near, axis=1) / 0.42) ** 2) * (depth < 0.93))
    pushes = np.array(pushes).T
    for name, (l, h) in HOLDS.items():
        near = points[np.argmin(np.hypot((points - POUCH) @ POUCH_LONG - l, (points - POUCH) @ POUCH_HIGH - h))]
        bones[f"Hold.{name}"] = dict(parent="Belly", start=near, end=near + unit(near - [0.9, -3.15, 11.8]) * 0.3, up=(0, 1, 0))
    more = pushes.sum(1, keepdims=True)
    skin_names = names + [f"Push.{i + 1}" for i in range(len(PUSHES))]
    skin_weights = np.concatenate([weights * (1 - np.minimum(more, 1)), pushes], 1)

    # The young
    child = make_young()
    p, quads, _ = Mesh.find_skin(child, 0.02, 0.0)
    own = Mesh.pieces_of(len(p), quads) == 0
    p, f = make_.reduce(blender, folder, "young", *Mesh.keep(p, quads, own), 1500 if quick else 4200)
    p, f = make_.clean(p, f)
    Mesh.settle(p, child.body(), 0.0, 1, 4, 0.02)
    n = child.normals(p, 0.0, 0, 0.01)
    child_names, child_weights = Mesh.weigh(child, p, f, np.zeros((len(p), len(child.bones.bones))), 1)
    young_names, young = [], []
    for i, (l, h, out, angle, size) in enumerate(YOUNG):
        near = points[np.argmin(np.hypot((points - POUCH) @ POUCH_LONG - l, (points - POUCH) @ POUCH_HIGH - h))]
        inwards = unit(np.array([0.9, -3.15, 11.8]) - near)
        middle = near + inwards * (0.40 - out)

        def place(q, move=True):
            q = turn(np.asarray(q, float), (1, 0, 0), angle)
            q = turn(q, (0, 0, 1), 0.25 * math.sin(i * 2.4))
            return middle + q * size if move else q
        # Deep enough that no foot comes through the membrane, also when it kicks
        for _ in range(4):
            q = place(p)
            near_q = np.argmin(np.hypot((q[:, None] - points[None]) @ POUCH_LONG, (q[:, None] - points[None]) @ POUCH_HIGH), axis=1)
            middle = middle + inwards * (((points[near_q] - q) @ inwards).max() + 0.13)
        make_.say(f"young {i + 1} lies {((middle - near) @ inwards):.2f} m deep, {(art.distance(place(p)) < 0).mean():.0%} of it in her flesh")
        for name, bone in child.bones.bones.items():
            bones[f"Young{i + 1}.{name}"] = dict(parent=f"Young{i + 1}.{bone['parent']}" if bone['parent'] else "Belly", start=place(bone['start']), end=place(bone['end']),
                                                up=place(bone['up'], False))
            young_names.append(f"Young{i + 1}.{name}")
        young.append((place(p), place(n, False), f))
    count = len(child_names)
    young_points, young_normals = np.concatenate([a for a, _, _ in young]), np.concatenate([b for _, b, _ in young])
    young_faces = np.concatenate([c + i * len(p) for i, (_, _, c) in enumerate(young)])
    young_weights = np.zeros((len(young_points), len(young_names)))
    for i in range(len(young)):
        young_weights[i * len(p):(i + 1) * len(p), i * count:(i + 1) * count] = child_weights

    glb.skeleton(bones)
    pictures = [[glb.picture(file) for file in three] for three in files]
    looks = []
    for name, (color, normal, surface) in zip(("Skin", "Limbs"), pictures):
        looks.append(glb.material(f"Matriarch {name}", picture=color, normal=normal, surface=surface, extras=dict(translucency=0.55, translucencyColor=[1.0, 0.46, 0.27], translucencyDepth=0.35)))
    color, normal, surface = pictures[2]
    looks.append(glb.material("Matriarch Womb", color=(1.0, 0.60, 0.30, 1), picture=color, normal=normal, surface=surface, glow=(1.0, 0.56, 0.15), glow_strength=1.5, glow_picture=color,
                              extras=dict(translucency=0.4, translucencyColor=[1.0, 0.40, 0.16], translucencyDepth=0.35)))
    # Two meshes, because one may have 256 bones at most
    for name, chosen in (("Matriarch Body", (0, 2)), ("Matriarch Limbs", (1,))):
        used = glb.mesh(name, [(*parts[i][:4], parts[i][4], looks[i]) for i in chosen], names)
        make_.say(f"{name}: {sum(len(parts[i][3]) for i in chosen)} triangles, {used} bones")
        assert used <= 256

    membrane_picture(512 if quick else 2048, folder / "Membrane_Color.png")
    see_through = glb.material("Matriarch Membrane", picture=glb.picture(folder / "Membrane_Color.png"), normal=glb.picture(folder / "Membrane_Normal.png"), roughness=0.16,
                               glow=(1.0, 0.56, 0.16), glow_strength=0.62, glow_picture=len(glb.json["textures"]) - 2, blend=True, two_sided=False,
                               # Ink lines go around the belly, not around what is in it.
                               extras=dict(glassy=1.0, solidDepth=True, translucency=0.6, thinness=1.0, translucencyColor=[1.0, 0.50, 0.20], translucencyDepth=0.35))
    glb.mesh("Matriarch Membrane", [(points, normals, uv, triangles, skin_weights, see_through)], skin_names)
    # Not black: the water around them glows, so they are only soft shadows in it.
    dark = glb.material("Matriarch Young", color=(0.30, 0.10, 0.05, 1), roughness=0.55, glow=(0.70, 0.26, 0.08), glow_strength=0.16)
    glb.mesh("Matriarch Young", [(young_points, young_normals, np.zeros((len(young_points), 2)), young_faces, young_weights, dark)], young_names)
    black = glb.material("Matriarch Eyes", color=(0.018, 0.012, 0.016, 1), roughness=0.06)
    eyes = [ball(head(EYE * [x, 1, 1] + [0, 0, -0.010]), EYE_BALL * 0.915 * HEAD_SIZE, [(1, 0, 0), HEAD_UP, FACE]) for x in (-1, 1)]
    ones = np.ones((len(eyes[0][0]), 1))
    glb.mesh("Matriarch Eyes", [(np.concatenate([e[0] for e in eyes]), np.concatenate([e[1] for e in eyes]), np.concatenate([e[2] for e in eyes]),
                                 np.concatenate([eyes[0][3], eyes[1][3] + len(ones)]), np.concatenate([ones, ones]), black)], ["Head"])
    pores = Bake.pores(512 if quick else 1024)
    Image.fromarray((pores[::-1] * 255 + 0.5).astype(np.uint8)).save(folder / "Skin_Pores.png")
    return glb.write(folder / "Mother.glb")


VIEWS = {
    "flank": dict(eye=(-24, 1.0, 9.0), target=(0, -2.2, 12.2), wide=0.66, sun=(-0.6, 0.5, 0.65)),
    "ref": dict(eye=(-31, 1.5, 3.0), target=(0, -1.0, 9.2), wide=0.95, floor=0.0, sun=(-0.5, 0.5, 0.75)),
    "left": dict(eye=(-60, -2, 12), target=(0, -2, 8.6), wide=0.52, floor=0.0),
    "right": dict(eye=(60, -2, 12), target=(0, -2, 8.6), wide=0.52, floor=0.0, sun=(0.55, 0.35, 0.75)),
    "front": dict(eye=(-6, 50, 8), target=(0, 0, 8.6), wide=0.52, floor=0.0),
    "back": dict(eye=(8, -50, 12), target=(0, -2, 8.6), wide=0.52, floor=0.0, sun=(0.5, -0.4, 0.75)),
    "top": dict(eye=(-8, 4, 60), target=(0, -2, 8.0), wide=0.56, floor=0.0),
    "quarter": dict(eye=(-26, 26, 9), target=(0, 0, 9.4), wide=0.75, floor=0.0),
    "rightquarter": dict(eye=(26, 24, 14), target=(0, -1, 9.4), wide=0.75, floor=0.0, sun=(0.55, 0.35, 0.75)),
    "face": dict(eye=(-1.6, 20, 10.6), target=(0, 9.8, 11.2), wide=0.50, tall=1.0, sun=(-0.6, 0.5, 0.65)),
    "profile": dict(eye=(-14, 13, 12), target=(0, 8.6, 12.0), wide=0.62, tall=0.9, sun=(-0.6, 0.5, 0.65)),
    "belly": dict(eye=(-19, -1.5, 11.0), target=(0, -2.8, 12.1), wide=0.62, sun=(-0.6, 0.5, 0.65)),
    "ribs": dict(eye=(17, 3, 16.0), target=(0, -2.4, 12.8), wide=0.75, sun=(0.35, 0.5, 0.7)),
    "hand": dict(eye=(-13.5, 13.5, 3.4), target=(-4.9, 7.2, 1.7), wide=0.60, floor=0.0, sun=(-0.6, 0.5, 0.65)),
    "foot": dict(eye=(-16, -3.5, 3.6), target=(-4.4, -7.8, 2.4), wide=0.60, floor=0.0, sun=(-0.6, 0.5, 0.65)),
    "cradle": dict(eye=(-12, 5.5, 13), target=(-6.6, -0.3, 10.4), wide=0.95, sun=(-0.6, 0.5, 0.65)),
    "stiltfoot": dict(eye=(13, 0.8, 3.2), target=(7.7, -1.5, 1.0), wide=0.75, floor=0.0, sun=(0.55, 0.35, 0.75)),
}
