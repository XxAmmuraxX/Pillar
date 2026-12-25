"""One of the Matriarch's children: a sack of baby fat on one thick leg, a neck like a worm, a smooth face with black
eyes, and far too many arms. On all its limbs it just fits into a hallway. Standing up it would be four metres tall.

It walks on five limbs: the thick leg in the middle, two arms with big hands, and two thin legs behind that bend the
wrong way. A thin arm on its back holds on to walls and ceilings, another one feels around, and two tiny ones hang in front.

It is sculpted four times as large as it is, because the tools are made for its mother: 1 here is 25 centimetres.
X is to its right, Y is ahead, Z is up. The origin is on the ground below its body.
"""

import math
import sys

import numpy as np

from Limbs import Skeleton, arm, begin, between, hand, rolls, side_axes, smooth, stilt
from Sculpt import CREASE, CUT, GROOVE, LIPS, RIDGE, Sculpture, along, spline, turn, unit

SCALE = 0.25                               # From here to metres

HEAD = np.array([0.0, 6.62, 5.40])         # The middle of the skull
HEAD_UP = unit([0.0, -0.10, 0.99])
FACE = unit([0.0, 0.99, 0.10])
HEAD_SIZE = 1.52                           # Half of its height

NECK = [(0, 0.55, 8.35), (0, 1.35, 9.35), (0, 2.60, 9.98), (0, 3.95, 9.85), (0, 5.10, 9.05), (0, 5.85, 7.95), (0, 6.22, 6.95), (0, 6.32, 6.1)]
NECK_WIDTH = [2.00, 1.72, 1.50, 1.38, 1.28, 1.18, 1.08, 0.86]

LOW, HIGH = (-7.6, -6.0, -0.6), (7.6, 9.0, 15.4)


def head(p):
    """From the face to the world: x to its right, y up, z out of the face. 1 is half the height of the head."""
    p = np.asarray(p, float) * HEAD_SIZE
    return HEAD + p[..., 0:1] * np.array([1.0, 0, 0]) + p[..., 1:2] * HEAD_UP + p[..., 2:3] * FACE


def make_trunk(art, bones):
    """A body like a stack of cushions, narrow at the shoulders and heavy below"""
    begin(art, bones, "Trunk")
    art.part("Trunk")
    art.tube("Trunk", [(0, -0.75, 4.95), (0, -0.70, 5.9), (0, -0.40, 7.0), (0, 0.10, 8.0), (0, 0.55, 8.7)],
             [(1.55, 1.45), (1.95, 1.80), (1.95, 1.80), (1.65, 1.50), (1.30, 1.20)], k=0.4, up=(0, 1, 0), tag="Back")
    # The rolls lean towards each other, and hang lower in front.
    random = np.random.default_rng(12)
    table = np.array(((5.20, -0.50, 2.20, 2.05, 0.86, 0.05), (6.10, -0.40, 2.72, 2.48, 0.86, 0.12), (7.00, -0.22, 2.66, 2.38, 0.80, 0.20),
                      (7.82, 0.04, 2.32, 2.10, 0.70, 0.27), (8.52, 0.36, 1.92, 1.76, 0.60, 0.36)))
    for z, ahead, wide, deep, high, lean in table:
        way = unit([random.uniform(-0.06, 0.06), lean, 1.0])
        across = unit(np.cross([0, 1, 0], way))
        art.egg("Trunk", (random.uniform(-0.08, 0.08), ahead, z), (wide, deep, high), k=0.17, axes=[across, np.cross(way, across), way], tag="Roll")

    def hull(angle, z, out=0.0):
        """A place on a smooth body around all rolls. Angle 0 is in front, a quarter turn is to its right."""
        ahead, wide, deep = (np.interp(z, table[:, 0], table[:, i]) for i in (1, 2, 3))
        return np.stack([np.sin(angle) * (wide + out), ahead + np.cos(angle) * (deep + out), z], -1)
    # Soft folds that hang from the neck around its sides, one over the other
    for side, i, start, end, high, low, thick in ((-1, 0, 0.25, 2.55, 8.30, 7.45, 0.40), (-1, 1, 0.10, 2.35, 7.40, 6.35, 0.50), (-1, 2, 0.35, 2.60, 6.25, 5.30, 0.46),
                                                  (1, 3, 0.15, 2.45, 8.05, 7.10, 0.44), (1, 4, 0.30, 2.60, 6.95, 5.85, 0.52), (1, 5, 0.05, 2.20, 5.75, 5.00, 0.42)):
        t = np.linspace(0, 1, 10)
        z = high + (low - high) * (1.15 * np.sin(t * 2.25)) + 0.25 * t
        bulge = np.sin(math.pi * t) ** 0.6           # Its ends sink into the body.
        path = hull(side * (start + (end - start) * t), z, 0.0)
        path[:, :2] = path[:, :2] * (1 - (0.36 - 0.26 * bulge) / np.maximum(np.linalg.norm(path[:, :2] - [0, -0.2], axis=1, keepdims=True), 1e-6)[:, 0])[:, None]
        fold = art.tube("Trunk", path, np.stack([thick * (0.16 + 0.94 * bulge)] * 2, 1) * [1.0, 1.25], k=0.16, up=(0, 0, 1), tag="Fold")
        for j in range(4):
            art.ring(fold, along(art.shapes[fold]['points'])[-1] * (0.2 + 0.2 * j), 0.028, 0.07, middle=1.4 * j + i, reach=0.9, tilt=0.12, wobble=0.05, seed=500 + i * 5 + j)
    # Lines where the skin gathers
    for i in range(10):
        angle, z = -math.pi + 0.66 * i + random.uniform(-0.15, 0.15), 5.2 + 3.1 * ((i * 0.37) % 1.0)
        around = angle + np.linspace(-0.45, 0.45, 7)
        art.line("Trunk", hull(around, z + 0.16 * np.sin(around * 3 + i), 0.05), 0.045, 0.13)
    # The spine pushes through at the back.
    back, _ = spline(np.array([(0, 0.2, 10.4), (0, -1.6, 9.2), (0, -3.0, 7.6), (0, -3.2, 6.2), (0, -2.9, 5.0)], float), 11)
    for i, place in enumerate(art.onto(back, "Trunk")):
        art.egg("Trunk", place + unit([0, 1, 0.1]) * 0.05, (0.17, 0.20, 0.20), k=0.26, tag="Spine")
    # The navel, and what is left of the cord
    navel = art.cast((0, -0.3, 5.75), [(0.06, 1.0, -0.12)], "Trunk")[0]
    ring = np.linspace(0, 2 * math.pi, 13)
    art.line("Trunk", navel + np.stack([0.30 * np.sin(ring), np.zeros(13), 0.26 * np.cos(ring)], 1), 0.06, 0.13, kind=LIPS, smooth=False, fade=False)

    bones.add("Body", None, (0, -0.35, 6.4), (0, 0.65, 6.4))
    bones.add("Hips", "Body", (0, -0.45, 6.1), (0, -0.70, 4.7), (0, 1, 0))
    bones.add("Spine", "Body", (0, -0.35, 6.4), (0, -0.15, 7.5), (0, -1, 0))
    bones.add("Chest", "Spine", (0, -0.15, 7.5), (0, 0.50, 8.75), (0, -1, 0))
    bones.add("Belly", "Body", (0, 0.4, 6.7), (0, 1.5, 5.3), (0, 0, 1))
    bones.add("Breath.L", "Spine", (-0.8, -0.2, 7.0), (-2.1, -0.2, 7.0), (0, 1, 0))
    bones.add("Breath.R", "Spine", (0.8, -0.2, 7.0), (2.1, -0.2, 7.0), (0, 1, 0))
    begin(art, bones, "Cord")
    points = np.array([navel + [0, -0.12, 0], navel + [0.03, 0.30, -0.12], navel + [0.10, 0.52, -0.62], navel + [0.02, 0.42, -1.25], navel + [0.13, 0.50, -1.80], navel + [0.08, 0.56, -2.15]])
    cord = art.tube("Trunk", points, [0.20, 0.155, 0.135, 0.125, 0.105, 0.045], k=0.10, up=(0, 0, 1), tag="Cord")
    names = [f"Cord.{i + 1}" for i in range(3)]
    bones.chain(names, "Belly", [points[1], points[2], points[3], points[5]], (0, 1, 0))
    marks = along(art.shapes[cord]['points'])
    near = [marks[np.argmin(np.linalg.norm(art.shapes[cord]['points'] - q, axis=1))] for q in points[1:4]]
    bones.bind(cord, ["Belly"] + names, [0.0] + near, [0.0, 0.30, 0.35, 0.35])
    for i in range(8):
        art.ring(cord, 0.35 + 0.25 * i, 0.030, 0.055, middle=1.1 * i, reach=2.2, tilt=0.12, seed=700 + i)


def make_neck(art, bones):
    """Rings like an earthworm's, each of them a little different"""
    begin(art, bones, "Neck")
    art.part("Neck", 0.22)
    widths = np.array(NECK_WIDTH) * 0.945
    line, w = spline(np.array(NECK, float), 200, np.array(NECK_WIDTH))
    total = along(line)[-1]
    fat, at, random = [], 0.62, np.random.default_rng(7)
    while at < total - 1.55:
        width = float(np.interp(at / total, np.linspace(0, 1, 200), w[:, 0]))
        high = width * random.uniform(0.20, 0.27)
        fat.append((at / total, width * random.uniform(0.990, 1.020), high * 1.40, random.uniform(0.01, 0.05)))
        at += high * 1.66
    solids, long = rolls(art, "Neck", "Neck", NECK, widths, fat, k=0.085, seed=5)
    neck = solids[0]
    make_head(art, bones)

    points, _ = spline(np.array(NECK[1:7], float), 11)
    names = [f"Neck.{i + 1:02d}" for i in range(10)]
    bones.chain(names, "Chest", points, (0, -1, 0))
    tube = art.shapes[neck]
    marks = np.array([0.0] + [float(tube['s'][np.argmin(np.linalg.norm(tube['points'] - q, axis=1))]) for q in points])
    bones.add("Head", names[-1], points[-1], HEAD - HEAD_UP * HEAD_SIZE * 0.9, FACE)
    chain, soft = ["Chest"] + names + ["Head"], np.full(12, 0.62)
    bones.bind(neck, chain, marks, soft)
    for shape, (t, *_) in zip(solids[1:], fat):
        bones.bind(shape, chain, marks - t * long, soft)     # A disc is where it is along the neck.
    for i, (t, thick, high, _) in enumerate(fat):
        for j in range(2):
            art.ring(neck, t * long + (j - 0.5) * high * 0.7, 0.022, 0.050, middle=2.4 * i + 3 * j, reach=0.7 + 0.3 * math.sin(i * 1.9), wobble=0.03, seed=800 + i * 2 + j)
    bones.add("Jaw", "Head", head((0, -0.14, -0.06)), head((0, -0.74, 0.44)), HEAD_UP)
    for side, x in (("L", -1), ("R", 1)):
        for lid in ("Upper", "Lower"):
            bones.add(f"Lid.{lid}.{side}", "Head", head(EYE * [x, 1, 1]), head(EYE * [x, 1, 1] + [0, 0, 0.3]), turn(HEAD_UP, FACE, -x * EYE_TILT))


EYE = np.array([0.345, 0.050, 0.265])      # The middle of the right eyeball, on the scale of the head
EYE_BALL = 0.325
EYE_TILT = 0.40                            # The outer corners are higher.


def make_head(art, bones):
    s = HEAD_SIZE
    axes = [(1, 0, 0), HEAD_UP, FACE]

    def egg(p, r, k, op=0, tilt=0.0, tag="Head"):
        frame = [turn(np.array([1.0, 0, 0]), FACE, tilt), turn(HEAD_UP, FACE, tilt), FACE] if tilt else axes
        return art.egg("Neck", head(np.array(p)), np.array(r) * s, k=k * s, axes=frame, op=op, tag=tag)

    def tube(points, r, k, op=0, tag="Head", up=FACE):
        return art.tube("Neck", head(np.array(points)), np.array(r) * s, k=k * s, op=op, tag=tag, up=up)

    def crease(points, depth, width, kind=CREASE):
        art.line("Neck", head(np.array(points)), depth * s, width * s, kind=kind)

    egg((0, 0.26, -0.10), (0.755, 0.780, 0.800), 0.22)                # A smooth skull, too large for the rest
    egg((0, -0.36, 0.08), (0.545, 0.510, 0.530), 0.32)                # The face runs down to a small chin.
    egg((0, -0.78, 0.25), (0.200, 0.140, 0.180), 0.26)
    egg((0, -0.46, 0.38), (0.230, 0.190, 0.160), 0.22)                # Around the mouth
    for x in (-1, 1):
        egg((x * 0.33, -0.22, 0.38), (0.21, 0.20, 0.18), 0.20)        # Cheeks
        egg((x * 0.44, 0.10, 0.16), (0.285, 0.300, 0.340), 0.20)      # Temples, or the eyes would stick out
        egg((x * 0.735, -0.06, -0.16), (0.040, 0.110, 0.085), 0.035, tag="Ear")   # Ears that never grew
        egg((x * 0.775, -0.06, -0.13), (0.030, 0.055, 0.045), 0.03, op=CUT, tag="Ear")
    # The nose: hardly there
    tube([(0, 0.30, 0.585), (0, 0.10, 0.632), (0, -0.140, 0.688), (0, -0.215, 0.690)], [(0.030, 0.030), (0.030, 0.034), (0.044, 0.048), (0.042, 0.036)], 0.120)
    for x in (-1, 1):
        tube([(x * 0.028, -0.268, 0.695), (x * 0.030, -0.215, 0.675)], [(0.0130, 0.0100), (0.0100, 0.0090)], 0.010, op=CUT, tag="Nostril", up=HEAD_UP)
    for x in (-1, 1):
        c, n = math.cos(EYE_TILT), math.sin(EYE_TILT)

        def eye(u, v, z=0.0):
            u, v = np.asarray(u, float), np.asarray(v, float)
            return np.stack([x * (EYE[0] + u * c - v * n), EYE[1] + u * n + v * c, np.broadcast_to(EYE[2] + z, u.shape)], -1)

        egg((x * EYE[0], EYE[1], EYE[2]), (EYE_BALL, EYE_BALL, EYE_BALL), 0.085)
        # Almonds: pointed at the nose, round on the outside
        u = np.array([-0.255, -0.200, -0.110, 0.005, 0.108, 0.180, 0.220])
        middle_line = np.array([-0.030, -0.016, -0.002, 0.004, 0.004, 0.000, -0.006])
        half = np.array([0.012, 0.052, 0.104, 0.134, 0.124, 0.080, 0.018])
        art.tube("Neck", head(eye(u, middle_line, 0.24)), np.stack([half, np.full(7, 0.22)], 1) * s, k=0.020 * s, op=CUT, tag="Eye", up=FACE, step=0.018)
        egg((x * EYE[0], EYE[1], EYE[2] - 0.008), (EYE_BALL * 0.94,) * 3, 0.010, op=CUT, tag="Eye")
        fold = np.linspace(-0.27, 0.27, 11)
        crease(eye(fold, 0.178 - 1.75 * (fold - 0.02) ** 2, 0.27), 0.009, 0.028)
        bag = np.linspace(-0.24, 0.24, 11)
        crease(eye(bag, -0.170 + 1.6 * (bag - 0.02) ** 2, 0.27), 0.008, 0.030)
    # A small mouth that never quite closes
    smile = np.array([(-0.130, -0.520, 0.470), (-0.070, -0.500, 0.520), (0.0, -0.494, 0.535), (0.070, -0.500, 0.520), (0.130, -0.520, 0.470)])
    tube(smile + [0, 0.036, 0.0], [(0.008, 0.016), (0.019, 0.028), (0.024, 0.032), (0.019, 0.028), (0.008, 0.016)], 0.050)
    tube(smile * [0.9, 1, 1] + [0, -0.040, -0.004], [(0.010, 0.018), (0.024, 0.032), (0.030, 0.036), (0.024, 0.032), (0.010, 0.018)], 0.050)
    egg((0, -0.51, 0.20), (0.165, 0.090, 0.230), 0.03, op=CUT, tag="Mouth")
    tube(smile - [0, 0, 0.08], [(0.0110, 0.17), (0.0150, 0.20), (0.0170, 0.22), (0.0150, 0.20), (0.0110, 0.17)], 0.012, op=CUT, tag="Mouth")
    egg((0, -0.615, 0.690), (0.150, 0.050, 0.170), 0.09, op=CUT)
    crease([(0, -0.285, 0.62), (0, -0.405, 0.60)], 0.007, 0.030, kind=GROOVE)
    # The skin of the neck around the back of the head
    for i, (depth, thick, low) in enumerate(((-0.42, 0.050, 1.9), (-0.60, 0.075, 2.4))):
        around = np.linspace(-low, low, 23)
        ways = np.stack([np.sin(around), -np.cos(around) * 1.05, np.full(23, depth)], 1)
        ways[:, 2] -= 0.10 * np.abs(around) ** 1.5
        places = art.cast(HEAD - HEAD_UP * 0.1 * s, ways @ np.array([(1, 0, 0), HEAD_UP, FACE]), "Neck", -0.02 * s)
        t = np.linspace(-1, 1, 23)
        size = thick * s * np.clip(1.05 - 0.9 * t ** 4, 0.12, 1)
        art.tube("Neck", places, np.stack([size * 1.35, size], 1), k=0.050 * s, up=FACE, tag="Hood")


def make_leg(art, bones):
    """The thick one in the middle: rolls of fat, and a foot like a hand"""
    begin(art, bones, "Leg")
    art.part("Leg", 0.20)
    hip, knee, ankle = np.array([-0.25, -0.35, 4.95]), np.array([-0.42, 0.42, 2.95]), np.array([-0.45, -0.05, 0.95])
    points = [(-0.18, -0.55, 5.6), hip, (-0.36, 0.10, 3.9), knee, (-0.46, 0.22, 1.95), ankle]
    discs = ((0.17, 1.42, 0.80, 0.10), (0.385, 1.24, 0.66, 0.15), (0.560, 1.06, 0.50, 0.14), (0.730, 0.95, 0.56, 0.10), (0.890, 0.88, 0.40, 0.12))
    fat, long = rolls(art, "Leg", "Fat", points, [1.22, 1.16, 0.98, 0.88, 0.82, 0.76], discs, k=0.13, seed=21)
    names = ["Leg.Hip", "Leg.Thigh", "Leg.Shin"]
    bones.chain(names, "Hips", [np.array([-0.18, -0.55, 5.6]), hip, knee, ankle], (0, 1, 0))
    ahead = unit((-0.06, 1.0, -0.22))
    foot = hand(art, bones, "Leg", "Leg.Foot", names[-1], ankle, ahead, (0, 0.25, 1), -1, 3.05, style="toes", curl=0.13, wrist_radius=0.262, flat_on=0.0, seed=31, fan=1.30)
    tube = art.shapes[fat[0]]
    marks = np.array([float(tube['s'][np.argmin(np.linalg.norm(tube['points'] - q, axis=1))]) for q in (hip, knee, ankle)])
    starts, soft, chain = np.array([0.0, marks[0], marks[1], marks[2] - 0.1]), np.array([0.0, 0.9, 0.9, 0.6]), names + [foot]
    bones.bind(fat[0], chain, starts, soft)
    for shape, (t, *_) in zip(fat[1:], discs):
        bones.bind(shape, chain, starts - t * long, soft)
    begin(art, bones, "Leg")
    for i, at in enumerate((0.285, 0.475, 0.645, 0.815, 0.955)):
        art.ring(fat[0], long * at, 0.050, 0.085, tilt=0.06 * (-1) ** i, wobble=0.04, seed=900 + i)
    for i in range(16):      # Finer ones between them, more of them near the foot
        art.ring(fat[0], long * (0.30 + 0.68 * (i / 15) ** 0.8), 0.022, 0.055, middle=2.0 * i, reach=0.8 + 0.5 * math.sin(i * 1.7) ** 2, tilt=0.05 * math.sin(i * 2.9), wobble=0.05, seed=920 + i)
    return foot


def make_legs_behind(art, bones):
    """Nothing but bones, and they bend backwards"""
    art.part("Stilts", 0.16)
    thin = np.array([0.34, 0.225, 0.235, 0.170, 0.170, 0.125])
    legs = []
    for side, x in (("L", -1), ("R", 1)):
        legs.append(stilt(art, bones, "Stilts", f"Behind.{side}", "Hips", ((x * 1.05, -1.75, 5.45), (x * 1.75, -3.75, 4.35), (x * 1.95, -3.10, 2.30), (x * 2.05, -2.45, 0.62)), thin,
                          seed=40 + x, ahead=(x * 0.35, 1, 0), foot=1.15, toes=5, spread=1.9, root_radius=0.50)["foot"])
    return legs


def make_arms(art, bones):
    art.part("Arms", 0.20)
    done = {}

    def one(name, parent, points, radii, up, ahead, back, side, size, style, curl, seed, **more):
        lower, way, shape = arm(art, bones, "Arms", name, parent, points, radii, up=up, seed=seed, k=0.10, fat=more.pop("fat", 0.0), folds=more.pop("folds", 1.0))
        cuffs = more.pop("cuffs", ())
        palm = hand(art, bones, "Arms", f"{name}.Hand", lower, points[2], ahead, back, side, size, style=style, curl=curl, seed=seed, wrist_radius=radii[4] / size * 0.98, **more)
        names, starts, soft = bones.chains[shape]
        bones.chains[shape] = (names + [palm], np.append(starts, along(art.shapes[shape]['points'])[-1]), np.append(soft, radii[4] * 1.6))
        # Rolls of fat where it comes out of the body
        begin(art, bones, name)
        line = art.shapes[shape]
        for at, thick, high in cuffs:
            place = np.array([np.interp(at, line['s'], line['points'][:, i]) for i in range(3)])
            way = unit(np.asarray(points[1], float) - points[0])
            a, b = side_axes(unit(way + 0.12 * np.sin([at * 9, at * 5, at * 7])))
            egg = art.egg("Arms", place, (thick, thick, high), k=0.07, axes=[a, b, np.cross(a, b)], tag="Arm")
            names, starts, soft = bones.chains[shape]
            bones.bind(egg, names, np.asarray(starts) - at, soft)
        done[name] = palm

    for side, x in (("L", -1), ("R", 1)):
        # Long and thin, with hands that are far too large. It walks on them.
        one(f"Arm.{side}", "Chest", ((x * 1.62, 0.75, 7.35), (x * 5.05, 1.62, 5.75), (x * 4.30, 3.55, 1.10)), (0.62, 0.345, 0.335, 0.330, 0.245), (0, 0, 1),
            (x * 0.16, 0.96, -0.24), (0, 0.28, 1), -x, 2.75, "infant", 0.20, 51 + x, flat_on=0.0, fat=0.7, folds=1.2, cuffs=((0.55, 0.86, 0.30), (0.98, 0.72, 0.26), (1.36, 0.58, 0.22)))
        one(f"Tiny.{side}", "Belly", ((x * 0.72, 1.45, 6.05), (x * 1.22, 2.55, 5.55), (x * 0.88, 3.35, 5.05)), (0.30, 0.235, 0.190, 0.185, 0.120), (0, 0, 1),
            (-x * 0.25, 0.55, -0.80), (0, 0.8, 0.6), -x, 0.72, "baby", 0.45, 61 + x, fat=0.6, joints=2)
    one("Hold", "Chest", ((-0.95, -0.25, 9.05), (-2.75, -1.20, 11.15), (-2.55, 0.55, 13.30)), (0.50, 0.310, 0.285, 0.265, 0.180), (0, -1, 0.2),
        (0.02, 0.75, 0.66), (0, -0.7, 0.7), 1, 1.75, "slender", 0.18, 71, fat=0.3, cuffs=((0.45, 0.62, 0.24), (0.78, 0.50, 0.20)))
    one("Feel", "Chest", ((0.95, -0.35, 9.00), (3.15, 0.25, 10.95), (4.85, 2.35, 10.15)), (0.40, 0.215, 0.215, 0.180, 0.125), (0, 0, 1),
        (0.55, 0.82, -0.12), (0, 0.15, 1), -1, 1.55, "bony", 0.30, 72, cuffs=((0.40, 0.50, 0.20),))
    return done


# ---------------------------------------------------------------- What follows which bone

def follow(names, points):
    """How much the places without a tube of their own follow each bone: its body, and its face"""
    pulls = {}
    x, y, z = points.T
    body = 1.0 - np.maximum(smooth(3.6, 4.4, y), smooth(9.6, 10.2, z) * smooth(0.8, 1.4, y))
    left = body.copy()

    def take(name, share):
        nonlocal left
        pulls[name] = pulls.get(name, 0.0) + left * share
        left = left * (1.0 - share)
    take("Belly", smooth(0.35, 1.7, y) * smooth(7.7, 6.4, z) * 0.85)
    for side, mirror in (("L", -1), ("R", 1)):
        away = np.linalg.norm((points - [mirror * 2.1, -0.3, 6.9]) / [0.9, 1.7, 1.2], axis=1)
        take(f"Breath.{side}", 0.70 * (1 - smooth(0.25, 1.0, away)))
    take("Hips", smooth(6.35, 5.1, z))
    take("Chest", smooth(7.1, 8.3, z))
    take("Spine", smooth(6.1, 7.0, z))
    take("Body", 1.0)

    left = 1.0 - body
    local = (points - HEAD) / HEAD_SIZE
    u, v, w = local[:, 0], local @ HEAD_UP, local @ FACE
    c, n = math.cos(EYE_TILT), math.sin(EYE_TILT)
    for side, mirror in (("L", -1), ("R", 1)):
        across, high = u * mirror - EYE[0], v - EYE[1]
        a, b = across * c + high * n, high * c - across * n
        around = (1 - smooth(0.26, 0.37, np.abs(a))) * smooth(0.22, 0.34, w)
        take(f"Lid.Upper.{side}", around * np.where(b > 0, 1 - smooth(0.135, 0.290, b), 0.0))
        take(f"Lid.Lower.{side}", around * np.where(b <= 0, 1 - smooth(0.130, 0.270, -b), 0.0) * 0.9)
    corner = np.maximum(np.abs(u) - 0.115, 0.0)
    half = 0.004 + corner * 0.95
    lower = smooth(-0.500 + half, -0.500 - half, v)
    take("Jaw", lower * smooth(-0.45, 0.02, w + 0.25 * np.minimum(v + 0.6, 0.0)))
    take("Head", 1.0)
    result = np.zeros((len(points), len(names)))
    for name, pull in pulls.items():
        result[:, names.index(name)] = pull
    return result


# ---------------------------------------------------------------- How the skin is laid flat and coloured

def charts(art, points, limb, half, bone):
    """Which patch of the textures each place belongs to"""
    part = np.array([".Shin" if name.endswith((".Shin", ".Shank")) and name.startswith("Behind") else "" for name in bone])
    label = np.array([f"{name}{section}{'+' if back else '-'}" for name, section, back in zip(limb, part, half)], dtype=object)
    trunk, neck = limb == "Trunk", limb == "Neck"
    label[trunk] = np.where(points[trunk, 0] < 0, "Trunk+", "Trunk-")
    line, _ = spline(np.array(NECK, float), 60)
    way = unit(np.gradient(line, axis=0))
    p = points[neck]
    nearest = np.argmin(((p[:, None] - line[None]) ** 2).sum(2), axis=1)
    outer = np.cross(np.array([1.0, 0, 0]), way)[nearest]
    front = ((p - line[nearest]) * outer).sum(1) > 0
    local = (p - HEAD) / HEAD_SIZE
    below, w = smooth(1.15, 0.65, local @ HEAD_UP), local @ FACE
    label[neck] = np.where(np.where(front, 0.35, -0.35) * (1 - below) + (w + 0.22) * below > 0, "Neck+", "Neck-")
    for tag, name in (("Eye", "Socket"), ("Mouth", "Mouth")):
        close = np.flatnonzero(neck)[np.abs(art.to(points[neck], tag)) < 0.03]
        label[close] = [f"{name}{'+' if tag == 'Mouth' or points[i, 0] > 0 else '-'}" for i in close]
    return label


def share(label):
    if label.startswith(("Socket", "Mouth")):
        return 0.4
    for start, value in (("Neck+", 1.45), ("Neck-", 0.95), ("Trunk", 0.95), ("Leg.Foot", 1.25), ("Leg", 1.0), ("Behind", 0.95), ("Tiny", 1.3), ("Cord", 0.8)):
        if label.startswith(start):
            return value
    return 1.35 if ".Hand" in label else 1.0


CARE = 0.012


def importance(art, points):
    """Where triangles are worth more: around the eyes and the mouth, and in the hands"""
    limb = np.array(["Hand" in shape['limb'] or "Foot" in shape['limb'] for shape in art.shapes])[art.probe(points, 1)[0][:, 0, 1]]
    result = np.where(limb, 0.35, 0.0)
    near = (points[:, 1] > 5.0) & (points[:, 2] < 7.5) & (np.abs(points[:, 0]) < 1.6)
    local = (points[near] - HEAD) / HEAD_SIZE
    u, v, w = np.abs(local[:, 0]), local @ HEAD_UP, local @ FACE
    away = np.minimum(np.hypot(u - EYE[0], v - EYE[1]) - 0.24, np.hypot(np.maximum(u - 0.14, 0), v + 0.50) - 0.08)
    result[near] = np.where(w > 0.0, 0.25 + 0.65 * smooth(0.22, 0.0, away), result[near])
    return np.round(result, 1)


def picture_of(label):
    return 0


COLORS = np.array([(0.900, 0.775, 0.690), (0.885, 0.680, 0.590), (0.880, 0.770, 0.640), (0.820, 0.420, 0.375), (0.540, 0.320, 0.385),
                   (0.470, 0.240, 0.225), (0.520, 0.500, 0.640), (0.830, 0.710, 0.610), (0.035, 0.016, 0.022), (0.260, 0.205, 0.165)])
LOOK = np.array([0.8, 1.0, 0.70, 0.55])       # Size of the patterns, veins, dirt, and up to which height there is dirt


def blood(art):
    """Places where blood shows through the skin: joints, knuckles, toes, the nose"""
    spots = []
    for name, bone in art.bones.bones.items():
        long = np.linalg.norm(bone['end'] - bone['start'])
        last = name.rsplit(".", 1)[-1]
        if last in ("1", "2", "3") and (".Hand." in name or ".Foot." in name or "Toe" in name):
            spots.append((*bone['start'], 0.42 * long, 0.42))
            if last == "3" or "Toe" in name and last == "2":
                spots.append((*bone['end'], 0.55 * long, 0.50))
        elif last in ("Lower", "Shin", "Shank", "Foot", "Hand"):
            spots.append((*bone['start'], min(0.30 * long, 0.55), 0.34))
    for p, radius, much in (((0, -0.20, 0.66), 0.13, 0.45), ((-0.36, -0.24, 0.52), 0.24, 0.30), ((0.36, -0.24, 0.52), 0.24, 0.30), ((0, -0.50, 0.56), 0.17, 0.28),
                            ((-0.36, 0.04, 0.60), 0.34, 0.40), ((0.36, 0.04, 0.60), 0.34, 0.40)):
        spots.append((*head(np.array(p, float)), radius * HEAD_SIZE, much))
    spots.append((*art.bones.bones["Cord.1"]["start"], 0.5, 0.6))
    spots.append((*art.bones.bones["Cord.3"]["end"], 0.6, 0.85))
    return np.array(spots)


def marks(art, points):
    """Nails, the dark inside of eyes and mouth, their rims, and what is wet (0 to 1)"""
    result = np.zeros((len(points), 4))
    result[:, 0] = smooth(0.012, 0.0, art.to(points, "Nail"))
    near = points[:, 1] > 5.0
    if near.any():
        p = points[near]
        for tag, rim, full in (("Eye", 0.13, 1.0), ("Mouth", 0.065, 0.8), ("Nostril", 0.040, 0.6)):
            away = np.abs(art.to(p, tag))
            result[near, 1] = np.maximum(result[near, 1], smooth(0.020, 0.006, away))
            result[near, 2] = np.maximum(result[near, 2], smooth(rim, 0.02, away) * full)
    return result


def make():
    art = Sculpture(LOW, HIGH)
    bones = Skeleton()
    make_trunk(art, bones)
    make_neck(art, bones)
    art.feet = [make_leg(art, bones)] + make_legs_behind(art, bones)
    art.hands = make_arms(art, bones)
    art.bones = bones
    art.feel = [0.030, 0.0, 0.0035, 0.8]
    art.calm = [*(HEAD + FACE * 0.4), 1.9, 0.12]
    art.dark = [("Eye", 0.03), ("Mouth", 0.012), ("Nostril", 0.015)]
    return art


def build(folder, blender, quick, make_):
    """Called by Make.py"""
    import Glb
    from Limbs import ball
    art = make()
    make_.say(f"{len(art.shapes)} solids, {len(art.lines)} lines, {len(art.bones.bones)} bones")
    parts, files, names = make_.make_skin(art, sys.modules[__name__], folder, blender, 0.05 if quick else 0.030, 24000 if quick else 72000, thin=0.035,
                                          names=("Skin",), size=1024 if quick else 4096)
    glb = Glb.Glb("Child")
    glb.skeleton({name: dict(bone, start=np.asarray(bone['start']) * SCALE, end=np.asarray(bone['end']) * SCALE) for name, bone in art.bones.bones.items()})
    color, normal, surface = [glb.picture(file) for file in files[0]]
    skin = glb.material("Child Skin", picture=color, normal=normal, surface=surface, extras=dict(translucency=0.65, translucencyColor=[1.0, 0.44, 0.28], translucencyDepth=0.07))
    points, normals, uv, faces, weights = parts[0]
    used = glb.mesh("Child Body", [(points * SCALE, normals, uv, faces, weights, skin)], names)
    make_.say(f"Child Body: {len(faces)} triangles, {used} bones")
    black = glb.material("Child Eyes", color=(0.012, 0.009, 0.012, 1), roughness=0.05)
    eyes = [ball(head(EYE * [x, 1, 1] + [0, 0, -0.016]) * SCALE, EYE_BALL * 0.915 * HEAD_SIZE * SCALE, [(1, 0, 0), HEAD_UP, FACE]) for x in (-1, 1)]
    ones = np.ones((len(eyes[0][0]), 1))
    glb.mesh("Child Eyes", [(np.concatenate([e[0] for e in eyes]), np.concatenate([e[1] for e in eyes]), np.concatenate([e[2] for e in eyes]),
                             np.concatenate([eyes[0][3], eyes[1][3] + len(ones)]), np.concatenate([ones, ones]), black)], ["Head"])
    return glb.write(folder / "Child.glb")


VIEWS = {
    "front": dict(eye=(-3.5, 27, 5.0), target=(0, 0.5, 6.4), wide=0.62, floor=0.0),
    "side": dict(eye=(-27, 2.0, 7.0), target=(0, 1.6, 6.2), wide=0.62, floor=0.0),
    "quarter": dict(eye=(-19, 20, 8), target=(0, 1.0, 6.0), wide=0.62, floor=0.0),
    "back": dict(eye=(16, -23, 9), target=(0, 0, 6.0), wide=0.62, floor=0.0, sun=(0.5, -0.5, 0.75)),
    "ref": dict(eye=(1.6, 13.5, 4.4), target=(-0.2, 0.5, 6.0), wide=1.30, floor=0.0, sun=(0.5, 0.5, 0.65)),
    "face": dict(eye=(-1.0, 15, 5.4), target=(0, 6.5, 5.7), wide=0.46, tall=1.0, sun=(-0.6, 0.5, 0.65)),
    "profile": dict(eye=(-10, 8.5, 6.5), target=(0, 5.6, 6.8), wide=0.62, tall=0.9, sun=(-0.6, 0.5, 0.65)),
    "belly": dict(eye=(-6, 13, 3.6), target=(0, 0.5, 6.0), wide=0.62, sun=(-0.6, 0.5, 0.65)),
    "hand": dict(eye=(-9.5, 10.5, 3.6), target=(-4.5, 4.2, 0.9), wide=0.60, floor=0.0, sun=(-0.6, 0.5, 0.65)),
    "foot": dict(eye=(-5.0, 9.0, 3.0), target=(-0.5, 1.2, 0.9), wide=0.70, floor=0.0, sun=(-0.6, 0.5, 0.65)),
    "behind": dict(eye=(8.5, -9.5, 3.6), target=(1.0, -2.6, 2.6), wide=0.80, floor=0.0, sun=(0.55, -0.35, 0.75)),
}
