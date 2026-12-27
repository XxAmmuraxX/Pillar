"""A narrow hallway that turns a corner, with one lamp that swings: python Make.py Hallway

In the style of the hallway in P.T., but with our own plan, things and pictures. The first part goes from the start (0, 0) along -Z,
the second one from the corner along +X. In its middle is a high entrance hall with the front door. The bathroom lies inside the corner."""

import math

import numpy as np

from Kit import ARCHITRAVE, Hole, Place, Room, Shape, Things, X, Y, Z, casing, cove, lining, place, rail, skirting, turn, unit, vec

HALF, HIGH = 0.875, 2.62                      # Half the width of the hallway, and its height
CORNER = -9.75                                # Its far wall (Z)
NEAR = CORNER + 2 * HALF                      # The near wall of the second part
END = 12.4                                    # Where the second part ends (X)
HALL = (4.0, 7.6, -13.0, 5.1)                 # The entrance hall: from and to (X), its far wall (Z), and how high it is
GALLERY = 2.92                                # The floor above
DOOR_W, DOOR_H = 0.92, 2.06
WALL = 0.16


def materials(p):
    p.material("Parquet", "parquet", 2.52)
    p.material("Paper", "damask", 1.15)
    p.material("Paint", "old_paint", 1.4)
    p.material("Dark paint", "old_paint", 1.0, color=(0.34, 0.30, 0.26, 1))
    p.material("Plaster", "plain_plaster", 2.0)
    p.material("Bath plaster", "plain_plaster", 2.0, color=(0.80, 0.86, 0.80, 1))
    p.material("Door wood", "dark_wood", 0.75, 1.5, color=(1.0, 0.92, 0.84, 1))
    p.material("Dark wood", "dark_wood", 0.75, 1.5)
    p.material("Runner", "carpet", 1.7, color=(0.66, 0.56, 0.54, 1))
    p.material("Floor tiles", "checkers", 1.2)
    p.material("Wall tiles", "tiles", 0.9)
    p.material("Mirror", "old_mirror", 1.0, extras=dict(metallic=1.0))
    p.material("Mirror dust", "mirror_dust", 1.0, roughness=1.0, blend=True)
    p.material("Radiator", None, color=(0.70, 0.68, 0.62, 1), roughness=0.42)
    p.material("Photographs", "photographs", 1.0, roughness=0.5)
    p.material("Clear glass", None, color=(0.80, 0.86, 0.86, 0.10), roughness=0.05, blend=True, extras=dict(glassy=0.9))
    p.material("Night glass", None, color=(0.30, 0.38, 0.48, 0.80), roughness=0.22, blend=True, two_sided=True, extras=dict(glassy=0.35))
    p.material("Window glass", None, color=(0.20, 0.22, 0.16, 0.72), roughness=0.06, blend=True, extras=dict(glassy=0.6))          # The water in the bathtub
    p.material("Bulb", None, color=(0, 0, 0, 1), glow=(1.0, 0.80, 0.52), glow_strength=9.0)
    p.material("Dome", None, color=(0.86, 0.80, 0.68, 1), roughness=0.35, glow=(1.0, 0.76, 0.48), glow_strength=1.6)
    p.material("Cold dome", None, color=(0.80, 0.86, 0.84, 1), roughness=0.35, glow=(0.78, 0.95, 0.90), glow_strength=2.0)
    p.material("Digits", None, color=(0.02, 0, 0, 1), glow=(1.0, 0.10, 0.04), glow_strength=4.0)
    p.material("Dial", None, color=(0.05, 0.04, 0.02, 1), glow=(1.0, 0.62, 0.24), glow_strength=1.5)
    p.material("Night", None, color=(0, 0, 0, 1), roughness=1.0, glow=(0.10, 0.16, 0.26), glow_strength=0.5)
    p.material("Pages", None, color=(0.80, 0.76, 0.66, 1), roughness=0.9, two_sided=True)
    p.material("Label", None, color=(0.76, 0.70, 0.56, 1), roughness=0.8)
    p.material("Brown glass", None, color=(0.20, 0.10, 0.04, 1), roughness=0.08, extras=dict(translucency=1.0, translucencyColor=[0.9, 0.45, 0.12], thinness=0.6, translucencyDepth=0.01))


# --- Things ------------------------------------------------------------------------------------------------------------

def radiator(columns=11, height=0.62):
    """Cast iron, on small feet. Its back is at z = 0"""
    shape = Shape(201)
    step = 0.062
    for i in range(columns):
        x = (i - (columns - 1) / 2) * step
        for z in (0.050, 0.105):
            path = [(x, y, z) for y in (0.12, 0.16, height - 0.04, height)]
            shape.tube("Radiator", path, [0.017, 0.023, 0.023, 0.017], sides=8)
        for y in (0.135, height - 0.02):
            shape.ball("Radiator", (x, y, 0.078), 0.030, 10, 6, squash=(0.95, 0.9, 1.75))
        if i in (0, columns - 1):
            for z in (0.045, 0.110):
                shape.tube("Radiator", [(x, 0.0, z), (x, 0.12, z)], [0.014, 0.022], sides=8)
    side = (columns / 2 + 0.2) * step
    shape.tube("Radiator", [(-side - 0.05, 0.0, 0.078), (-side - 0.05, 0.10, 0.078), (-side, 0.135, 0.078), (-side + 0.1, 0.135, 0.078)], 0.011, sides=8)
    shape.lathe("Brass", [(0.0, 0.0), (0.018, 0.0), (0.021, 0.02), (0.018, 0.045), (0.0, 0.05)], (-side - 0.05, 0.10, 0.10), Z, sides=10)
    return shape


def dome(material="Dome"):
    """A lamp of milky glass below the ceiling. Its origin is at the ceiling."""
    shape = Shape(202)
    shape.lathe("Brass", [(0.150, -0.026), (0.158, -0.018), (0.158, 0.0)], sides=28)
    t = np.linspace(0.0, math.pi / 2, 9)
    shape.lathe(material, [(0.145 * math.sin(a), -0.024 - 0.085 * math.cos(a)) for a in t], sides=28, smooth=80)
    shape.lathe("Brass", [(0.0, -0.130), (0.009, -0.124), (0.009, -0.108)], sides=10)
    return shape


def swinging_lamp(drop):
    """A chain and an enamel shade. Its origin is where it hangs, and the light is `drop` below that."""
    shape = Shape(203)
    shape.lathe("Brass", [(0.0, -0.045), (0.030, -0.042), (0.062, -0.012), (0.066, 0.0)], sides=16)
    links = int((drop - 0.23) / 0.026)
    for i in range(links):
        y = -0.05 - i * 0.026
        a = np.linspace(0, 2 * math.pi, 9)[:-1]
        across = X if i % 2 else Z
        shape.tube("Brass", [across * 0.0085 * math.cos(t) + Y * (y - 0.013 + 0.0175 * math.sin(t)) for t in a], 0.0022, sides=4, closed=True)
    wire = [(0.012 * math.sin(i * 1.9), -0.03 - (drop - 0.15) * i / 24, 0.012 * math.cos(i * 1.9)) for i in range(25)]
    shape.tube("Black", wire, 0.0028, sides=5, caps=False)
    top = -drop
    shape.lathe("Brass", [(0.024, top + 0.075), (0.028, top + 0.10), (0.028, top + 0.15), (0.012, top + 0.175), (0.0, top + 0.18)], sides=14)
    shape.lathe("Dark paint", [(0.215, top - 0.045), (0.205, top - 0.020), (0.150, top + 0.030), (0.070, top + 0.070), (0.030, top + 0.105)], sides=32, smooth=75)
    shape.lathe("Radiator", [(0.028, top + 0.101), (0.068, top + 0.066), (0.147, top + 0.026), (0.202, top - 0.022), (0.215, top - 0.045)], sides=32, smooth=75)
    shape.ball("Bulb", (0, top + 0.012, 0), 0.034, 14, 10, squash=(1, 1.25, 1))
    return shape


DIGITS = ["abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg"]


def clock_radio(shape, at, yaw, time="2358"):
    piece = Shape(204)
    piece.box("Dark wood", (-0.150, 0.004, -0.075), (0.150, 0.092, 0.075), grain=0, bevel=0.006)
    piece.box("Black", (-0.140, 0.014, 0.070), (0.140, 0.082, 0.078), bevel=0.003)
    for i, digit in enumerate(time):
        x = -0.108 + i * 0.030 + (0.012 if i > 1 else 0.0)
        w, h, t = 0.017, 0.034, 0.0038
        low = 0.031
        segments = dict(a=((0, h), (w, h)), b=((w, h / 2), (w, h)), c=((w, 0), (w, h / 2)), d=((0, 0), (w, 0)), e=((0, 0), (0, h / 2)), f=((0, h / 2), (0, h)), g=((0, h / 2), (w, h / 2)))
        for name in DIGITS[int(digit)]:
            (x0, y0), (x1, y1) = segments[name]
            piece.quad("Digits", (x + x0 - t / 2, low + y0 - t / 2, 0.0785), (x1 - x0 + t, 0, 0), (0, y1 - y0 + t, 0))
    for y in (0.040, 0.054):
        piece.quad("Digits", (-0.108 + 0.0535, y, 0.0785), (0.004, 0, 0), (0, 0.004, 0))
    piece.quad("Dial", (0.036, 0.056, 0.0785), (0.092, 0, 0), (0, 0.012, 0))
    piece.quad("Digits", (0.081, 0.054, 0.0788), (0.0015, 0, 0), (0, 0.016, 0))
    for k in range(7):
        piece.box("Iron", (0.036, 0.024 + k * 0.004, 0.078), (0.128, 0.0255 + k * 0.004, 0.0800), skip="-z")
    piece.tube("Iron", [(0.13, 0.092, -0.06), (0.16, 0.30, -0.075), (0.18, 0.52, -0.08)], [0.0028, 0.002, 0.0012], sides=5)
    shape.put(piece, place(at, yaw))


def bottle(shape, at, tall=0.24, thick=0.033, material="Brown glass", lying=None):
    piece = Shape(205)
    t = thick
    piece.lathe(material, [(0.0, 0.004), (t * 0.92, 0.0), (t, 0.008), (t, tall * 0.60), (t * 0.80, tall * 0.70), (t * 0.40, tall * 0.80), (t * 0.38, tall * 0.96), (t * 0.46, tall * 0.965), (t * 0.46, tall), (0.0, tall)], sides=16, smooth=50)
    piece.lathe("Label", [(t * 1.012, tall * 0.18), (t * 1.012, tall * 0.50)], sides=16)
    shape.put(piece, place(at) if lying is None else place(vec(at) + Y * thick, lying) @ place(tilt=90))


def crumpled(shape, at, size, seed, material="Pages"):
    """A ball of paper"""
    random = np.random.default_rng(seed)
    points = unit(random.normal(size=(26, 3))) * (size * random.uniform(0.62, 1.0, (26, 1)))
    from scipy.spatial import ConvexHull
    for a, b, c in points[ConvexHull(points).simplices]:
        normal = unit(np.cross(b - a, c - a))
        corners = (a, b, c) if normal @ (a + b + c) > 0 else (a, c, b)
        normal = normal if normal @ (a + b + c) > 0 else -normal
        shape.add(material, np.array(corners) + vec(at) + Y * size * 0.7, [normal] * 3, [(0, 0), (1, 0), (0, 1)], [(0, 1, 2)])


def loose_page(shape, at, yaw, wide=0.20, high=0.28, seed=0):
    t = np.linspace(-1, 1, 5)
    a, b = np.meshgrid(t, t)
    phase = seed * 1.3
    lift = 0.003 + 0.010 * np.clip(np.abs(a) + np.abs(b) - 0.9, 0, 2) ** 2 * (0.5 + 0.5 * np.sin(phase + a * 1.4 + b))
    points = np.stack([a * wide / 2, lift, -b * high / 2], -1)
    shape.sheet("Pages", points @ turn(yaw).T + vec(at))


def old_glass(shape, width, height, z, edge=0.024, slope=0.10, seed=1, flip=False):
    """A mirror around the origin, with a ground edge that leans outwards. Old glass isn't quite flat: everything in it bends a little when
    one walks past, and that is how one knows that it is a mirror. z: of its outer border"""
    w, h = width / 2, height / 2
    top = z + edge * slope
    random = np.random.default_rng(seed)
    waves = [(random.uniform(0, math.tau), math.tau / random.uniform(0.28, 0.80), random.uniform(0, math.tau), random.uniform(0.0014, 0.0030)) for _ in range(6)]
    def add(points, normals, triangles):
        points = np.asarray(points, float)
        uv = points[:, :2] / (width, height) + 0.5
        if flip:
            uv[:, 0] = 1.0 - uv[:, 0]
        shape.add("Mirror", points, unit(np.asarray(normals, float)), uv, triangles)
    columns, rows = max(round(width / 0.07), 4), max(round(height / 0.07), 4)
    x, y = np.meshgrid(np.linspace(-w + edge, w - edge, columns + 1), np.linspace(-h + edge, h - edge, rows + 1))
    lean = np.zeros((*x.shape, 2))
    for turned, often, start, strong in waves:
        lean += (np.cos((x * math.cos(turned) + y * math.sin(turned)) * often + start) * strong)[..., None] * (math.cos(turned), math.sin(turned))
    a = (np.arange(rows)[:, None] * (columns + 1) + np.arange(columns)).ravel()
    add(np.stack([x, y, np.full_like(x, top)], -1).reshape(-1, 3), np.concatenate([lean, np.ones((*x.shape, 1))], -1).reshape(-1, 3),
        np.concatenate([np.stack([a, a + 1, a + columns + 2], 1), np.stack([a, a + columns + 2, a + columns + 1], 1)]))
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    for (ax, ay), (bx, by) in zip(corners, corners[1:] + corners[:1]):
        out = vec((ax + bx) / 2 * slope, (ay + by) / 2 * slope, 1.0)
        add([(ax * w, ay * h, z), (bx * w, by * h, z), (bx * (w - edge), by * (h - edge), top), (ax * (w - edge), ay * (h - edge), top)], [out] * 4, [(0, 1, 2), (0, 2, 3)])
    shape.quad("Mirror dust", (-w, -h, top + 0.0012), (width, 0, 0), (0, height, 0), whole=(1, 0, -1, 1) if flip else (0, 0, 1, 1))


def tall_mirror(width=0.62, height=1.15):
    """In a deep gilt frame. Its back is at z = 0"""
    shape = Shape(205)
    w, h = width / 2, height / 2
    old_glass(shape, width, height, 0.010)
    profile = [(-0.078, 0.0), (-0.078, 0.020), (-0.070, 0.029), (-0.060, 0.029), (-0.052, 0.022), (-0.042, 0.036), (-0.030, 0.046), (-0.018, 0.045), (-0.010, 0.036), (-0.007, 0.030), (0.0, 0.030), (0.0, 0.006)]
    shape.sweep("Gold frame", profile, [(-w, -h, 0), (-w, h, 0), (w, h, 0), (w, -h, 0)], Z, closed=True)
    shape.box("Dark wood", (-w - 0.074, -h - 0.074, -0.004), (w + 0.074, h + 0.074, 0.004), grain=1)
    return shape


def bath_mirror():
    shape = Shape(206)
    shape.box("Steel", (-0.24, -0.29, 0.0), (0.24, 0.29, 0.007), skip="-z")
    old_glass(shape, 0.48, 0.58, 0.007, edge=0.018, seed=2, flip=True)
    for x, y in ((-0.2, 0.29), (0.2, 0.29), (-0.2, -0.29), (0.2, -0.29)):
        shape.box("Steel", (x - 0.014, y - 0.012, 0.0), (x + 0.014, y + 0.012, 0.018), skip="-z", bevel=0.003)
    return shape


def door_leaf_with_glass(width, height):
    """The front door: two fields of milky glass above, wood below. Its origin is at the hinge."""
    shape = Shape(207)
    wood = "Door wood"
    back, front, rim = -0.045, 0.0, 0.12
    rows, columns = [(0.22, 0.86), (1.00, height - 0.13)], [(rim, (width - 0.09) / 2), ((width + 0.09) / 2, width - rim)]
    holes = [(x0, x1, y0, y1) for x0, x1 in columns for y0, y1 in rows]
    for facing, z in ((Z, front), (-Z, back)):
        shape.wall(wood, facing, z, (0, 0), (width, height), holes)
        for x0, x1, y0, y1 in holes:
            corner = vec(x0 if facing is Z else x1, y0, z)
            right = X * (x1 - x0) * (1 if facing is Z else -1)
            if y0 < 0.9:
                shape.panel(wood, corner, right, Y * (y1 - y0), deep=0.014, border=0.024, raised=0.034)
            else:
                shape.sweep(wood, [(0.0, 0.0), (0.012, -0.004), (0.018, -0.016)], [corner, corner + Y * (y1 - y0), corner + right + Y * (y1 - y0), corner + right], facing, closed=True)
    for x0, x1, y0, y1 in holes:
        if y0 > 0.9:
            shape.quad("Night glass", (x0, y0, -0.022), (x1 - x0, 0, 0), (0, y1 - y0, 0))
    shape.box(wood, (0, 0, back), (width, height, front), grain=1, skip="-z+z")
    for z, way in ((front, Z), (back, -Z)):
        shape.box("Brass", (width - 0.085, 0.90, z), (width - 0.035, 1.10, z + 0.004 * way[2]), skip="-z" if way is Z else "+z")
        Things.knob(shape, (width - 0.060, 1.02, z + 0.004 * way[2]), way)
    shape.box("Brass", (width / 2 - 0.13, 0.92, front), (width / 2 + 0.13, 0.965, front + 0.004), skip="-z", bevel=0.002)
    shape.tube("Brass", [(width - 0.16 - 0.03 * k, 1.42 - 0.018 * math.sin(k * math.pi / 4), front + 0.012) for k in range(5)], 0.0035, sides=5)       # The chain
    return shape


def coat_hooks(width=0.9):
    shape = Shape(208)
    shape.box("Dark wood", (-width / 2, -0.05, 0), (width / 2, 0.05, 0.018), grain=0, bevel=0.005, skip="-z")
    for i in range(5):
        x = (i - 2) * width / 5.4
        shape.tube("Brass", [(x, 0.0, 0.018), (x, -0.012, 0.055), (x, 0.012, 0.075), (x, 0.035, 0.074)], [0.006, 0.005, 0.005, 0.007], sides=7)
    Things.garment(shape, "Dark cloth", (-width / 2.7, 0.0, 0.10), 0.20, 1.00, seed=4)
    Things.garment(shape, "Brown cloth", (width / 5.4, 0.0, 0.10), 0.21, 1.10, seed=9)
    return shape


def balustrade(p, a, b, floor):
    """At the edge of the gallery"""
    shape = p.shape("Balustrade")
    a, b = vec(a), vec(b)
    length = np.linalg.norm(b - a)
    way = (b - a) / length
    count = int(length / 0.115)
    for i in range(1, count):
        Things.baluster(shape, tuple(a + way * length * i / count + Y * floor), 0.84, "Dark wood")
    shape.beam("Dark wood", a + Y * (floor + 0.88), b + Y * (floor + 0.88), 0.075, 0.05, bevel=0.012)
    shape.beam("Dark wood", a + Y * (floor + 0.02), b + Y * (floor + 0.02), 0.10, 0.04, bevel=0.006)
    for end in (a, b):
        Things.newel(shape, tuple(end + Y * floor), 1.02, "Dark wood")


# --- Rooms --------------------------------------------------------------------------------------------------------------

def finish(p, name, room, ceiling="Plaster", low=0.94):
    """Paper above, painted boards with fields below"""
    shape = p.shape(name)
    room.paper(shape, "Paper", low=room.floor + low - 0.02, start=room.floor + low)
    room.paper(shape, "Paint", high=room.floor + low, thick=0.002)
    room.panels(shape, "Paint", room.floor + 0.15, room.floor + low - 0.03)
    room.mould(shape, "Paint", [(0.0, low + 0.02), (0.026, low + 0.018), (0.034, low + 0.006), (0.030, low - 0.010), (0.020, low - 0.022), (0.018, low - 0.034), (0.0, low - 0.034)])
    room.mould(shape, "Paint", skirting(0.165, 0.026))
    if ceiling:
        room.mould(shape, "Paint", cove(0.085), down=True)
        room.ground(shape, ceiling, up=False)
    return shape


def door(p, room, hole, name, angle, hinge="left", leaf="Panel", inward=False, wood="Door wood", other=None):
    """A door in the wall of a room: the boards around it, the lining, and the leaf that turns. angle: how far it is open, away from the room or into it"""
    shape = p.shape("Doors")
    casing(shape, "Paint", room, hole, ARCHITRAVE)
    lining(shape, "Paint", room, hole, WALL)
    if other:
        casing(shape, "Paint", other[0], other[1], ARCHITRAVE)
    wall = room.on((hole.at[0], hole.at[2]))
    width = hole.width - 0.012
    left = hinge == "left"
    # From inside, the leaf opens towards +Z of the wall. To open away from the room it is turned by half a circle.
    piece = door_leaf_with_glass(width, hole.top - 0.012) if leaf == "Glass" else Things.door_leaf(leaf, width, hole.top, 1)
    x = -hole.width / 2 + 0.006 if left else hole.width / 2 - 0.006
    if inward:
        where = wall @ place((x, hole.bottom + 0.005, -0.004)) @ place(yaw=-angle if left else angle) @ (np.eye(4) if left else np.diag([-1.0, 1, 1, 1]))
    else:
        where = wall @ place((x, hole.bottom + 0.005, -WALL + 0.004)) @ place(yaw=angle if left else -angle) @ np.diag([1.0 if left else -1.0, 1, -1, 1])
    turned = Shape(300)
    turned.put(piece, where, swap={"Dark wood": wood})
    p.shape(f"Door | {name}").put(turned)


def build():
    p = Place("Hallway")
    materials(p)

    # The hallway goes around the corner. Holes: at, width, bottom, height
    start = Hole((0.0, 0.0), DOOR_W, 0.0, DOOR_H)
    bath = Hole((2.55, NEAR), 0.80, 0.0, DOOR_H)
    end = Hole((END, CORNER + HALF), DOOR_W, 0.0, DOOR_H)
    hall_low, hall_high, hall_far, hall_top = HALL
    # Seen from inside, the walls run from left to right: around the outside of the corner first
    hallway = Room([(-HALF, 0.0), (-HALF, CORNER), (hall_low, CORNER), (hall_high, CORNER), (END, CORNER), (END, NEAR), (HALF, NEAR), (HALF, 0.0)], 0.0, HIGH, [start, bath, end])
    hallway.open.add(2)                                           # Here it opens into the entrance hall
    shape = finish(p, "Hallway", hallway, ceiling=None)
    hallway.mould(shape, "Paint", cove(0.085), down=True)
    hallway.ground(shape, "Plaster", up=False)
    hallway.ground(p.shape("Floor"), "Parquet", turned=45.0)

    # The entrance hall, two floors high
    front = Hole(((hall_low + hall_high) / 2 + 0.45, hall_far), 1.02, 0.0, 2.16)
    side = Hole(((hall_low + hall_high) / 2 - 0.85, hall_far), 0.50, 0.95, 1.21)
    above = Hole(((hall_low + hall_high) / 2, hall_far), 1.10, 3.30, 1.20)
    hall = Room([(hall_low, CORNER), (hall_low, hall_far), (hall_high, hall_far), (hall_high, CORNER)], 0.0, hall_top, [front, side, above])
    hall.open.add(3)
    shape = finish(p, "Entrance hall", hall)
    hall.ground(p.shape("Floor"), "Parquet", turned=45.0)
    for hole in (side, above):
        casing(shape, "Paint", hall, hole, ARCHITRAVE, sill=True)
        lining(shape, "Paint", hall, hole, WALL, sill=True)
        where = hall.on((hole.at[0], hole.at[2]), lift=-0.09)
        w, h = hole.width, hole.top - hole.bottom
        pane = Shape(301)
        pane.quad("Night glass", (-w / 2, hole.bottom, 0), (w, 0, 0), (0, h, 0))
        for x in ([0.0] if w > 0.8 else []):
            pane.box("Paint", (x - 0.014, hole.bottom, -0.012), (x + 0.014, hole.top, 0.016), grain=1, skip="-y+y")
        for k in range(1, 3):
            y = hole.bottom + h * k / 3
            pane.box("Paint", (-w / 2, y - 0.012, -0.010), (w / 2, y + 0.012, 0.014), grain=0, skip="-x+x")
        shape.put(pane, where)
        sill = Shape(302)
        sill.box("Paint", (-w / 2 - 0.13, hole.bottom - 0.03, -0.09), (w / 2 + 0.13, hole.bottom, 0.055), grain=0, bevel=0.006)
        shape.put(sill, hall.on((hole.at[0], hole.at[2])))
    # What one sees through the milky glass: a street lamp somewhere
    outside = p.shape("Soft | Outside")
    outside.quad("Night", (hall_low - 1.0, -0.2, hall_far - 1.4), (hall_high - hall_low + 2.0, 0, 0), (0, hall_top, 0))
    # Above the hallway is a gallery, whose edge one sees from below
    gallery = p.shape("Gallery")
    x0, x1 = hall_low, hall_high
    gallery.box("Paint", (x0, HIGH, CORNER - 0.03), (x1, GALLERY, CORNER + 0.10), grain=0, skip="+z")
    gallery.level("Parquet", GALLERY, (x0 - 0.02, CORNER), (x1 + 0.02, NEAR + 0.02))
    upper = Room([(x0, CORNER), (x1, CORNER), (x1, NEAR), (x0, NEAR)], GALLERY, hall_top, [Hole(((x0 + x1) / 2 + 0.6, NEAR), DOOR_W, GALLERY, DOOR_H)])
    upper.open.add(0)
    finish(p, "Upper floor", upper)
    dark = Hole(((x0 + x1) / 2 + 0.6, NEAR), DOOR_W, GALLERY, DOOR_H)
    casing(p.shape("Upper floor"), "Paint", upper, dark, ARCHITRAVE)
    p.shape("Upper floor").quad("Black", (dark.at[0] - 0.6, GALLERY - 0.05, NEAR + 0.12), (0, 2.3, 0), (1.2, 0, 0))
    balustrade(p, (x0 + 0.04, 0, CORNER + 0.02), (x1 - 0.04, 0, CORNER + 0.02), GALLERY)

    # The bathroom, inside the corner
    b0, b1, bz = HALF + 0.32, 3.75, -5.35
    bath_in = Hole((2.55, NEAR + WALL), 0.80, 0.0, DOOR_H)
    room = Room([(b0, bz), (b0, NEAR + WALL), (b1, NEAR + WALL), (b1, bz)], 0.0, 2.45, [bath_in])
    shape = p.shape("Bathroom")
    room.paper(shape, "Bath plaster", low=1.40)
    room.paper(shape, "Wall tiles", high=1.42, thick=0.010)
    room.mould(shape, "Wall tiles", [(0.0, 1.45), (0.014, 1.45), (0.022, 1.44), (0.022, 1.41), (0.010, 1.40)], height=0.0)
    room.ground(shape, "Floor tiles", height=0.004)
    room.ground(shape, "Bath plaster", up=False)
    door(p, hallway, start, "Start", 0.0)
    door(p, hallway, end, "End", 0.0, hinge="right")
    door(p, hallway, bath, "Bathroom", 62.0, hinge="right", other=(room, bath_in))
    door(p, hall, front, "Front", 0.0, leaf="Glass", inward=True)
    p.shape("Doors").box("Dark wood", (2.55 - 0.40, -0.02, NEAR), (2.55 + 0.40, 0.010, NEAR + WALL), grain=0)

    furnish(p, hallway, hall, room)
    lamps(p, hallway, hall, room)
    return p


def furnish(p, hallway, hall, bathroom):
    photo = Things.picture_frame
    from HousePictures import PHOTOS

    def picture(room, at, y, kind, w, h, roll=0.0, gold=True, crack=False):
        name = f"Picture {kind} {w} {gold}"
        shape = photo(w, h, kind, PHOTOS, border=0.034, gold=gold)
        if crack is not None:
            shape.quad("Clear glass", (-w / 2, -h / 2, 0.0125), (w, 0, 0), (0, h, 0))
        p.thing(f"Soft | {name} {len(p.nodes)}", shape, room.on(at, y, 0.0, roll=roll), kind=name)

    # Along the first part, on both sides
    for z, y, kind, w, h, roll, gold in ((-1.35, 1.62, "house", 0.34, 0.26, 0.6, False), (-2.45, 1.66, "family", 0.30, 0.38, -0.8, True), (-3.05, 1.52, "child", 0.17, 0.24, 1.6, False),
                                         (-5.05, 1.64, "couple", 0.32, 0.42, 0.4, True), (-5.75, 1.58, "sea", 0.26, 0.15, -1.4, False), (-7.30, 1.63, "mother", 0.40, 0.30, 0.7, True)):
        picture(hallway, (-HALF, z), y, kind, w, h, roll, gold)
    for z, y, kind, w, h, roll, gold in ((-1.9, 1.64, "couple", 0.24, 0.31, -0.5, False), (-4.2, 1.60, "sea", 0.36, 0.19, 0.9, True), (-6.6, 1.65, "family", 0.27, 0.34, -5.5, False)):
        picture(hallway, (HALF, z), y, kind, w, h, roll, gold)
    for x, y, kind, w, h, roll, gold in ((1.35, 1.63, "house", 0.42, 0.32, -0.6, True), (2.30, 1.60, "child", 0.20, 0.29, 0.9, False), (2.85, 1.66, "couple", 0.23, 0.30, -0.4, True), (9.0, 1.62, "mother", 0.46, 0.34, 1.0, True), (10.6, 1.60, "sea", 0.30, 0.16, 0.3, False)):
        picture(hallway, (x, CORNER), y, kind, w, h, roll, gold)
    for x, y, kind, w, h, roll, gold in ((4.4, 1.62, "family", 0.33, 0.42, 0.5, True), (8.3, 1.64, "house", 0.30, 0.23, -0.9, False), (9.7, 1.58, "child", 0.19, 0.27, 2.2, True)):
        picture(hallway, (x, NEAR), y, kind, w, h, roll, gold)

    # In the corner: a small table with what somebody left there
    table = p.shape("Corner table")
    table.put(Things.console(0.98, 0.78, 0.32), hallway.on((-0.02, CORNER), 0.0, 0.03))
    top, z = 0.78, CORNER + 0.17
    clock_radio(table, (-0.27, top, z - 0.03), 14)
    Things.telephone(table, (0.27, top, z), -12)
    small = photo(0.10, 0.14, "couple", PHOTOS, border=0.016, gold=True)
    table.put(small, place((0.02, top + 0.090, z - 0.06), 6, -14))
    small = photo(0.085, 0.115, "child", PHOTOS, border=0.014, gold=False)
    table.put(small, place((0.11, top + 0.074, z + 0.03), -16, -14))
    bottle(table, (-0.42, top, z - 0.05), 0.21, 0.030)
    for k in range(3):
        Things.jar(table, (0.41 - k * 0.05, top, z - 0.08 + 0.035 * (k % 2)), 0.017, 0.055, "Brown glass", "China")
    loose_page(table, (-0.06, top, z + 0.07), 18, 0.13, 0.19, 1)

    # On the floor
    waste = p.shape("Soft | Rubbish")
    for x, z, lying, tall in ((-0.62, -8.35, 40, 0.24), (-0.70, -8.20, None, 0.24), (0.74, -3.05, 115, 0.22), (8.75, -9.52, 12, 0.24), (8.95, -9.60, None, 0.21), (3.72, -8.18, 75, 0.24)):
        bottle(waste, (x, 0.0, z), tall, 0.033, "Brown glass" if tall > 0.23 else "Bottle glass", lying)
    for i, (x, z, size) in enumerate(((-0.48, -8.62, 0.038), (0.55, -2.70, 0.032), (0.68, -6.1, 0.040), (8.42, -9.45, 0.036), (3.45, -9.30, 0.030), (10.9, -8.35, 0.038), (-0.66, -4.6, 0.033))):
        crumpled(waste, (x, 0.0, z), size, i)
    for i, (x, z, yaw) in enumerate(((-0.35, -8.25, 30), (0.42, -5.35, -20), (0.60, -5.62, 64), (5.0, -10.4, 12), (5.9, -9.9, -40), (9.6, -8.55, 75), (6.2, -12.3, 20), (6.05, -12.45, -8))):
        loose_page(waste, (x, 0.0, z), yaw, seed=i)
    waste.put(Things.carton(0.46, 0.30, 0.34, 2), place((8.45, 0, NEAR - 0.24), 6))
    waste.put(Things.carton(0.36, 0.24, 0.30, 5), place((8.49, 0.30, NEAR - 0.23), -11))

    # Along the walls
    p.thing("Radiator", radiator(), hallway.on((-HALF, -3.95), 0.0, 0.035))
    p.thing("Radiator in the hall", radiator(), hall.on((HALL[0], -11.6), 0.0, 0.035), kind="Radiator")
    p.thing("Sideboard", Things.sideboard(1.10, 0.86, 0.34), hallway.on((10.3, NEAR), 0.0, 0.03))
    on_it = p.shape("On the sideboard")
    base = hallway.on((10.3, NEAR), 0.86, 0.03)
    piece = Shape(210)
    Things.books(piece, (-0.40, 0.0, 0.10), 0.30, seed=6)
    piece.lathe("China", [(0.0, 0.0), (0.045, 0.0), (0.070, 0.06), (0.078, 0.12), (0.055, 0.19), (0.034, 0.225), (0.042, 0.25)], (0.26, 0.0, 0.16), sides=20)
    random = np.random.default_rng(5)
    for k in range(9):                          # Dry stalks in the vase
        lean = random.normal(0, 0.10, 2)
        tip = vec(0.26 + lean[0] * 1.4, 0.25 + random.uniform(0.18, 0.36), 0.16 + lean[1])
        piece.tube("Brown cloth", [(0.26, 0.15, 0.16), vec(0.26 + lean[0] * 0.4, 0.32, 0.16 + lean[1] * 0.3), tip], [0.0022, 0.002, 0.0012], sides=4)
        piece.ball("Brown cloth", tip, random.uniform(0.008, 0.016), 6, 4, squash=(1, 1.5, 1))
    on_it.put(piece, base)
    runner = p.shape("Runner")
    t = np.linspace(0, 1, 40)
    points = np.array([[(-0.46 + 0.92 * u + 0.012 * math.sin(v * 9), 0.006 + 0.004 * max(0.0, math.sin(v * 23.0)) ** 6, -0.70 - 6.6 * v) for u in np.linspace(0, 1, 5)] for v in t])
    uv = np.array([[(0.39 + 0.92 * u, 6.6 * v) for u in np.linspace(0, 1, 5)] for v in t])
    runner.sheet("Runner", points, uv)

    # The entrance hall
    p.thing("Soft | Coats", coat_hooks(), hall.on((HALL[1], -11.2), 1.72, 0.03))
    p.thing("Umbrellas", Things.umbrella_stand(), place((HALL[1] - 0.22, 0, -12.60), 20))
    p.thing("Bench", Things.bench(1.05), hall.on((HALL[1], -11.2), 0.0, 0.03))
    pair = p.shape("Soft | Shoes")
    Things.shoes(pair, (HALL[1] - 0.24, 0, -10.95), -80)
    Things.shoes(pair, (HALL[1] - 0.26, 0, -11.35), -98, "Brown cloth", 0.8)
    # It hangs on a wire, above the rail, so its upper edge is farther from the wall.
    p.thing("Tall mirror", tall_mirror(), hall.on((HALL[0], -10.55), 1.66, 0.022, tilt=1.6))
    mat = p.shape("Doormat")
    mat.box("Brown cloth", (6.25 - 0.42, 0.0, HALL[2] + 0.16), (6.25 + 0.42, 0.016, HALL[2] + 0.72), grain=0, bevel=0.005, skip="-y")

    # The bathroom
    p.thing("Basin", Things.basin(), bathroom.on((3.75, -6.75), 0.0, 0.012))
    p.thing("Bathroom mirror", bath_mirror(), bathroom.on((3.75, -6.75), 1.775, 0.0))
    p.thing("Toilet", Things.toilet(), bathroom.on((2.95, -5.35), 0.0, 0.012))
    tub, water = Things.bathtub(1.55, 0.70)
    p.thing("Bathtub", tub, place((HALF + 0.32 + 0.40, 0.0, -6.35), 90))
    p.thing("Soft | Water", water, place((HALF + 0.32 + 0.40, 0.0, -6.35), 90))
    waste.lathe("Steel", [(0.0, 0.004), (0.10, 0.0), (0.12, 0.24), (0.126, 0.245), (0.112, 0.24), (0.095, 0.01), (0.0, 0.01)], (3.50, 0.004, -5.62), sides=18)

    # Switches and sockets
    plates = p.shape("Switches")
    for room, at, y in ((hallway, (0.70, 0.0), 1.15), (hallway, (3.12, NEAR), 1.15), (hallway, (11.9, CORNER), 1.15), (hall, (HALL[1] - 0.20, HALL[2]), 1.15)):
        plates.put(Things.switch(), room.on(at, y))
    for room, at in ((hallway, (-HALF, -6.4)), (hallway, (3.7, CORNER)), (hallway, (9.35, NEAR))):
        piece = Shape(211)
        piece.box("China", (-0.035, -0.035, 0), (0.035, 0.035, 0.007), skip="-z", bevel=0.003)
        for x in (-0.009, 0.009):
            piece.quad("Black", (x - 0.003, -0.003, 0.0074), (0.006, 0, 0), (0, 0.006, 0))
        plates.put(piece, room.on(at, 0.32, 0.018))


def lamps(p, hallway, hall, bathroom):
    # The one that swings hangs in the entrance hall, near the hallway, so that its light runs along both walls
    hang = vec((HALL[0] + HALL[1]) / 2, HALL[3], CORNER - 0.62)
    drop = 2.75
    p.thing("Swing | lamp", swinging_lamp(drop), place(hang))
    p.light("lamp", hang - Y * (drop - 0.005))
    for x, z in ((0.0, -3.9), (0.0, CORNER + HALF), (9.6, CORNER + HALF)):
        p.thing(f"Soft | Dome {x} {z}", dome(), place((x, HIGH, z)), kind="Dome")
        p.light("ceiling", (x, HIGH - 0.15, z))
        p.light("ceiling glow", (x, HIGH - 0.22, z))                # What the milky glass sends up to the ceiling
    p.thing("Soft | Cold dome", dome("Cold dome"), place((2.55, 2.45, -6.6)), kind="Cold dome")
    p.light("bathroom", (2.55, 2.45 - 0.15, -6.6))
    p.light("moon", (7.6, 4.2, HALL[2] - 1.25), way=(-0.42, -0.62, 0.95))
