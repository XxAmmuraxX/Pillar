"""An empty main street in a small town, for fog and flat daylight: python Make.py Street

In the style of Silent Hill, but with our own houses and shops. The street runs along Z: one comes from +Z and goes to -Z, where the road
has broken off. X is to the right. There is a crossing from Z = -20 to -28. The car comes from the street of the Matriarch."""

import math

import numpy as np

from Kit import Place, Shape, Things, X, Y, Z, place, turn, unit, vec


ROAD, WALK, CURB = 4.2, 2.6, 0.15             # Half the road, a pavement, and how high it is
FACE = ROAD + WALK                            # Where the houses begin (X)
CROSS = (-28.0, -20.0)                        # The other road (Z)
SIDE = 2.2                                    # Its pavements
START, END = 26.0, -58.0                      # Of the road (Z)
FAR = 46.0                                    # How far the crossing road goes (X)


def materials(p):
    p.material("Asphalt", "asphalt", 6.0)
    p.material("Paving", "paving", 3.0)
    p.material("Curb", "concrete", 2.4, color=(1.0, 0.99, 0.96, 1))
    p.material("Concrete", "concrete", 2.4)
    p.material("Red bricks", "brick_wall", 3.0)
    p.material("Brown bricks", "brick_wall", 3.0, color=(0.78, 0.80, 0.80, 1))
    p.material("Pale bricks", "brick_wall", 3.0, color=(1.0, 1.0, 1.0, 1))
    p.material("Painted bricks", "brick_wall", 3.0, color=(0.92, 1.0, 1.0, 1))
    p.material("Stucco", "plain_plaster", 2.0, color=(0.82, 0.80, 0.74, 1))
    p.material("Grey stucco", "plain_plaster", 2.0, color=(0.62, 0.66, 0.68, 1))
    p.material("Stone", "concrete", 2.4, color=(0.98, 0.95, 0.88, 1))
    for name, color in dict(Green=(0.30, 0.42, 0.36), Red=(0.52, 0.20, 0.17), Blue=(0.26, 0.33, 0.46), Cream=(0.80, 0.76, 0.66), Brown=(0.40, 0.29, 0.21), Black=(0.14, 0.14, 0.15)).items():
        p.material(f"{name} paint", "old_paint", 1.4, color=(*color, 1))
    p.material("Pole wood", "dark_wood", 0.75, 1.5, color=(0.92, 0.96, 1.0, 1))
    p.material("Boards", "planks", 2.1, color=(0.95, 1.0, 1.0, 1))
    p.material("Bark", "dark_wood", 0.75, 1.5, color=(0.70, 0.78, 0.84, 1))
    p.material("Dead grass", "dead_grass", 3.0)
    p.material("Earth", "dead_grass", 3.0, color=(0.52, 0.48, 0.46, 1))
    p.material("Signs", "signs", 1.0, roughness=0.55)
    p.material("Zinc", "scratched_metal", 1.5, color=(0.58, 0.60, 0.62, 1), extras=dict(metallic=0.8))
    p.material("Black iron", "scratched_metal", 1.5, color=(0.13, 0.13, 0.14, 1), extras=dict(metallic=0.3))
    p.material("Rusty iron", "brick_wall", 1.4, color=(0.62, 0.62, 0.62, 1))
    p.material("Hydrant paint", "old_paint", 1.0, color=(0.62, 0.17, 0.12, 1))
    p.material("Mailbox paint", "old_paint", 1.0, color=(0.20, 0.30, 0.50, 1))
    p.material("Road paint", "old_paint", 1.0, color=(0.70, 0.69, 0.64, 1))
    p.material("Yellow road paint", "old_paint", 1.0, color=(0.74, 0.56, 0.18, 1))
    p.material("Orange stripes", None, color=(0.80, 0.30, 0.08, 1), roughness=0.5)
    p.material("White stripes", None, color=(0.78, 0.77, 0.73, 1), roughness=0.5)
    p.material("Shop glass", None, color=(0.16, 0.19, 0.20, 0.52), roughness=0.05, blend=True, extras=dict(glassy=0.85))
    p.material("Dark glass", None, color=(0.055, 0.065, 0.075, 1), roughness=0.07)
    p.material("Inside", None, color=(0.10, 0.09, 0.085, 1), roughness=0.95, extras=dict(getsWet=0.0))
    p.material("Awning", "cloth", 0.6, color=(0.44, 0.17, 0.15, 1), two_sided=True)
    p.material("Green awning", "cloth", 0.6, color=(0.22, 0.34, 0.28, 1), two_sided=True)
    p.material("Curtain cloth", "cloth", 0.6, color=(0.74, 0.71, 0.63, 1), two_sided=True, extras=dict(getsWet=0.0))
    p.material("Lamp head", None, color=(0.74, 0.72, 0.64, 1), roughness=0.3, glow=(1.0, 0.76, 0.46), glow_strength=5.0)
    p.material("Warning lamp", None, color=(0.80, 0.36, 0.04, 1), roughness=0.25, glow=(1.0, 0.46, 0.06), glow_strength=1.6)
    p.material("Traffic red", None, color=(0.22, 0.02, 0.02, 1), roughness=0.2)
    p.material("Traffic yellow", None, color=(0.60, 0.34, 0.03, 1), roughness=0.2, glow=(1.0, 0.56, 0.08), glow_strength=1.2)
    p.material("Traffic green", None, color=(0.02, 0.16, 0.08, 1), roughness=0.2)
    p.material("Pages", None, color=(0.74, 0.72, 0.66, 1), roughness=0.9, two_sided=True)
    p.material("Leaves", None, color=(0.34, 0.22, 0.12, 1), roughness=0.9, two_sided=True)


# --- Houses. Their front is at z = 0 and looks along +Z. They stand on y = 0, from x = 0 to the right -------------------------

def upper_window(shape, x, y, w, h, frame, state, random):
    """state: open, curtain, blind or boards"""
    deep = 0.16
    for corner, right, up in (((x, y, -deep), (0, 0, deep), (0, h, 0)), ((x + w, y, 0), (0, 0, -deep), (0, h, 0))):
        shape.quad("Stone", corner, right, up)
    shape.quad("Stone", (x, y + h, 0), (w, 0, 0), (0, 0, -deep))
    shape.box("Stone", (x - 0.12, y - 0.13, -deep), (x + w + 0.12, y, 0.075), bevel=0.012)
    shape.box("Stone", (x - 0.14, y + h, -0.02), (x + w + 0.14, y + h + 0.22, 0.035), bevel=0.012, skip="-z")
    t = 0.055
    for (a, b), (c, d) in (((x, y), (x + t, y + h)), ((x + w - t, y), (x + w, y + h)), ((x + t, y), (x + w - t, y + t)), ((x + t, y + h - t), (x + w - t, y + h))):
        shape.box(frame, (a, b, -deep), (c, d, -deep + 0.06), skip="-z", bevel=0.005)
    shape.box(frame, (x + t, y + h / 2 - 0.025, -deep), (x + w - t, y + h / 2 + 0.025, -deep + 0.055), skip="-z", bevel=0.005)
    shape.box(frame, (x + w / 2 - 0.014, y + t, -deep), (x + w / 2 + 0.014, y + h - t, -deep + 0.03), skip="-z")
    shape.quad("Dark glass", (x + t, y + t, -deep + 0.012), (w - 2 * t, 0, 0), (0, h - 2 * t, 0))
    if state in ("curtain", "blind"):
        long = h - 2 * t if state == "curtain" else random.uniform(0.3, 0.75) * h
        shape.quad("Curtain cloth", (x + t, y + h - t - long, -deep + 0.0135), (w - 2 * t, 0, 0), (0, long, 0)) if state == "blind" else \
            [shape.quad("Curtain cloth", (x + t + s * (w - 2 * t - 0.26), y + t, -deep + 0.0135), (0.26, 0, 0), (0, long, 0)) for s in (0, 1)]
    if state == "boards":
        for k in range(int(h / 0.24)):
            tilt = random.normal(0, 0.03)
            yy = y + 0.13 + k * 0.24
            shape.beam("Boards", (x - 0.02, yy - tilt, -deep + 0.09), (x + w + 0.02, yy + tilt, -deep + 0.09), 0.025, 0.19)


def shop_front(shape, w, g, frame, sign, random, awning=None, papered=False):
    """The ground floor: posts, two show windows, a door that lies deeper, and a sign above"""
    post, base, top = 0.34, 0.52, g - 0.78
    door_w = 1.0
    mid = w / 2 + random.uniform(-0.12, 0.12) * w
    left, right = (post, mid - door_w / 2 - 0.12), (mid + door_w / 2 + 0.12, w - post)
    for x in (0.0, w - post):
        shape.box(frame, (x, 0, -0.15), (x + post, top, 0.05), grain=1, skip="-y-z", bevel=0.012)
        shape.box(frame, (x - 0.02, 0, -0.10), (x + post + 0.02, 0.30, 0.085), skip="-y-z", bevel=0.010)
        shape.panel(frame, (x + 0.06, 0.50, 0.0505), (post - 0.12, 0, 0), (0, top - 0.75, 0), deep=0.010, border=0.018, raised=0.02)
    for a, b in (left, right):
        shape.box(frame, (a, 0, -0.32), (b, base, -0.04), grain=0, skip="-y-z", bevel=0.008)
        count = max(int((b - a) / 0.9), 1)
        for k in range(count):
            shape.panel(frame, (a + (b - a) * k / count + 0.06, 0.10, -0.0395), ((b - a) / count - 0.12, 0, 0), (0, base - 0.18, 0), deep=0.012, border=0.018, raised=0.022)
        shape.box("Stone", (a - 0.01, base, -0.34), (b + 0.01, base + 0.04, 0.0), bevel=0.008, skip="-z")
        t = 0.05
        shape.quad("Shop glass", (a + t, base + 0.04 + t, -0.10), (b - a - 2 * t, 0, 0), (0, top - base - 0.04 - 2 * t, 0))
        for (x0, y0), (x1, y1) in (((a, base + 0.04), (a + t, top)), ((b - t, base + 0.04), (b, top)), ((a + t, base + 0.04), (b - t, base + 0.04 + t)), ((a + t, top - t), (b - t, top)), ((a + t, top - 0.55), (b - t, top - 0.51))):
            shape.box(frame, (x0, y0, -0.14), (x1, y1, -0.05), bevel=0.006)
        # What is in the window
        shape.level("Boards", base + 0.02, (a, -1.1), (b, -0.12))
        shape.wall("Inside", Z, -1.1, (a, base), (b, top))
        if papered:
            for k in range(int((b - a) / 0.62) + 1):
                x0 = a + t + k * 0.62
                x1 = min(x0 + 0.60, b - t)
                if x1 - x0 > 0.1 and random.random() < 0.9:
                    lean = random.normal(0, 0.03)
                    shape.quad("Pages", (x0, base + 0.10 + random.uniform(0, 0.12), -0.112), (x1 - x0, lean, 0), (0, top - base - 0.35 - random.uniform(0, 0.4), 0))
        else:
            x = a + 0.35
            while x < b - 0.3:
                kind = random.integers(0, 3)
                if kind == 0:
                    for k in range(int(random.integers(1, 4))):
                        shape.put(Things.carton(0.42 - 0.05 * k, 0.26, 0.32, int(random.integers(1, 9))), place((x, base + 0.02 + 0.26 * k, -0.62), random.uniform(-25, 25)))
                elif kind == 1:
                    shape.lathe("Curtain cloth", [(0.15, 0.0), (0.02, 0.05), (0.02, 0.55), (0.14, 0.62), (0.17, 0.85), (0.13, 1.05), (0.17, 1.22), (0.05, 1.30), (0.05, 1.36), (0.0, 1.38)], (x, base + 0.02, -0.55), sides=14)
                else:
                    shape.box("Brown paint", (x - 0.22, base + 0.02, -0.75), (x + 0.22, base + 0.62, -0.42), bevel=0.01)
                x += random.uniform(0.6, 1.1)
    # The door
    a, b, deep = left[1], right[0], -0.95
    shape.level("Paving", 0.02, (a, deep), (b, 0.0))
    for x, way in ((a, X), (b, -X)):
        shape.wall(frame, way, x, (deep, 0.0), (0.0, base))
        shape.wall("Dark glass", way, x, (deep, base), (0.0, top))
        shape.box(frame, (x - 0.03, base - 0.02, deep), (x + 0.03, base + 0.05, 0.0), bevel=0.006)
    shape.level(frame, top, (a, deep), (b, 0.0), up=False)
    shape.wall(frame, Z, deep, (a, 0.0), (b, top), [(mid - door_w / 2 + 0.10, mid + door_w / 2 - 0.10, 0.95, 2.02), (a + 0.08, b - 0.08, 2.28, top - 0.08)])
    shape.quad("Dark glass", (mid - door_w / 2 + 0.10, 0.95, deep - 0.02), (door_w - 0.2, 0, 0), (0, 1.07, 0))
    shape.quad("Dark glass", (a + 0.08, 2.28, deep - 0.02), (b - a - 0.16, 0, 0), (0, top - 2.36, 0))
    for (x0, y0), (x1, y1) in (((mid - door_w / 2, 0.02), (mid - door_w / 2 + 0.10, 2.16)), ((mid + door_w / 2 - 0.10, 0.02), (mid + door_w / 2, 2.16)), ((mid - door_w / 2 + 0.1, 2.02), (mid + door_w / 2 - 0.1, 2.16)), ((mid - door_w / 2 + 0.1, 0.02), (mid + door_w / 2 - 0.1, 0.95))):
        shape.box(frame, (x0, y0, deep), (x1, y1, deep + 0.045), skip="-z", bevel=0.006)
    Things.knob(shape, (mid + door_w / 2 - 0.05, 1.05, deep + 0.045), Z, "Zinc")
    # The sign, between two mouldings
    shape.box(frame, (0, top, -0.15), (w, g, 0.05), grain=0, skip="-z", bevel=0.006)
    shape.sweep(frame, [(0.0, 0.10), (0.13, 0.10), (0.15, 0.07), (0.13, 0.03), (0.07, 0.0), (0.0, 0.0)], [(-0.02, g, 0.05), (w + 0.02, g, 0.05)][::1], Y, caps=True)
    shape.sweep(frame, [(0.0, 0.05), (0.05, 0.05), (0.05, 0.02), (0.02, 0.0), (0.0, 0.0)], [(0.0, top - 0.02, 0.05), (w, top - 0.02, 0.05)], Y, caps=True)
    if sign is not None:
        wide = min(w - 0.6, 6.4)
        high = g - top - 0.16
        real = wide / high
        part = min(real / 8.0, 1.0)
        shape.quad("Signs", ((w - wide) / 2, top + 0.09, 0.0515), (wide, 0, 0), (0, high, 0), whole=(0.5 - part / 2 if part < 1 else 0.0, 1 - (sign + 1) / 8 + 0.004, part, 1 / 8 - 0.008))
    if awning:
        y1, y0, out = top + 0.02, top - 0.52, 1.25
        columns = 13
        xs = np.linspace(0.15, w - 0.15, columns)
        t = np.linspace(0, 1, 5)
        points = np.array([[(x, y1 + (y0 - y1) * s - 0.05 * math.sin(s * math.pi) - 0.02 * math.sin(k * math.pi / 3) ** 2 * s, 0.06 + out * s) for k, x in enumerate(xs)] for s in t])
        shape.sheet(awning, points[::-1])
        hang = np.array([[(x, y0 - 0.20 * s - 0.02 * abs(math.sin(k * math.pi / 2)), 0.06 + out) for k, x in enumerate(xs)] for s in (1.0, 0.0)])
        shape.sheet(awning, hang)
        for x in (xs[0], xs[-1]):
            shape.tube("Black iron", [(x, y0, 0.05 + out), (x, y0 - 0.25, 0.05)], 0.012, sides=6)


def cornice(shape, material, w, y, out=0.42):
    profile = [(0.0, 0.50), (out, 0.50), (out + 0.02, 0.44), (out - 0.04, 0.38), (out * 0.62, 0.30), (out * 0.55, 0.22), (out * 0.30, 0.18), (0.10, 0.10), (0.08, 0.0), (0.0, 0.0)]
    shape.sweep(material, profile, [(-0.03, y, 0.0), (w + 0.03, y, 0.0)], Y, caps=True)
    count = int(w / 0.42)
    for k in range(count):
        x = (k + 0.5) * w / count
        shape.box(material, (x - 0.06, y + 0.08, 0.02), (x + 0.06, y + 0.30, out * 0.72), skip="-z", bevel=0.01)


def house(w, floors, wall, frame, sign, seed, deep=11.0, awning=None, papered=False, top="cornice", ground=3.7, floor=3.1):
    """A shop with rooms above it"""
    shape = Shape(seed)
    random = np.random.default_rng(seed)
    high = ground + floors * floor + 0.75
    count = max(int(round((w - 0.8) / 1.75)), 2)
    step = w / count
    holes = [(0.0, w, -1.0, ground)]
    for f in range(floors):
        for k in range(count):
            x, y = (k + 0.5) * step - 0.52, ground + f * floor + 0.85
            holes.append((x, x + 1.04, y, y + 1.75))
            state = random.choice(["open", "curtain", "blind", "boards"], p=[0.40, 0.25, 0.25, 0.10])
            upper_window(shape, x, y, 1.04, 1.75, frame if frame != "Black paint" else "Cream paint", state, random)
    shape.wall(wall, Z, 0.0, (0, 0), (w, high), holes)
    shape.wall(wall, X, w, (-deep, 0), (0, high))
    shape.wall(wall, -X, 0.0, (-deep, 0), (0, high))
    shape.wall(wall, -Z, -deep, (0, 0), (w, high))
    shape.level("Inside", high - 0.5, (0, -deep), (w, 0))
    shape.box("Stone", (-0.03, high, -0.36), (w + 0.03, high + 0.09, 0.05), bevel=0.012)
    for x in (0.0, w - 0.33):
        shape.box("Stone", (x, high, -deep), (x + 0.33, high + 0.09, -0.36), bevel=0.012)
    shop_front(shape, w, ground, frame, sign, random, awning, papered)
    if top == "cornice":
        cornice(shape, frame if frame != "Black paint" else "Cream paint", w, high - 0.78)
    else:
        for k in range(3):                      # Rows of bricks that stand out
            shape.box(wall, (0, high - 0.70 + 0.13 * k, 0), (w, high - 0.63 + 0.13 * k, 0.035 + 0.02 * k), grain=0, skip="-z")
    for f in range(floors):
        shape.box("Stone", (0, ground + f * floor + 0.48, 0), (w, ground + f * floor + 0.58, 0.045), grain=0, skip="-z", bevel=0.01) if f else None
    x = w - 0.18                                # A pipe for the rain
    shape.tube("Zinc", [(x, high - 0.8, 0.10), (x, 0.35, 0.10), (x, 0.18, 0.18)], 0.045, sides=10)
    for y in np.arange(1.2, high - 1, 2.2):
        shape.box("Zinc", (x - 0.065, y - 0.02, 0), (x + 0.065, y + 0.02, 0.15))
    return shape


def fire_escape(shape, x, y0, floors, floor=3.1, w=2.6, out=1.05):
    """Iron stairs on a front"""
    iron = "Black iron"
    for f in range(floors):
        y = y0 + f * floor
        for k in range(15):
            shape.box(iron, (x + k * w / 14 - 0.012, y - 0.02, 0.0), (x + k * w / 14 + 0.012, y + 0.01, out))
        for z in (0.02, out):
            shape.beam(iron, (x, y - 0.03, z), (x + w, y - 0.03, z), 0.04, 0.05)
        for h in (0.5, 0.95):
            shape.tube(iron, [(x, y + h, 0.0), (x, y + h, out), (x + w, y + h, out), (x + w, y + h, 0.0)], 0.012, sides=5)
        for k in range(9):
            shape.tube(iron, [(x + k * w / 8, y, out), (x + k * w / 8, y + 0.95, out)], 0.008, sides=4)
        for s in (x, x + w):
            shape.beam(iron, (s, y - 0.04, out * 0.9), (s, y - 0.75, 0.0), 0.03, 0.03)
        if f + 1 < floors:
            a, b = vec(x + 0.25, y, out * 0.62), vec(x + w - 0.45, y + floor, out * 0.62)
            for z in (-0.28, 0.28):
                shape.beam(iron, a + Z * z, b + Z * z, 0.03, 0.12)
            for k in range(1, 12):
                p = a + (b - a) * k / 12
                shape.box(iron, p + vec(-0.10, -0.01, -0.28), p + vec(0.10, 0.01, 0.28))


# --- What stands in the street ------------------------------------------------------------------------------------------------

def street_lamp():
    """Its foot is at the origin, and its arm reaches along +Z"""
    shape = Shape(501)
    iron = "Black iron"
    shape.lathe(iron, [(0.17, 0.0), (0.17, 0.10), (0.13, 0.16), (0.12, 0.70), (0.09, 0.78), (0.065, 0.95), (0.045, 5.2), (0.0, 5.22)], sides=16, smooth=45)
    t = np.linspace(0, math.pi / 2, 10)
    shape.tube(iron, [(0, 4.9 + 0.75 * math.sin(a), 1.25 * (1 - math.cos(a))) for a in t] + [(0, 5.66, 1.55)], 0.032, sides=10)
    shape.tube(iron, [(0, 4.35, 0.04), (0, 5.05, 0.42)], 0.014, sides=6)
    shape.lathe(iron, [(0.21, 5.42), (0.20, 5.50), (0.10, 5.62), (0.05, 5.72), (0.0, 5.73)], (0, 0, 1.60), sides=20)
    shape.lathe("Lamp head", [(0.0, 5.22), (0.10, 5.24), (0.17, 5.32), (0.19, 5.42)], (0, 0, 1.60), sides=20, smooth=80)
    return shape


def power_pole(high=8.6):
    shape = Shape(502)
    shape.lathe("Pole wood", [(0.165, 0.0), (0.12, high), (0.0, high + 0.02)], sides=12, smooth=40)
    for y in (high - 0.45, high - 1.25):
        shape.beam("Pole wood", (-1.15, y, 0.14), (1.15, y, 0.14), 0.10, 0.12)
        for s in (-1, 1):
            shape.beam("Zinc", (s * 0.62, y - 0.02, 0.16), (0.0, y - 0.62, 0.12), 0.012, 0.035)
        for x in (-1.05, -0.45, 0.45, 1.05):
            shape.lathe("Brown paint", [(0.018, 0.06), (0.018, 0.10), (0.05, 0.12), (0.03, 0.15), (0.045, 0.17), (0.025, 0.20), (0.0, 0.21)], (x, y, 0.14), sides=10)
    shape.lathe("Zinc", [(0.0, 0.0), (0.21, 0.02), (0.22, 0.06), (0.22, 0.78), (0.23, 0.82), (0.0, 0.88)], (0, high - 2.6, 0.36), sides=18, smooth=45)
    for x in (-0.09, 0.09):
        shape.lathe("Brown paint", [(0.03, 0.0), (0.045, 0.05), (0.025, 0.09), (0.035, 0.12), (0.0, 0.16)], (x, high - 1.75, 0.36), sides=8)
    for k in range(9):
        shape.tube("Zinc", [(0.13 * (-1) ** k, 2.6 + k * 0.42, 0), (0.28 * (-1) ** k, 2.6 + k * 0.42, 0)], 0.010, sides=5)
    return shape


def hydrant():
    shape = Shape(503)
    m = "Hydrant paint"
    shape.lathe(m, [(0.17, 0.0), (0.17, 0.04), (0.115, 0.05), (0.110, 0.46), (0.135, 0.48), (0.135, 0.52), (0.115, 0.54), (0.09, 0.62), (0.035, 0.67), (0.035, 0.72), (0.0, 0.725)], sides=16, smooth=45)
    for way, r, long in ((X, 0.055, 0.20), (-X, 0.055, 0.20), (Z, 0.075, 0.21)):
        shape.lathe(m, [(r, 0.08), (r, long - 0.05), (r + 0.015, long - 0.05), (r + 0.015, long), (0.02, long + 0.005), (0.02, long + 0.03), (0.0, long + 0.03)], (0, 0.38, 0), way, sides=12, smooth=30)
    return shape


def mailbox():
    shape = Shape(504)
    m = "Mailbox paint"
    for x in (-0.20, 0.20):
        for z in (-0.18, 0.18):
            shape.box(m, (x - 0.02, 0, z - 0.02), (x + 0.02, 0.24, z + 0.02))
    shape.box(m, (-0.25, 0.20, -0.23), (0.25, 0.98, 0.23), skip="+y", bevel=0.01)
    t = np.linspace(0, math.pi, 13)
    arc = [(0.25, 0.98 + 0.23 * math.sin(a), 0.23 * math.cos(a)) for a in t]
    shape.sheet(m, np.array([[p, p - X * 0.5] for p in np.array(arc)])[::-1])
    for s in (-1, 1):
        shape.tile(m, [(s * 0.25, y, z) for _, y, z in arc], X * s)
    shape.box("Black iron", (-0.19, 1.045, 0.205), (0.19, 1.075, 0.235), bevel=0.004)
    shape.box("Pages", (-0.12, 0.62, 0.23), (0.12, 0.78, 0.234), skip="-z")
    return shape


def meter():
    shape = Shape(505)
    shape.tube("Zinc", [(0, 0, 0), (0, 1.10, 0)], 0.028, sides=10)
    shape.box("Black iron", (-0.055, 1.08, -0.045), (0.055, 1.26, 0.045), bevel=0.012)
    shape.lathe("Zinc", [(0.0, -0.045), (0.075, -0.045), (0.080, 0.0), (0.075, 0.045), (0.0, 0.045)], (0, 1.32, 0), Z, sides=18, smooth=40)
    shape.lathe("Dark glass", [(0.0, 0.046), (0.055, 0.046)][::-1], (0, 1.33, 0), Z, sides=16)
    return shape


def trash_can():
    shape = Shape(506)
    for k in range(22):
        a = k * 2 * math.pi / 22
        shape.beam("Black iron", (0.24 * math.cos(a), 0.06, 0.24 * math.sin(a)), (0.29 * math.cos(a), 0.82, 0.29 * math.sin(a)), 0.045, 0.008, up=(math.cos(a), 0, math.sin(a)))
    for y, r in ((0.07, 0.245), (0.42, 0.27), (0.82, 0.295)):
        shape.tube("Black iron", [(r * math.cos(a), y, r * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 25)[:-1]], 0.014, sides=5, closed=True)
    shape.lathe("Zinc", [(0.0, 0.08), (0.20, 0.08), (0.255, 0.80), (0.245, 0.80), (0.19, 0.55), (0.0, 0.55)], sides=20)
    return shape


def bench():
    shape = Shape(507)
    for x in (-0.75, 0.0, 0.75):
        shape.box("Black iron", (x - 0.02, 0, -0.20), (x + 0.02, 0.42, -0.15))
        shape.box("Black iron", (x - 0.02, 0, 0.16), (x + 0.02, 0.42, 0.21))
        shape.beam("Black iron", (x, 0.42, -0.22), (x, 0.42, 0.24), 0.04, 0.03)
        shape.beam("Black iron", (x, 0.40, -0.19), (x, 0.90, -0.32), 0.04, 0.03, up=(0, 0, 1))
    for z in (-0.13, -0.02, 0.09, 0.20):
        shape.box("Boards", (-0.90, 0.435, z - 0.045), (0.90, 0.465, z + 0.045), grain=0, bevel=0.006)
    for k in range(3):
        y = 0.56 + 0.13 * k
        shape.beam("Boards", (-0.90, y, -0.215 - 0.034 * k), (0.90, y, -0.215 - 0.034 * k), 0.028, 0.09, bevel=0.006)
    return shape


def barrier(w=2.4):
    """Two feet and two boards with stripes, and a lamp"""
    shape = Shape(508)
    for x in (-w / 2 + 0.18, w / 2 - 0.18):
        for s in (-1, 1):
            shape.beam("Boards", (x, 0.0, s * 0.38), (x, 1.06, s * 0.03), 0.09, 0.04, up=(0, 0, 1))
        shape.beam("Boards", (x + 0.05, 0.30, -0.28), (x + 0.05, 0.30, 0.28), 0.025, 0.09)
    for y in (0.62, 0.92):
        count = int(w / 0.16)
        shape.box("White stripes", (-w / 2, y - 0.10, 0.075), (w / 2, y + 0.10, 0.098), bevel=0.004)
        for k in range(count):
            a = -w / 2 + k * 2 * 0.16
            if a + 0.36 > w / 2:
                break
            shape.tile("Orange stripes", [(a, y - 0.099, 0.0985), (a + 0.16, y - 0.099, 0.0985), (a + 0.36, y + 0.099, 0.0985), (a + 0.20, y + 0.099, 0.0985)], Z)
    shape.box("Black iron", (w / 2 - 0.27, 1.02, -0.05), (w / 2 - 0.09, 1.12, 0.06), bevel=0.01)
    shape.lathe("Warning lamp", [(0.0, -0.035), (0.075, -0.034), (0.095, 0.0), (0.075, 0.034), (0.0, 0.035)], (w / 2 - 0.18, 1.21, 0.0), Z, sides=20, smooth=60)
    return shape


def traffic_light():
    """Hangs from a wire. Its origin is at the wire."""
    shape = Shape(509)
    shape.tube("Black iron", [(0, 0, 0), (0, -0.30, 0)], 0.018, sides=6)
    shape.box("Yellow road paint", (-0.15, -1.20, -0.13), (0.15, -0.30, 0.13), bevel=0.02)
    for way in (Z, -Z):
        for k, lamp in enumerate(("Traffic red", "Traffic yellow", "Traffic green")):
            at = vec(0, -0.46 - 0.29 * k, 0) + way * 0.13
            shape.lathe(lamp, [(0.105, 0.0), (0.08, 0.022), (0.0, 0.034)], at, way, sides=18, smooth=60)
            t = np.linspace(-0.25, math.pi + 0.25, 13)
            rows = [np.array([at + X * 0.122 * math.cos(a) * (1 if way is Z else -1) + Y * 0.122 * math.sin(a) + way * d for a in t]) for d in (0.0, 0.17)]
            shape.sheet("Black iron", np.array(rows), both=True)
    return shape


def tree(seed, high=6.0):
    """Without leaves"""
    shape = Shape(seed)
    random = np.random.default_rng(seed)

    def grow(start, way, length, thick, level):
        steps = 5 if level < 2 else 3
        points, radii = [start], [thick]
        at = start
        for k in range(steps):
            way = unit(way + random.normal(0, 0.11 + 0.03 * level, 3) + Y * (0.05 if level else 0.0))
            at = at + way * length / steps
            points.append(at)
            radii.append(thick * (1 - 0.42 * (k + 1) / steps))
        shape.tube("Bark", points, radii, sides=max(9 - 2 * level, 3), caps=False)
        if level >= 5 or thick < 0.004:
            return
        count = 2 if level == 0 else int(random.integers(2, 4))
        for c in range(count + (level > 0)):
            t = 1.0 if c < count else random.uniform(0.35, 0.8)
            i = min(int(t * steps), steps)
            aside = unit(np.cross(way, random.normal(size=3)))
            grow(points[i], unit(way * random.uniform(0.7, 1.1) + aside * random.uniform(0.5, 0.95)), length * random.uniform(0.62, 0.80), radii[i] * (0.80 if c < count else 0.5), level + 1)
    grow(vec(0, -0.05, 0), unit(vec(random.normal(0, 0.05), 1, random.normal(0, 0.05))), high * 0.34, 0.15, 0)
    return shape


# --- The ground --------------------------------------------------------------------------------------------------------------

def road_height(x):
    """A little higher in the middle, so that rain runs to the sides"""
    return 0.07 * (1 - (np.abs(x) / ROAD) ** 2)


def ground(p):
    shape = p.shape("Road")
    random = np.random.default_rng(31)
    # The end is broken: a line that goes back and forth
    xs = np.linspace(-ROAD, ROAD, 15)
    edge = END + np.cumsum(random.normal(0, 0.8, len(xs))) * 0.6 + random.normal(0, 0.55, len(xs))
    edge -= edge.mean() - END
    zs = np.concatenate([np.linspace(START, CROSS[1], 24), np.linspace(CROSS[1], CROSS[0], 7)[1:], np.linspace(CROSS[0], END + 4.0, 16)[1:]])
    points = np.array([[(x, road_height(x) * (0.0 if CROSS[0] < z < CROSS[1] else 1.0) + (0.035 if CROSS[0] < z < CROSS[1] else 0.0), z) for x in xs] for z in [*zs]] + [[(x, road_height(x) - 0.03, e) for x, e in zip(xs, edge)]])
    shape.sheet("Asphalt", points, uv=np.stack([points[..., 0] + 0.9, -points[..., 2]], -1))
    rim = points[-1]
    for thick, material, z_in in ((0.0, "Asphalt", 0.0), (0.16, "Concrete", 0.05), (0.42, "Earth", 0.25)):
        low = {0.0: 0.16, 0.16: 0.42, 0.42: 14.0}[thick]
        next_in = {0.0: 0.05, 0.05: 0.25, 0.25: 1.6}[z_in]
        wall = np.array([[q + vec(0, -low, next_in + 0.12 * random.normal() * (low > 1)) for q in rim], [q + vec(0, -thick, z_in) for q in rim]])
        shape.sheet(material, wall)
    for side in (-1, 1):
        xs2 = np.linspace(side * ROAD, side * FAR, 12)
        zs2 = np.linspace(CROSS[1], CROSS[0], 9)
        points = np.array([[(x, 0.035 + 0.0 * z, z) for x in (xs2 if side > 0 else xs2[::-1])] for z in zs2])
        shape.sheet("Asphalt", points, uv=np.stack([points[..., 0] + 0.9, -points[..., 2] + 1.7], -1))

    walk = p.shape("Pavement")
    curb = p.shape("Curb")

    def slab(x0, x1, z0, z1):
        walk.level("Paving", CURB, (min(x0, x1), min(z0, z1)), (max(x0, x1), max(z0, z1)))

    def stones(a, b, out):
        """A row of curbstones from a to b. out: to the road"""
        a, b, out = vec(a), vec(b), vec(out)
        length = np.linalg.norm(b - a)
        count = max(int(length / 1.0), 1)
        way = (b - a) / count
        for k in range(count):
            c = a + way * (k + 0.004)
            low, high = np.minimum(c, c + way * 0.992 - out * 0.17), np.maximum(c, c + way * 0.992 - out * 0.17)
            curb.box("Curb", low - Y * 0.12, high + Y * (CURB + 0.004 + random.normal(0, 0.002)), bevel=0.018, skip="-y")
    for side in (-1, 1):
        for z0, z1 in ((START, CROSS[1]), (CROSS[0], END + 1.0 * side)):
            slab(side * (ROAD + 0.17), side * FACE, z0, z1)
            stones((side * ROAD, 0, z0), (side * ROAD, 0, z1), (-side, 0, 0))
        for z0, z1, out in ((CROSS[1] + SIDE, CROSS[1], -1), (CROSS[0], CROSS[0] - SIDE, 1)):
            near = z1 if out < 0 else z0
            slab(side * FACE, side * FAR, z0 if out < 0 else z0 - 0.17, z1 + 0.17 if out < 0 else z1)
            stones((side * ROAD, 0, near), (side * FAR, 0, near), (0, 0, out))
        # Below the broken pavement
        x0, x1 = sorted((side * ROAD, side * (FACE + 7.0)))
        z = END + 1.0 * side
        walk.wall("Concrete", -Z, z, (x0, CURB - 0.25), (x1, CURB))
        walk.wall("Earth", -Z, z + 0.15, (x0, -14.0), (x1, CURB - 0.25))
        walk.level("Dead grass", CURB - 0.02, (min(side * FACE, side * 26), END + 1.0 * side), (max(side * FACE, side * 26), -52.0))
    for side, z, w in ((-1, 0.4, 5.2), (1, -39.0, 6.0)):                         # Two gaps between the houses
        x0, x1 = sorted((side * FACE, side * 24))
        walk.level("Dead grass", CURB - 0.015, (x0, z - w / 2 - 0.3), (x1, z + w / 2 + 0.3))

    paint = p.shape("Lines on the road")

    def line(x, z0, z1, w, material):
        """Worn away in places"""
        z = z0
        while z > z1 + 0.05:
            long = min(random.uniform(0.5, 2.4), z - z1)
            if random.random() < 0.88:
                a, b = random.normal(0, 0.006, 2)
                y = float(road_height(x)) + 0.004
                paint.quad(material, (x - w / 2 + a, y, z), (w, 0, 0), (0, 0, -(long - random.uniform(0.0, 0.06))))
            z -= long
    for z0, z1 in ((START, CROSS[1] + 3.6), (CROSS[0] - 3.6, END + 3.2)):
        for x in (-0.11, 0.11):
            line(x, z0, z1, 0.10, "Yellow road paint")
    for z in (CROSS[1] + 2.9, CROSS[0] - 2.9):                                      # Where people cross
        for k in range(12):
            x = -ROAD + 0.55 + k * 0.67
            for m in range(4):
                if random.random() < 0.9:
                    paint.quad("Road paint", (x + random.normal(0, 0.01), float(road_height(x + 0.17)) + 0.004, z + 0.9 - m * 0.45), (0.34, 0, 0), (0, 0, -0.45 + random.uniform(0.0, 0.05)))
    for side in (-1, 1):                                                              # Parking places
        for z in np.arange(START - 3, CROSS[1] + 8, -6.2):
            for m in range(3):
                x = side * (ROAD - 0.35 - m * 0.62)
                paint.quad("Road paint", (x - 0.29, float(road_height(x)) + 0.004, z + 0.05), (0.58, 0, 0), (0, 0, -0.10))

    iron = p.shape("Manholes")
    for x, z in ((1.7, 3.0), (-1.4, -24.0), (1.5, -41.0)):
        y = float(road_height(x)) if not CROSS[0] < z < CROSS[1] else 0.035
        iron.lathe("Rusty iron", [(0.40, 0.0), (0.40, 0.012), (0.345, 0.014), (0.34, 0.006), (0.33, 0.012), (0.0, 0.013)], (x, y, z), sides=32, smooth=15)
        for a in range(-2, 3):
            for b in range(-2, 3):
                if abs(a) + abs(b) < 4:
                    iron.box("Rusty iron", (x + a * 0.11 - 0.035, y + 0.012, z + b * 0.11 - 0.035), (x + a * 0.11 + 0.035, y + 0.020, z + b * 0.11 + 0.035), skip="-y")
    for side in (-1, 1):
        for z in (10.0, -14.0, -34.0):
            x = side * (ROAD - 0.26)
            iron.box("Rusty iron", (x - 0.25, -0.02, z - 0.42), (x + 0.25, 0.028, z + 0.42), skip="-y", bevel=0.01)
            for k in range(9):
                iron.box("Inside", (x - 0.19, 0.0281, z - 0.35 + k * 0.083), (x + 0.19, 0.0286, z - 0.31 + k * 0.083), skip="-y")


# --- All of it ----------------------------------------------------------------------------------------------------------------

def build():
    p = Place("Street")
    materials(p)
    ground(p)

    # The rows of houses: width, floors, wall, colour of the shop, sign, more. None is a gap
    left = [(8.4, 2, "Brown bricks", "Green paint", 0, {}), (7.6, 1, "Stucco", "Red paint", 1, dict(awning="Awning", top="rows")), (5.2, None), (7.0, 2, "Red bricks", "Black paint", 6, {}), (9.0, 2, "Pale bricks", "Brown paint", 4, dict(papered=True))]
    right = [(7.8, 1, "Red bricks", "Blue paint", 2, dict(top="rows")), (8.6, 2, "Grey stucco", "Cream paint", 3, dict(awning="Green awning")), (9.2, 2, "Brown bricks", "Red paint", 5, dict(papered=True)), (11.6, 3, "Red bricks", "Green paint", 7, {})]
    left_far = [(8.0, 2, "Red bricks", "Cream paint", 3, dict(papered=True)), (7.2, 1, "Grey stucco", "Black paint", None, dict(top="rows")), (6.6, 2, "Brown bricks", "Blue paint", 5, {})]
    right_far = [(5.8, 2, "Pale bricks", "Green paint", 6, {}), (6.0, None), (10.0, 2, "Brown bricks", "Brown paint", 7, dict(papered=True))]
    seed = 520
    for side, row, start in ((-1, left, START - 6.0), (1, right, START - 6.6), (-1, left_far, CROSS[0] - SIDE), (1, right_far, CROSS[0] - SIDE)):
        z = start
        total = sum(one[0] for one in row)
        if start > 0:                             # The last house ends at the pavement of the crossing
            z = CROSS[1] + SIDE + total
        for one in row:
            if one[1] is not None:
                w, floors, wall, frame, sign, more = one
                seed += 1
                shape = house(w, floors, wall, frame, sign, seed, **more)
                if floors == 3:
                    fire_escape(shape, 1.2, 3.7 + 0.5, 3)
                where = place((side * FACE, CURB, z if side < 0 else z - w), 90 if side < 0 else -90)
                p.thing(f"House | {seed - 520}", shape, where)
            z -= one[0]
    # Behind the crossing, to both sides, more walls that only the fog knows
    for k, (x, z, w, d, h, wall) in enumerate(((20, -13, 14, 9, 7.5, "Brown bricks"), (36, -12, 12, 10, 10.5, "Red bricks"), (-20, -12.5, 13, 10, 8.0, "Red bricks"), (-35, -13, 12, 9, 6.5, "Stucco"), (22, -36, 12, 11, 9.0, "Pale bricks"), (37, -36, 14, 11, 7.0, "Brown bricks"), (-22, -36, 14, 11, 10.5, "Brown bricks"), (-37, -36, 12, 11, 7.5, "Grey stucco"))):
        shape = p.shape("Houses | behind")
        front = -Z if z > -20 else Z
        face = z - d / 2 * 0 if z > -20 else z
        low, high = (x - w / 2, 0.0), (x + w / 2, h)
        at = CROSS[1] + SIDE if z > -20 else CROSS[0] - SIDE
        holes = []
        for f in range(int((h - 1.2) / 3.0)):
            for n in range(int(w / 2.6)):
                xx, yy = x - w / 2 + (n + 0.5) * w / int(w / 2.6) - 0.5, 1.0 + f * 3.0
                holes.append((xx, xx + 1.0, yy, yy + 1.6))
        shape.wall(wall, front, at, low, high, holes)
        for a, b, c, e in holes:
            shape.quad("Dark glass", (a, c, at - front[2] * 0.12) if front[2] > 0 else (b, c, at - front[2] * 0.12), (b - a, 0, 0) if front[2] > 0 else (a - b, 0, 0), (0, e - c, 0))
            shape.box("Stone", (a - 0.1, c - 0.12, at - front[2] * 0.12), (b + 0.1, c, at + front[2] * 0.07))
        back = at - front[2] * d
        for x0, way in ((x - w / 2, -X), (x + w / 2, X)):
            shape.wall(wall, way, x0, (min(at, back), 0.0), (max(at, back), h))
        shape.box("Stone", (x - w / 2 - 0.05, h, min(at, back)), (x + w / 2 + 0.05, h + 0.12, max(at, back) + 0.0), bevel=0.01)

    # In the gaps: a fence of boards, and trees behind it
    fence = p.shape("Fences")
    random = np.random.default_rng(77)
    for side, z, w in ((-1, 0.4, 5.2), (1, -39.0, 6.0)):
        x = side * (FACE + 0.35)
        for k in range(int(w / 0.155)):
            zz = z - w / 2 + 0.08 + k * 0.155
            if random.random() < 0.06:
                continue
            piece = Shape(int(random.integers(1 << 30)))
            high = 1.75 + random.normal(0, 0.03)
            piece.box("Boards", (-0.011, 0, -0.070), (0.011, high, 0.070), grain=1)
            fence.put(piece, place((x, CURB - 0.02, zz), 0, random.normal(0, 1.2)))
        for y in (0.45, 1.40):
            fence.beam("Boards", (x + side * 0.03, CURB + y, z - w / 2), (x + side * 0.03, CURB + y, z + w / 2), 0.035, 0.09)
    for k, (x, z, high) in enumerate(((-FACE - 3.4, 0.2, 8.4), (FACE + 3.8, -39.4, 9.0), (-FACE - 2.6, -54.0, 7.0), (FACE + 6.0, -54.6, 8.0), (-ROAD - 0.95, -44.5, 5.6), (ROAD + 0.95, 12.6, 5.4), (-15.0, -18.9, 5.6), (17.0, -29.2, 5.8))):
        p.thing(f"Soft | Tree {k}", tree(601 + k, high), place((x, CURB, z)))

    # Lamps, poles and wires
    for k, (side, z) in enumerate(((-1, 13.0), (1, 1.0), (-1, -11.0), (1, -17.4), (-1, -30.8), (1, -45.0))):
        p.thing(f"Street lamp {k}", street_lamp(), place((side * (ROAD + 0.42), CURB, z), 90 if side < 0 else -90), kind="Street lamp")
        p.light("street lamp", (side * (ROAD + 0.42 - 1.60), CURB + 5.15, z))
    poles = [(FACE - 0.40, z) for z in (24.0, 6.0, -14.5, -33.0, -50.0)]
    for k, (x, z) in enumerate(poles):
        p.thing(f"Pole {k}", power_pole(), place((x, CURB, z), 0, 0.6 * math.sin(k * 2.1), 0.8 * math.cos(k * 1.7)), kind="Pole")
    wires = p.shape("Soft | Wires")
    for (xa, za), (xb, zb) in zip(poles, poles[1:]):
        for y in (8.6 - 0.45, 8.6 - 1.25):
            for x in (-1.05, -0.45, 0.45, 1.05):
                t = np.linspace(0, 1, 13)
                sag = 0.42 + 0.10 * math.sin(xa + za + x * 3 + y)
                wires.tube("Black iron", np.stack([xa + (xb - xa) * t + x, CURB + y + 0.21 - 4 * sag * t * (1 - t), za + (zb - za) * t + 0.14], 1), 0.009, sides=4, caps=False)
    for z, y in ((3.2, 5.0), (-31.5, 5.4)):                                     # To the houses on the other side
        t = np.linspace(0, 1, 15)
        wires.tube("Black iron", np.stack([FACE - 0.4 + (-2 * FACE + 0.3) * t, 7.4 + (y + 1.3 - 7.4) * t - 1.6 * t * (1 - t), np.full(15, z)], 1), 0.010, sides=4, caps=False)
    high = 6.4
    t = np.linspace(0, 1, 17)
    a, b = vec(-ROAD - 0.6, high, -19.4), vec(ROAD + 0.6, high, -28.6)
    wires.tube("Black iron", a + (b - a) * t[:, None] - Y * (1.6 * t * (1 - t))[:, None], 0.011, sides=5, caps=False)
    for end in (a, b):
        p.shape("Posts").lathe("Zinc", [(0.13, 0.0), (0.13, 0.05), (0.075, 0.06), (0.06, high + 0.15), (0.0, high + 0.17)], (end[0], CURB, end[2]), sides=12, smooth=40)
    p.thing("Swing | traffic light", traffic_light(), place((a + b) / 2 - Y * 0.40, 8))

    # Small things
    p.thing("Hydrant", hydrant(), place((ROAD + 0.50, CURB, -4.6), -90))
    p.thing("Mailbox", mailbox(), place((-ROAD - 0.55, CURB, -15.6), 90))
    for k, z in enumerate(np.arange(START - 6.1, CROSS[1] + 8, -6.2)):
        for side in (-1, 1):
            p.thing(f"Meter {k} {side}", meter(), place((side * (ROAD + 0.40), CURB, z), 90 * side), kind="Meter")
    for k, (x, z) in enumerate(((ROAD + 0.62, -15.9), (-ROAD - 0.60, 5.2), (-ROAD - 0.62, -33.2))):
        p.thing(f"Trash can {k}", trash_can(), place((x, CURB, z)), kind="Trash can")
    p.thing("Bench 0", bench(), place((FACE - 0.55, CURB, 9.0), -90), kind="Bench")
    p.thing("Bench 1", bench(), place((-FACE + 0.55, CURB, -47.0), 90), kind="Bench")
    for k, (x, z, yaw) in enumerate(((-2.7, END + 4.4, 6), (0.1, END + 4.0, -3), (2.8, END + 4.9, 11))):
        p.thing(f"Barrier {k}", barrier(), place((x, float(road_height(x)) - 0.02, z), yaw), kind="Barrier")
        at = place((x, 0, z), yaw) @ vec(1.02, 1.21, 0.12, 1.0)
        p.light("warning", at[:3])
    litter = p.shape("Soft | Litter")
    from Hallway import crumpled, loose_page
    for k in range(26):
        side = random.choice((-1, 1))
        x = side * (ROAD - random.exponential(0.5) - 0.1)
        z = random.uniform(-52, 20)
        (crumpled if k % 3 == 0 else loose_page)(litter, (x, max(float(road_height(x)), 0) + 0.004, z), *((random.uniform(0.03, 0.05), k) if k % 3 == 0 else (random.uniform(0, 360), 0.21, 0.29, k)))
    for k in range(420):                                                                  # Leaves, mostly at the curb and below the trees
        side = random.choice((-1, 1))
        x, z = side * (ROAD - random.exponential(0.35)), random.uniform(-54, 22)
        y = float(road_height(np.clip(x, -ROAD, ROAD))) + 0.006
        turned = turn(random.uniform(0, 360))
        size = random.uniform(0.025, 0.05)
        a, b, c, d = (turned @ vec(*q) * size + vec(x, y, z) for q in ((-1, 0.1, 0), (0, 0.5 * random.random(), 0.55), (1, 0.2, 0), (0, 0.4 * random.random(), -0.55)))
        normal = unit(np.cross(b - a, d - a))
        if normal[1] < 0:
            b, d, normal = d, b, -normal
        litter.add("Leaves", [a, b, c, d], [normal] * 4, [(0, 0)] * 4, [(0, 1, 2), (0, 2, 3)])
    return p
