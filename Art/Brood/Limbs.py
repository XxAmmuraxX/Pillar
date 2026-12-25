"""Hands, feet, thin legs and eyeballs, for every creature of the brood. Each function adds its solids and wrinkles to a
sculpture and its bones to a skeleton."""

import math

import numpy as np

from Sculpt import CREASE, CUT, GROOVE, LIPS, RIDGE, along, spline, turn, unit


class Skeleton:
    """Bones: a name, the bone it hangs from, where it starts and ends, and which way its back points."""

    def __init__(self):
        self.bones = {}
        self.chains = {}   # Which bones belong to which tube, and how far along it each begins
        self.limb = ""

    def add(self, name, parent, start, end, up=(0, 0, 1)):
        assert name not in self.bones, name
        assert parent is None or parent in self.bones, parent
        self.bones[name] = dict(parent=parent, start=np.asarray(start, float), end=np.asarray(end, float), up=unit(up), limb=self.limb)
        return name

    def chain(self, names, parent, points, up=(0, 0, 1)):
        """Bones one after the other, from point to point. up is for the first; the others bend it along."""
        before = None
        for name, start, end in zip(names, points[:-1], points[1:]):
            way = unit(np.asarray(end, float) - start)
            up = up if before is None else carry(up, before, way)
            parent = self.add(name, parent, start, end, up)
            before = way
        return parent

    def bind(self, shape, names, starts, soft):
        """Points on this tube follow these bones. starts: metres along it where each begins; soft: over how many
        metres one gives way to the next."""
        self.chains[shape] = (list(names), np.asarray(starts, float), np.broadcast_to(np.asarray(soft, float), len(starts)).copy())


def carry(up, before, after):
    """The back of a limb stays its back where the limb bends: up, turned like the bend turns before into after"""
    up = unit(up - before * np.dot(up, before))
    axis = np.cross(before, after)
    if np.linalg.norm(axis) < 1e-6:
        return up
    return turn(up, axis, math.atan2(np.linalg.norm(axis), np.dot(before, after)))


def begin(art, bones, limb):
    """What comes next belongs to this limb. Each is cut open along its sides to lay it flat for the textures."""
    art.limb = bones.limb = limb


def smooth(low, high, value):
    t = np.clip((value - low) / (high - low), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def between(a, b, t):
    return np.asarray(a, float) * (1 - t) + np.asarray(b, float) * t


STYLES = {
    # How long and thick the fingers are, how pointed, how wide the palm, how strong knuckles and wrinkles are
    "giant":    dict(long=0.88, thick=1.34, point=0.92, palm=1.14, deep=1.25, knuckle=0.9, wrinkle=1.0, nail=1.0, spread=1.15),
    "slender":  dict(long=1.28, thick=0.80, point=0.52, palm=0.86, deep=0.92, knuckle=1.15, wrinkle=0.7, nail=1.35, spread=0.95),
    "gripping": dict(long=1.22, thick=0.88, point=0.62, palm=0.92, deep=0.95, knuckle=1.25, wrinkle=0.9, nail=1.15, spread=1.1),
    "bony":     dict(long=1.45, thick=0.60, point=0.50, palm=0.62, deep=0.72, knuckle=1.5, wrinkle=0.8, nail=1.2, spread=1.25),
    "infant":   dict(long=1.02, thick=1.20, point=0.95, palm=1.05, deep=1.15, knuckle=0.8, wrinkle=1.1, nail=0.9, spread=1.35),
    "toes":     dict(long=0.92, thick=1.55, point=0.98, palm=1.22, deep=1.35, knuckle=0.7, wrinkle=1.0, nail=0.9, spread=1.20),
    "baby":     dict(long=0.72, thick=1.38, point=0.80, palm=1.05, deep=1.35, knuckle=0.5, wrinkle=0.8, nail=0.8, spread=1.1),
}
# In hand lengths, for a hand whose fingers point along x, with the thumb towards y: where each finger begins,
# how long its three bones are, how far it points aside, and how thick it is.
FINGERS = [
    ("Index",  (0.500, 0.128), (0.205, 0.125, 0.100), 0.10, 0.0455),
    ("Middle", (0.525, 0.040), (0.225, 0.145, 0.105), 0.01, 0.0470),
    ("Ring",   (0.500, -0.047), (0.205, 0.135, 0.105), -0.09, 0.0445),
    ("Little", (0.455, -0.128), (0.165, 0.095, 0.095), -0.22, 0.0385),
]
THUMB = ("Thumb", (0.115, 0.130), (0.195, 0.150, 0.120), 0.78, 0.0530)


def hand(art, bones, part, name, parent, wrist, ahead, back, side, size, style="slender", curl=0.25, fingers=5, wrist_radius=0.085,
         flat_on=None, seed=0, joints=3, fan=1.0, thumb=True):
    """side: +1 if the thumb is on the right when the back of the hand is up and the fingers point away from you.
    curl: how bent the fingers are (0 to 1). flat_on: the height of the ground that the fingertips rest on."""
    begin(art, bones, name)
    how = STYLES[style]
    ahead, back = unit(ahead), np.asarray(back, float)
    back = unit(back - ahead * np.dot(back, ahead))
    aside = np.cross(ahead, back) * side      # Towards the thumb
    wrist = np.asarray(wrist, float)

    def at(x, y, z=0.0):
        return wrist + (ahead * x + aside * y * how["palm"] + back * z) * size

    palm_end = at(0.50, 0.0)
    root = bones.add(name, parent, wrist, palm_end, back)
    chosen = FINGERS[:fingers - 1] if thumb else FINGERS[:fingers]
    # The palm: one thick ray for every finger, melted together, with the balls of the thumb and the little finger
    first = len(art.shapes)
    art.tube(part, [at(-0.06, 0, 0.0), at(0.05, 0, 0.0), at(0.16, 0, 0.0)], np.array([(1.0, 0.82), (1.05, 0.78), (1.0, 0.60)]) * wrist_radius * size,
             k=0.05 * size, up=back, tag="Palm")
    for finger, (x, y), _, _, thick in chosen:
        art.tube(part, [at(0.04, y * 0.35, -0.004), at(0.25, y * 0.80, 0.010), at(x, y, 0.004)],
                 np.array([(0.075, 0.060), (0.066, 0.056), (0.058, 0.052)]) * size * (how["deep"], how["deep"]), k=0.065 * size, up=back, tag="Palm")
    if thumb:
        art.egg(part, at(0.17, 0.105, -0.030), np.array([0.135, 0.062, 0.060]) * size * how["deep"], k=0.06 * size,
                axes=[unit(ahead + aside * 0.45), unit(aside - ahead * 0.45), back], tag="Palm")
    art.egg(part, at(0.20, -0.095, -0.026), np.array([0.150, 0.052, 0.054]) * size * how["deep"], k=0.06 * size, axes=[ahead, aside, back], tag="Palm")
    for shape in range(first, len(art.shapes)):
        bones.bind(shape, [root], [0.0], 0.0)

    random = np.random.default_rng(1000 + seed)
    everything = [(*finger, False) for finger in chosen] + ([(*THUMB, True)] if thumb else [])
    for number, (finger, (x, y), lengths, angle, thick, is_thumb) in enumerate(everything):
        angle = angle * how["spread"] * fan + random.uniform(-0.03, 0.03)
        lengths = np.array(lengths) * how["long"] * (0.86 if is_thumb and how["long"] > 1.1 else 1.0)
        thick = thick * how["thick"]
        way = unit(ahead * math.cos(angle) + aside * math.sin(angle))
        up = unit(back + (aside * -0.75 - ahead * 0.10 if is_thumb else 0.0))
        up = unit(up - way * np.dot(up, way))
        across = np.cross(way, up)
        bend = curl * random.uniform(0.85, 1.15)
        # Knuckle, middle joint, last joint, tip
        points = [at(x, y, 0.0 if not is_thumb else -0.02)]
        turned = -0.10 * (1 - curl) - (0.0 if is_thumb else 0.12) + bend * 0.75
        for i, length in enumerate(lengths):
            direction = way * math.cos(turned) - up * math.sin(turned)
            points.append(points[-1] + direction * length * size)
            turned += bend * (0.95 if i == 0 else 0.65)
        if flat_on is not None:
            # The fingers arch over the ground and rest on their pads.
            pad = flat_on + thick * size * 0.72
            start = points[0][2]
            for i, share in enumerate((0.42, 0.80, 1.0)):
                points[i + 1][2] = start + (pad - start) * share + 0.10 * thick * size * (1 - share)
        points = np.array(points)
        # A little in front of the knuckle inside the palm, then thicker at each joint
        inner = points[0] - unit(points[1] - points[0]) * 0.05 * size
        path = [inner, points[0], between(points[0], points[1], 0.5), points[1], between(points[1], points[2], 0.5), points[2],
                between(points[2], points[3], 0.55), points[3]]
        point = how["point"]
        knob = 0.10 * how["knuckle"]
        widths = np.array([1.10, 1.08, 0.94, 0.95 + knob, 0.88, 0.86 + knob * 0.9, 0.5 + 0.5 * point * 0.80, 0.70 * point]) * thick * size
        heights = widths * np.array([1.0, 1.0, 0.98, 1.0, 0.96, 0.95, 0.88, 0.80])
        shape = art.tube(part, path, np.stack([widths, heights], 1), k=(0.035 if not is_thumb else 0.05) * size, up=up, tag="Finger", cap=1.15)
        tube = art.shapes[shape]
        marks = [float(tube['s'][np.argmin(np.linalg.norm(tube['points'] - q, axis=1))]) for q in points]
        names = [f"{name}.{finger}.{i + 1}" for i in range(joints)]
        if joints == 3:
            bones.chain(names, root, points, up)
            bones.bind(shape, [root] + names, [0.0, marks[0], marks[1], marks[2]], np.array([0.0, 1.5, 1.1, 1.0]) * thick * size)
        else:
            bones.chain(names, root, [points[0], points[1], points[3]], up)
            bones.bind(shape, [root] + names, [0.0, marks[0], marks[1]], np.array([0.0, 1.5, 1.2]) * thick * size)
        if not is_thumb and how["knuckle"] > 0.6:
            art.egg(part, points[0] + up * 0.010 * size, np.array([0.050, 0.044, 0.046]) * size * how["thick"] * how["knuckle"] ** 0.4, k=0.04 * size,
                    axes=[way, across, up], tag="Palm")
            bones.bind(len(art.shapes) - 1, [root], [0.0], 0.0)
            # The tendon behind the knuckle
            art.line(part, [at(0.10, y * 0.35, 0.09), at(0.28, y * 0.75, 0.09), at(x - 0.03, y, 0.07)], 0.010 * size * how["knuckle"], 0.034 * size, kind=RIDGE)
        # Wrinkles over the joints, and creases below them
        r = thick * size
        if how["wrinkle"] > 0:
            for joint, count in ((1, 4), (2, 3)):
                for i in range(count):
                    art.ring(shape, marks[joint] + (i - (count - 1) / 2) * 0.30 * r, 0.075 * r * how["wrinkle"], 0.13 * r, middle=random.uniform(-0.2, 0.2),
                             reach=random.uniform(0.8, 1.35), tilt=random.uniform(-0.1, 0.1) * r, wobble=0.10 * r, seed=seed * 50 + number * 7 + i + joint * 3)
            for joint in (0, 1, 2):
                art.ring(shape, marks[joint] + 0.25 * r * (joint == 0), 0.11 * r * how["wrinkle"], 0.17 * r, middle=math.pi, reach=1.4, wobble=0.05 * r, seed=number + joint)
        if how["nail"] > 0:
            nail(art, part, points[2], points[3], up, widths[-2], heights[-2], how["nail"], point)
            bones.bind(len(art.shapes) - 1, [names[-1]], [0.0], 0.0)
    # Lines across the wrist
    return root


def nail(art, part, joint, tip, up, width, height, long, point):
    """A plate that lies in the skin of the fingertip, with a crease around it"""
    way = unit(tip - joint)
    up = unit(up - way * np.dot(up, way))
    across = np.cross(way, up)
    length = np.linalg.norm(tip - joint)
    middle = joint + way * length * (0.80 + 0.10 * long) + up * height * 0.52
    half = np.array([length * 0.36 * long, width * 0.70, height * 0.36])
    slope = unit(way - up * 0.10)
    top = np.cross(across, slope)
    if np.dot(top, up) < 0:
        top = -top
    art.egg(part, middle, half, k=0.01 * width, axes=[slope, across, top], tag="Nail")
    angles = np.linspace(0.55, 2 * math.pi - 0.55, 15)     # Open at the front, where the nail is free
    around = [middle + slope * half[0] * 0.96 * math.cos(a) + across * half[1] * 1.00 * math.sin(a) + top * half[2] * 0.30 for a in angles]
    art.line(part, around, 0.10 * width, 0.16 * width, kind=LIPS, smooth=False)


def stilt(art, bones, part, name, parent, points, radii, toes=5, seed=0, foot=1.5, ahead=(0, 1, 0), ground=0.0, spread=2.3, root_radius=0.55):
    """A leg like a stick: hip, knee, a second small knee, ankle. All points in metres, the last one is the ankle.
    Its foot is a bundle of roots on the ground."""
    begin(art, bones, name)
    points = [np.asarray(p, float) for p in points]
    random = np.random.default_rng(2000 + seed)
    hip, knee, second, ankle = points
    r = radii
    out = unit(knee - hip)
    names = [f"{name}.Hip", f"{name}.Thigh", f"{name}.Shin", f"{name}.Shank"]
    start = hip + unit(knee - hip) * root_radius * 0.6
    up = unit(np.cross(np.cross(knee - hip, ankle - knee), knee - hip) * -1.0 + np.array([0, 0, 1e-3]))
    shin = carry(up, out, unit(second - knee))
    shank = carry(shin, unit(second - knee), unit(ankle - second))
    # Straight bones, each a little bent, with round knobs between them
    legs = []
    for i, (a, b, ra, rb, sag, back) in enumerate(((hip, knee, r[0], r[1], 0.030, up), (knee, second, r[2], r[3], -0.022, shin), (second, ankle, r[4], r[5], 0.018, shank))):
        way = b - a
        side = unit(np.cross(way, np.cross(way, [0.3, 0.2, 1.0])))
        length = np.linalg.norm(way)
        middle = between(a, b, 0.5) + side * length * sag * random.uniform(0.6, 1.4)
        legs.append(art.tube(part, [a, between(a, middle, 0.5), middle, between(middle, b, 0.5), b],
                             [ra, between(ra, rb, 0.30) * 0.90, between(ra, rb, 0.5) * 0.84, between(ra, rb, 0.75) * 0.90, rb], k=0.10, tag="Stilt", up=back))
    knobs = [(knee, 1.12, r[1]), (second, 1.22, r[3])]
    for joint, large, size in knobs:
        way = unit(ankle - hip)
        art.egg(part, joint, np.array([size * large, size * large * 0.94, size * large * 1.22]), k=0.09, tag="Stilt", axes=[*side_axes(way), way])
    art.tube(part, [hip - out * root_radius * 0.8, hip + out * root_radius * 0.5, hip + out * root_radius * 1.6], [root_radius, root_radius * 0.80, r[0] * 1.08], k=0.12, tag="Socket")
    socket = len(art.shapes) - 1
    # The foot: roots that leave the ankle downwards and run out over the ground
    ahead = unit(np.asarray(ahead, float) * [1, 1, 0])
    foot_bone = f"{name}.Foot"
    sole = np.array([ankle[0], ankle[1], ground])
    bones.add(names[0], parent, hip, start, up)
    bones.add(names[1], names[0], start, knee, up)
    bones.add(names[2], names[1], knee, second, shin)
    bones.add(names[3], names[2], second, ankle, shank)
    bones.add(foot_bone, names[3], ankle, sole, ahead)
    bones.bind(socket, [names[0], names[1]], [0.0, root_radius * 1.6], [0.0, root_radius])
    bones.bind(legs[0], [names[0], names[1], names[2]], [0.0, 0.05, along([hip, knee])[-1]], [0.0, 0.3, 2.0 * r[1]])
    bones.bind(legs[1], [names[1], names[2], names[3]], [0.0, 0.0, along([knee, second])[-1]], [0.0, 2.0 * r[1], 2.0 * r[3]])
    bones.bind(legs[2], [names[2], names[3], foot_bone], [0.0, 0.0, along([second, ankle])[-1]], [0.0, 2.0 * r[3], 1.6 * r[5]])
    for which, bone_pair in ((socket - 2, names[1:3]), (socket - 1, names[2:4])):
        bones.bind(which, [bone_pair[0], bone_pair[1]], [0.0, -0.01], [0.0, 0.02])
    begin(art, bones, f"{name}.Foot")
    bones.bones[foot_bone]["limb"] = f"{name}.Foot"
    art.egg(part, ankle, np.array([1.0, 1.0, 1.25]) * r[5] * 1.25, k=0.08, tag="Stilt")
    bones.bind(len(art.shapes) - 1, [foot_bone], [0.0], 0.0)
    for i in range(toes):
        angle = (i / max(toes - 1, 1) - 0.5) * spread + random.uniform(-0.12, 0.12)
        if toes >= 5 and i == toes - 1:
            angle = math.pi + random.uniform(-0.3, 0.3)      # One points back.
        begin(art, bones, f"{name}.Foot{i + 1}")
        way = turn(ahead, (0, 0, 1), angle)
        length = foot * random.uniform(0.82, 1.12) * (0.75 if abs(angle) > 2.6 else 1.0)
        thick = r[5] * random.uniform(0.62, 0.78)
        low = ground + thick * 0.45
        path = [ankle + [0, 0, 0.02], ankle * [1, 1, 0] + way * length * 0.20 + [0, 0, low + (ankle[2] - ground) * 0.50],
                ankle * [1, 1, 0] + way * length * 0.45 + [0, 0, low + (ankle[2] - ground) * 0.10],
                ankle * [1, 1, 0] + way * length * 0.72 + [0, 0, low + 0.10 * length * random.uniform(0.4, 1.0)],
                ankle * [1, 1, 0] + way * length + [0, 0, ground + 0.03]]
        shape = art.tube(part, path, np.array([1.05, 0.95, 1.0, 0.72, 0.24]) * thick, k=0.05, tag="Root", up=(0, 0, 1))
        tube = art.shapes[shape]
        marks = [float(tube['s'][np.argmin(np.linalg.norm(tube['points'] - q, axis=1))]) for q in path]
        toe_names = [f"{name}.Toe{i + 1}.1", f"{name}.Toe{i + 1}.2"]
        bones.chain(toe_names, foot_bone, [path[1], path[2], path[4]], (0, 0, 1))
        bones.bind(shape, [foot_bone] + toe_names, [0.0, marks[1], marks[2]], np.array([0.0, 2.0, 2.0]) * thick)
        art.egg(part, path[2] + [0, 0, 0.2 * thick], np.array([1.15, 1.15, 1.05]) * thick, k=0.04, tag="Root")
        bones.bind(len(art.shapes) - 1, toe_names, [0.0, -0.01], [0.0, 0.02])
        for j in range(3):
            art.ring(shape, marks[2] + (j - 1) * 0.45 * thick, 0.07 * thick, 0.16 * thick, reach=1.3, wobble=0.08 * thick, seed=seed * 31 + i * 5 + j)
    begin(art, bones, name)
    # Wrinkled skin where the bones meet
    lengths = [along(art.shapes[leg]['points'])[-1] for leg in legs]
    for leg, s, size in ((legs[0], lengths[0], r[1]), (legs[1], 0.0, r[1]), (legs[1], lengths[1], r[3]), (legs[2], 0.0, r[3]), (legs[2], lengths[2], r[5])):
        inside = size * (0.9 if s == 0.0 else -0.9)
        art.rings(leg, s + inside, 5, size * 0.9, size * 0.10, size * 0.17, seed=seed * 17 + leg, reach=(0.9, 2.2), middle=random.uniform(-3, 3))
    return dict(foot=foot_bone, sole=sole, legs=legs)


def rolls(art, part, tag, points, core, fat, k=0.07, seed=0, wrinkle=1.0):
    """A limb of baby fat: a tube with thick discs around it that lean against each other, so that deep, uneven creases
    stay between them. points and core: the tube and how thick it is. fat: for each disc how far along it is (0 to 1),
    how thick it is, how high, and how far it leans, in radians. Gives the numbers of its solids."""
    random = np.random.default_rng(3000 + seed)
    tube = art.tube(part, points, core, k=0.12, tag=tag)
    line = art.shapes[tube]
    total = line['s'][-1]
    made = [tube]
    for i, (t, thick, high, lean) in enumerate(fat):
        s = t * total
        place = np.array([np.interp(s, line['s'], line['points'][:, a]) for a in range(3)])
        way = unit(np.array([np.interp(min(s + 0.05, total), line['s'], line['points'][:, a]) - np.interp(max(s - 0.05, 0), line['s'], line['points'][:, a]) for a in range(3)]))
        a, b = side_axes(way)
        angle = random.uniform(0, 2 * math.pi)
        towards = a * math.cos(angle) + b * math.sin(angle)
        way = unit(way + towards * math.tan(lean))
        a, b = side_axes(way)
        place = place + towards * thick * random.uniform(-0.05, 0.05)
        made.append(art.egg(part, place, (thick * random.uniform(0.97, 1.03), thick * random.uniform(0.97, 1.03), high), k=k, axes=[a, b, way], tag=tag))
    return made, total


def side_axes(way):
    a = np.cross(way, [0.0, 0.0, 1.0] if abs(way[2]) < 0.9 else [1.0, 0.0, 0.0])
    a = unit(a)
    return a, np.cross(way, a)


def arm(art, bones, part, name, parent, points, radii, up=(0, 0, 1), k=0.12, fat=0.0, seed=0, folds=1.0):
    """Shoulder, elbow, wrist, as one fleshy tube with wrinkles at the elbow. radii: at the shoulder, the middle of the
    upper arm, the elbow, the thickest place of the forearm, the wrist."""
    begin(art, bones, name)
    shoulder, elbow, wrist = [np.asarray(p, float) for p in points]
    upper, lower = elbow - shoulder, wrist - elbow
    bend = unit(unit(upper) - unit(lower) + 1e-6)     # The elbow sticks out a little.
    path = [shoulder - unit(upper) * radii[0] * 0.8, shoulder, between(shoulder, elbow, 0.45), elbow + bend * radii[2] * 0.20,
            between(elbow, wrist, 0.28), between(elbow, wrist, 0.68), wrist]
    sizes = [radii[0] * 1.10, radii[0], radii[1], radii[2], radii[3], between(radii[3], radii[4], 0.72), radii[4]]
    shape = art.tube(part, path, sizes, k=k, up=up, tag="Arm")
    tube = art.shapes[shape]
    marks = [float(tube['s'][np.argmin(np.linalg.norm(tube['points'] - q, axis=1))]) for q in (shoulder, elbow, wrist)]
    names = [f"{name}.Shoulder", f"{name}.Upper", f"{name}.Lower"]
    neck = shoulder + unit(upper) * min(radii[0] * 0.9, 0.3 * np.linalg.norm(upper))
    bones.add(names[0], parent, shoulder, neck, up)
    bones.add(names[1], names[0], neck, elbow, up)
    bones.add(names[2], names[1], elbow, wrist, carry(up, unit(upper), unit(lower)))
    bones.bind(shape, names, [0.0, marks[0] + np.linalg.norm(neck - shoulder), marks[1]], [0.0, radii[0] * 1.2, radii[2] * 2.0])
    if fat:
        art.egg(part, elbow + bend * radii[2] * 0.15, np.array([1.05, 1.0, 1.05]) * radii[2] * (1 + 0.2 * fat), k=radii[2] * 0.5, tag="Arm")
        bones.bind(len(art.shapes) - 1, names[1:], [0.0, -0.01], [0.0, 0.02])
    # Skin gathers at the elbow, more on the inside, and a little at the shoulder.
    inside = math.atan2(np.dot(-bend, unit(np.cross(unit(upper), up))), np.dot(-bend, unit(up - unit(upper) * np.dot(up, unit(upper)))))
    art.rings(shape, marks[1], 7, radii[2] * 0.95, radii[2] * 0.13 * folds, radii[2] * 0.19, seed=seed + 1, reach=(1.0, 2.2), middle=inside)
    art.rings(shape, marks[1], 5, radii[2] * 0.60, radii[2] * 0.08 * folds, radii[2] * 0.14, seed=seed + 2, reach=(0.8, 1.6), middle=inside + math.pi)
    art.rings(shape, marks[2] - radii[4] * 1.4, 4, radii[4] * 1.0, radii[4] * 0.10 * folds, radii[4] * 0.18, seed=seed + 3, reach=(1.0, 2.6))
    art.rings(shape, marks[0] + radii[0] * 0.8, 4, radii[0] * 0.8, radii[0] * 0.09 * folds, radii[0] * 0.16, seed=seed + 4, reach=(1.0, 2.0), middle=inside)
    return names[-1], unit(lower), shape


def ball(center, radius, axes, around=28, rings=16):
    """An eyeball. Its poles are in front and behind, so that the smooth side looks out."""
    points, uv = [], []
    for i in range(rings + 1):
        for j in range(around + 1):
            a, b = math.pi * i / rings, 2 * math.pi * j / around
            points.append((math.sin(a) * math.cos(b), math.sin(a) * math.sin(b), math.cos(a)))
            uv.append((j / around, i / rings))
    points, uv = np.array(points), np.array(uv)
    triangles = []
    for i in range(rings):
        for j in range(around):
            a, b, c, d = i * (around + 1) + j, i * (around + 1) + j + 1, (i + 1) * (around + 1) + j + 1, (i + 1) * (around + 1) + j
            triangles += [(a, d, c)] * (i < rings - 1) + [(a, c, b)] * (i > 0)
    world, triangles = points @ np.asarray(axes, float), np.array(triangles)
    if np.linalg.det(np.asarray(axes, float)) < 0:
        triangles = triangles[:, ::-1]       # These axes are mirrored, so the triangles must go round the other way.
    return center + world * radius, world, uv, triangles
