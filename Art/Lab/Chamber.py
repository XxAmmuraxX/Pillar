"""A bright test chamber with white panels: python Make.py Chamber

In the style of the chambers in Portal, but with our own plan and things. For light that bounces between white walls, for glass, and for
colours that glow. X goes to the right and -Z away from the entrance. The origin is in the middle of the floor."""

import math

import numpy as np

from Kit import Place, Shape, X, Y, Z, place, turn, unit, vec

WIDE, LONG, HIGH = 7.0, 10.0, 8.0             # Half, half, and all of it
M = 2.0                                       # A panel
PIT = (-7.0, 3.0, -4.0, 2.0, -3.6)            # From and to (X), from and to (Z), and how deep it is
LEDGE = (-7.0, -1.0, -10.0, -6.0, 2.0)        # The same for the platform with the exit, and how high it is
GLOW = (0.42, 0.80, 1.0)
WARM = (1.0, 0.56, 0.18)


def materials(p):
    p.material("White panel", "white_panel", 4.0)
    p.material("Floor panel", "white_panel", 4.0, color=(0.80, 0.81, 0.83, 1))
    p.material("Dark panel", "scratched_metal", 1.5, color=(0.30, 0.31, 0.34, 1))
    p.material("Black metal", "scratched_metal", 1.5, color=(0.12, 0.12, 0.14, 1), extras=dict(metallic=0.4))
    p.material("Steel", "scratched_metal", 1.5, color=(0.74, 0.75, 0.78, 1), extras=dict(metallic=0.95))
    p.material("Concrete", "concrete", 2.4)
    p.material("Goo", "ripples", 3.0, color=(0.16, 0.15, 0.06, 0.96), blend=True, extras=dict(glassy=0.4))
    p.material("Glass", None, color=(0.80, 0.90, 0.92, 0.12), roughness=0.04, blend=True, two_sided=True, extras=dict(glassy=0.9))
    p.material("Milky glass", None, color=(0.70, 0.80, 0.84, 0.78), roughness=0.35, blend=True, two_sided=True, extras=dict(glassy=0.3))
    p.material("White light", None, color=(0, 0, 0, 1), glow=(0.92, 0.97, 1.0), glow_strength=5.0)
    p.material("Office light", None, color=(0, 0, 0, 1), glow=(0.90, 0.96, 1.0), glow_strength=1.3)
    p.material("Blue light", None, color=(0, 0, 0, 1), glow=GLOW, glow_strength=4.0)
    p.material("Warm light", None, color=(0, 0, 0, 1), glow=WARM, glow_strength=4.0)
    p.material("Bridge", None, color=(0.20, 0.50, 0.80, 0.34), roughness=0.10, blend=True, two_sided=True, glow=GLOW, glow_strength=0.22, extras=dict(glassy=0.4))
    p.material("Sign", None, color=(0.86, 0.90, 0.92, 1), roughness=0.3, glow=(0.90, 0.97, 1.0), glow_strength=0.75)
    p.material("Ink", None, color=(0.03, 0.035, 0.05, 1), roughness=0.6)
    p.material("Rubber", None, color=(0.05, 0.05, 0.055, 1), roughness=0.75)
    p.material("Paint", None, color=(0.92, 0.42, 0.10, 1), roughness=0.4)
    p.material("Chair", None, color=(0.10, 0.12, 0.16, 1), roughness=0.7)


def frame_of(right, up, at):
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = right, up, np.cross(right, up), at
    return m


class Side:
    """A flat side that is covered in panels. corner: its lower left end for somebody who looks at it"""

    def __init__(self, p, name, corner, right, up, size, module=(M, M), material="White panel", holes=(), dark=(), seed=0, behind=0.08):
        self.p, self.corner, self.right, self.up, self.size, self.module = p, vec(corner), vec(right), vec(up), size, module
        self.random = np.random.default_rng(seed)
        shape = p.shape(name)
        columns, rows = round(size[0] / module[0]), round(size[1] / module[1])
        for i in range(columns):
            for j in range(rows):
                if any(h[0] <= i < h[1] and h[2] <= j < h[3] for h in holes):
                    continue
                self.panel(shape, i, j, "Dark panel" if (i, j) in dark else material)
        # What one sees through the gaps
        spans_x = sorted({0, columns, *(k for h in holes for k in h[:2])})
        spans_y = sorted({0, rows, *(k for h in holes for k in h[2:4])})
        n = np.cross(self.right, self.up)
        for a, b in zip(spans_x, spans_x[1:]):
            for c, d in zip(spans_y, spans_y[1:]):
                if not any(h[0] <= a < h[1] and h[2] <= c < h[3] for h in holes):
                    shape.quad("Black metal", self.corner + self.right * a * module[0] + self.up * c * module[1] - n * behind, self.right * (b - a) * module[0], self.up * (d - c) * module[1])

    def panel(self, shape, i, j, material, out=0.0, turned=None):
        w, h = self.module
        gap = 0.009
        piece = Shape(int(self.random.integers(1 << 30)))
        thick = 0.07 if turned is None else 0.11
        piece.box(material, (-w / 2 + gap, -h / 2 + gap, -thick), (w / 2 - gap, h / 2 - gap, 0), bevel=0.012, skip="-z" if turned is None else "", grain=1)
        if turned is not None:
            piece.box("Black metal", (-w / 2 + 0.12, -h / 2 + 0.12, -thick - 0.05), (w / 2 - 0.12, h / 2 - 0.12, -thick), bevel=0.01, skip="+z")
        at = self.corner + self.right * (i + 0.5) * w + self.up * (j + 0.5) * h
        lean = self.random.normal(0, 0.05, 2)
        shape.put(piece, frame_of(self.right, self.up, at) @ place((0, 0, out + self.random.uniform(-0.0025, 0.0015)), *(turned or lean)))
        return at


def arm(shape, start, end, thick=0.07):
    """What pushes a panel: two pieces with joints"""
    start, end = vec(start), vec(end)
    way = end - start
    aside = unit(np.cross(way, Y) if abs(unit(way)[1]) < 0.9 else X)
    bend = (start + end) / 2 - np.cross(aside, unit(way)) * 0.16 * np.linalg.norm(way)
    for a, b, t in ((start, bend, thick), (bend, end, thick * 0.75)):
        shape.beam("Steel", a, b, t, t * 1.5, bevel=0.008)
    for at in (start, bend, end):
        shape.lathe("Black metal", [(0.0, -thick), (thick * 0.95, -thick), (thick * 0.95, thick), (0.0, thick)], at, aside, sides=16)


def ring_plate(shape, material, radius, half, deep=0.0, sides=48):
    """A square with a round hole, in the plane z = deep"""
    a = np.linspace(0, 2 * math.pi, sides + 1)
    circle = np.stack([np.cos(a), np.sin(a)], 1) * radius
    square = circle / np.abs(circle).max(1, keepdims=True) * half
    points = np.concatenate([np.c_[circle, np.full(len(a), deep)], np.c_[square, np.full(len(a), deep)]])
    n = sides + 1
    triangles = [t for i in range(sides) for t in ((i, n + i, n + i + 1), (i, n + i + 1, i + 1))]
    shape.add(material, points, np.tile(Z, (len(points), 1)), points[:, :2] / 4.0, triangles)


def round_door():
    """Two halves that meet in the middle, in a ring that glows. Its front is at z = 0"""
    shape = Shape(401)
    ring_plate(shape, "White panel", 0.93, 0.995, 0.0)
    shape.lathe("Black metal", [(0.93, 0.0), (0.90, -0.02), (0.90, -0.30)][::-1], axis=Z, sides=48)
    # From inside, the ring shows its inner side
    a = np.linspace(0, 2 * math.pi, 49)
    for r0, z0, r1, z1, material in ((0.93, 0.0, 0.905, -0.03, "Steel"), (0.905, -0.03, 0.905, -0.055, "Blue light"), (0.905, -0.055, 0.88, -0.32, "Black metal")):
        rows = [np.stack([np.cos(a) * r, np.sin(a) * r, np.full_like(a, z)], 1) for r, z in ((r0, z0), (r1, z1))]
        shape.sheet(material, np.array(rows), uv=np.stack([np.tile(a, (2, 1)), np.array([[0.0] * 49, [0.1] * 49])], -1))
    for side in (-1, 1):                         # The two halves, with a step where they meet
        t = np.linspace(-math.pi / 2, math.pi / 2, 25)
        half = [(side * max(0.012, math.cos(k) * 0.90), math.sin(k) * 0.90, -0.20) for k in t]
        shape.tile("White panel", half if side > 0 else half[::-1], Z)
        for y0, y1 in ((0.30, 0.42), (-0.42, -0.30)):
            x = math.sqrt(0.90 ** 2 - 0.42 ** 2)
            shape.box("Dark panel", (side * 0.05, y0, -0.20), (side * (x - 0.04), y1, -0.185), grain=0, skip="-z", bevel=0.004)
    shape.box("Black metal", (-0.012, -0.90, -0.23), (0.012, 0.90, -0.205), skip="-z")
    shape.lathe("Steel", [(0.0, 0.0), (0.24, 0.0), (0.24, 0.045), (0.21, 0.060), (0.0, 0.060)], (0, 0, -0.205), Z, sides=36)
    shape.lathe("Blue light", [(0.130, 0.061), (0.130, 0.064), (0.155, 0.064), (0.155, 0.061)][::-1], (0, 0, -0.205), Z, sides=36)
    shape.lathe("Black metal", [(0.0, 0.0), (0.09, 0.0), (0.08, 0.018), (0.0, 0.018)], (0, 0, -0.145), Z, sides=6)
    return shape


def crate():
    """A box to put onto the plate: white sides, steel corners, and a ring that glows"""
    shape = Shape(402)
    h = 0.35
    shape.box("White panel", (-h + 0.02,) * 3, (h - 0.02,) * 3, bevel=0.02)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                corner = vec(sx, sy, sz) * h
                shape.box("Dark panel", corner, corner - vec(sx, sy, sz) * 0.19, bevel=0.022)
    for axis in range(3):
        for sign in (-1, 1):
            way = np.eye(3)[axis] * sign
            at = way * (h - 0.02)
            shape.lathe("Dark panel", [(0.0, 0.0), (0.165, 0.0), (0.150, 0.016), (0.0, 0.016)], at, way, sides=28)
            shape.lathe("Blue light", [(0.085, 0.0), (0.085, 0.019), (0.112, 0.019), (0.112, 0.0)][::-1], at, way, sides=28)
            shape.lathe("Steel", [(0.0, 0.0), (0.06, 0.0), (0.05, 0.026), (0.0, 0.026)], at, way, sides=24)
    return shape


def plate():
    """Something heavy has to stand on it"""
    shape = Shape(403)
    shape.lathe("Dark panel", [(0.86, 0.0), (0.82, 0.055), (0.70, 0.075), (0.68, 0.060)], sides=48)
    shape.lathe("Warm light", [(0.68, 0.060), (0.64, 0.060)], sides=48)
    shape.lathe("Rubber", [(0.64, 0.055), (0.63, 0.120), (0.60, 0.135), (0.0, 0.140)], sides=48, smooth=40)
    for k in range(6):
        a = k * math.pi / 3
        shape.lathe("Steel", [(0.0, 0.0), (0.024, 0.0), (0.020, 0.014), (0.0, 0.016)], (0.77 * math.cos(a), 0.060, 0.77 * math.sin(a)), sides=6)
    return shape


def camera():
    """It hangs on a wall at z = 0 and looks along +Z"""
    shape = Shape(404)
    shape.lathe("Dark panel", [(0.0, 0.0), (0.10, 0.0), (0.09, 0.03), (0.0, 0.03)], axis=Z, sides=24)
    shape.tube("Steel", [(0, 0, 0.03), (0, 0, 0.12), (0, -0.05, 0.18)], 0.018, sides=10)
    piece = Shape(405)
    piece.lathe("White panel", [(0.0, -0.17), (0.06, -0.16), (0.095, -0.08), (0.10, 0.04), (0.085, 0.12), (0.075, 0.13)], axis=Z, sides=28, smooth=70)
    piece.lathe("Ink", [(0.075, 0.13), (0.070, 0.115), (0.0, 0.110)], axis=Z, sides=28)
    piece.lathe("Warm light", [(0.020, 0.112), (0.0, 0.122)], axis=Z, sides=16)
    shape.put(piece, place((0, -0.11, 0.24), 0, 24))
    return shape


def tube_for_crates(high):
    """Glass, from the ceiling. Its origin is at its lower end"""
    shape = Shape(406)
    r = 0.62
    shape.lathe("Glass", [(r, 0.10), (r, high)], sides=40)
    for y in np.linspace(0.0, high, 5):
        shape.lathe("Steel", [(r - 0.02, y + 0.0), (r + 0.045, y + 0.0), (r + 0.045, y + 0.10), (r - 0.02, y + 0.10), (r - 0.02, y)], sides=40, smooth=20)
    shape.lathe("Black metal", [(r + 0.05, 0.0), (r - 0.05, -0.07), (r - 0.07, -0.07)][::-1], sides=40, smooth=20)
    for k in range(6):
        a = k * math.pi / 3
        tip = vec(math.cos(a), 0, math.sin(a))
        shape.beam("Dark panel", tip * (r + 0.02) + Y * -0.02, tip * 0.05 + Y * -0.09, 0.30, 0.018)
    return shape


def number(shape, digits, at, high, thick):
    """Large digits from round and straight pieces, flat on z = 0"""
    x0, y0, z0 = at
    w = high * 0.58
    lines = {"0": [[(0.5 + 0.5 * math.cos(a), 0.5 + 0.5 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 41)]],
             "7": [[(0.0, 1.0), (1.0, 1.0), (0.32, 0.0)]], "1": [[(0.2, 0.8), (0.6, 1.0), (0.6, 0.0)]],
             "4": [[(0.72, 0.0), (0.72, 1.0), (0.0, 0.30), (1.0, 0.30)]]}
    for i, digit in enumerate(digits):
        for line in lines[digit]:
            points = np.array([(x0 + i * w * 1.38 + a * w, y0 + b * high, z0) for a, b in line])
            closed = np.allclose(points[0], points[-1])
            shape.sweep("Ink", [(-thick / 2, 0.0), (-thick / 2, 0.003), (thick / 2, 0.003), (thick / 2, 0.0)], points[:-1] if closed else points, Z, closed=closed, caps=not closed)


def sign():
    shape = Shape(407)
    w, h = 1.0, 1.9
    shape.box("Black metal", (-w / 2 - 0.04, -h / 2 - 0.04, 0), (w / 2 + 0.04, h / 2 + 0.04, 0.05), bevel=0.01, skip="-z")
    shape.quad("Sign", (-w / 2, -h / 2, 0.0515), (w, 0, 0), (0, h, 0))
    number(shape, "07", (-0.40, 0.18, 0.052), 0.56, 0.085)
    shape.box("Ink", (-0.42, 0.085, 0.052), (0.42, 0.092, 0.054), skip="-z")
    for k in range(20):                                       # How far one has come
        shape.box("Ink", (-0.42 + k * 0.0425, 0.030, 0.052), (-0.42 + k * 0.0425 + 0.026, 0.066, 0.054 if k < 7 else 0.0525), skip="-z") if k < 7 else \
            shape.quad("Dark panel", (-0.42 + k * 0.0425, 0.030, 0.0525), (0.026, 0, 0), (0, 0.006, 0))
    for i in range(3):                                        # What there is in here: water, a box that falls, light
        x = -0.30 + 0.30 * i
        frame = [(x - 0.115, -0.35, 0.052), (x - 0.115, -0.12, 0.052), (x + 0.115, -0.12, 0.052), (x + 0.115, -0.35, 0.052)]
        shape.sweep("Ink", [(-0.005, 0), (-0.005, 0.002), (0.005, 0.002), (0.005, 0)], frame, Z, closed=True)
    for k in range(3):
        wave = [(-0.30 - 0.085 + 0.17 * t, -0.29 + 0.038 * k + 0.012 * math.sin(t * 12.6), 0.052) for t in np.linspace(0, 1, 13)]
        shape.sweep("Ink", [(-0.006, 0), (-0.006, 0.002), (0.006, 0.002), (0.006, 0)], wave, Z)
    shape.box("Ink", (-0.038, -0.235, 0.052), (0.038, -0.160, 0.054), skip="-z")
    shape.tile("Ink", [(-0.05, -0.27, 0.053), (0.0, -0.32, 0.053), (0.05, -0.27, 0.053)], Z)
    for k in range(5):
        shape.box("Ink", (0.225, -0.30 + k * 0.032, 0.052), (0.375, -0.288 + k * 0.032, 0.054), skip="-z")
    for k in range(4):
        shape.quad("Dark panel", (-0.42, -0.50 - 0.05 * k, 0.0525), (0.66 - 0.13 * (k % 2) - 0.2 * (k == 3), 0, 0), (0, 0.014, 0))
    return shape


def office(p, x, z0, z1, y0, y1):
    """The room behind the milky glass, from which somebody watches"""
    shape = p.shape("Office")
    deep = 2.6
    for y, up in ((y0, True), (y1, False)):
        shape.level("Dark panel" if up else "White panel", y, (x, z0), (x + deep, z1), up=up)
    shape.wall("White panel", -X, x + deep, (z0, y0), (z1, y1))
    shape.wall("White panel", Z, z0, (x, y0), (x + deep, y1))
    shape.wall("White panel", -Z, z1, (x, y0), (x + deep, y1))
    for k in range(3):
        z = z0 + (z1 - z0) * (k + 0.5) / 3
        shape.box("Office light", (x + 0.7, y1 - 0.05, z - 0.9), (x + 1.1, y1 - 0.02, z + 0.9), skip="+y")
        # A desk with a screen, and a chair that nobody sits in
        shape.box("Dark panel", (x + 0.85, y0 + 0.70, z - 0.75), (x + 1.45, y0 + 0.74, z + 0.75), bevel=0.01)
        for a in (-0.68, 0.68):
            shape.box("Black metal", (x + 0.90, y0, z + a - 0.02), (x + 1.40, y0 + 0.70, z + a + 0.02), skip="-y+y")
        shape.box("Chair", (x + 1.05, y0 + 0.80, z - 0.30), (x + 1.09, y0 + 1.16, z + 0.30), bevel=0.006)
        shape.quad("Blue light", (x + 1.0905, y0 + 0.82, z + 0.28), (0, 0, -0.56), (0, 0.32, 0))
        shape.box("Black metal", (x + 1.04, y0 + 0.74, z - 0.04), (x + 1.10, y0 + 0.82, z + 0.04))
        side = 0.25 * (-1) ** k
        shape.box("Chair", (x + 1.65, y0 + 0.42, z + side - 0.24), (x + 2.10, y0 + 0.50, z + side + 0.24), bevel=0.03)
        shape.box("Chair", (x + 2.05, y0 + 0.55, z + side - 0.22), (x + 2.12, y0 + 1.10, z + side + 0.22), bevel=0.03)
        shape.tube("Steel", [(x + 1.88, y0 + 0.05, z + side), (x + 1.88, y0 + 0.42, z + side)], 0.03, sides=10)
        for a in range(5):
            way = vec(math.cos(a * 1.257), 0, math.sin(a * 1.257))
            shape.beam("Black metal", vec(x + 1.88, y0 + 0.06, z + side), vec(x + 1.88, y0 + 0.04, z + side) + way * 0.28, 0.04, 0.03)


def build():
    p = Place("Chamber")
    materials(p)
    w, l, h = WIDE, LONG, HIGH
    rows, columns, along = 4, 7, 10

    # Walls. Holes and dark panels are counted in panels, from the lower left.
    left = Side(p, "Left wall", (-w, 0, l), -Z, Y, (2 * l, h), holes=[(1, 2, 1, 2), (6, 7, 2, 3), (4, 5, 2, 3)], dark={(0, 0), (1, 0), (2, 0), (3, 0)}, seed=1)
    Side(p, "Right wall", (w, 0, -l), Z, Y, (2 * l, h), holes=[(3, 7, 2, 3)], dark={(i, 0) for i in range(3, 6)} | {(2, 2), (7, 2)}, seed=2)
    Side(p, "Far wall", (-w, 0, -l), X, Y, (2 * w, h), holes=[(1, 2, 1, 2)], dark={(0, 0), (1, 0), (2, 0), (5, 2), (5, 3)}, seed=3)
    Side(p, "Near wall", (w, 0, l), -X, Y, (2 * w, h), holes=[(3, 4, 0, 1)], dark={(3, 1), (2, 0), (4, 0)}, seed=4)
    ceiling_holes = [(i, i + 1, j, j + 2) for i in (1, 3, 5) for j in (1, 6)]
    Side(p, "Ceiling", (-w, h, -l), X, Z, (2 * w, 2 * l), holes=ceiling_holes, dark={(i, j) for i in (0, 2, 4, 6) for j in range(10)}, seed=5)
    Side(p, "Floor", (-w, 0, l), X, -Z, (2 * w, 2 * l), material="Floor panel", holes=[(0, 5, 4, 7), (0, 3, 8, 10)], seed=6)
    x0, x1, z0, z1, top = LEDGE
    Side(p, "Ledge", (x0, top, z1), X, -Z, (x1 - x0, z1 - z0), material="Floor panel", seed=7)
    Side(p, "Ledge front", (x0, 0, z1), X, Y, (x1 - x0, top), seed=8, dark={(1, 0)})
    Side(p, "Ledge side", (x1, 0, z1), -Z, Y, (z1 - z0, top), seed=9)

    # Lamps in the ceiling: a frame with glowing glass
    lights = p.shape("Ceiling lights")
    for i, _, j, _ in ceiling_holes:
        x, z = -w + (i + 0.5) * M, -l + (j + 1) * M
        lights.box("White light", (x - 0.86, h + 0.05, z - 1.86), (x + 0.86, h + 0.08, z + 1.86), skip="+y")
        for a, b in (((x - 1.0, z - 2.0), (x - 0.86, z + 2.0)), ((x + 0.86, z - 2.0), (x + 1.0, z + 2.0)), ((x - 0.86, z - 2.0), (x + 0.86, z - 1.86)), ((x - 0.86, z + 1.86), (x + 0.86, z + 2.0))):
            lights.box("Steel", (a[0], h - 0.02, a[1]), (b[0], h + 0.08, b[1]), bevel=0.008)
        for k in range(1, 4):
            lights.box("Steel", (x - 0.86, h + 0.0, z - 2 + k - 0.02), (x + 0.86, h + 0.05, z - 2 + k + 0.02))
        p.light("ceiling", (x, h - 0.12, z))

    # Lines of light in the two far corners, from the floor to the ceiling
    lines = p.shape("Lines of light")
    for x, z, sx, sz, low in ((-w, -l, 1, 1, top), (w, -l, -1, 1, 0.0)):
        lines.box("Dark panel", (x, low, z), (x + sx * 0.20, h, z + sz * 0.20))
        lines.tile("Blue light", [(x + sx * 0.202 * a, y, z + sz * 0.202 * b) for a, b, y in ((1.0, 0.35, low + 0.1), (1.0, 0.75, low + 0.1), (1.0, 0.75, h - 0.1), (1.0, 0.35, h - 0.1))], X * sx)
        lines.tile("Blue light", [(x + sx * 0.202 * a, y, z + sz * 0.202 * b) for a, b, y in ((0.35, 1.0, low + 0.1), (0.75, 1.0, low + 0.1), (0.75, 1.0, h - 0.1), (0.35, 1.0, h - 0.1))], Z * sz)
        for y in np.arange(low + 0.7, h, 1.3):
            p.light("blue", (x + sx * 0.45, y, z + sz * 0.45))

    # The pit: concrete, and something one shouldn't fall into
    a0, a1, b0, b1, deep = PIT
    pit = p.shape("Pit")
    pit.wall("Concrete", X, a0, (b0, deep), (b1, -0.05), start=deep)
    pit.wall("Concrete", -X, a1, (b0, deep), (b1, -0.05), start=deep)
    pit.wall("Concrete", Z, b0, (a0, deep), (a1, -0.05), start=deep)
    pit.wall("Concrete", -Z, b1, (a0, deep), (a1, -0.05), start=deep)
    pit.level("Concrete", deep, (a0, b0), (a1, b1))
    edge = [(a0, 0, b0), (a1, 0, b0), (a1, 0, b1), (a0, 0, b1)]
    for (sx, sy, sz), (ex, ey, ez) in zip(edge, edge[1:]):
        pit.box("Steel", (min(sx, ex) - 0.03, -0.09, min(sz, ez) - 0.03), (max(sx, ex) + 0.03, 0.006, max(sz, ez) + 0.03), bevel=0.006)
    for z, y in ((-3.93, -1.2), (-3.90, -1.75)):              # Pipes along the wall
        pit.tube("Steel", [(a0 + 0.05, y, z + 0.16), (a1 - 0.6, y, z + 0.16), (a1 - 0.35, y - 0.12, z + 0.16), (a1 - 0.30, y - 0.4, z + 0.16), (a1 - 0.30, deep, z + 0.16)], 0.085, sides=14)
        for x in np.arange(a0 + 0.8, a1 - 0.8, 1.6):
            pit.lathe("Black metal", [(0.088, -0.05), (0.105, -0.05), (0.105, 0.05), (0.088, 0.05)], (x, y, z + 0.16), X, sides=14, smooth=20)
    goo = p.shape("Soft | Goo")
    goo.level("Goo", deep + 1.35, (a0, b0), (a1, b1))

    # A bridge of light goes over it
    bridge = p.shape("Bridge")
    bx0, bx1 = -4.7, -3.3
    bridge.box("Bridge", (bx0, -0.045, b0), (bx1, -0.030, b1), skip="-z+z")
    for x in (bx0, bx1):
        bridge.box("Blue light", (x - 0.012, -0.055, b0), (x + 0.012, -0.020, b1), skip="-z+z")
    for z, way in ((b0, 1), (b1, -1)):
        bridge.box("Dark panel", (bx0 - 0.18, -0.34, z), (bx1 + 0.18, -0.10, z + way * 0.16), bevel=0.02)
        bridge.box("White light", (bx0, -0.075, z), (bx1, -0.055, z + way * 0.05))
    for z in (b0 + 1.2, (b0 + b1) / 2, b1 - 1.2):
        p.light("bridge", ((bx0 + bx1) / 2, -0.30, z))

    # The exit, on the ledge, and panels that come out of the wall as steps
    p.thing("Round door", round_door(), place((-w + 1.5 * M, top + 1.0, -l)))
    p.light("exit", (-w + 1.5 * M, top + 1.1, -l + 0.35))
    steps = p.shape("Steps")
    for k in range(4):
        x, y = x1 + 0.34 + 0.66 * (3 - k) + 0.04, 0.40 * (k + 1)
        piece = Shape(410 + k)
        piece.box("Floor panel", (-0.32, -0.09, -1.0), (0.32, 0.0, 1.0), bevel=0.012)
        piece.box("Black metal", (-0.24, -0.13, -0.9), (0.24, -0.09, 0.9), skip="+y", bevel=0.01)
        steps.put(piece, place((x, y, -8.6), roll=0.4 * (-1) ** k))
        arm(steps, (x, max(y - 0.55, 0.10), -l), (x, y - 0.14, -8.3))
        steps.box("Warm light", (x - 0.30, y - 0.055, -7.597), (x + 0.30, y - 0.040, -7.590), skip="-z")

    # Panels that have left their place in the wall
    loose = p.shape("Loose panels")
    for (i, j), out, turned in (((1, 1), 0.75, (0, -24, 0)), ((6, 2), 0.55, (18, 0, 0)), ((4, 2), 1.10, (0, 0, 0))):
        at = left.panel(loose, i, j, "White panel", out, turned)
        arm(loose, at - X * 0.75, at + X * (out - 0.13))
        # What is behind it: a dark box with a warm lamp
        box = p.shape("Behind the panels")
        n = 0.9
        corner = at - vec(0, 1, -1)
        box.quad("Black metal", corner - X * n, -Z * M, Y * M)
        for start, right, up in ((corner - X * n, Y * M, X * n), (corner - X * n - Z * M, X * n, Y * M), (corner - X * n, -Z * M, X * n)):
            normal = np.cross(right, up)
            inward = at - (start + (right + up) / 2)
            box.quad("Dark panel", start, *((right, up) if normal @ inward > 0 else (up, right)))
        start = corner - X * n + Y * M
        box.quad("Dark panel", start, X * n, -Z * M)
        box.box("Warm light", at + vec(-n + 0.02, -0.7, -0.05), at + vec(-n + 0.05, 0.7, 0.05))
        p.light("behind", at + vec(-0.55, 0.0, 0.0))

    # The window of the people who watch
    wz0, wz1 = -l + 3 * M, -l + 7 * M
    office(p, w + 0.10, wz0, wz1, 4.0, 6.0)
    window = p.shape("Window")
    for k in range(5):
        z = wz0 + k * M
        window.box("Dark panel", (w - 0.05, 4.0, z - 0.05), (w + 0.12, 6.0, z + 0.05), grain=1, bevel=0.008)
    for y in (4.0, 6.0):
        window.box("Dark panel", (w - 0.05, y - 0.05, wz0), (w + 0.12, y + 0.05, wz1), grain=2, bevel=0.008)
    for k in range(4):
        window.quad("Milky glass", (w + 0.03, 4.05, wz0 + k * M + 0.05), (0, 0, M - 0.10), (0, 1.90, 0))
        p.light("office", (w - 0.35, 5.0, wz0 + (k + 0.5) * M))

    # The way in: a short passage
    passage = p.shape("Passage")
    passage.level("Dark panel", 0.0, (-1, l), (1, l + 3.0), grain="z")
    passage.level("White panel", 2.0, (-1, l), (1, l + 3.0), up=False)
    passage.wall("White panel", X, -1, (l, 0), (l + 3.0, 2.0))
    passage.wall("White panel", -X, 1, (l, 0), (l + 3.0, 2.0))
    passage.wall("Dark panel", -Z, l + 3.0, (-1, 0), (1, 2.0))
    for z in (l + 0.8, l + 2.0):
        passage.box("White light", (-0.9, 1.985, z - 0.06), (0.9, 1.998, z + 0.06), skip="+y")
    for side in (-1, 1):
        passage.box("Steel", (side * 0.93, 0, l - 0.09), (side * 1.0, 2.0, l + 0.05), grain=1, bevel=0.01)
    passage.box("Steel", (-1.0, 1.93, l - 0.09), (1.0, 2.0, l + 0.05), grain=0, bevel=0.01)
    p.light("passage", (0, 1.7, l + 1.4))

    # Glass along the edges
    rail = p.shape("Glass rails")

    def fence(a, b, floor, count):
        a, b = vec(a), vec(b)
        way = (b - a) / count
        for k in range(count + 1):
            at = a + way * k
            rail.box("Steel", at + vec(-0.022, floor, -0.022), at + vec(0.022, floor + 1.06, 0.022), grain=1, bevel=0.005)
        u = unit(way)
        for k in range(count):
            rail.quad("Glass", a + way * k + u * 0.05 + Y * (floor + 0.10), way - u * 0.10, Y * 0.92)
        rail.beam("Steel", a + Y * (floor + 1.06), b + Y * (floor + 1.06), 0.055, 0.03, bevel=0.006)
    fence((-6.9, 0, z1 - 0.08), (x1 - 0.08, 0, z1 - 0.08), top, 4)
    fence((a1 + 0.10, 0, b0 + 0.05), (a1 + 0.10, 0, b1 - 0.05), 0.0, 4)

    # Things
    p.thing("Plate", plate(), place((5.0, 0.0, -1.0)))
    p.light("plate", (5.0, 0.35, -1.0))
    p.thing("Crate", crate(), place((3.9, 0.35, 5.2), 24))
    p.thing("Crate on the plate", crate(), place((5.02, 0.14 + 0.35, -0.98), -12), kind="Crate")
    p.thing("Tube", tube_for_crates(h - 5.0), place((4.4, 5.0, -7.4)))
    p.thing("Crate in the tube", crate(), place((4.4, 5.45, -7.4), 38), kind="Crate")
    p.thing("Camera", camera(), place((-w, 6.6, 4.0), 90))
    p.thing("Camera on the far wall", camera(), place((2.0, 6.4, -l)), kind="Camera")
    p.thing("Sign", sign(), place((-3.9, 1.75, l - 0.005), 180))
    marks = p.shape("Marks on the floor")                     # The way from the plate to the door
    path = [(4.10, -1.0), (3.35, -1.0), (3.35, -5.0), (0.2, -5.0)]
    for (xa, za), (xb, zb) in zip(path, path[1:]):
        length = math.hypot(xb - xa, zb - za)
        for k in range(int(length / 0.22)):
            t = (k + 0.5) * 0.22 / length
            x, z = xa + (xb - xa) * t, za + (zb - za) * t
            marks.box("Warm light", (x - 0.035, 0.0, z - 0.035), (x + 0.035, 0.004, z + 0.035), skip="-y")
    for k in range(9):                                        # Yellow and black at the edge of the pit
        x = 3.0 - 0.62 * k
        marks.tile("Paint", [(x, 0.003, 2.10), (x - 0.30, 0.003, 2.10), (x - 0.42, 0.003, 2.26), (x - 0.12, 0.003, 2.26)], Y)
    return p
