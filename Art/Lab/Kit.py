"""What all places of the look lab are built with. The shapes themselves come from Art/Brood/HouseShapes.py.

A Place collects shapes, objects and marks, and writes them as one .glb file. A Room is an outline on the ground with holes for
doors and windows: walls, mouldings and panels follow it. Axes are the engine's: X right, Y up, metres."""

import hashlib
import inspect
import math
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "Brood"))

import House                                                                            # noqa: E402
import HousePictures                                                                    # noqa: E402
import HouseThings as Things                                                            # noqa: E402
from Glb import Glb                                                                     # noqa: E402
from HouseShapes import SCALE, Shape, X, Y, Z, place, turn, unit, vec                   # noqa: E402,F401

import Pictures                                                                         # noqa: E402


class Place:
    def __init__(self, name):
        self.name = name
        self.shapes, self.nodes, self.marks = {}, [], []
        self.materials = {}
        for material, (sheet, wide, high, more) in House.MATERIALS.items():         # So that the furniture of the house can be used
            if sheet is None or sheet in HousePictures.SHEETS:
                self.material(material, HousePictures.SHEETS[sheet][0].__name__ if sheet else None, wide, high, **more)
        self.used = 0

    def material(self, name, sheet=None, wide=1.0, high=None, **more):
        """sheet: a function in Pictures.py or HousePictures.py, or none. wide, high: how many metres one repeat is. more: as in Glb.material"""
        self.materials[name] = (sheet, wide, high or wide, more)
        SCALE[name] = (wide, high or wide)

    def shape(self, name):
        """A mesh in which everything is where it belongs"""
        if name not in self.shapes:
            self.shapes[name] = Shape(len(self.shapes) + 1)
            self.nodes.append((name, name, np.eye(4)))
        return self.shapes[name]

    def thing(self, name, shape, where, kind=None):
        """An object with an origin of its own. Those of the same kind share one mesh."""
        kind = kind or name
        self.shapes.setdefault(kind, shape() if callable(shape) else shape)
        self.nodes.append((name, kind, where))

    def light(self, group, at, way=-Y):
        """A lamp of the lab. All of a group are changed together. way: where a beam goes"""
        up = -unit(vec(way))
        side = unit(np.cross(up, Z) if abs(up[2]) < 0.9 else np.cross(up, X))
        m = np.eye(4)
        m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = side, up, np.cross(side, up), at
        number = sum(1 for name, _ in self.marks if name.startswith(f"Light | {group} ")) + 1
        self.marks.append((f"Light | {group} {number}", m))

    def count(self):
        return sum(self.shapes[kind].count() for _, kind, _ in self.nodes)

    def write(self, folder, quick=False, say=print):
        check(self)
        names = [name for name in self.materials if any(name in shape.parts for shape in self.shapes.values())]
        missing = {name for shape in self.shapes.values() for name in shape.parts} - set(names)
        if missing:
            raise KeyError(f"no such material: {missing}")
        files = make_pictures(sorted({self.materials[name][0] for name in names if self.materials[name][0]}), folder.parent / "Pictures", quick, say)
        glb = Glb(self.name)
        numbers, textures = {}, {}
        for name in names:
            sheet, _, _, more = self.materials[name]
            more = {key: value for key, value in more.items() if key != "brighter"}
            maps = {}
            if sheet:
                for key, file in zip(("picture", "normal", "surface"), files[sheet]):
                    if file not in textures:
                        textures[file] = glb.picture(file)
                    maps[key] = textures[file]
            numbers[name] = glb.material(name, **{**dict(roughness=1.0), **more}, **maps)
        order = {name: i for i, name in enumerate(names)}
        meshes = {}
        for name, kind, where in self.nodes:
            shape = self.shapes[kind]
            if not shape.parts:
                continue
            if kind not in meshes:
                meshes[kind] = glb.shape(kind, [(points, normals, uv, triangles, numbers[material])
                                                for material, points, normals, uv, triangles in sorted(shape.tables(), key=lambda table: order[table[0]])])
            glb.thing(name, where, meshes[kind])
        for name, where in self.marks:
            glb.thing(name, where)
        size = glb.write(folder / f"{self.name}.glb")
        say(f"{self.count()} triangles, {len(meshes)} meshes, {len(self.nodes)} objects, {len(self.marks)} marks, {len(names)} materials, {size / 1e6:.1f} MB")
        return size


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


# --- Pictures ----------------------------------------------------------------------------------------------------------

def source_of(sheet):
    module = Pictures if hasattr(Pictures, sheet) else HousePictures
    return module, getattr(module, sheet)


def make_one(sheet, folder, quick):
    module, make = source_of(sheet)
    size = Pictures.SIZES.get(sheet, 1024)
    result = make(size // 2 if quick else size)
    result.name = sheet
    return [str(file) for file in result.save(folder, normal_small=Pictures.COARSE.get(sheet, 1))]


def make_pictures(sheets, folder, quick, say):
    """Only those whose formulas have changed since last time. Several programs share the work."""
    folder.mkdir(parents=True, exist_ok=True)
    files, todo = {}, []
    for sheet in sheets:
        if sheet == "photographs":
            file = folder / "Photographs_Color.jpg"
            files[sheet] = [file if file.exists() else HousePictures.photographs(1024, folder)]
            continue
        if sheet in Pictures.PLAIN:
            files[sheet] = [Pictures.PLAIN[sheet](Pictures.SIZES.get(sheet, 1024), folder)]
            continue
        stamp = hashlib.md5((inspect.getsource(source_of(sheet)[1]) + str(Pictures.SIZES.get(sheet, 1024)) + str(quick)).encode()).hexdigest()
        marker = folder / f"{sheet}.txt"
        files[sheet] = [folder / f"{sheet}_{kind}.jpg" for kind in ("Color", "Normal", "Surface")]
        if not marker.exists() or marker.read_text() != stamp or not all(file.exists() for file in files[sheet]):
            todo.append((sheet, stamp))
    if todo:
        with ProcessPoolExecutor(min(3, len(todo))) as workers:
            for (sheet, stamp), done in zip(todo, workers.map(make_one, [s for s, _ in todo], [folder] * len(todo), [quick] * len(todo))):
                say(f"  {sheet}: {sum(Path(file).stat().st_size for file in done) / 1e6:.1f} MB")
                (folder / f"{sheet}.txt").write_text(stamp)
    return files


# --- Rooms -------------------------------------------------------------------------------------------------------------

class Hole:
    """In a wall. at: (x, z) of its middle, on the outline of the room. case: how wide the boards around it are, where mouldings end"""

    def __init__(self, at, width, bottom, height, case=0.10):
        self.at, self.width, self.bottom, self.top, self.case = vec(at[0], 0, at[1]), width, bottom, bottom + height, case


class Room:
    """corners: (x, z), so that the room is on the right of somebody who walks along them. Seen from inside, that is from left to right."""

    def __init__(self, corners, floor, ceiling, holes=()):
        self.corners = [vec(x, 0, z) for x, z in corners]
        self.floor, self.ceiling = floor, ceiling
        self.holes = [[] for _ in corners]           # By wall: (from, to, bottom, top, case)
        self.open = set()                            # Walls that aren't there
        for hole in holes:
            self.cut(hole)

    def wall_at(self, at):
        """(number, how far along it) of the wall that goes through a place"""
        best = None
        for i, (a, b) in enumerate(self.walls()):
            way = unit(b - a)
            along = np.dot(at - a, way)
            away = np.linalg.norm(at - a - way * along)
            if -1e-6 <= along <= np.linalg.norm(b - a) + 1e-6 and (best is None or away < best[0]):
                best = away, i, along
        return best[1], best[2]

    def cut(self, hole):
        i, along = self.wall_at(hole.at)
        self.holes[i].append((along - hole.width / 2, along + hole.width / 2, hole.bottom, hole.top, hole.case))

    def walls(self):
        return list(zip(self.corners, self.corners[1:] + self.corners[:1]))

    def on(self, at, height=0.0, lift=0.0, tilt=0.0, roll=0.0):
        """A matrix for something that hangs on the wall near (x, z): its +Z looks into the room"""
        i, along = self.wall_at(vec(at[0], 0, at[1]))
        a, b = self.walls()[i]
        way = unit(b - a)
        inward = np.cross(way, Y)
        m = np.eye(4)
        m[:3, 0], m[:3, 1], m[:3, 2] = way, Y, inward
        m[:3, 3] = a + way * along + Y * height + inward * lift
        return m @ place(tilt=tilt, roll=roll)

    def paper(self, shape, material, low=None, high=None, start=None, thick=0.0, only=None):
        """The walls from one height to another. start: at which height the picture begins. thick: how far it stands out"""
        low, high = self.floor if low is None else low, self.ceiling if high is None else high
        su, sv = SCALE.get(material, (1.0, 1.0))
        done = 0.0
        for i, (a, b) in enumerate(self.walls()):
            length = np.linalg.norm(b - a)
            way = (b - a) / length
            inward = np.cross(way, Y)
            if i not in self.open and (only is None or i in only):
                holes = self.holes[i]
                xs = sorted({0.0, length, *(np.clip(h[k], 0, length) for h in holes for k in (0, 1))})
                ys = sorted({low, high, *(np.clip(h[k], low, high) for h in holes for k in (2, 3))})
                points = np.array([[a + way * x + Y * y + inward * thick for y in ys] for x in xs])
                uv = np.array([[((done + x) / su, (y - (low if start is None else start)) / sv) for y in ys] for x in xs])
                number = np.arange(len(xs) * len(ys)).reshape(len(xs), len(ys))
                triangles = []
                for m in range(len(xs) - 1):
                    for n in range(len(ys) - 1):
                        x, y = (xs[m] + xs[m + 1]) / 2, (ys[n] + ys[n + 1]) / 2
                        if any(h[0] < x < h[1] and h[2] < y < h[3] for h in holes):
                            continue
                        c = number[m, n], number[m + 1, n], number[m + 1, n + 1], number[m, n + 1]
                        triangles += [(c[0], c[1], c[2]), (c[0], c[2], c[3])]
                if triangles:
                    shape.add(material, points, np.tile(inward, (len(xs) * len(ys), 1)), uv, triangles)
            done += length

    def runs(self, height):
        """The lines along the walls at one height, from one hole to the next. (points, closed)"""
        pieces, current = [], []
        for i, (a, b) in enumerate(self.walls()):
            length = np.linalg.norm(b - a)
            way = (b - a) / length
            if i in self.open:
                if len(current) > 1:
                    pieces.append(current)
                current = []
                continue
            gaps = sorted((h[0] - h[4], h[1] + h[4]) for h in self.holes[i] if h[2] - h[4] < height < h[3] + h[4])
            if not current:
                current = [a]
            for start, end in gaps:
                current.append(a + way * start)
                pieces.append(current)
                current = [a + way * end]
            current.append(b)
        if not pieces and not self.open:
            return [(current[:-1], True)]
        if current:
            if pieces and np.allclose(current[-1], pieces[0][0]) and 0 not in self.open and len(self.open) == 0:
                pieces[0] = current + pieces[0][1:]              # The first and the last one are the same.
            elif len(current) > 1:
                pieces.append(current)
        return [(piece, False) for piece in pieces if sum(np.linalg.norm(q - p) for p, q in zip(piece, piece[1:])) > 0.01]

    def mould(self, shape, material, profile, height=None, down=False):
        """A moulding along the walls. profile: (into the room, up) from above, or (into the room, down) from the wall to the ceiling"""
        height = (self.ceiling if down else self.floor) if height is None else height
        for points, closed in self.runs(height + (-0.02 if down else 0.02)):
            path = np.array(points) + Y * height
            shape.sweep(material, profile, path[::-1] if down else path, -Y if down else Y, closed=closed, caps=not closed)

    def panels(self, shape, material, low, high, wide=0.62, rail=0.075, thick=0.016, deep=0.010):
        """Boards with fields between them on the lower part of the walls"""
        for i, (a, b) in enumerate(self.walls()):
            if i in self.open:
                continue
            length = np.linalg.norm(b - a)
            way = (b - a) / length
            inward = np.cross(way, Y)
            gaps = sorted((max(h[0] - h[4], 0), min(h[1] + h[4], length)) for h in self.holes[i] if h[2] < high)
            start, free = 0.0, []
            for g0, g1 in gaps:
                free.append((start, g0))
                start = g1
            free.append((start, length))
            for s, e in free:
                if e - s < 0.02:
                    continue
                count = max(int(round((e - s) / wide)), 1)
                field = (e - s) / count
                base = a + inward * thick
                if field < 2.6 * rail:
                    shape.quad(material, base + way * s + Y * low, way * (e - s), Y * (high - low))
                    continue
                for k in range(count):
                    x = s + k * field
                    left, right = (rail if k == 0 else rail / 2), (rail if k == count - 1 else rail / 2)
                    corner = base + way * (x + left) + Y * (low + rail)
                    w, h = way * (field - left - right), Y * (high - low - 2 * rail)
                    shape.panel(material, corner, w, h, deep=deep, border=0.022, raised=0.030)
                    shape.quad(material, base + way * x + Y * low, way * left, Y * (high - low))
                    shape.quad(material, base + way * (x + field - right) + Y * low, way * right, Y * (high - low))
                    shape.quad(material, base + way * (x + left) + Y * low, w, Y * rail, grain="right")
                    shape.quad(material, base + way * (x + left) + Y * (high - rail), w, Y * rail, grain="right")

    def ground(self, shape, material, height=None, up=True, turned=0.0, holes=()):
        """The floor, or a ceiling. turned: how the picture lies, in degrees"""
        height = (self.floor if up else self.ceiling) if height is None else height
        points = np.array(self.corners) + Y * height
        along = turn(turned) @ X
        shape.tile(material, points if up else points[::-1], Y if up else -Y, along=along)


def casing(shape, material, room, hole, profile, sill=False, lift=0.0):
    """Mouldings around a door or window. profile: (side, out), from outside (negative) to the edge of the opening (0)"""
    i, along = room.wall_at(hole.at)
    a, b = room.walls()[i]
    way = unit(b - a)
    inward = np.cross(way, Y)
    left, right = a + way * (along - hole.width / 2) + inward * lift, a + way * (along + hole.width / 2) + inward * lift
    path = [left + Y * hole.bottom, left + Y * hole.top, right + Y * hole.top, right + Y * hole.bottom]
    shape.sweep(material, profile, path, inward, closed=sill, caps=not sill)


def lining(shape, material, room, hole, depth, sill=False, grain=True):
    """The inner sides of a hole in a thick wall"""
    i, along = room.wall_at(hole.at)
    a, b = room.walls()[i]
    way = unit(b - a)
    outward = -np.cross(way, Y)
    left, right = a + way * (along - hole.width / 2), a + way * (along + hole.width / 2)
    high = Y * (hole.top - hole.bottom)
    for corner, w, h, g in ((left + Y * hole.bottom, outward * depth, high, "up"), (right + Y * hole.bottom + outward * depth, -outward * depth, high, "up"),
                            (left + Y * hole.top, outward * depth, right - left, "right"), *(((right + Y * hole.bottom, outward * depth, left - right, "right"),) if sill else ())):
        shape.quad(material, corner, w, h, grain=g)


def cove(size=0.09, steps=5):
    """A hollow moulding below the ceiling: a quarter of a circle between two edges"""
    e = 0.16 * size
    turnings = np.linspace(0, math.pi / 2, steps + 1)
    return [(0.0, size + e), (e, size + e), (e, size)] + [(e + (size - e) * (1 - math.cos(t)), size - (size - e) * math.sin(t)) for t in turnings[1:]] + [(size + e, e), (size + e, 0.0)]


def skirting(height=0.16, thick=0.018):
    return [(0.0, height), (thick * 0.45, height), (thick * 0.62, height - 0.012), (thick, height - 0.026), (thick, 0.0)]


def rail(low=0.0, out=0.030, height=0.055):
    """A moulding that people hold on to, or rest chairs against. Its lower end is at low"""
    h = height
    return [(0.0, low + h), (out * 0.75, low + h), (out, low + h * 0.82), (out, low + h * 0.60), (out * 0.62, low + h * 0.42), (out * 0.55, low + h * 0.10), (0.0, low)]


ARCHITRAVE = [(-0.100, 0.0), (-0.100, 0.026), (-0.086, 0.030), (-0.070, 0.024), (-0.064, 0.018), (-0.030, 0.016), (-0.022, 0.020), (-0.008, 0.018), (-0.004, 0.012), (0.0, 0.0)]


def tilted(at, yaw=0.0, tilt=0.0, roll=0.0):
    return place(at, yaw, tilt, roll)
