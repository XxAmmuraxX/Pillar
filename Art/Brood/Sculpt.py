"""A sculptor's workshop: bodies made of formulas.

A sculpture is a list of solids (tubes along a curve, and eggs) that melt into each other, and of lines that
press creases into the skin or raise ridges from it. Together they say how far any point is from the skin,
below 0 if it is inside. Everything else follows from that one number: the mesh, the wrinkles in the
textures, how deep a crease is and how thin an ear.

Coordinates are Blender's: X to the right of the creature, Y the way it faces, Z up. In metres.

Needs numpy, scipy and numba (`pip install numpy scipy numba pillow`), not Blender.
"""

import math

import numpy as np
from numba import njit, prange

TUBE, EGG = 0, 1
JOIN, CUT = 0, 1
CREASE, LIPS, RIDGE, GROOVE = 0, 1, 2, 3
BAND = 0.35   # Distances are right up to this far from the skin. Farther away they are only "far".
CELL = 0.40   # Space is divided into cells of this size. Each knows what is near it.


# ---------------------------------------------------------------- Small helpers

def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def spline(points, count, values=None):
    """A smooth curve through all points (centripetal Catmull-Rom), with values that change along it.
    Gives count points that are evenly spread, and the values there."""
    points = np.asarray(points, float)
    values = np.zeros((len(points), 0)) if values is None else np.asarray(values, float).reshape(len(points), -1)
    if len(points) == 1:
        return np.repeat(points, count, 0), np.repeat(values, count, 0)
    both = np.concatenate([points, values], 1)
    ends = np.concatenate([[2 * both[0] - both[1]], both, [2 * both[-1] - both[-2]]])
    steps = np.sqrt(np.maximum(np.linalg.norm(np.diff(ends[:, :3], axis=0), axis=1), 1e-6))
    knots = np.concatenate([[0.0], np.cumsum(steps)])
    fine = []
    for i in range(1, len(ends) - 2):
        t = np.linspace(knots[i], knots[i + 1], 24, endpoint=i == len(ends) - 3)[:, None]
        t0, t1, t2, t3 = knots[i - 1:i + 3]
        p0, p1, p2, p3 = ends[i - 1:i + 3]
        a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1
        a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2
        a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3
        b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2
        b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3
        curve = (t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2
        # Values must not swing past their neighbours, so they get a gentler curve of their own.
        s = (t - t1) / (t2 - t1)
        s = s * s * (3 - 2 * s) * 0.5 + s * 0.5
        curve[:, 3:] = p1[3:] * (1 - s) + p2[3:] * s
        fine.append(curve)
    fine = np.concatenate(fine)
    way = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(fine[:, :3], axis=0), axis=1))])
    wanted = np.linspace(0.0, way[-1], count)
    result = np.stack([np.interp(wanted, way, fine[:, i]) for i in range(fine.shape[1])], 1)
    return result[:, :3], result[:, 3:]


def along(points):
    """How far along the curve each point is."""
    return np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))])


def frames(points, up):
    """Two axes across the curve at every point. The second one stays as close to up as it can, without twisting."""
    points = np.asarray(points, float)
    ways = unit(np.gradient(points, axis=0)) if len(points) > 1 else np.array([[0.0, 0.0, 1.0]])
    v = np.asarray(up, float) - ways[0] * np.dot(up, ways[0])
    if np.linalg.norm(v) < 1e-3:
        v = np.cross(ways[0], [1.0, 0.0, 0.0])
        if np.linalg.norm(v) < 1e-3:
            v = np.cross(ways[0], [0.0, 1.0, 0.0])
    vs = []
    for way in ways:
        v = unit(v - way * np.dot(v, way))
        vs.append(v)
    vs = np.array(vs)
    return np.cross(ways, vs), vs   # Going forward with v up, u is to the right.


def turn(v, axis, angle):
    """Turns vectors around an axis."""
    v, axis = np.asarray(v, float), unit(axis)
    c, s = math.cos(angle), math.sin(angle)
    return v * c + np.cross(axis, v) * s + axis * (v @ axis)[..., None] * (1 - c) if v.ndim > 1 else \
        v * c + np.cross(axis, v) * s + axis * np.dot(v, axis) * (1 - c)


# ---------------------------------------------------------------- The fast part

@njit(cache=True, inline='always')
def _join(a, b, k):
    if k <= 0.0:
        return min(a, b)
    h = 0.5 + 0.5 * (b - a) / k
    if h >= 1.0:
        return a
    if h <= 0.0:
        return b
    return b + (a - b) * h - k * h * (1.0 - h)


@njit(cache=True, inline='always')
def _tube(x, y, z, s):
    """Distance to one piece of a tube, how far along it (0 to 1) and where around it. The piece is a smooth curve
    whose direction and thickness go on without a kink in the next one."""
    bx, by, bz = s[3] - s[0], s[4] - s[1], s[5] - s[2]
    ll = bx * bx + by * by + bz * bz
    t = ((x - s[0]) * bx + (y - s[1]) * by + (z - s[2]) * bz) / ll
    over = 0.0
    qx = qy = qz = tx = ty = tz = 0.0
    for turn_ in range(3):
        c = min(max(t, 0.0), 1.0)
        c2, c3 = c * c, c * c * c
        h0, h1, h2, h3 = 2 * c3 - 3 * c2 + 1, c3 - 2 * c2 + c, -2 * c3 + 3 * c2, c3 - c2
        g0, g1, g3 = 6 * c2 - 6 * c, 3 * c2 - 4 * c + 1, 3 * c2 - 2 * c
        qx = x - (s[0] * h0 + s[6] * h1 + s[3] * h2 + s[9] * h3)
        qy = y - (s[1] * h0 + s[7] * h1 + s[4] * h2 + s[10] * h3)
        qz = z - (s[2] * h0 + s[8] * h1 + s[5] * h2 + s[11] * h3)
        tx = s[0] * g0 + s[6] * g1 - s[3] * g0 + s[9] * g3
        ty = s[1] * g0 + s[7] * g1 - s[4] * g0 + s[10] * g3
        tz = s[2] * g0 + s[8] * g1 - s[5] * g0 + s[11] * g3
        tt = max(tx * tx + ty * ty + tz * tz, 1e-12)
        over = (qx * tx + qy * ty + qz * tz) / tt
        t = c + over
        if turn_ == 2 or (c == 0.0 and over < 0.0) or (c == 1.0 and over > 0.0) or abs(over) < 1e-4:
            break
    ux, uy, uz = s[12] + (s[18] - s[12]) * c, s[13] + (s[19] - s[13]) * c, s[14] + (s[20] - s[14]) * c
    vx, vy, vz = s[15] + (s[21] - s[15]) * c, s[16] + (s[22] - s[16]) * c, s[17] + (s[23] - s[17]) * c
    a = s[24] * h0 + s[28] * h1 + s[26] * h2 + s[30] * h3
    b = s[25] * h0 + s[29] * h1 + s[27] * h2 + s[31] * h3
    u, v = qx * ux + qy * uy + qz * uz, qx * vx + qy * vy + qz * vz
    outside = (c == 0.0 and over < 0.0) or (c == 1.0 and over > 0.0)
    if outside:
        w = over * math.sqrt(tt)
        e = min(a, b) * s[34]
        k0 = math.sqrt((u / a) ** 2 + (v / b) ** 2 + (w / e) ** 2)
        k1 = math.sqrt((u / (a * a)) ** 2 + (v / (b * b)) ** 2 + (w / (e * e)) ** 2)
    else:
        k0 = math.sqrt((u / a) ** 2 + (v / b) ** 2)
        k1 = math.sqrt((u / (a * a)) ** 2 + (v / (b * b)) ** 2)
    if k1 < 1e-9:
        return -min(a, b), c, 0.0
    return k0 * (k0 - 1.0) / k1, c, math.atan2(u, v)


@njit(cache=True, inline='always')
def _egg(x, y, z, s):
    px, py, pz = x - s[0], y - s[1], z - s[2]
    u = px * s[3] + py * s[4] + pz * s[5]
    v = px * s[6] + py * s[7] + pz * s[8]
    w = px * s[9] + py * s[10] + pz * s[11]
    a, b, c = s[12], s[13], s[14]
    k0 = math.sqrt((u / a) ** 2 + (v / b) ** 2 + (w / c) ** 2)
    k1 = math.sqrt((u / (a * a)) ** 2 + (v / (b * b)) ** 2 + (w / (c * c)) ** 2)
    if k1 < 1e-9:
        return -min(a, min(b, c))
    return k0 * (k0 - 1.0) / k1


@njit(cache=True, inline='always')
def _hash(i, j, k, seed):
    h = (i * 374761393 + j * 668265263 + k * 1274126177 + seed * 974711) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1103515245) & 0xFFFFFFFF
    h = ((h ^ (h >> 16)) * 1664525 + 1013904223) & 0xFFFFFFFF
    return ((h ^ (h >> 15)) & 0xFFFFFF) / 16777216.0


@njit(cache=True)
def noise(x, y, z, seed):
    """Smooth and random, from about -1 to 1, one bump per unit."""
    i, j, k = math.floor(x), math.floor(y), math.floor(z)
    fx, fy, fz = x - i, y - j, z - k
    i, j, k = int(i), int(j), int(k)
    ux = fx * fx * fx * (fx * (fx * 6 - 15) + 10)
    uy = fy * fy * fy * (fy * (fy * 6 - 15) + 10)
    uz = fz * fz * fz * (fz * (fz * 6 - 15) + 10)
    total = 0.0
    for dx in range(2):
        wx = ux if dx else 1 - ux
        for dy in range(2):
            wy = uy if dy else 1 - uy
            for dz in range(2):
                wz = uz if dz else 1 - uz
                h = _hash(i + dx, j + dy, k + dz, seed) * 6.2831853
                g = _hash(i + dx, j + dy, k + dz, seed + 57) * 2 - 1
                r = math.sqrt(max(1 - g * g, 0.0))
                total += wx * wy * wz * ((fx - dx) * r * math.cos(h) + (fy - dy) * r * math.sin(h) + (fz - dz) * g)
    return total * 1.7


@njit(cache=True)
def pebbles(x, y, z, seed):
    """Small cells like the skin of an elephant: 0 in the middle of one, 1 on the lines between them."""
    i, j, k = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
    first = second = 9.0
    for dx in range(-1, 2):
        for dy in range(-1, 2):
            for dz in range(-1, 2):
                a, b, c = i + dx, j + dy, k + dz
                px = a + 0.15 + 0.7 * _hash(a, b, c, seed)
                py = b + 0.15 + 0.7 * _hash(a, b, c, seed + 11)
                pz = c + 0.15 + 0.7 * _hash(a, b, c, seed + 23)
                d = (px - x) ** 2 + (py - y) ** 2 + (pz - z) ** 2
                if d < first:
                    first, second = d, first
                elif d < second:
                    second = d
    return max(0.0, 1.0 - (math.sqrt(second) - math.sqrt(first)) * 2.2)


@njit(cache=True, inline='always')
def _relief(kind, e):
    if e >= 1.0 and kind != 1:
        return 0.0
    if kind == 0:                      # A sharp crease
        return (1.0 - e) * (1.0 - e)
    if kind == 1:                      # A crease between two soft lips
        f = (1.0 - e) * (1.0 - e) if e < 1.0 else 0.0
        g = (e - 1.05) / 0.85
        return f - (0.30 * (1.0 - g * g) ** 2 if abs(g) < 1.0 else 0.0)
    q = 1.0 - e * e
    return -q * q if kind == 2 else q * q


@njit(cache=True)
def _field(x, y, z, body, thin, fine):
    """How far a point is from the skin. Lines thinner than `thin` are left out.
    fine: 0 is only the shape, 1 adds unevenness, 2 also the pebbles of the skin."""
    (pieces, piece_info, shapes, groups, lines, line_info, starts, items, line_starts, line_items,
     low, counts, feel) = body
    i, j, k = int((x - low[0]) / CELL), int((y - low[1]) / CELL), int((z - low[2]) / CELL)
    if i < 0 or j < 0 or k < 0 or i >= counts[0] or j >= counts[1] or k >= counts[2]:
        return 9.0
    cell = (i * counts[1] + j) * counts[2] + k
    begin, end = starts[cell], starts[cell + 1]
    if begin == end:
        return 9.0
    whole = 9.0
    at = begin
    while at < end:
        group = piece_info[items[at], 2]
        d = 9.0
        while at < end and piece_info[items[at], 2] == group:
            shape = piece_info[items[at], 1]
            near = 9.0
            while at < end and piece_info[items[at], 1] == shape:
                piece = items[at]
                if piece_info[piece, 0] == 0:
                    near = min(near, _tube(x, y, z, pieces[piece])[0])
                else:
                    near = min(near, _egg(x, y, z, pieces[piece]))
                at += 1
            if shapes[shape, 0] == 0:
                d = _join(d, near, shapes[shape, 1])
            else:
                d = -_join(-d, near, shapes[shape, 1])
        if d < BAND:
            # The lines of this part
            b, e = line_starts[cell], line_starts[cell + 1]
            while b < e:
                line = line_info[line_items[b], 0]
                mine = line_info[line_items[b], 1] == group
                best, value = 1e9, 0.0
                while b < e and line_info[line_items[b], 0] == line:
                    s = lines[line_items[b]]
                    b += 1
                    if not mine or max(s[8], s[9]) < thin:
                        continue
                    bx, by, bz = s[3] - s[0], s[4] - s[1], s[5] - s[2]
                    px, py, pz = x - s[0], y - s[1], z - s[2]
                    t = (px * bx + py * by + pz * bz) / max(bx * bx + by * by + bz * bz, 1e-12)
                    t = min(max(t, 0.0), 1.0)
                    dd = (px - bx * t) ** 2 + (py - by * t) ** 2 + (pz - bz * t) ** 2
                    if dd < best:
                        best = dd
                        width = s[8] + (s[9] - s[8]) * t
                        value = (s[6] + (s[7] - s[6]) * t) * _relief(line_info[line_items[b - 1], 2], math.sqrt(dd) / max(width, 1e-6))
                d += value
        whole = _join(whole, d, groups[group])
    if whole > BAND:
        return BAND
    if fine >= 1 and whole < 0.15:
        lumps, wrinkles, grain, size = feel[0], feel[1], feel[2], feel[3]
        whole += lumps * (noise(x * 0.55 / size, y * 0.55 / size, z * 0.55 / size, 3) + 0.5 * noise(x * 1.3 / size, y * 1.3 / size, z * 1.3 / size, 4))
        # A net of thin creases, here and there
        line = 1.0 - abs(noise(x * 2.3 / size, y * 2.3 / size, z * 2.3 / size, 5)) * 5.0
        if line > 0.0:
            whole += wrinkles * line * line * max(noise(x * 0.7 / size, y * 0.7 / size, z * 0.7 / size, 8) + 0.25, 0.0)
        if fine >= 2:
            if feel[7] > 0.0:                  # Some places are smoother than the rest, such as a face.
                away = math.sqrt((x - feel[4]) ** 2 + (y - feel[5]) ** 2 + (z - feel[6]) ** 2) / feel[7]
                away = min(max((away - 0.75) / 0.5, 0.0), 1.0)
                grain *= feel[8] + (1.0 - feel[8]) * away * away * (3.0 - 2.0 * away)
            whole += grain * (pebbles(x * 14.0 / size, y * 14.0 / size, z * 14.0 / size, 6) - 0.4)
            whole += grain * 0.6 * noise(x * 38.0 / size, y * 38.0 / size, z * 38.0 / size, 7)
    return whole


@njit(cache=True, parallel=True)
def _fields(points, body, thin, fine):
    out = np.empty(len(points))
    for i in prange(len(points)):
        out[i] = _field(points[i, 0], points[i, 1], points[i, 2], body, thin, fine)
    return out


@njit(cache=True, inline='always')
def _slope(x, y, z, body, thin, fine, h):
    """The way out of the skin, from four points around it"""
    a = _field(x + h, y - h, z - h, body, thin, fine)
    b = _field(x - h, y - h, z + h, body, thin, fine)
    c = _field(x - h, y + h, z - h, body, thin, fine)
    d = _field(x + h, y + h, z + h, body, thin, fine)
    nx, ny, nz = a - b - c + d, -a - b + c + d, -a + b - c + d
    n = math.sqrt(nx * nx + ny * ny + nz * nz)
    if n < 1e-12:
        return 0.0, 0.0, 1.0
    return nx / n, ny / n, nz / n


@njit(cache=True, parallel=True)
def _slopes(points, body, thin, fine, h):
    out = np.empty((len(points), 3))
    for i in prange(len(points)):
        out[i, 0], out[i, 1], out[i, 2] = _slope(points[i, 0], points[i, 1], points[i, 2], body, thin, fine, h)
    return out


@njit(cache=True, parallel=True)
def _probe(points, body, most):
    """For each point the nearest parts: which, how far, and where along and around the tube that is."""
    (pieces, piece_info, shapes, groups, lines, line_info, starts, items, line_starts, line_items,
     low, counts, feel) = body
    ids = np.full((len(points), most, 2), -1, np.int32)   # group, shape
    where = np.full((len(points), most, 3), 9.0)           # distance, along (metres), around
    for n in prange(len(points)):
        x, y, z = points[n, 0], points[n, 1], points[n, 2]
        i, j, k = int((x - low[0]) / CELL), int((y - low[1]) / CELL), int((z - low[2]) / CELL)
        if i < 0 or j < 0 or k < 0 or i >= counts[0] or j >= counts[1] or k >= counts[2]:
            continue
        cell = (i * counts[1] + j) * counts[2] + k
        at, end = starts[cell], starts[cell + 1]
        while at < end:
            group = piece_info[items[at], 2]
            best, shape, s, around = 9.0, -1, 0.0, 0.0
            while at < end and piece_info[items[at], 2] == group:
                piece = items[at]
                at += 1
                if shapes[piece_info[piece, 1], 0] != 0:
                    continue
                if piece_info[piece, 0] == 0:
                    d, t, a = _tube(x, y, z, pieces[piece])
                    if d < best:
                        best, shape, around = d, piece_info[piece, 1], a
                        s = pieces[piece, 32] + (pieces[piece, 33] - pieces[piece, 32]) * t
                else:
                    d = _egg(x, y, z, pieces[piece])
                    if d < best:
                        best, shape, s, around = d, piece_info[piece, 1], 0.0, 0.0
            if shape < 0:
                continue
            for slot in range(most):
                if best < where[n, slot, 0]:
                    for later in range(most - 1, slot, -1):
                        ids[n, later] = ids[n, later - 1]
                        where[n, later] = where[n, later - 1]
                    ids[n, slot, 0], ids[n, slot, 1] = group, shape
                    where[n, slot, 0], where[n, slot, 1], where[n, slot, 2] = best, s, around
                    break
    return ids, where


@njit(cache=True)
def _fill_cells(boxes, low, counts, size):
    """Which pieces are near each cell, in their own order"""
    n = counts[0] * counts[1] * counts[2]
    starts = np.zeros(n + 1, np.int64)
    ranges = np.empty((len(boxes), 6), np.int64)
    for p in range(len(boxes)):
        for a in range(3):
            ranges[p, a] = max(int(math.floor((boxes[p, a] - low[a]) / size)), 0)
            ranges[p, a + 3] = min(int(math.floor((boxes[p, a + 3] - low[a]) / size)), counts[a] - 1)
    for p in range(len(boxes)):
        for i in range(ranges[p, 0], ranges[p, 3] + 1):
            for j in range(ranges[p, 1], ranges[p, 4] + 1):
                for k in range(ranges[p, 2], ranges[p, 5] + 1):
                    starts[(i * counts[1] + j) * counts[2] + k + 1] += 1
    starts = np.cumsum(starts)
    items = np.empty(starts[-1], np.int32)
    filled = starts[:-1].copy()
    for p in range(len(boxes)):
        for i in range(ranges[p, 0], ranges[p, 3] + 1):
            for j in range(ranges[p, 1], ranges[p, 4] + 1):
                for k in range(ranges[p, 2], ranges[p, 5] + 1):
                    cell = (i * counts[1] + j) * counts[2] + k
                    items[filled[cell]] = p
                    filled[cell] += 1
    return starts, items


# ---------------------------------------------------------------- The sculpture

class Sculpture:
    def __init__(self, low, high, size=1.0):
        self.low, self.high = np.asarray(low, float), np.asarray(high, float)
        self.size = size
        self.group_names, self.group_blend = [], []
        self.shapes = []         # dicts
        self.lines = []
        self.feel = [0.0, 0.0, 0.0, size]
        self.calm = [0.0, 0.0, 0.0, 0.0, 1.0]   # A ball (middle and radius) in which the grain of the skin is only this strong
        self.limb = ""           # What the next solids belong to: decides how the skin is cut open for the textures.
        self._body = None

    # ---- Adding things

    def part(self, name, blend=0.0):
        """Parts melt into the parts before them only as far as blend."""
        if name not in self.group_names:
            self.group_names.append(name)
            self.group_blend.append(blend)
        return self.group_names.index(name)

    def tube(self, part, points, radii, k=0.05, up=(0, 0, 1), op=JOIN, tag="", step=None, cap=1.0, smooth=True):
        """A tube through the points. radii: one for all, one per point, or (across, up) per point."""
        points = np.asarray(points, float)
        radii = np.asarray(radii, float)
        if radii.ndim == 0:
            radii = np.full((len(points), 2), float(radii))
        elif radii.ndim == 1:
            radii = np.stack([radii, radii], 1)
        total = along(points)[-1]
        step = step or max(0.55 * float(np.median(radii)), total / 60)
        count = max(int(math.ceil(total / step)) + 1, 3 if smooth else 2)
        if smooth:
            places, sizes = spline(points, count, radii)
        else:
            places, sizes = points, radii
        u, v = frames(places, up)
        self.shapes.append(dict(kind=TUBE, part=self.group_names.index(part), k=k, op=op, tag=tag, limb=self.limb, points=places, radii=np.maximum(sizes, 1e-3),
                                u=u, v=v, s=along(places), cap=cap))
        self._body = None
        return len(self.shapes) - 1

    def egg(self, part, center, radii, k=0.05, axes=None, op=JOIN, tag=""):
        axes = np.eye(3) if axes is None else np.asarray(axes, float)
        radii = np.asarray(radii, float) * np.ones(3)
        self.shapes.append(dict(kind=EGG, part=self.group_names.index(part), k=k, op=op, tag=tag, limb=self.limb, center=np.asarray(center, float),
                                radii=radii, axes=axes))
        self._body = None
        return len(self.shapes) - 1

    def line(self, part, points, depth, width, kind=CREASE, snap=True, smooth=True, fade=True):
        """Presses a line into the skin (depth above 0). A ridge rises by its depth."""
        points = np.asarray(points, float)
        length_ = along(points)[-1]
        width_ = np.asarray(width, float)
        typical = float(np.mean(width_))
        if smooth and len(points) > 2:
            count = int(np.clip(length_ / max(typical * 1.2, 1e-3), 6, 48)) + 1
            values = np.stack([np.broadcast_to(np.asarray(depth, float), len(points)), np.broadcast_to(width_, len(points))], 1)
            points, values = spline(points, count, values)
            depth, width = values[:, 0], values[:, 1]
        else:
            depth, width = np.broadcast_to(np.asarray(depth, float), len(points)), np.broadcast_to(width_, len(points))
        if fade:
            t = np.linspace(0, 1, len(points))
            depth = depth * np.clip(np.minimum(t, 1 - t) * 6.0, 0.0, 1.0) ** 0.7
        self.lines.append(dict(part=self.group_names.index(part), points=points, depth=np.array(depth), width=np.array(width), kind=kind, snap=snap))
        self._body = None

    # ---- Asking

    def _reach(self, shape):
        return BAND + shape['k'] + self.group_blend[shape['part']] + 0.02

    def body(self):
        """Everything as plain numbers for the fast part. Made again only when something was added."""
        if self._body is None:
            self._snap()
            self._body = self._build(self.lines)
        return self._body

    def _snap(self):
        """Lines have to lie on the skin of their part, or they have no effect."""
        todo = [line for line in self.lines if line['snap']]
        if not todo:
            return
        for part in sorted({line['part'] for line in todo}):
            mine = [line for line in todo if line['part'] == part]
            alone = self._build([], part)
            points = np.concatenate([line['points'] for line in mine])
            start = points.copy()
            for _ in range(14):
                d = _fields(points, alone, 0.0, 0)
                d = np.where(np.abs(d) >= BAND - 1e-6, np.sign(d) * 0.1, d)
                points = points - _slopes(points, alone, 0.0, 0, 0.004) * np.clip(d, -0.2, 0.2)[:, None]
            lost = np.linalg.norm(points - start, axis=1) > 1.5
            points[lost] = start[lost]
            at = 0
            for line in mine:
                line['points'] = points[at:at + len(line['points'])]
                line['snap'] = False
                at += len(line['points'])

    def _build(self, lines, only=None, tags=None):
        pieces, info, boxes, table = [], [], [], []
        order = sorted(range(len(self.shapes)), key=lambda i: self.shapes[i]['part'])
        for index in range(len(self.shapes)):
            shape = self.shapes[index]
            table.append((float(shape['op']), shape['k']) if tags is None else (0.0, 0.0))
        for index in order:
            shape = self.shapes[index]
            if only is not None and shape['part'] != only or tags is not None and shape['tag'] not in tags:
                continue
            reach = self._reach(shape)
            if shape['kind'] == TUBE:
                if 'rows' not in shape:
                    p, r, u, v, s = shape['points'], shape['radii'], shape['u'], shape['v'], shape['s'][:, None]
                    lengths = np.diff(s, axis=0)
                    dp, dr = np.gradient(p, s[:, 0], axis=0), np.gradient(r, s[:, 0], axis=0)
                    # No swinging past a thick or thin place
                    steps = np.diff(r, axis=0)
                    flat = np.concatenate([np.zeros((1, 2)), np.where(steps[:-1] * steps[1:] <= 0, 0.0, 1.0), np.zeros((1, 2))])
                    dr = dr * flat
                    shape['rows'] = np.concatenate([p[:-1], p[1:], dp[:-1] * lengths, dp[1:] * lengths, u[:-1], v[:-1], u[1:], v[1:], r[:-1], r[1:],
                                                    dr[:-1] * lengths, dr[1:] * lengths, s[:-1], s[1:], np.full((len(p) - 1, 1), shape['cap'])], 1)
                    far = np.maximum(r[:-1].max(1), r[1:].max(1))[:, None] * max(shape['cap'], 1.0) + 0.12 * lengths
                    shape['box'] = np.minimum(p[:-1], p[1:]) - far, np.maximum(p[:-1], p[1:]) + far
                pieces.append(shape['rows'])
                info.append(np.tile([[0, index, shape['part']]], (len(shape['rows']), 1)))
                boxes.append(np.concatenate([shape['box'][0] - reach, shape['box'][1] + reach], 1))
            else:
                values = np.concatenate([shape['center'], shape['axes'].ravel(), shape['radii']])
                pieces.append(np.concatenate([values, np.zeros(35 - len(values))])[None])
                info.append([[1, index, shape['part']]])
                far = np.sqrt(((shape['axes'] * shape['radii'][:, None]) ** 2).sum(0)) + reach
                boxes.append(np.concatenate([shape['center'] - far, shape['center'] + far])[None])
        counts = np.maximum(np.ceil((self.high - self.low) / CELL).astype(np.int64), 1)
        starts, items = _fill_cells(np.concatenate(boxes), self.low, counts, CELL)

        rows, row_info, row_boxes = [], [], []
        for number, line in enumerate(lines):
            p, d, w = line['points'], line['depth'], line['width']
            rows.append(np.concatenate([p[:-1], p[1:], d[:-1, None], d[1:, None], w[:-1, None], w[1:, None]], 1))
            row_info.append(np.tile([[number, line['part'], line['kind']]], (len(p) - 1, 1)))
            far = 2.0 * w.max() + 0.05 + abs(d).max()
            row_boxes.append(np.concatenate([np.minimum(p[:-1], p[1:]) - far, np.maximum(p[:-1], p[1:]) + far], 1))
        if rows:
            rows, row_info = np.concatenate(rows), np.concatenate(row_info)
            line_starts, line_items = _fill_cells(np.concatenate(row_boxes), self.low, counts, CELL)
        else:
            rows, row_info = np.zeros((1, 10)), np.array([[0, -1, 0]])
            line_starts, line_items = np.zeros(int(np.prod(counts)) + 1, np.int64), np.zeros(1, np.int32)
        return (np.concatenate(pieces), np.concatenate(info).astype(np.int32), np.array(table), np.array(self.group_blend, float), rows.astype(float),
                row_info.astype(np.int32), starts, items, line_starts, line_items, self.low, counts, np.array([*self.feel, *self.calm], float))

    def distance(self, points, thin=0.0, fine=0):
        return _fields(np.asarray(points, float).reshape(-1, 3), self.body(), thin, fine)

    def to(self, points, *tags):
        """How far the nearest solid with one of these tags is, also if it only cuts something away"""
        return _fields(np.asarray(points, float).reshape(-1, 3), self._build([], tags=tags), 0.0, 0)

    def normals(self, points, thin=0.0, fine=0, h=0.004):
        return _slopes(np.asarray(points, float).reshape(-1, 3), self.body(), thin, fine, h)

    def onto(self, points, part=None, out=0.0):
        """Moves points onto the skin as it is so far, or this far out of it."""
        body = self._build([], None if part is None else self.group_names.index(part))
        points = np.array(points, float).reshape(-1, 3)
        for _ in range(24):
            d = _fields(points, body, 0.0, 0)
            d = np.where(np.abs(d) >= BAND - 1e-6, np.sign(d) * 0.3, d - out)
            points = points - _slopes(points, body, 0.0, 0, 0.004) * np.clip(d, -0.3, 0.3)[:, None]
        return points

    def cast(self, origin, ways, part=None, out=0.0, far=9.0):
        """Where rays from a point inside leave the skin for the last time"""
        body = self._build([], None if part is None else self.group_names.index(part))
        origin, ways = np.asarray(origin, float), unit(np.asarray(ways, float).reshape(-1, 3))
        steps = np.arange(0.0, far, 0.08)
        values = _fields((origin + ways[:, None, :] * steps[None, :, None]).reshape(-1, 3), body, 0.0, 0).reshape(len(ways), -1)
        inside = values < 0
        last = np.where(inside.any(1), inside.shape[1] - 1 - np.argmax(inside[:, ::-1], axis=1), 0)
        near, beyond = steps[last], steps[np.minimum(last + 1, len(steps) - 1)]
        for _ in range(18):
            middle = (near + beyond) / 2
            within = _fields(origin + ways * middle[:, None], body, 0.0, 0) < 0
            near, beyond = np.where(within, middle, near), np.where(within, beyond, middle)
        return origin + ways * (near + out)[:, None]

    def probe(self, points, most=4):
        return _probe(np.asarray(points, float).reshape(-1, 3), self.body(), most)

    # ---- Wrinkles around a tube

    def ring(self, shape, s, depth, width, middle=0.0, reach=math.pi, tilt=0.0, wobble=0.0, seed=0, kind=CREASE, points=None):
        """A line around a tube, s metres along it. middle and reach say which side of it and how far round (in
        radians, 0 is where the tube's up is). tilt slants it, wobble makes it uneven."""
        tube = self.shapes[shape]
        closed = reach >= math.pi - 1e-3
        points = points or (28 if closed else max(int(9 * reach), 6))
        angles = np.linspace(middle - reach, middle + reach, points)
        random = np.random.default_rng(seed)
        phase = random.uniform(0, 6.28, 4)
        shift = tilt * np.cos(angles - middle)
        if closed:
            shift = shift + wobble * (np.sin(2 * angles + phase[0]) * 0.6 + np.sin(3 * angles + phase[1]) * 0.4)
        else:
            shift = shift + wobble * (np.sin(3.1 * angles + phase[0]) * 0.6 + np.sin(5.3 * angles + phase[1]) * 0.4)
        at = np.clip(s + shift, 0.0, tube['s'][-1])

        def pick(values):
            return np.stack([np.interp(at, tube['s'], values[:, i]) for i in range(values.shape[1])], 1)
        c, u, v, r = pick(tube['points']), unit(pick(tube['u'])), unit(pick(tube['v'])), pick(tube['radii'])
        places = c + u * (np.sin(angles) * r[:, 0])[:, None] + v * (np.cos(angles) * r[:, 1])[:, None]
        name = self.group_names[tube['part']]
        self.line(name, places, depth, width, kind=kind, fade=not closed)

    def rings(self, shape, s, count, spread, depth, width, seed=0, reach=(1.2, 2.6), middle=0.0, tilt=0.0, kind=CREASE):
        """Several wrinkles near each other, none like the other"""
        random = np.random.default_rng(seed)
        for i in range(count):
            at = s + spread * ((i + 0.5) / count - 0.5) * 2 + random.uniform(-0.3, 0.3) * spread / count
            self.ring(shape, at, depth * random.uniform(0.55, 1.1), width * random.uniform(0.75, 1.2), middle + random.uniform(-0.5, 0.5),
                      random.uniform(*reach), tilt + random.uniform(-0.25, 0.25) * spread, 0.10 * spread, seed * 100 + i, kind)
