"""A wide plain with ruins, cliffs, and a tower with a long bridge far away: python Make.py Plain

In the mood of Shadow of the Colossus, but with our own buildings. For glaring sun, haze, great distances, and things of any size: the
Matriarch has room here. X goes to the right, and -Z towards the tower. The origin is in the middle of the flat part."""

import math

import numpy as np

from Kit import Place, Shape, X, Y, Z, place, turn, unit, vec
from Street import tree

NEAR = 95.0                                   # Up to here (m) there are real blades of grass and stones
SOLID = 420.0                                 # Up to here you can stand on the ground
END = 7000.0
TOWER = (330.0, -1750.0)
DECK = 118.0                                  # How high the bridge is


def materials(p):
    p.material("Grass", "plain_grass", 3.0)
    p.material("Far grass", "far_plain", 260.0, color=(0.90, 0.91, 0.84, 1))
    p.material("Cliff", "cliff", 46.0)
    p.material("Mountain", "cliff", 700.0, color=(0.86, 0.88, 0.92, 1))
    p.material("Rock", "rock", 4.0, color=(0.94, 0.90, 0.82, 1))
    p.material("Old stone", "old_blocks", 4.8)
    p.material("Old top", "rock", 4.0, color=(1.0, 0.96, 0.84, 1))
    p.material("Far stone", "old_blocks", 60.0, color=(0.94, 0.92, 0.88, 1))
    p.material("Far dark", None, color=(0.10, 0.10, 0.10, 1), roughness=1.0)
    p.material("Bark", "dark_wood", 0.75, 1.5, color=(0.92, 0.94, 0.92, 1))
    p.material("Earth patch", "patches", 1.0, color=(0.46, 0.38, 0.28, 0.80), blend=True)
    p.material("Dark patch", "patches", 1.0, color=(0.36, 0.37, 0.20, 0.55), blend=True)
    p.material("Pale patch", "patches", 1.0, color=(0.66, 0.61, 0.42, 0.50), blend=True)
    p.material("Far patch", "patches", 1.0, color=(0.48, 0.45, 0.29, 0.90), blend=True)
    p.material("Blade", None, color=(0.60, 0.55, 0.35, 1), roughness=0.75)
    p.material("Pale blade", None, color=(0.70, 0.64, 0.45, 1), roughness=0.75)
    p.material("Dark blade", None, color=(0.42, 0.42, 0.24, 1), roughness=0.75)


# --- The ground -----------------------------------------------------------------------------------------------------------------

def smooth(x, low, high):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def waves(x, z, seed, length, count=9):
    """Soft random hills about `length` metres long, with a spread of about 0.7"""
    random = np.random.default_rng(seed)
    result = np.zeros(np.broadcast(x, z).shape)
    for _ in range(count):
        way, k = random.uniform(0, 2 * math.pi), 2 * math.pi / (length * random.uniform(0.65, 1.6))
        result += np.sin(k * (x * math.cos(way) + z * math.sin(way)) + random.uniform(0, 2 * math.pi))
    return result / math.sqrt(count)


def ridges(x, z, seed, length):
    """Sharp crests, as mountains have them"""
    result, weight, share = 0.0, 1.0, 0.0
    for k in range(5):
        ridge = (1 - np.abs(np.clip(waves(x, z, seed + k, length / 1.9 ** k), -1, 1))) ** 2
        result, share, weight = result + weight * ridge, share + weight, weight * 0.48
    return result / share


def ground(x, z):
    x, z = np.asarray(x, float), np.asarray(z, float)
    r = np.hypot(x, z)
    low = 0.55 * waves(x, z, 11, 75) + 0.16 * waves(x, z, 12, 19) + 0.045 * waves(x, z, 13, 6)
    low = low * (0.35 + 0.65 * smooth(r, 8, 45))
    rise = smooth(r, 110, 700) * (9 + 12 * waves(x, z, 14, 330) + 4 * waves(x, z, 15, 120))
    # The plain lies between two cliffs that bend, and is open to the front
    middle = 60 * np.sin(z / 420) + 35 * np.sin(z / 170 + 1)
    wide = 330 + 90 * np.sin(z / 300 + 2) + 0.16 * np.maximum(-z, 0)
    away = np.abs(x - middle) - wide
    crooked = 26 * waves(x, z, 16, 130) + 9 * waves(x, z, 17, 38)
    table = 92 + 24 * waves(x, z, 18, 500) + 5 * waves(x, z, 19, 90)
    soft = np.maximum(1.0, r / 480)                          # Far away the triangles are too large for steep walls
    step = 0.62 * smooth(away + crooked, 0, 34 * soft) + 0.38 * smooth(away + 1.4 * crooked, 60 * soft, 96 * soft)
    behind = smooth(z, 420, 620)
    step = np.maximum(step, behind * smooth(z + crooked * 1.4, 470, 510))
    far = smooth(-z, 900, 1500)                              # A gorge below the tower
    gorge = far * 60 * smooth(-np.abs(z - TOWER[1] + 40 * waves(x, z, 20, 700)), -330, -210)
    high = smooth(r, 2100, 4300) * (180 + 1500 * ridges(x, z, 30, 2900) ** 1.5) * (0.75 + 0.35 * waves(x, z, 40, 4000))
    return low + rise + step * table - gorge * (1 - step) + np.maximum(high, 0)


def facing(x, z, reach):
    """The normals of the ground"""
    dx = (ground(x + reach, z) - ground(x - reach, z)) / (2 * reach)
    dz = (ground(x, z + reach) - ground(x, z - reach)) / (2 * reach)
    return unit(np.stack([-dx, np.ones_like(dx), -dz], -1))


def cover(shape, material, points, normals, triangles, scale=1.0):
    """Lays a picture on something crooked, from the side that each triangle faces"""
    points, normals, triangles = np.asarray(points, float), np.asarray(normals, float), np.asarray(triangles)
    a, b, c = (points[triangles[:, i]] for i in range(3))
    side = np.argmax(np.abs(np.cross(b - a, c - a)) * (1.0, 0.8, 1.0), 1)
    for axis, (u, v) in enumerate(((2, 1), (0, 2), (0, 1))):
        mine = triangles[side == axis]
        if len(mine):
            used, number = np.unique(mine, return_inverse=True)
            shape.add(material, points[used], normals[used], points[used][:, (u, v)] * scale / np.array(SCALES[material]), number.reshape(-1, 3))


SCALES = {}


def land(p):
    """Rings around the origin, finer where you are"""
    around = 288
    radii = [0.0]
    while radii[-1] < END:
        radii.append(radii[-1] + max(1.15, radii[-1] * 0.0235))
    r, t = np.array(radii), np.linspace(0, 2 * math.pi, around, endpoint=False)
    x, z = r[:, None] * np.cos(t), r[:, None] * np.sin(t)
    points = np.stack([x, ground(x, z), z], -1).reshape(-1, 3)
    reach = np.repeat(np.maximum(r * 0.0235, 0.5), around)
    normals = facing(points[:, 0], points[:, 2], reach)
    rows = len(r)
    number = np.arange(rows * around).reshape(rows, around)
    a, b = number[:-1], np.roll(number, -1, 1)[:-1]
    c, d = np.roll(number, -1, 1)[1:], number[1:]
    triangles = np.concatenate([np.stack([a, b, c], -1), np.stack([a, c, d], -1)], 1).reshape(-1, 3)       # By ring
    size = np.linalg.norm(np.cross(points[triangles[:, 1]] - points[triangles[:, 0]], points[triangles[:, 2]] - points[triangles[:, 0]]), axis=1)
    triangles = triangles[size > 1e-9]
    middle = points[triangles].mean(1)
    far = np.hypot(middle[:, 0], middle[:, 2])
    steep = np.cross(points[triangles[:, 1]] - points[triangles[:, 0]], points[triangles[:, 2]] - points[triangles[:, 0]])
    steep = np.abs(steep[:, 1]) / np.linalg.norm(steep, axis=1)
    if np.cross(points[triangles[0, 1]] - points[triangles[0, 0]], points[triangles[0, 2]] - points[triangles[0, 0]])[1] < 0:
        triangles = triangles[:, ::-1]
    for name, low, high in (("Ground", 0, NEAR), ("Ground beyond", NEAR, SOLID), ("Soft | Far ground", SOLID, 2300), ("Soft | Mountains", 2300, 1e9)):
        here = (far >= low) & (far < high)
        stone = here & (steep < (0.80 if low < 2300 else 0.86))
        flat = here & ~stone
        used, index = np.unique(triangles[flat], return_inverse=True)
        material = "Grass" if low == 0 else "Far grass"
        p.shape(name).add(material, points[used], normals[used], points[used][:, (0, 2)] * (1, -1) / np.array(SCALES[material]), index.reshape(-1, 3))
        if stone.any():
            cover(p.shape(name), "Cliff" if low < 2300 else "Mountain", points, normals, triangles[stone])


def spots(p, random):
    """Earth, moss and pale grass, which lie on the ground like thin cloths"""
    count = 0
    # Those of the last kind hide where the near ground ends
    for material, number, low, high in (("Far patch", 80, 16, 26), ("Dark patch", 30, 9, 24), ("Pale patch", 30, 7, 20), ("Earth patch", 44, 2.5, 11)):
        shape = p.shape(f"Soft | {material}")
        for _ in range(number):
            r, t = (NEAR + random.uniform(-7, 7) if material == "Far patch" else 100 * math.sqrt(random.random())), random.uniform(0, 2 * math.pi)
            size, turned, which = random.uniform(low, high), random.uniform(0, 2 * math.pi), int(random.integers(4))
            n = int(np.clip(size / 0.9, 5, 24))
            s = np.linspace(-0.5, 0.5, n)
            u, v = np.meshgrid(s, s)
            x = r * math.cos(t) + size * (u * math.cos(turned) - v * math.sin(turned))
            z = r * math.sin(t) - size * (u * math.sin(turned) + v * math.cos(turned))
            count += 1
            points = np.stack([x, ground(x, z) + 0.022 + 0.0006 * count, z], -1)
            normals = facing(x, z, 0.5)
            uv = np.stack([0.5 * (which % 2) + 0.25 + 0.496 * u, 0.5 * (which // 2) + 0.25 + 0.496 * v], -1)
            number_ = np.arange(n * n).reshape(n, n)
            a, b, c, d = number_[:-1, :-1].ravel(), number_[:-1, 1:].ravel(), number_[1:, 1:].ravel(), number_[1:, :-1].ravel()
            shape.add(material, points, normals, uv, np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)]))


def tufts(seed, wide=3.4, count=80, tall=1.0):
    """Blades of grass on a piece of ground. They get the light of the ground they stand on, or each would shine on its own"""
    random = np.random.default_rng(seed)
    shape = Shape(seed)
    for _ in range(count):
        at = random.uniform(-wide / 2, wide / 2, 2)
        size, material = tall * random.uniform(0.7, 1.35), random.choice(["Blade", "Pale blade", "Dark blade"], p=[0.5, 0.32, 0.18])
        for _ in range(int(random.integers(5, 9))):
            t = random.uniform(0, 2 * math.pi)
            out, side = vec(math.cos(t), 0, math.sin(t)), vec(-math.sin(t), 0, math.cos(t))
            foot = vec(at[0], -0.03, at[1]) + out * random.uniform(0, 0.05)
            high, lean, half = size * random.uniform(0.10, 0.27), random.uniform(0.25, 1.0), 0.0036 * random.uniform(0.8, 1.5)
            middle, tip = foot + (Y * 0.60 + out * 0.22 * lean) * high, foot + (Y * (1.0 - 0.22 * lean) + out * 0.85 * lean) * high
            points = [foot - side * half, foot + side * half, middle + side * half * 0.8, middle - side * half * 0.8, tip]
            order = np.array([(0, 1, 2), (0, 2, 3), (3, 2, 4)])
            face = unit(np.cross(points[1] - points[0], points[2] - points[0]))
            for sign in (1, -1):
                shape.add(material, points, [unit(Y + face * sign * 0.45)] * 5, np.zeros((5, 2)), order if sign > 0 else order[:, ::-1])
    return shape


# --- Stones ---------------------------------------------------------------------------------------------------------------------

def round_shape(fine=3):
    """A ball of equal triangles"""
    g = (1 + 5 ** 0.5) / 2
    points = [unit(vec(*q)) for q in ((-1, g, 0), (1, g, 0), (-1, -g, 0), (1, -g, 0), (0, -1, g), (0, 1, g), (0, -1, -g), (0, 1, -g), (g, 0, -1), (g, 0, 1), (-g, 0, -1), (-g, 0, 1))]
    triangles = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(fine):
        known, more = {}, []

        def between(a, b):
            key = (min(a, b), max(a, b))
            if key not in known:
                known[key] = len(points)
                points.append(unit(points[a] + points[b]))
            return known[key]
        for a, b, c in triangles:
            ab, bc, ca = between(a, b), between(b, c), between(c, a)
            more += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        triangles = more
    return np.array(points), np.array(triangles)


BALL = round_shape(4)


def stone(seed, size, material="Rock", cuts=16, rough=0.05, keep=0.72):
    """A ball from which random pieces were cut. size: along x, y and z"""
    random = np.random.default_rng(seed)
    points, triangles = BALL[0].copy(), BALL[1]
    for _ in range(cuts):
        way, depth = unit(random.normal(size=3)), random.uniform(keep - 0.12, keep + 0.16)
        points -= np.maximum(points @ way - depth, 0)[:, None] * way * 0.96
    bumps = sum(waves(points[:, 0] * 3 + points[:, 1] * 1.7, points[:, 2] * 3 - points[:, 1] * 2.1, seed + k, 2.2 / 2 ** k) / 1.8 ** k for k in range(4))
    points = points * (1 + rough * bumps)[:, None] * size
    normals = np.zeros_like(points)
    a, b, c = (points[triangles[:, i]] for i in range(3))
    for i in range(3):
        np.add.at(normals, triangles[:, i], np.cross(b - a, c - a))
    shape = Shape(seed)
    cover(shape, material, points, unit(normals), triangles)
    return shape


def on(x, z, sink=0.0, yaw=0.0, tilt=0.0, roll=0.0, scale=1.0):
    return place((x, float(ground(x, z)) - sink, z), yaw, tilt, roll, scale)


def block(shape, low, high, random, material="Old stone", bevel=0.05, jitter=0.0):
    low, high = vec(low), vec(high)
    middle = (low + high) / 2 + random.uniform(-jitter, jitter, 3) * (1, 0, 1)
    piece = Shape(int(random.integers(1 << 30)))
    half = (high - low) / 2
    piece.box(material, -half, half, bevel=bevel, uv=random.uniform(0, 4.8, 2))
    shape.put(piece, place(middle, random.uniform(-1, 1) * 40 * jitter))


def gate():
    """Two pillars of large blocks and what is left of the stone across them"""
    shape = Shape(801)
    random = np.random.default_rng(801)
    for side in (-1, 1):
        y = -0.4
        for k in range(9):
            high = random.uniform(0.95, 1.25)
            wide, deep = 1.35 - 0.035 * k, 1.20 - 0.03 * k
            x = side * 3.6
            if k == 0:
                wide, deep, high = 1.75, 1.6, 1.0
            split = random.uniform(-0.4, 0.4)
            if k % 2:
                block(shape, (x - wide, y, -deep), (x + split, y + high - 0.012, deep), random, jitter=0.03)
                block(shape, (x + split + 0.015, y, -deep), (x + wide, y + high - 0.012, deep), random, jitter=0.03)
            else:
                block(shape, (x - wide, y, -deep), (x + wide, y + high - 0.012, split), random, jitter=0.03)
                block(shape, (x - wide, y, split + 0.015), (x + wide, y + high - 0.012, deep), random, jitter=0.03)
            y += high
            if side > 0 and k == 6:
                break
        if side < 0:
            top = y
    block(shape, (-5.4, top, -1.35), (-1.0, top + 0.55, 1.35), random, jitter=0.02)          # The rest of it lies on the ground
    block(shape, (-5.0, top + 0.56, -1.1), (-1.9, top + 1.6, 1.1), random, jitter=0.03)
    block(shape, (-0.98, top + 0.02, -1.25), (0.5, top + 0.53, 1.1), random, jitter=0.03, bevel=0.10)
    return shape


def column(high, seed, broken=True):
    """Drums one on another, with flutes"""
    shape = Shape(seed)
    random = np.random.default_rng(seed)
    block(shape, (-0.95, -0.4, -0.95), (0.95, 0.35, 0.95), random, bevel=0.05)
    shape.lathe("Old top", [(0.66 - 0.012 * h, h) for h in (0.35, high * 0.5, high - 0.55)], sides=20)          # So that no light shines through between them
    y, k = 0.35, 0
    while y < high:
        tall = min(random.uniform(0.9, 1.3), high - y)
        r0, r1 = 0.72 - 0.012 * y, 0.72 - 0.012 * (y + tall)
        t = np.linspace(0, 2 * math.pi, 97)
        last = broken and y + tall >= high - 1e-6
        steps = np.linspace(0, 1, 5)
        cut = (0.30 * np.sin(t + random.uniform(0, 6)) + 0.10 * np.sin(3 * t + 1) + 0.05 * np.sin(7 * t)) * (1 if last else 0)
        edge = 0.03
        points = []
        for s in (0.0, 0.03, *steps[1:-1], 0.97, 1.0):
            in_ = edge if s in (0.0, 1.0) else 0.0
            r = (r0 + (r1 - r0) * s - in_) * (1 - 0.055 * np.abs(np.sin(8 * t)) ** 0.7)
            points.append(np.stack([r * np.cos(t), y + (tall - 0.01) * s + cut * s, r * np.sin(t)], -1))
        points = np.array(points)[:, ::-1]
        m = turn(random.uniform(0, 45))
        flat = np.stack([np.broadcast_to(t * 0.72, points.shape[:2]), points[..., 1]], -1) + random.uniform(0, 4, 2)
        shape.sheet("Old top", points @ m.T + random.uniform(-0.025, 0.025, 3) * (1, 0, 1), uv=flat)
        lid = np.concatenate([points[-1][:-1], [points[-1].mean(0)]]) @ m.T
        n = len(lid) - 1
        shape.add("Old top", lid, [Y] * (n + 1), lid[:, (0, 2)] / 4.0, [(i, (i + 1) % n, n) for i in range(n)])
        y, k = y + tall, k + 1
    return shape


def ruins(p, random):
    p.thing("Gate", gate(), on(-9.0, -27.0, 0.25, 14))
    for k, (x, z, high, yaw) in enumerate(((13.0, -20.0, 7.4, 0), (17.4, -17.2, 4.6, 30), (21.8, -14.4, 6.1, 70), (26.2, -11.6, 1.9, 10), (9.0, -23.4, 2.8, 50))):
        p.thing(f"Column {k}", column(high, 820 + k), on(x, z, 0.15, yaw))
    fallen = column(3.2, 830)
    p.thing("Fallen column", fallen, on(19.5, -9.5, -0.50, 62, 0, 90))
    for k, (x, z, yaw, tilt, sink) in enumerate(((-4.4, -24.4, 30, 8, 0.35), (-6.0, -21.6, 75, -12, 0.45), (-13.5, -22.6, 10, 5, 0.50), (15.5, -14.0, 50, 9, 0.35), (24.4, -8.4, 20, -7, 0.4))):
        piece = Shape(840 + k)
        block(piece, (-1.1, 0, -0.6), (1.1, 1.05, 0.6), np.random.default_rng(840 + k), bevel=0.08)
        p.thing(f"Fallen block {k}", piece, on(x, z, sink, yaw, tilt, tilt * 0.6))
    # A ring of standing stones
    for k in range(9):
        t = 2 * math.pi * k / 9 + 0.2
        x, z = -30 + 8.0 * math.cos(t), 6 + 8.0 * math.sin(t)
        high = random.uniform(2.4, 3.6)
        flat = k in (2, 6)
        shape = stone(860 + k, (0.85, high * 0.5 + 0.5, 0.42), "Rock", cuts=20, rough=0.035, keep=0.70)
        p.thing(f"Standing stone {k}", shape, on(x, z, 0.0 if flat else 0.5 - high * 0.5, -math.degrees(t) + 90 + random.uniform(-8, 8), 84 if flat else random.uniform(-7, 7), random.uniform(-5, 5)))


def rocks(p, random):
    kinds = [stone(880 + k, size, cuts=cuts) for k, (size, cuts) in enumerate((((1.5, 1.0, 1.2), 16), ((1.1, 0.8, 1.5), 22), ((1.0, 1.35, 0.95), 14), ((1.7, 0.7, 1.2), 18)))]
    big = [stone(890 + k, size, cuts=22, rough=0.06) for k, size in enumerate(((5.2, 3.6, 4.2), (4.0, 5.2, 3.6)))]
    for k, (x, z, which, yaw, scale) in enumerate(((36, -34, 0, 20, 1.0), (43, -29, 1, 80, 0.8), (-46, -30, 1, 10, 1.1), (-39, -38, 0, 130, 0.7), (58, 26, 0, 200, 1.2), (-22, 48, 1, 50, 0.8))):
        p.thing(f"Big rock {k}", big[which], on(x, z, 0.9 * scale, yaw, 6, -5, scale), kind=f"Big rock kind {which}")
    for k in range(70):
        r, t = 6 + 84 * math.sqrt(random.random()), random.uniform(0, 2 * math.pi)
        x, z = r * math.cos(t), r * math.sin(t)
        scale = random.choice([0.18, 0.3, 0.45, 0.8, 1.2], p=[0.3, 0.3, 0.2, 0.12, 0.08])
        if abs(x) < 7 and -30 < z < 14 and scale > 0.3:         # The way to the front stays free
            continue
        which = int(random.integers(4))
        p.thing(f"Rock {k}", kinds[which], on(x, z, 0.30 * scale, random.uniform(0, 360), random.uniform(-15, 15), random.uniform(-15, 15), scale), kind=f"Rock kind {which}")
    p.thing("Tree", tree(903, 7.5), on(-17.5, -12.0, 0.05, 40, 0, -6))
    p.thing("Tree beyond", tree(904, 6.5), on(34.0, -46.0, 0.05, 0, 0, 5))


def grass(p, random):
    kinds = [tufts(910), tufts(911), tufts(912, count=60, tall=1.45), tufts(913, count=100, tall=0.75)]
    step = 3.2
    for i in range(-18, 19):
        for j in range(-18, 19):
            x, z = (i + random.uniform(-0.4, 0.4)) * step, (j + random.uniform(-0.4, 0.4)) * step
            r = math.hypot(x, z)
            much = 0.72 + 0.35 * float(waves(x, z, 50, 26)) - 0.45 * smooth(r, 34, 60)
            if r > 58 or random.random() > much:
                continue
            which = int(random.integers(4))
            normal = facing(np.array(x), np.array(z), 1.2)
            tilt, roll = math.degrees(math.asin(np.clip(normal[2], -1, 1))), -math.degrees(math.asin(np.clip(normal[0], -1, 1)))
            m = on(x, z) @ place(tilt=tilt, roll=roll) @ place(yaw=random.uniform(0, 360))
            p.thing(f"Soft tuft {i} {j}", kinds[which], m, kind=f"Soft tufts {which}")


# --- Far away ---------------------------------------------------------------------------------------------------------------------

def tower():
    """Its foot is at the origin"""
    shape = Shape(950)
    far, dark = "Far stone", "Far dark"
    y = -90.0
    for half, high in ((46, 200), (39, 34), (34, 52), (28, 14), (24, 38)):
        shape.box(far, (-half, y, -half * 0.8), (half, y + high, half * 0.8), bevel=1.2)
        for sx in (-1, 1):                                        # Pillars at the corners
            for sz in (-1, 1):
                x, z = sx * half, sz * half * 0.8
                shape.box(far, (x - 6, y, z - 6), (x + 6, y + high + 7, z + 6), bevel=0.8)
        for k in (-0.5, 0, 0.5):                                  # Tall dark windows
            low = max(y + 0.14 * high, 6)
            for sz in (-1, 1):
                shape.box(dark, (k * half - 2.4, low, sz * (half * 0.8 + 0.2)), (k * half + 2.4, y + 0.86 * high, sz * (half * 0.8 - 1)), skip="-x+x-y+y")
            shape.box(dark, (-half - 0.2, low, k * half * 0.75 - 2.2), (-half + 1, y + 0.86 * high, k * half * 0.75 + 2.2), skip="-z+z-y+y+x")
        shape.box(far, (-half - 3, y + high - 3.5, -half * 0.8 - 3), (half + 3, y + high, half * 0.8 + 3), bevel=1.0)
        y += high
    for k, (x, high) in enumerate(((-17, 30), (-6, 18), (6, 25), (17, 9))):   # The crown is broken
        shape.box(far, (x - 4.5, y, -16), (x + 4.5, y + high, 16), bevel=1.0)
    return shape


def span(long=62.0, wide=7.0):
    """One arch of the bridge, from x = 0 to x = long. The road is at y = 0"""
    shape = Shape(951)
    thick, pier, deep = 5.0, 5.0, 190.0
    t = np.linspace(0, math.pi, 17)
    r = long / 2 - pier
    arch = [(long / 2 + r * math.cos(a), -thick - r * 1.05 + r * 1.05 * math.sin(a)) for a in t]
    outline = [(0, 0), (0, -deep), (pier, -deep)] + arch[::-1] + [(long - pier, -deep), (long, -deep), (long, 0)]
    for side in (1, -1):
        points = [vec(x, y, side * wide) for x, y in outline]
        shape.tile("Far stone", points if side > 0 else points[::-1], Z * side)
    under = [(pier, -deep)] + arch[::-1] + [(long - pier, -deep)]
    shape.sheet("Far stone", np.array([[(x, y, -wide), (x, y, wide)] for x, y in under])[:, ::-1])
    shape.quad("Far stone", (0, 0, wide), (long, 0, 0), (0, 0, -2 * wide))
    for side in (-1, 1):
        shape.box("Far stone", (0, 0, side * wide - 0.6), (long, 2.4, side * wide + 0.6), skip="-y-x+x")
    shape.box("Far stone", (-pier - 0.8, -deep, -wide - 2.0), (pier + 0.8, -thick - r * 0.75, wide + 2.0), skip="-y", bevel=0.6)
    return shape


def beyond(p):
    x, z = TOWER
    p.thing("Soft | Tower", tower(), place((x, 0, z), 12))
    piece = span()
    for k in range(24):
        at = x - 44 - 62.0 * (k + 1)
        if k == 15:                                               # Here it has fallen down
            continue
        p.thing(f"Soft | Bridge {k}", piece, place((at, DECK, z + 14)), kind="Soft | Span")


def build():
    p = Place("Plain")
    materials(p)
    SCALES.update({name: (wide, high) for name, (_, wide, high, _) in p.materials.items()})
    random = np.random.default_rng(5)
    land(p)
    spots(p, random)
    ruins(p, random)
    rocks(p, random)
    grass(p, random)
    beyond(p)
    return p
