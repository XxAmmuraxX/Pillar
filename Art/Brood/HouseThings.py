"""What stands, hangs and lies in the house. Every function gives a Shape, or adds to one. Things that stand on the floor have
their origin there, in the middle, and look towards +Z. See House.py and README.md."""

import math

import numpy as np

from HouseShapes import SCALE, Shape, X, Y, Z, place, turn, unit, vec


# --- Parts of the house --------------------------------------------------------------------------------------------------

def baluster(shape, foot, height, material="Dark wood", thick=0.021, tilt=0.0, simple=False):
    """A turned bar below a rail"""
    t = thick
    profile = [(t * 0.95, 0.0), (t * 0.95, 0.13), (t * 0.58, 0.17), (t * 0.72, 0.24), (t * 0.98, 0.44), (t * 0.58, 0.77), (t * 0.95, 0.83), (t * 0.95, 1.0)]
    if simple:
        profile = [(t * 0.95, 0.0), (t * 0.60, 0.20), (t * 1.00, 0.45), (t * 0.60, 0.78), (t * 0.95, 1.0)]
    piece = Shape(int(shape.random.integers(1 << 30)))
    piece.lathe(material, [(r, h * height) for r, h in profile], sides=5, smooth=75)
    shape.put(piece, place(foot, tilt=tilt))


def newel(shape, foot, height, material="Dark wood"):
    """The post at the end of a rail, with a ball on top"""
    x, y, z = foot
    for low, high, half in ((0.0, 0.30, 0.055), (0.30, 0.33, 0.062), (0.80, 0.83, 0.058), (0.83, 0.96, 0.052), (0.96, 0.99, 0.066)):
        shape.box(material, (x - half, y + low * height, z - half), (x + half, y + high * height, z + half), grain=1, bevel=0.007)
    shape.lathe(material, [(0.044, 0.33), (0.030, 0.36), (0.042, 0.42), (0.046, 0.52), (0.036, 0.70), (0.028, 0.76), (0.044, 0.80)], (x, y, z), sides=10)
    shape.lathe(material, [(0.030, 0.99 * height), (0.024, 1.01 * height), (0.050, 1.04 * height), (0.056, 1.07 * height), (0.040, 1.115 * height), (0.0, 1.128 * height)], (x, y, z), sides=12)


def shutter(width, height):
    shape = Shape(5)
    bar, thick = 0.048, 0.030
    shape.box("Shutters", (0, 0, 0), (bar, height, thick), grain=1, skip="-z")
    shape.box("Shutters", (width - bar, 0, 0), (width, height, thick), grain=1, skip="-z")
    for y in (0.0, height * 0.46, height - bar * 1.2):
        shape.box("Shutters", (bar, y, 0), (width - bar, y + bar * 1.2, thick), grain=0, skip="-z-x+x")
    for low, high in ((bar * 1.2, height * 0.46), (height * 0.46 + bar * 1.2, height - bar * 1.2)):
        count = int((high - low) / 0.058)
        for i in range(count):
            y = low + (i + 0.5) * (high - low) / count
            shape.quad("Shutters", (bar, y - 0.026, thick * 0.92), (width - 2 * bar, 0, 0), (0, 0.040, -thick * 0.80), grain="right")
    return shape


def knob(shape, at, way, material="Brass"):
    shape.lathe(material, [(0.033, 0.0), (0.029, 0.008), (0.011, 0.011), (0.011, 0.030), (0.029, 0.043), (0.031, 0.058), (0.021, 0.070), (0.0, 0.074)], at, way, sides=8, smooth=75)


def door_leaf(kind, width, height, hand):
    """Its origin is at the hinge. It reaches along +X, or -X if hand is -1, and opens towards +Z"""
    shape = Shape(11)
    thick, back = 0.045, -0.012
    w, h = width - 0.012, height - 0.014
    front, rear = back, back - thick
    wood = "Dark wood"
    stile = 0.118 if w > 0.9 else 0.09
    if kind == "Small":
        rows = [(0.17, 0.72), (0.86, h - 0.11)]
        columns = [(stile, w - stile)]
    elif kind == "Front":
        rows = [(0.22, 0.68), (0.86, 1.98)]
        columns = [(stile, (w - 0.10) / 2), ((w + 0.10) / 2, w - stile)]
    elif kind == "Back":
        rows = [(0.22, 0.86), (1.04, 2.08)]
        columns = [(stile, w - stile)]
    else:
        rows = [(0.23, 0.76), (0.93, 1.65), (1.76, h - 0.125)]
        columns = [(stile, (w - 0.105) / 2), ((w + 0.105) / 2, w - stile)]
    y0 = 0.007
    glass = kind in ("Front", "Back")
    for facing, z in ((1, front), (-1, rear)):
        right = X * facing
        origin = vec(0.006 if facing > 0 else 0.006 + w, y0, z)
        # Uprights go through, cross boards lie between them
        xs = [0.0, *(c for column in columns for c in column), w]
        for i in range(0, len(xs), 2):
            shape.quad(wood, origin + right * xs[i], right * (xs[i + 1] - xs[i]), Y * h)
        ys = [0.0, *(r for row in rows for r in row), h]
        for a, b in columns:
            for i in range(0, len(ys), 2):
                shape.quad(wood, origin + right * a + Y * ys[i], right * (b - a), Y * (ys[i + 1] - ys[i]), grain="right")
            for number, (low, high) in enumerate(rows):
                corner = origin + right * a + Y * low
                if glass and number == 1:
                    n = vec(0, 0, facing)
                    for start, along in ((corner, right * (b - a)), (corner + right * (b - a), Y * (high - low)), (corner + right * (b - a) + Y * (high - low), -right * (b - a)), (corner + Y * (high - low), -Y * (high - low))):
                        inward = np.cross(n, unit(along))
                        shape.quad(wood, start, along, inward * 0.014 - n * 0.016, grain="right")
                        shape.quad(wood, start + inward * 0.014 - n * 0.016, along, -n * (thick / 2 - 0.016), grain="right")
                    if facing > 0:
                        shape.quad("Milky glass", corner - n * (thick / 2), right * (b - a), Y * (high - low), whole=(0, 0, 1, 1))
                else:
                    shape.panel(wood, corner, right * (b - a), Y * (high - low), deep=0.014, border=0.024, raised=0.034 if kind != "Small" else 0.05)
    low, high = vec(0.006, y0, rear), vec(0.006 + w, y0 + h, front)
    shape.box(wood, low, high, grain=1, skip="-z+z")
    at = w - 0.055
    lift = 0.98 if kind != "Small" else 0.92
    for z, way in ((front, Z), (rear, -Z)):
        shape.box("Brass", (at - 0.024, lift - 0.13, z - 0.002 * way[2]), (at + 0.024, lift + 0.075, z + 0.003 * way[2]), skip="-z" if way is Z else "+z")
        knob(shape, (at, lift, z + 0.003 * way[2]), way)
        shape.tile("Black", [(at + 0.0045 * math.cos(a) * s, lift - 0.075 + 0.009 * math.sin(a), z + 0.0036 * way[2]) for s in (1,) for a in np.linspace(0, 2 * math.pi, 7)[:-1]], way)
    for y in (0.22, h * 0.52, h - 0.22):           # Hinges
        shape.lathe("Brass", [(0.0, -0.052), (0.0075, -0.045), (0.0075, 0.045), (0.0, 0.052)], (0.0, y, 0.0), sides=5)
        shape.quad("Brass", (0.0, y - 0.045, front + 0.0012), (0.030, 0, 0), (0, 0.090, 0))
    if kind == "Front":                            # A knocker and a slot for letters
        shape.lathe("Iron", [(0.0, 0.0), (0.030, 0.0), (0.030, 0.010), (0.012, 0.022), (0.0, 0.026)], (w / 2 + 0.006, 1.62, rear), -Z, sides=10)
        ring = [(w / 2 + 0.006 + 0.042 * math.cos(a), 1.575 + 0.050 * math.sin(a), rear - 0.024) for a in np.linspace(0, 2 * math.pi, 15)[:-1]]
        shape.tube("Iron", ring, 0.0065, sides=6, closed=True)
        shape.box("Brass", (w / 2 - 0.12, 0.745, rear - 0.004), (w / 2 + 0.132, 0.80, rear + 0.001), bevel=0.002)
    if hand < 0:
        mirrored = Shape(12)
        return mirrored.put(shape, np.diag([-1.0, 1.0, 1.0, 1.0]))
    return shape


def blinds(shape, corner, right, facing, width, height):
    """Slats in front of a window, of which some hang askew. corner: the lower left end of the window"""
    random = np.random.default_rng(8)
    right, facing = unit(right), unit(facing)
    head = 0.045
    shape.box("Blinds", *box_ends(corner + Y * (height - head) - right * 0.0, right * width + Y * head + facing * 0.045), grain=None)
    pitch, wide = 0.056, 0.050
    count = int((height - head - 0.05) / pitch)
    for i in range(count):
        y = height - head - 0.045 - i * pitch
        tilt = math.radians(28 + random.normal(0, 3))
        left_drop, right_drop = random.normal(0, 0.0015, 2)
        if i > count - 7:                    # The lowest ones have come off at one end
            right_drop -= 0.012 * (i - count + 7) ** 1.25
        if i in (6, 7):
            left_drop -= 0.020 * (i - 5)
        if i == 12:
            continue
        a = corner + right * 0.012 + Y * (y + left_drop) + facing * 0.024
        b = corner + right * (width - 0.012) + Y * (y + right_drop) + facing * 0.024
        over = facing * math.cos(tilt) * wide / 2 + Y * math.sin(tilt) * wide / 2 * -1
        crown = Y * 0.004
        points = np.empty((3, 4, 3))
        for n, t in enumerate((0.0, 0.33, 0.67, 1.0)):
            p = a + (b - a) * t - Y * 0.004 * math.sin(math.pi * t)
            points[:, n] = p - over, p + crown, p + over
        shape.sheet("Blinds", points)
    for t in (0.14, 0.5, 0.86):             # Tapes
        p = corner + right * width * t + facing * 0.024
        shape.quad("Blinds", p - right * 0.006 + Y * 0.10 + facing * 0.027, right * 0.012, Y * (height - head - 0.10))
    path = [corner + right * (width - 0.07) + Y * h + facing * (0.052 + 0.006 * math.sin(h * 9)) for h in np.linspace(height - head, 0.42, 7)]
    shape.tube("Linen", path, 0.0022, sides=4)
    shape.lathe("Dark wood", [(0.0, -0.045), (0.010, -0.040), (0.008, -0.01), (0.003, 0.0)], path[-1], sides=7)


def box_ends(corner, size):
    other = corner + size
    return np.minimum(corner, other), np.maximum(corner, other)


def curtains(shape, hard, corner, right, facing, width, height, half=False, seed=0):
    """Two old curtains on a rod. half: a short one over the lower part only"""
    random = np.random.default_rng(seed)
    right, facing = unit(right), unit(facing)
    top = height * (0.60 if half else 1.0) + (0.0 if half else 0.10)
    a, b = corner - right * (0.10 if not half else 0.0) + Y * top, corner + right * (width + (0.10 if not half else 0.0)) + Y * top
    hard.tube("Brass", [a - right * 0.05, b + right * 0.05], 0.009, sides=7)
    if not half:
        for p, way in ((a - right * 0.05, -right), (b + right * 0.05, right)):
            hard.lathe("Brass", [(0.009, 0.0), (0.020, 0.010), (0.022, 0.024), (0.012, 0.036), (0.0, 0.040)], p, way, sides=8)
        for p in (a - right * 0.02, b + right * 0.02):
            hard.tube("Brass", [p, p - facing * 0.075], 0.006, sides=5)
    full = b - a
    for side in (0, 1):
        share = random.uniform(0.16, 0.30) if not half else 0.49
        start, way = (a, full * share) if side == 0 else (b, -full * share)
        drop = (top + random.uniform(-0.02, 0.12)) if not half else top - 0.04
        folds = int(np.linalg.norm(way) / 0.075) + 2
        columns, rows = folds * 4 + 1, 4
        points = np.empty((rows, columns, 3))
        torn = random.uniform(0.0, 0.10, columns) * (random.random(columns) > 0.6)
        for i in range(rows):
            v = i / (rows - 1)
            spread = 1.0 + (0.12 * v - 0.22 * math.sin(math.pi * min(v * 1.25, 1.0)) if not half else 0.0)
            for j in range(columns):
                u = j / (columns - 1)
                wave = math.sin(u * folds * 2 * math.pi + 0.7 * math.sin(3 * v + seed)) * (0.018 + 0.012 * v)
                points[i, j] = start + way * u * spread - Y * (v * (drop - torn[j] * (v == 1.0))) + facing * (wave + 0.004)
        if side == 0:
            points = points[:, ::-1]
        shape.sheet("Curtain", points[:, ::-1] if np.dot(np.cross(points[0, 1] - points[0, 0], points[1, 0] - points[0, 0]), facing) < 0 else points)


# --- Tools for furniture -------------------------------------------------------------------------------------------------

def pillow(shape, material, middle, half, power=5.0, n=4, sag=0.0, turned=None, ripple=0.0, skip=""):
    """A box with round edges and soft sides. power: 2 is a ball, 10 nearly a box. sag: how far its top gives way in the middle.
    skip: sides that nobody sees, such as "-y+x"."""
    middle, half = vec(middle), vec(half)
    t = np.linspace(-1, 1, n + 1)
    t = np.sign(t) * np.abs(t) ** 0.8
    a, b = np.meshgrid(t, t)
    phase = shape.random.uniform(0, 6.28, 3)
    for axis in range(3):
        for sign in (-1, 1):
            if "-+"[sign > 0] + "xyz"[axis] in skip:
                continue
            i, j = (axis + 1) % 3, (axis + 2) % 3
            p = np.empty(a.shape + (3,))
            p[..., axis], p[..., i], p[..., j] = sign, a * sign, b
            q = p / (np.abs(p) ** power).sum(-1, keepdims=True) ** (1.0 / power)
            normal = np.sign(q) * np.abs(q) ** (power - 1.0) / half
            points = q * half
            if sag:
                points[..., 1] -= sag * np.clip(q[..., 1], 0, 1) * np.clip(1 - q[..., 0] ** 2, 0, 1) * np.clip(1 - q[..., 2] ** 2, 0, 1)
            if ripple:
                points += unit(normal) * ripple * np.sin(q @ np.array([9.0, 5.0, 8.0]) + phase[0])[..., None]
            normal = unit(normal)
            uv = np.stack([points[..., i], points[..., j]], -1) + shape.somewhere(material)
            if turned is not None:
                points, normal = points @ turned.T, normal @ turned.T
            rows = n + 1
            number = np.arange(rows * rows).reshape(rows, rows)
            c = [number[:-1, :-1].ravel(), number[:-1, 1:].ravel(), number[1:, 1:].ravel(), number[1:, :-1].ravel()]
            triangles = np.concatenate([np.stack([c[0], c[1], c[2]], 1), np.stack([c[0], c[2], c[3]], 1)])
            shape.add(material, points + middle, normal, uv / SCALE.get(material, (1, 1)), triangles)


def turned_leg(shape, material, at, height, thick=0.032, sides=8, simple=False):
    """A leg from the lathe, with a square top"""
    x, y, z = at
    t = thick
    profile = [(t * 0.55, 0.0), (t * 0.75, 0.05 * height), (t * 0.50, 0.09 * height), (t * 0.95, 0.30 * height), (t * 1.05, 0.52 * height), (t * 0.60, 0.70 * height), (t * 0.95, 0.74 * height), (t * 0.60, 0.78 * height)]
    if simple:
        profile = [(t * 0.60, 0.0), (t * 0.55, 0.08 * height), (t * 1.00, 0.42 * height), (t * 0.62, 0.78 * height)]
    shape.lathe(material, profile, (x, y, z), sides=sides, smooth=75)
    shape.box(material, (x - t, y + 0.78 * height, z - t), (x + t, y + height, z + t), grain=1, skip="+y")


def handle(shape, at, way=Z, material="Brass", size=0.015):
    shape.lathe(material, [(size * 0.42, 0.0), (size, size * 1.3), (0.0, size * 2.1)], at, way, sides=6, smooth=75)


def cupboard_front(shape, material, x0, x1, y0, y1, z, rows=1, columns=2, knobs=True, metal="Brass"):
    """Doors or drawers on a flat front that looks along +Z"""
    w, h = (x1 - x0) / columns, (y1 - y0) / rows
    gap = 0.004
    for i in range(columns):
        for j in range(rows):
            a, b = x0 + i * w + gap, y0 + j * h + gap
            c, d = x0 + (i + 1) * w - gap, y0 + (j + 1) * h - gap
            edge = min(0.055, 0.22 * min(c - a, d - b))
            shape.box(material, (a, b, z), (c, d, z + 0.018), grain=1, skip="-z+z")
            front = z + 0.018
            flat = d - b < 0.22
            for low, size in (((a, b, front), (c - a, edge)), ((a, d - edge, front), (c - a, edge))):
                shape.quad(material, low, (size[0], 0, 0), (0, size[1], 0), grain="right")
            for low in ((a, b + edge, front), (c - edge, b + edge, front)):
                shape.quad(material, low, (edge, 0, 0), (0, d - b - 2 * edge, 0))
            shape.panel(material, (a + edge, b + edge, front), (c - a - 2 * edge, 0, 0), (0, d - b - 2 * edge, 0), deep=0.008, border=0.014, raised=0.016, grain="right" if flat else "up")
            if knobs:
                if columns == 1 or flat:
                    for x in ((a + c) / 2,) if c - a < 0.5 else (a + 0.25 * (c - a), a + 0.75 * (c - a)):
                        handle(shape, (x, (b + d) / 2, front), Z, metal)
                else:
                    handle(shape, (c - 0.03 if i % 2 == 0 else a + 0.03, b + 0.62 * (d - b), front), Z, metal)


def garment(shape, material, top, wide=0.21, length=0.95, seed=0, sleeves=True):
    """A coat or dress that hangs from a hook or hanger. top: where its collar is"""
    random = np.random.default_rng(seed)
    phase = random.uniform(0, 6.28)
    # From the collar over the shoulders to the hem: (how far down, half the width, half the depth, how deep the folds are)
    cuts = [(0.0, 0.34, 0.046, 0.0), (0.030, 0.62, 0.062, 0.0), (0.085, 0.96, 0.066, 0.0), (0.30, 0.90, 0.078, 0.004), (0.62, 0.94, 0.088, 0.014), (1.0, 1.06, 0.100, 0.022)]
    columns = 11
    angles = np.linspace(0, 2 * math.pi, columns)
    points = np.empty((len(cuts), columns, 3))
    for i, (down, w, d, fold) in enumerate(cuts):
        drop = down if down < 0.1 else 0.085 + (length - 0.085) * (down - 0.085) / 0.915
        flat = np.sign(np.sin(angles)) * np.abs(np.sin(angles)) ** 0.7            # Flatter in front and behind than an egg
        out = d + fold * np.cos(angles * 5 + phase + 1.5 * down)
        points[i] = np.stack([wide * w * np.cos(angles) + 0.35 * fold * np.cos(angles * 4 + phase), np.full(columns, -drop) - 0.012 * down * np.sin(angles + phase), out * flat], 1)
    points[:, -1] = points[:, 0]
    shape.sheet(material, (points + vec(top))[:, ::-1])
    if length > 0.8:                        # A collar, and the edge where it closes
        for side in (-1, 1):
            a = vec(top) + vec(side * 0.30 * wide, 0.004, 0.050)
            shape.add(material, [a, vec(top) + vec(side * 0.50 * wide, -0.09, 0.076), vec(top) + vec(0.0, -0.21, 0.088)] if side < 0 else [a, vec(top) + vec(0.0, -0.21, 0.088), vec(top) + vec(side * 0.50 * wide, -0.09, 0.076)],
                      [Z] * 3, np.array([(0.0, 0.0), (0.1, 0.1), (0.0, 0.2)]) + random.random(2), [(0, 1, 2)])
    if sleeves:
        for side in (-1, 1):
            path = [vec(top) + p for p in (vec(side * wide * 0.80, -0.085, 0.0), vec(side * (wide + 0.030), -0.17, 0.006), vec(side * (wide + 0.050), -0.42, 0.028), vec(side * (wide + 0.035), -0.66, 0.055))]
            shape.tube(material, path, [0.052, 0.060, 0.052, 0.047], sides=5, caps=False)
            shape.tile("Black", [path[-1] + Y * 0.012 + vec(0.043 * math.cos(a), 0, 0.043 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 6)[:-1]], -Y)


# --- Living room -----------------------------------------------------------------------------------------------------------

def table(width, depth, height, material="Dark wood", thick=0.036, leg=0.042, apron=0.044):
    shape = Shape(21)
    shape.box(material, (-width / 2, height - thick, -depth / 2), (width / 2, height, depth / 2), grain=0, bevel=0.009)
    e, h = 0.09, height - thick
    for x in (-1, 1):
        for z in (-1, 1):
            turned_leg(shape, material, (x * (width / 2 - e), 0.0, z * (depth / 2 - e)), h, leg)
    for z in (-1, 1):
        shape.box(material, (-width / 2 + e, h - apron, z * (depth / 2 - e) - 0.012), (width / 2 - e, h, z * (depth / 2 - e) + 0.012), grain=0, skip="+y-x+x")
    for x in (-1, 1):
        shape.box(material, (x * (width / 2 - e) - 0.012, h - apron, -depth / 2 + e), (x * (width / 2 - e) + 0.012, h, depth / 2 - e), grain=2, skip="+y-z+z")
    return shape


def chair():
    shape = Shape(22)
    wood = "Dark wood"
    seat = 0.455
    shape.box(wood, (-0.215, seat - 0.030, -0.20), (0.215, seat, 0.215), grain=2, bevel=0.010)
    for x in (-0.18, 0.18):
        turned_leg(shape, wood, (x, 0.0, 0.175), seat - 0.03, 0.021, sides=6, simple=True)
        shape.tube(wood, [(x, 0.0, -0.215), (x, 0.44, -0.180), (x * 1.02, 0.72, -0.205), (x * 1.04, 0.99, -0.265)], 0.022, sides=5)
        shape.box(wood, (x - 0.010, 0.16, -0.19), (x + 0.010, 0.185, 0.16), grain=2, skip="-z+z")
    shape.box(wood, (-0.17, 0.21, 0.165), (0.17, 0.235, 0.185), grain=0, skip="-x+x")
    for y, z, tall, bevel in ((0.93, -0.245, 0.095, 0.004), (0.62, -0.193, 0.045, 0.0)):
        shape.beam(wood, (-0.185, y, z), (0.185, y, z), 0.016, tall, up=(0, 1, -0.2), bevel=bevel)
    for x in np.linspace(-0.105, 0.105, 4):
        shape.tube(wood, [(x, 0.625, -0.194), (x, 0.90, -0.238)], 0.010, sides=4, caps=False)
    return shape


def seat_for(count, material="Red cloth"):
    """An armchair for one, or a sofa for more"""
    shape = Shape(23 + count)
    w = 0.60 * count
    half = w / 2
    shape.box("Brown cloth", (-half - 0.10, 0.12, -0.38), (half + 0.10, 0.27, 0.36), skip="-y+y")
    for x in (-half - 0.12, half + 0.12):
        for z in (-0.34, 0.33):
            shape.lathe("Dark wood", [(0.016, 0.0), (0.030, 0.05), (0.034, 0.12)], (x, 0, z), sides=6)
    for i in range(count):
        x = -half + 0.60 * (i + 0.5)
        pillow(shape, material, (x, 0.355, 0.045), (0.297, 0.095, 0.345), 5, 4, sag=0.045, skip="-y-z-x+x")
        pillow(shape, material, (x, 0.655, -0.265), (0.292, 0.275, 0.105), 5, 4, turned=turn(-12, 0), skip="-y-z")
    pillow(shape, material, (0, 0.52, -0.40), (half + 0.16, 0.42, 0.085), 7, 4, skip="-y")
    for side in (-1, 1):
        x = side * (half + 0.10)
        shape.box(material, (x - 0.075, 0.13, -0.42), (x + 0.075, 0.56, 0.37), grain=1, skip="-y")
        shape.lathe(material, [(0.0, 0.0), (0.085, 0.004), (0.100, 0.02), (0.100, 0.78), (0.085, 0.80), (0.0, 0.804)], (x + side * 0.015, 0.565, -0.42), Z, sides=10)
        shape.lathe("Dark wood", [(0.024, 0.0), (0.020, 0.010), (0.0, 0.012)], (x + side * 0.015, 0.565, 0.385), Z, sides=8)
    # Something pulled the stuffing out
    pillow(shape, "Linen", (half - 0.18, 0.455, 0.20), (0.075, 0.030, 0.055), 2.5, 3, ripple=0.012)
    return shape


def fireplace(width=1.40, high=1.18, deep=0.45):
    """A chimney breast's lower part: bricks around a black hole, with a wooden shelf. Its back is at z = 0"""
    shape = Shape(26)
    hole_w, hole_h = 0.78, 0.72
    front = deep
    shape.wall("Bricks", Z, front, (-width / 2, 0.0), (width / 2, high), [(-hole_w / 2, hole_w / 2, -1, hole_h)])
    for x, facing in ((-width / 2, -X), (width / 2, X)):
        shape.wall("Bricks", facing, x, (0.0, 0.0), (front, high))
    back = 0.10
    for x, facing in ((-hole_w / 2, X), (hole_w / 2, -X)):
        shape.wall("Dark bricks", facing, x, (back, 0.0), (front, hole_h))
    shape.wall("Dark bricks", Z, back, (-hole_w / 2, 0.0), (hole_w / 2, hole_h))
    shape.level("Black", hole_h, (-hole_w / 2, back), (hole_w / 2, front), up=False)
    shape.level("Dark bricks", 0.03, (-hole_w / 2, back), (hole_w / 2, front))
    shape.box("Stone", (-width / 2 - 0.08, 0.0, front - 0.01), (width / 2 + 0.08, 0.035, front + 0.42), grain=0, bevel=0.008, skip="-y")
    wood = "Dark wood"
    for x in (-1, 1):
        shape.box(wood, (x * (width / 2 - 0.16), 0.03, front), (x * (width / 2 + 0.02), high - 0.10, front + 0.055), grain=1, bevel=0.006, skip="-y")
        shape.box(wood, (x * (width / 2 - 0.18), 0.03, front), (x * (width / 2 + 0.04), 0.17, front + 0.075), grain=1, bevel=0.006, skip="-y")
        shape.box(wood, (x * (width / 2 - 0.18), high - 0.30, front), (x * (width / 2 + 0.04), high - 0.24, front + 0.080), grain=0, bevel=0.006)
    shape.box(wood, (-width / 2 - 0.02, high - 0.22, front), (width / 2 + 0.02, high - 0.02, front + 0.060), grain=0, bevel=0.006)
    shape.box(wood, (-width / 2 - 0.10, high - 0.02, front - 0.02), (width / 2 + 0.10, high + 0.030, front + 0.155), grain=0, bevel=0.010)
    for x in np.linspace(-0.26, 0.26, 6):          # Grate and burnt logs
        shape.tube("Iron", [(x, 0.05, back + 0.05), (x, 0.13, back + 0.10), (x, 0.13, front - 0.08), (x, 0.24, front - 0.05)], 0.008, sides=4)
    for (x, y, z), turned, r in (((-0.24, 0.185, 0.24), 8, 0.050), ((-0.20, 0.180, 0.34), -10, 0.044), ((-0.16, 0.265, 0.29), 24, 0.042)):
        a = vec(x, y, z)
        shape.tube("Black", [a, a + turn(turned) @ vec(0.44, 0.01, 0)], [r, r * 0.86], sides=7)
    return shape


def tall_clock():
    shape = Shape(27)
    wood = "Dark wood"
    for (a, b), half, deep in (((0.0, 0.34), 0.235, 0.135), ((0.34, 0.40), 0.215, 0.120), ((0.40, 1.42), 0.165, 0.095), ((1.42, 1.48), 0.215, 0.120), ((1.48, 1.98), 0.225, 0.130), ((1.98, 2.03), 0.255, 0.150)):
        shape.box(wood, (-half, a, -deep), (half, b, deep), grain=1 if b - a > 0.3 else 0, bevel=0.006)
    shape.panel(wood, (-0.17, 0.05, 0.136), (0.34, 0, 0), (0, 0.24, 0), deep=0.012)
    shape.box(wood, (-0.125, 0.46, 0.094), (0.125, 1.36, 0.108), grain=1, skip="-z", bevel=0.005)
    shape.quad("Black", (-0.090, 0.52, 0.1085), (0.18, 0, 0), (0, 0.78, 0))
    shape.quad("Window glass", (-0.090, 0.52, 0.111), (0.18, 0, 0), (0, 0.78, 0), whole=(0, 0, 1, 1))
    shape.beam("Brass", (0.012, 1.28, 0.1095), (0.030, 0.70, 0.1095), 0.010, 0.0015, up=(0, 0, 1))
    shape.lathe("Brass", [(0.055, 0.0), (0.050, 0.002), (0.0, 0.003)], (0.031, 0.68, 0.109), Z, sides=14)
    shape.quad("Photographs", (-0.165, 1.565, 0.1315), (0.33, 0, 0), (0, 0.33, 0), whole=(0.80, 0.30, 0.20, 0.20))
    ring = [(0.165 * math.cos(a), 1.73 + 0.165 * math.sin(a), 0.136) for a in np.linspace(0, 2 * math.pi, 21)[:-1]]
    shape.tube("Brass", ring, 0.008, sides=4, closed=True)
    points = [(-0.225, 2.03), (0.225, 2.03), (0.225, 2.06), (0.10, 2.13), (0.045, 2.10), (0.0, 2.17), (-0.045, 2.10), (-0.10, 2.13), (-0.225, 2.06)]
    shape.tile(wood, [(x, y, 0.13) for x, y in points], Z, along=Y)
    shape.tile(wood, [(x, y, 0.10) for x, y in points[::-1]], -Z, along=Y)
    for (a, b), (c, d) in zip(points[1:], points[2:] + points[:1]):
        shape.quad(wood, (a, b, 0.13), (0, 0, -0.03), (c - a, d - b, 0))
    return shape


def books(shape, corner, width, seed, deep=0.17):
    """A row of books that stand on a board, some of them fallen over. corner: the lower left front end"""
    random = np.random.default_rng(seed)
    x = 0.0
    while x < width - 0.05:
        thick, tall = random.uniform(0.018, 0.045), random.uniform(0.17, 0.27)
        if random.random() < 0.10:
            x += random.uniform(0.03, 0.09)
            continue
        material = ("Leather", "Red cloth", "Dark cloth", "Brown cloth", "Leather")[random.integers(5)]
        lean = random.uniform(8, 20) if random.random() < 0.12 else 0.0
        piece = Shape(int(random.integers(1 << 30)))
        d = deep * random.uniform(0.72, 0.95)
        piece.box(material, (0, 0, -d), (thick, tall, 0), grain=1, skip="-y-z+y")
        piece.box("Paper", (0.002, tall - 0.006, -d), (thick - 0.002, tall - 0.004, -0.004), skip="-y-z-x+x")
        shape.put(piece, place(vec(corner) + vec(x + (tall * math.sin(math.radians(lean))), 0, random.uniform(-0.02, 0.0)), roll=lean))
        x += thick + tall * math.sin(math.radians(lean)) + 0.0015


def bookcase(width=0.95, height=2.0, deep=0.28):
    shape = Shape(28)
    wood = "Dark wood"
    for x in (-1, 1):
        shape.box(wood, (x * width / 2, 0, 0), (x * (width / 2 - 0.028), height, deep), grain=1, skip="-y-z")
    shape.quad(wood, (-width / 2, 0, 0.012), (width, 0, 0), (0, height, 0))
    shape.box(wood, (-width / 2 - 0.02, height, 0), (width / 2 + 0.02, height + 0.035, deep + 0.02), grain=0, bevel=0.006, skip="-z")
    levels = [0.09, 0.46, 0.82, 1.18, 1.54]
    for i, y in enumerate(levels):
        shape.box(wood, (-width / 2 + 0.028, y - 0.024, 0.012), (width / 2 - 0.028, y, deep - 0.010), grain=0, skip="-x+x-z")
        books(shape, (-width / 2 + 0.04, y, deep - 0.03), width - 0.08, 40 + i)
    shape.quad(wood, (-width / 2, 0, deep - 0.02), (width, 0, 0), (0, 0.07, 0), grain="right")
    return shape


def piano():
    """An old upright one. Some of its keys are missing."""
    shape = Shape(29)
    wood = "Dark wood"
    w, d = 0.72, 0.30
    shape.box(wood, (-w, 0.06, -d), (w, 1.24, -0.02), grain=1, bevel=0.008, skip="-z")
    shape.box(wood, (-w - 0.02, 1.24, -d), (w + 0.02, 1.27, 0.02), grain=0, bevel=0.007, skip="-z")
    shape.box(wood, (-w, 0.60, -0.02), (w, 0.66, 0.27), grain=0, bevel=0.006)
    for x in (-1, 1):
        shape.box(wood, (x * w, 0.62, -0.03), (x * (w - 0.05), 0.80, 0.28), grain=2, bevel=0.008)
        turned_leg(shape, wood, (x * (w - 0.06), 0.0, 0.23), 0.60, 0.034, sides=8)
        shape.box(wood, (x * w, 0.0, -d), (x * (w - 0.05), 0.07, 0.29), grain=2, skip="-y")
    for x0 in (-0.66, 0.02):
        shape.panel(wood, (x0, 0.82, -0.0195), (0.64, 0, 0), (0, 0.36, 0), deep=0.010, border=0.02)
    shape.panel(wood, (-0.62, 0.12, -0.0195), (1.24, 0, 0), (0, 0.42, 0), deep=0.010)
    lost = {7, 20, 21, 33}
    count = 44
    size = (2 * w - 0.11) / count
    for i in range(count):
        x = -w + 0.055 + i * size
        if i in lost:
            continue
        drop = 0.010 if i in (12, 13, 28) else 0.0
        shape.quad("China", (x + 0.0008, 0.685 - drop, 0.225), (size - 0.0016, 0, 0), (0, 0.0, -0.145))
        shape.quad("China", (x + 0.0008, 0.665 - drop, 0.225), (size - 0.0016, 0, 0), (0, 0.020, 0))
        if i % 7 not in (2, 6):
            shape.box("Black", (x + size - 0.006, 0.684, 0.085), (x + size + 0.006, 0.698, 0.175), skip="-y-z")
    shape.quad("Black", (-w + 0.05, 0.663, 0.224), (2 * w - 0.10, 0, 0), (0, 0, -0.15))
    shape.box(wood, (-w + 0.05, 0.66, 0.226), (w - 0.05, 0.672, 0.275), grain=0, skip="-y")
    shape.box("Dark wood", (-0.28, 0.93, 0.0), (0.28, 0.945, 0.05), grain=0)
    shape.quad("Paper", (-0.21, 0.945, 0.035), (0.21, 0, 0), (0, 0.27, -0.045))
    shape.quad("Paper", (0.004, 0.945, 0.035), (0.20, 0, 0.004), (0, 0.26, -0.045))
    for x in (-0.09, 0.09):
        shape.tube("Brass", [(x, 0.055, 0.0), (x, 0.040, 0.10)], [0.012, 0.018], sides=6)
    return shape


def stool(height=0.48):
    shape = Shape(30)
    shape.lathe("Dark wood", [(0.17, height - 0.05), (0.175, height - 0.03), (0.17, height - 0.012)], sides=14)
    pillow(shape, "Red cloth", (0, height + 0.005, 0), (0.165, 0.032, 0.165), 3, 3)
    for k in range(3):
        a = k * 2 * math.pi / 3
        shape.tube("Dark wood", [(0.05 * math.cos(a), height - 0.05, 0.05 * math.sin(a)), (0.17 * math.cos(a), 0.0, 0.17 * math.sin(a))], [0.018, 0.013], sides=6)
    return shape


def sideboard(width=1.35, height=0.92, deep=0.46, material="Dark wood"):
    shape = Shape(31)
    shape.box(material, (-width / 2, 0.10, 0), (width / 2, height - 0.03, deep), grain=0, skip="-y-z+z+y")
    shape.quad(material, (-width / 2, 0.10, deep), (width, 0, 0), (0, height - 0.13, 0), grain="right")
    shape.box(material, (-width / 2 - 0.025, height - 0.03, 0), (width / 2 + 0.025, height, deep + 0.03), grain=0, bevel=0.008, skip="-z")
    cupboard_front(shape, material, -width / 2 + 0.03, width / 2 - 0.03, 0.13, 0.64, deep, 1, 3)
    cupboard_front(shape, material, -width / 2 + 0.03, width / 2 - 0.03, 0.66, height - 0.05, deep, 1, 3)
    for x in (-1, 1):
        shape.box(material, (x * width / 2, 0, deep - 0.06), (x * (width / 2 - 0.06), 0.10, deep), grain=1, skip="-y+y")
        shape.box(material, (x * width / 2, 0, 0.0), (x * (width / 2 - 0.06), 0.10, 0.06), grain=1, skip="-y+y")
    return shape


def plate(shape, at, r=0.125, material="China", tilt=0.0):
    piece = Shape(3)
    piece.lathe(material, [(r * 0.60, 0.002), (r, 0.018), (r * 0.97, 0.021), (r * 0.60, 0.009), (0.0, 0.007)], sides=12, smooth=40)
    shape.put(piece, place(at, tilt=tilt))


# --- Kitchen ---------------------------------------------------------------------------------------------------------------

def counter(length, deep=0.58, height=0.90, sink=False):
    """Cupboards below a wooden top, along X. Its back is at z = 0"""
    shape = Shape(33 + bool(sink))
    half = length / 2
    shape.box("Green wood", (-half, 0.09, 0), (half, height - 0.035, deep - 0.02), grain=1, skip="-y-z+y")
    shape.quad("Black", (-half, 0, deep - 0.08), (length, 0, 0), (0, 0.10, 0))
    count = max(int(round(length / 0.45)), 1)
    cupboard_front(shape, "Green wood", -half + 0.012, half - 0.012, 0.11, height - 0.20, deep - 0.02, 1, count, metal="Iron")
    cupboard_front(shape, "Green wood", -half + 0.012, half - 0.012, height - 0.19, height - 0.045, deep - 0.02, 1, count, metal="Iron")
    top = height
    if not sink:
        shape.box("Dark wood", (-half, top - 0.035, 0), (half, top, deep + 0.015), grain=0, bevel=0.007, skip="-z")
        return shape
    a, b, c, d = sink                                          # x from, x to, z from, z to
    for low, high in (((-half, 0), (a, deep + 0.015)), ((b, 0), (half, deep + 0.015)), ((a, 0), (b, c)), ((a, d), (b, deep + 0.015))):
        shape.box("Dark wood", (low[0], top - 0.035, low[1]), (high[0], top, high[1]), grain=0, skip="-z")
    rim = 0.02
    for (x0, z0), (x1, z1) in (((a, c), (b, c + rim)), ((a, d - rim), (b, d)), ((a, c), (a + rim, d)), ((b - rim, c), (b, d))):
        shape.box("Enamel", (x0, top - 0.02, z0), (x1, top + 0.012, z1), bevel=0.004)
    low, a, b, c, d = top - 0.20, a + rim, b - rim, c + rim, d - rim
    shape.quad("Enamel", (a, low, d), (b - a, 0, 0), (0, 0, c - d))
    for corner, right in (((a, low, c), (b - a, 0, 0)), ((b, low, d), (a - b, 0, 0)), ((a, low, d), (0, 0, c - d)), ((b, low, c), (0, 0, d - c))):
        shape.quad("Enamel", corner, right, (0, top - low, 0))
    middle = (a + b) / 2
    shape.lathe("Iron", [(0.0, 0.0), (0.030, 0.0), (0.034, 0.003), (0.0, 0.004)], (middle, low + 0.001, (c + d) / 2), sides=10)
    shape.tube("Steel", [(middle, top, c - 0.05), (middle, top + 0.22, c - 0.05), (middle, top + 0.28, c - 0.02), (middle, top + 0.27, c + 0.06), (middle, top + 0.22, c + 0.09)], 0.011, sides=7)
    for x in (-0.09, 0.09):
        shape.tube("Steel", [(middle + x, top, c - 0.05), (middle + x, top + 0.07, c - 0.05)], 0.010, sides=6)
        shape.beam("Steel", (middle + x - 0.03, top + 0.075, c - 0.05), (middle + x + 0.03, top + 0.075, c - 0.05), 0.012, 0.012)
    return shape


def wall_cupboard(width, height=0.62, deep=0.32):
    shape = Shape(35)
    shape.box("Green wood", (-width / 2, 0, 0), (width / 2, height, deep), grain=1, skip="-z+z")
    shape.quad("Green wood", (-width / 2, 0, deep), (width, 0, 0), (0, height, 0))
    cupboard_front(shape, "Green wood", -width / 2 + 0.01, width / 2 - 0.01, 0.01, height - 0.01, deep, 1, max(int(round(width / 0.42)), 1), metal="Iron")
    shape.box("Green wood", (-width / 2 - 0.015, height, 0), (width / 2 + 0.015, height + 0.03, deep + 0.03), grain=0, skip="-z")
    return shape


def stove():
    """For gas, with an oven that stands a little open"""
    shape = Shape(36)
    w, d, h = 0.60, 0.60, 0.92
    shape.box("Enamel", (-w / 2, 0.10, 0), (w / 2, h - 0.02, d), bevel=0.012, skip="-z")
    shape.box("Black", (-w / 2 + 0.01, h - 0.02, 0.01), (w / 2 - 0.01, h, d - 0.01), bevel=0.004)
    shape.box("Enamel", (-w / 2, h - 0.02, 0), (w / 2, h + 0.17, 0.035), bevel=0.010, skip="-z")
    for x in (-0.14, 0.14):
        for z in (0.17, 0.43):
            shape.lathe("Iron", [(0.045, 0.0), (0.045, 0.012), (0.020, 0.016), (0.0, 0.016)], (x, h, z), sides=10)
            for k in range(4):
                a = k * math.pi / 2 + math.pi / 4
                shape.beam("Iron", (x + 0.04 * math.cos(a), h + 0.020, z + 0.04 * math.sin(a)), (x + 0.115 * math.cos(a), h + 0.020, z + 0.115 * math.sin(a)), 0.010, 0.014)
    for i in range(5):
        shape.lathe("Black", [(0.020, 0.0), (0.018, 0.022), (0.0, 0.024)], (-0.20 + i * 0.10, 0.83, d), Z, sides=9)
    shape.quad("Black", (-0.24, 0.24, d + 0.001), (0.48, 0, 0), (0, 0.50, 0))
    door_ = Shape(4)
    door_.box("Enamel", (-0.255, 0, 0), (0.255, 0.50, 0.035), bevel=0.008)
    door_.tube("Steel", [(-0.18, 0.45, 0.035), (-0.18, 0.45, 0.065), (0.18, 0.45, 0.065), (0.18, 0.45, 0.035)], 0.008, sides=6)
    door_.quad("Black", (-0.14, 0.14, 0.0355), (0.28, 0, 0), (0, 0.18, 0))
    shape.put(door_, place((0, 0.235, d + 0.002), tilt=9))
    for x in (-1, 1):
        for z in (0.05, d - 0.05):
            shape.lathe("Iron", [(0.020, 0.0), (0.016, 0.03), (0.026, 0.10)], (x * 0.25, 0, z), sides=6)
    # A pan, and what boiled over
    shape.lathe("Iron", [(0.0, 0.0), (0.095, 0.0), (0.115, 0.045), (0.112, 0.045), (0.092, 0.006), (0.0, 0.006)], (0.14, h + 0.03, 0.43), sides=14, smooth=40)
    shape.beam("Iron", (0.235, h + 0.068, 0.47), (0.40, h + 0.085, 0.55), 0.022, 0.010)
    return shape


def fridge():
    shape = Shape(37)
    w, d, h = 0.66, 0.62, 1.52
    shape.box("Enamel", (-w / 2, 0.07, 0), (w / 2, h, d - 0.07), bevel=0.045, skip="-z")
    shape.box("Enamel", (-w / 2 + 0.002, 0.16, d - 0.075), (w / 2 - 0.002, h - 0.012, d), bevel=0.040, skip="-z")
    shape.box("Black", (-w / 2 + 0.03, 0.0, 0.05), (w / 2 - 0.03, 0.10, d - 0.09), skip="-y+y-z")
    shape.box("Steel", (-w / 2 + 0.055, 0.86, d), (-w / 2 + 0.085, 1.14, d + 0.030), bevel=0.012)
    shape.box("Steel", (w / 2 - 0.22, 1.30, d - 0.002), (w / 2 - 0.08, 1.335, d + 0.005), bevel=0.002)
    for (x, y, s, tilt), index in zip(((-0.05, 1.05, 0.20, 5), (0.12, 0.72, 0.17, -8)), (0, 3)):          # Somebody was proud of these
        piece = Shape(9)
        piece.quad("Photographs", (-s / 2, -s / 2, 0), (s, 0, 0), (0, s, 0), whole=(0.2 * index, 0.0, 0.2, 0.2))
        shape.put(piece, place((x, y, d + 0.004), roll=tilt))
    return shape


def jar(shape, at, r=0.04, h=0.12, material="Lamp glass", lid="Iron"):
    shape.lathe(material, [(0.0, 0.0), (r * 0.9, 0.0), (r, r * 0.2), (r, h * 0.78), (r * 0.72, h * 0.90)], at, sides=9)
    shape.lathe(lid, [(r * 0.76, h * 0.88), (r * 0.76, h), (0.0, h * 1.01)], at, sides=9)


# --- Bathroom ----------------------------------------------------------------------------------------------------------------

def bathtub(length=1.60, width=0.72):
    """On four feet, along X. Its rim is 0.60 high. Gives the tub, and the dirty water in it"""
    shape, water = Shape(41), Shape(42)
    columns = 21
    angles = np.linspace(0, 2 * math.pi, columns)

    def ring(scale, y, more=0.0):
        a, b = length / 2 * scale + more, width / 2 * scale + more
        c, s = np.cos(angles), np.sin(angles)
        k = (np.abs(c) ** 3.2 + np.abs(s) ** 3.2) ** (-1 / 3.2)
        lift = 0.055 * np.clip(c, 0, 1) ** 2
        return np.stack([a * c * k, np.full(columns, y) + lift * (y > 0.5), b * s * k], 1)
    outer = [(0.30, 0.150), (0.62, 0.155), (0.80, 0.20), (0.90, 0.32), (0.955, 0.46), (0.985, 0.565)]
    inner = [(0.985, 0.60), (0.93, 0.585), (0.88, 0.46), (0.82, 0.32), (0.72, 0.225), (0.50, 0.205), (0.0, 0.200)]
    shape.sheet("Enamel", np.array([ring(*r) for r in outer])[:, ::-1])
    shape.sheet("Enamel", np.array([ring(1.02, 0.572), ring(1.035, 0.590), ring(1.01, 0.606)] + [ring(*r) for r in inner[:4]])[:, ::-1])
    bottom = np.array([ring(*r) for r in inner[3:]])[:, ::-1]
    shape.sheet("Enamel", bottom, bottom[..., [0, 2]])
    shape.sheet("Enamel", np.array([ring(0.985, 0.565), ring(1.02, 0.572)])[:, ::-1])
    water.sheet("Window glass", np.array([ring(0.80, 0.262), ring(0.0, 0.262)])[:, ::-1])
    for x in (-1, 1):
        for z in (-1, 1):
            foot = vec(x * length * 0.36, 0, z * width * 0.36)
            shape.tube("Iron", [foot + vec(0, 0.0, z * 0.05), foot + vec(0, 0.03, z * 0.045), foot + vec(0, 0.09, z * 0.02), foot + vec(0, 0.20, z * 0.05)], [0.030, 0.018, 0.022, 0.034], sides=7)
    shape.tube("Brass", [(-length / 2 - 0.05, 0.0, -0.06), (-length / 2 - 0.05, 0.72, -0.06), (-length / 2 + 0.03, 0.74, -0.06), (-length / 2 + 0.05, 0.69, -0.06)], 0.011, sides=6)
    shape.tube("Brass", [(-length / 2 - 0.05, 0.0, 0.06), (-length / 2 - 0.05, 0.72, 0.06), (-length / 2 + 0.03, 0.74, 0.06), (-length / 2 + 0.05, 0.69, 0.06)], 0.011, sides=6)
    return shape, water


def toilet():
    shape = Shape(42)
    pillow(shape, "Enamel", (0, 0.20, 0.30), (0.115, 0.21, 0.19), 3.0, 4)
    rings = []
    angles = np.linspace(0, 2 * math.pi, 17)
    for scale, y in ((0.55, 0.22), (0.90, 0.33), (1.0, 0.395), (0.98, 0.41), (0.72, 0.41), (0.62, 0.36), (0.30, 0.25), (0.0, 0.24)):
        rings.append(np.stack([0.19 * scale * np.cos(angles), np.full(17, y), 0.36 + 0.24 * scale * np.sin(angles)], 1))
    shape.sheet("Enamel", np.array(rings)[:, ::-1])
    seat = [np.stack([0.195 * s * np.cos(angles), np.full(17, y), 0.36 + 0.245 * s * np.sin(angles)], 1) for s, y in ((1.0, 0.412), (1.0, 0.430), (0.68, 0.432), (0.66, 0.414))]
    shape.sheet("Dark wood", np.array(seat)[:, ::-1])
    shape.box("Enamel", (-0.21, 0.78, 0.0), (0.21, 1.12, 0.19), bevel=0.022, skip="-z")
    shape.box("Enamel", (-0.22, 1.12, 0.0), (0.22, 1.145, 0.20), bevel=0.008, skip="-z")
    shape.tube("Steel", [(0, 0.80, 0.08), (0, 0.42, 0.08), (0, 0.36, 0.14)], 0.022, sides=7)
    shape.tube("Iron", [(0.17, 1.10, 0.205), (0.17, 0.62, 0.215)], 0.0022, sides=3)
    shape.lathe("Dark wood", [(0.0, 0.0), (0.014, 0.02), (0.010, 0.07), (0.0, 0.08)], (0.17, 0.55, 0.215), sides=6)
    return shape


def basin():
    shape = Shape(43)
    shape.lathe("Enamel", [(0.13, 0.0), (0.115, 0.04), (0.075, 0.10), (0.065, 0.45), (0.085, 0.70)], (0, 0, 0.17), sides=12)
    angles = np.linspace(0, 2 * math.pi, 21)
    rings = []
    for scale, y in ((0.35, 0.66), (0.80, 0.74), (0.98, 0.82), (1.0, 0.845), (0.96, 0.855), (0.80, 0.85), (0.70, 0.79), (0.45, 0.73), (0.0, 0.72)):
        c, s = np.cos(angles), np.sin(angles)
        k = (np.abs(c) ** 4 + np.abs(s) ** 4) ** (-0.25)
        rings.append(np.stack([0.30 * scale * c * k, np.full(21, y), 0.23 + 0.22 * scale * s * k], 1))
    rings = np.array(rings)[:, ::-1]
    shape.sheet("Enamel", rings[:5])
    shape.sheet("Enamel", rings[4:], rings[4:][..., [0, 2]] + 0.2)          # As seen from above
    shape.tile("Black", [(0.017 * math.cos(a), 0.7225, 0.23 + 0.017 * math.sin(a)) for a in np.linspace(2 * math.pi, 0, 9)[:-1]], Y)
    shape.box("Enamel", (-0.30, 0.80, 0.0), (0.30, 0.88, 0.05), bevel=0.01, skip="-z")
    for x in (-0.10, 0.10):
        shape.tube("Steel", [(x, 0.85, 0.05), (x, 0.90, 0.055), (x, 0.905, 0.12), (x, 0.88, 0.13)], 0.010, sides=6)
        shape.beam("Steel", (x - 0.025, 0.925, 0.06), (x + 0.025, 0.925, 0.06), 0.010, 0.012)
    return shape


def mirror(width, height, material="Gold frame", cracked=True):
    """Hangs on a wall. Its back is at z = 0, its origin in the middle"""
    shape = Shape(44)
    w, h = width / 2, height / 2
    shape.quad("Mirror", (-w, -h, 0.012), (width, 0, 0), (0, height, 0))
    if cracked:
        shape.quad("Picture glass", (-w, -h, 0.014), (width, 0, 0), (0, height, 0), whole=(0.5, 0.0, 0.5, 0.5))
    shape.sweep(material, [(-0.050, 0.0), (-0.050, 0.020), (-0.040, 0.030), (-0.022, 0.024), (-0.010, 0.026), (0.0, 0.014)], [(-w, -h, 0), (-w, h, 0), (w, h, 0), (w, -h, 0)], Z, closed=True)
    return shape


def wall_shelf(width=0.7):
    shape = Shape(45)
    shape.box("White wood", (-width / 2, 0, 0), (width / 2, 0.022, 0.16), grain=0, skip="-z", bevel=0.004)
    for x in (-width / 2 + 0.06, width / 2 - 0.06):
        shape.tile("White wood", [(x + 0.01, 0, 0), (x + 0.01, 0, 0.13), (x + 0.01, -0.03, 0.12), (x + 0.01, -0.12, 0.02), (x + 0.01, -0.12, 0)][::-1], X)
        shape.tile("White wood", [(x - 0.01, 0, 0), (x - 0.01, 0, 0.13), (x - 0.01, -0.03, 0.12), (x - 0.01, -0.12, 0.02), (x - 0.01, -0.12, 0)], -X)
    return shape


# --- Bedrooms ------------------------------------------------------------------------------------------------------------------

def bed(width=1.45, length=2.02, under=0.44, material="Dark wood", small=False):
    """Its head is at z = 0, and it reaches to +Z. Somebody can lie below it: there is `under` room."""
    shape = Shape(51 + small)
    half = width / 2
    head, foot = (1.02, 0.80) if small else (1.32, 0.86)
    for z, high in ((0.03, head), (length + 0.03, foot)):
        for x in (-half - 0.02, half + 0.02):
            shape.box(material, (x - 0.034, 0, z - 0.034), (x + 0.034, high - 0.05, z + 0.034), grain=1, bevel=0.007, skip="-y")
            shape.lathe(material, [(0.030, -0.05), (0.022, -0.035), (0.040, 0.0), (0.042, 0.02), (0.026, 0.05), (0.0, 0.058)], (x, high, z), sides=8)
        low = under + 0.03
        shape.box(material, (-half, low, z - 0.016), (half, high - 0.14, z + 0.016), grain=1, skip="-x+x")
        shape.box(material, (-half, high - 0.15, z - 0.026), (half, high - 0.08, z + 0.026), grain=0, bevel=0.008, skip="-x+x")
        for s, facing in ((z + 0.0165, 1), (z - 0.0165, -1)):
            count = 2 if small else 3
            for i in range(count):
                w = width / count
                shape.panel(material, (-half + i * w + 0.03 if facing > 0 else -half + (i + 1) * w - 0.03, low + 0.10, s), ((w - 0.06) * facing, 0, 0), (0, high - 0.30 - low, 0), deep=0.010, border=0.02)
    for x in (-half, half):
        shape.box(material, (x - 0.014, under, 0.05), (x + 0.014, under + 0.15, length), grain=2, skip="-z+z")
    shape.quad("Linen", (-half, under + 0.01, 0.05), (width, 0, 0), (0, 0, length - 0.05))
    for z in np.linspace(0.25, length - 0.2, 6):            # Slats, for whoever lies below
        shape.box("Light wood", (-half + 0.01, under - 0.004, z - 0.035), (half - 0.01, under + 0.012, z + 0.035), grain=0, skip="-x+x+y")
    top = under + 0.27
    pillow(shape, "Linen", (0, under + 0.145, length / 2 + 0.03), (half - 0.015, 0.125, length / 2 - 0.035), 9, 5, sag=0.035, skip="-y-z")
    # A blanket that slid to one side
    rows, columns = 13, 15
    points = np.empty((rows, columns, 3))
    for i, t in enumerate(np.linspace(0, 1, rows)):
        z = 0.62 + (length - 0.70) * t + 0.02 * math.sin(t * 9)
        for j, s in enumerate(np.linspace(-1, 1, columns)):
            shift = 0.10 + 0.05 * math.sin(t * 5)
            across = (s + shift) * (half + 0.27)
            fold = 0.024 + 0.011 * math.sin(s * 15 + t * 7) + 0.010 * math.sin(t * 17 + s * 4)
            over = abs(across) - (half + 0.012)
            if over > 0:
                x = math.copysign(half + 0.022 + 0.018 * math.sin(t * 24 + (s > 0)) + 0.03 * over, across)
                y = top + 0.030 - over
            else:
                x, y = across, top + 0.012 + fold - 0.030 * max(1 - (across / half) ** 2, 0) * math.sin(math.pi * min(max((z - 0.05) / length, 0), 1))
            points[i, j] = x, max(y, 0.06), z
    shape.sheet("Red cloth" if not small else "Blue cloth", points[:, ::-1] if np.cross(points[0, 1] - points[0, 0], points[1, 0] - points[0, 0])[1] < 0 else points)
    for i, x in enumerate((0.0,) if small else (-0.34, 0.36)):
        pillow(shape, "Linen", (x, top + 0.055, 0.27), (0.30, 0.070, 0.20), 3.4, 4, sag=0.035, turned=turn(8 * (i * 2 - 1)) @ turn(-9, 0))
    return shape


def wardrobe(width=1.40, height=2.12, deep=0.62):
    """Without its doors, which are objects of their own. Its back is at z = 0"""
    shape = Shape(53)
    wood = "Dark wood"
    half, t = width / 2, 0.030
    for x in (-1, 1):
        shape.box(wood, (x * half, 0.0, 0), (x * (half - t), height, deep), grain=1, skip="-y-z")
    shape.quad(wood, (-half + t, 0.10, 0.012), (width - 2 * t, 0, 0), (0, height - 0.12, 0))
    shape.box(wood, (-half + t, 0.08, 0.0), (half - t, 0.115, deep - 0.012), grain=0, skip="-x+x-z")
    shape.quad(wood, (-half + t, 0.0, deep - 0.03), (width - 2 * t, 0, 0), (0, 0.09, 0), grain="right")
    shape.box(wood, (-half + t, height - 0.05, 0.0), (half - t, height, deep), grain=0, skip="-x+x-z")
    shape.box(wood, (-half - 0.02, height, 0.0), (half + 0.02, height + 0.03, deep + 0.03), grain=0, bevel=0.006, skip="-z")
    shape.box(wood, (-half - 0.05, height + 0.03, 0.0), (half + 0.05, height + 0.09, deep + 0.06), grain=0, bevel=0.018, skip="-z")
    shape.tube("Iron", [(-half + t, height - 0.22, deep * 0.48), (half - t, height - 0.22, deep * 0.48)], 0.011, sides=6, caps=False)
    shape.box("Brown cloth", (half - 0.42, 0.115, 0.06), (half - 0.06, 0.29, 0.34), grain=0, bevel=0.01)
    return shape


def wardrobe_clothes(width=1.40, height=2.12, deep=0.62):
    """What hangs in it, for the same place. Whoever hides there pushes them aside"""
    shape = Shape(56)
    half = width / 2
    for x, wide, long, material, seed in ((-half + 0.13, 0.19, 1.05, "Dark cloth", 1), (-half + 0.20, 0.18, 0.90, "Brown cloth", 2), (half - 0.12, 0.18, 1.15, "Red cloth", 4)):
        piece = Shape(seed)
        garment(piece, material, (0, 0, 0), wide, long, seed)
        piece.tube("Iron", [(0, 0.02, 0), (0, 0.06, 0.0), (0, 0.085, 0.012), (0, 0.075, 0.03)], 0.0025, sides=4)
        shape.put(piece, place((x, height - 0.31, deep * 0.46), yaw=90 + (seed * 7 % 11 - 5)))
    return shape


def wardrobe_door(width, height, hand):
    """Hinge at the origin. It reaches along +X, or -X if hand is -1, and opens towards +Z"""
    shape = Shape(54)
    wood = "Dark wood"
    t = 0.022
    z = -0.012
    w = width - 0.004
    shape.box(wood, (0.002, 0, z - t), (0.002 + w, height, z), grain=1, skip="+z")
    edge = 0.075
    for corner, right, up, grain in (((0.002, 0, z), (edge, 0, 0), (0, height, 0), "up"), ((0.002 + w - edge, 0, z), (edge, 0, 0), (0, height, 0), "up"), ((0.002 + edge, 0, z), (w - 2 * edge, 0, 0), (0, edge, 0), "right"),
                                     ((0.002 + edge, height * 0.40, z), (w - 2 * edge, 0, 0), (0, edge, 0), "right"), ((0.002 + edge, height - edge, z), (w - 2 * edge, 0, 0), (0, edge, 0), "right")):
        shape.quad(wood, corner, right, up, grain=grain)
    for low, high in ((edge, height * 0.40), (height * 0.40 + edge, height - edge)):
        shape.panel(wood, (0.002 + edge, low, z), (w - 2 * edge, 0, 0), (0, high - low, 0), deep=0.010, border=0.018, raised=0.03)
    handle(shape, (w - 0.035, height * 0.47, z), Z, size=0.017)
    if hand < 0:
        return Shape(55).put(shape, np.diag([-1.0, 1.0, 1.0, 1.0]))
    return shape


def nightstand(material="Dark wood"):
    shape = Shape(56)
    shape.box(material, (-0.22, 0.30, 0), (0.22, 0.60, 0.36), grain=0, skip="-z+z")
    shape.box(material, (-0.24, 0.60, 0), (0.24, 0.625, 0.39), grain=0, bevel=0.007, skip="-z")
    cupboard_front(shape, material, -0.215, 0.215, 0.31, 0.595, 0.36, 2, 1)
    for x in (-0.19, 0.19):
        for z in (0.03, 0.33):
            shape.lathe(material, [(0.012, 0.0), (0.017, 0.10), (0.023, 0.30)], (x, 0, z), sides=6)
    shape.box(material, (-0.20, 0.13, 0.02), (0.20, 0.145, 0.34), grain=0)
    return shape


def dresser():
    shape = sideboard(1.05, 0.80, 0.44)
    shape.put(mirror(0.62, 0.74, "Dark wood"), place((0, 1.24, 0.03), tilt=-4))
    for x in (-0.40, 0.40):
        shape.tube("Dark wood", [(x, 0.80, 0.05), (x, 1.30, 0.05)], [0.018, 0.012], sides=6)
    return shape


# --- For children ----------------------------------------------------------------------------------------------------------------

def toy_chest():
    shape = Shape(61)
    shape.box("Red wood", (-0.40, 0.02, -0.22), (0.40, 0.40, 0.22), grain=0, bevel=0.008, skip="+y")
    shape.quad("Black", (-0.39, 0.36, 0.21), (0.78, 0, 0), (0, 0, -0.42))
    lid = Shape(62)
    lid.box("Red wood", (-0.42, 0.0, 0.0), (0.42, 0.03, 0.47), grain=0, bevel=0.007)
    shape.put(lid, place((0, 0.41, -0.235), tilt=-38))
    star = [(0.12 * math.cos(a) * r, 0.21 + 0.12 * math.sin(a) * r, 0.2215) for k in range(10) for a, r in ((k * math.pi / 5 + math.pi / 2, 1.0 if k % 2 == 0 else 0.45),)]
    shape.tile("Yellow paint", star, Z)
    pillow(shape, "Brown cloth", (0.10, 0.42, 0.02), (0.09, 0.10, 0.08), 2.4, 3)
    return shape


def bear(shape, at, yaw=0.0):
    """It has only one eye left"""
    piece = Shape(63)
    m = "Brown cloth"
    pillow(piece, m, (0, 0.13, 0), (0.095, 0.115, 0.080), 2.3, 3, skip="-y")
    pillow(piece, m, (0, 0.295, 0.012), (0.080, 0.074, 0.072), 2.2, 3)
    pillow(piece, "Linen", (0, 0.278, 0.076), (0.034, 0.026, 0.022), 2.2, 2, skip="-z")
    piece.ball("Black", (0, 0.290, 0.097), 0.010, 6, 4)
    piece.ball("Black", (-0.032, 0.318, 0.074), 0.009, 6, 4)
    for x in (-1, 1):
        pillow(piece, m, (x * 0.062, 0.357, 0.0), (0.028, 0.028, 0.014), 2.2, 2, skip="-y")
        piece.tube(m, [(x * 0.080, 0.205, 0.01), (x * 0.135, 0.140, 0.045), (x * 0.140, 0.080, 0.080)], [0.034, 0.034, 0.030], sides=6)
        piece.tube(m, [(x * 0.055, 0.050, 0.03), (x * 0.075, 0.042, 0.12), (x * 0.082, 0.050, 0.185)], [0.044, 0.040, 0.036], sides=6)
    shape.put(piece, place(at, yaw))


def rocking_horse():
    shape = Shape(64)
    wood, paint = "White wood", "Red wood"
    for z in (-0.13, 0.13):
        arc = [(0.60 * math.sin(a), 0.62 - 0.60 * math.cos(a), z) for a in np.linspace(-0.80, 0.80, 9)]
        for a, b in zip(arc, arc[1:]):
            shape.beam(paint, a, b, 0.028, 0.040, up=(0, 1, 0))
        for x, top in ((-0.22, -0.16), (0.22, 0.17)):
            shape.tube(wood, [(x * 1.25, 0.075, z), (top, 0.50, z * 0.62)], [0.020, 0.030], sides=6)
    for x in (-0.30, 0.30):
        shape.box(paint, (x - 0.02, 0.075, -0.14), (x + 0.02, 0.095, 0.14), grain=2)
    pillow(shape, wood, (0.0, 0.56, 0), (0.27, 0.105, 0.095), 2.6, 5)
    shape.tube(wood, [(0.18, 0.58, 0), (0.28, 0.72, 0), (0.32, 0.84, 0)], [0.085, 0.066, 0.052], sides=8)
    shape.tube(wood, [(0.29, 0.86, 0), (0.38, 0.83, 0), (0.47, 0.775, 0)], [0.058, 0.050, 0.036], sides=8)
    for z in (-0.028, 0.028):
        shape.tube(wood, [(0.29, 0.905, z), (0.285, 0.95, z * 1.1)], [0.016, 0.004], sides=5)
        shape.ball("Black", (0.355, 0.862, z * 1.65), 0.009, 6, 4)
    shape.tube("Dark wood", [(0.355, 0.80, -0.16), (0.355, 0.80, 0.16)], 0.012, sides=6)
    mane = np.array([[(0.20 - 0.02 * i + 0.022 * i * i * 0.2, 0.66 + 0.062 * i, 0.03 * k) for k in (-1, 0, 1)] for i in range(5)])
    mane[:, 1, 0] -= 0.05
    shape.sheet("Dark cloth", mane, both=True)
    shape.tube("Dark cloth", [(-0.25, 0.60, 0), (-0.34, 0.56, 0), (-0.37, 0.42, 0.01), (-0.36, 0.30, 0.02)], [0.020, 0.030, 0.024, 0.004], sides=6)
    pillow(shape, "Red cloth", (-0.01, 0.665, 0), (0.11, 0.022, 0.10), 3, 3)
    return shape


def small_table():
    shape = Shape(65)
    shape.box("Blue wood", (-0.36, 0.49, -0.26), (0.36, 0.515, 0.26), grain=0, bevel=0.006)
    for x in (-0.31, 0.31):
        for z in (-0.21, 0.21):
            shape.box("Blue wood", (x - 0.018, 0, z - 0.018), (x + 0.018, 0.49, z + 0.018), grain=1, skip="-y+y")
    for x, z in ((-0.17, 0.05), (0.16, -0.04)):              # Tea for two
        plate(shape, (x, 0.516, z), 0.055)
        shape.lathe("China", [(0.0, 0.004), (0.016, 0.004), (0.026, 0.030), (0.024, 0.030), (0.014, 0.008), (0.0, 0.008)], (x, 0.52, z), sides=9)
    shape.lathe("China", [(0.0, 0.0), (0.030, 0.0), (0.048, 0.030), (0.040, 0.066), (0.018, 0.076), (0.008, 0.088), (0.0, 0.092)], (0.01, 0.516, -0.15), sides=10)
    shape.tube("China", [(0.05, 0.545, -0.15), (0.08, 0.565, -0.15), (0.095, 0.590, -0.15)], [0.011, 0.008, 0.006], sides=5)
    return shape


def small_chair():
    shape = Shape(66)
    m = "Blue wood"
    shape.box(m, (-0.15, 0.26, -0.15), (0.15, 0.282, 0.15), grain=2, bevel=0.005)
    for x in (-0.13, 0.13):
        shape.box(m, (x - 0.014, 0, 0.115), (x + 0.014, 0.26, 0.143), grain=1, skip="-y+y")
        shape.box(m, (x - 0.014, 0, -0.145), (x + 0.014, 0.56, -0.117), grain=1, skip="-y")
    shape.box(m, (-0.13, 0.46, -0.139), (0.13, 0.55, -0.123), grain=0, skip="-x+x", bevel=0.003)
    return shape


def blocks(shape, at, seed=3):
    random = np.random.default_rng(seed)
    size = 0.052
    paints = ("Red paint", "Blue paint", "Yellow paint", "Light wood")
    spots = [(0.0, 0, 0.0, 4), (0.058, 0, 0.004, -3), (0.03, 1, 0.002, 12), (0.032, 2, 0.0, -8), (0.20, 0, 0.09, 31), (-0.13, 0, 0.12, 55), (0.11, 0, -0.14, 20), (-0.09, 0, -0.08, 71), (0.29, 0, -0.05, 14)]
    for i, (x, y, z, yaw) in enumerate(spots):
        piece = Shape(i)
        piece.box(paints[i % 4], (-size / 2, 0, -size / 2), (size / 2, size, size / 2), bevel=0.003, skip="-y" if y == 0 else "")
        shape.put(piece, place(vec(at) + vec(x, y * size, z), yaw + random.uniform(-4, 4)))


def model_house():
    """This house, as a toy. Something looks out of it."""
    shape = Shape(67)
    w, d, h, top = 0.27, 0.24, 0.36, 0.56
    shape.box("Blue wood", (-w, 0, -d), (w, h, d), grain=0, skip="-y+y")
    for z, facing in ((d, Z), (-d, -Z)):
        points = [(-w, h, z), (w, h, z), (0, top, z)]
        shape.tile("Blue wood", points if facing is Z else points[::-1], facing)
        for x in (-0.15, 0.05):
            for y in (0.07, 0.22):
                shape.box("White wood", (x, y, z), (x + 0.10, y + 0.10, z + 0.008 * facing[2]))
                shape.quad("Black", (x + 0.012 if facing is Z else x + 0.088, y + 0.012, z + 0.0085 * facing[2]), (0.076 * facing[2], 0, 0), (0, 0.076, 0))
    for s in (-1, 1):
        a, b = vec(s * (w + 0.04), h - 0.03, 0), vec(0, top + 0.012, 0)
        shape.beam("Red wood", a, b, 2 * d + 0.06, 0.014, up=vec(s * (top - h), w, 0))
    shape.box("Bricks", (0.10, top - 0.10, -0.04), (0.17, top + 0.05, 0.03), skip="-y")
    return shape


def mobile(shape, at):
    """Moons and stars on threads above a bed. at: where it hangs from the ceiling"""
    at = vec(at)
    shape.tube("Iron", [at, at - Y * 0.42], 0.0015, sides=3)
    middle = at - Y * 0.42
    for k in range(3):
        a = k * math.pi / 3 + 0.3
        way = vec(math.cos(a), 0, math.sin(a)) * 0.22
        shape.tube("Dark wood", [middle - way, middle + way], 0.004, sides=4)
        for s in (-1, 1):
            p = middle + way * s
            drop = 0.12 + 0.05 * ((k * 2 + s) % 3)
            shape.tube("Iron", [p, p - Y * drop], 0.0008, sides=3)
            q = p - Y * (drop + 0.05)
            face = vec(math.cos(a * 3), 0, math.sin(a * 3))
            side = np.cross(Y, face)
            if (k + (s > 0)) % 2:
                points = [q + (side * math.cos(t) + Y * math.sin(t)) * (0.05 if i % 2 == 0 else 0.022) for i, t in enumerate(np.linspace(0, 2 * math.pi, 11)[:-1] + math.pi / 2)]
            else:
                points = [q + (side * math.cos(t) + Y * math.sin(t)) * 0.05 for t in np.linspace(-1.9, 1.9, 7)] + [q + (side * (math.cos(t) * 0.036 + 0.008) + Y * math.sin(t) * 0.040) for t in np.linspace(1.75, -1.75, 6)]
            shape.tile("Yellow paint", [p_ + face * 0.003 for p_ in points], face)
            shape.tile("Yellow paint", [p_ - face * 0.003 for p_ in points[::-1]], -face)


# --- In the hallways and closets -----------------------------------------------------------------------------------------------------

def picture_frame(width, height, kind, places, border=0.045, gold=True, crack=None):
    """A framed photograph. Its back is at z = 0, its origin in the middle. crack: which of the four broken glasses, or None"""
    shape = Shape(71)
    w, h = width / 2, height / 2
    left, bottom, wide, high = places[kind]
    want, real = width / height, wide / high                     # Cut to the shape of the frame
    if want < real:
        left, wide = left + wide * (1 - want / real) / 2, wide * want / real
    else:
        bottom, high = bottom + high * (1 - real / want) / 2, high * real / want
    shape.quad("Photographs", (-w, -h, 0.008), (width, 0, 0), (0, height, 0), whole=(left, bottom, wide, high))
    b = border
    wood = "Gold frame" if gold else "Dark wood"
    shape.sweep("Dark wood", [(-b * 1.22, 0.0), (-b * 1.22, 0.024), (-b * 1.05, 0.030), (-b * 0.70, 0.020)], [(-w, -h, 0), (-w, h, 0), (w, h, 0), (w, -h, 0)], Z, closed=True)
    shape.sweep(wood, [(-b * 0.72, 0.018), (-b * 0.60, 0.030), (-b * 0.42, 0.026), (-b * 0.30, 0.018), (-b * 0.12, 0.020), (0.0, 0.009)], [(-w, -h, 0), (-w, h, 0), (w, h, 0), (w, -h, 0)], Z, closed=True)
    if crack is not None:
        shape.quad("Picture glass", (-w, -h, 0.0125), (width, 0, 0), (0, height, 0), whole=(0.5 * (crack % 2), 0.5 * (crack // 2), 0.5, 0.5))
    return shape


def bench(width=1.3):
    shape = Shape(72)
    shape.box("Dark wood", (-width / 2, 0.42, 0), (width / 2, 0.455, 0.36), grain=0, bevel=0.007)
    for x in (-width / 2 + 0.10, width / 2 - 0.10):
        shape.box("Dark wood", (x - 0.018, 0, 0.02), (x + 0.018, 0.42, 0.33), grain=1, skip="-y+y")
    shape.box("Dark wood", (-width / 2 + 0.10, 0.12, 0.15), (width / 2 - 0.10, 0.16, 0.18), grain=0, skip="-x+x")
    return shape


def shoes(shape, at, yaw, material="Leather", size=1.0):
    for side in (-1, 1):
        piece = Shape(73)
        pillow(piece, material, (0, 0.035, 0.05), (0.040, 0.035, 0.105), 3, 2, skip="-y")
        piece.tube(material, [(0, 0.03, -0.03), (0, 0.105, -0.04)], [0.040, 0.036], sides=6)
        piece.box("Black", (-0.036, 0, -0.075), (0.036, 0.010, 0.145), skip="-y")
        shape.put(piece, place(vec(at) + turn(yaw) @ vec(side * 0.055, 0, 0.02 * side), yaw + side * 6, scale=size))


def umbrella_stand():
    shape = Shape(75)
    shape.lathe("Brass", [(0.10, 0.0), (0.105, 0.02), (0.095, 0.04), (0.11, 0.50), (0.12, 0.52), (0.108, 0.52), (0.09, 0.05), (0.0, 0.05)], sides=12)
    for (x, z), lean, material in (((0.03, 0.02), 7, "Dark cloth"), ((-0.04, -0.02), -9, "Black")):
        piece = Shape(76)
        piece.tube(material, [(0, 0.06, 0), (0, 0.30, 0), (0, 0.66, 0), (0, 0.72, 0)], [0.012, 0.034, 0.022, 0.010], sides=7)
        piece.tube("Dark wood", [(0, 0.70, 0), (0, 0.88, 0), (0.02, 0.92, 0), (0.055, 0.915, 0), (0.068, 0.88, 0)], 0.009, sides=6)
        shape.put(piece, place((x, 0, z), roll=lean, tilt=lean * 0.5))
    return shape


def console(width=0.95, height=0.80, deep=0.34):
    shape = Shape(77)
    wood = "Dark wood"
    shape.box(wood, (-width / 2, height - 0.028, 0), (width / 2, height, deep), grain=0, bevel=0.008, skip="-z")
    shape.box(wood, (-width / 2 + 0.05, height - 0.13, 0.02), (width / 2 - 0.05, height - 0.028, deep - 0.03), grain=0, skip="+y")
    handle(shape, (0, height - 0.08, deep - 0.03))
    for x in (-width / 2 + 0.07, width / 2 - 0.07):
        for z in (0.045, deep - 0.055):
            turned_leg(shape, wood, (x, 0, z), height - 0.13, 0.020, sides=6, simple=True)
    return shape


def telephone(shape, at, yaw=0.0):
    piece = Shape(78)
    piece.lathe("Black", [(0.0, 0.0), (0.085, 0.0), (0.085, 0.018), (0.040, 0.050), (0.034, 0.090), (0.0, 0.092)], sides=10)
    piece.lathe("China", [(0.040, 0.0), (0.038, 0.004), (0.0, 0.005)], (0, 0.052, 0.052), (0, 0.55, 0.83), sides=10)
    piece.tube("Black", [(-0.105, 0.105, 0.02), (-0.090, 0.128, 0.0), (0.0, 0.140, 0.0), (0.090, 0.128, 0.0), (0.105, 0.105, 0.02)], [0.026, 0.017, 0.012, 0.017, 0.026], sides=7)
    shape.put(piece, place(at, yaw))


def pram():
    """An old baby carriage. Its hood is up."""
    shape = Shape(79)
    columns = 15
    angles = np.linspace(0, 2 * math.pi, columns)
    body = []
    for scale, y in ((0.35, 0.42), (0.72, 0.44), (0.90, 0.53), (0.97, 0.66), (1.0, 0.78), (0.96, 0.785), (0.90, 0.62), (0.70, 0.55), (0.0, 0.54)):
        c, s = np.cos(angles), np.sin(angles)
        k = (np.abs(c) ** 3 + np.abs(s) ** 3) ** (-1 / 3)
        body.append(np.stack([0.215 * scale * c * k, np.full(columns, y) + 0.05 * scale * np.abs(s) ** 3, 0.43 * scale * s * k], 1))
    shape.sheet("Dark cloth", np.array(body)[:, ::-1])
    hood = np.empty((7, 9, 3))
    for i, t in enumerate(np.linspace(0.0, 1.75, 7)):              # Ribs that turn around the middle
        for j, a in enumerate(np.linspace(0, math.pi, 9)):
            r = 0.40 if i % 2 == 0 else 0.385
            p = vec(0.222 * math.cos(a), r * math.sin(a) ** 0.8, 0)
            hood[i, j] = turn(math.degrees(t) - 90, 0) @ p + vec(0, 0.80, -0.06)
    shape.sheet("Dark cloth", hood[:, ::-1], back="Dark cloth")
    pillow(shape, "Linen", (0, 0.62, -0.05), (0.17, 0.05, 0.34), 3, 3)
    for z in (-0.30, 0.30):
        for x in (-0.24, 0.24):
            r = 0.17
            ring = [(x, r + r * math.sin(a), z + r * math.cos(a)) for a in np.linspace(0, 2 * math.pi, 15)[:-1]]
            shape.tube("Iron", ring, 0.009, sides=4, closed=True)
            for a in np.linspace(0, math.pi, 5)[:-1]:
                shape.tube("Steel", [(x, r + r * math.sin(a), z + r * math.cos(a)), (x, r - r * math.sin(a), z - r * math.cos(a))], 0.0022, sides=3, caps=False)
        shape.tube("Steel", [(-0.25, 0.17, z), (0.25, 0.17, z)], 0.008, sides=5)
    for x in (-0.17, 0.17):
        shape.tube("Steel", [(x, 0.17, -0.30), (x, 0.36, -0.16), (x, 0.40, 0.0), (x, 0.36, 0.16), (x, 0.17, 0.30)], 0.009, sides=5)
        shape.tube("Steel", [(x, 0.60, -0.38), (x, 0.88, -0.62), (x, 0.96, -0.70)], 0.009, sides=5)
    shape.tube("Dark wood", [(-0.19, 0.965, -0.705), (0.19, 0.965, -0.705)], 0.014, sides=6)
    return shape


def clothes_rail(width, height, clothes, seed=0):
    """Between two walls. Its origin is on the floor below the rail"""
    shape = Shape(81 + seed)
    random = np.random.default_rng(seed)
    shape.tube("Iron", [(-width / 2, height, 0), (width / 2, height, 0)], 0.014, sides=7, caps=False)
    for i, (x, material, wide, long) in enumerate(clothes):
        piece = Shape(i)
        garment(piece, material, (0, 0, 0), wide, long, seed * 10 + i, sleeves=long > 0.7)
        piece.tube("Iron", [(0, 0.01, 0), (0, 0.055, 0), (0, 0.085, 0.012), (0, 0.075, 0.030)], 0.0025, sides=4)
        shape.put(piece, place((x, height - 0.075, -0.01), yaw=90 + random.uniform(-14, 14)))
    return shape


def suitcase(material="Leather"):
    shape = Shape(85)
    shape.box(material, (-0.32, 0, -0.10), (0.32, 0.42, 0.10), grain=0, bevel=0.018)
    for x in (-0.20, 0.20):
        shape.box("Brown cloth", (x - 0.018, -0.002, -0.104), (x + 0.018, 0.424, 0.104), skip="-y")
        shape.box("Brass", (x - 0.024, 0.32, 0.102), (x + 0.024, 0.355, 0.109))
    shape.tube("Black", [(-0.07, 0.42, 0), (-0.065, 0.46, 0), (0.065, 0.46, 0), (0.07, 0.42, 0)], 0.009, sides=5)
    return shape


def carton(w=0.45, h=0.32, d=0.35, seed=1):
    shape = Shape(86 + seed)
    m = "Cardboard"
    shape.box(m, (-w / 2, 0, -d / 2), (w / 2, h, d / 2), skip="-y+y")
    shape.quad("Black", (-w / 2, h - 0.05, d / 2), (w, 0, 0), (0, 0, -d))
    for corner, right, up in (((-w / 2, h, d / 2), (w, 0, 0), (0, 0.05, 0.13)), ((w / 2, h, -d / 2), (-w, 0, 0), (0, -0.02, -0.14)), ((-w / 2, h, -d / 2), (0, 0, d), (-0.12, 0.06, 0)), ((w / 2, h, d / 2), (0, 0, -d), (0.10, 0.08, 0))):
        shape.sheet(m, np.array([[vec(corner), vec(corner) + right], [vec(corner) + up, vec(corner) + right + up]]), both=True)
    return shape


def shelves(width, deep, levels, linen=True, seed=0):
    """Boards between two walls with folded sheets on them. The origin is on the floor at the back"""
    shape = Shape(88 + seed)
    random = np.random.default_rng(seed)
    for y in levels:
        shape.box("White wood", (-width / 2, y - 0.025, 0), (width / 2, y, deep), grain=0, skip="-x+x-z")
        if not linen:
            continue
        x = -width / 2 + 0.05
        while x < width / 2 - 0.30:
            w = random.uniform(0.26, 0.36)
            level_ = y
            for _ in range(random.integers(1, 5)):
                h = random.uniform(0.025, 0.05)
                if level_ + h > y + 0.26:
                    break
                pillow(shape, ("Linen", "Linen", "Brown cloth", "Dark cloth")[random.integers(4)], (x + w / 2 + random.uniform(-0.01, 0.01), level_ + h / 2, deep / 2 + random.uniform(-0.02, 0.02)), (w / 2 - 0.01, h / 2, deep / 2 - 0.03), 8, 2, skip="-y-z")
                level_ += h
            x += w + random.uniform(0.02, 0.10)
    return shape


def broom(shape, at, lean=8.0, yaw=0.0, mop=False):
    piece = Shape(90)
    piece.tube("Light wood", [(0, 0.16, 0), (0, 1.42, 0)], 0.012, sides=6)
    if mop:
        for k in range(12):
            a = k * 2 * math.pi / 12
            piece.tube("Linen", [(0.01 * math.cos(a), 0.19, 0.01 * math.sin(a)), (0.05 * math.cos(a), 0.12, 0.05 * math.sin(a)), (0.085 * math.cos(a), 0.0, 0.085 * math.sin(a))], [0.012, 0.012, 0.007], sides=4)
    else:
        piece.box("Dark wood", (-0.15, 0.13, -0.022), (0.15, 0.17, 0.022), grain=0, bevel=0.005)
        piece.box("Cardboard", (-0.145, 0.0, -0.018), (0.145, 0.13, 0.018), grain=1, skip="-y+y")
    shape.put(piece, place(at, yaw=yaw, tilt=lean))


def bucket(shape, at):
    shape.lathe("Steel", [(0.0, 0.0), (0.105, 0.0), (0.145, 0.27), (0.150, 0.275), (0.140, 0.272), (0.100, 0.01), (0.0, 0.01)], at, sides=14, smooth=40)
    shape.tube("Iron", [vec(at) + vec(0.146 * math.cos(a), 0.262 - 0.10 * math.sin(a) * 0.2, 0.05 + 0.13 * math.sin(a)) for a in np.linspace(0, math.pi, 9)], 0.004, sides=4)


# --- Lamps -------------------------------------------------------------------------------------------------------------------------

def hanging_lamp(drop, wide=0.19, kind="glass"):
    """Its origin is where the light is, and it hangs from the ceiling `drop` metres above that"""
    shape = Shape(95)
    shape.lathe("Brass", [(0.0, drop - 0.035), (0.05, drop - 0.028), (0.058, drop)], sides=10)
    shape.tube("Black", [(0, 0.12, 0), (0, drop - 0.03, 0)], 0.004, sides=4, caps=False)
    shape.lathe("Brass", [(0.030, 0.055), (0.030, 0.10), (0.012, 0.125), (0.0, 0.13)], sides=9)
    if kind == "glass":
        shape.lathe("Lamp glass", [(wide, -0.035), (wide * 0.96, 0.0), (wide * 0.62, 0.050), (0.032, 0.078)], sides=14, smooth=75)
        shape.lathe("Lamp glass", [(0.030, 0.076), (wide * 0.59, 0.047), (wide * 0.93, -0.002), (wide, -0.035)], sides=14, smooth=75)
    elif kind == "enamel":
        shape.lathe("Shutters", [(wide, -0.035), (wide * 0.94, -0.010), (wide * 0.40, 0.055), (0.036, 0.080)], sides=14, smooth=75)
        shape.lathe("China", [(0.034, 0.078), (wide * 0.38, 0.052), (wide * 0.92, -0.013), (wide, -0.035)], sides=14, smooth=75)
    shape.ball("Lamp glass", (0, 0.012, 0), 0.032, 8, 6)
    return shape


def standing_lamp(height, foot=0.13, wide=0.20, tall=0.24):
    """On the floor or on a table. Its origin is where the light is, `height` above what it stands on"""
    shape = Shape(96)
    h = -height
    shape.lathe("Brass", [(0.0, h), (foot, h), (foot, h + 0.012), (foot * 0.5, h + 0.030), (0.014, h + 0.05), (0.011, h + 0.4 * height), (0.020, h + 0.45 * height), (0.011, h + 0.5 * height), (0.011, -0.05)], sides=10)
    shape.lathe("Lamp shade", [(wide, -tall * 0.55), (wide * 0.55, tall * 0.45)], sides=16)
    for y, r in ((-tall * 0.55, wide), (tall * 0.45, wide * 0.55)):
        shape.tube("Brass", [(r * math.cos(a), y, r * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 17)[:-1]], 0.003, sides=3, closed=True)
    shape.ball("Lamp glass", (0, 0.0, 0), 0.030, 8, 6)
    return shape


def wall_lamp():
    """Its back is 0.13 behind its origin, at the wall"""
    shape = Shape(97)
    shape.lathe("Brass", [(0.045, 0.0), (0.042, 0.010), (0.0, 0.016)], (0, -0.06, -0.13), Z, sides=10)
    shape.tube("Brass", [(0, -0.06, -0.12), (0, -0.10, -0.06), (0, -0.09, -0.01), (0, -0.04, 0.0)], 0.007, sides=6)
    shape.lathe("Lamp glass", [(0.022, -0.045), (0.050, -0.030), (0.056, 0.0), (0.062, 0.050), (0.074, 0.075)], sides=12, smooth=75)
    shape.lathe("Lamp glass", [(0.074, 0.075), (0.058, 0.048), (0.052, 0.0), (0.046, -0.028), (0.0, -0.035)], sides=12, smooth=75)
    return shape


def switch():
    """On a wall, with its back at z = 0"""
    shape = Shape(98)
    shape.box("Brass", (-0.035, -0.055, 0), (0.035, 0.055, 0.006), bevel=0.003, skip="-z")
    shape.box("Black", (-0.007, -0.010, 0.006), (0.007, 0.016, 0.022), skip="-z", bevel=0.002)
    return shape


# --- What can be picked up. The origin is in the middle ----------------------------------------------------------------------------------

def props():
    """Name: (shape, how far its lower end is below its origin)"""
    result = {}

    def new(name, low):
        result[name] = (Shape(len(result) + 200), low)
        return result[name][0]
    s = new("Torch", 0.028)
    s.lathe("Steel", [(0.0, -0.11), (0.018, -0.11), (0.018, 0.045), (0.028, 0.065), (0.028, 0.100), (0.025, 0.102)], (0, 0, 0), Z, sides=12)
    s.lathe("Lamp glass", [(0.025, 0.098), (0.0, 0.099)], (0, 0, 0), Z, sides=12)
    s.box("Red paint", (-0.006, 0.016, 0.0), (0.006, 0.023, 0.025))
    s = new("Key", 0.006)
    s.tube("Brass", [(0.022 * math.cos(a) - 0.035, 0, 0.022 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 11)[:-1]], 0.004, sides=5, closed=True)
    s.tube("Brass", [(-0.013, 0, 0), (0.050, 0, 0)], 0.004, sides=5)
    s.box("Brass", (0.030, -0.002, 0.0), (0.036, 0.002, 0.018)); s.box("Brass", (0.042, -0.002, 0.0), (0.050, 0.002, 0.014))
    s = new("Candle", 0.075)
    s.lathe("Brass", [(0.0, -0.075), (0.052, -0.075), (0.055, -0.064), (0.020, -0.060), (0.014, -0.045), (0.022, -0.030), (0.0, -0.030)], sides=11)
    s.lathe("Wax", [(0.013, -0.030), (0.013, 0.060), (0.010, 0.066), (0.0, 0.063)], sides=9)
    s.tube("Black", [(0, 0.062, 0), (0.002, 0.075, 0)], 0.0012, sides=3)
    s = new("Bottle", 0.13)
    s.lathe("Bottle glass", [(0.0, -0.13), (0.034, -0.13), (0.036, -0.12), (0.036, 0.030), (0.014, 0.072), (0.013, 0.125), (0.016, 0.127), (0.016, 0.137), (0.0, 0.137)], sides=11, smooth=70)
    s.lathe("Paper", [(0.0365, -0.09), (0.0365, -0.01)], sides=11)
    s = new("Mug", 0.045)
    s.lathe("China", [(0.0, -0.045), (0.036, -0.045), (0.040, -0.035), (0.040, 0.045), (0.036, 0.045), (0.035, -0.030), (0.0, -0.036)], sides=12)
    s.tube("China", [(0.038, 0.028, 0), (0.062, 0.022, 0), (0.064, -0.012, 0), (0.039, -0.024, 0)], 0.006, sides=5)
    s = new("Book", 0.020)
    s.box("Leather", (-0.075, -0.020, -0.11), (0.075, -0.016, 0.11)); s.box("Leather", (-0.075, 0.016, -0.11), (0.075, 0.020, 0.11)); s.box("Leather", (-0.077, -0.020, -0.11), (-0.072, 0.020, 0.11))
    s.box("Paper", (-0.072, -0.016, -0.106), (0.071, 0.016, 0.106), skip="-y+y-x")
    s = new("Ball", 0.085)
    s.ball("Red paint", (0, 0, 0), 0.085, 14, 9)
    s.tube("Yellow paint", [(0.0855 * math.cos(a), 0.0, 0.0855 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 17)[:-1]], 0.004, sides=4, closed=True)
    s = new("Toy car", 0.030)
    s.box("Blue paint", (-0.065, -0.018, -0.028), (0.065, 0.010, 0.028), bevel=0.006); s.box("Blue paint", (-0.030, 0.008, -0.024), (0.028, 0.034, 0.024), bevel=0.006)
    for x in (-0.040, 0.040):
        for z in (-1, 1):
            s.lathe("Black", [(0.014, 0.0), (0.014, 0.008), (0.0, 0.010)], (x, -0.016, z * 0.025), (0, 0, z), sides=9)
    s = new("Music box", 0.045)
    s.box("Red wood", (-0.08, -0.045, -0.055), (0.08, 0.030, 0.055), bevel=0.004, grain=0); s.box("Red wood", (-0.083, 0.030, -0.058), (0.083, 0.045, 0.058), bevel=0.004, grain=0)
    s.tube("Brass", [(0.08, 0.0, 0.0), (0.105, 0.0, 0.0), (0.105, 0.025, 0.0), (0.122, 0.025, 0.0)], 0.003, sides=5)
    s = new("Matches", 0.008)
    s.box("Red paint", (-0.026, -0.008, -0.018), (0.026, 0.008, 0.018)); s.box("Paper", (-0.0262, -0.0065, -0.0165), (0.0262, 0.0065, 0.0165), skip="-y+y-z+z")
    s = new("Cup", 0.030)
    s.lathe("China", [(0.0, -0.030), (0.020, -0.030), (0.036, 0.030), (0.033, 0.030), (0.018, -0.024), (0.0, -0.025)], sides=11)
    s = new("Knife", 0.006)
    s.box("Dark wood", (-0.105, -0.006, -0.010), (0.0, 0.006, 0.010), grain=0, bevel=0.002)
    s.tile("Steel", [(0.0, 0.0012, -0.012), (0.0, 0.0012, 0.013), (0.14, 0.0012, 0.013), (0.175, 0.0012, -0.004), (0.15, 0.0012, -0.012)], Y)
    s.tile("Steel", [(0.0, -0.0012, -0.012), (0.15, -0.0012, -0.012), (0.175, -0.0012, -0.004), (0.14, -0.0012, 0.013), (0.0, -0.0012, 0.013)], -Y)
    return result
