"""Draws a sculpture straight from its formulas, without a mesh. For looking while sculpting.

    python Art/Brood/Look.py Mother front,left,face --size 900 --out <folder>
"""

import argparse
import importlib
import math
import os
import sys
import time

import numpy as np
from numba import njit, prange
from scipy.ndimage import distance_transform_edt

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from Sculpt import BAND, CELL, _field, _hash, _slope, unit  # noqa: E402


@njit(cache=True, parallel=True)
def _trace(eye, right, up, ahead, width, height, wide, body, empty, thin, fine, flat, floor):
    """For every pixel: how far the skin is, and which way it looks there"""
    depth = np.full((height, width), 1e9)
    normal = np.zeros((height, width, 3))
    open_ = np.ones((height, width))
    low, counts = body[10], body[11]
    for row in prange(height):
        for column in range(width):
            a = (column + 0.5 - width * 0.5) / width * wide
            b = -(row + 0.5 - height * 0.5) / width * wide
            if flat:
                ox, oy, oz = eye[0] + right[0] * a + up[0] * b, eye[1] + right[1] * a + up[1] * b, eye[2] + right[2] * a + up[2] * b
                dx, dy, dz = ahead[0], ahead[1], ahead[2]
            else:
                ox, oy, oz = eye[0], eye[1], eye[2]
                dx, dy, dz = ahead[0] + right[0] * a + up[0] * b, ahead[1] + right[1] * a + up[1] * b, ahead[2] + right[2] * a + up[2] * b
                n = math.sqrt(dx * dx + dy * dy + dz * dz)
                dx, dy, dz = dx / n, dy / n, dz / n
            # Where the ray is inside the box
            t, last = 0.0, 1e9
            for o, d, l, h in ((ox, dx, low[0], low[0] + counts[0] * CELL), (oy, dy, low[1], low[1] + counts[1] * CELL), (oz, dz, low[2], low[2] + counts[2] * CELL)):
                if abs(d) < 1e-9:
                    if o < l or o > h:
                        last = -1.0
                    continue
                t0, t1 = (l - o) / d, (h - o) / d
                if t0 > t1:
                    t0, t1 = t1, t0
                t, last = max(t, t0), min(last, t1)
            hit = False
            t += 1e-4
            for _ in range(400):
                if t > last:
                    break
                x, y, z = ox + dx * t, oy + dy * t, oz + dz * t
                i = min(max(int((x - low[0]) / CELL), 0), counts[0] - 1)
                j = min(max(int((y - low[1]) / CELL), 0), counts[1] - 1)
                k = min(max(int((z - low[2]) / CELL), 0), counts[2] - 1)
                free = empty[i, j, k]
                if free > 1.8:
                    t += (free - 1.75) * CELL
                    continue
                d = _field(x, y, z, body, thin, fine)
                if d < 0.0004 * max(t * 0.1, 1.0):
                    hit = True
                    break
                t += 0.12 if d > 8.0 else d * 0.7
            floor_t = (floor - oz) / dz if dz < -1e-6 else 1e9
            if hit and t < floor_t:
                nx, ny, nz = _slope(x, y, z, body, thin, fine, max(0.0015, 0.0006 * t))
                shut = 0.0
                for step in range(1, 6):
                    h = 0.05 * step * step * body[12][3]
                    got = _field(x + nx * h, y + ny * h, z + nz * h, body, thin, 0)
                    shut += max(min(h, BAND) - min(got, BAND), 0.0) / min(h, BAND) * 0.5 ** (step * 0.7)
                depth[row, column] = t
                normal[row, column] = (nx, ny, nz)
                open_[row, column] = max(1.0 - 0.62 * shut, 0.0)
            elif floor_t < 1e8 and floor > -900:
                # The ground, darker close to the feet
                x, y = ox + dx * floor_t, oy + dy * floor_t
                shut = 0.0
                for step in range(1, 5):
                    h = 0.08 * step * step
                    shut += max(min(h, BAND) - min(_field(x, y, floor + h, body, thin, 0), BAND), 0.0) / min(h, BAND) * 0.5 ** step
                depth[row, column] = floor_t
                normal[row, column] = (0.0, 0.0, 1.0)
                open_[row, column] = -max(1.0 - shut, 0.0) - 1e-3
    return depth, normal, open_


STOPS = np.array([(10, 6, 28), (42, 23, 78), (13, 83, 179), (91, 61, 138), (238, 94, 54), (255, 164, 24), (255, 248, 192)], float)


def picture(sculpture, eye, target, width=900, height=640, wide=0.8, up=(0, 0, 1), thin=0.0, fine=1, flat=False, look="clay",
            floor=-999.0, sun=(-0.55, 0.35, 0.75), roll=0.0):
    """wide: how much of the world fits next to each other at a distance of 1, or in metres if flat."""
    body = sculpture.body()
    counts = body[11]
    if getattr(sculpture, '_empty_for', None) is not body:
        filled = np.diff(body[6]).reshape(counts) > 0
        sculpture._empty, sculpture._empty_for = distance_transform_edt(~filled), body
    eye, target = np.asarray(eye, float), np.asarray(target, float)
    ahead = unit(target - eye)
    right = unit(np.cross(ahead, up))
    top = np.cross(right, ahead)
    if roll:
        right, top = right * math.cos(roll) + top * math.sin(roll), top * math.cos(roll) - right * math.sin(roll)
    depth, normal, open_ = _trace(eye, right, top, ahead, width, height, float(wide), body, sculpture._empty, thin, fine, flat, floor)
    ground = open_ < 0
    open_ = np.abs(open_)
    sun = unit(sun)
    hit = depth < 1e8
    key = np.clip(normal @ sun, 0, 1)
    soft = np.clip((normal @ sun + 0.35) / 1.35, 0, 1)
    fill = np.clip(normal @ unit((-sun[0], -sun[1], 0.25)), 0, 1)
    sky = 0.5 + 0.5 * normal[..., 2]
    rim = np.clip(1 + (normal @ ahead), 0, 1) ** 3
    dark = np.zeros(depth.shape)
    seen = hit & ~ground
    if getattr(sculpture, 'dark', None):
        rows, columns = np.nonzero(seen)
        a, b = ((columns + 0.5 - width * 0.5) / width * wide)[:, None], (-(rows + 0.5 - height * 0.5) / width * wide)[:, None]
        if flat:
            places = eye + right * a + top * b + ahead * depth[seen][:, None]
        else:
            places = eye + unit(ahead + right * a + top * b) * depth[seen][:, None]
        for tag, soft_ in sculpture.dark:
            dark[seen] = np.maximum(dark[seen], np.clip(1.0 - sculpture.to(places, tag) / soft_, 0, 1))
    if look == "clay":
        skin = np.array([0.80, 0.60, 0.50])
        light = (0.95 * soft * open_ ** 0.6)[..., None] * np.array([1.0, 0.93, 0.82]) + (0.28 * fill * open_)[..., None] * np.array([0.75, 0.80, 1.0]) \
            + (0.30 * sky * open_)[..., None] * np.array([0.72, 0.80, 1.0]) + (0.10 * rim * open_)[..., None]
        color = skin * light * (1 - 0.97 * dark[..., None])
        color[ground] = (np.array([0.20, 0.20, 0.23]) * (0.35 + 0.65 * open_[..., None]))[ground]
        color[~hit] = (0.13, 0.13, 0.15)
        color = np.clip(color, 0, 1) ** (1 / 2.0)
    else:
        bright = (0.70 * soft + 0.22 * sky + 0.30 * rim + 0.10 * fill) * open_ ** 0.8
        bright *= 1 - 0.97 * dark
        bright[~hit] = 0.12
        bright[ground] *= 0.35
        random = np.random.default_rng(1).random(bright.shape) - 0.5
        place = np.clip(bright + random * 0.34, 0, 1) * 6
        first = np.clip(place.astype(int), 0, 5)
        color = (STOPS[first] + (STOPS[first + 1] - STOPS[first]) * (place - first)[..., None]) / 255
    return (np.clip(color, 0, 1) * 255).astype(np.uint8), depth


def main():
    from PIL import Image, ImageDraw
    parser = argparse.ArgumentParser()
    parser.add_argument('who')
    parser.add_argument('views')
    parser.add_argument('--size', type=int, default=900)
    parser.add_argument('--out', default='.')
    parser.add_argument('--name', default='look')
    parser.add_argument('--fine', type=int, default=1)
    parser.add_argument('--thin', type=float, default=0.0)
    parser.add_argument('--look', default='clay')
    parser.add_argument('--columns', type=int, default=2)
    parser.add_argument('--pose', default='')
    chosen = parser.parse_args()
    who = importlib.import_module(chosen.who)
    begin = time.time()
    sculpture = who.make()
    sculpture.body()
    made = time.time() - begin
    sheets = []
    for name in chosen.views.split(','):
        view = dict(who.VIEWS[name])
        height = int(chosen.size * view.pop('tall', 0.7))
        begin = time.time()
        image, _ = picture(sculpture, width=chosen.size, height=height, fine=chosen.fine, thin=chosen.thin, look=chosen.look, **view)
        print(f"{name}: {time.time() - begin:.1f} s")
        image = Image.fromarray(image)
        ImageDraw.Draw(image).text((8, 6), name, fill=(255, 255, 255))
        sheets.append(image)
    columns = min(chosen.columns, len(sheets))
    rows = [sheets[i:i + columns] for i in range(0, len(sheets), columns)]
    whole = Image.new('RGB', (chosen.size * columns, sum(max(i.height for i in row) for row in rows)))
    y = 0
    for row in rows:
        for i, image in enumerate(row):
            whole.paste(image, (i * chosen.size, y))
        y += max(i.height for i in row)
    path = os.path.join(chosen.out, chosen.name + '.png')
    whole.save(path)
    print(f"shapes {len(sculpture.shapes)}, lines {len(sculpture.lines)}, made in {made:.1f} s -> {path}")


if __name__ == '__main__':
    main()
