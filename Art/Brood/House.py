"""The house that the children live in, inside and outside: python Make.py House [--quick]

Everything is made from numbers, without Blender. The plan is at the top: rooms, doors and windows. Below are the shell (walls,
floors, mouldings, stairs), the outside, and what time did to it. Furniture is in HouseThings.py, the tools are in HouseShapes.py,
and the pictures in HousePictures.py.

Axes are the engine's: X to the street, Y up, Z to the left of somebody who looks out of the front door. The origin is on the
ground in the middle of the walls. Names say what a thing is for, and the game finds everything by them. See README.md."""

import math

import numpy as np

import HousePictures
import HouseThings as Things
from Glb import Glb
from HouseShapes import SCALE, Shape, X, Y, Z, place, turn, unit, vec

# --- The plan, in metres ---------------------------------------------------------------------------------------------

OUT_X, OUT_Z, THICK = 4.5, 4.75, 0.25                 # Half the size outside, and the outer walls
IN_X, IN_Z = OUT_X - THICK, OUT_Z - THICK
F0, C0 = 0.45, 3.20                                   # Floor and ceiling below
F1, C1 = 3.50, 6.12                                   # and above
EAVE, PITCH = 6.42, math.tan(math.radians(35.0))      # Where the roof lies on the walls, and how steep it is
RIDGE = EAVE + OUT_Z * PITCH
STAIR_LOW, STAIR_HIGH = -4.50, -3.42                  # The strip for the stairs (Z)
HALL_LOW = -3.30
STEPS, TREAD, FOOT = 17, 0.225, -2.90                 # The stairs begin at X = FOOT and go up towards the street, steep as in old houses
RISE = (F1 - F0) / STEPS
WELL = (-2.55, 0.70)                                  # Where one can look from one floor to the other (X)
SIDE = (-2.00, -1.85)                                 # The wall between bathroom and bedroom (X)
DOOR_W, DOOR_H = 1.20, 2.25
LINING = 0.03
SUNLIGHT = unit(vec(0.81, -0.55, -0.23))              # The way it goes in the street of the Matriarch: in at the back
CASING = 0.112


class Room:
    def __init__(self, name, x, z, y, paper="Wallpaper", dado="low", floor="Planks", grain="x", ceiling="Ceiling", cornice=True, skip=(), shade=1.0):
        self.name, self.x, self.z, self.y = name, x, z, y
        self.paper, self.dado, self.floor, self.grain, self.ceiling, self.cornice, self.skip, self.shade = paper, dado, floor, grain, ceiling, cornice, skip, shade


ROOMS = [
    Room("Hallway below", (-IN_X, IN_X), (HALL_LOW, -1.00), (F0, C0), skip=("-z",)),
    Room("Living room", (-0.35, IN_X), (-0.85, IN_Z), (F0, C0), "Living paper", "tall", grain="z"),
    Room("Kitchen", (-IN_X, -0.50), (-0.85, IN_Z), (F0, C0), "Plaster", "tiles", "Floor tiles", cornice=False),
    Room("Cloakroom", (0.85, IN_X), (STAIR_LOW, STAIR_HIGH), (F0, C0), "Wallpaper", "low"),
    Room("Hallway above", (-IN_X, IN_X), (HALL_LOW, -0.70), (F1, C1)),
    Room("Landing", (WELL[1], 2.10), (STAIR_LOW, STAIR_HIGH), (F1, C1), skip=("-x",)),
    Room("Linen closet", (2.25, IN_X), (STAIR_LOW, STAIR_HIGH), (F1, C1), "Plaster", "none", cornice=False, shade=1.3),
    Room("Broom closet", (-IN_X, -2.70), (STAIR_LOW, STAIR_HIGH), (F1, C1), "Plaster", "none", cornice=False, shade=1.3),
    Room("Child's room", (1.60, IN_X), (-0.55, IN_Z), (F1, C1), "Star paper", "white"),
    Room("Bedroom", (SIDE[1], 1.45), (-0.55, IN_Z), (F1, C1), "Bedroom paper", "low", grain="z"),
    Room("Bathroom", (-IN_X, SIDE[0]), (-0.55, 2.30), (F1, C1), "Plaster", "tiles", "Floor tiles", cornice=False),
    Room("Dressing room", (-IN_X, SIDE[0]), (2.45, IN_Z), (F1, C1), "Bedroom paper", "base", cornice=False, shade=1.3),
]


class Opening:
    """A hole in a wall. across: 0 for a wall that one walks through along X, and 2 along Z. wall: where that wall begins and ends.
    along: from and to, clear of the frame. y: bottom and top"""

    def __init__(self, name, kind, across, wall, along, y, **more):
        self.name, self.kind, self.across, self.wall, self.along, self.y = name, kind, across, wall, along, y
        self.more = more

    def hole(self, more=0.5 * LINING):
        low = self.y[0] - (0.10 if self.kind in ("door", "arch") else more)
        return self.along[0] - more, self.along[1] + more, low, self.y[1] + more


FRONT, BACK, LEFT, RIGHT = (IN_X, OUT_X), (-OUT_X, -IN_X), (IN_Z, OUT_Z), (-OUT_Z, -IN_Z)
HALL_DOOR_BELOW, HALL_DOOR_ABOVE, STAIR_WALL = (-1.00, -0.85), (-0.70, -0.55), (STAIR_HIGH, HALL_LOW)


def door(name, across, wall, start, floor, hinge, to, angle, width=DOOR_W, height=DOOR_H, leaf="Panel"):
    """hinge: "low" or "high" end of the opening. to: 1 or -1, the side it opens to. angle: how far, in degrees"""
    return Opening(name, "door", across, wall, (start, start + width), (floor, floor + height), hinge=hinge, to=to, angle=angle, leaf=leaf)


def window(name, across, wall, middle, width, bottom, height, **more):
    return Opening(name, "window", across, wall, (middle - width / 2, middle + width / 2), (bottom, bottom + height), **more)


OPENINGS = [
    door("Front", 0, FRONT, -2.60, F0, "high", -1, 100, leaf="Front"),
    door("Back", 0, BACK, 0.10, F0, "low", 1, 95, leaf="Back"),
    door("Living room", 2, HALL_DOOR_BELOW, 1.60, F0, "high", 1, 158),
    door("Kitchen", 2, HALL_DOOR_BELOW, -3.00, F0, "high", 1, 158),
    door("Cupboard under the stairs", 2, STAIR_WALL, -0.22, F0, "high", 1, 105, 0.90, 1.92, "Small"),
    door("Child's room", 2, HALL_DOOR_ABOVE, 2.70, F1, "high", 1, 95),
    door("Bedroom", 2, HALL_DOOR_ABOVE, 0.05, F1, "high", 1, 97),
    door("Bathroom", 2, HALL_DOOR_ABOVE, -3.85, F1, "low", 1, 93),
    door("Stairs", 2, STAIR_WALL, 0.80, F1, "high", 1, 100),
    door("Broom closet", 2, STAIR_WALL, -4.00, F1, "low", 1, 100, 0.90, 1.98, "Small"),
    door("Linen closet", 0, (2.10, 2.25), -4.40, F1, "low", 1, 88, 0.88, 1.98, "Small"),
    door("Dressing room", 0, SIDE, 2.85, F1, "high", 1, 100),
    door("Bathroom back", 2, (2.30, 2.45), -3.24, F1, "high", -1, 92, 1.00),
    Opening("Cloakroom", "arch", 2, STAIR_WALL, (1.20, 3.80), (F0, F0 + DOOR_H)),
    Opening("Kitchen arch", "arch", 0, (-0.50, -0.35), (2.95, 4.15), (F0, F0 + DOOR_H)),
    window("Hallway above", 0, BACK, -2.00, 0.94, F1 + 0.66, 1.62, blinds=True, panes=(3, 2)),
    window("Hallway above front", 0, FRONT, -2.00, 0.94, F1 + 0.70, 1.55, shutters=True, curtain=True),
    window("Child's room", 0, FRONT, 1.95, 2.30, F1 + 0.55, 1.78, sashes=3, shutters=True),
    window("Bedroom", 2, LEFT, -0.30, 1.20, F1 + 0.70, 1.55, shutters=True, curtain=True),
    window("Bathroom", 0, BACK, 0.75, 0.70, F1 + 1.20, 0.95, milky=True),
    window("Stairs", 2, RIGHT, -0.75, 0.84, F1 + 0.35, 1.60, shutters=True),
    window("Linen closet", 0, FRONT, -3.95, 0.46, F1 + 1.00, 1.00, sashes=1, milky=True),
    window("Living room front", 0, FRONT, 1.95, 2.30, F0 + 0.60, 1.72, sashes=3, shutters=True, curtain=True),
    window("Living room side", 2, LEFT, 0.50, 0.94, F0 + 0.75, 1.55, shutters=True, curtain=True),
    window("Kitchen sink", 0, BACK, 2.90, 1.20, F0 + 1.12, 1.15, curtain="half"),
    window("Kitchen side", 2, LEFT, -2.60, 0.94, F0 + 1.12, 1.15, shutters=True),
    window("Hallway below", 0, BACK, -2.15, 0.90, F0 + 0.75, 1.55, curtain=True),
    window("Cloakroom", 0, FRONT, -3.95, 0.46, F0 + 0.95, 1.10, sashes=1, milky=True),
]


# --- What things are made of -------------------------------------------------------------------------------------------

# Name: (sheet of pictures, how many metres one repeat is wide and high, more for Glb.material)
MATERIALS = {
    "Wallpaper": ("Flower_Paper", 1.5, 1.5, {}),
    "Living paper": ("Quiet_Paper", 1.0, 1.0, dict(color=(0.60, 0.30, 0.30, 1))),
    "Bedroom paper": ("Quiet_Paper", 1.0, 1.0, dict(color=(0.42, 0.44, 0.64, 1))),
    "Star paper": ("Star_Paper", 1.0, 1.0, dict(color=(0.80, 0.80, 0.86, 1))),
    "Plaster": ("Plaster", 1.5, 1.5, {}),
    "Ceiling": ("Ceiling", 2.6, 2.6, {}),
    "Flakes": ("Ceiling", 2.6, 2.6, dict(two_sided=True)),
    "Dark wood": ("Dark_Wood", 0.75, 1.5, {}),
    "Light wood": ("Dark_Wood", 0.75, 1.5, dict(color=(1.0, 1.0, 1.0, 1), brighter=1.0)),
    "White wood": ("Painted_Wood", 0.55, 0.55, dict(color=(0.86, 0.84, 0.82, 1))),
    "Green wood": ("Painted_Wood", 0.55, 0.55, dict(color=(0.48, 0.60, 0.56, 1))),
    "Blue wood": ("Painted_Wood", 0.55, 0.55, dict(color=(0.42, 0.46, 0.70, 1))),
    "Red wood": ("Painted_Wood", 0.55, 0.55, dict(color=(0.72, 0.30, 0.24, 1))),
    "Planks": ("Planks", 2.1, 2.1, {}),
    "Runner": ("Runner", 1.7, 1.7, {}),
    "Rug": ("Runner", 2.3, 2.3, dict(color=(0.96, 0.62, 0.60, 1))),
    "Floor tiles": ("Floor_Tiles", 1.2, 1.2, {}),
    "Wall tiles": ("Wall_Tiles", 0.9, 0.9, {}),
    "Paper": ("Paper", 0.5, 0.5, dict(two_sided=True, extras=dict(translucency=0.5, translucencyColor=[1.0, 0.72, 0.42], thinness=0.6, translucencyDepth=0.01))),
    "Torn paper": ("Torn", 1.0, 1.0, dict(cutoff=0.5, two_sided=True, extras=dict(translucency=0.5, translucencyColor=[1.0, 0.72, 0.42], thinness=0.6, translucencyDepth=0.01))),
    "Bare wall": ("Torn", 1.0, 1.0, dict(blend=True)),
    "Linen": ("Cloth", 0.42, 0.42, dict(color=(0.86, 0.82, 0.78, 1))),
    "Dark cloth": ("Cloth", 0.42, 0.42, dict(color=(0.24, 0.22, 0.34, 1))),
    "Brown cloth": ("Cloth", 0.42, 0.42, dict(color=(0.44, 0.31, 0.27, 1))),
    "Red cloth": ("Cloth", 0.42, 0.42, dict(color=(0.60, 0.20, 0.18, 1), two_sided=True)),
    "Blue cloth": ("Cloth", 0.42, 0.42, dict(color=(0.30, 0.36, 0.60, 1), two_sided=True)),
    "Curtain": ("Cloth", 0.6, 0.6, dict(color=(0.80, 0.62, 0.50, 1), two_sided=True, extras=dict(translucency=0.9, translucencyColor=[1.0, 0.55, 0.28], thinness=0.55, translucencyDepth=0.01))),
    "Lamp shade": ("Cloth", 0.42, 0.42, dict(color=(0.84, 0.66, 0.46, 1), two_sided=True)),
    "Blinds": ("Painted_Wood", 0.75, 0.75, dict(color=(0.62, 0.50, 0.38, 1), two_sided=True, extras=dict(translucency=0.25, translucencyColor=[1.0, 0.6, 0.3], thinness=0.35, translucencyDepth=0.01))),
    "Siding": ("Siding", 1.2, 1.2, dict(color=(0.300, 0.262, 0.420, 1))),
    "Trim": ("Siding", 1.2, 1.2, dict(color=(0.440, 0.450, 0.585, 1))),
    "Shutters": ("Siding", 1.2, 1.2, dict(color=(0.205, 0.140, 0.290, 1))),
    "Roof": ("Shingles", 1.6, 1.6, dict(color=(0.265, 0.190, 0.370, 1))),
    "Bricks": ("Bricks", 0.96, 0.96, dict(color=(0.80, 0.74, 0.92, 1))),
    "Dark bricks": ("Bricks", 0.96, 0.96, dict(color=(0.36, 0.32, 0.34, 1))),
    "Stone": ("Plaster", 1.5, 1.5, dict(color=(0.60, 0.60, 0.78, 1))),
    "Photographs": ("Photographs", 1.0, 1.0, dict(roughness=0.55)),
    "Picture glass": ("Cracked_Glass", 1.0, 1.0, dict(color=(0.95, 0.93, 0.90, 0.62), roughness=0.08, blend=True, extras=dict(glassy=0.5))),
    "Window glass": ("Window_Dirt", 1.0, 1.0, dict(color=(0.52, 0.47, 0.44, 0.50), roughness=0.16, blend=True, two_sided=True, extras=dict(glassy=0.35))),
    "Milky glass": ("Window_Dirt", 1.0, 1.0, dict(color=(0.86, 0.82, 0.78, 1.0), roughness=0.5, blend=True, two_sided=True,
                                                  extras=dict(glassy=0.0, translucency=1.0, translucencyColor=[1.0, 0.86, 0.7], thinness=0.9, translucencyDepth=0.01))),
    "Shade": ("Shade", 1.0, 1.0, dict(color=(0, 0, 0, 0.78), blend=True, extras=dict(shading="unlit"))),
    "Sunbeams": ("Light", 1.0, 1.0, dict(color=(1.0, 0.62, 0.27, 0.105), blend=True, two_sided=True, extras=dict(shading="unlit"))),
    "Haze": ("Light", 1.0, 1.0, dict(color=(1.0, 0.56, 0.22, 0.17), blend=True, two_sided=True, extras=dict(shading="unlit"))),
    "Brass": (None, 1, 1, dict(color=(0.80, 0.56, 0.26, 1), roughness=0.34, extras=dict(metallic=1.0))),
    "Gold frame": (None, 1, 1, dict(color=(0.72, 0.44, 0.20, 1), roughness=0.46, extras=dict(metallic=0.75))),
    "Iron": (None, 1, 1, dict(color=(0.16, 0.14, 0.17, 1), roughness=0.55, extras=dict(metallic=0.4))),
    "Steel": (None, 1, 1, dict(color=(0.56, 0.54, 0.55, 1), roughness=0.36, extras=dict(metallic=0.9))),
    "Rust": ("Bricks", 0.4, 0.4, dict(color=(0.75, 0.52, 0.42, 1))),
    "Enamel": ("Enamel", 0.9, 0.9, {}),
    "China": (None, 1, 1, dict(color=(0.56, 0.51, 0.45, 1), roughness=0.28)),
    "Black": (None, 1, 1, dict(color=(0.035, 0.03, 0.045, 1), roughness=0.85)),
    "Mirror": (None, 1, 1, dict(color=(0.34, 0.33, 0.40, 1), roughness=0.09, extras=dict(metallic=1.0))),
    "Leather": (None, 1, 1, dict(color=(0.26, 0.14, 0.12, 1), roughness=0.48)),
    "Wax": (None, 1, 1, dict(color=(0.86, 0.78, 0.62, 1), roughness=0.45, extras=dict(translucency=0.9, translucencyColor=[1.0, 0.62, 0.30], thinness=0.4, translucencyDepth=0.02))),
    "Cardboard": ("Paper", 0.5, 0.5, dict(color=(0.66, 0.50, 0.36, 1), two_sided=True)),
    "Bottle glass": (None, 1, 1, dict(color=(0.16, 0.24, 0.14, 1), roughness=0.10, extras=dict(translucency=1.0, translucencyColor=[0.5, 0.8, 0.3], thinness=0.6, translucencyDepth=0.01))),
    "Red paint": (None, 1, 1, dict(color=(0.66, 0.16, 0.12, 1), roughness=0.4)),
    "Blue paint": (None, 1, 1, dict(color=(0.20, 0.28, 0.56, 1), roughness=0.4)),
    "Yellow paint": (None, 1, 1, dict(color=(0.84, 0.60, 0.20, 1), roughness=0.4)),
    "Lamp glass": (None, 1, 1, dict(color=(0.86, 0.76, 0.58, 1), roughness=0.4, extras=dict(translucency=1.0, translucencyColor=[1.0, 0.72, 0.40], thinness=0.9, translucencyDepth=0.01))),
}
for name_, (_, wide_, high_, _) in MATERIALS.items():
    SCALE[name_] = (wide_, high_)


# --- Walls, floors and mouldings ----------------------------------------------------------------------------------------

DADO = dict(none=0.0, base=0.16, low=0.43, white=0.80, tall=0.94, tiles=1.32)


def cover(height):
    """The rail on top of the panels, as (from the wall, height)"""
    return [(0.0, height), (0.030, height), (0.036, height - 0.007), (0.036, height - 0.020), (0.026, height - 0.030), (0.026, height - 0.038), (0.013, height - 0.050), (0.013, height - 0.056)]


BASEBOARD = [(0.0, 0.158), (0.010, 0.158), (0.016, 0.150), (0.016, 0.140), (0.024, 0.128), (0.024, 0.0)]
CORNICE = [(0.0, 0.135), (0.012, 0.135), (0.018, 0.124), (0.018, 0.106), (0.030, 0.090), (0.052, 0.076), (0.064, 0.058), (0.066, 0.040), (0.066, 0.028), (0.084, 0.018), (0.092, 0.010), (0.092, 0.0)]


def runs(low, high, gaps):
    """What is left of a line without the gaps"""
    result, at = [], low
    for a, b in sorted(gaps):
        if a > at:
            result.append((at, min(a, high)))
        at = max(at, b)
    if at < high:
        result.append((at, high))
    return [(a, b) for a, b in result if b - a > 0.01]


def side_path(facing, at, a, b, height, back=False):
    """Two points along a wall, from the left to the right of somebody who looks at it"""
    along = 2 if abs(facing[0]) > 0.5 else 0
    points = np.zeros((2, 3))
    points[:, 2 - along] = at
    points[:, along] = (a, b) if np.cross(Y, facing)[along] > 0 else (b, a)
    points[:, 1] = height
    return points[::-1] if back else points


def holes_in(across, at, y=(-9, 99)):
    return [o for o in OPENINGS if o.across == across and min(abs(at - o.wall[0]), abs(at - o.wall[1])) < 1e-3 and o.y[1] > y[0] and o.y[0] < y[1]]


def dado(shape, kind, facing, at, a, b, floor, gaps, windows):
    """What covers the lower part of a wall"""
    height = DADO[kind]
    if height <= 0:
        return
    wood = "White wood" if kind == "white" else "Dark wood"
    for low, high in runs(a, b, gaps):
        path = side_path(facing, at, low, high, floor)
        if kind == "tiles":
            shape.wall("Wall tiles", facing, at + 0.012 * sum(facing), (low, floor), (high, floor + height), [w.hole() for w in windows], start=floor)
            shape.sweep("Wall tiles", [(0.0, height + 0.02), (0.016, height + 0.02), (0.024, height + 0.010), (0.024, height - 0.018), (0.012, height - 0.028)], path, Y, caps=True)
            continue
        shape.sweep(wood, BASEBOARD, path, Y, caps=True)
        if kind == "base":
            continue
        shape.sweep(wood, cover(height), path, Y, caps=True)
        lift = 0.0125 * sum(facing)
        length = high - low
        if kind == "low" or length < 0.35:
            shape.wall(wood, facing, at + lift, (low, floor + 0.10), (high, floor + height - 0.04), start=floor)
            continue
        # Fields between upright boards
        count = max(int(round(length / 0.52)), 1)
        right = np.cross(Y, vec(facing))
        field = length / count
        base = path[0] + vec(facing) * 0.0125
        bottom, top = 0.15, height - 0.05
        rail = 0.055
        for i in range(count):
            corner = base + right * (i * field + rail) + Y * (bottom + rail)
            w, h = right * (field - 2 * rail), Y * (top - bottom - 2 * rail)
            if any(min(o.along) - 0.1 < (corner + w / 2)[2 if abs(facing[0]) > 0.5 else 0] < max(o.along) + 0.1 and o.y[0] < floor + height for o in windows):
                shape.quad(wood, corner, w, h)
            else:
                shape.panel(wood, corner, w, h, deep=0.010, border=0.026, raised=0.022)
            for part, wide, tall in ((base + right * i * field + Y * bottom, right * rail, Y * (top - bottom)), (base + right * ((i + 1) * field - rail) + Y * bottom, right * rail, Y * (top - bottom))):
                shape.quad(wood, part, wide, tall)
            shape.quad(wood, base + right * (i * field + rail) + Y * bottom, w, Y * rail, grain="right")
            shape.quad(wood, base + right * (i * field + rail) + Y * (top - rail), w, Y * rail, grain="right")


def shell(room, shape, shade):
    """Walls, floor and ceiling of a room, a little larger than it is, so that no light gets through at the edges"""
    (x0, x1), (z0, z1), (y0, y1) = room.x, room.z, room.y
    more = 0.03
    shape.level(room.floor, y0, (x0 - more, z0 - more), (x1 + more, z1 + more), grain=room.grain)
    shape.level(room.ceiling, y1, (x0 - more, z0 - more), (x1 + more, z1 + more), up=False)
    height = DADO[room.dado]
    dark = 0.40 * room.shade
    for side, facing, at, (a, b) in (("-x", X, x0, room.z), ("+x", -X, x1, room.z), ("-z", Z, z0, room.x), ("+z", -Z, z1, room.x)):
        if side in room.skip:
            continue
        across = 0 if abs(facing[0]) > 0.5 else 2
        openings = [o for o in holes_in(across, at, room.y) if o.along[1] > a and o.along[0] < b]
        shape.wall(room.paper, facing, at, (a - more, y0 - more), (b + more, y1 + more), [o.hole() for o in openings], start=y0 + height)
        doors = [(o.along[0] - CASING, o.along[1] + CASING) for o in openings if o.y[0] <= y0 + 0.05]
        dado(shape, room.dado, facing, at, a, b, y0, doors, [o for o in openings if o.y[0] > y0 + 0.05])
        if room.cornice:
            shape.sweep("White wood" if room.dado == "white" else "Dark wood", CORNICE, side_path(facing, at, a, b, y1, back=True), -Y)
        # Dark corners. They lie a few millimetres in front of everything.
        right = np.cross(Y, facing)
        path = side_path(facing, at, a, b, 0.0)
        width = np.linalg.norm(path[1] - path[0])
        front = path[0] + vec(facing) * 0.004
        top = y1 - (0.13 if room.cornice else 0.0)
        edge = dict(whole=(0.1, 0.0, 0.8, 1.0))
        shade.quad("Shade", front + Y * top + right * width, -right * width, -Y * dark, **edge)
        low = y0 + height + 0.002
        for start, way in ((front, right), (front + right * width, -right)):
            corner = start + Y * (low if way @ right > 0 else top)
            up = Y * (top - low) * (1 if way @ right > 0 else -1)
            shade_strip(shade, corner, up, way * min(dark, 0.45 * width))
        for o_low, o_high in runs(a, b, [(o.along[0], o.along[1]) for o in openings if o.y[0] <= y0 + 0.05]):
            foot = side_path(facing, at, o_low, o_high, y0 + 0.004)
            away = 0.024 if height > 0 else 0.0
            shade.quad("Shade", foot[0] + vec(facing) * away, foot[1] - foot[0], vec(facing) * dark, **edge) if np.dot(np.cross(foot[1] - foot[0], facing), Y) > 0 else \
                shade.quad("Shade", foot[1] + vec(facing) * away, foot[0] - foot[1], vec(facing) * dark, **edge)
        over = side_path(facing, at, a, b, y1 - 0.004)
        away = 0.09 if room.cornice else 0.0
        first, second = (over[0], over[1]) if np.dot(np.cross(over[1] - over[0], facing), -Y) > 0 else (over[1], over[0])
        shade.quad("Shade", first + vec(facing) * away, second - first, vec(facing) * dark * 1.2, **edge)


def shade_strip(shade, corner, along, way, material="Shade"):
    """Dark at a line, and nothing at the other side"""
    points = [corner, corner + way, corner + way + along, corner + along]
    normal = unit(np.cross(way, along))
    shade.add(material, points, [normal] * 4, [(0.5, 0.0), (0.5, 1.0), (0.5, 1.0), (0.5, 0.0)], [(0, 1, 2), (0, 2, 3)])


def soft_dark(shade, middle, half, spread, up=Y, right=X, material="Shade", strength=1.0):
    """A dark place with soft edges, such as the one under a cupboard. half: half its size along right, and across"""
    up, right = unit(up), unit(right)
    ahead = np.cross(up, right)
    middle = vec(middle) + up * 0.004
    a, b = half
    start = 1.0 - strength
    corners = [middle + right * i * a + ahead * j * b for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    ways = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    shade.add(material, corners, [up] * 4, [(0.5, start)] * 4, [(0, 1, 2), (0, 2, 3)])
    for i in range(4):
        j = (i + 1) % 4
        out = {0: -ahead, 1: right, 2: ahead, 3: -right}[i]
        points = [corners[i], corners[i] + out * spread, corners[j] + out * spread, corners[j]]
        shade.add(material, points, [up] * 4, [(0.5, start), (0.5, 1.0), (0.5, 1.0), (0.5, start)], [(0, 1, 2), (0, 2, 3)])
        first = math.atan2(ways[i][1], ways[i][0])
        fan = [corners[i]] + [corners[i] + (right * math.cos(first + t) + ahead * math.sin(first + t)) * spread for t in np.linspace(-math.pi / 4, math.pi / 4, 3)]
        shade.add(material, fan, [up] * 4, [(0.5, start)] + [(0.5, 1.0)] * 3, [(0, k, k + 1) for k in range(1, 3)])


# --- Doors and windows ---------------------------------------------------------------------------------------------------

# From the outer edge to the one at the opening
FLUTED = [(-0.112, 0.0), (-0.112, 0.027), (-0.105, 0.032), (-0.092, 0.032), (-0.081, 0.014), (-0.072, 0.021), (-0.064, 0.021), (-0.056, 0.012), (-0.047, 0.021), (-0.038, 0.021), (-0.030, 0.012),
          (-0.020, 0.021), (-0.009, 0.019), (0.0, 0.010), (0.0, 0.0)]
PLAIN = [(-0.112, 0.0), (-0.112, 0.024), (-0.104, 0.030), (-0.020, 0.024), (-0.006, 0.020), (0.0, 0.016), (0.0, 0.0)]


def sides_of(o):
    """(facing, where the wall ends) for both sides of an opening"""
    axis = X if o.across == 0 else Z
    return (-axis, o.wall[0]), (axis, o.wall[1])


def outline(o, facing, at, foot=None):
    """The way up, over and down around an opening, clockwise for somebody who looks at it"""
    along = 2 - o.across
    a, b = o.along if np.cross(Y, facing)[along] > 0 else o.along[::-1]
    points = np.zeros((4, 3))
    points[:, o.across] = at
    points[:, along] = (a, a, b, b)
    points[:, 1] = (o.y[0] if foot is None else foot, o.y[1], o.y[1], o.y[0] if foot is None else foot)
    return points


def frame(o, shape, outside):
    """Lining, mouldings and threshold of a door or an open passage"""
    along, across = 2 - o.across, o.across
    axis, side = np.eye(3)[across], np.eye(3)[along]
    wood = "Dark wood"
    low, high = axis * (o.wall[0] - 0.001), axis * (o.wall[1] + 0.001)
    (a, b), (y0, y1) = o.along, o.y
    shape.box(wood, low + side * (a - LINING) + Y * y0, high + side * a + Y * (y1 + LINING), grain=1, skip="-y")
    shape.box(wood, low + side * b + Y * y0, high + side * (b + LINING) + Y * (y1 + LINING), grain=1, skip="-y")
    shape.box(wood, low + side * a + Y * y1, high + side * b + Y * (y1 + LINING), grain=along)
    if o.kind == "door":            # What the leaf rests against
        to = o.more["to"]
        face = o.wall[1] if to > 0 else o.wall[0]
        near, far = axis * (face - to * 0.052), axis * (face - to * 0.082)
        shape.box(wood, near + side * a + Y * y0, far + side * (a + 0.012) + Y * y1, grain=1, skip="-y")
        shape.box(wood, near + side * (b - 0.012) + Y * y0, far + side * b + Y * y1, grain=1, skip="-y")
        shape.box(wood, near + side * (a + 0.012) + Y * (y1 - 0.012), far + side * (b - 0.012) + Y * y1, grain=along)
    shape.box(wood, axis * (o.wall[0] - 0.012) + side * (a - 0.01) + Y * (y0 - 0.06), axis * (o.wall[1] + 0.012) + side * (b + 0.01) + Y * (y0 + 0.008), grain=along, bevel=0.005)
    for facing, at in sides_of(o):
        if outside and abs(at) in (OUT_X, OUT_Z):
            trim(o, outside, facing, at)
            continue
        small = o.y[1] - o.y[0] < 2.1
        shape.sweep(wood, PLAIN if small else FLUTED, outline(o, facing, at), facing)
        if small:
            continue
        # Blocks at the feet, and a cap
        right = np.cross(Y, facing)
        for end in (0, 3):
            foot = outline(o, facing, at)[end] + right * (-CASING / 2 if end == 0 else CASING / 2)
            block = np.abs(right) * (CASING / 2 + 0.003)
            shape.box(wood, foot - block, foot + block + facing * 0.036 + Y * 0.19, grain=1, skip="-y" + "+-"[sum(facing) > 0] + "xyz"[o.across])
        first, last = outline(o, facing, at)[1] - right * (CASING + 0.018), outline(o, facing, at)[2] + right * (CASING + 0.018)
        shape.sweep(wood, [(0.0, 0.034), (0.040, 0.034), (0.046, 0.026), (0.046, 0.016), (0.034, 0.008), (0.034, 0.0)], np.array([first, last]) + Y * (CASING + 0.0), Y, caps=True)


def trim(o, shape, facing, at):
    """The boards around an opening outside, and a sill below windows"""
    along = 2 - o.across
    right = np.cross(Y, facing)
    points = outline(o, facing, at)
    wide = 0.115
    left, over, _, _ = points
    width = np.linalg.norm(points[2] - points[1])
    bottom = o.y[0] - (0.0 if o.kind == "window" else 0.02)
    left = left.copy(); left[1] = bottom
    height = o.y[1] - bottom
    out = facing * 0.055
    low_side = "-+"[facing[o.across] < 0] + "xyz"[o.across]
    for start in (left - right * wide, left + right * width):
        shape.box("Trim", start, start + right * wide + Y * height + out, grain=1, skip=low_side)
    top = over - right * (wide + 0.05)
    shape.box("Trim", top, top + right * (width + 2 * wide + 0.10) + Y * 0.150 + facing * 0.075, grain=along, skip=low_side, bevel=0.008)
    shape.box("Trim", top - right * 0.02 + Y * 0.150, top + right * (width + 2 * wide + 0.12) + Y * 0.180 + facing * 0.115, grain=along, skip=low_side)
    if o.kind == "window":
        sill = left - right * (wide + 0.04)
        shape.box("Trim", sill - Y * 0.075, sill + right * (width + 2 * wide + 0.08) + facing * 0.125, grain=along, skip=low_side, bevel=0.010)
        # The sill goes on into the wall, below the sashes
        shape.box("Trim", left - Y * 0.06 - facing * 0.13, left + right * width + Y * 0.004, grain=along)


def pane(shape, material, corner, right, up):
    """One sheet of glass. Its dirt is thickest at its own edges."""
    shape.quad(material, corner, right, up, whole=(0.0, 0.0, 1.0, 1.0))


def window_parts(o, inside, outside, glass, loose):
    """Lining, sashes, glass and what hangs in front of it"""
    along, across = 2 - o.across, o.across
    outward = 1 if o.wall[1] in (OUT_X, OUT_Z) else -1
    axis, side = np.eye(3)[across], np.eye(3)[along]
    (a, b), (y0, y1) = o.along, o.y
    facing_in, inner = (-axis * outward, o.wall[0] if outward > 0 else o.wall[1])
    facing_out, outer = -facing_in, o.wall[1] if outward > 0 else o.wall[0]
    child = o.name == "Child's room"
    wood = "White wood" if child or o.name.startswith(("Kitchen", "Bathroom")) else "Dark wood"
    low, high = axis * (o.wall[0] - 0.001), axis * (o.wall[1] + 0.001)
    inside.box(wood, low + side * (a - LINING) + Y * (y0 - LINING), high + side * a + Y * (y1 + LINING), grain=1)
    inside.box(wood, low + side * b + Y * (y0 - LINING), high + side * (b + LINING) + Y * (y1 + LINING), grain=1)
    inside.box(wood, low + side * a + Y * y1, high + side * b + Y * (y1 + LINING), grain=along)
    inside.box(wood, low + side * a + Y * (y0 - LINING), high + side * b + Y * y0, grain=along)
    # The frame inside, with a board to put things on
    inside.sweep(wood, PLAIN, outline(o, facing_in, inner), facing_in)
    right = np.cross(Y, facing_in)
    left = outline(o, facing_in, inner)[0]
    width = b - a
    sill = left - right * (CASING + 0.03)
    inside.box(wood, sill - Y * 0.030, sill + right * (width + 2 * CASING + 0.06) + facing_in * 0.10 + Y * 0.004, grain=along, bevel=0.008)
    inside.sweep(wood, [(0.0, 0.10), (0.014, 0.10), (0.020, 0.088), (0.020, 0.02), (0.012, 0.0)], np.array([left - right * CASING, left + right * (width + CASING)]) - Y * 0.13, Y, caps=True)
    trim(o, outside, facing_out, outer)

    # Two sashes above each other: the upper one is farther out
    middle = (o.wall[0] + o.wall[1]) / 2
    count = o.more.get("sashes", 2 if width > 1.3 else 1)
    columns, rows = o.more.get("panes", (2, 1))
    post = 0.05 if count > 1 else 0.0
    single = (width - post * (count - 1)) / count
    paint = "Trim" if wood == "Dark wood" else "White wood"
    tall = (y1 - y0) / 2 + 0.02
    for i in range(count):
        start = a + i * (single + post)
        if i:
            inside.box(paint, axis * (middle - 0.05) + side * (start - post) + Y * y0, axis * (middle + 0.05) + side * start + Y * y1, grain=1)
        for half in (0, 1):
            depth = middle + outward * (0.024 if half else -0.016)
            bottom = y0 if half == 0 else y1 - tall
            bar, thick = 0.045, 0.034
            d0, d1 = axis * (depth - thick / 2), axis * (depth + thick / 2)
            s = side * start
            e = side * (start + single)
            inside.box(paint, d0 + s + Y * bottom, d1 + s + side * bar + Y * (bottom + tall), grain=1, skip="-y+y")
            inside.box(paint, d0 + e - side * bar + Y * bottom, d1 + e + Y * (bottom + tall), grain=1, skip="-y+y")
            foot = bar * (1.5 if half == 0 else 0.9)
            inside.box(paint, d0 + s + side * bar + Y * bottom, d1 + e - side * bar + Y * (bottom + foot), grain=along)
            inside.box(paint, d0 + s + side * bar + Y * (bottom + tall - 0.9 * bar), d1 + e - side * bar + Y * (bottom + tall), grain=along)
            clear_w, clear_h = single - 2 * bar, tall - foot - 0.9 * bar
            thin = 0.020
            for k in range(1, columns):
                m = start + bar + clear_w * k / columns
                inside.box(paint, axis * (depth - 0.012) + side * (m - thin / 2) + Y * (bottom + foot), axis * (depth + 0.012) + side * (m + thin / 2) + Y * (bottom + foot + clear_h), grain=1, skip="-y+y")
            for k in range(1, rows):
                m = bottom + foot + clear_h * k / rows
                inside.box(paint, axis * (depth - 0.011) + side * (start + bar) + Y * (m - thin / 2), axis * (depth + 0.011) + side * (start + single - bar) + Y * (m + thin / 2), grain=along)
            broken = child and i == 1 and half == 0
            if not broken:
                r = np.cross(Y, facing_in)
                corner = axis * depth + side * (start + bar if r[along] > 0 else start + single - bar) + Y * (bottom + foot)
                pane(glass, "Milky glass" if o.more.get("milky") else "Window glass", corner, r * clear_w, Y * clear_h)
            else:                       # Something reached in here. Splinters are left in the frame.
                shards(glass, axis * depth + side * (start + bar) + Y * (bottom + foot), side, clear_w, clear_h)
    if o.more.get("blinds"):
        Things.blinds(loose, left + facing_in * 0.030, right, facing_in, width, y1 - y0)
    if o.more.get("curtain"):
        half = o.more["curtain"] == "half"
        Things.curtains(loose, inside, left + facing_in * 0.075, right, facing_in, width, y1 - y0, half, seed=len(o.name) * 7 + int(o.y[0]))


def shards(glass, corner, right, width, height):
    random = np.random.default_rng(4)
    around = []
    for k in range(22):                 # Points along the frame, and torn points towards the middle
        t = k / 22 * 2 * (width + height)
        if t < width:
            p, q = (t, 0.0), (0, 1)
        elif t < width + height:
            p, q = (width, t - width), (-1, 0)
        elif t < 2 * width + height:
            p, q = (2 * width + height - t, height), (0, -1)
        else:
            p, q = (0.0, 2 * (width + height) - t), (1, 0)
        around.append((np.array(p), np.array(q)))
    for k in range(22):
        (p, q), (n, _) = around[k], around[(k + 1) % 22]
        if random.random() < 0.25:
            continue
        reach = random.uniform(0.03, 0.17)
        tip = (p + n) / 2 + q * reach + random.uniform(-0.03, 0.03, 2)
        corners = [corner + right * c[0] + Y * c[1] for c in (p, n, tip)]
        facing = unit(np.cross(corners[1] - corners[0], corners[2] - corners[0]))
        glass.add("Window glass", corners, [facing] * 3, [(c[0] / width, c[1] / height) for c in (p, n, tip)], [(0, 1, 2)])


# --- Stairs --------------------------------------------------------------------------------------------------------------

def nose(x):
    """The height of the line that touches the front edges of the steps"""
    return F0 + (x - FOOT) / TREAD * RISE + RISE


def stairs(shape, wood, shade):
    """The flight itself, the walls around it, the rail, and the cupboard below"""
    low, high = STAIR_LOW, STAIR_HIGH
    top = FOOT + TREAD * (STEPS - 1)
    for i in range(STEPS):
        x, y = FOOT + i * TREAD, F0 + (i + 1) * RISE
        if i < STEPS - 1:
            wood.box("Planks", (x - 0.028, y - 0.032, low), (x + TREAD + 0.004, y, high), grain=2, bevel=0.007, skip="-z+z")
        wood.quad("Dark wood", (x, y - RISE, low), (0, 0, high - low), (0, RISE - 0.030, 0), grain="right")
        # A worn carpet in the middle, held by brass rods
        a, b = low + 0.20, high - 0.20
        v = 0.45 * i
        su = SCALE["Runner"][0]
        for points, normal in (((((x - 0.005, y - RISE + 0.002, a), (x - 0.005, y - RISE + 0.002, b), (x - 0.034, y - 0.004, b), (x - 0.034, y - 0.004, a))), -X),
                               (((x - 0.034, y + 0.006, a), (x - 0.034, y + 0.006, b), (x + TREAD, y + 0.006, b), (x + TREAD, y + 0.006, a)), Y)):
            if i == STEPS - 1 and normal is Y:
                continue
            down = 0.0 if normal is not Y else RISE
            uv = [((0.0) / su, (v + down) / su), (1.0, (v + down) / su), (1.0, (v + down + (RISE if normal is not Y else TREAD)) / su), (0.0, (v + down + (RISE if normal is not Y else TREAD)) / su)]
            shape.add("Runner", points, [normal] * 4, uv, [(0, 1, 2), (0, 2, 3)] if np.dot(np.cross(vec(points[1]) - points[0], vec(points[2]) - points[0]), normal) > 0 else [(0, 2, 1), (0, 3, 2)])
        wood.tube("Brass", [(x - 0.012, y - RISE + 0.012, a - 0.05), (x - 0.012, y - RISE + 0.012, b + 0.05)], 0.006, sides=5)
        shade_strip(shade, vec(x + TREAD - 0.002, y + 0.009, low), vec(0, 0, high - low), vec(-0.16, 0, 0)) if i < STEPS - 1 else None

    # Around the flight
    paper = "Wallpaper"
    window = [o.hole() for o in holes_in(2, RIGHT[1])]
    shape.wall(paper, Z, low, (-IN_X - 0.03, F0 - 0.03), (WELL[0], C0 + 0.03), start=F0)
    shape.wall(paper, Z, low, (WELL[0], F0 - 0.03), (WELL[1] + 0.03, C1 + 0.03), window, start=F0)
    shape.wall(paper, X, -IN_X, (low - 0.03, F0 - 0.03), (HALL_LOW + 0.03, C0 + 0.03), start=F0)
    shape.wall(paper, X, WELL[0], (low - 0.03, C0), (high + 0.03, C1 + 0.03), start=F0)
    shape.wall(paper, -Z, high, (WELL[0], C0), (WELL[1] + 0.03, C1 + 0.03), start=F0)
    below = [o.hole() for o in holes_in(2, high, (F0, C0)) if o.name.startswith("Cupboard")]
    shape.wall(paper, -Z, high, (-0.90, F0 - 0.03), (WELL[1] + 0.03, C0), below, start=F0)
    shape.level("Ceiling", C0, (-IN_X - 0.03, low - 0.03), (WELL[0], HALL_LOW + 0.001), up=False)
    shape.level("Dark wood", C0, (WELL[0], high), (-0.90, HALL_LOW), up=False)
    shape.level("Ceiling", C1, (WELL[0] - 0.03, low - 0.03), (WELL[1] + 0.03, high + 0.03), up=False)
    shape.level("Planks", F0, (-IN_X - 0.03, low - 0.03), (FOOT + 0.02, HALL_LOW + 0.001))
    # The edge of the floor above
    wood.box("Dark wood", (WELL[1] - 0.02, C0 - 0.02, low), (WELL[1] + 0.004, F1 + 0.004, high), grain=2)
    wood.box("Dark wood", (WELL[0] - 0.004, C0 - 0.03, low), (WELL[0] + 0.02, C0 + 0.16, high), grain=2, bevel=0.004)

    # A string board at both sides, and what closes the side below
    for z, facing in ((low + 0.001, Z), (high - 0.001, -Z)):
        ends = (FOOT - 0.04, top) if facing is Z else (-0.90, top)
        points = [(ends[0], nose(ends[0]) - RISE - 0.10, z), (ends[1], nose(ends[1]) - RISE - 0.10, z), (ends[1], nose(ends[1]) + 0.10, z), (ends[0], nose(ends[0]) + 0.10, z)]
        board = [vec(p) + facing * 0.018 for p in points]
        wood.tile("Dark wood", board, facing, along=np.cross(facing, unit(board[1] - board[0])))
        wood.beam("Dark wood", vec(points[3]) + facing * 0.012, vec(points[2]) + facing * 0.012, 0.030, 0.018, bevel=0.004)
    side = HALL_LOW
    end = -0.90
    outer = [(FOOT - 0.045, F0), (end, F0), (end, nose(end) + 0.06), (FOOT - 0.045, nose(FOOT - 0.045) + 0.06)]
    wood.tile("Dark wood", [(x, y, side) for x, y in outer], Z, along=X)
    wood.tile("Dark wood", [(x, y, high) for x, y in (outer[0], outer[1], (end, nose(end) + 0.06), (FOOT - 0.045, nose(FOOT) + 0.02))], -Z, along=X)
    wood.quad("Dark wood", (FOOT - 0.045, F0, high), (0, 0, side - high), (0, nose(FOOT - 0.045) + 0.06 - F0, 0))
    slope = unit(vec(TREAD, RISE, 0))
    for foot, depth, thick in ((0.06, 0.020, 0.05), (-0.20, 0.014, 0.035)):
        a, b = vec(FOOT - 0.05, nose(FOOT - 0.05) + foot, side), vec(end, nose(end) + foot, side)
        wood.beam("Dark wood", a + Z * depth / 2, b + Z * depth / 2, depth, thick, up=np.cross(Z, slope), bevel=0.004)
    wood.box("Dark wood", (FOOT - 0.06, nose(FOOT - 0.045) + 0.0, high - 0.012), (FOOT - 0.0, nose(FOOT) + 0.07, side + 0.012))
    # Its top edge
    a, b = vec(FOOT - 0.05, nose(FOOT - 0.05) + 0.072, (high + side) / 2), vec(end, nose(end) + 0.072, (high + side) / 2)
    wood.beam("Dark wood", a, b, side - high + 0.03, 0.026, up=np.cross(Z, slope), bevel=0.006)
    # Upright boards on it, as if it had fields
    for x in np.arange(FOOT + 0.42, end, 0.46):
        wood.box("Dark wood", (x - 0.030, F0 + 0.15, side), (x + 0.030, nose(x) - 0.20, side + 0.012), grain=1, skip="-z-y+y")
    wood.sweep("Dark wood", BASEBOARD, side_path(Z, side, FOOT - 0.045, end, F0), Y, caps=True)

    # The rail: posts, turned balusters and a hand rail that ends at the wall
    middle = (high + side) / 2
    rail = 0.86
    Things.newel(wood, (FOOT - 0.02, F0, middle), 1.16)
    count = int((end - FOOT - 0.12) / 0.125)
    lost = {5, 11}
    for i in range(count):
        x = FOOT + 0.14 + i * 0.125
        if i in lost:
            continue
        Things.baluster(wood, (x, nose(x) + 0.08, middle), rail - 0.10, tilt=0.0 if i != 10 else 7.0)
    a, b = vec(FOOT - 0.03, nose(FOOT - 0.03) + rail, middle), vec(end + 0.02, nose(end + 0.02) + rail, middle)
    hand = [(-0.030, 0.0), (-0.034, 0.018), (-0.028, 0.040), (-0.012, 0.052), (0.012, 0.052), (0.028, 0.040), (0.034, 0.018), (0.030, 0.0), (-0.030, 0.0)]
    wood.sweep("Dark wood", hand, [a, b], np.cross(Z, slope), caps=True, smooth=70)
    # The rail goes on along the outer wall
    a, b = vec(FOOT + 0.3, nose(FOOT + 0.3) + rail, low + 0.075), vec(top + 0.1, nose(top + 0.1) + rail, low + 0.075)
    wood.tube("Dark wood", [a, b], 0.022, sides=8)
    for t in (0.04, 0.35, 0.66, 0.97):
        p = a + (b - a) * t
        wood.tube("Brass", [p - Y * 0.02, p - Y * 0.07 - Z * 0.03, p - Y * 0.07 - Z * 0.074], 0.007, sides=5)
        wood.lathe("Brass", [(0.0, 0.0), (0.026, 0.0), (0.026, 0.005), (0.0, 0.007)], p - Y * 0.07 - Z * 0.075, Z, sides=8)

    # The cupboard: its ceiling is the back of the stairs
    under = 0.19
    left, wall = -1.90, 0.73
    height = lambda x: nose(x) - RISE - under
    shape.level("Planks", F0, (left, low - 0.03), (wall + 0.03, high + 0.03))
    door_ = below[0]
    for z, facing, holes in ((low + 0.002, Z, None), (high - 0.002, -Z, door_)):       # Its walls end below the steps
        cuts = [left, wall] if holes is None else [left, door_[0], door_[1], wall]
        for i, (a, b) in enumerate(zip(cuts, cuts[1:])):
            foot = door_[3] if holes is not None and i == 1 else F0 - 0.03
            points = [(a, foot, z), (b, foot, z), (b, height(b) + 0.06, z), (a, height(a) + 0.06, z)]
            shape.tile("Plaster", points if facing is Z else points[::-1], facing, along=np.cross(Y, facing))
    shape.wall("Plaster", -X, wall, (low - 0.03, F0 - 0.03), (high + 0.03, C0 + 0.1), start=F0)
    shape.wall("Plaster", X, left, (low - 0.03, F0 - 0.03), (high + 0.03, height(left) + 0.10), start=F0)
    for i in range(int((left - FOOT) / TREAD) - 1, STEPS):          # The steps from below
        x, y = FOOT + i * TREAD, F0 + (i + 1) * RISE - 0.033
        a, b = max(x, left - 0.02), min(x + TREAD, wall + 0.03)
        if b > a:
            shape.quad("Light wood", (a, y, low), (b - a, 0, 0), (0, 0, high - low))
        if x > left and x < wall:
            shape.quad("Light wood", (x + 0.018, y - RISE, high), (0, 0, low - high), (0, RISE, 0), grain="right")
    for z in (low + 0.03, high - 0.03):
        wood.beam("Light wood", (left, height(left) + 0.10, z), (wall, height(wall) + 0.10, z), 0.045, 0.20, up=np.cross(Z, slope))


# --- Outside ---------------------------------------------------------------------------------------------------------------

def roof_at(z):
    return RIDGE - abs(z) * PITCH


def facade(shape, facing, at, a, b, low, high, openings, gable=False):
    """Boards that overlap, on a flat wall, with trim at the corners"""
    across = 0 if abs(facing[0]) > 0.5 else 2
    shape.wall("Siding", facing, at, (a - 0.001, 0.30), (b + 0.001, high + (0.0 if gable else 0.02)), [o.hole() for o in openings], start=0.0)
    if gable:
        points = np.zeros((3, 3))
        points[:, across] = at
        points[:, 2 - across] = (a, b, 0.0)
        points[:, 1] = (high, high, roof_at(0.0) + 0.02)
        shape.tile("Siding", points, facing)
    board = 0.18
    row, y = 0, low
    right = np.cross(Y, facing)
    while y < (RIDGE if gable else high) - 0.04:
        top = min(y + board, RIDGE if gable else high)
        ends = [(a, b)]
        if y > high - 0.01:                 # The gable gets narrower
            reach = (RIDGE - (y + 0.05)) / PITCH
            ends = [(max(a, -reach), min(b, reach))]
        gaps = [(o.along[0] - 0.05, o.along[1] + 0.05) for o in openings if o.y[1] + 0.10 > y and o.y[0] - 0.05 < top]
        for low_a, high_a in runs(*ends[0], gaps):
            path = side_path(facing, at, low_a, high_a, 0.0)
            start, length = path[0], np.linalg.norm(path[1] - path[0])
            foot, head = vec(facing) * 0.024, vec(facing) * 0.006
            shape.quad("Siding", start + foot + Y * y, right * length, Y * (top - y) + head - foot, uv=(start @ right + 0.31 * row, 0.17 * row))
            shape.quad("Siding", start + Y * y, right * length, foot, uv=(0.0, 0.4))
        y += board
        row += 1


def outside(shape, roof, porch, bricks):
    """Everything that the street sees"""
    openings = {side: holes_in(across, at) for side, across, at in (("front", 0, OUT_X), ("back", 0, -OUT_X), ("left", 2, OUT_Z), ("right", 2, -OUT_Z))}
    facade(shape, X, OUT_X, -OUT_Z, OUT_Z, 0.48, EAVE, openings["front"], gable=True)
    facade(shape, -X, -OUT_X, -OUT_Z, OUT_Z, 0.48, EAVE, openings["back"], gable=True)
    facade(shape, Z, OUT_Z, -OUT_X, OUT_X, 0.48, EAVE, openings["left"])
    facade(shape, -Z, -OUT_Z, -OUT_X, OUT_X, 0.48, EAVE, openings["right"])
    for x in (-1, 1):                       # Corner boards
        for z in (-1, 1):
            shape.box("Trim", (x * (OUT_X - 0.10), 0.42, z * (OUT_Z - 0.02)), (x * (OUT_X + 0.040), EAVE, z * (OUT_Z + 0.040)), grain=1, skip="-y+y")
            shape.box("Trim", (x * (OUT_X - 0.02), 0.42, z * (OUT_Z - 0.12)), (x * (OUT_X + 0.040), EAVE, z * (OUT_Z - 0.02)), grain=1, skip="-y+y")
    for x in (-1, 1):                       # A board between wall and gable
        shape.box("Trim", (x * OUT_X, EAVE - 0.10, -OUT_Z - 0.02), (x * (OUT_X + 0.05), EAVE + 0.10, OUT_Z + 0.02), grain=2, bevel=0.008)
        shape.box("Trim", (x * OUT_X, 0.40, -OUT_Z - 0.03), (x * (OUT_X + 0.055), 0.52, OUT_Z + 0.03), grain=2, bevel=0.01)
        louvre(shape, vec(x * OUT_X, 7.65, 0.0), X * x, 0.95, 0.85)
    for z in (-1, 1):
        shape.box("Trim", (-OUT_X - 0.03, 0.40, z * OUT_Z), (OUT_X + 0.03, 0.52, z * (OUT_Z + 0.055)), grain=0, bevel=0.01)
    foundation = 0.06
    for facing, at, (a, b) in ((X, OUT_X + foundation, (-OUT_Z, OUT_Z)), (-X, -OUT_X - foundation, (-OUT_Z, OUT_Z)), (Z, OUT_Z + foundation, (-OUT_X, OUT_X)), (-Z, -OUT_Z - foundation, (-OUT_X, OUT_X))):
        bricks.wall("Bricks", facing, at, (a - foundation, -0.30), (b + foundation, 0.42))
    bricks.level("Bricks", 0.415, (-OUT_X - foundation, -OUT_Z - foundation), (OUT_X + foundation, OUT_Z + foundation), holes=[(-IN_X, IN_X, -IN_Z, IN_Z)])

    # The roof: two slabs, closed all around
    over_x, over_z, thick = OUT_X + 0.42, OUT_Z + 0.46, 0.15
    for s in (-1, 1):
        low, top = roof_at(over_z), RIDGE
        up = unit(vec(0, PITCH, -s))
        facing = unit(np.cross(up, X) * (-s)) if s > 0 else unit(np.cross(X, up) * (-1))
        facing = unit(vec(0, 1, s * PITCH))
        right = np.cross(up, facing)
        length = math.hypot(over_z, top - low)
        start = vec(-right[0] * over_x, low + thick, s * over_z)
        roof.quad("Roof", start, right * 2 * over_x, up * length, uv=(0.3 + s, 0.0))
        lower = vec(right[0] * over_x, low, s * over_z)
        roof.quad("Trim", lower, -right * 2 * over_x, up * length, grain="right")
        roof.quad("Trim", vec(-right[0] * over_x, low, s * over_z), right * 2 * over_x, Y * thick, grain="right")
        for x in (-1, 1):                  # Boards along the gable
            a, b = vec(x * (over_x + 0.012), low - 0.02, s * (over_z + 0.02)), vec(x * (over_x + 0.012), top - 0.02, 0.0)
            roof.beam("Trim", a + Y * (thick / 2), b + Y * (thick / 2), 0.045, 0.23, up=vec(0, 1, s * PITCH))
        gutter = [(-0.055, 0.050), (-0.050, 0.0), (-0.025, -0.045), (0.015, -0.050), (0.050, -0.020), (0.055, 0.050), (0.045, 0.050), (0.040, -0.012), (0.010, -0.036), (-0.020, -0.032), (-0.040, 0.002), (-0.045, 0.050), (-0.055, 0.050)]
        z = s * (over_z + 0.065)
        roof.sweep("Shutters", gutter[::-1], [(-over_x, low + thick - 0.05, z), (over_x, low + thick - 0.05, z)], Y, caps=False, smooth=60)
        for x in (-1, 1):                  # Rain pipes at the corners
            a = vec(x * (OUT_X - 0.16), low + thick - 0.10, z)
            roof.tube("Shutters", [a, a - Y * 0.10, vec(a[0], low - 0.42, s * (OUT_Z + 0.09)), vec(a[0], 0.34, s * (OUT_Z + 0.09)), vec(a[0], 0.20, s * (OUT_Z + 0.24))], 0.038, sides=7, caps=False)
    roof.beam("Shutters", (-over_x - 0.02, RIDGE + thick + 0.012, 0), (over_x + 0.02, RIDGE + thick + 0.012, 0), 0.26, 0.05, bevel=0.02)

    # Chimney
    x, z, w, d = 2.20, 4.12, 0.92, 0.66
    foot, head = roof_at(z + d / 2) - 0.3, 10.35
    bricks.box("Bricks", (x - w / 2, foot, z - d / 2), (x + w / 2, head, z + d / 2), grain=1, skip="-y+y", uv=(0, 0))
    for more, a, b in ((0.05, 0.0, 0.10), (0.10, 0.10, 0.22), (0.05, 0.22, 0.30)):
        bricks.box("Bricks", (x - w / 2 - more, head + a, z - d / 2 - more), (x + w / 2 + more, head + b, z + d / 2 + more), grain=1)
    for i in (-1, 1):
        bricks.lathe("Rust", [(0.11, 0.0), (0.12, 0.04), (0.095, 0.10), (0.085, 0.42), (0.105, 0.45), (0.105, 0.50), (0.08, 0.50), (0.08, 0.20), (0.0, 0.20)], (x + i * 0.2, head + 0.28, z), sides=12)
    bricks.box("Shutters", (x - w / 2 - 0.05, foot + 0.2, z - d / 2 - 0.05), (x + w / 2 + 0.05, roof_at(z) + 0.30, z - d / 2), skip="-y")

    shutters(shape, openings)
    make_porch(porch, bricks)


def louvre(shape, middle, facing, width, height):
    right = np.cross(Y, facing)
    corner = middle - right * width / 2 - Y * height / 2
    shape.quad("Black", corner + facing * 0.026, right * width, Y * height)
    for start, size in ((corner - right * 0.08 - Y * 0.08, right * (width + 0.16) + Y * 0.08), (corner - right * 0.08 + Y * height, right * (width + 0.16) + Y * 0.09),
                        (corner - right * 0.08, right * 0.08 + Y * height), (corner + right * width, right * 0.08 + Y * height)):
        shape.box("Trim", start, start + size + facing * 0.085)
    for y in np.arange(0.02, height - 0.02, 0.075):
        shape.quad("Shutters", corner + facing * 0.075 + Y * y, right * width, Y * 0.060 - facing * 0.045, grain="right")


def shutters(shape, openings):
    for side, facing in (("front", X), ("back", -X), ("left", Z), ("right", -Z)):
        right = np.cross(Y, facing)
        for o in openings[side]:
            if not o.more.get("shutters"):
                continue
            left = outline(o, facing, o.wall[1] if sum(facing) > 0 else o.wall[0])[0]
            width, height = o.along[1] - o.along[0], o.y[1] - o.y[0]
            wide = min(0.5 * width, 0.46)
            for end, corner in enumerate((left - right * (0.13 + wide), left + right * (width + 0.13))):
                tilt = 0.0
                if o.name == "Bedroom" and end == 1:
                    tilt = 5.0                  # One hangs by a single hinge
                m = np.eye(4)
                m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = right, Y, facing, corner + facing * 0.026
                shape.put(Things.shutter(wide, height), m @ place(at=(0, -0.03 * (tilt > 0), 0), roll=tilt))


def make_porch(shape, bricks):
    """Boards, posts, a rail with turned balusters, a roof, and steps"""
    x0, x1, z0, z1, top = OUT_X, OUT_X + 1.90, -4.62, -0.18, F0 - 0.02
    count = 31
    wide = (z1 - z0) / count
    for i in range(count):                  # Deck boards run away from the house
        z = z0 + i * wide
        drop = 0.012 * (i % 7 == 3)
        shape.box("Trim", (x0, top - 0.035 - drop, z + 0.004), (x1 + 0.05, top - drop, z + wide - 0.004), grain=0, skip="-x-y")
    shape.box("Trim", (x1 - 0.02, 0.24, z0), (x1 + 0.02, top - 0.035, z1), grain=2)
    for z in (z0, z1 - 0.04):
        shape.box("Trim", (x0, 0.24, z), (x1, top - 0.035, z + 0.04), grain=0)
    shape.quad("Black", (x1 - 0.03, 0.0, z1), (0, 0, z0 - z1), (0, 0.26, 0))
    for z, facing in ((z0 + 0.02, -Z), (z1 - 0.02, Z)):
        shape.wall("Black", facing, z, (x0, 0.0), (x1, 0.26))
    for x in (x1 - 0.14,):
        for z in (z0 + 0.12, -3.0, -1.0, z1 - 0.12):
            bricks.box("Bricks", (x - 0.13, -0.05, z - 0.13), (x + 0.13, 0.26, z + 0.13), grain=1, skip="-y")
    high = 2.78
    posts = [(x1 - 0.14, z) for z in (z0 + 0.12, -3.05, -0.95, z1 - 0.12)]
    for x, z in posts:
        shape.box("Trim", (x - 0.065, top, z - 0.065), (x + 0.065, high, z + 0.065), grain=1, bevel=0.012, skip="-y+y")
        for a, b, more in ((0.0, 0.16, 0.022), (0.86, 0.92, 0.016), (high - top - 0.20, high - top - 0.14, 0.018), (high - top - 0.05, high - top, 0.03)):
            shape.box("Trim", (x - 0.065 - more, top + a, z - 0.065 - more), (x + 0.065 + more, top + b, z + 0.065 + more))
    for x, z in ((x0 + 0.055, z0 + 0.12), (x0 + 0.055, z1 - 0.12)):
        shape.box("Trim", (x - 0.055, top, z - 0.055), (x + 0.055, high, z + 0.055), grain=1, skip="-y+y-x")

    def rail(a, b):
        a, b = vec(a), vec(b)
        way = unit(b - a)
        length = np.linalg.norm(b - a)
        shape.beam("Trim", a + Y * 0.82, b + Y * 0.82, 0.075, 0.045, bevel=0.012)
        shape.beam("Trim", a + Y * 0.12, b + Y * 0.12, 0.055, 0.045, bevel=0.006)
        n = max(int(length / 0.135), 1)
        for i in range(n):
            p = a + way * length * (i + 0.5) / n
            if (i * 7 + int(length * 10)) % 13 == 5:
                continue
            Things.baluster(shape, p + Y * 0.14, 0.66, material="Trim", thick=0.019, simple=True)
    e = 0.065
    rail((x1 - 0.14, top, z0 + 0.12 + e), (x1 - 0.14, top, -3.05 - e))
    rail((x1 - 0.14, top, -0.95 + e), (x1 - 0.14, top, z1 - 0.12 - e))
    rail((x0 + 0.11, top, z0 + 0.12), (x1 - 0.14 - e, top, z0 + 0.12))
    rail((x0 + 0.11, top, z1 - 0.12), (x1 - 0.14 - e, top, z1 - 0.12))

    # Its roof leans on the house
    a, b = x0, x1 + 0.22
    ya, yb = 3.52, 3.02
    slope = unit(vec(b - a, yb - ya, 0))
    for low, m, flip in ((0.0, "Trim", True), (0.10, "Roof", False)):
        if flip:
            shape.quad(m, (a, ya - 0.02, z0 - 0.18), (b - a, yb - ya, 0), (0, 0, z1 - z0 + 0.36), grain="up")
        else:
            shape.quad(m, (b, yb + low, z1 + 0.18), (0, 0, -(z1 - z0 + 0.36)), (a - b, ya - yb, 0), uv=(0.2, 0.0))
    shape.box("Trim", (b - 0.02, yb - 0.05, z0 - 0.20), (b + 0.03, yb + 0.115, z1 + 0.20), grain=2)
    for z in (z0 - 0.19, z1 + 0.19):
        shape.beam("Trim", (a, ya + 0.035, z), (b, yb + 0.035, z), 0.04, 0.18, up=vec(slope[1], -slope[0], 0) * -1)
    for z in (z0 + 0.12, z1 - 0.12):
        shape.box("Trim", (x0, high, z - 0.05), (x1 - 0.08, high + 0.17, z + 0.05), grain=0)
        points = [(x0, high + 0.17, z), (x1 - 0.1, high + 0.17, z), (x1 - 0.1, yb + 0.03, z), (x0, ya - 0.02, z)]
        shape.tile("Siding", points, -Z if z < -2 else Z)
        shape.tile("Siding", points[::-1], Z if z < -2 else -Z)
    shape.box("Trim", (x1 - 0.20, high, z0 + 0.06), (x1 - 0.08, high + 0.19, z1 - 0.06), grain=2, bevel=0.008)

    for i in range(3):                      # Steps to the path
        y = top - (i + 1) * (top / 4) + 0.02
        x = x1 + 0.02 + i * 0.30
        shape.box("Stone", (x, -0.2, -2.95), (x + 0.31, y, -1.05), grain=2, bevel=0.012, skip="-y-x")
    # The way out at the back, with a small roof
    for i in range(3):
        y = F0 - 0.03 - i * 0.14
        shape.box("Stone", (-OUT_X - 0.55 - i * 0.28, -0.2, 0.0), (-OUT_X - i * 0.28 + (0 if i else 0.02), y, 1.40), grain=2, bevel=0.012, skip="-y+x")
    shape.quad("Roof", (-OUT_X - 0.80, 2.98, -0.15), (0, 0, 1.70), (0.80, 0.34, 0), uv=(0, 0))
    shape.quad("Trim", (-OUT_X, 3.24, -0.15), (0, 0, 1.70), (-0.80, -0.34, 0))
    shape.box("Trim", (-OUT_X - 0.83, 2.88, -0.17), (-OUT_X - 0.79, 3.00, 1.57), grain=2)
    for z in (-0.15, 1.55):
        shape.beam("Trim", (-OUT_X, 3.28, z), (-OUT_X - 0.80, 2.94, z), 0.04, 0.11)
        shape.beam("Trim", (-OUT_X - 0.02, 2.72, z), (-OUT_X - 0.62, 2.98, z), 0.05, 0.05)


# --- What time did ---------------------------------------------------------------------------------------------------------

def piece_of(cell, mirrored=False):
    """A part of Torn.png for Shape.quad"""
    left, bottom, wide, high = cell
    return (left + wide, bottom, -wide, high) if mirrored else (left, bottom, wide, high)


def torn_paper(loose, corner, right, wide, high, seed, strips=2):
    """Wallpaper that came off: the dark wall behind it, and strips that still hang there and show their pale backs.
    corner: the lower left end of the place on the wall. strips: how many"""
    random = np.random.default_rng(seed)
    out = np.cross(right, Y)
    cell = HousePictures.TORN["patches"][seed % 4]
    loose.quad("Bare wall", corner + out * 0.0035, right * wide, Y * high, whole=piece_of(cell, random.random() < 0.5))
    for i in range(strips):
        width, length = wide * random.uniform(0.60, 0.95), high * random.uniform(0.42, 0.72)
        top = high * (0.97 - (0.62 / max(strips, 2)) * 1.35 * i - random.uniform(0.0, 0.08))             # Where it is still fixed
        start = wide * 0.5 + random.uniform(-0.18, 0.18) * wide
        rows = max(int(length / 0.055), 6)
        s = np.linspace(0, 1, rows)
        swing, twist, bulge = random.uniform(-0.25, 0.25) * wide, random.uniform(-0.6, 0.6), random.uniform(0.016, 0.034)
        away = 0.005 + bulge * np.sin(np.minimum(s * 2.6, 1.0) * math.pi / 2) + 0.022 * s * np.sin(s * random.uniform(3, 6) + random.uniform(0, 2)) + random.uniform(-0.2, 1.0) * 0.050 * s ** 3
        points = np.empty((rows, 3, 3))
        for j, k in enumerate((-1.0, 0.0, 1.0)):
            side = start + swing * s ** 2 + k * width / 2 * (1.0 - 0.12 * s)
            depth = away + 0.014 * k * twist * np.sin(s * 3.0) * s + 0.010 * (abs(k) - 0.5) * s
            points[:, j] = corner + right * side[:, None] + Y * (top - length * s * (1.0 - 0.05 * s))[:, None] + out * np.maximum(depth, 0.0045)[:, None]
        left, bottom, cell_w, cell_h = HousePictures.TORN["strips"][(seed + i * 3) % 4]
        across = np.array([0.02, 0.5, 0.98]) if random.random() < 0.5 else np.array([0.98, 0.5, 0.02])
        uv = np.stack(np.broadcast_arrays(left + cell_w * across[None, :], bottom + cell_h * (0.995 - 0.99 * s)[:, None]), -1)
        loose.sheet("Torn paper", points[::-1], uv[::-1])


def paper_scraps(loose, low, high, y, count, seed):
    """Pieces of paper on the floor"""
    random = np.random.default_rng(seed)
    for _ in range(count):
        at = vec(random.uniform(low[0], high[0]), y + 0.004, random.uniform(low[1], high[1]))
        size, turned = random.uniform(0.10, 0.27) , random.uniform(0, 360)
        left, bottom, wide, tall = HousePictures.TORN["scraps"][random.integers(8)]
        wave = random.uniform(0, 6.28, 3)
        points, uv = np.empty((3, 3, 3)), np.empty((3, 3, 2))
        for i, t in enumerate((-0.5, 0.0, 0.5)):
            for j, k in enumerate((-0.5, 0.0, 0.5)):
                lift = size * 0.10 * max(math.sin(wave[0] + 3.0 * t + 1.5 * k), -0.2) * (abs(t) + abs(k)) * 2 + 0.006 * (1 + math.sin(wave[1] + 5 * t))
                points[i, j] = size * t, max(lift, 0.0), size * k
                uv[i, j] = left + wide * (0.5 + 0.98 * k), bottom + tall * (0.5 + 0.98 * t)
        loose.sheet("Torn paper", points @ turn(turned).T + at, uv)


def shreds(loose, corner, right, wide, high, which, mirrored=False):
    """Old paint and paper that hangs in shreds on a door frame. corner: the lower left end, in front of the frame"""
    loose.quad("Bare wall", corner, right * wide, Y * high, whole=piece_of(HousePictures.TORN["shreds"][which], mirrored))


def hole(loose, middle, facing, size, turned=0.0, up=Y):
    """The plaster fell off, and the laths behind it show"""
    facing = vec(facing)
    right = np.cross(up, facing)
    c, s = math.cos(math.radians(turned)), math.sin(math.radians(turned))
    a, b = (right * c + up * s) * size, (up * c - right * s) * size * 0.8
    loose.quad("Bare wall", vec(middle) + facing * 0.003 - (a + b) / 2, a, b, whole=piece_of(HousePictures.TORN["holes"][0]))


def sunbeams(model, o):
    """What the low sun does behind a window: beams in the dusty air, and a mark for the light that comes back from the floor"""
    if o.across != 0 or o.wall[0] > 0:
        return                                          # It only shines on the back
    inner, (a, b), (y0, y1) = o.wall[1], o.along, o.y
    floor = F0 if y0 < C0 else F1
    shape = model.shape(f"Sunbeams | {o.name}")
    beam = (0.505, 0.0, 0.49, 1.0)
    count = 5
    for i in range(count):
        y = y0 + (y1 - y0) * (i + 0.7) / count
        length = (y - floor - 0.03) / -SUNLIGHT[1]
        shape.quad("Sunbeams", (inner - 0.10, y, b), (0, 0, a - b), SUNLIGHT * length, whole=beam)
    wide, high = (b - a) * 3.4, (y1 - y0) * 2.0
    shape.quad("Haze", (inner + 0.13, (y0 + y1 - high) / 2, (a + b + wide) / 2), (0, 0, -wide), (0, high, 0), whole=(0.0, 0.0, 0.5, 1.0))
    middle = vec(inner, (y0 + y1) / 2, (a + b) / 2)
    patch = middle + SUNLIGHT * (middle[1] - floor) / -SUNLIGHT[1]
    patch[1] = floor + 0.45
    model.mark(f"Sunlight | {o.name}", place(patch), (1.5 * (b - a) * (y1 - y0), 4.6, 1.0))


def ceiling_flakes(loose, at, way, length, seed, y=C1):
    """Paint that hangs down from a crack in the ceiling: a dark gap with laths, and plates that bend away from it"""
    random = np.random.default_rng(seed)
    way = unit(way)
    side = np.cross(Y, way)
    count = int(length / 0.062)
    t = np.linspace(-0.5, 0.5, count) * length
    walk = np.cumsum(random.normal(0, 0.016, count))
    walk -= np.linspace(walk[0], walk[-1], count)
    half = (0.012 + 0.055 * np.sin(np.linspace(0, math.pi, count)) ** 0.7) * random.uniform(0.35, 1.6, count)
    half[0] = half[-1] = 0.002
    points = np.empty((count, 2, 3))
    for j, k in enumerate((-1, 1)):
        points[:, j] = vec(at) + way * t[:, None] + side * (walk + k * half)[:, None]
    points[..., 1] = y - 0.0042
    loose.sheet("Black", points)
    wider = points.copy()
    for j, k in enumerate((-1, 1)):
        wider[:, j] += side * k * random.uniform(0.010, 0.050, count)[:, None]
    wider[..., 1] = y - 0.0030
    loose.sheet("Plaster", wider)
    for i in range(count - 1):              # Plates at both edges
        for j, k in enumerate((-1, 1)):
            if random.random() < 0.18:
                continue
            a, b = points[i, j].copy(), points[i + 1, j].copy()
            a += (b - a) * random.uniform(0.0, 0.2)
            size, hang = random.uniform(0.030, 0.085), random.uniform(0.012, 0.055)
            out = side * k
            plate = np.empty((3, 2, 3))
            for m, s in enumerate((0.0, 0.5, 1.0)):       # From where it is still fixed to its free edge, over the gap
                for n, u in enumerate((0.0, 1.0)):
                    p = a + (b - a) * u + out * size * (1 - s) + side * -k * 0.012 * s
                    p[1] = y - 0.0050 - hang * s ** 1.6 * (0.7 + 0.5 * math.sin(u * 3.1 + i))
                    p += (b - a) * random.uniform(-0.12, 0.12) * s
                    plate[m, n] = p
            loose.sheet("Flakes", plate if k < 0 else plate[:, ::-1])


# --- Furniture and everything else -------------------------------------------------------------------------------------------

def strip_of_carpet(shape, shade, x, z, y, material="Runner", along="x", seed=0):
    """A carpet with a few waves in it, and fringes at its ends. x, z: from and to. along: which way its pattern runs"""
    random = np.random.default_rng(seed)
    (u0, u1), (w0, w1) = (x, z) if along == "x" else (z, x)
    length, width = u1 - u0, w1 - w0
    rows, columns = max(int(length / 0.22), 6), 7
    t, s = np.linspace(0, 1, rows), np.linspace(0, 1, columns)
    wave = np.zeros((rows, columns))
    for _ in range(5):
        at, wide, high, lean = random.uniform(0.05, 0.95), random.uniform(0.02, 0.05), random.uniform(0.004, 0.013), random.uniform(-0.08, 0.08)
        wave += high * np.exp(-((t[:, None] - at + lean * (s[None, :] - 0.5)) / wide) ** 2) * (0.4 + 0.6 * np.sin(math.pi * np.clip(s + random.uniform(-0.3, 0.3), 0, 1)))[None, :]
    points, uv = np.empty((rows, columns, 3)), np.empty((rows, columns, 2))
    drift = 0.012 * np.sin(t * 5 + seed)[:, None]
    lengthwise, across = u0 + length * t[:, None] + 0.0 * s[None, :], w0 + width * s[None, :] + drift
    points[..., 0], points[..., 2] = (lengthwise, across) if along == "x" else (across, lengthwise)
    points[..., 1] = y + 0.007 + wave
    scale = SCALE[material]
    uv[..., 0], uv[..., 1] = s[None, :] * scale[0], t[:, None] * length / width * scale[1]
    flip = along != "x"
    shape.sheet(material, points[:, ::-1] if flip else points, uv[:, ::-1] if flip else uv)
    for i, j, k in ((0, 0, 1), (0, -1, 1), (0, 0, 0), (-1, 0, 0)):          # Its edges
        line = points[:, j] if k else points[i, :]
        low = line.copy(); low[:, 1] = y
        rim = np.array([low, line])
        outside_ = np.cross(rim[0, 1] - rim[0, 0], rim[1, 0] - rim[0, 0]) @ (line.mean(0) - points.mean((0, 1)))
        uv_ = np.stack([np.stack([np.linspace(0, len(line) * 0.1, len(line)), np.full(len(line), v)], 1) for v in (0.0, 0.007)])
        shape.sheet(material, rim if outside_ > 0 else rim[:, ::-1], uv_)
    axis = X if along == "x" else Z
    for end, way in ((0, -1), (rows - 1, 1)):
        a, b = points[end, 0], points[end, -1]
        n = int(width / 0.035)
        for i in range(n):
            p, q = a + (b - a) * (i / n), a + (b - a) * ((i + 0.62) / n)
            tip = (p + q) / 2 + axis * way * random.uniform(0.045, 0.075) + (b - a) / width * random.uniform(-0.02, 0.02)
            tip[1] = y + 0.003
            corners = [p, q, tip]
            if np.cross(q - p, tip - p)[1] < 0:
                corners = [q, p, tip]
            shape.add("Linen", corners, [Y] * 3, np.array([(0, 0), (0.02, 0), (0.01, 0.06)]), [(0, 1, 2)])
    soft_dark(shade, (sum(x) / 2, y - 0.002, sum(z) / 2), ((x[1] - x[0]) / 2 - 0.02, (z[1] - z[0]) / 2 - 0.02), 0.07, strength=0.7)


def on_wall(facing, at, along, height, tilt=0.0, lift=0.0):
    """A place for something flat on a wall, whose front looks along facing. tilt: how crooked it hangs, in degrees"""
    facing = vec(facing)
    m = np.eye(4)
    right = np.cross(Y, facing)
    m[:3, 0], m[:3, 1], m[:3, 2] = right, Y, facing
    m[:3, :3] = m[:3, :3] @ turn(tilt, 2)
    m[:3, 3] = facing * (at * sum(facing) + lift)
    m[2 if abs(facing[0]) > 0.5 else 0, 3] = along
    m[1, 3] = height
    return m


def furnish(model):
    below, above = model.shape("Shade | below"), model.shape("Shade | above")
    papers = {F0: model.shape("Loose | below"), F1: model.shape("Loose | above")}
    count = {}

    def stand(kind, shape, x, z, yaw=0.0, floor=F0, y=0.0, tilt=0.0, roll=0.0, dark=0.9, spread=0.16, name=None, group="Thing"):
        """Puts a thing on the floor, with a soft dark place below it. group: Soft for what one can walk into"""
        count[kind] = count.get(kind, 0) + 1
        name = name or (kind if count[kind] == 1 else f"{kind} {count[kind]}")
        made = model.shapes.get("Thing | " + kind)
        if made is None:
            made = shape() if callable(shape) else shape
        model.thing(f"{group} | {name}", made, place((x, floor + y, z), yaw, tilt, roll), "Thing | " + kind)
        if dark > 0:
            low, high = made.bounds()
            m = turn(yaw)
            middle = m @ vec((low[0] + high[0]) / 2, 0, (low[2] + high[2]) / 2)
            soft_dark(below if floor == F0 else above, (x + middle[0], floor, z + middle[2]), (max((high[0] - low[0]) / 2 - 0.03, 0.02), max((high[2] - low[2]) / 2 - 0.03, 0.02)), spread, right=m @ X, strength=dark)
        return made

    def picture(kind, width, height, facing, at, along, y, tilt=0.0, crack=None, gold=True):
        name = f"Picture | {kind}"
        while name in [node[0] for node in model.nodes]:
            name += "'"
        model.thing(name, Things.picture_frame(width, height, kind, HousePictures.PHOTOS, crack=crack, gold=gold), on_wall(facing, at, along, y, tilt))
        shade = below if y < C0 else above
        soft_dark(shade, on_wall(facing, at, along, y - 0.02)[:3, 3], (width / 2 + 0.03, height / 2 + 0.03), 0.07, up=facing, right=np.cross(Y, facing), strength=0.75)

    def lamp(name, shape, x, y, z, strength, reach, wide, on=False, way=None, yaw=0.0, switch=None):
        """The object, a mark for the light (its size: strength, how far it shines, half the angle of the beam), and its switch"""
        model.thing(f"Lamp | {name}", shape, place((x, y, z), yaw))
        down = place((x, y, z)) @ np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1.0]]) if way is None else place((x, y, z), way[0], way[1])
        model.mark(("Light on | " if on else "Light off | ") + name, down, (strength, reach, wide))
        if switch:
            facing, at, along, height = switch
            model.thing(f"Switch | {name}", Things.switch, on_wall(facing, at, along, height), "Switch")

    def hide(kind, name, x, z, floor, height, look, enter):
        """look: the direction from there to what can be seen. enter: (x, z) where one stands before"""
        yaw = math.degrees(math.atan2(-look[0], -look[1]))
        model.mark(f"Hide | {kind} | {name}", place((x, floor, z), yaw), (1, height, 1))
        model.mark(f"Enter | {name}", place((enter[0], floor, enter[1])))

    props = Things.props()

    def prop(name, x, z, on, yaw=0.0, roll=0.0, label=None, lift=0.0):
        shape, low = props[name]
        model.thing(f"Prop | {label or name}", shape, place((x, on + low + 0.001 + lift, z), yaw, roll=roll), f"Prop | {name}")

    # Hallway below
    strip_of_carpet(model.shape("Carpet | Hallway below"), below, (-2.75, 3.75), (-2.72, -1.42), F0, seed=1)
    stand("Tall clock", Things.tall_clock, -1.22, -1.0 - 0.14, 180)
    table = stand("Hall table", Things.console, 0.55, -1.0, 180)
    Things.telephone(table, (0.24, 0.80, 0.17), 20)
    table.lathe("Blue paint", [(0.0, 0.80), (0.040, 0.80), (0.062, 0.87), (0.040, 0.95), (0.030, 0.99), (0.044, 1.02), (0.040, 1.02), (0.0, 0.97)], (-0.30, 0, 0.17), sides=12)
    for k in range(7):                          # What is left of some flowers
        a = k * 2.4
        table.tube("Dark wood", [(-0.30, 0.98, 0.17), (-0.30 + 0.05 * math.cos(a), 1.12, 0.17 + 0.05 * math.sin(a)), (-0.30 + 0.12 * math.cos(a), 1.19 - 0.02 * k % 0.05, 0.17 + 0.10 * math.sin(a))], [0.003, 0.0025, 0.0015], sides=3)
    model.thing("Picture | Mirror", Things.mirror(0.55, 0.72), on_wall(-Z, -1.0, 0.55, F0 + 1.62, 3))
    prop("Torch", 0.52, -1.15, F0 + 0.80, 70)
    prop("Key", 0.36, -1.19, F0 + 0.80, 25)
    picture("couple", 0.36, 0.44, -Z, -1.0, 1.18, F0 + 1.62, 5, 0)
    picture("flowers", 0.26, 0.30, -Z, -1.0, -0.42, F0 + 1.58, -4, gold=False)
    picture("house", 0.42, 0.32, X, -IN_X, -3.95, F0 + 1.55, -7, 1)
    stand("Pram", Things.pram, -3.72, -1.52, 118)
    lamp("Hallway below", Things.hanging_lamp(0.42), 1.0, C0 - 0.42, -2.15, 3.2, 6.5, 1.15, switch=(-Z, -1.0, 3.05, F0 + 1.25))

    # Cloakroom
    coats = [(-0.62, "Dark cloth", 0.21, 1.22), (-0.50, "Brown cloth", 0.20, 1.12), (-0.36, "Dark cloth", 0.22, 1.28), (-0.20, "Red cloth", 0.18, 1.02), (-0.06, "Brown cloth", 0.21, 1.25), (0.10, "Dark cloth", 0.20, 1.15),
             (0.27, "Dark cloth", 0.21, 1.26), (0.42, "Brown cloth", 0.18, 0.98)]
    rail = Things.clothes_rail(1.45, 1.74, coats, 3)
    rail.tube("Iron", [(0.715, 1.74, 0.0), (0.715, C0 - F0 - 0.004, 0.0)], 0.009, sides=5, caps=False)       # Hangs from the ceiling
    rail.lathe("Iron", [(0.0, -0.014), (0.036, -0.010), (0.040, 0.0)], (0.715, C0 - F0, 0.0), sides=9)
    stand("Coats", rail, 0.85 + 0.725, -3.80, 0, dark=0.6, group="Soft")
    hide("Behind", "Coats", 1.45, -4.22, F0, 2.6, (0.15, 1.0), (2.75, -3.6))
    seat = stand("Bench", lambda: Things.bench(1.05), 3.35, STAIR_LOW, 0)
    Things.shoes(seat, (-0.30, 0.0, 0.22), 8)
    Things.shoes(seat, (0.10, 0.0, 0.20), -14, "Brown cloth", 0.72)
    Things.shoes(seat, (0.36, 0.0, 0.24), 20, "Red paint", 0.55)
    stand("Umbrellas", Things.umbrella_stand, 4.02, -3.66)

    # Living room
    strip_of_carpet(model.shape("Carpet | Living room"), below, (0.95, 3.75), (0.40, 2.50), F0, "Rug", seed=2)
    dining = stand("Dining table", lambda: Things.table(2.20, 1.10, 0.88), 2.35, 1.45, dark=0.55, spread=0.35)
    for x, z in ((-0.72, 0.36), (0.02, 0.36), (0.72, 0.36), (-0.70, -0.36), (0.74, -0.36)):
        Things.plate(dining, (x, 0.881, z), 0.125)
    for x, z, yaw in ((1.63, 2.32, 180), (2.40, 2.40, 172), (3.10, 2.28, 186), (3.12, 0.58, 12)):
        stand("Chair", Things.chair, x, z, yaw, dark=0.5)
    stand("Chair", Things.chair, 3.86, 1.62, 168, y=0.215, tilt=-94, dark=0.6, name="Chair that fell over")
    prop("Candle", 2.36, 1.46, F0 + 0.88)
    prop("Bottle", 2.02, 1.32, F0 + 0.88)
    prop("Cup", 1.86, 1.70, F0 + 0.88, label="Cup 1")
    prop("Cup", 3.14, 1.66, F0 + 0.88, label="Cup 2")
    hide("UnderTable", "Dining table", 2.35, 1.45, F0, 0.80, (-0.15, -1.0), (0.85, 1.45))
    fire = stand("Fireplace", Things.fireplace, 2.20, IN_Z, 180, dark=0)
    fire.lathe("Brass", [(0.0, 1.21), (0.050, 1.21), (0.014, 1.23), (0.010, 1.33), (0.020, 1.35), (0.0, 1.35)], (-0.52, 0, 0.50), sides=9)
    fire.lathe("Brass", [(0.0, 1.21), (0.050, 1.21), (0.014, 1.23), (0.010, 1.33), (0.020, 1.35), (0.0, 1.35)], (0.50, 0, 0.50), sides=9)
    shell_ = model.shape("Shell | Living room")
    for facing, at, a, b in ((-Z, IN_Z - 0.42, 1.50, 2.90), (-X, 1.50, IN_Z - 0.42, IN_Z), (X, 2.90, IN_Z - 0.42, IN_Z)):
        shell_.wall("Living paper", facing, at, (a, F0 + 1.10), (b, C0 + 0.03), start=F0)
        shell_.sweep("Dark wood", CORNICE, side_path(facing, at, a - (0.092 if facing is not X and facing is not -X and abs(facing[2]) > 0.5 else 0.0), b + (0.092 if abs(facing[2]) > 0.5 else 0.0), C0, back=True), -Y, caps=True)
    picture("mother", 0.80, 0.58, -Z, IN_Z - 0.42, 2.20, F0 + 1.84, 2.5, 2)
    stand("Armchair", lambda: Things.seat_for(1), 1.22, 3.44, 58)
    stand("Armchair", lambda: Things.seat_for(1), 3.36, 3.24, -42, name="Armchair 2")
    stand("Piano", Things.piano, 0.52, -0.85 + 0.30, 0)
    stand("Stool", Things.stool, 0.46, 0.00, 10)
    buffet = stand("Sideboard", Things.sideboard, -0.35, 1.45, 90)
    for k, (x, z, r) in enumerate(((-0.40, 0.24, 0.13), (-0.40, 0.24, 0.13), (-0.40, 0.24, 0.13), (0.30, 0.20, 0.10))):
        Things.plate(buffet, (x, 0.921 + 0.012 * k * (k < 3), z), r)
    buffet.lathe("Brass", [(0.0, 0.92), (0.050, 0.92), (0.020, 0.94), (0.060, 1.02), (0.070, 1.10), (0.066, 1.10), (0.052, 1.02), (0.0, 0.95)], (0.02, 0, 0.24), sides=11)
    prop("Matches", -0.10, 1.05, F0 + 0.92, 30)
    stand("Bookcase", Things.bookcase, IN_X, 3.86, -90)
    prop("Book", 2.72, 3.62, F0 + 0.035, 24)
    picture("child", 0.28, 0.38, X, -0.35, 0.18, F0 + 1.72, 4, 3)
    picture("sea", 0.52, 0.34, X, -0.35, 1.45, F0 + 1.75, -5)
    lamp("Living room", Things.hanging_lamp(0.80, 0.24), 2.35, C0 - 0.80, 1.45, 4.0, 6.0, 1.10, switch=(Z, -0.85, 1.44, F0 + 1.25))
    lamp("Reading lamp", Things.standing_lamp(1.45, wide=0.23, tall=0.28), 3.42, F0 + 1.45, 4.22, 2.6, 4.5, 0.95)

    # Kitchen
    stand("Sink", lambda: Things.counter(2.72, sink=(-0.06, 0.50, 0.11, 0.49)), -IN_X, 3.13, 90)
    stand("Counter", lambda: Things.counter(1.50), -2.90, IN_Z, 180)
    stand("Stove", Things.stove, -1.82, IN_Z, 180)
    stand("Fridge", Things.fridge, -0.50, 2.10, -90)
    cupboards = Things.wall_cupboard(0.86)
    model.thing("Thing | Wall cupboard", cupboards, on_wall(X, -IN_X, 4.03, F0 + 1.46))
    kitchen = stand("Kitchen table", lambda: Things.table(0.92, 0.72, 0.78, "White wood", 0.030, 0.034), -1.28, 1.02, 90, dark=0.55)
    Things.plate(kitchen, (-0.16, 0.781, 0.05), 0.12)
    kitchen.lathe("Enamel", [(0.0, 0.784), (0.05, 0.784), (0.085, 0.83), (0.081, 0.83), (0.046, 0.79), (0.0, 0.79)], (0.22, 0, -0.10), sides=12)
    stand("Chair", Things.chair, -1.32, 1.70, 186, dark=0.5)
    stand("Chair", Things.chair, -1.98, 0.92, 70, dark=0.5)
    shelf = Things.wall_shelf(0.95)
    for i, (r, h, material) in enumerate(((0.045, 0.13, "Lamp glass"), (0.040, 0.10, "Red paint"), (0.040, 0.10, "Enamel"), (0.050, 0.15, "Lamp glass"), (0.036, 0.09, "Bottle glass"), (0.044, 0.12, "Enamel"))):
        Things.jar(shelf, (-0.38 + 0.148 * i, 0.022, 0.08), r, h, material)
    model.thing("Thing | Kitchen shelf", shelf, on_wall(-X, -0.50, 0.62, F0 + 1.55))
    prop("Knife", -1.20, 1.26, F0 + 0.78, 65)
    prop("Mug", -4.02, 2.05, F0 + 0.90, 200)
    prop("Mug", -3.10, 4.22, F0 + 0.90, 40, label="Mug 2")
    lamp("Kitchen", Things.hanging_lamp(0.62, 0.20, "enamel"), -2.35, C0 - 0.62, 1.95, 3.6, 5.5, 1.05, on=True, switch=(Z, -0.85, -3.16, F0 + 1.25))

    # Cupboard under the stairs
    stand("Carton", Things.carton, -0.98, -4.05, 12)
    stand("Carton", Things.carton, -1.45, -3.80, -20)
    clutter = Shape(33)
    Things.broom(clutter, (0.06, 0.0, 0.01), 2, 90)
    Things.bucket(clutter, (-0.22, 0, 0.05))
    stand("Broom", clutter, 0.60, -4.36, 0, dark=0.5)
    hide("InCloset", "Cupboard under the stairs", 0.0, -3.98, F0, 1.85, (0.0, 1.0), (0.23, -2.55))

    # On the stairs
    picture("family", 0.30, 0.38, Z, STAIR_LOW, -2.05, nose(-2.05) + 1.34, 6, 1)
    picture("sea", 0.40, 0.26, Z, STAIR_LOW, 0.22, nose(0.22) + 1.36, -8, gold=False)
    picture("house", 0.40, 0.30, Z, STAIR_LOW, 1.40, F1 + 1.50, 5, 3)
    lamp("Stairs", Things.hanging_lamp(1.15, 0.17), -0.35, C1 - 1.15, -3.96, 3.2, 7.0, 0.85, switch=(Z, STAIR_LOW, 1.92, F1 + 1.25))

    # The hallway of the picture
    strip_of_carpet(model.shape("Carpet | Hallway above"), above, (-3.95, 4.02), (-2.86, -1.14), F1, seed=5)
    picture("family", 0.30, 0.38, -Z, -0.70, 1.92, F1 + 1.45, -14, 0)
    picture("house", 0.29, 0.23, -Z, -0.70, 2.20, F1 + 1.04, -12, 1)
    picture("couple", 0.31, 0.40, Z, HALL_LOW, 3.06, F1 + 1.72, 5, 3)
    picture("child", 0.27, 0.36, Z, HALL_LOW, 0.12, F1 + 1.62, -5, 2)
    picture("mother", 0.52, 0.38, Z, HALL_LOW, -1.55, F1 + 1.58, 8)
    picture("flowers", 0.30, 0.34, -Z, -0.70, -1.05, F1 + 1.60, 5, gold=False)
    picture("sea", 0.44, 0.28, -Z, -0.70, -1.95, F1 + 1.52, -6, 1)
    lamp("Hallway above", Things.wall_lamp, -0.72, F1 + 1.86, HALL_LOW + 0.13, 1.6, 5.0, 1.25, way=(180, -45), switch=(Z, HALL_LOW, 2.23, F1 + 1.25))

    # Bedroom
    strip_of_carpet(model.shape("Carpet | Bedroom"), above, (-1.25, 0.95), (1.45, 3.65), F1, "Rug", along="z", seed=7)
    stand("Bed", Things.bed, 1.43, 2.88, -90, F1, dark=0.92, spread=0.30)
    hide("UnderBed", "Bed", 0.30, 2.88, F1, 0.42, (-0.75, -1.0), (0.30, 1.45))
    stand("Nightstand", Things.nightstand, 1.45, 1.78, -90, F1)
    lamp("Bedroom", Things.standing_lamp(0.40, 0.085, 0.15, 0.19), 1.24, F1 + 0.625 + 0.40, 1.78, 3.4, 5.0, 1.30, on=True)
    prop("Book", 1.10, 1.90, F1 + 0.625, -15, label="Book by the bed")
    stand("Wardrobe", Things.wardrobe, SIDE[1], 0.42, 90, F1)
    stand("Clothes in the wardrobe", Things.wardrobe_clothes, SIDE[1], 0.42, 90, F1, dark=0, group="Soft")
    wide, high = 0.668, 1.93
    for name, z, hand in (("left", 0.42 + 0.67, 1), ("right", 0.42 - 0.67, -1)):       # As seen by somebody in front of it
        where = place((SIDE[1] + 0.62 + 0.012, F1 + 0.12, z), 90)
        model.thing(f"Door | Wardrobe {name}", Things.wardrobe_door(wide, high, hand), where)
        model.mark(f"Open | Wardrobe {name}", where @ place(yaw=-hand * 112), (wide, high, 0.022))
    hide("InWardrobe", "Wardrobe", SIDE[1] + 0.32, 0.42, F1 + 0.115, 1.77, (1.0, 0.0), (-0.62, 0.42))
    stand("Dresser", Things.dresser, 0.90, IN_Z, 180, F1)
    prop("Music box", 0.62, 4.22, F1 + 0.80, 170)
    stand("Chair", Things.chair, -0.31, -0.28, 4, F1, dark=0.5)
    picture("couple", 0.34, 0.42, X, SIDE[1], 2.42, F1 + 1.55, -4)
    picture("mother", 0.62, 0.44, -X, 1.45, 2.88, F1 + 1.86, 3, 0)

    # Child's room
    stand("Child's bed", lambda: Things.bed(0.86, 1.78, 0.34, "White wood", small=True), 2.12, IN_Z - 0.46, 180, F1, spread=0.22)
    room = model.shape("Shell | Child's room")
    for facing, at, a, b in ((-Z, IN_Z - 0.42, 1.60, 2.90), (X, 2.90, IN_Z - 0.42, IN_Z)):
        room.wall("Star paper", facing, at, (a, F1 - 0.03), (b, C1 + 0.03), start=F1)
        room.sweep("White wood", BASEBOARD, side_path(facing, at, a, b + (0.024 if facing[2] else 0), F1), Y, caps=True)
        room.sweep("White wood", CORNICE, side_path(facing, at, a, b + (0.092 if facing[2] else 0), C1, back=True), -Y, caps=True)
    stand("Toy chest", Things.toy_chest, 3.50, 4.22, 180, F1)
    stand("Rocking horse", Things.rocking_horse, 3.30, 2.45, 28, F1)
    stand("Small table", Things.small_table, 2.06, 1.02, 90, F1, dark=0.55)
    stand("Small chair", Things.small_chair, 2.06, 0.36, 4, F1, dark=0.5)
    stand("Small chair", Things.small_chair, 2.60, 1.10, -84, F1, dark=0.5)
    stand("Model of this house", Things.model_house, 3.90, 3.42, -96, F1)
    toy = Shape(66)
    Things.blocks(toy, (0, 0, 0))
    stand("Blocks", toy, 2.86, 1.62, 15, F1, dark=0.35, spread=0.06)
    friend = Shape(67)
    Things.bear(friend, (0, 0, 0))
    stand("Bear", friend, 2.10, 3.42, 170, F1, y=0.655, dark=0)
    prop("Ball", 3.75, 1.62, F1)
    prop("Toy car", 2.52, 1.86, F1, 40)
    hanging = Shape(68)
    Things.mobile(hanging, (0, 0, 0))
    model.thing("Soft | Mobile", hanging, place((2.15, C1, 2.95)))
    for i, (z, y, tilt, size) in enumerate(((2.35, 1.42, 5, 0.27), (2.72, 1.52, -6, 0.30), (3.12, 1.38, 3, 0.26), (3.46, 1.60, -9, 0.29), (2.05, 1.62, 8, 0.25))):
        sheet_ = Shape(i)
        half = size / 2
        sheet_.quad("Photographs", (-half, -half, 0), (size, 0, 0), (0, size, 0), whole=(0.2 * i + 0.002, 0.002, 0.196, 0.196))
        model.thing(f"Loose | Drawing {i + 1}", sheet_, on_wall(X, 1.60, z, F1 + y, tilt, 0.004))
    lamp("Child's room", Things.hanging_lamp(0.50, 0.21), 3.05, C1 - 0.50, 1.55, 3.0, 5.0, 1.10, switch=(Z, -0.55, 2.28, F1 + 1.25))

    # Bathroom
    tub, water = Things.bathtub()
    stand("Bathtub", tub, -3.84, 1.46, 90, F1, spread=0.2)
    stand("Bath water", water, -3.84, 1.46, 90, F1, dark=0, group="Soft")
    hide("Behind", "Bathtub", -3.84, 1.40, F1 + 0.21, 1.6, (1.0, -0.5), (-2.95, 1.45))
    stand("Toilet", Things.toilet, SIDE[0], 0.20, -90, F1)
    stand("Basin", Things.basin, SIDE[0], 0.94, -90, F1)
    model.thing("Picture | Bathroom mirror", Things.mirror(0.46, 0.60, "Dark wood"), on_wall(-X, SIDE[0], 0.94, F1 + 1.58, 2))
    curtain = model.shape("Soft | Shower curtain")
    shower_curtain(curtain, model.shape("Frame | Windows above"))
    lamp("Bathroom", Things.hanging_lamp(0.34, 0.15), -2.95, C1 - 0.34, 0.95, 2.6, 4.5, 1.05, switch=(Z, -0.55, -2.46, F1 + 1.25))

    # Dressing room and closets
    clothes = [(-0.86, "Dark cloth", 0.20, 1.15), (-0.72, "Linen", 0.18, 1.25), (-0.55, "Red cloth", 0.17, 1.20), (-0.38, "Brown cloth", 0.20, 1.05), (-0.22, "Linen", 0.18, 0.85), (-0.04, "Dark cloth", 0.21, 1.22),
               (0.12, "Blue cloth", 0.17, 1.28), (0.27, "Brown cloth", 0.19, 0.95), (0.48, "Dark cloth", 0.20, 1.18), (0.63, "Red cloth", 0.17, 1.10), (0.84, "Dark cloth", 0.19, 1.20)]
    rail = Things.clothes_rail(2.05, 1.76, clothes, 5)
    rail.box("Dark wood", (-1.025, 1.86, -0.62), (1.025, 1.885, 0.16), grain=0)
    stand("Clothes", rail, -3.62, 3.475, 90, F1, dark=0.6, group="Soft")
    hide("Behind", "Clothes", -4.0, 3.70, F1, 1.8, (1.0, -0.15), (-2.85, 2.95))
    stand("Suitcase", Things.suitcase, -2.62, 4.32, 176, F1)
    stand("Suitcase", lambda: Things.suitcase("Red cloth"), -3.90, 2.66, 8, F1, y=1.885, dark=0, name="Suitcase on the shelf")
    stand("Carton", Things.carton, -3.88, 4.05, 100, F1, y=1.885, dark=0)
    lamp("Dressing room", Things.hanging_lamp(0.40, kind="bulb"), -2.80, C1 - 0.40, 3.30, 2.0, 3.6, 1.0, switch=(-X, SIDE[0], 2.62, F1 + 1.25))
    stand("Linen shelves", lambda: Things.shelves(0.98, 0.40, (0.42, 0.80, 1.18, 1.56), seed=2), 3.74, STAIR_HIGH, 180, F1)
    hide("InCloset", "Linen closet", 3.55, -4.18, F1, 2.4, (-1.0, 0.25), (1.45, -3.95))
    brooms = Shape(34)
    Things.broom(brooms, (-0.55, 0, 0.12), 5, 30)
    Things.broom(brooms, (-0.40, 0, 0.10), 6, -20, mop=True)
    Things.bucket(brooms, (-0.30, 0, 0.30))
    stand("Brooms", brooms, -3.60, STAIR_LOW, 0, F1, dark=0.4)
    stand("Broom shelf", lambda: Things.shelves(1.55, 0.30, (1.85,), linen=False), -3.475, STAIR_LOW, 0, F1, dark=0)
    stand("Carton", Things.carton, -3.30, -4.33, 4, F1, y=1.85, dark=0)
    hide("InCloset", "Broom closet", -3.35, -3.98, F1, 1.8, (-0.2, 1.0), (-3.0, -2.5))

    # In front of the door
    mat = model.shape("Carpet | Doormat")
    mat.box("Brown cloth", (4.62, F0 - 0.019, -2.42), (5.12, F0 - 0.004, -1.58), bevel=0.004, skip="-y")
    stand("Chair", Things.chair, 5.15, -3.86, 62, F0, y=-0.02, dark=0, name="Chair on the porch")
    lamp("Porch", Things.wall_lamp, OUT_X + 0.155, F0 + 1.95, -1.08, 1.8, 6.0, 1.15, on=True, way=(-90, -42), yaw=90, switch=(-X, IN_X, -1.16, F0 + 1.25))
    age(papers)


def shower_curtain(shape, hard):
    """Around the bathtub, on a rail. Half of its hooks have come off."""
    y = F1 + 2.36
    path = [(-IN_X, y, 0.60), (-3.52, y, 0.60), (-3.44, y, 0.70), (-3.44, y, 2.28)]
    hard.tube("Steel", path, 0.011, sides=6, caps=False)
    hard.tube("Steel", [(-3.44, y, 1.50), (-3.44, C1, 1.50)], 0.007, sides=5, caps=False)
    rows, columns = 8, 33
    points = np.empty((rows, columns, 3))
    for i, t in enumerate(np.linspace(0, 1, rows)):
        for j, s in enumerate(np.linspace(0, 1, columns)):
            sag = 0.30 * max(math.sin((s - 0.55) / 0.45 * math.pi), 0) ** 1.3 if s > 0.55 else 0.0
            z = 1.18 + 1.02 * s
            points[i, j] = -3.44 + 0.030 * math.sin(s * 50 + t) * (0.6 + 0.6 * t) + 0.02 * t, y - 0.03 - sag * (1 - 0.55 * t) - 2.00 * t * (1 - 0.06 * math.sin(s * 9)), z
    shape.sheet("Curtain", points[:, ::-1])


def age(papers):
    """Paper that peels, paint that flakes, and what lies on the floor"""
    def tear(facing, at, along, y, wide, high, seed, strips=2):
        """along: the middle of the place. y: its lower end"""
        facing = vec(facing)
        right = np.cross(Y, facing)
        corner = facing * (at * sum(facing))
        corner[2 if abs(facing[0]) > 0.5 else 0] = along
        corner[1] = y
        torn_paper(papers[F0 if y < C0 else F1], corner - right * wide / 2, right, wide, high, seed, strips)

    def fray(facing, at, along, y, high, which, mirrored=False):
        """Shreds on the frame of a door. along: its middle"""
        facing = vec(facing)
        right = np.cross(Y, facing)
        corner = facing * (at * sum(facing) + 0.0335)
        corner[2 if abs(facing[0]) > 0.5 else 0] = along
        corner[1] = y
        shreds(papers[F0 if y < C0 else F1], corner - right * 0.075, right, 0.15, high, which, mirrored)

    # The hallway of the picture. Its left wall, its right one, and its end
    for along, y, wide, high, seed, strips in ((2.47, 0.50, 0.22, 0.86, 1, 3), (2.30, 1.76, 0.24, 0.74, 2, 2), (1.60, 0.50, 0.14, 0.46, 5, 1), (1.50, 1.86, 0.16, 0.52, 3, 2), (-0.32, 0.55, 0.22, 0.72, 6, 2),
                                               (-1.50, 1.70, 0.22, 0.75, 7, 2), (-2.38, 0.62, 0.20, 0.70, 8, 2), (-4.04, 1.20, 0.22, 0.90, 9, 2)):
        tear(-Z, -0.70, along, F1 + y, wide, high, seed, strips)
    for along, y, wide, high, seed, strips in ((2.56, 0.78, 0.18, 0.56, 21, 2), (2.60, 1.44, 0.15, 0.46, 22, 2), (2.30, 1.58, 0.10, 0.34, 24, 1), (3.40, 0.62, 0.20, 0.66, 23, 2), (3.90, 1.05, 0.24, 0.95, 25, 2),
                                               (0.42, 0.55, 0.20, 0.62, 26, 2), (-0.32, 1.52, 0.24, 0.80, 27, 2), (-1.10, 0.50, 0.20, 0.62, 28, 2), (-2.35, 1.00, 0.28, 0.95, 29, 2), (-2.80, 1.90, 0.16, 0.50, 30, 1)):
        tear(Z, HALL_LOW, along, F1 + y, wide, high, seed, strips)
    for along, y, wide, high, seed in ((-2.98, 1.25, 0.22, 0.90, 41), (-0.98, 0.55, 0.20, 0.72, 42)):
        tear(X, -IN_X, along, F1 + y, wide, high, seed)
    for along, y, wide, high, seed in ((3.30, 0.80, 0.24, 0.85, 51), (1.42, 0.52, 0.15, 0.50, 52), (-0.66, 1.62, 0.24, 0.78, 53), (-3.62, 1.05, 0.30, 1.05, 54), (-1.60, 1.95, 0.14, 0.45, 55)):
        tear(-Z, -1.00, along, F0 + y, wide, high, seed)
    for along, y, wide, high, seed in ((0.84, 1.20, 0.18, 0.78, 61), (-0.64, 1.50, 0.24, 0.80, 62), (4.08, 0.80, 0.18, 0.80, 63)):
        tear(Z, HALL_LOW, along, F0 + y, wide, high, seed)
    for along, y, wide, high, seed in ((-1.62, 3.35, 0.28, 0.95, 71), (-2.60, 1.85, 0.24, 0.80, 72), (0.55, 4.35, 0.20, 0.72, 73)):
        tear(Z, STAIR_LOW, along, y, wide, high, seed)
    for along, y, wide, high, seed in ((3.85, 1.42, 0.24, 0.80, 81), (-0.10, 1.20, 0.20, 0.75, 82)):
        tear(Z, -0.85, along, F0 + y, wide, high, seed)
    for along, y, wide, high, seed in ((0.62, 1.45, 0.26, 0.85, 83), (2.62, 1.10, 0.20, 0.68, 84)):
        tear(X, -0.35, along, F0 + y, wide, high, seed)
    for along, y, wide, high, seed in ((0.18, 1.00, 0.26, 0.95, 85), (4.26, 0.62, 0.20, 0.75, 86), (3.62, 1.72, 0.22, 0.70, 87)):
        tear(-X, 1.45, along, F1 + y, wide, high, seed)
    tear(X, SIDE[1], 2.12, F1 + 1.62, 0.24, 0.75, 88)
    for along, y, wide, high, seed in ((0.52, 1.10, 0.24, 0.85, 91), (1.62, 1.62, 0.24, 0.70, 92)):
        tear(X, 1.60, along, F1 + y, wide, high, seed)

    half = CASING / 2
    for facing, at, along, y, high, which, mirrored in (
            (-Z, -0.70, 2.70 - half, F1 + 0.42, 1.10, 0, False), (-Z, -0.70, 2.70 - half, F1 + 1.55, 0.62, 1, True), (-Z, -0.70, 3.90 + half, F1 + 0.30, 0.95, 1, False), (-Z, -0.70, 1.25 + half, F1 + 0.35, 0.80, 0, True),
            (Z, HALL_LOW, 2.0 + half, F1 + 0.28, 0.85, 1, False), (Z, HALL_LOW, 0.80 - half, F1 + 1.10, 0.75, 0, True), (-Z, -1.00, 1.60 - half, F0 + 0.35, 0.90, 1, True), (-Z, -1.00, -1.80 + half, F0 + 0.8, 0.85, 0, False)):
        fray(facing, at, along, y, high, which, mirrored)

    for at, way, length, seed, y in (((1.75, 0, -1.72), (1, 0, 0.35), 1.45, 1, C1), ((0.85, 0, -2.55), (1, 0, -0.5), 1.05, 2, C1), ((-0.9, 0, -1.55), (0.6, 0, 1), 0.90, 3, C1), ((-2.6, 0, -2.4), (1, 0, 0.15), 1.20, 4, C1),
                                     ((1.9, 0, -1.9), (1, 0, -0.4), 1.10, 5, C0), ((-1.7, 0, -2.2), (0.8, 0, 0.7), 0.90, 6, C0), ((-0.4, 0, 1.1), (1, 0, 0.7), 1.0, 7, C1), ((3.1, 0, 2.9), (0.5, 0, 1), 0.9, 8, C1),
                                     ((1.2, 0, 2.6), (1, 0, 0.3), 1.1, 9, C0), ((-2.9, 0, 0.6), (0.4, 0, 1), 0.9, 10, C0)):
        ceiling_flakes(papers[F0 if y == C0 else F1], at, way, length, seed, y)
    above, below = papers[F1], papers[F0]
    hole(above, (2.55, C1, -2.45), -Y, 0.72, 20, X)
    hole(above, (-1.70, C1, -1.20), -Y, 0.60, -35, X)
    hole(below, (0.40, C0, -1.55), -Y, 0.70, 60, X)
    hole(below, (-2.05, 4.42, STAIR_LOW), Z, 0.62, 12)
    hole(below, (3.20, C0, 0.40), -Y, 0.85, 15, X)
    hole(below, (-0.50, F0 + 1.95, 1.30), -X, 0.66, -8)
    hole(below, (-3.30, C0, 2.60), -Y, 0.70, 100, X)
    hole(above, (0.20, C1, 3.60), -Y, 0.75, 40, X)
    hole(above, (SIDE[0], F1 + 1.95, 0.42), -X, 0.55, 5)
    paper_scraps(above, (-3.9, -3.10), (3.9, -2.92), F1, 13, 1)
    paper_scraps(above, (-3.9, -1.06), (3.9, -0.86), F1, 12, 2)
    paper_scraps(above, (-3.0, -2.7), (3.4, -1.3), F1 + 0.010, 8, 3)
    paper_scraps(below, (-3.6, -3.1), (3.9, -2.85), F0, 10, 4)
    paper_scraps(below, (-3.4, -1.30), (3.9, -1.15), F0, 7, 5)
    paper_scraps(below, (0.0, 2.4), (3.6, 3.6), F0, 8, 6)
    paper_scraps(below, (-3.4, 0.0), (-1.2, 3.6), F0, 7, 7)
    paper_scraps(above, (-1.7, -0.2), (1.2, 1.4), F1, 8, 8)
    paper_scraps(above, (1.8, 0.0), (4.0, 3.6), F1, 10, 9)


# --- Putting it together -----------------------------------------------------------------------------------------------------

class Model:
    """The objects of the house, by name"""

    def __init__(self):
        self.shapes, self.nodes, self.marks = {}, [], []

    def shape(self, name):
        """A mesh without a place of its own: everything in it is where it belongs"""
        if name not in self.shapes:
            self.shapes[name] = Shape(len(self.shapes) + 1)
            self.nodes.append((name, name, np.eye(4)))
        return self.shapes[name]

    def thing(self, name, shape, where, kind=None):
        """An object with an origin. kind: things of the same kind share their mesh"""
        kind = kind or name
        self.shapes.setdefault(kind, shape() if callable(shape) else shape)
        self.nodes.append((name, kind, where))

    def mark(self, name, where, size=(1, 1, 1)):
        self.marks.append((name, where, size))

    def count(self):
        return sum(self.shapes[kind].count() for _, kind, _ in self.nodes)


def make_model():
    model = Model()
    for room in ROOMS:
        shell(room, model.shape(f"Shell | {room.name}"), model.shape("Shade | " + ("below" if room.y[0] == F0 else "above")))
        middle = [(a + b) / 2 for a, b in (room.x, room.y, room.z)]
        model.mark(f"Room | {room.name}", place(middle), [b - a for a, b in (room.x, room.y, room.z)])
    model.mark("Room | Stairs", place(((-IN_X + WELL[1]) / 2, (F0 + C1) / 2, (STAIR_LOW + STAIR_HIGH) / 2)), (WELL[1] + IN_X, C1 - F0, STAIR_HIGH - STAIR_LOW))
    # Only as far as one can stand in it. Its box lies in that of the stairs.
    model.mark("Room | Cupboard under the stairs", place((-0.135, F0 + 0.95, (STAIR_LOW + STAIR_HIGH) / 2)), (1.73, 1.90, STAIR_HIGH - STAIR_LOW))
    # The wall between the hallway and the stairs, as far as it is closed
    hall = model.shape("Shell | Hallway below")
    openings = [o for o in holes_in(2, HALL_LOW, (F0, C0))]
    hall.wall("Wallpaper", Z, HALL_LOW, (-0.90, F0 - 0.03), (IN_X + 0.03, C0 + 0.03), [o.hole() for o in openings], start=F0 + DADO["low"])
    hall.quad("Dark wood", (-0.90, F0, STAIR_HIGH), (0, 0, HALL_LOW - STAIR_HIGH), (0, C0 - F0, 0))
    hall.box("Dark wood", (-0.925, F0, STAIR_HIGH - 0.012), (-0.885, C0, HALL_LOW + 0.014), grain=1, bevel=0.005)
    dado(hall, "low", Z, HALL_LOW, -0.885, IN_X, F0, [(o.along[0] - CASING, o.along[1] + CASING) for o in openings], [])
    hall.sweep("Dark wood", CORNICE, side_path(Z, HALL_LOW, -0.90, IN_X, C0, back=True), -Y, caps=True)
    stairs(model.shape("Shell | Stairs"), model.shape("Frame | Stairs"), model.shape("Shade | below"))
    outside(model.shape("Outside | Walls"), model.shape("Outside | Roof"), model.shape("Outside | Porch"), model.shape("Outside | Bricks"))

    for o in OPENINGS:
        below = o.y[0] < C0
        name = "below" if below else "above"
        if o.kind == "window":
            sunbeams(model, o)
            window_parts(o, model.shape(f"Frame | Windows {name}"), model.shape("Outside | Trim"), model.shape(f"Glass | {name}"), model.shape(f"Soft | {name}"))
            outward = 1 if o.wall[1] in (OUT_X, OUT_Z) else -1
            middle = np.zeros(3)
            middle[o.across], middle[2 - o.across], middle[1] = sum(o.wall) / 2, sum(o.along) / 2, sum(o.y) / 2
            yaw = (90 if outward > 0 else -90) if o.across == 0 else (0 if outward > 0 else 180)
            model.mark(f"Window | {o.name}", place(middle, yaw), (o.along[1] - o.along[0], o.y[1] - o.y[0], THICK))
            continue
        frame(o, model.shape(f"Frame | Doors {name}"), model.shape("Outside | Trim"))
        if o.kind == "door":
            hang(model, o)
    furnish(model)
    mark_open_places(model)
    return model


def mark_open_places(model):
    """In every room, the place on the floor that is farthest away from furniture and walls: somewhere to walk to"""
    lying = []                                           # What stands or lies on the floor, as (floor, corners in X and Z)
    for name, kind, where in model.nodes:
        if name.split(" | ")[0] not in ("Thing", "Soft") or kind.startswith("Soft"):
            continue
        low, high = model.shapes[kind].bounds()
        corners = np.array([where @ np.append(np.where(pick, high, low), 1.0) for pick in np.ndindex(2, 2, 2)])[:, :3]
        lying.append((corners[:, 1].min(), corners[:, 1].max(), corners[:, 0].min(), corners[:, 0].max(), corners[:, 2].min(), corners[:, 2].max()))
    places = {"Stairs": (-3.58, F0, -3.90), "Cupboard under the stairs": (-0.05, F0, -3.92)}
    for room in ROOMS:
        floor, best = room.y[0], None
        near = [box for box in lying if box[0] < floor + 1.6 and box[1] > floor + 0.05]
        for x in np.arange(room.x[0] + 0.3, room.x[1] - 0.29, 0.05):
            for z in np.arange(room.z[0] + 0.3, room.z[1] - 0.29, 0.05):
                free = min(x - room.x[0], room.x[1] - x, z - room.z[0], room.z[1] - z, 1.1)
                for _, _, x0, x1, z0, z1 in near:
                    free = min(free, math.hypot(max(x0 - x, x - x1, 0.0), max(z0 - z, z - z1, 0.0)))
                score = free - 0.02 * math.hypot(x - sum(room.x) / 2, z - sum(room.z) / 2)
                if best is None or score > best[0]:
                    best = score, x, z
        places[room.name] = best[1], floor, best[2]
    for name, at in places.items():
        model.mark(f"Stand | {name}", place(at))


def hang(model, o):
    """Puts the leaf into a door frame, and marks how far it opens. Its origin is at the hinge, its leaf reaches to one side, and
    it opens towards its own +Z"""
    to, width, height = o.more["to"], o.along[1] - o.along[0], o.y[1] - o.y[0]
    axis, side = np.eye(3)[o.across], np.eye(3)[2 - o.across]
    normal = axis * to
    right = np.cross(Y, normal)                          # Its +X when it faces us
    at_high = o.more["hinge"] == "high"
    end = o.along[1] if at_high else o.along[0]
    hand = 1 if ((right @ side) > 0) != at_high else -1       # Which way the leaf reaches from the hinge, along its own X
    face = o.wall[1] if to > 0 else o.wall[0]
    where = np.eye(4)
    where[:3, 0], where[:3, 1], where[:3, 2] = right, Y, normal
    where[:3, 3] = axis * (face + to * 0.012) + side * end + Y * o.y[0]
    leaf = o.more["leaf"]
    kind = f"{leaf} door {'left' if hand > 0 else 'right'} {width:.2f}"
    model.thing(f"Door | {o.name}", lambda: Things.door_leaf(leaf, width, height, hand), where, kind)
    opened = where.copy()
    opened[:3, :3] = where[:3, :3] @ turn(-hand * o.more["angle"])
    model.mark(f"Open | {o.name}", opened, (width, height, 0.045))


def check(model):
    """Every triangle must look the way its normals say"""
    for name, shape in model.shapes.items():
        for material, points, normals, uv, triangles in shape.tables():
            a, b, c = (points[triangles[:, i]] for i in range(3))
            real = np.cross(b - a, c - a)
            size = np.linalg.norm(real, axis=1)
            wrong = (np.einsum("ij,ij->i", real, normals[triangles].sum(1)) < -0.05 * size) & (size > 1e-9)
            if wrong.sum() > 0.01 * len(triangles):
                print(f"         {name}, {material}: {wrong.sum()} of {len(triangles)} triangles are inside out")
            if not np.isfinite(points).all() or not np.isfinite(normals).all() or not np.isfinite(uv).all():
                print(f"         {name}, {material}: not a number")


def write(model, pictures, folder):
    glb = Glb("House")
    used, numbers = {}, {}
    names = [name for name in MATERIALS if any(name in shape.parts for shape in model.shapes.values())]
    for name in names:
        sheet, _, _, more = MATERIALS[name]
        more = dict(more)
        more.pop("brighter", None)
        maps = {}
        if sheet:
            files = pictures[sheet]
            if not isinstance(files, (list, tuple)):
                files = [files]
            maps = {key: used.setdefault(file, None) if file in used else used.setdefault(file, glb.picture(file)) for key, file in zip(("picture", "normal", "surface"), files)}
        numbers[name] = glb.material(name, **{**dict(roughness=1.0), **more}, **maps)
    meshes = {}
    for name, kind, where in model.nodes:
        shape = model.shapes[kind]
        if not shape.parts:
            continue
        if kind not in meshes:
            order = {material: i for i, material in enumerate(names)}
            meshes[kind] = glb.shape(kind, [(points, normals, uv, triangles, numbers[material])
                                            for material, points, normals, uv, triangles in sorted(shape.tables(), key=lambda table: order[table[0]])])
        glb.thing(name, where, meshes[kind])
    for name, where, size in model.marks:
        glb.thing(name, where, size=size)
    return glb.write(folder / "House.glb")


def build(folder, blender, quick, make_):
    pictures = {}
    marker = folder / "pictures.txt"
    source = (make_.HERE / "HousePictures.py").read_bytes()
    stamp = f"{hash_of(source)} {quick}"
    if marker.exists() and marker.read_text() == stamp:
        pictures = {name: [folder / f"{name}_{kind}.jpg" for kind in ("Color", "Normal", "Surface")] for name in HousePictures.SHEETS}
        pictures.update(Photographs=folder / "Photographs_Color.jpg", Cracked_Glass=folder / "Cracked_Glass.png", Shade=folder / "Shade.png", Window_Dirt=folder / "Window_Dirt.png",
                        Torn=folder / "Torn.png", Light=folder / "Light.png")
        make_.say("the pictures are those of last time")
    else:
        pictures = HousePictures.make_all(folder, quick, say=make_.say)
        marker.write_text(stamp)
    model = make_model()
    check(model)
    make_.say(f"{model.count()} triangles, {len(model.shapes)} meshes, {len(model.nodes)} objects, {len(model.marks)} marked places")
    for name, shape in sorted(model.shapes.items(), key=lambda item: -item[1].count())[:12]:
        print(f"         {name}: {shape.count()}")
    return write(model, pictures, folder)


def hash_of(data):
    import hashlib
    return hashlib.md5(data).hexdigest()
