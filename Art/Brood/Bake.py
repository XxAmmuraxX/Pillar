"""Calculates textures straight from the formulas: every pixel asks the sculpture itself, not a copy of it."""

import math

import numpy as np
from numba import njit, prange

from Sculpt import BAND, _field, _slope, noise, pebbles


@njit(cache=True, parallel=True)
def _cover(uv, size, owner, where):
    """Which triangle each pixel belongs to, and where in it. Pixels just outside belong to it as well."""
    rows = np.zeros(size, np.int64)
    for band in prange(16):
        low, high = band * size // 16, (band + 1) * size // 16
        for t in range(len(uv)):
            ax, ay, bx, by, cx, cy = uv[t, 0, 0] * size, uv[t, 0, 1] * size, uv[t, 1, 0] * size, uv[t, 1, 1] * size, uv[t, 2, 0] * size, uv[t, 2, 1] * size
            y0, y1 = max(int(math.floor(min(ay, by, cy) - 1.0)), low), min(int(math.ceil(max(ay, by, cy) + 1.0)), high)
            if y0 >= y1:
                continue
            x0, x1 = max(int(math.floor(min(ax, bx, cx) - 1.0)), 0), min(int(math.ceil(max(ax, bx, cx) + 1.0)), size)
            area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
            if abs(area) < 1e-12:
                continue
            for y in range(y0, y1):
                for x in range(x0, x1):
                    px, py = x + 0.5, y + 0.5
                    b = ((px - ax) * (cy - ay) - (py - ay) * (cx - ax)) / area
                    c = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) / area
                    out = -min(b, c, 1.0 - b - c)
                    inside = out <= 0.0
                    if inside:
                        if owner[y, x] >= 0 and where[y, x, 2] <= 0.0:
                            rows[y] += 1
                        owner[y, x], where[y, x, 0], where[y, x, 1], where[y, x, 2] = t, b, c, 0.0
                    elif out < 1.0 and (owner[y, x] < 0 or where[y, x, 2] > out):
                        # Only pixels that touch the triangle
                        b2, c2 = min(max(b, 0.0), 1.0), min(max(c, 0.0), 1.0)
                        if b2 + c2 > 1.0:
                            total = b2 + c2
                            b2, c2 = b2 / total, c2 / total
                        dx, dy = ax + (bx - ax) * b2 + (cx - ax) * c2 - px, ay + (by - ay) * b2 + (cy - ay) * c2 - py
                        if dx * dx + dy * dy <= 1.0:
                            owner[y, x], where[y, x, 0], where[y, x, 1], where[y, x, 2] = t, b2, c2, out
    return rows.sum()


def cover(uv, size):
    owner, where = np.full((size, size), -1, np.int32), np.zeros((size, size, 3), np.float32)
    twice = _cover(uv.astype(np.float64), size, owner, where)
    return owner, where, twice


@njit(cache=True, parallel=True)
def surface(owner, where, triangles, points, normals, uv, body, most, places, facing, slopes, hollow):
    """For each pixel: the place on the skin, the way it faces in the coarse mesh, what the normal map has to say, and
    how deep in a crease it is (over 3 and 12 cm)"""
    for n in prange(len(owner)):
        t, b, c = owner[n], where[n, 0], where[n, 1]
        i, j, k = triangles[t, 0], triangles[t, 1], triangles[t, 2]
        a = 1.0 - b - c
        x = points[i, 0] * a + points[j, 0] * b + points[k, 0] * c
        y = points[i, 1] * a + points[j, 1] * b + points[k, 1] * c
        z = points[i, 2] * a + points[j, 2] * b + points[k, 2] * c
        nx = normals[i, 0] * a + normals[j, 0] * b + normals[k, 0] * c
        ny = normals[i, 1] * a + normals[j, 1] * b + normals[k, 1] * c
        nz = normals[i, 2] * a + normals[j, 2] * b + normals[k, 2] * c
        long = max(math.sqrt(nx * nx + ny * ny + nz * nz), 1e-9)
        nx, ny, nz = nx / long, ny / long, nz / long
        # Straight up or down to the real skin
        moved = 0.0
        for _ in range(4):
            d = _field(x, y, z, body, 0.0, 1)
            if abs(d) >= BAND - 1e-6:
                break
            d *= 0.9
            if abs(moved - d) > most:
                break
            x, y, z, moved = x - nx * d, y - ny * d, z - nz * d, moved - d
            if abs(d) < 3e-4:
                break
        places[n, 0], places[n, 1], places[n, 2] = x, y, z
        facing[n, 0], facing[n, 1], facing[n, 2] = nx, ny, nz
        mx, my, mz = _slope(x, y, z, body, 0.0, 2, 0.0045)
        towards = mx * nx + my * ny + mz * nz
        if towards < 0.15:      # The coarse mesh can't show this. As steep as it can.
            mx, my, mz = mx + nx * (0.15 - towards), my + ny * (0.15 - towards), mz + nz * (0.15 - towards)
            towards = 0.15
        hollow[n, 0] = 1.0 - _field(x + mx * 0.03, y + my * 0.03, z + mz * 0.03, body, 0.0, 1) / 0.03
        hollow[n, 1] = 1.0 - _field(x + mx * 0.12, y + my * 0.12, z + mz * 0.12, body, 0.0, 1) / 0.12

        # The same two directions that the shader finds, from the triangle's edges
        e1x, e1y, e1z = points[j, 0] - points[i, 0], points[j, 1] - points[i, 1], points[j, 2] - points[i, 2]
        e2x, e2y, e2z = points[k, 0] - points[i, 0], points[k, 1] - points[i, 1], points[k, 2] - points[i, 2]
        ax_, ay_, az_ = e2y * nz - e2z * ny, e2z * nx - e2x * nz, e2x * ny - e2y * nx
        bx_, by_, bz_ = ny * e1z - nz * e1y, nz * e1x - nx * e1z, nx * e1y - ny * e1x
        u1, v1 = uv[t, 1, 0] - uv[t, 0, 0], uv[t, 1, 1] - uv[t, 0, 1]
        u2, v2 = uv[t, 2, 0] - uv[t, 0, 0], uv[t, 2, 1] - uv[t, 0, 1]
        rx, ry, rz = ax_ * u1 + bx_ * u2, ay_ * u1 + by_ * u2, az_ * u1 + bz_ * u2
        ux, uy, uz = ax_ * v1 + bx_ * v2, ay_ * v1 + by_ * v2, az_ * v1 + bz_ * v2
        side = -1.0 if e1x * ax_ + e1y * ay_ + e1z * az_ < 0.0 else 1.0
        rr, uu, ru = rx * rx + ry * ry + rz * rz, ux * ux + uy * uy + uz * uz, rx * ux + ry * uy + rz * uz
        scale = math.sqrt(max(rr, uu, 1e-30))
        wx, wy, wz = (mx - nx * towards) / towards, (my - ny * towards) / towards, (mz - nz * towards) / towards
        # right * s + up * t = w, both divided by scale
        p, q = (rx * wx + ry * wy + rz * wz) * side * scale, (ux * wx + uy * wy + uz * wz) * side * scale
        det = rr * uu - ru * ru
        if det < 1e-9 * scale ** 4:
            s0 = s1 = 0.0
        else:
            s0, s1 = (p * uu - q * ru) / det, (q * rr - p * ru) / det
        long = math.sqrt(1.0 + wx * wx + wy * wy + wz * wz)
        s0, s1 = s0 / long, s1 / long
        limit = math.sqrt(s0 * s0 + s1 * s1)
        if limit > 0.98:
            s0, s1 = s0 * 0.98 / limit, s1 * 0.98 / limit
        slopes[n, 0], slopes[n, 1] = s0, s1


@njit(cache=True, parallel=True)
def shade_and_depth(places, facing, body, shade, depth):
    """How much of the sky a place sees past the folds near it, and how thick the flesh below it is, in metres"""
    for n in prange(len(places)):
        x, y, z = places[n, 0], places[n, 1], places[n, 2]
        nx, ny, nz = facing[n, 0], facing[n, 1], facing[n, 2]
        # Two directions across
        if abs(nz) < 0.8:
            tx, ty, tz = -ny, nx, 0.0
        else:
            tx, ty, tz = 0.0, -nz, ny
        long = math.sqrt(tx * tx + ty * ty + tz * tz)
        tx, ty, tz = tx / long, ty / long, tz / long
        bx, by, bz = ny * tz - nz * ty, nz * tx - nx * tz, nx * ty - ny * tx
        closed = 0.0
        for way in range(5):
            if way == 0:
                dx, dy, dz, weight = nx, ny, nz, 0.36
            else:
                c, s = (0.8, 0.0) if way == 1 else (-0.8, 0.0) if way == 2 else (0.0, 0.8) if way == 3 else (0.0, -0.8)
                dx, dy, dz, weight = nx * 0.6 + tx * c + bx * s, ny * 0.6 + ty * c + by * s, nz * 0.6 + tz * c + bz * s, 0.16
            slope = dx * nx + dy * ny + dz * nz
            most = 0.0
            for h in (0.05, 0.14, 0.32):
                free = h * slope
                d = _field(x + dx * h, y + dy * h, z + dz * h, body, 0.0, 1)
                most = max(most, min(max(1.0 - d / free, 0.0), 1.0) * (1.0 - 0.25 * h / 0.32))
            closed += weight * most
        shade[n] = 1.0 - closed
        went = 0.03
        for _ in range(16):
            d = -_field(x - nx * went, y - ny * went, z - nz * went, body, 0.0, 1)
            if d < 0.004 or went > 1.2:
                break
            went += max(d, 0.02)
        depth[n] = went


@njit(cache=True)
def _fbm(x, y, z, seed):
    return noise(x, y, z, seed) * 0.6 + noise(x * 2.1, y * 2.1, z * 2.1, seed + 1) * 0.28 + noise(x * 4.3, y * 4.3, z * 4.3, seed + 2) * 0.14


@njit(cache=True, inline='always')
def _to(low, high, v):
    t = min(max((v - low) / (high - low), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


# The colours of her skin, as in image files
PALE, WARM, YELLOW, RED, VIOLET, CREASE, VEIN, NAIL, DARK, DIRT = range(10)


@njit(cache=True, parallel=True)
def paint(places, facing, hollow, shade, depth, marks, spots, look, colors, out, rough):
    """marks: for each place how near it is to nails, eyes and mouth, and wet places (0 to 1).
    spots: joints and other places where blood shows: x, y, z, radius, how much.
    look: size of the patterns, how strong veins are, how much dirt below which height"""
    size, veins, dirt, dirt_high = look[0], look[1], look[2], look[3]
    for n in prange(len(places)):
        x, y, z = places[n, 0] / size, places[n, 1] / size, places[n, 2] / size
        a, b = _fbm(x * 0.35, y * 0.35, z * 0.35, 31), _fbm(x * 1.1, y * 1.1, z * 1.1, 41)
        fine = noise(x * 9.0, y * 9.0, z * 9.0, 51)
        r, g, bl = colors[PALE, 0], colors[PALE, 1], colors[PALE, 2]

        def_warm = min(max(0.42 + a * 0.9 + b * 0.35, 0.0), 1.0)
        r, g, bl = r + (colors[WARM, 0] - r) * def_warm, g + (colors[WARM, 1] - g) * def_warm, bl + (colors[WARM, 2] - bl) * def_warm
        t = _to(0.15, 0.75, -a + 0.5 * b) * 0.55
        r, g, bl = r + (colors[YELLOW, 0] - r) * t, g + (colors[YELLOW, 1] - g) * t, bl + (colors[YELLOW, 2] - bl) * t
        # Blood near the joints, and where the flesh is thin
        blood = 0.0
        for s in range(len(spots)):
            dx, dy, dz = places[n, 0] - spots[s, 0], places[n, 1] - spots[s, 1], places[n, 2] - spots[s, 2]
            dd = (dx * dx + dy * dy + dz * dz) / (spots[s, 3] * spots[s, 3])
            if dd < 4.0:
                blood = max(blood, spots[s, 4] * math.exp(-1.6 * dd))
        blood = blood * (0.75 + 0.5 * b) + 0.32 * math.exp(-depth[n] / (0.16 * size)) + 0.10 * _to(0.1, 0.6, b)
        # Veins: thin winding lines that fade in and out
        wx, wy, wz = x * 0.55 + b * 0.35, y * 0.55 + a * 0.35, z * 0.55 - b * 0.3
        line = 1.0 - abs(noise(wx, wy, wz, 61)) * 13.0
        branch = 1.0 - abs(noise(wx * 2.3 + 5.0, wy * 2.3, wz * 2.3, 62)) * 11.0
        where_ = _to(-0.05, 0.45, noise(x * 0.23, y * 0.23, z * 0.23, 63))
        vein = max(max(line, 0.0), 0.55 * max(branch, 0.0)) * where_ * veins
        t = min(vein * 0.55, 0.8)
        r, g, bl = r + (colors[VEIN, 0] - r) * t, g + (colors[VEIN, 1] - g) * t, bl + (colors[VEIN, 2] - bl) * t
        t = min(max(blood, 0.0), 0.85)
        r, g, bl = r + (colors[RED, 0] - r) * t, g + (colors[RED, 1] - g) * t, bl + (colors[RED, 2] - bl) * t
        # Old skin has spots.
        spot = _to(0.52, 0.70, noise(x * 3.1, y * 3.1, z * 3.1, 71) + 0.25 * fine) * _to(0.0, 0.5, noise(x * 0.4, y * 0.4, z * 0.4, 72)) * 0.35
        r, g, bl = r * (1 - 0.35 * spot), g * (1 - 0.50 * spot), bl * (1 - 0.55 * spot)
        # Creases are darker and redder, and what sticks out is lighter.
        deep = min(max(hollow[n, 0] * 0.55 + hollow[n, 1] * 0.75 - 0.06, 0.0), 1.0)
        t = min(deep * 0.95 + (1.0 - shade[n]) * 0.38, 0.92)
        r, g, bl = r + (colors[CREASE, 0] - r) * t, g + (colors[CREASE, 1] - g) * t, bl + (colors[CREASE, 2] - bl) * t
        out_ = min(max(-hollow[n, 1], 0.0), 0.6)
        r, g, bl = r + (1.0 - r) * out_ * 0.22, g + (0.96 - g) * out_ * 0.16, bl + (0.90 - bl) * out_ * 0.12
        light = 1.0 + 0.045 * fine + 0.05 * b
        r, g, bl = r * light, g * light, bl * light
        roughness = 0.56 + 0.10 * a + 0.05 * fine - 0.14 * deep - 0.05 * vein
        # Dirt from the road
        t = dirt * _to(dirt_high, 0.0, places[n, 2]) * min(max(0.75 + 0.9 * b + 0.5 * fine, 0.0), 1.0)
        t = min(t + (0.4 * dirt if facing[n, 2] < -0.6 and places[n, 2] < dirt_high * 0.5 else 0.0), 0.9)
        r, g, bl = r + (colors[DIRT, 0] - r) * t, g + (colors[DIRT, 1] - g) * t, bl + (colors[DIRT, 2] - bl) * t
        roughness += (0.85 - roughness) * t
        t = marks[n, 0]
        r, g, bl = r + (colors[NAIL, 0] * light - r) * t, g + (colors[NAIL, 1] * light - g) * t, bl + (colors[NAIL, 2] * light - bl) * t
        roughness += (0.34 - roughness) * t
        t = marks[n, 2] * 0.62     # The rims of the eyes and the lips
        r, g, bl = r + (colors[VIOLET, 0] - r) * t, g + (colors[VIOLET, 1] - g) * t, bl + (colors[VIOLET, 2] - bl) * t
        roughness += (0.24 - roughness) * marks[n, 2]
        t = marks[n, 1]            # Inside them
        r, g, bl = r + (colors[DARK, 0] - r) * t, g + (colors[DARK, 1] - g) * t, bl + (colors[DARK, 2] - bl) * t
        roughness += (0.30 - roughness) * t
        roughness += (0.20 - roughness) * marks[n, 3]
        out[n, 0], out[n, 1], out[n, 2] = min(max(r, 0.0), 1.0), min(max(g, 0.0), 1.0), min(max(bl, 0.0), 1.0)
        rough[n] = min(max(roughness, 0.08), 1.0)


def spread(images, covered):
    """Pixels that no triangle uses get the colour of the nearest one that is used, or seams would show from far away."""
    from scipy.ndimage import distance_transform_edt
    rows, columns = distance_transform_edt(~covered, return_distances=False, return_indices=True)
    return [image[rows, columns] for image in images]


@njit(cache=True, parallel=True)
def _pores(size, cells, seed):
    """A small piece of skin that repeats: how high each pixel is. Cells like leather, with pores between them"""
    out = np.empty((size, size))
    for row in prange(size):
        for column in range(size):
            total = 0.0
            for octave, (count, share) in enumerate(((cells, 0.62), (cells * 2, 0.30), (cells * 5, 0.12))):
                x, y = column / size * count, row / size * count
                i, j = int(x), int(y)
                first = second = 9.0
                for di in range(-1, 2):
                    for dj in range(-1, 2):
                        a, b = (i + di) % count, (j + dj) % count
                        h = (a * 374761393 + b * 668265263 + (seed + octave) * 974711) & 0xFFFFFFFF
                        h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
                        g = ((h ^ (h >> 16)) * 1103515245 + 12345) & 0xFFFFFFFF
                        px, py = i + di + 0.12 + 0.76 * ((h >> 8) & 0xFFFF) / 65535.0, j + dj + 0.12 + 0.76 * ((g >> 8) & 0xFFFF) / 65535.0
                        d = (px - x) ** 2 + ((py - y) * 0.86) ** 2
                        if d < first:
                            first, second = d, first
                        elif d < second:
                            second = d
                edge = math.sqrt(second) - math.sqrt(first)
                total += share * min(edge * 2.4, 1.0) ** 0.6
            out[row, column] = total
    return out


def pores(size=1024, cells=22, deep=0.010, seed=1):
    """The repeating normal map for skin seen from close by. deep: how high the bumps are, in widths of the picture.
    Blue is darker in the pores."""
    high = _pores(size, cells, seed)
    from scipy.ndimage import gaussian_filter
    high = gaussian_filter(high, 0.8, mode='wrap')
    up, right = (np.roll(high, -1, 0) - np.roll(high, 1, 0)) * size / 2 * deep, (np.roll(high, -1, 1) - np.roll(high, 1, 1)) * size / 2 * deep
    long = np.sqrt(1 + right ** 2 + up ** 2)
    low = np.percentile(high, 2)
    open_ = np.clip((high - low) / max(np.percentile(high, 60) - low, 1e-6), 0, 1)
    return np.stack([-right / long * 0.5 + 0.5, -up / long * 0.5 + 0.5, open_], 2)
