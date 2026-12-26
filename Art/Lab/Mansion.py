"""The hall of an old mansion: python Make.py Mansion

In the style of the hall in Resident Evil, but with our own plan and things. For many warm lamps, for polished stone, and for shadows of
a chandelier. X goes to the right, and -Z to the stairs. The origin is on the floor, in front of them. The front door is behind (+Z)."""

import math

import numpy as np

from Kit import ARCHITRAVE, Hole, Place, Room, Shape, Things, X, Y, Z, casing, cove, lining, place, skirting, turn, unit, vec

WIDE, BACK, FRONT = 9.0, -10.4, 9.0           # Half the width, the wall behind the stairs, and the one with the front door
UP, TOP = 4.2, 8.8                            # The upper floor, and the ceiling
EDGE = 6.4                                    # Where the gallery ends (X), and in front (Z)
SLAB = 0.36
STAIR = 2.0                                   # Half the width of the stairs
FOOT, STEPS, TREAD = -1.8, 15, 0.32           # Where they begin (Z), and how they go
LANDING = 2.4                                 # How high the first part goes
RISE = LANDING / STEPS
HEAD = FOOT - STEPS * TREAD                   # Where they arrive (Z)
SIDE_FRONT = -8.05                            # The front of the stairs to both sides (Z)
SIDE_STEPS = 11
SIDE_TREAD = (EDGE - STAIR) / SIDE_STEPS
SIDE_RISE = (UP - LANDING) / SIDE_STEPS
PILLARS = (6.4, 3.2, 0.0, -3.2, -6.4)         # Along the hall (Z)


def materials(p):
    p.material("Marble floor", "marble_floor", 4.8)
    p.material("Marble", "marble", 2.0)
    p.material("Pale marble", "pale_marble", 2.0)
    p.material("Panel wood", "dark_wood", 0.75, 1.5, color=(0.86, 0.80, 0.76, 1))
    p.material("Dark wood", "dark_wood", 0.75, 1.5, color=(0.80, 0.72, 0.68, 1))
    p.material("Dull wood", None, color=(0.150, 0.085, 0.060, 1), roughness=0.80)          # Where polish would only mirror the light from everywhere
    p.material("Door wood", "dark_wood", 0.75, 1.5)
    p.material("Paper", "damask", 1.5, color=(0.78, 0.54, 0.40, 1))
    p.material("Plaster", "plain_plaster", 2.0, color=(0.94, 0.90, 0.82, 1))
    p.material("Stone", "plain_plaster", 2.0, color=(0.98, 0.93, 0.82, 1))
    p.material("Red carpet", "red_carpet", 1.9)
    p.material("Planks", "planks", 2.1)
    p.material("Gold", "scratched_metal", 1.5, color=(0.92, 0.66, 0.30, 1), extras=dict(metallic=1.0))
    p.material("Brass", "scratched_metal", 1.5, color=(0.86, 0.62, 0.30, 1), extras=dict(metallic=1.0))
    p.material("Paintings", "paintings", 1.0, roughness=0.42)
    p.material("Window glass", None, color=(0.30, 0.34, 0.36, 0.25), roughness=0.05, blend=True, extras=dict(glassy=0.8))          # Of the clock
    p.material("Night glass", None, color=(0.16, 0.22, 0.34, 0.86), roughness=0.10, blend=True, two_sided=True, extras=dict(glassy=0.5))
    p.material("Night", None, color=(0, 0, 0, 1), glow=(0.10, 0.17, 0.30), glow_strength=0.6)
    p.material("Flame", None, color=(0, 0, 0, 1), glow=(1.0, 0.74, 0.38), glow_strength=9.0)
    p.material("Candle", None, color=(0.92, 0.86, 0.72, 1), roughness=0.5, glow=(1.0, 0.66, 0.34), glow_strength=0.18)
    p.material("Lamp glass", None, color=(0.92, 0.82, 0.64, 1), roughness=0.35, glow=(1.0, 0.70, 0.38), glow_strength=1.5)
    p.material("Crystal", None, color=(0.90, 0.92, 0.95, 0.30), roughness=0.03, blend=True, two_sided=True, extras=dict(glassy=1.0))
    p.material("Pages", None, color=(0.82, 0.78, 0.66, 1), roughness=0.9, two_sided=True)
    p.material("Leather top", None, color=(0.10, 0.20, 0.14, 1), roughness=0.5)


# --- Things -------------------------------------------------------------------------------------------------------------------

def pillar(high, radius, flutes=20):
    """Polished marble between a foot and a head of pale stone and gold"""
    shape = Shape(701)
    r = radius
    shape.box("Pale marble", (-1.45 * r, 0, -1.45 * r), (1.45 * r, 0.22, 1.45 * r), bevel=0.02, skip="-y")
    a = np.linspace(-math.pi / 2, math.pi / 2, 8)
    foot = [(1.40 * r, 0.22)] + [(1.22 * r + 0.16 * r * math.cos(t), 0.29 + 0.07 * math.sin(t)) for t in a] + [(1.18 * r, 0.375), (1.12 * r, 0.40)] + [(1.06 * r + 0.10 * r * math.cos(t), 0.44 + 0.04 * math.sin(t)) for t in a] + [(1.02 * r, 0.50)]
    shape.lathe("Pale marble", foot, sides=32, smooth=50)
    body = [(1.0 * r + 0.0, 0.50), (0.995 * r, 0.30 * high), (0.96 * r, 0.62 * high), (0.90 * r, high - 0.52)]
    shape.lathe("Marble", body, sides=32, smooth=80)
    y = high - 0.52
    head = [(0.90 * r, y), (1.00 * r, y + 0.02), (1.02 * r, y + 0.05), (0.94 * r, y + 0.07), (0.94 * r, y + 0.11), (1.02 * r, y + 0.17), (1.22 * r, y + 0.28), (1.36 * r, y + 0.36), (1.36 * r, y + 0.40)]
    shape.lathe("Gold", head, sides=32, smooth=55)
    for k in range(12):                          # Leaves around it
        t = k * math.pi / 6
        way, side = vec(math.cos(t), 0, math.sin(t)), vec(-math.sin(t), 0, math.cos(t))
        rows = []
        for s in np.linspace(0, 1, 6):
            out = r * (0.98 + 0.42 * s ** 2.2) + 0.025 * math.sin(s * math.pi)
            wide = 0.24 * r * (1.0 - 0.75 * s ** 2)
            up = y + 0.10 + 0.27 * s - 0.05 * max(s - 0.8, 0) * 5
            rows.append([way * (out - 0.010 * abs(c)) + side * c * wide + Y * up for c in (1, 0, -1)])
        shape.sheet("Gold", np.array(rows), both=True)
    shape.box("Pale marble", (-1.42 * r, high - 0.12, -1.42 * r), (1.42 * r, high, 1.42 * r), bevel=0.02, skip="+y")
    return shape


def baluster(shape, foot, high, material="Panel wood"):
    t = 0.045
    profile = [(t, 0.0), (t, 0.05), (t * 0.55, 0.09), (t * 0.62, 0.13), (t * 1.15, 0.30), (t * 0.95, 0.40), (t * 0.42, 0.58), (t * 0.50, 0.80), (t * 0.80, 0.84), (t * 0.50, 0.88), (t, 0.93), (t, 1.0)]
    shape.lathe(material, [(r, y * high) for r, y in profile], foot, sides=9, smooth=70)


def railing(shape, a, b, high=0.92, posts=True):
    """From one place to another, which may be higher. Both are on the floor or on the edge of the stairs."""
    a, b = vec(a), vec(b)
    flat = math.hypot(b[0] - a[0], b[2] - a[2])
    count = max(int(flat / 0.19), 1)
    for k in range(count):
        at = a + (b - a) * (k + 0.5) / count
        baluster(shape, tuple(at + Y * 0.05), high - 0.10)
    up = unit(np.cross(np.cross(b - a, Y), b - a))
    for low, wide, thick in ((0.025, 0.15, 0.05), (high - 0.01, 0.12, 0.05), (high + 0.03, 0.085, 0.035)):
        shape.beam("Panel wood", a + Y * low, b + Y * low, wide, thick, up=up, bevel=0.010)


def post(high=1.22, lamp=False):
    """At the end of a railing"""
    shape = Shape(702)
    w = 0.105
    shape.box("Panel wood", (-w - 0.02, 0, -w - 0.02), (w + 0.02, 0.18, w + 0.02), grain=1, bevel=0.012, skip="-y")
    shape.box("Panel wood", (-w, 0.18, -w), (w, high - 0.14, w), grain=1, bevel=0.010, skip="-y+y")
    for yaw in range(4):
        piece = Shape(703)
        piece.panel("Panel wood", (-w + 0.03, 0.26, w + 0.0005), (2 * w - 0.06, 0, 0), (0, high - 0.50, 0), deep=0.010, border=0.014, raised=0.016)
        shape.put(piece, place(yaw=90 * yaw))
    shape.box("Panel wood", (-w - 0.03, high - 0.14, -w - 0.03), (w + 0.03, high - 0.06, w + 0.03), bevel=0.016)
    if not lamp:
        shape.lathe("Panel wood", [(0.05, high - 0.06), (0.035, high - 0.03), (0.075, high + 0.02), (0.088, high + 0.07), (0.070, high + 0.13), (0.020, high + 0.165), (0.0, high + 0.17)], sides=16, smooth=75)
    return shape


def candle(shape, at, long=0.14, thick=0.012):
    x, y, z = at
    shape.lathe("Candle", [(thick, 0.0), (thick, long), (0.0, long - 0.002)], at, sides=10, smooth=40)
    shape.lathe("Flame", [(0.0, 0.0), (0.0075, 0.012), (0.0070, 0.022), (0.0, 0.050)], (x, y + long + 0.004, z), sides=8, smooth=80)


def candelabra(tall=0.95):
    """Five candles, on the posts of the stairs. Gives the shape; the middle flame is `tall` + 0.16 high"""
    shape = Shape(704)
    shape.lathe("Gold", [(0.095, 0.0), (0.095, 0.015), (0.06, 0.035), (0.025, 0.07), (0.018, 0.20), (0.034, 0.26), (0.018, 0.32), (0.014, tall - 0.12), (0.030, tall - 0.08), (0.012, tall - 0.04), (0.034, tall), (0.030, tall + 0.012), (0.0, tall + 0.012)], sides=18, smooth=55)
    candle(shape, (0, tall + 0.01, 0))
    for k in range(4):
        t = k * math.pi / 2 + math.pi / 4
        way = vec(math.cos(t), 0, math.sin(t))
        path = [way * r + Y * y for r, y in ((0.01, tall - 0.30), (0.08, tall - 0.37), (0.16, tall - 0.33), (0.20, tall - 0.23), (0.20, tall - 0.14))]
        shape.tube("Gold", path, 0.008, sides=7)
        shape.lathe("Gold", [(0.008, 0.0), (0.036, 0.018), (0.032, 0.026), (0.0, 0.026)], way * 0.20 + Y * (tall - 0.15), sides=12, smooth=40)
        candle(shape, tuple(way * 0.20 + Y * (tall - 0.125)))
    return shape


def sconce():
    """Two arms with small shades on a plate. Its back is at z = 0"""
    shape = Shape(705)
    shape.lathe("Gold", [(0.0, 0.0), (0.075, 0.0), (0.070, 0.014), (0.035, 0.028), (0.0, 0.032)], axis=Z, sides=20, smooth=50)
    shape.lathe("Gold", [(0.0, -0.17), (0.018, -0.15), (0.012, -0.06), (0.022, 0.0), (0.012, 0.07), (0.018, 0.14), (0.0, 0.18)], (0, 0, 0.035), sides=10, smooth=70)
    for s in (-1, 1):
        shape.tube("Gold", [(0, -0.02, 0.04), (s * 0.05, -0.08, 0.09), (s * 0.12, -0.07, 0.13), (s * 0.15, 0.0, 0.14), (s * 0.15, 0.04, 0.14)], 0.007, sides=7)
        shape.lathe("Gold", [(0.007, 0.0), (0.032, 0.014), (0.030, 0.022), (0.0, 0.022)], (s * 0.15, 0.03, 0.14), sides=12, smooth=40)
        shape.lathe("Lamp glass", [(0.030, 0.055), (0.052, 0.085), (0.050, 0.125), (0.062, 0.165)], (s * 0.15, 0.0, 0.14), sides=16, smooth=75)
        shape.lathe("Lamp glass", [(0.060, 0.165), (0.046, 0.125), (0.048, 0.085), (0.0, 0.056)], (s * 0.15, 0.0, 0.14), sides=16, smooth=75)
    return shape


def chandelier(drop):
    """Two rings of candles, chains of crystal, and a long chain to the ceiling. Its origin is where it hangs"""
    shape = Shape(706)
    base = -drop
    shape.lathe("Gold", [(0.0, -0.10), (0.05, -0.09), (0.13, -0.03), (0.15, 0.0)], sides=24, smooth=50)
    for i in range(int((drop - 1.75) / 0.075)):
        y = -0.10 - i * 0.075
        across = X if i % 2 else Z
        shape.tube("Gold", [across * 0.022 * math.cos(t) + Y * (y - 0.045 + 0.05 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 11)[:-1]], 0.006, sides=5, closed=True)
    body = [(0.0, -0.36), (0.03, -0.34), (0.05, -0.28), (0.025, -0.23), (0.10, -0.16), (0.16, -0.08), (0.15, 0.02), (0.06, 0.12), (0.045, 0.30), (0.09, 0.42), (0.11, 0.52), (0.06, 0.62), (0.035, 0.90), (0.075, 1.05), (0.05, 1.20), (0.02, 1.50), (0.0, 1.62)]
    shape.lathe("Gold", [(r, base + y) for r, y in body], sides=24, smooth=70)
    tips = []
    for count, reach, low, high, turned in ((12, 0.98, 0.0, 0.22, 0.0), (6, 0.56, 0.52, 0.72, 0.26)):
        for k in range(count):
            t = 2 * math.pi * k / count + turned
            way = vec(math.cos(t), 0, math.sin(t))
            s = np.linspace(0, 1, 9)
            path = [way * (0.10 + (reach - 0.10) * u) + Y * (base + low + (high - low) * u ** 2 - 0.17 * math.sin(u * math.pi) * reach) for u in s]
            shape.tube("Gold", path, 0.013, sides=7)
            tip = way * reach + Y * (base + high)
            shape.lathe("Gold", [(0.012, -0.03), (0.030, -0.01), (0.062, 0.015), (0.058, 0.026), (0.020, 0.026), (0.018, 0.060), (0.0, 0.060)], tip, sides=16, smooth=45)
            candle(shape, tuple(tip + Y * 0.055), 0.12, 0.013)
            tips.append((count, tip))
        shape.tube("Gold", [vec(reach * 0.62 * math.cos(t), base + low + (high - low) * 0.38 - 0.155 * reach, reach * 0.62 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 37)[:-1]], 0.010, sides=6, closed=True)
    glass = Shape(707)

    def drop_of_glass(at, size):
        glass.lathe("Crystal", [(0.0, -1.5 * size), (0.55 * size, -0.55 * size), (0.5 * size, 0.0), (0.0, 0.65 * size)], at, sides=6, smooth=10)
    outer = [tip for count, tip in tips if count == 12]
    for a, b in zip(outer, outer[1:] + outer[:1]):
        for t in np.linspace(0, 1, 8)[1:-1]:
            drop_of_glass(a + (b - a) * t - Y * (0.02 + 0.62 * t * (1 - t)), 0.020)
    for tip in outer:
        drop_of_glass(tip - Y * 0.10, 0.034)
    top = Y * (base + 1.15)
    for count, tip in tips:
        for t in np.linspace(0, 1, 13)[1:-1]:
            drop_of_glass(top * (1 - t) + tip * t - Y * 0.75 * t * (1 - t) * (0.7 if count == 6 else 1.0), 0.016)
    drop_of_glass(Y * (base - 0.42), 0.055)
    return shape, glass


def urn():
    shape = Shape(708)
    shape.box("Marble", (-0.24, 0, -0.24), (0.24, 0.10, 0.24), bevel=0.014, skip="-y")
    shape.box("Marble", (-0.19, 0.10, -0.19), (0.19, 0.92, 0.19), bevel=0.012, skip="-y+y")
    shape.box("Marble", (-0.24, 0.92, -0.24), (0.24, 1.02, 0.24), bevel=0.018)
    shape.lathe("Pale marble", [(0.13, 1.02), (0.13, 1.05), (0.06, 1.09), (0.05, 1.15), (0.10, 1.19), (0.20, 1.32), (0.225, 1.45), (0.19, 1.57), (0.12, 1.64), (0.11, 1.70), (0.17, 1.76), (0.165, 1.78), (0.10, 1.74), (0.0, 1.55)], sides=32, smooth=70)
    for s in (-1, 1):
        shape.tube("Pale marble", [(s * 0.20, 1.35, 0), (s * 0.31, 1.42, 0), (s * 0.32, 1.56, 0), (s * 0.22, 1.63, 0), (s * 0.12, 1.66, 0)], 0.016, sides=8)
    return shape


def typewriter(shape, at, yaw):
    piece = Shape(709)
    piece.box("Black", (-0.17, 0.0, -0.16), (0.17, 0.045, 0.18), bevel=0.012)
    piece.box("Black", (-0.16, 0.045, -0.15), (0.16, 0.13, 0.02), bevel=0.016)
    piece.lathe("Black", [(0.0, -0.21), (0.021, -0.21), (0.021, 0.21), (0.0, 0.21)], (0, 0.155, -0.09), X, sides=16, smooth=40)
    for s in (-1, 1):
        piece.lathe("Steel", [(0.0, 0.0), (0.026, 0.0), (0.026, 0.02), (0.0, 0.02)], (s * 0.21, 0.155, -0.09), X * s, sides=14, smooth=40)
    piece.sheet("Pages", np.array([[(x, y, z) for x in (-0.10, 0.10)] for y, z in ((0.150, -0.068), (0.175, -0.070), (0.22, -0.095), (0.33, -0.145), (0.38, -0.165))]), both=True)
    for row in range(4):
        for k in range(10):
            x, y, z = (k - 4.5 + 0.25 * row) * 0.030, 0.050 + 0.014 * row, 0.155 - 0.030 * row
            piece.lathe("Steel", [(0.0095, 0.0), (0.0095, 0.006), (0.0, 0.007)], (x, y + 0.012, z), sides=8, smooth=30)
    for k in range(18):
        t = (k - 8.5) * 0.10
        piece.beam("Steel", (0.10 * math.sin(t), 0.135, -0.055), (0.03 * math.sin(t), 0.075, 0.025), 0.003, 0.004)
    shape.put(piece, place(at, yaw))


def big_picture(w, h, which, border=0.12):
    """In a heavy golden frame. Its back is at z = 0"""
    shape = Shape(710 + which)
    x, y = 0.5 * (which % 2), 0.5 * (which // 2)
    cut = min(w / h, 1.0)
    tall = min(h / w, 1.0)
    shape.quad("Paintings", (-w / 2, -h / 2, 0.02), (w, 0, 0), (0, h, 0), whole=(x + 0.25 * (1 - cut) + 0.003, y + 0.25 * (1 - tall) + 0.003, 0.5 * cut - 0.006, 0.5 * tall - 0.006))
    b = border
    path = [(-w / 2, -h / 2, 0), (-w / 2, h / 2, 0), (w / 2, h / 2, 0), (w / 2, -h / 2, 0)]
    shape.sweep("Gold", [(-b, 0.0), (-b, 0.045), (-b * 0.88, 0.066), (-b * 0.70, 0.070), (-b * 0.55, 0.050), (-b * 0.42, 0.045), (-b * 0.30, 0.056), (-b * 0.18, 0.050), (-b * 0.08, 0.030), (0.0, 0.021)], path, Z, closed=True, smooth=40)
    for cx in (-1, 1):
        for cy in (-1, 1):
            shape.lathe("Gold", [(0.0, 0.045), (b * 0.62, 0.052), (b * 0.52, 0.080), (b * 0.25, 0.092), (0.0, 0.094)], (cx * (w / 2 + b * 0.5), cy * (h / 2 + b * 0.5), 0), Z, sides=8, smooth=30)
    return shape


# --- The building --------------------------------------------------------------------------------------------------------------

def double_door(p, room, hole, name, angle=0.0):
    shape = p.shape("Doors")
    casing(shape, "Panel wood", room, hole, [(-0.17, 0.0), (-0.17, 0.045), (-0.150, 0.052), (-0.125, 0.040), (-0.110, 0.030), (-0.050, 0.028), (-0.035, 0.036), (-0.012, 0.030), (-0.004, 0.018), (0.0, 0.0)])
    lining(shape, "Panel wood", room, hole, 0.22)
    wall = room.on((hole.at[0], hole.at[2]))
    half = hole.width / 2
    for side in (-1, 1):
        leaf = Things.door_leaf("Panel", half, hole.top - hole.bottom, 1)
        mirrored = np.eye(4) if side < 0 else np.diag([-1.0, 1, 1, 1])
        shape.put(leaf, wall @ place((side * half, hole.bottom, -0.10)) @ place(yaw=side * angle) @ mirrored, swap={"Dark wood": "Door wood"})
    top = Shape(720)                                      # A cap over it
    w = half + 0.17
    top.sweep("Panel wood", [(0.0, 0.16), (0.13, 0.16), (0.14, 0.13), (0.09, 0.09), (0.05, 0.04), (0.04, 0.0), (0.0, 0.0)], [(-w - 0.02, 0, 0.0), (w + 0.02, 0, 0.0)], Y, caps=True)
    shape.put(top, wall @ place((0, hole.top + 0.17, 0)))


def walls(p):
    corners = [(-WIDE, FRONT), (-WIDE, BACK), (WIDE, BACK), (WIDE, FRONT)]
    front = Hole((0.0, FRONT), 2.1, 0.0, 2.75, case=0.17)
    lower_doors = [Hole((side * WIDE, z), 1.5, 0.0, 2.45, case=0.17) for side in (-1, 1) for z in (1.6, -4.8)]
    lower = Room(corners, 0.0, UP - SLAB, [front, *lower_doors])
    shape = p.shape("Walls below")
    lower.paper(shape, "Panel wood", 0.0, UP - SLAB, thick=0.002)
    lower.panels(shape, "Panel wood", 0.24, 1.10, wide=1.05, rail=0.12, thick=0.022, deep=0.016)
    lower.panels(shape, "Panel wood", 1.20, 3.35, wide=1.05, rail=0.12, thick=0.022, deep=0.016)
    lower.mould(shape, "Panel wood", skirting(0.25, 0.040))
    lower.mould(shape, "Panel wood", [(0.0, 1.22), (0.040, 1.22), (0.055, 1.19), (0.050, 1.15), (0.030, 1.12), (0.026, 1.09), (0.0, 1.09)], height=0.0)
    lower.mould(shape, "Panel wood", [(0.0, 0.50), (0.022, 0.50), (0.030, 0.40), (0.060, 0.34), (0.075, 0.22), (0.13, 0.12), (0.17, 0.06), (0.17, 0.0)], down=True)
    lower.ground(p.shape("Floor"), "Marble floor")
    double_door(p, lower, front, "Front")
    for hole in lower_doors:
        double_door(p, lower, hole, "Side")

    windows = [Hole((x, FRONT), 1.35, UP + 0.95, 2.95, case=0.13) for x in (-3.4, 0.0, 3.4)]
    upper_doors = [Hole((side * WIDE, z), 1.05, UP, 2.35, case=0.17) for side in (-1, 1) for z in (3.4, -1.6)]
    upper = Room(corners, UP, TOP, [*windows, *upper_doors])
    shape = p.shape("Walls above")
    upper.paper(shape, "Paper", UP + 1.05, TOP, start=UP + 1.05)
    # The wall behind the stairs goes on below the upper floor
    upper.paper(shape, "Panel wood", UP - SLAB - 0.02, UP + 1.07, thick=0.002)
    upper.panels(shape, "Panel wood", UP + 0.22, UP + 1.00, wide=0.95, rail=0.10, thick=0.020, deep=0.014)
    upper.mould(shape, "Panel wood", skirting(0.24, 0.036))
    upper.mould(shape, "Panel wood", [(0.0, 1.10), (0.036, 1.10), (0.050, 1.07), (0.045, 1.03), (0.026, 1.00), (0.0, 0.98)])
    upper.mould(shape, "Stone", [(0.0, 0.62), (0.03, 0.62), (0.04, 0.55), (0.04, 0.42), (0.07, 0.38), (0.09, 0.28), (0.16, 0.18), (0.24, 0.10), (0.26, 0.05), (0.26, 0.0)], down=True)
    for hole in upper_doors:
        casing(shape, "Panel wood", upper, hole, [(-0.15, 0.0), (-0.15, 0.040), (-0.130, 0.046), (-0.105, 0.032), (-0.040, 0.028), (-0.030, 0.034), (-0.010, 0.026), (0.0, 0.0)])
        lining(shape, "Panel wood", upper, hole, 0.20)
        shape.put(Things.door_leaf("Panel", hole.width, 2.35, 1), upper.on((hole.at[0], hole.at[2])) @ place((-hole.width / 2, UP, -0.09)), swap={"Dark wood": "Door wood"})
    glass = p.shape("Windows")
    for hole in windows:
        casing(shape, "Stone", upper, hole, [(-0.13, 0.0), (-0.13, 0.05), (-0.10, 0.06), (-0.05, 0.04), (0.0, 0.0)], sill=True)
        lining(shape, "Stone", upper, hole, 0.35, sill=True)
        piece = Shape(722)
        w, h = hole.width, hole.top - hole.bottom
        piece.quad("Night glass", (-w / 2, hole.bottom, 0), (w, 0, 0), (0, h, 0))
        for k in range(1, 3):
            piece.box("Dark wood", (-w / 2 + k * w / 3 - 0.018, hole.bottom, -0.02), (-w / 2 + k * w / 3 + 0.018, hole.top, 0.025), grain=1, skip="-y+y")
        for k in range(1, 6):
            piece.box("Dark wood", (-w / 2, hole.bottom + k * h / 6 - 0.015, -0.018), (w / 2, hole.bottom + k * h / 6 + 0.015, 0.022), grain=0, skip="-x+x")
        glass.put(piece, upper.on((hole.at[0], hole.at[2]), lift=-0.24))
    p.shape("Soft | Night").quad("Night", (5.5, UP - 0.5, FRONT + 1.5), (-11, 0, 0), (0, 5.5, 0))

    # The ceiling: beams with fields of plaster between them
    top = p.shape("Ceiling")
    upper.ground(top, "Plaster", height=TOP, up=False)
    for z in (*PILLARS, 9.0 - 0.13, BACK + 0.13):
        top.box("Dull wood", (-WIDE, TOP - 0.34, z - 0.16), (WIDE, TOP, z + 0.16), grain=0, skip="+y-x+x", bevel=0.02)
    for x in (-EDGE, -3.2, 0.0, 3.2, EDGE):
        for z0, z1 in zip((9.0, *PILLARS), (*PILLARS, BACK)):
            top.box("Dull wood", (x - 0.13, TOP - 0.28, z1 + 0.16), (x + 0.13, TOP, z0 - 0.16), grain=2, skip="+y-z+z", bevel=0.018)
    xs = (-WIDE, -EDGE, -3.2, 0.0, 3.2, EDGE, WIDE)
    zs = (9.0, *PILLARS, BACK)
    for x0, x1 in zip(xs, xs[1:]):                          # A moulding in every field
        for z0, z1 in zip(zs, zs[1:]):
            a, b, c, d = x0 + 0.13, x1 - 0.13, z0 - 0.16, z1 + 0.16
            path = [(a, TOP, c), (a, TOP, d), (b, TOP, d), (b, TOP, c)]
            top.sweep("Dull wood", [(0.0, 0.17), (0.03, 0.15), (0.05, 0.08), (0.10, 0.03), (0.12, 0.0)], path[::-1], -Y, closed=True)
    return lower, upper


def gallery(p):
    """The upper floor runs along both sides and over the front door"""
    shape = p.shape("Gallery")
    low = UP - SLAB
    inner = [(-EDGE, BACK), (-EDGE, EDGE), (EDGE, EDGE), (EDGE, BACK)]
    parts = [((-WIDE, BACK), (-EDGE, FRONT)), ((EDGE, BACK), (WIDE, FRONT)), ((-EDGE, EDGE), (EDGE, FRONT))]
    for (x0, z0), (x1, z1) in parts:
        shape.level("Planks", UP, (x0, z0), (x1, z1), grain="z" if x1 - x0 < 5 else "x")
        shape.level("Plaster", low, (x0, z0), (x1, z1), up=False)
    edge = [vec(x, UP, z) for x, z in inner]
    # Seen from the hall, its edge has a moulding. The hall is on the left of this way.
    shape.sweep("Panel wood", [(0.06, 0.0), (0.06, -0.05), (0.02, -0.08), (0.02, -SLAB + 0.10), (0.05, -SLAB + 0.05), (0.05, -SLAB), (-0.22, -SLAB)], [e + vec(0, 0, 0) for e in edge][::-1], Y, caps=False)
    shape.level("Panel wood", UP + 0.002, (-EDGE - 0.10, BACK), (-EDGE + 0.06, EDGE + 0.10), grain="z")
    shape.level("Panel wood", UP + 0.002, (EDGE - 0.06, BACK), (EDGE + 0.10, EDGE + 0.10), grain="z")
    shape.level("Panel wood", UP + 0.002, (-EDGE + 0.06, EDGE - 0.06), (EDGE - 0.06, EDGE + 0.10), grain="x")
    rails = p.shape("Railings above")
    for side in (-1, 1):                                   # Up to where the stairs arrive
        for z0, z1 in zip(PILLARS, PILLARS[1:]):
            railing(rails, (side * EDGE, UP, z0 - 0.2), (side * EDGE, UP, z1 + 0.2))
        railing(rails, (side * EDGE, UP, PILLARS[-1] - 0.2), (side * EDGE, UP, SIDE_FRONT + 0.05))
        p.thing(f"Post above {side}", post(), place((side * EDGE, UP, SIDE_FRONT - 0.03)), kind="Post")
        for x0, x1 in ((side * EDGE, side * 2.4),):
            a, b = sorted((x0 - side * 0.2, x1 + side * 0.2))
            railing(rails, (a, UP, EDGE), (b, UP, EDGE))
        for z in PILLARS:                                  # Beams below, from the wall to each pillar
            a, b = sorted((side * WIDE, side * EDGE))
            shape.box("Panel wood", (a, low - 0.22, z - 0.15), (b, low, z + 0.15), grain=0, skip="+y-x+x", bevel=0.015)
            p.thing(f"Pillar {side} {z}", pillar(low, 0.23), place((side * EDGE, 0, z)), kind="Pillar")
            p.thing(f"Pillar above {side} {z}", pillar(TOP - 0.28 - UP, 0.17), place((side * EDGE, UP, z)), kind="Pillar above")
        p.thing(f"Pillar front {side}", pillar(low, 0.23), place((side * 2.4, 0, EDGE)), kind="Pillar")
        p.thing(f"Pillar front above {side}", pillar(TOP - 0.28 - UP, 0.17), place((side * 2.4, UP, EDGE)), kind="Pillar above")
        shape.box("Panel wood", (side * 2.4 - 0.15, low - 0.22, EDGE), (side * 2.4 + 0.15, low, FRONT), grain=2, skip="+y-z+z", bevel=0.015)
    railing(rails, (-2.2, UP, EDGE), (2.2, UP, EDGE))
    carpet = p.shape("Carpets above")
    for side in (-1, 1):
        x = side * (WIDE + EDGE) / 2
        long = FRONT - 0.5 - (BACK + 0.4)
        carpet.quad("Red carpet", (x - 0.75, UP + 0.012, FRONT - 0.5), (1.5, 0, 0), (0, 0, -long), uv=(0.2, 0))


def stairs(p):
    shape = p.shape("Stairs")
    wood, stone = "Panel wood", "Pale marble"
    # The middle part
    for k in range(STEPS):
        z0, y1 = FOOT - k * TREAD, (k + 1) * RISE
        wide = STAIR + (0.55 if k == 0 else 0.28 if k == 1 else 0.0)
        shape.box(stone, (-wide, max(y1 - RISE - 0.02, 0), z0 - TREAD - 0.03), (wide, y1, z0 + 0.035), bevel=0.014, skip="-y")
    # The landing, and the parts to both sides
    shape.level(stone, LANDING, (-STAIR, BACK), (STAIR, HEAD + 0.02))
    for side in (-1, 1):
        for k in range(SIDE_STEPS):
            x0, y1 = STAIR + k * SIDE_TREAD, LANDING + (k + 1) * SIDE_RISE
            a, b = sorted((side * (x0 - 0.035), side * (x0 + SIDE_TREAD + 0.03)))
            shape.box(stone, (a, y1 - SIDE_RISE - 0.02, BACK), (b, y1, SIDE_FRONT), bevel=0.014, skip="-y-z")
        # The walls below them. Points in the plane z = SIDE_FRONT
        outline = [(STAIR, 0), (EDGE + 0.3, 0), (EDGE + 0.3, UP - 0.30), (EDGE, UP - 0.02), (STAIR, LANDING - 0.02)]
        points = [vec(side * x, y, SIDE_FRONT - 0.03) for x, y in outline]
        shape.tile(wood, points if side > 0 else points[::-1], Z)
        frame = [(STAIR + 0.35, 0.40), (EDGE - 0.35, 0.40), (EDGE - 0.35, UP - 0.75), (STAIR + 0.35, LANDING - 0.45)]
        path = [vec(side * x, y, SIDE_FRONT - 0.029) for x, y in frame]
        shape.sweep(wood, [(-0.035, 0.0), (-0.030, 0.022), (0.0, 0.028), (0.030, 0.014), (0.035, 0.0)], path if side < 0 else path[::-1], Z, closed=True)
        railing(p.shape("Railings"), (side * (STAIR + 0.12), LANDING + SIDE_RISE * 0.6, SIDE_FRONT - 0.08), (side * (EDGE - 0.12), UP, SIDE_FRONT - 0.08))
        # The side of the middle part: x = STAIR
        x = side * STAIR
        points = [vec(x, 0, FOOT), vec(x, RISE, FOOT), vec(x, LANDING, HEAD), vec(x, LANDING, SIDE_FRONT - 0.03), vec(x, 0, SIDE_FRONT - 0.03)]
        shape.tile("Dull wood", points if side > 0 else points[::-1], X * side)
        board = [(x + side * 0.02, RISE * 1.1, FOOT + 0.02), (x + side * 0.02, LANDING + 0.06, HEAD)]
        shape.beam(wood, *board, 0.10, 0.20, up=(0, 1, 0), bevel=0.012)
        rail = p.shape("Railings")
        railing(rail, (x, RISE * 1.5 + 0.06, FOOT - 0.12), (x, LANDING + 0.12, HEAD - 0.02))
        railing(rail, (x, LANDING, HEAD - 0.16), (x, LANDING, SIDE_FRONT + 0.16))
        p.thing(f"Post foot {side}", post(lamp=True), place((side * (STAIR + 0.18), RISE, FOOT + 0.02)), kind="Post with lamp")
        p.thing(f"Candelabra {side}", candelabra(), place((side * (STAIR + 0.18), RISE + 1.16, FOOT + 0.02), 20 * side), kind="Candelabra")
        p.light("candle", (side * (STAIR + 0.18), RISE + 1.16 + 1.14, FOOT + 0.02))
        p.thing(f"Post head {side}", post(), place((x, LANDING, HEAD - 0.08)), kind="Post")
        p.thing(f"Post turn {side}", post(), place((x, LANDING, SIDE_FRONT + 0.04)), kind="Post")
    # The carpet follows the steps
    carpet = p.shape("Carpet")
    half, v, lift = 0.95, 0.0, 0.010

    def strip(a, b, right):
        """From a to b, along the middle of the carpet"""
        nonlocal v
        a, b = vec(a), vec(b)
        long = np.linalg.norm(b - a)
        carpet.quad("Red carpet", a - right * half, right * 2 * half, b - a, uv=(0.0, v))
        v += long
    strip((0, lift, 8.6), (0, lift, FOOT + 0.045), X)
    for k in range(STEPS):
        z0, y0, y1 = FOOT - k * TREAD + 0.045, k * RISE + lift, (k + 1) * RISE + lift
        strip((0, y0, z0), (0, y1, z0), X)
        strip((0, y1, z0), (0, y1, z0 - TREAD), X)
    strip((0, LANDING + lift, FOOT - STEPS * TREAD + 0.045), (0, LANDING + lift, BACK + 0.35), X)
    for side in (-1, 1):
        v = 0.0
        z = (BACK + SIDE_FRONT) / 2 - 0.05
        across = Z * side
        strip((side * 0.95, LANDING + lift + 0.002, z), (side * (STAIR - 0.045), LANDING + lift + 0.002, z), across)
        for k in range(SIDE_STEPS):
            x0, y0, y1 = side * (STAIR + k * SIDE_TREAD - 0.045), LANDING + k * SIDE_RISE + lift, LANDING + (k + 1) * SIDE_RISE + lift
            strip((x0, y0, z), (x0, y1, z), across)
            strip((x0, y1, z), (x0 + side * SIDE_TREAD, y1, z), across)
    for k in range(STEPS):                                  # Rods that hold it
        z, y = FOOT - k * TREAD + 0.050, k * RISE + 0.022
        carpet.tube("Gold", [(-half - 0.07, y, z), (half + 0.07, y, z)], 0.008, sides=6)


def furnish(p, lower, upper):
    # Behind the stairs, over the landing
    p.thing("Large painting", big_picture(2.5, 2.5, 0, 0.17), upper.on((0.0, BACK), 6.35, 0.0))
    for k, (x, z, y, w, h, which, room) in enumerate(((-WIDE, -8.6, 6.3, 1.3, 1.3, 1, upper), (WIDE, -8.6, 6.3, 1.3, 1.3, 2, upper), (-WIDE, 0.9, 6.3, 1.25, 1.25, 3, upper), (WIDE, 0.9, 6.3, 1.25, 1.25, 1, upper), (-6.0, BACK, 6.6, 1.5, 1.5, 3, upper), (6.0, BACK, 6.6, 1.5, 1.5, 2, upper))):
        p.thing(f"Painting {k}", big_picture(w, h, which), room.on((x, z), y, 0.0))
    # Lamps on the walls, below and above
    spots = [(side * WIDE, z, 2.25, lower) for side in (-1, 1) for z in (4.9, -1.6)] + [(side * WIDE, z, UP + 2.1, upper) for side in (-1, 1) for z in (5.6, 2.0 - 5.0, -6.4)] + [(x, FRONT, 2.3, lower) for x in (-1.9, 1.9)] + \
            [(x, BACK, 6.4, upper) for x in (-2.6, 2.6)]
    for k, (x, z, y, room) in enumerate(spots):
        where = room.on((x, z), y, 0.022 if room is lower else 0.0)
        p.thing(f"Sconce {k}", sconce(), where, kind="Sconce")
        p.light("wall lamp", (where @ vec(0, 0.16, 0.22, 1.0))[:3])
    # The chandelier
    drop = 3.0
    at = vec(0.0, TOP - 0.02, 1.9)
    metal, glass = chandelier(drop)
    p.thing("Swing | chandelier", metal, place(at))
    p.thing("Swing | crystal", glass, place(at))
    p.light("chandelier", at - Y * (drop + 0.55))
    p.light("chandelier glow", at - Y * (drop - 0.45))
    # Things along the walls
    for k, (x, z) in enumerate(((-EDGE + 0.62, FOOT - 5.6), (EDGE - 0.62, FOOT - 5.6))):
        p.thing(f"Urn {k}", urn(), place((x, 0, z)), kind="Urn")
    for side in (-1, 1):
        p.thing(f"Urn landing {side}", urn(), place((side * 1.55, LANDING, BACK + 0.42)), kind="Urn")
    p.thing("Tall clock", Things.tall_clock(), lower.on((-WIDE, -1.6 - 1.35), 0.0, 0.03))
    table = p.shape("Tables")
    for (x, z), wide in (((WIDE, 4.9), 1.25), ((-WIDE, 4.9), 1.25), ((WIDE, -1.6), 1.0)):
        table.put(Things.console(wide, 0.84, 0.38), lower.on((x, z), 0.0, 0.05))
    right = lower.on((WIDE, 4.9), 0.84, 0.05)
    left = lower.on((-WIDE, 4.9), 0.84, 0.05)
    things = p.shape("On the tables")
    for where, sign in ((right, 1), (left, -1)):
        piece = Shape(730 + sign)
        piece.put(candelabra(0.42), place((sign * 0.42, 0, 0.19), 0, scale=0.9))
        piece.lathe("Pale marble", [(0.06, 0.0), (0.03, 0.03), (0.09, 0.10), (0.10, 0.18), (0.05, 0.26), (0.07, 0.30), (0.05, 0.29), (0.0, 0.2)], (-sign * 0.38, 0, 0.19), sides=20, smooth=70)
        things.put(piece, where)
        p.light("candle", (where @ vec(sign * 0.42, 0.56, 0.19, 1.0))[:3])
    # Somebody was writing here
    desk = p.shape("Desk")
    where = place((-4.35, 0, -5.6), 28)
    piece = Shape(735)
    piece.put(Things.table(1.30, 0.72, 0.77, "Dark wood", thick=0.04, leg=0.05, apron=0.08))
    piece.box("Leather top", (-0.55, 0.770, -0.28), (0.55, 0.774, 0.28), skip="-y")
    typewriter(piece, (0.02, 0.774, 0.02), 0)
    for k in range(5):
        piece.quad("Pages", (0.30 + 0.01 * (k % 2), 0.7755 + 0.0012 * k, 0.20 - 0.006 * k), (0.21, 0, 0.012 * (-1) ** k), (0.012 * (-1) ** k, 0, -0.29))
    lamp = Things.standing_lamp(0.42, foot=0.08, wide=0.15, tall=0.18)
    piece.put(lamp, place((-0.45, 0.774 + 0.42, -0.10)))
    desk.put(piece, where)
    p.light("desk lamp", (where @ vec(-0.45, 1.17, -0.10, 1.0))[:3])
    p.thing("Desk chair", Things.chair(), where @ place((0.05, 0, 0.62), 176))
    for side in (-1, 1):
        p.thing(f"Bench {side}", Things.seat_for(2), place((side * 4.3, 0, FRONT - 0.72), 180), kind="Sofa")
    # Moonlight falls through the windows over the front door
    for x in (-3.4, 0.0, 3.4):
        p.light("moon", (x + 1.0, 10.2, FRONT + 3.0), way=(-0.18, -0.66, -1.0))


def build():
    p = Place("Mansion")
    materials(p)
    p.material("Photographs", "photographs", 1.0, roughness=0.5)
    lower, upper = walls(p)
    gallery(p)
    stairs(p)
    furnish(p, lower, upper)
    return p
