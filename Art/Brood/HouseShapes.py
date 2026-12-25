"""Tools for building things from boards, mouldings, turned legs and cloth. Everything is in the engine's axes: Y is up.

A Shape collects triangles by material. Pictures repeat, so what counts for them is SCALE: how many metres one repeat is wide
and high. Wood has its grain along v, so everything that is made of wood says which way its grain runs."""

import math

import numpy as np

X, Y, Z = np.eye(3)
SCALE = {}          # material: (metres in u, metres in v)


def vec(*values):
    return np.array(values[0] if len(values) == 1 else values, float)


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def turn(angle, axis=1):
    """A 3 x 3 matrix that turns by degrees around X, Y or Z"""
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    i, j = (axis + 1) % 3, (axis + 2) % 3
    m = np.eye(3)
    m[i, i], m[i, j], m[j, i], m[j, j] = c, -s, s, c
    return m


def place(at=(0, 0, 0), yaw=0.0, tilt=0.0, roll=0.0, scale=1.0):
    """A 4 x 4 matrix: rolled around Z and tilted around X first, then turned around Y, then moved"""
    m = np.eye(4)
    m[:3, :3] = turn(yaw) @ turn(tilt, 0) @ turn(roll, 2) * scale
    m[:3, 3] = at
    return m


class Shape:
    def __init__(self, seed=0):
        self.parts = {}
        self.random = np.random.default_rng(seed)

    # --- Bookkeeping ---

    def add(self, material, points, normals, uv, triangles):
        self.parts.setdefault(material, []).append((np.asarray(points, float).reshape(-1, 3), np.asarray(normals, float).reshape(-1, 3),
                                                    np.asarray(uv, float).reshape(-1, 2), np.asarray(triangles, np.int64).reshape(-1, 3)))

    def put(self, other, where=None, swap=None):
        """Adds another shape, moved by a 4 x 4 matrix. swap: other materials for some of its own"""
        m = np.eye(4) if where is None else where
        turned = m[:3, :3]
        mirrored = np.linalg.det(turned) < 0
        for material, parts in other.parts.items():
            for points, normals, uv, triangles in parts:
                self.add((swap or {}).get(material, material), points @ turned.T + m[:3, 3], unit(normals @ np.linalg.inv(turned)), uv, triangles[:, ::-1] if mirrored else triangles)
        return self

    def tables(self):
        """(material, points, normals, uv, triangles), one of each per material"""
        for material, parts in self.parts.items():
            start = np.cumsum([0] + [len(part[0]) for part in parts[:-1]])
            yield (material, *(np.concatenate([part[i] for part in parts]) for i in range(3)), np.concatenate([part[3] + s for part, s in zip(parts, start)]))

    def count(self):
        return sum(len(part[3]) for parts in self.parts.values() for part in parts)

    def bounds(self):
        points = np.concatenate([part[0] for parts in self.parts.values() for part in parts])
        return points.min(0), points.max(0)

    def somewhere(self, material):
        """A random place in the picture, so that two boards don't look the same"""
        return self.random.random(2) * SCALE.get(material, (1.0, 1.0))

    # --- Flat things ---

    def quad(self, material, corner, right, up, uv=None, grain="up", whole=None):
        """A rectangle or slanted one: two edges from a corner. Its front is where right x up points. uv: the place in the
        picture in metres, or None for a random one. grain: which edge v follows. whole: a part of a picture (u, v, width,
        height, from 0 to 1) that covers it, instead of repeating"""
        corner, right, up = vec(corner), vec(right), vec(up)
        points = [corner, corner + right, corner + right + up, corner + up]
        normal = unit(np.cross(right, up))
        if whole is not None:
            u, v, w, h = whole
            places = [(u, v), (u + w, v), (u + w, v + h), (u, v + h)]
        else:
            w, h = np.linalg.norm(right), np.linalg.norm(up)
            su, sv = SCALE.get(material, (1.0, 1.0))
            u, v = self.somewhere(material) if uv is None else uv
            if grain == "up":
                places = [(u, v), (u + w, v), (u + w, v + h), (u, v + h)]
            else:
                places = [(u, v), (u, v + w), (u + h, v + w), (u + h, v)]
            places = [(a / su, b / sv) for a, b in places]
        self.add(material, points, [normal] * 4, places, [(0, 1, 2), (0, 2, 3)])

    def tile(self, material, points, facing, along=None, uv=(0.0, 0.0)):
        """A flat shape with any outline, without holes. along: which way u runs in the picture. Points in metres are places in the picture."""
        points = np.asarray(points, float)
        facing = unit(facing)
        right = unit(along if along is not None else np.cross(Y, facing) if abs(facing[1]) < 0.9 else X)
        up = np.cross(facing, right)
        flat = np.stack([points @ right, points @ up], 1)
        triangles = ears(flat)
        self.add(material, points, np.tile(facing, (len(points), 1)), (flat + uv) / SCALE.get(material, (1.0, 1.0)), triangles)

    def wall(self, material, facing, at, low, high, holes=(), grain="up", start=0.0):
        """The side of a wall that somebody sees who looks against facing (+X, -X, +Z or -Z). low, high: (along, height), where along is Z
        for walls that face X, and X for the others. holes: (from, to, bottom, top). Neighbours share all their corners, so nothing shines
        through. start: at which height the picture begins"""
        facing = vec(facing)
        across = 0 if abs(facing[0]) > 0.5 else 2
        along = 2 - across
        right = np.cross(Y, facing)
        a = sorted({low[0], high[0], *(np.clip(h[i], low[0], high[0]) for h in holes for i in (0, 1))})
        b = sorted({low[1], high[1], *(np.clip(h[i], low[1], high[1]) for h in holes for i in (2, 3))})
        points = np.zeros((len(a), len(b), 3))
        points[..., across] = at
        points[..., along] = np.array(a)[:, None]
        points[..., 1] = np.array(b)[None, :]
        su, sv = SCALE.get(material, (1.0, 1.0))
        u, v = points @ right, points[..., 1] - start
        uv = np.stack([u / su, v / sv], -1) if grain == "up" else np.stack([v / su, u / sv], -1)
        number = np.arange(len(a) * len(b)).reshape(len(a), len(b))
        triangles = []
        for i in range(len(a) - 1):
            for j in range(len(b) - 1):
                x, y = (a[i] + a[i + 1]) / 2, (b[j] + b[j + 1]) / 2
                if any(h[0] < x < h[1] and h[2] < y < h[3] for h in holes):
                    continue
                corners = [number[i, j], number[i + 1, j], number[i + 1, j + 1], number[i, j + 1]]
                if right[along] < 0:
                    corners.reverse()
                triangles += [corners[:3], [corners[0], corners[2], corners[3]]]
        self.add(material, points, np.tile(facing, (points.shape[0] * points.shape[1], 1)), uv, triangles)

    def level(self, material, height, low, high, holes=(), up=True, grain="x"):
        """A floor, or a ceiling if up is False. low, high: (x, z). holes: (x from, x to, z from, z to). grain: v runs along x or z"""
        a = sorted({low[0], high[0], *(np.clip(h[i], low[0], high[0]) for h in holes for i in (0, 1))})
        b = sorted({low[1], high[1], *(np.clip(h[i], low[1], high[1]) for h in holes for i in (2, 3))})
        points = np.zeros((len(a), len(b), 3))
        points[..., 0], points[..., 1], points[..., 2] = np.array(a)[:, None], height, np.array(b)[None, :]
        su, sv = SCALE.get(material, (1.0, 1.0))
        x, z = points[..., 0], points[..., 2]
        uv = np.stack([z / su, x / sv], -1) if grain == "x" else np.stack([x / su, -z / sv], -1)
        if not up:
            uv[..., 0] *= -1
        number = np.arange(len(a) * len(b)).reshape(len(a), len(b))
        triangles = []
        for i in range(len(a) - 1):
            for j in range(len(b) - 1):
                if any(h[0] < (a[i] + a[i + 1]) / 2 < h[1] and h[2] < (b[j] + b[j + 1]) / 2 < h[3] for h in holes):
                    continue
                corners = [number[i, j], number[i, j + 1], number[i + 1, j + 1], number[i + 1, j]]
                if not up:
                    corners.reverse()
                triangles += [corners[:3], [corners[0], corners[2], corners[3]]]
        self.add(material, points, np.tile(Y if up else -Y, (points.shape[0] * points.shape[1], 1)), uv, triangles)

    # --- Boards ---

    def box(self, material, low, high, grain=None, skip="", bevel=0.0, uv=None):
        """grain: the axis (0, 1, 2) along which the wood runs; the longest one if it is None. skip: sides that nobody sees, such as
        "-y+x". bevel: how much is taken off the edges, so that they catch the light"""
        low, high = np.minimum(low, high).astype(float), np.maximum(low, high).astype(float)
        size = high - low
        if grain is None:
            grain = int(np.argmax(size))
        bevel = min(bevel, 0.45 * size.min())
        offset = self.somewhere(material) if uv is None else vec(uv)
        axes = np.eye(3)
        su, sv = SCALE.get(material, (1.0, 1.0))
        for axis in range(3):
            for sign in (-1, 1):
                if ("-+"[sign > 0] + "xyz"[axis]) in skip:
                    continue
                i, j = (axis + 1) % 3, (axis + 2) % 3
                if j != grain and i == grain:       # v follows the grain
                    i, j = j, i
                normal = axes[axis] * sign
                corner = np.where(axes[axis] > 0, high if sign > 0 else low, low + bevel * (1 - axes[axis]))
                du, dv = axes[i] * (size[i] - 2 * bevel), axes[j] * (size[j] - 2 * bevel)
                points = np.array([corner, corner + du, corner + du + dv, corner + dv])
                flat = np.stack([points @ axes[i] - low[i] + 0.37 * axis * size[i], points @ axes[j] - low[j]], 1) + offset
                triangles = [(0, 1, 2), (0, 2, 3)] if np.dot(np.cross(du, dv), normal) > 0 else [(0, 2, 1), (0, 3, 2)]
                self.add(material, points, [normal] * 4, flat / (su, sv), triangles)
        if bevel <= 0:
            return
        middle = (low + high) / 2
        for axis in range(3):                       # The 12 edges
            i, j = (axis + 1) % 3, (axis + 2) % 3
            for si in (-1, 1):
                for sj in (-1, 1):
                    side_i, side_j = ("-+"[si > 0] + "xyz"[i]), ("-+"[sj > 0] + "xyz"[j])
                    if side_i in skip or side_j in skip:
                        continue
                    a, b = np.zeros(3), np.zeros(3)
                    a[i], a[j] = si * size[i] / 2, sj * (size[j] / 2 - bevel)
                    b[i], b[j] = si * (size[i] / 2 - bevel), sj * size[j] / 2
                    half = axes[axis] * (size[axis] / 2 - bevel)
                    points = np.array([middle + a - half, middle + b - half, middle + b + half, middle + a + half])
                    normal = unit(axes[i] * si + axes[j] * sj)
                    along = 2 * np.linalg.norm(half)
                    uv_ = np.array([(0, 0), (1.4 * bevel, 0), (1.4 * bevel, along), (0, along)]) + offset
                    triangles = [(0, 1, 2), (0, 2, 3)] if np.dot(np.cross(points[1] - points[0], points[2] - points[0]), normal) > 0 else [(0, 2, 1), (0, 3, 2)]
                    self.add(material, points, [normal] * 4, uv_ / (su, sv), triangles)
        for s in np.array(np.meshgrid((-1, 1), (-1, 1), (-1, 1))).T.reshape(-1, 3):         # The 8 corners
            if any(("-+"[s[k] > 0] + "xyz"[k]) in skip for k in range(3)):
                continue
            points = np.array([middle + s * (size / 2 - bevel * (1 - axes[k])) for k in range(3)])
            normal = unit(s.astype(float))
            triangles = [(0, 1, 2)] if np.dot(np.cross(points[1] - points[0], points[2] - points[0]), normal) > 0 else [(0, 2, 1)]
            self.add(material, points, [normal] * 3, np.tile(offset, (3, 1)) / (su, sv), triangles)

    def beam(self, material, start, end, wide, thick, up=(0, 1, 0), bevel=0.0):
        """A board from one place to another. thick is measured along up"""
        start, end = vec(start), vec(end)
        length = np.linalg.norm(end - start)
        along = (end - start) / length
        side = unit(np.cross(along, up) if abs(np.dot(along, unit(up))) < 0.99 else np.cross(along, X))
        top = np.cross(side, along)
        piece = Shape(int(self.random.integers(1 << 30)))
        piece.box(material, (-wide / 2, -thick / 2, 0), (wide / 2, thick / 2, length), grain=2, bevel=bevel)
        m = np.eye(4)
        m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = -side, top, along, start
        self.put(piece, m)

    # --- Mouldings ---

    def sweep(self, material, profile, path, facing, closed=False, caps=False, smooth=50.0, uv=None):
        """Runs a profile along a line of points that lie in a plane, with clean corners. profile: (side, out) in metres, where out goes along
        facing, and side goes to the right of somebody who stands on that plane and looks along the path. Its front is on the left of
        the profile's own way."""
        path, facing = np.asarray(path, float), unit(facing)
        profile = np.asarray(profile, float)
        count = len(path)
        ways = unit(np.roll(path, -1, 0) - path)
        if not closed:
            ways = ways[:-1]
        sides = np.cross(ways, facing)
        corner = np.empty((count, 3))
        for i in range(count):
            before = sides[i - 1] if closed or i > 0 else sides[0]
            after = sides[i] if i < len(sides) else sides[-1]
            corner[i] = (before + after) / max(1.0 + np.dot(before, after), 0.2)
        steps = np.diff(profile, axis=0)
        length = np.linalg.norm(steps, axis=1)
        flat = np.stack([-steps[:, 1], steps[:, 0]], 1) / np.maximum(length, 1e-9)[:, None]     # To the left of the profile's way
        first, second = flat.copy(), flat.copy()            # At both ends of every step
        for i in range(len(steps) - 1):
            if np.dot(flat[i], flat[i + 1]) > math.cos(math.radians(smooth)):
                second[i] = first[i + 1] = unit(flat[i] + flat[i + 1])
        across = np.concatenate([[0.0], np.cumsum(length)])
        su, sv = SCALE.get(material, (1.0, 1.0))
        u0, v0 = self.somewhere(material) if uv is None else uv
        done = 0.0
        for i in range(len(ways)):
            j = (i + 1) % count
            distance = np.linalg.norm(path[j] - path[i])
            for k in range(len(steps)):
                rows = []
                for at, along in ((i, 0.0), (j, distance)):
                    for end, normal in ((k, first[k]), (k + 1, second[k])):
                        point = path[at] + corner[at] * profile[end, 0] + facing * profile[end, 1]
                        shift = np.dot(corner[at] * profile[end, 0], ways[i])
                        rows.append((point, sides[i] * normal[0] + facing * normal[1], ((u0 + across[end]) / su, (v0 + done + along + shift) / sv)))
                points, normals, uvs = zip(*rows)
                facing_out = np.cross(points[1] - points[0], points[2] - points[0])
                triangles = [(0, 1, 3), (0, 3, 2)] if np.dot(facing_out, normals[0]) > 0 else [(0, 3, 1), (0, 2, 3)]
                self.add(material, points, unit(np.array(normals)), uvs, triangles)
            done += distance
        if caps and not closed:
            for at, way in ((0, -ways[0]), (count - 1, ways[-1])):
                outline = path[at] + corner[at] * profile[:, :1] + facing * profile[:, 1:]
                self.tile(material, outline, way, along=facing)

    # --- Round things ---

    def lathe(self, material, profile, at=(0, 0, 0), axis=(0, 1, 0), sides=12, smooth=60.0, uv=None):
        """Turns a profile (radius, height) around an axis. It goes from the bottom to the top."""
        profile = np.asarray(profile, float)
        axis = unit(axis)
        side = unit(np.cross(axis, X if abs(axis[0]) < 0.9 else Z))
        other = np.cross(axis, side)
        angles = np.linspace(0.0, 2.0 * math.pi, sides + 1)
        round_ = np.cos(angles)[:, None] * side + np.sin(angles)[:, None] * other
        steps = np.diff(profile, axis=0)
        length = np.linalg.norm(steps, axis=1)
        flat = np.stack([steps[:, 1], -steps[:, 0]], 1) / np.maximum(length, 1e-9)[:, None]
        first, second = flat.copy(), flat.copy()
        for i in range(len(steps) - 1):
            if np.dot(flat[i], flat[i + 1]) > math.cos(math.radians(smooth)):
                second[i] = first[i + 1] = unit(flat[i] + flat[i + 1])
        su, sv = SCALE.get(material, (1.0, 1.0))
        u0, v0 = self.somewhere(material) if uv is None else uv
        widest = profile[:, 0].max()
        across = angles * widest
        height = np.concatenate([[0.0], np.cumsum(length)])
        for k in range(len(steps)):
            if length[k] < 1e-7:
                continue
            points, normals, uvs = [], [], []
            for end, normal in ((k, first[k]), (k + 1, second[k])):
                points.append(vec(at) + round_ * profile[end, 0] + axis * profile[end, 1])
                normals.append(round_ * normal[0] + axis * normal[1])
                uvs.append(np.stack([(u0 + across) / su, np.full(sides + 1, (v0 + height[end]) / sv)], 1))
            n = sides + 1
            triangles = []
            for i in range(sides):
                if profile[k, 0] > 1e-6:
                    triangles.append((i, i + 1, n + i + 1))
                if profile[k + 1, 0] > 1e-6:
                    triangles.append((i, n + i + 1, n + i))
            self.add(material, np.concatenate(points), unit(np.concatenate(normals)), np.concatenate(uvs), triangles)

    def tube(self, material, path, radius, sides=8, closed=False, caps=True):
        """A pipe, wire or rail through points. radius: one for all, or one for each point"""
        path = np.asarray(path, float)
        count = len(path)
        radius = np.broadcast_to(np.asarray(radius, float), (count,))
        ways = np.gradient(path, axis=0) if not closed else np.roll(path, -1, 0) - np.roll(path, 1, 0)
        ways = unit(ways)
        side = np.cross(ways[0], Y if abs(ways[0][1]) < 0.9 else X)
        angles = np.linspace(0.0, 2.0 * math.pi, sides + 1)
        su, sv = SCALE.get(material, (1.0, 1.0))
        u0, v0 = self.somewhere(material)
        points, normals, uvs, done = [], [], [], 0.0
        numbers = list(range(count)) + ([0] if closed else [])
        for row, i in enumerate(numbers):
            side = unit(side - ways[i] * np.dot(side, ways[i]))
            other = np.cross(ways[i], side)
            round_ = np.cos(angles)[:, None] * side + np.sin(angles)[:, None] * other
            if row:
                done += np.linalg.norm(path[i] - path[numbers[row - 1]])
            points.append(path[i] + round_ * radius[i])
            normals.append(round_)
            uvs.append(np.stack([(u0 + angles * radius.max()) / su, np.full(sides + 1, (v0 + done) / sv)], 1))
        self.add(material, np.concatenate(points), np.concatenate(normals), np.concatenate(uvs), strip(len(numbers), sides + 1))
        if caps and not closed:
            for i, way in ((0, -ways[0]), (count - 1, ways[-1])):
                if radius[i] > 1e-4:
                    ring = points[i][:-1]
                    self.tile(material, ring, way)

    def ball(self, material, at, radius, sides=12, rows=7, squash=(1, 1, 1)):
        t = np.linspace(-math.pi / 2, math.pi / 2, rows)
        piece = Shape(int(self.random.integers(1 << 30)))
        piece.lathe(material, np.stack([np.maximum(np.cos(t), 0) * radius, np.sin(t) * radius], 1), sides=sides, smooth=80)
        m = np.eye(4)
        m[:3, :3] = np.diag(squash)
        m[:3, 3] = at
        self.put(piece, m)

    # --- Soft things ---

    def sheet(self, material, points, uv=None, both=False, back=None):
        """A soft surface through a table of points (rows, columns, 3). Its front is where columns x rows points. uv: places in the picture in
        metres; measured along the surface if there are none. both: it also has a back. back: the material of it"""
        points = np.asarray(points, float)
        rows, columns = points.shape[:2]
        across, along = np.gradient(points, axis=1) if columns > 1 else np.zeros_like(points), np.gradient(points, axis=0)
        normals = unit(np.cross(across, along))
        if uv is None:
            u = np.concatenate([np.zeros((rows, 1)), np.cumsum(np.linalg.norm(np.diff(points, axis=1), axis=2), 1)], 1)
            v = np.concatenate([np.zeros((1, columns)), np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=2), 0)], 0)
            uv = np.stack([u.mean(0, keepdims=True).repeat(rows, 0), v.mean(1, keepdims=True).repeat(columns, 1)], -1) + self.somewhere(material)
        uv = np.asarray(uv, float) / SCALE.get(material, (1.0, 1.0))
        triangles = strip(rows, columns)
        self.add(material, points, normals, uv, triangles)
        if both or back:
            self.add(back or material, points, -normals, uv, triangles[:, ::-1])

    def panel(self, material, corner, right, up, deep=0.012, border=0.03, raised=0.028, grain="up"):
        """A field that lies deeper than its frame, and rises again in the middle, as in old doors"""
        corner, right, up = vec(corner), vec(right), vec(up)
        w, h = np.linalg.norm(right), np.linalg.norm(up)
        r, t = right / w, up / h
        n = np.cross(r, t)
        small = min(1.0, 0.42 * min(w, h) / (border + raised))
        border, raised = border * small, raised * small
        rings = [(0.0, 0.0), (border * 0.45, -deep), (border, -deep), (border + raised, -0.30 * deep)]
        su, sv = SCALE.get(material, (1.0, 1.0))
        offset = self.somewhere(material)

        def ring(inset, depth):
            return np.array([corner + r * inset + t * inset, corner + r * (w - inset) + t * inset, corner + r * (w - inset) + t * (h - inset), corner + r * inset + t * (h - inset)]) + n * depth
        for (a, da), (b, db) in zip(rings, rings[1:]):
            outer, inner = ring(a, da), ring(b, db)
            for i in range(4):
                j = (i + 1) % 4
                points = np.array([outer[i], outer[j], inner[j], inner[i]])
                normal = unit(np.cross(points[1] - points[0], points[3] - points[0]))
                along, over = (r, t) if (i % 2 == 0) == (grain != "up") else (t, r)
                if grain == "up":
                    along, over = (t, r) if i % 2 else (r, t)
                uv = np.stack([points @ over, points @ along], 1) if i % 2 == 0 else np.stack([points @ r, points @ t], 1)
                self.add(material, points, [normal] * 4, (uv + offset) / (su, sv), [(0, 1, 2), (0, 2, 3)])
        middle = ring(*rings[-1])
        uv = np.stack([middle @ r, middle @ t], 1) if grain == "up" else np.stack([middle @ t, middle @ r], 1)
        self.add(material, middle, [n] * 4, (uv + offset) / (su, sv), [(0, 1, 2), (0, 2, 3)])


def strip(rows, columns):
    """The triangles of a table of points"""
    number = np.arange(rows * columns).reshape(rows, columns)
    a, b, c, d = number[:-1, :-1].ravel(), number[:-1, 1:].ravel(), number[1:, 1:].ravel(), number[1:, :-1].ravel()
    return np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)])


def ears(flat):
    """Cuts an outline into triangles"""
    flat = np.asarray(flat, float)
    left = list(range(len(flat)))
    area = np.sum(flat[:, 0] * np.roll(flat[:, 1], -1) - np.roll(flat[:, 0], -1) * flat[:, 1])
    if area < 0:
        left.reverse()

    def cross(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    triangles = []
    while len(left) > 3:
        for i in range(len(left)):
            a, b, c = left[i - 1], left[i], left[(i + 1) % len(left)]
            if cross(flat[a], flat[b], flat[c]) <= 1e-12:
                continue
            if any(cross(flat[a], flat[b], flat[p]) >= -1e-12 and cross(flat[b], flat[c], flat[p]) >= -1e-12 and cross(flat[c], flat[a], flat[p]) >= -1e-12
                   for p in left if p not in (a, b, c)):
                continue
            triangles.append((a, b, c))
            del left[i]
            break
        else:                       # Points on one line: nothing is lost
            del left[int(np.argmin([abs(cross(flat[left[i - 1]], flat[left[i]], flat[left[(i + 1) % len(left)]])) for i in range(len(left))]))]
    triangles.append(tuple(left))
    return np.array(triangles)              # Seen from the front, they always run to the left
