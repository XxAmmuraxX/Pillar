"""The surfaces of the places in the look lab. All are made from formulas, and all repeat without a seam.

Every function gives a Sheet (see Art/Brood/HousePictures.py): colour, height in metres, roughness and shade. `python Pictures.py`
writes all of them to out/Pictures together with an overview, and `python Pictures.py parquet` only that one."""

import math
import sys
from pathlib import Path

import numpy as np
from scipy.ndimage import distance_transform_edt, gaussian_filter

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Brood"))

from HousePictures import Sheet, cells, grain, level, mix, moved, noise, rgb, scribble           # noqa: E402

SIZES = dict(parquet=2048, damask=2048, dark_wood=2048, carpet=2048, white_panel=2048, asphalt=2048, plain_grass=2048, cliff=2048, rock=2048, old_blocks=2048, marble_floor=2048, paintings=2048, brick_wall=2048, dead_grass=2048)          # Pixels. All others have 1024.
COARSE = dict(carpet=2)                       # How many times fewer pixels their normals have


def grid(size):
    """x and y from 0 to 1"""
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    return (x + 0.5) / size, (y + 0.5) / size


def soft(values, pixels):
    return gaussian_filter(values.astype(np.float32), pixels, mode="wrap")


# --- The hallway ---------------------------------------------------------------------------------------------------------

def parquet(size, seed=1000):
    """Oak blocks in a herringbone, varnished long ago. 2.52 m wide and high: 36 blocks of 7 cm, 42 cm long"""
    n, across, metres = 6, 36, 2.52
    sheet = Sheet("parquet", size, size, metres, rgb(116, 74, 45), 0.3)
    x, y = grid(size)
    a, b = x * across, y * across
    i, j = np.floor(a).astype(int), np.floor(b).astype(int)
    k = (i - j) % (2 * n)
    flat = k < n
    # Where the block of every pixel begins, and the place in it: along (0 to n) and across (0 to 1)
    i0, j0 = np.where(flat, i - k, i), np.where(flat, j, j - (2 * n - 1 - k))
    along, side = np.where(flat, a - i0, b - j0).astype(np.float32), np.where(flat, b - j0, a - i0).astype(np.float32)
    number = (i0 % across) * across + (j0 % across)
    random = np.random.default_rng(seed)
    pick = random.random((across * across, 4)).astype(np.float32)[number]
    tone, fibres, late = grain(size, size, seed + 1, 60, metres)
    row = (np.floor((along / across + pick[..., 0]) * size).astype(int)) % size
    column = (np.floor((side / across + pick[..., 1]) * size).astype(int)) % size
    tone, fibres, late = tone[row, column], fibres[row, column], late[row, column]
    sheet.tone(np.clip((1.0 + 0.16 * tone + 0.10 * fibres) * mix(0.74, 1.22, pick[..., 2]), 0.25, 2.0))
    warm = (pick[..., 3] - 0.5) * 0.14
    sheet.color *= np.stack([1.0 + warm, np.ones_like(warm), 1.0 - warm * 1.4], 2)
    sheet.paint(rgb(52, 30, 20), 0.40 * late * level(fibres, -1.0, 1.0))
    edge = np.minimum(np.minimum(side, 1.0 - side), np.minimum(along, n - along)) * metres / across
    uneven = 0.0004 * np.clip(sheet.noise(seed + 5, 0.4, 60, 500), -1.5, 2.5)
    gap = 1.0 - level(edge - uneven, 0.0002, 0.0013)
    rim = np.exp(-(np.maximum(edge, 0) / 0.0035) ** 2) * (1 - gap)
    worn = level(sheet.noise(seed + 6, 1.2, 2), 0.1, 2.0)                   # Where the varnish is gone
    dirt = level(sheet.noise(seed + 7, 0.8, 4), 0.4, 2.6)
    sheet.paint(rgb(150, 108, 72), 0.22 * worn * level(fibres, -1.0, 1.5))
    sheet.paint(rgb(46, 32, 26), 0.35 * dirt)
    sheet.paint(rgb(40, 25, 19), 0.35 * rim)
    sheet.paint(rgb(14, 9, 8), 0.92 * gap)
    scratches = np.zeros((size, size), np.float32)
    marks = Sheet("marks", size, size, metres, (0, 0, 0), 0.0)
    for _ in range(150):
        u, v, turned, length = *random.random(2), random.uniform(0, math.pi), random.uniform(0.02, 0.22)
        t = np.linspace(0, 1, 10)
        scribble(marks, u + t * length * math.cos(turned) / metres, v + t * length * math.sin(turned) / metres + 0.0015 * np.sin(t * 5 + turned), 0.0009, (1, 1, 1), random.uniform(0.15, 0.6))
    scratches = marks.color[..., 0]
    sheet.paint(rgb(156, 118, 84), 0.30 * scratches)
    sheet.height += -0.0011 * gap - 0.0003 * rim + 0.00005 * fibres - 0.00008 * late - 0.00012 * scratches + 0.0003 * (pick[..., 2] - 0.5) * (1 - rim) + 0.00022 * sheet.noise(seed + 8, 1.0, 6, 60)
    film = 0.05 * np.clip(sheet.noise(seed + 9, 0.6, 5, 200), -2, 2)
    sheet.rough = np.clip(0.27 + film + 0.30 * worn + 0.26 * dirt + 0.45 * gap + 0.12 * scratches + 0.02 * fibres, 0.16, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.75 * gap - 0.2 * rim, 0, 1).astype(np.float32)
    return sheet


def damask(size, seed=1100):
    """Old wallpaper with large leaves in two greens that hardly differ, the pattern a little shinier than its ground. 1.5 m wide and high"""
    metres, columns, rows = 1.5, 4, 3
    sheet = Sheet("damask", size, size, metres, rgb(150, 146, 118), 0.82)
    x, y = grid(size)
    cover = np.zeros((size, size), np.float32)
    inner = np.zeros((size, size), np.float32)
    for shift in (0, 1):                                       # Every second column is half a pattern higher
        u = (x * columns + 0.5 * shift + 0.5) % 1.0 - 0.5
        v = (y * rows + 0.5 * shift + 0.5) % 1.0 - 0.5
        px, py = np.abs(u) * metres / columns, v * metres / rows           # In metres from the middle: 0.1875 and 0.25
        r, turned = np.hypot(px, py - 0.02), np.arctan2(py - 0.02, px)
        # A palm leaf of seven fingers, with a smaller one inside
        lobes = 0.060 + 0.050 * np.clip(np.sin(turned), -0.4, 1) + 0.022 * np.cos(turned * 9.0 + math.pi / 2 * 0) * np.clip(np.sin(turned) + 0.6, 0, 1)
        cover = np.maximum(cover, level(lobes - r, -0.0012, 0.0012))
        inner = np.maximum(inner, level(np.sin((r / np.maximum(lobes, 1e-3)) * 17.0) * level(lobes - r, 0.004, 0.010), 0.25, 0.5))
        # Two leaves that hang down at the sides, and the stem between them
        for cx, cy, long, wide, lean in ((0.052, -0.062, 0.062, 0.021, -0.95), (0.030, -0.110, 0.050, 0.016, -1.2), (0.070, 0.062, 0.050, 0.014, 0.85)):
            c, s = math.cos(lean), math.sin(lean)
            du, dv = (px - cx) * c + (py - cy) * s, -(px - cx) * s + (py - cy) * c
            dv = dv - 6.0 * du * du * (1 if lean < 0 else -1)
            shape = wide * np.clip(1 - (du / long) ** 2, 0, 1) - np.abs(dv)
            cover = np.maximum(cover, level(shape, -0.0010, 0.0010) * (np.abs(du) < long))
            inner = np.maximum(inner, level(-np.abs(dv), -0.0022, -0.0010) * (np.abs(du) < long * 0.86))
        stem = level(0.0035 - px, -0.001, 0.001) * (py < -0.03) * (py > -0.165)
        cover = np.maximum(cover, stem)
        bud = level(0.016 - np.hypot(px, (py - 0.185) * 0.7), -0.001, 0.001)
        cover = np.maximum(cover, bud)
    # A lattice of bent bands around each
    for shift in (0, 1):
        t = y * rows * 2 * math.pi + math.pi * shift
        middle = 0.25 * np.cos(t)
        d = np.abs((x * columns + 0.25 + 0.5 * shift - middle + 0.5) % 1.0 - 0.5) * metres / columns
        band = level(0.0065 - d, -0.001, 0.001)
        cover = np.maximum(cover, band * 0.9)
        inner = np.maximum(inner, level(0.0016 - d, -0.0008, 0.0008))
    figure = np.clip(cover - 0.75 * inner, 0, 1)
    sheet.paint(rgb(178, 171, 138), 0.66 * figure)
    sheet.paint(rgb(118, 117, 92), 0.45 * level(soft(cover, 3.0), 0.05, 0.6) * (1 - cover))
    sheet.tone(1.0 + 0.030 * sheet.noise(seed, 0.2, 80, 700) + 0.045 * sheet.noise(seed + 1, 1.2, 2))
    # Yellow from smoke, and darker lines where water came down
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.92, 0.84, 0.66], np.float32), (0.5 * level(sheet.noise(seed + 2, 1.3, 1.5), -0.8, 1.8))[..., None])
    sheet.stains(seed + 3, 0.30, (0.62, 0.50, 0.36), runs=2.2)
    seam = np.exp(-((np.minimum(x * 3 % 1.0, 1.0 - x * 3 % 1.0)) / 0.0030) ** 2)
    sheet.tone(1.0 - 0.28 * seam)
    bubbles = level(sheet.noise(seed + 5, 1.5, 3, 30), 1.1, 3.0)
    fibres = sheet.noise(seed + 6, 0.2, 100, 900)
    sheet.height += 0.00014 * figure + 0.000022 * fibres + 0.0009 * bubbles + 0.00025 * seam
    sheet.rough = np.clip(0.80 - 0.24 * figure + 0.03 * fibres, 0.4, 1.0).astype(np.float32)
    return sheet


def old_paint(size, seed=1200):
    """Thick gloss paint on wood, white, with the strokes of the brush. The material gives it its colour. The grain runs along v. 1 m wide and high"""
    sheet = Sheet("old_paint", size, size, 1.0, (0.86, 0.85, 0.81), 0.36)
    strokes = sheet.noise(seed, 0.3, 30, 700, along=26.0)
    slow = sheet.noise(seed + 1, 1.2, 2)
    dirt = level(sheet.noise(seed + 2, 0.8, 3), 0.2, 2.6)
    sheet.tone(1.0 + 0.012 * strokes + 0.025 * slow)
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.80, 0.72, 0.60], np.float32), (0.38 * dirt)[..., None])
    border, number = cells(size, size, 700, seed + 3, bend=6.0, detail=40)
    lost = np.random.default_rng(seed + 4).random(700)[number]
    where = 1.36 - 0.16 * np.clip(sheet.noise(seed + 5, 1.2, 3), -1, 3) - 0.08 * np.clip(sheet.noise(seed + 6, 0.7, 12, 90, along=5.0), -1, 3)
    gone = soft(lost > where, 0.8)
    sheet.paint(rgb(104, 78, 60), gone * 0.9)
    rim = np.clip(soft(lost > where, 2.6) * 2.0, 0, 1) * (1.0 - gone)
    crack = np.exp(-(border / 0.9) ** 2) * level(sheet.noise(seed + 7, 1.0, 4), 0.6, 1.8) * (1 - gone)
    sheet.tone(1.0 - 0.30 * crack - 0.18 * rim)
    sheet.height += 0.000035 * strokes - 0.00035 * gone + 0.00012 * rim - 0.00016 * crack + 0.0002 * sheet.noise(seed + 8, 1.0, 5, 40)
    sheet.rough = np.clip(0.34 + 0.02 * strokes + 0.40 * gone + 0.20 * dirt + 0.10 * crack, 0.2, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.3 * crack, 0, 1).astype(np.float32)
    return sheet


def plain_plaster(size, seed=1300):
    """A painted ceiling or wall: nearly smooth, a few fine cracks, and yellow where water was. 2 m wide and high"""
    sheet = Sheet("plain_plaster", size, size, 2.0, (0.80, 0.78, 0.72), 0.88)
    peel = sheet.noise(seed, 0.1, 60, 400)
    slow = sheet.noise(seed + 1, 1.2, 1.5)
    sheet.tone(1.0 + 0.012 * peel + 0.03 * slow)
    sheet.stains(seed + 2, 0.40, (0.72, 0.58, 0.40))
    border, _ = cells(size, size, 14, seed + 4, bend=26.0, detail=22)
    crack = np.exp(-(border / 0.8) ** 2) * level(sheet.noise(seed + 5, 1.0, 3), 0.3, 1.4)
    sheet.tone(1.0 - 0.45 * crack)
    sheet.height += 0.00012 * peel + 0.0006 * slow - 0.0007 * crack
    sheet.rough = np.clip(0.86 + 0.02 * peel, 0.6, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.4 * crack, 0, 1).astype(np.float32)
    return sheet


def old_mirror(size, seed=1400):
    """The silver behind old glass, twice as high as wide. It covers a whole mirror. Damp has eaten it away along the edges, and there are
    dark spots. Only a mirror as clean as new looks like a hole in the wall."""
    sheet = Sheet("old_mirror", 2 * size, size, 0.62, (0.86, 0.87, 0.835), 0.02)
    y, x = np.mgrid[0:2 * size, 0:size].astype(np.float32) / size
    x, y = x * 0.62, y * 0.62
    edge = np.minimum(np.minimum(x, 0.62 - x), np.minimum(y, 1.24 - y))              # Metres to the border
    low = np.exp(-y / 0.30)                                                          # Damp comes from below.
    slow, mid, fine = sheet.noise(seed, 0.9, 2, 24), sheet.noise(seed + 1, 0.7, 12, 120), sheet.noise(seed + 2, 0.2, 90, 500)
    sheet.tone(1.0 + 0.012 * slow)
    haze = level(slow + 0.4 * mid - edge / 0.07 + 0.6 * low, -0.6, 1.6)              # Not gone yet, but dull and brown
    gone = level(0.9 * mid + 0.5 * slow + 0.35 * fine - edge / 0.016 + 0.9 * low, 0.35, 1.0)
    spots = np.zeros_like(x)
    random = np.random.default_rng(seed + 3)
    for _ in range(260):
        side = random.random()
        u, v = random.random(2)
        if side < 0.75:                                                              # Most of them are close to an edge.
            near = random.exponential(0.035)
            u, v = [(near / 0.62, v), (1 - near / 0.62, v), (u, near / 1.24), (u, 1 - near / 1.24)][int(random.integers(4))]
        where, a, b = sheet.patch(u, v, 0.012)
        wide = random.uniform(0.0006, 0.0026) * (1.6 if random.random() < 0.12 else 1.0)
        spots[where] = np.maximum(spots[where], np.exp(-((a * a + b * b) / wide ** 2) ** 1.4) * random.uniform(0.5, 1.0))
    sheet.paint((0.62, 0.56, 0.44), 0.55 * haze)
    dirt = np.clip(0.94 * gone + 0.85 * spots, 0, 1)
    sheet.paint((0.10, 0.075, 0.055), 0.96 * dirt)
    sheet.metal = (1.0 - dirt).astype(np.float32)
    sheet.rough = np.clip(0.02 + 0.05 * haze ** 2 + 0.34 * dirt, 0.02, 0.5).astype(np.float32)
    return sheet


def mirror_dust(size, folder):
    """What lies on the front of a mirror: dust, more of it below, where a cloth went over it, where drops ran down, and where somebody's
    fingers have been. Twice as high as wide, with holes. Gives one file."""
    from PIL import Image
    rows, columns = 2 * size, size
    y, x = np.mgrid[0:rows, 0:columns].astype(np.float32) / size * 0.62
    edge = np.minimum(np.minimum(x, 0.62 - x), np.minimum(y, 1.24 - y))
    slow, fine = noise(rows, columns, 1500, 1.0, 2, 30), noise(rows, columns, 1501, 0.6, 30, 200)
    dust = 0.050 + 0.018 * slow + 0.13 * np.exp(-y / 0.07) + 0.09 * np.exp(-edge / 0.022)
    # A cloth, in wide arcs. It takes most of the dust and leaves a line of it at its edge.
    for cx, cy, radius, wide, strong in ((0.05, 0.30, 0.42, 0.060, 0.70), (0.12, 0.55, 0.36, 0.055, 0.55), (0.62, 0.72, 0.40, 0.062, 0.62)):
        off = np.hypot(x - cx, y - cy) - radius + 0.006 * slow
        lines = 0.92 + 0.08 * np.sin(off * 420.0 + 3.0 * slow)
        dust *= 1.0 - strong * lines * level(-np.abs(off), -wide, -wide * 0.7)
        dust += 0.035 * np.exp(-((np.abs(off) - wide) / 0.0035) ** 2) * level(edge, 0.02, 0.06)
    # Drops that ran down and dried
    random = np.random.default_rng(1502)
    for _ in range(9):
        cx, top, length = random.uniform(0.04, 0.58), random.uniform(0.35, 1.15), random.uniform(0.10, 0.45)
        off = x - cx - 0.0016 * np.sin(y * 60.0 + cx * 90.0)
        along = level(top - y, 0.0, 0.004) * level(y - top + length, 0.0, 0.05)
        dust += along * (0.085 * np.exp(-((np.abs(off) - 0.0021) / 0.0008) ** 2) - 0.020 * np.exp(-(off / 0.0018) ** 2))
    # Four fingers
    for k, (cx, top, length) in enumerate(((0.395, 0.700, 0.13), (0.420, 0.716, 0.16), (0.445, 0.712, 0.15), (0.468, 0.692, 0.11))):
        t = np.clip((top - y) / length, 0.0, 1.0)
        off = x - cx - 0.030 * t * t
        inside = level(-np.abs(off), -0.0085, -0.0060) * level(top - y, -0.004, 0.004) * level(y - top + length, 0.0, 0.05)
        dust = dust * (1.0 - 0.85 * inside) + 0.05 * np.exp(-((np.abs(off) - 0.0088) / 0.0012) ** 2) * level(top - y, 0.0, 0.01) * level(y - top + length, 0.0, 0.04)
    dust *= 1.0 + 0.10 * fine
    page = np.empty((rows, columns, 4), np.float32)
    page[..., :3] = (0.80, 0.765, 0.69)
    page[..., 3] = np.clip(dust, 0.0, 0.5)
    file = Path(folder) / "mirror_dust_Color.png"
    Image.fromarray((np.clip(page, 0, 1) * 255 + np.random.default_rng(1503).random((rows, columns, 1))).astype(np.uint8)[::-1]).save(file)
    return file


# --- The test chamber ------------------------------------------------------------------------------------------------------

def white_panel(size, seed=2000):
    """Hard white coating that was wiped often: only smudges, scuffs, and tiny dents. 4 m wide and high, so that no two panels look the same"""
    sheet = Sheet("white_panel", size, size, 4.0, (0.80, 0.81, 0.80), 0.40)
    slow, fine = sheet.noise(seed, 1.3, 2), sheet.noise(seed + 1, 0.2, 80, 500)
    wiped = sheet.noise(seed + 2, 0.8, 6, 300, across=7.0)
    grime = level(sheet.noise(seed + 3, 0.9, 5), 0.7, 2.8)
    sheet.tone(1.0 + 0.012 * slow + 0.006 * fine)
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.84, 0.82, 0.77], np.float32), (0.55 * grime)[..., None])
    marks = Sheet("marks", size, size, 4.0, (0, 0, 0), 0.0)
    random = np.random.default_rng(seed + 4)
    for _ in range(90):
        u, v, turned, length = *random.random(2), random.normal(0.2, 0.6), random.uniform(0.03, 0.30)
        t = np.linspace(0, 1, 10)
        scribble(marks, u + t * length * math.cos(turned) / 4, v + t * length * math.sin(turned) / 4 + 0.002 * np.sin(t * 4 + turned), random.uniform(0.002, 0.006), (1, 1, 1), random.uniform(0.1, 0.55))
    scuffs = marks.color[..., 0]
    sheet.paint((0.36, 0.36, 0.37), 0.42 * scuffs)
    sheet.height += 0.00016 * slow - 0.00006 * scuffs + 0.00002 * fine
    sheet.rough = np.clip(0.34 + 0.05 * np.clip(wiped, -2, 2) + 0.25 * grime + 0.15 * scuffs, 0.2, 1.0).astype(np.float32)
    return sheet


def concrete(size, seed=2100):
    """Cast in place, with round holes from the formwork, small pores, and dark runs. 2.4 m wide and high"""
    metres = 2.4
    sheet = Sheet("concrete", size, size, metres, (0.52, 0.515, 0.50), 0.86)
    slow, fine = sheet.noise(seed, 1.1, 2), sheet.noise(seed + 1, 0.3, 60, 500)
    sheet.tone(1.0 + 0.07 * slow + 0.035 * fine)
    x, y = grid(size)
    board = (y * 4) % 1.0
    line = np.exp(-(np.minimum(board, 1 - board) / 0.010) ** 2) * level(sheet.noise(seed + 2, 1.0, 3), -1.0, 0.8)
    sheet.tone(1.0 - 0.14 * line)
    pores = level(sheet.noise(seed + 3, -0.4, 60, 260), 2.4, 3.1)
    sheet.paint((0.24, 0.235, 0.23), 0.8 * pores)
    runs = level(sheet.noise(seed + 4, 0.7, 5, 120, along=9.0), 0.7, 2.6)
    sheet.tone(1.0 - 0.30 * runs)
    pale = level(sheet.noise(seed + 5, 0.9, 4), 1.0, 2.6)
    sheet.paint((0.68, 0.68, 0.66), 0.35 * pale)
    sheet.height += 0.0007 * slow + 0.00018 * fine + 0.0006 * line - 0.0022 * pores
    for u in (0.25, 0.75):
        for v in (0.125, 0.625):
            where, px, py = sheet.patch(u, v, 0.05)
            d = np.hypot(px, py)
            sheet.stamp(where, (0.27, 0.265, 0.26), level(-d, -0.020, -0.017), height=-0.010)
            sheet.stamp(where, (0.42, 0.41, 0.40), level(-np.abs(d - 0.026), -0.007, -0.002) * 0.5)
    sheet.rough = np.clip(0.84 + 0.03 * fine - 0.18 * runs, 0.4, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.6 * pores - 0.2 * line, 0, 1).astype(np.float32)
    return sheet


def scratched_metal(size, seed=2200):
    """Dark coated steel, brushed, with bright scratches. The material gives it its colour. 1.5 m wide and high"""
    sheet = Sheet("scratched_metal", size, size, 1.5, (0.62, 0.63, 0.65), 0.42)
    brushed = sheet.noise(seed, 0.1, 40, 900, along=40.0)
    slow = sheet.noise(seed + 1, 1.1, 3)
    sheet.tone(1.0 + 0.05 * brushed + 0.05 * slow)
    marks = Sheet("marks", size, size, 1.5, (0, 0, 0), 0.0)
    random = np.random.default_rng(seed + 2)
    for _ in range(130):
        u, v, turned, length = *random.random(2), random.uniform(0, math.pi), random.uniform(0.01, 0.16)
        t = np.linspace(0, 1, 6)
        scribble(marks, u + t * length * math.cos(turned) / 1.5, v + t * length * math.sin(turned) / 1.5, 0.0007, (1, 1, 1), random.uniform(0.2, 0.9))
    scratches = marks.color[..., 0]
    sheet.paint((0.92, 0.92, 0.90), 0.55 * scratches)
    dust = level(sheet.noise(seed + 3, 0.8, 4), 0.4, 2.4)
    sheet.paint((0.55, 0.53, 0.50), 0.35 * dust)
    sheet.height += 0.00002 * brushed - 0.00006 * scratches + 0.0001 * slow
    sheet.rough = np.clip(0.38 + 0.04 * brushed + 0.30 * dust - 0.10 * scratches, 0.15, 1.0).astype(np.float32)
    return sheet


def ripples(size, seed=2300):
    """The surface of a thick liquid. The material gives it its colour. 3 m wide and high"""
    sheet = Sheet("ripples", size, size, 3.0, (0.9, 0.9, 0.9), 0.08)
    waves = sheet.noise(seed, 1.5, 3, 40) + 0.35 * sheet.noise(seed + 1, 0.8, 14, 90)
    scum = level(sheet.noise(seed + 2, 0.9, 4), 1.0, 2.4)
    sheet.paint((0.62, 0.60, 0.50), 0.8 * scum)
    sheet.height += 0.006 * waves
    sheet.rough = np.clip(0.07 + 0.55 * scum, 0.05, 1.0).astype(np.float32)
    return sheet


# --- The street ------------------------------------------------------------------------------------------------------------

def asphalt(size, seed=3000):
    """Old and damp: grey stones in black tar, cracks, a mended place, and shallow puddles. 6 m wide and high"""
    metres = 6.0
    sheet = Sheet("asphalt", size, size, metres, (0.285, 0.283, 0.280), 0.85)
    stones, number = cells(size, size, 120000, seed, detail=8)
    random = np.random.default_rng(seed + 1)
    tone = random.normal(0, 1, 120000).astype(np.float32)[number]
    dome = level(stones, 0.1, 2.2)
    slow, middle = sheet.noise(seed + 2, 1.2, 1.5), sheet.noise(seed + 3, 0.6, 8, 120)
    sheet.tone(np.clip(0.80 + 0.30 * dome * (0.75 + 0.35 * tone) + 0.07 * slow + 0.06 * middle, 0.3, 2.0))
    worn = level(sheet.noise(seed + 4, 1.0, 2), 0.0, 2.0)
    sheet.paint((0.34, 0.335, 0.325), 0.35 * worn * dome)
    # A net of cracks, wider in some places
    height = 0.0011 * dome + 0.0040 * slow + 0.0008 * middle
    crack = np.zeros((size, size), np.float32)
    for count, wide, seeds, amount in ((9, 2.4, 10, 1.0), (70, 1.2, 20, 0.75)):
        border, _ = cells(size, size, count, seed + seeds, bend=26.0 if count < 20 else 12.0, detail=34)
        crack = np.maximum(crack, np.exp(-(border / wide) ** 2) * level(sheet.noise(seed + seeds + 5, 1.0, 2.5), 0.0 if count < 20 else 0.6, 1.4) * amount)
    sheet.paint((0.055, 0.053, 0.052), 0.88 * crack)
    height -= 0.007 * crack
    x, y = grid(size)
    # Two places that somebody has mended, with tar around them
    for u, v, w, h in ((0.30, 0.66, 0.11, 0.075), (0.74, 0.22, 0.07, 0.15)):
        du = np.maximum(np.abs((x - u + 0.5) % 1.0 - 0.5) - w, np.abs((y - v + 0.5) % 1.0 - 0.5) - h) + 0.0022 * np.clip(sheet.noise(seed + 30, 0.8, 8, 90), -2, 2)
        inside, seam = level(-du, 0.0, 0.0015), np.exp(-(du / 0.0035) ** 2)
        sheet.paint((0.135, 0.135, 0.140), 0.65 * inside)
        sheet.paint((0.035, 0.035, 0.036), 0.85 * seam)
        height += 0.004 * inside + 0.002 * seam
    oil = level(sheet.noise(seed + 40, 0.9, 5), 1.5, 2.8)
    sheet.paint((0.07, 0.07, 0.075), 0.55 * oil)
    # Water stands where it is lowest
    low = -(slow + 0.25 * middle)
    damp, water = level(low, 0.55, 1.4), level(low, 1.25, 1.55)
    sheet.tone(1.0 - 0.34 * damp)
    sheet.height += height * (1.0 - 0.985 * water)
    sheet.rough = np.clip(0.84 - 0.30 * damp - 0.12 * dome * damp - 0.10 * oil, 0.2, 1.0).astype(np.float32) * (1 - water) + 0.035 * water
    sheet.open = np.clip(1.0 - 0.55 * crack - 0.12 * (1 - dome) * (1 - water), 0, 1).astype(np.float32)
    return sheet


def paving(size, seed=3100):
    """Slabs of concrete, 1.5 m on a side, with joints and cracks, damp at the edges. 3 m wide and high"""
    metres = 3.0
    sheet = Sheet("paving", size, size, metres, (0.47, 0.465, 0.45), 0.86)
    x, y = grid(size)
    random = np.random.default_rng(seed)
    i, j = np.floor(x * 2).astype(int), np.floor(y * 2).astype(int)
    sheet.tone(random.uniform(0.88, 1.10, (2, 2)).astype(np.float32)[j, i])
    slow, fine, sand = sheet.noise(seed + 1, 1.1, 2), sheet.noise(seed + 2, 0.4, 30, 300), sheet.noise(seed + 3, -0.3, 120, 480)
    sheet.tone(1.0 + 0.06 * slow + 0.04 * fine + 0.05 * sand)
    a, b = (x * 2) % 1.0, (y * 2) % 1.0
    edge = np.minimum(np.minimum(a, 1 - a), np.minimum(b, 1 - b)) * 1.5 + 0.0022 * np.clip(sheet.noise(seed + 4, 0.6, 20, 200), -1.5, 2.5)
    joint = 1.0 - level(edge, 0.004, 0.009)
    border = np.exp(-(np.maximum(edge, 0) / 0.05) ** 2)
    crack_, _ = cells(size, size, 9, seed + 5, bend=24.0, detail=30)
    crack = np.exp(-(crack_ / 1.0) ** 2) * level(sheet.noise(seed + 6, 1.0, 2.5), 0.2, 1.2)
    dirt = level(sheet.noise(seed + 7, 0.8, 3), 0.3, 2.4)
    sheet.paint((0.27, 0.26, 0.24), 0.45 * dirt + 0.22 * border)
    moss = level(sheet.noise(seed + 8, 0.7, 6, 200), 0.3, 1.6) * np.exp(-(np.maximum(edge, 0) / 0.02) ** 2)
    sheet.paint((0.18, 0.20, 0.11), 0.75 * moss)
    sheet.paint((0.09, 0.085, 0.08), 0.85 * joint + 0.7 * crack * (1 - joint))
    gum = np.zeros((size, size), np.float32)
    for _ in range(26):
        where, px, py = sheet.patch(*random.random(2), 0.03)
        gum[where] = np.maximum(gum[where], level(-np.hypot(px, py * random.uniform(0.8, 1.3)), -random.uniform(0.009, 0.02), -0.007))
    sheet.paint((0.20, 0.195, 0.19), 0.65 * gum)
    sheet.height += 0.0005 * slow + 0.00022 * sand + 0.0002 * fine - 0.009 * joint - 0.004 * crack - 0.002 * border
    sheet.rough = np.clip(0.82 + 0.05 * sand - 0.25 * dirt - 0.12 * border, 0.35, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.7 * joint - 0.4 * crack, 0, 1).astype(np.float32)
    return sheet


def dead_grass(size, seed=3200):
    """Short pale grass with earth between it. The material gives it its colour. 3 m wide and high"""
    sheet = Sheet("dead_grass", size, size, 3.0, (0.20, 0.17, 0.12), 0.95)
    random = np.random.default_rng(seed)
    thick = level(sheet.noise(seed + 1, 1.0, 3), -1.6, 0.6)
    count = 26000
    u, v = random.random(count), random.random(count)
    keep = thick[(v * size).astype(int), (u * size).astype(int)] > random.random(count) * 0.9
    u, v = u[keep], v[keep]
    turned, long = random.uniform(0, 2 * math.pi, len(u)), random.uniform(0.03, 0.085, len(u)) / 3.0
    shade, warm = random.uniform(0.55, 1.15, len(u)), random.normal(0, 0.05, len(u))
    bend = random.normal(0, 0.5, len(u))
    colors = np.stack([shade * (0.62 + warm), shade * 0.56, shade * (0.36 - warm)], 1).astype(np.float32)
    top = np.zeros((size, size), np.float32)
    for step in np.linspace(0, 1, 44):                       # All blades grow at the same time, so later ones lie on top at random
        angle = turned + bend * step
        px, py = (u + long * step * np.cos(angle)) * size, (v + long * step * np.sin(angle)) * size
        for dx in (0, 1):
            row, column = np.floor(py).astype(int) % size, (np.floor(px).astype(int) + dx) % size
            order = np.argsort(shade)
            sheet.color[row[order], column[order]] = colors[order] * (0.55 + 0.5 * step)
            np.maximum.at(top, (row, column), (0.35 + 0.65 * math.sin(step * math.pi)) * shade.astype(np.float32))
    sheet.color = np.stack([gaussian_filter(sheet.color[..., k], 0.6, mode="wrap") for k in range(3)], 2)
    earth = 1.0 - thick
    sheet.tone(1.0 + 0.10 * sheet.noise(seed + 2, 1.0, 2) + 0.10 * sheet.noise(seed + 3, 0.4, 40, 300))
    sheet.height += 0.010 * soft(top, 1.0) + 0.006 * sheet.noise(seed + 4, 1.0, 4, 60)
    sheet.rough[:] = 0.94
    sheet.open = np.clip(0.55 + 0.6 * soft(top, 1.5) + 0.25 * earth, 0.3, 1).astype(np.float32)
    return sheet


def brick_wall(size, seed=3300):
    """Old bricks of many shades, with soot and pale runs. The material gives them their colour. 3 m wide and high: 12 x 36 bricks"""
    metres, columns, rows = 3.0, 12, 36
    sheet = Sheet("brick_wall", size, size, metres, (0.66, 0.40, 0.32), 0.88)
    x, y = grid(size)
    bend = 0.0016 * np.clip(sheet.noise(seed, 0.6, 30, 260), -2, 2)
    row = np.floor(y * rows + bend * rows / metres).astype(int) % rows
    a = x * columns + 0.5 * (row % 2) + 0.12 * np.random.default_rng(seed + 1).uniform(-1, 1, rows).astype(np.float32)[row]
    column = np.floor(a).astype(int) % columns
    random = np.random.default_rng(seed + 2)
    pick = random.random((rows, columns, 3)).astype(np.float32)[row, column]
    fu, fv = a % 1.0, (y * rows + bend * rows / metres) % 1.0
    edge = np.minimum(np.minimum(fu, 1 - fu) * metres / columns, np.minimum(fv, 1 - fv) * metres / rows) + 0.7 * bend
    face = level(edge, 0.0035, 0.0075)
    fine, sand = sheet.noise(seed + 3, 0.5, 40, 500), sheet.noise(seed + 4, -0.2, 120, 700)
    tone = mix(0.76, 1.10, pick[..., 0]) * (1 + 0.10 * fine + 0.05 * sand)
    sheet.tone(tone)
    sheet.color *= np.stack([1 + 0.10 * (pick[..., 1] - 0.5), 1 + 0.22 * (pick[..., 1] - 0.5), 1 + 0.30 * (pick[..., 2] - 0.5)], 2)
    burnt = (pick[..., 2] > 0.90).astype(np.float32)
    sheet.paint((0.28, 0.22, 0.21), 0.45 * burnt)
    mortar = (0.50 + 0.05 * sand + 0.04 * fine)[..., None] * np.array([1.0, 0.97, 0.91], np.float32)
    sheet.color = mix(mortar, sheet.color, face[..., None])
    soot = level(sheet.noise(seed + 5, 1.0, 2), 0.0, 2.2)
    runs = level(sheet.noise(seed + 6, 0.8, 4, 120, along=10.0), 0.7, 2.4)
    sheet.tone(1.0 - 0.32 * soot)
    sheet.paint((0.80, 0.78, 0.74), 0.30 * runs)
    sheet.height += 0.0060 * face + 0.00045 * sand * face + 0.0004 * fine + 0.0022 * (pick[..., 1] - 0.5) * face
    sheet.rough = np.clip(0.88 - 0.06 * face, 0.4, 1.0).astype(np.float32)
    sheet.open = np.clip(0.55 + 0.45 * face, 0, 1).astype(np.float32)
    return sheet


SIGNS = ["HARLOW & SONS   HARDWARE", "LAKESIDE DINER", "BOOKS  -  STATIONERY", "MARLOWE PHARMACY", "TOWN SAVINGS BANK", "SHOES REPAIRED", "BARBER", "CLOSED UNTIL FURTHER NOTICE"]


def signs(size, folder):
    """What stands above the shops, painted on boards. Eight rows. Gives one file."""
    from PIL import Image, ImageDraw, ImageFont
    colors = [((38, 62, 52), (214, 198, 150)), ((120, 34, 30), (232, 222, 200)), ((32, 40, 66), (218, 210, 184)), ((214, 208, 190), (34, 84, 66)), ((70, 66, 60), (212, 186, 120)), ((96, 62, 36), (232, 214, 176)), ((226, 220, 206), (140, 36, 34)), ((222, 216, 200), (40, 38, 38))]
    page = Image.new("RGB", (size, size))
    pen = ImageDraw.Draw(page)
    high = size // 8
    names = ["georgiab.ttf", "arialbd.ttf", "georgiab.ttf", "timesbd.ttf", "timesbd.ttf", "georgiab.ttf", "arialbd.ttf", "arialbd.ttf"]
    for i, text in enumerate(SIGNS):
        ground, ink = colors[i]
        pen.rectangle((0, i * high, size, (i + 1) * high), fill=ground)
        pen.rectangle((high * 0.07, (i + 0.07) * high, size - high * 0.07, (i + 0.93) * high), outline=ink, width=max(size // 512, 1))
        points = int(high * 0.62)
        while True:
            try:
                font = ImageFont.truetype(names[i], points)
            except OSError:
                font = ImageFont.load_default(points)
            box = pen.textbbox((0, 0), text, font=font)
            if box[2] - box[0] < size * 0.92:
                break
            points -= 2
        pen.text(((size - box[2] - box[0]) / 2, (i + 0.5) * high - (box[3] + box[1]) / 2), text, font=font, fill=ink)
    image = np.asarray(page, np.float32)[::-1] / 255.0
    worn = level(noise(size, size, 3400, 0.9, 6), 0.7, 2.2) * level(noise(size, size, 3401, 0.2, 60, 400), -1.0, 1.0)
    dirt = level(noise(size, size, 3402, 0.8, 3, along=0.5), -0.3, 2.2)
    image = image + (np.array([0.42, 0.38, 0.33], np.float32) - image) * (0.75 * worn)[..., None]
    image = image * (1.0 - 0.38 * dirt[..., None])
    file = Path(folder) / "signs_Color.jpg"
    Image.fromarray((np.clip(image, 0, 1) * 255).astype(np.uint8)[::-1]).save(file, quality=90)
    return file


# --- The mansion -----------------------------------------------------------------------------------------------------------

def veins(rows, columns, seed, cells_=3, sharp=0.05):
    """Thin branching lines as in marble, from 0 to 1"""
    result = np.zeros((rows, columns), np.float32)
    for k, (scale, amount) in enumerate(((1.0, 1.0), (2.3, 0.55), (5.0, 0.30))):
        hills = noise(rows, columns, seed + 7 * k, 1.5, cells_ * scale * 0.5, 60 * scale)
        bend = 60.0 * rows / 1024
        hills = moved(hills, bend * noise(rows, columns, seed + 7 * k + 1, 1.3, 3), bend * noise(rows, columns, seed + 7 * k + 2, 1.3, 3))
        strength = level(noise(rows, columns, seed + 7 * k + 3, 1.0, 2), -0.6, 1.2)
        result = np.maximum(result, np.exp(-np.abs(hills) / (sharp * (0.5 + strength))) * strength * amount)
    return result


def marble(size, seed=4000):
    """Brown with pale and rusty veins, polished. For pillars. 2 m wide and high"""
    sheet = Sheet("marble", size, size, 2.0, (0.42, 0.29, 0.22), 0.16)
    clouds, fine = sheet.noise(seed, 1.2, 2), sheet.noise(seed + 1, 0.6, 10, 200)
    sheet.tone(np.clip(1.0 + 0.20 * clouds + 0.10 * fine, 0.4, 1.8))
    sheet.paint((0.26, 0.15, 0.12), 0.55 * level(sheet.noise(seed + 2, 1.0, 4), 0.2, 1.6))
    sheet.paint((0.80, 0.70, 0.58), 0.80 * veins(size, size, seed + 10, 3, 0.05))
    sheet.paint((0.55, 0.26, 0.14), 0.55 * veins(size, size, seed + 50, 5, 0.06))
    sheet.rough = np.clip(0.15 + 0.03 * fine + 0.05 * np.clip(clouds, -1, 1), 0.08, 0.4).astype(np.float32)
    sheet.height += 0.00002 * fine
    return sheet


def pale_marble(size, seed=4050):
    """Nearly white, with soft clouds and thin grey veins. 2 m wide and high"""
    sheet = Sheet("pale_marble", size, size, 2.0, (0.72, 0.67, 0.58), 0.22)
    clouds, fine = sheet.noise(seed, 1.2, 2), sheet.noise(seed + 1, 0.6, 10, 200)
    sheet.tone(1.0 + 0.10 * clouds + 0.04 * fine)
    sheet.paint((0.40, 0.34, 0.28), 0.60 * veins(size, size, seed + 10, 3, 0.04))
    sheet.paint((0.44, 0.39, 0.32), 0.20 * level(sheet.noise(seed + 2, 0.9, 3), 0.4, 2.2))
    sheet.rough = np.clip(0.22 + 0.04 * fine + 0.12 * level(sheet.noise(seed + 3, 1.0, 3), 0.2, 2.0), 0.1, 0.6).astype(np.float32)
    sheet.height += 0.00004 * fine
    return sheet


def marble_floor(size, seed=4100):
    """Large pale slabs with cut corners, and small dark ones between them, worn but polished. 4.8 m wide and high: 4 x 4 slabs"""
    metres, count = 4.8, 4
    sheet = Sheet("marble_floor", size, size, metres, (0.70, 0.64, 0.54), 0.14)
    x, y = grid(size)
    a, b = x * count, y * count
    i, j = np.floor(a).astype(int) % count, np.floor(b).astype(int) % count
    du, dv = np.abs(a % 1.0 - 0.5), np.abs(b % 1.0 - 0.5)
    corner = (1.0 - du - dv)                                # 0 at the corners of a slab
    ci, cj = np.floor(a + 0.5).astype(int) % count, np.floor(b + 0.5).astype(int) % count
    dark = level(0.20 - corner, 0.0, 0.0015)
    random = np.random.default_rng(seed)
    clouds, fine = sheet.noise(seed + 1, 1.0, 6), sheet.noise(seed + 2, 0.5, 20, 400)
    # Every slab is cut from another place of the stone
    shift = random.integers(0, size, (count, count, 2))
    row, column = np.mgrid[0:size, 0:size]
    pale_veins, black_veins = veins(size, size, seed + 10, 5, 0.045), veins(size, size, seed + 60, 9, 0.05)
    row2, column2 = (row + shift[j, i, 0]) % size, (column + shift[j, i, 1]) % size
    sheet.tone(mix(0.86, 1.10, random.random((count, count)).astype(np.float32)[j, i]) * (1.0 + 0.10 * clouds[row2, column2] + 0.04 * fine))
    sheet.paint((0.42, 0.33, 0.25), 0.55 * pale_veins[row2, column2])
    stone = np.array([0.085, 0.075, 0.080], np.float32) * (1.0 + 0.25 * clouds + 0.10 * fine)[..., None]
    stone = stone + (np.array([0.50, 0.46, 0.42], np.float32) - stone) * (0.65 * black_veins)[..., None]
    sheet.color = mix(sheet.color, stone, dark[..., None])
    edge = np.minimum(np.where(corner > 0.20, np.minimum(0.5 - du, 0.5 - dv), 9.0), np.abs(corner - 0.20) * 0.707) * metres / count
    gap = 1.0 - level(edge, 0.0008, 0.0030)
    sheet.paint((0.20, 0.17, 0.14), 0.80 * gap)
    worn = level(sheet.noise(seed + 5, 1.1, 2), 0.2, 2.0)
    dust = level(sheet.noise(seed + 6, 0.8, 4), 0.6, 2.6)
    sheet.paint((0.46, 0.42, 0.36), 0.16 * dust)
    sheet.height += -0.0012 * gap + 0.00025 * (random.random((count, count)).astype(np.float32)[j, i] - 0.5) * (1 - dark) + 0.00012 * sheet.noise(seed + 7, 1.2, 4, 30)
    sheet.rough = np.clip(0.10 + 0.015 * fine + 0.14 * worn + 0.22 * dust + 0.40 * gap, 0.06, 0.8).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.5 * gap, 0, 1).astype(np.float32)
    return sheet


def red_carpet(size, seed=4200):
    """A red runner with golden borders that goes on along v. 1.9 m wide, and as high"""
    metres = 1.9
    sheet = Sheet("red_carpet", size, size, metres, (0.40, 0.055, 0.060), 0.95)
    x, y = grid(size)
    side = np.minimum(x, 1 - x) * metres
    gold, dark = np.array((0.62, 0.44, 0.17)), (0.17, 0.02, 0.03)
    sheet.paint(dark, level(0.30 - side, 0.0, 0.004))
    for at, wide in ((0.300, 0.010), (0.265, 0.004), (0.070, 0.004), (0.045, 0.010)):
        sheet.paint(gold, level(wide - np.abs(side - at), 0.0, 0.003))
    # A line of leaves in the border
    t = (y * 10) % 1.0
    wave = 0.168 + 0.045 * np.sin(y * 10 * math.pi)
    sheet.paint(gold, level(0.0055 - np.abs(side - wave), 0.0, 0.003))
    for k in (0, 1):
        cy, cs = (t - 0.5), 0.168 + (0.045 if k else -0.045) * -1
        half = ((np.floor(y * 10).astype(int) % 2) == k)
        r = np.hypot((side - cs), cy * metres / 10)
        petals = 0.030 + 0.012 * np.cos(5 * np.arctan2(cy * metres / 10, side - cs))
        sheet.paint(gold * 0.95, level(petals - r, 0.0, 0.003) * half)
        sheet.paint((0.40, 0.055, 0.060), level(0.010 - r, 0.0, 0.003) * half)
    # Small stars in the middle
    u, v = (x * metres - 0.95) / 0.21, y * metres / (metres / 9)
    odd = np.floor(v).astype(int) % 2
    fu, fv = (u + 0.5 * odd + 0.5) % 1.0 - 0.5, v % 1.0 - 0.5
    r, turned = np.hypot(fu, fv), np.arctan2(fv, fu)
    sheet.paint(gold * 0.80, level(0.14 + 0.07 * np.cos(4 * turned) - r, 0.0, 0.02) * level(side - 0.36, 0.0, 0.01))
    pile = sheet.noise(seed, -0.2, 160, 500)
    worn = level(sheet.noise(seed + 1, 1.0, 2) - 4.0 * np.abs(x - 0.5) + 0.9, 0.2, 2.2)
    sheet.tone((1.0 + 0.10 * pile + 0.05 * sheet.noise(seed + 2, 1.0, 3)) * (1 - 0.12 * worn))
    sheet.height += 0.0012 * pile * (1 - 0.6 * worn)
    sheet.open = np.clip(0.86 + 0.08 * pile, 0.5, 1).astype(np.float32)
    return sheet


def painting(rows, columns, seed, palette):
    """A landscape: sky, a moon or sun, mountains one behind the other, water, and trees in front"""
    sky_high, sky_low, far, near, light = (np.array(c, np.float32) for c in palette)
    random = np.random.default_rng(seed)
    y, x = np.mgrid[0:rows, 0:columns].astype(np.float32)
    x, y = x / columns, y / rows
    image = mix(sky_low, sky_high, level(y, 0.35, 1.0)[..., None])
    clouds = level(noise(rows, columns, seed, 1.1, 2, 80, across=3.0) - 1.2 * (y - 0.75), 0.3, 1.8)
    image = mix(image, sky_low * 0.55 + light * 0.45, (0.55 * clouds)[..., None])
    mx, my = random.uniform(0.25, 0.75), random.uniform(0.68, 0.82)
    d = np.hypot((x - mx) * columns / rows, y - my)
    image = mix(image, light, np.clip(level(-d, -0.045, -0.038) + 0.45 * np.exp(-d / 0.10), 0, 1)[..., None])
    horizon = 0.36
    for k in range(4):
        t = k / 3
        ridge = horizon + (0.24 - 0.055 * k) * (0.55 + 0.45 * np.interp(np.linspace(0, 1, columns), np.linspace(0, 1, 9 + 6 * k), random.random(9 + 6 * k))) + 0.012 * noise(4, columns, seed + 20 + k, 0.8, 6)[0]
        land = level(ridge[None, :] - y, 0.0, 0.004)
        color = mix(far, near, t) * (1 + 0.10 * noise(rows, columns, seed + 30 + k, 0.8, 10, 200))[..., None]
        image = mix(image, color, land[..., None])
    water = level(horizon - y, 0.0, 0.004)
    mirror = image[np.clip((2 * horizon * rows - np.arange(rows)).astype(int), 0, rows - 1)]
    mirror = moved(mirror, 5 * noise(rows, columns, seed + 40, 0.7, 6, 90, across=4.0), 0 * x)
    image = mix(image, mirror * 0.72, water[..., None])
    glitter = np.exp(-((x - mx) / 0.05) ** 2) * level(noise(rows, columns, seed + 41, 0.2, 40, 200, across=5.0), 0.2, 1.2) * water
    image = mix(image, light, (0.6 * glitter)[..., None])
    shore = 0.10 + 0.05 * np.interp(np.linspace(0, 1, columns), np.linspace(0, 1, 7), random.random(7)) + 0.10 * np.abs(np.linspace(-1, 1, columns)) ** 2.5
    image = mix(image, near * 0.45, level(shore[None, :] - y, 0.0, 0.006)[..., None])
    for _ in range(9):                                       # Firs
        cx = random.choice((random.uniform(0.0, 0.28), random.uniform(0.74, 1.0)))
        high, foot = random.uniform(0.16, 0.42), 0.12
        t = np.clip((y - foot) / high, 0, 1)
        wide = 0.16 * high * (1 - t) * (0.62 + 0.38 * np.abs(np.sin(t * 21 + cx * 50))) + 0.004
        tree = level(wide - np.abs(x - cx) * columns / rows, 0.0, 0.004) * (y > foot) * (y < foot + high)
        image = mix(image, near * 0.32, tree[..., None])
    strokes = noise(rows, columns, seed + 50, 0.1, 30, 300, across=2.5)
    crackle, _ = cells(rows, columns, 900, seed + 51, bend=3.0, detail=60)
    image = image * (1 + 0.05 * strokes - 0.16 * np.exp(-(crackle / 0.8) ** 2))[..., None]
    return image * np.array([0.92, 0.84, 0.68], np.float32) * (0.62 + 0.38 * level(np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y)), 0.0, 0.16))[..., None]


def paintings(size, folder):
    """Four old landscapes on one page, two and two. Gives one file."""
    from PIL import Image
    half = size // 2
    palettes = [((0.16, 0.22, 0.34), (0.74, 0.50, 0.30), (0.42, 0.36, 0.40), (0.14, 0.14, 0.13), (1.0, 0.84, 0.56)), ((0.07, 0.10, 0.17), (0.26, 0.34, 0.42), (0.20, 0.26, 0.32), (0.06, 0.08, 0.09), (0.86, 0.90, 0.86)),
                ((0.40, 0.44, 0.42), (0.80, 0.72, 0.52), (0.52, 0.50, 0.42), (0.20, 0.18, 0.11), (1.0, 0.94, 0.74)), ((0.24, 0.12, 0.13), (0.70, 0.28, 0.16), (0.36, 0.18, 0.18), (0.10, 0.06, 0.06), (1.0, 0.70, 0.36))]
    page = np.zeros((size, size, 3), np.float32)
    for k, palette in enumerate(palettes):
        page[(k // 2) * half:(k // 2 + 1) * half, (k % 2) * half:(k % 2 + 1) * half] = painting(half, half, 4300 + 60 * k, palette)
    file = Path(folder) / "paintings_Color.jpg"
    Image.fromarray((np.clip(page, 0, 1) * 255).astype(np.uint8)[::-1]).save(file, quality=90)
    return file


# --- The plain -------------------------------------------------------------------------------------------------------------

def rock(size, seed=5000):
    """Weathered stone: layers, cracks, broken faces and lichen. 4 m wide and high, and grey: the material gives it its colour"""
    metres = 4.0
    sheet = Sheet("rock", size, size, metres, (0.56, 0.54, 0.50), 0.92)
    big, middle, fine = sheet.noise(seed, 1.3, 2, 30), sheet.noise(seed + 1, 0.9, 10, 120), sheet.noise(seed + 2, 0.4, 60, 500)
    layers = sheet.noise(seed + 3, 1.0, 3, 90, across=5.0)
    faces, which = cells(size, size, 60, seed + 4, bend=26.0 * size / 1024, detail=9)
    small, _ = cells(size, size, 420, seed + 5, bend=10.0 * size / 1024, detail=20)
    pixel = metres / size
    shade = np.random.default_rng(seed + 6).uniform(-1, 1, int(which.max()) + 1).astype(np.float32)[which.astype(int)]
    crack = np.exp(-(faces * pixel / 0.012) ** 2) * level(sheet.noise(seed + 7, 0.8, 4), -0.6, 0.9)
    thin = np.exp(-(small * pixel / 0.005) ** 2) * level(sheet.noise(seed + 8, 0.8, 5), 0.1, 1.3)
    sheet.height += 0.045 * big + 0.012 * middle + 0.0022 * fine + 0.018 * layers + 0.012 * shade - 0.045 * crack - 0.012 * thin
    sheet.tone(np.clip(1.0 + 0.10 * big + 0.09 * middle + 0.07 * fine + 0.10 * layers + 0.07 * shade, 0.45, 1.6))
    sheet.paint((0.20, 0.18, 0.16), 0.75 * crack + 0.35 * thin)
    sheet.paint((0.42, 0.33, 0.24), 0.40 * level(sheet.noise(seed + 9, 1.1, 3, across=3.0), 0.5, 2.0))
    lichen = level(sheet.noise(seed + 10, 0.5, 14, 160) + 0.7 * sheet.noise(seed + 11, 1.0, 2), 1.3, 1.9)
    sheet.paint((0.68, 0.68, 0.56), 0.55 * lichen)
    moss = level(sheet.noise(seed + 12, 0.7, 8, 120) + 0.8 * sheet.noise(seed + 13, 1.0, 2) - 0.3 * middle, 1.4, 2.2)
    sheet.paint((0.30, 0.33, 0.17), 0.65 * moss)
    sheet.open = np.clip(1.0 - 0.65 * crack - 0.3 * thin + 0.10 * np.clip(middle, -1.5, 1), 0.2, 1).astype(np.float32)
    return sheet


def old_blocks(size, seed=5100):
    """A wall of large pale stones that has stood for ages. 4.8 m wide and high: 6 rows of 4 stones"""
    metres, rows, columns = 4.8, 6, 4
    sheet = Sheet("old_blocks", size, size, metres, (0.60, 0.57, 0.49), 0.93)
    x, y = grid(size)
    wave = 0.010 * sheet.noise(seed, 1.0, 5, 40)
    row = np.floor((y * metres + wave) / (metres / rows)).astype(int) % rows
    a = x * columns + 0.5 * (row % 2) + 0.12 * np.sin(row * 2.4)
    column = np.floor(a).astype(int) % columns
    du = np.minimum(a % 1.0, 1 - a % 1.0) * metres / columns
    b = (y * metres + wave) / (metres / rows)
    dv = np.minimum(b % 1.0, 1 - b % 1.0) * metres / rows
    worn = 0.030 + 0.020 * sheet.noise(seed + 1, 0.8, 8, 80)
    edge = np.minimum(du, dv)
    gap = 1.0 - level(edge, 0.004, np.maximum(worn, 0.010))
    random = np.random.default_rng(seed)
    pick = random.random((rows, columns, 3)).astype(np.float32)[row, column]
    big, middle, fine = sheet.noise(seed + 2, 1.2, 3, 40), sheet.noise(seed + 3, 0.8, 16, 160), sheet.noise(seed + 4, 0.3, 60, 500)
    pits = level(sheet.noise(seed + 5, 0.2, 40, 220), 1.5, 2.6)
    broken = level(sheet.noise(seed + 6, 1.0, 5, 90), 1.2, 1.9)
    sheet.height += 0.014 * (pick[..., 0] - 0.5) + 0.006 * big + 0.005 * middle + 0.0014 * fine - 0.030 * gap - 0.010 * pits - 0.018 * broken
    sheet.tone((0.84 + 0.28 * pick[..., 1]) * np.clip(1.0 + 0.09 * big + 0.09 * middle + 0.06 * fine, 0.5, 1.5) * (1 - 0.14 * broken))
    sheet.paint((0.22, 0.20, 0.17), 0.72 * gap + 0.30 * pits)
    runs = level(sheet.noise(seed + 7, 0.9, 3, 120, along=0.20), 0.3, 2.0)
    sheet.paint((0.30, 0.28, 0.23), 0.42 * runs)
    lichen = level(sheet.noise(seed + 8, 0.5, 14, 160) + 0.7 * sheet.noise(seed + 9, 1.0, 2), 1.3, 1.9)
    sheet.paint((0.74, 0.73, 0.62), 0.45 * lichen)
    moss = level(sheet.noise(seed + 10, 0.7, 8, 160) + 0.9 * gap + 0.6 * sheet.noise(seed + 11, 1.0, 2), 1.3, 2.3)
    sheet.paint((0.29, 0.32, 0.16), 0.70 * moss)
    sheet.open = np.clip(1.0 - 0.6 * gap - 0.35 * pits, 0.2, 1).astype(np.float32)
    return sheet


def far_plain(size, seed=5200):
    """Grass, earth and stones as they look from far away. 260 m wide and high"""
    sheet = Sheet("far_plain", size, size, 260.0, (0.46, 0.42, 0.28), 0.96)
    big, middle, fine = sheet.noise(seed, 1.1, 2, 60), sheet.noise(seed + 1, 0.7, 12, 200), sheet.noise(seed + 2, 0.1, 80, 500)
    sheet.tone(np.clip(1.0 + 0.06 * big + 0.08 * middle + 0.08 * fine, 0.5, 1.6))
    sheet.paint((0.34, 0.34, 0.19), 0.45 * level(sheet.noise(seed + 3, 1.0, 3, 90), 0.2, 1.8))
    sheet.paint((0.40, 0.33, 0.24), 0.65 * level(sheet.noise(seed + 4, 0.8, 5, 160), 0.9, 2.0))
    sheet.paint((0.56, 0.52, 0.36), 0.35 * level(sheet.noise(seed + 5, 0.9, 4, 120), 0.5, 1.9))
    sheet.height += 0.35 * middle + 0.10 * fine
    return sheet


def plain_grass(size, seed=5400):
    """Short olive grass that hides nearly all of the earth. 3 m wide and high"""
    metres = 3.0
    sheet = Sheet("plain_grass", size, size, metres, (0.33, 0.30, 0.18), 0.95)
    random = np.random.default_rng(seed)
    sheet.tone(1.0 + 0.12 * sheet.noise(seed + 1, 0.9, 6, 200))
    count = 46000
    u, v = random.random(count), random.random(count)
    turned, long = random.uniform(0, 2 * math.pi, count), random.uniform(0.025, 0.070, count) / metres
    kind = random.random(count)
    tint = np.where(kind[:, None] < 0.55, (0.50, 0.47, 0.27), np.where(kind[:, None] < 0.80, (0.62, 0.56, 0.36), (0.36, 0.38, 0.19)))
    colors = (tint * random.uniform(0.86, 1.20, (count, 1))).astype(np.float32)
    bend = random.normal(0, 0.5, count)
    top = np.zeros((size, size), np.float32)
    for step in np.linspace(0, 1, 36):
        angle = turned + bend * step
        px, py = (u + long * step * np.cos(angle)) * size, (v + long * step * np.sin(angle)) * size
        for dx in (0, 1):
            row, column = np.floor(py).astype(int) % size, (np.floor(px).astype(int) + dx) % size
            sheet.color[row, column] = colors * (0.72 + 0.32 * step)
            np.maximum.at(top, (row, column), np.float32(0.35 + 0.65 * math.sin(step * math.pi)))
    sheet.color = np.stack([gaussian_filter(sheet.color[..., k], 0.7, mode="wrap") for k in range(3)], 2)
    sheet.tone(1.0 + 0.05 * sheet.noise(seed + 2, 0.6, 20, 300))
    sheet.height += 0.0045 * soft(top, 1.4) + 0.004 * sheet.noise(seed + 4, 1.0, 4, 60)
    sheet.open = np.clip(0.66 + 0.45 * soft(top, 1.5), 0.3, 1).astype(np.float32)
    return sheet


def cliff(size, seed=5500):
    """A high wall of rock in layers, with upright cracks and ledges. 46 m wide and high"""
    metres = 46.0
    sheet = Sheet("cliff", size, size, metres, (0.50, 0.47, 0.42), 0.94)
    x, y = grid(size)
    bend = 0.022 * sheet.noise(seed, 1.3, 2, 12) + 0.004 * sheet.noise(seed + 1, 0.8, 8, 80)
    random = np.random.default_rng(seed)
    edges = np.sort(random.random(22))
    lines = (y + bend) % 1.0
    which = np.searchsorted(edges, lines) % len(edges)
    low, high = edges[which - 1], edges[which]
    away = np.minimum((lines - low) % 1.0, (high - lines) % 1.0) * metres
    out, shade = random.uniform(-1, 1, len(edges)).astype(np.float32)[which], random.uniform(-1, 1, len(edges)).astype(np.float32)[which]
    big, middle, fine = sheet.noise(seed + 2, 1.2, 3, 40), sheet.noise(seed + 3, 0.8, 14, 160), sheet.noise(seed + 4, 0.3, 60, 500)
    upright = sheet.noise(seed + 5, 0.9, 8, 160, along=0.22)
    cracks = level(sheet.noise(seed + 6, 0.6, 12, 160, along=0.16), 1.3, 2.4)
    seam = np.exp(-(away / 0.16) ** 2)
    sheet.height += 0.42 * big + 0.16 * middle + 0.035 * fine + 0.30 * out + 0.20 * upright - 0.55 * cracks - 0.22 * seam
    sheet.tone(np.clip(1.0 + 0.09 * shade + 0.06 * big + 0.07 * middle + 0.06 * fine + 0.06 * upright, 0.5, 1.5))
    sheet.paint((0.24, 0.22, 0.20), 0.60 * cracks + 0.40 * seam)
    sheet.paint((0.42, 0.34, 0.26), 0.35 * level(sheet.noise(seed + 7, 1.0, 3, 120, along=0.3), 0.4, 2.0))
    ledge = level((lines - low) % 1.0 * metres, 0.9, 0.0) * level(sheet.noise(seed + 8, 0.8, 5, 90), -0.1, 1.0)
    sheet.paint((0.38, 0.38, 0.22), 0.65 * ledge)                  # Grass grows on the ledges
    sheet.open = np.clip(1.0 - 0.55 * cracks - 0.25 * seam + 0.08 * np.clip(middle, -1.5, 1), 0.2, 1).astype(np.float32)
    return sheet


def patches(size, folder):
    """Four white spots with a ragged, soft edge, two and two. The material gives them their colour. Gives one file."""
    from PIL import Image
    half = size // 2
    y, x = np.mgrid[0:half, 0:half].astype(np.float32) / half * 2 - 1
    page = np.zeros((size, size, 4), np.float32)
    for k in range(4):
        rough = 0.30 * noise(half, half, 5300 + k, 1.0, 2, 30) + 0.12 * noise(half, half, 5310 + k, 0.5, 12, 160)
        fine = noise(half, half, 5320 + k, 0.2, 60, 250)
        far = np.hypot(x, y)
        amount = level(0.62 - far + 0.42 * rough + 0.05 * fine, 0.0, 0.34) * level(-far, -0.96, -0.80)
        shade = np.clip(0.88 + 0.07 * noise(half, half, 5330 + k, 0.6, 8, 200) + 0.05 * fine, 0, 1)
        where = np.s_[(k // 2) * half:(k // 2 + 1) * half, (k % 2) * half:(k % 2 + 1) * half]
        page[where] = np.concatenate([np.repeat(shade[..., None], 3, 2), amount[..., None]], 2)
    file = Path(folder) / "patches_Color.png"
    Image.fromarray((np.clip(page, 0, 1) * 255).astype(np.uint8)[::-1]).save(file)
    return file


PLAIN = dict(signs=signs, paintings=paintings, patches=patches, mirror_dust=mirror_dust)                    # Those that are only a colour


if __name__ == "__main__":
    import time
    from PIL import Image, ImageDraw
    out = Path(__file__).resolve().parent / "out" / "Pictures"
    out.mkdir(parents=True, exist_ok=True)
    import HousePictures
    names = sys.argv[1:] or [name for name, value in list(globals().items()) if callable(value) and getattr(value, "__module__", "") == "__main__" and name not in ("grid", "soft", "veins", "painting", *PLAIN)]
    tiles = []
    for name in names:
        start = time.time()
        sheet = (globals().get(name) or getattr(HousePictures, name))(SIZES.get(name, 1024))
        # Lit from the upper left, so that the height can be judged as well
        normal = sheet.normals()
        light = np.array([-0.55, 0.60, 0.58])
        shine = np.clip(normal @ light, 0, 1) / 0.58
        half = np.array([-0.34, 0.37, 0.86])
        gloss = np.clip(normal @ (half / np.linalg.norm(half)), 0, 1) ** np.clip(2.0 / np.maximum(sheet.rough, 0.08) ** 4, 1, 4000) * (1 - sheet.rough) ** 2 * 0.6
        lit = np.clip(sheet.color * (shine * sheet.open)[..., None] + gloss[..., None], 0, 1)
        pictures = [Image.fromarray((np.clip(values, 0, 1) * 255).astype(np.uint8)[::-1]).resize((512, 512), Image.LANCZOS) for values in (sheet.color, lit)]
        crop = Image.fromarray((lit[:512, :512] * 255).astype(np.uint8)[::-1])
        row = Image.new("RGB", (512 * 3 + 16, 536), (30, 30, 30))
        for i, picture in enumerate((*pictures, crop)):
            row.paste(picture, (i * 520, 24))
        ImageDraw.Draw(row).text((4, 6), f"{name}   {sheet.metres} m   {time.time() - start:.1f} s   whole, lit, and a part at full size", fill=(255, 255, 255))
        tiles.append(row)
    page = Image.new("RGB", (tiles[0].width, sum(tile.height for tile in tiles)))
    y = 0
    for tile in tiles:
        page.paste(tile, (0, y))
        y += tile.height
    page.save(out / "overview.jpg", quality=90)
