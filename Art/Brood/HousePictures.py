"""The pictures on the walls, floors and furniture of the house. All are made from formulas, and all repeat without a seam.

Every function gives a Sheet: colour, height in metres, roughness and shade, from which Sheet.save writes three files.
Row 0 of every array is at the bottom, and u runs to the right, v upwards. `python HousePictures.py` writes all of them to
out/House, and `python HousePictures.py Planks` only the planks. See README.md."""

import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt, gaussian_filter
from scipy.spatial import cKDTree


def mix(a, b, t):
    return a + (b - a) * t


def level(x, low, high):
    """0 at low, 1 at high, soft in between"""
    t = np.clip((x - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def rgb(*color):
    return np.array(color, np.float32) / 255.0


def noise(rows, columns, seed, slope=1.0, low=1.0, high=1e9, along=1.0, across=1.0):
    """Random hills that repeat at the edges, with a mean of 0 and a spread of 1. slope: how much weaker small hills
    are than large ones. low, high: how many hills fit into the picture. along, across: above 1, the hills are longer in v, or in u."""
    random = np.random.default_rng(seed)
    fy = np.fft.fftfreq(rows, 1.0 / rows)[:, None] * along
    fx = np.fft.rfftfreq(columns, 1.0 / columns)[None, :] * across
    f = np.sqrt(fx * fx + fy * fy)
    f[0, 0] = 1.0
    weight = f ** -(slope + 1.0) * level(f, low * 0.5, low) * (1.0 - level(f, high, high * 2.0))
    weight[0, 0] = 0.0
    spectrum = np.fft.rfft2(random.standard_normal((rows, columns), np.float32)) * weight
    hills = np.fft.irfft2(spectrum, (rows, columns)).astype(np.float32)
    return (hills - hills.mean()) / (hills.std() + 1e-9)


def moved(picture, dx, dy):
    """The picture, read a little farther on at every place: dx and dy in pixels. Bends straight things."""
    rows, columns = picture.shape[:2]
    y, x = np.mgrid[0:rows, 0:columns].astype(np.float32)
    x, y = x + dx, y + dy
    x0, y0 = np.floor(x).astype(np.int32), np.floor(y).astype(np.int32)
    fx, fy = x - x0, y - y0
    if picture.ndim == 3:
        fx, fy = fx[..., None], fy[..., None]
    a, b, c, d = (picture[(y0 + j) % rows, (x0 + i) % columns] for j in (0, 1) for i in (0, 1))
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def cells(rows, columns, count, seed, bend=0.0, detail=8.0):
    """A web of irregular cells: the distance to the nearest border in pixels, and the number of the cell.
    bend: how crooked the borders are, in pixels"""
    random = np.random.default_rng(seed)
    points = random.random((count, 2)) * (rows, columns)
    all_points = np.concatenate([points + (i * rows, j * columns) for i in (-1, 0, 1) for j in (-1, 0, 1)])
    y, x = np.mgrid[0:rows, 0:columns].astype(np.float32)
    if bend:
        x = x + bend * noise(rows, columns, seed + 1, 1.2, detail * 0.25)
        y = y + bend * noise(rows, columns, seed + 2, 1.2, detail * 0.25)
    tree = cKDTree(all_points)
    distance, nearest = tree.query(np.stack([y.ravel(), x.ravel()], 1), k=2, workers=-1)
    a, b = all_points[nearest[:, 0]], all_points[nearest[:, 1]]
    border = (distance[:, 1] ** 2 - distance[:, 0] ** 2) / (2.0 * np.linalg.norm(a - b, axis=1) + 1e-6)
    return border.reshape(rows, columns).astype(np.float32), (nearest[:, 0] % count).reshape(rows, columns)


def spread_points(count, seed, least):
    """Random points in the unit square that keep a distance from each other, over the edges too"""
    random = np.random.default_rng(seed)
    points = []
    for _ in range(count * 400):
        p = random.random(2)
        if all(np.hypot(*((p - q + 0.5) % 1.0 - 0.5)) > least for q in points):
            points.append(p)
            if len(points) == count:
                break
    return np.array(points)


class Sheet:
    def __init__(self, name, rows, columns, metres, color=(0.5, 0.5, 0.5), rough=0.8):
        """metres: how wide the picture is in the world"""
        self.name, self.rows, self.columns, self.metres = name, rows, columns, metres
        self.color = np.empty((rows, columns, 3), np.float32)
        self.color[:] = color
        self.height = np.zeros((rows, columns), np.float32)
        self.rough = np.full((rows, columns), rough, np.float32)
        self.open = np.ones((rows, columns), np.float32)
        self.metal = np.zeros((rows, columns), np.float32)          # Times that of the material

    def noise(self, seed, *how, **more):
        return noise(self.rows, self.columns, seed, *how, **more)

    def paint(self, color, amount):
        amount = np.asarray(amount, np.float32)[..., None] if np.ndim(amount) else np.float32(amount)
        self.color += (np.asarray(color, np.float32) - self.color) * amount

    def tone(self, factor):
        self.color *= np.asarray(factor, np.float32)[..., None]

    def stains(self, seed, amount, color, runs=1.0, most=2.2):
        """Where water dried: a little darker inside, with a dark line around it. runs: above 1, it ran down the wall"""
        wet = self.noise(seed, 0.75, 2, 160, along=runs) + 0.35 * self.noise(seed + 1, 0.0, 24, 200, along=runs * 0.5 + 0.5)
        inside = level(wet, 1.15, 1.45)
        line = np.exp(-((wet - 1.25) / 0.13) ** 2)
        old = level(wet, 1.7, most + 0.6)
        dark = np.clip(0.35 * inside + 0.42 * line + 0.35 * old, 0, 1) * amount
        self.color *= mix(np.ones(3, np.float32), np.asarray(color, np.float32), dark[..., None])
        return dark

    def patch(self, u, v, size):
        """The pixels around a place (0 to 1), and how far they are from it in metres"""
        r = int(size / self.metres * self.columns) + 2
        row, column = v * self.rows, u * self.columns
        rows, columns = np.arange(int(row) - r, int(row) + r + 1), np.arange(int(column) - r, int(column) + r + 1)
        scale = self.metres / self.columns
        x, y = np.meshgrid((columns + 0.5 - column) * scale, (rows + 0.5 - row) * scale)
        return np.ix_(rows % self.rows, columns % self.columns), x.astype(np.float32), y.astype(np.float32)

    def stamp(self, where, color, amount, height=None, rough=None):
        amount = amount.astype(np.float32)
        self.color[where] += (np.asarray(color, np.float32) - self.color[where]) * amount[..., None]
        if height is not None:
            self.height[where] += (height - self.height[where]) * amount
        if rough is not None:
            self.rough[where] += (rough - self.rough[where]) * amount

    def normals(self, strength=1.0):
        pixel = self.metres / self.columns
        dx = (np.roll(self.height, -1, 1) - np.roll(self.height, 1, 1)) / (2.0 * pixel) * strength
        dy = (np.roll(self.height, -1, 0) - np.roll(self.height, 1, 0)) / (2.0 * pixel) * strength
        length = np.sqrt(dx * dx + dy * dy + 1.0)
        return np.stack([-dx / length, -dy / length, 1.0 / length], 2)

    def save(self, folder, strength=1.0, small=2, quality=90, normal_small=1):
        """small: the surface picture has fewer pixels, because nobody sees the difference. Returns the three files."""
        files = []
        normal = self.normals(strength) * 0.5 + 0.5
        surface = np.stack([self.open, self.rough, self.metal], 2)
        for kind, values, less in (("Color", self.color, 1), ("Normal", normal, normal_small), ("Surface", surface, small)):
            image = Image.fromarray((np.clip(values, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)[::-1])
            if less > 1:
                image = image.resize((self.columns // less, self.rows // less), Image.BOX)
            files.append(Path(folder) / f"{self.name}_{kind}.jpg")
            image.save(files[-1], quality=quality if kind == "Color" else 88 if kind == "Normal" else 82, subsampling=0 if kind == "Normal" else 2)
        return files


# --- Wallpaper -------------------------------------------------------------------------------------------------------

def flower(sheet, u, v, radius, petals, turn, warm, random, dark, middle, bright):
    """A flower with round petals that lie over each other, as printed wallpaper has them"""
    where, x, y = sheet.patch(u, v, radius * 1.25)
    x, y = x / radius, y / radius
    wobble = 0.03 * np.sin(9.0 * x + 4.0 * turn) + 0.03 * np.sin(8.0 * y + turn)
    x, y = x + wobble, y - wobble
    for ring, (far, long, wide) in enumerate(((0.60, 0.42, 0.40), (0.33, 0.27, 0.25))):
        count = petals if ring == 0 else max(petals - 1, 4)
        for k in range(count):
            angle = turn + (k + 0.5 * ring) * 2.0 * math.pi / count + random.uniform(-0.12, 0.12)
            size = random.uniform(0.88, 1.10)
            c, s = math.cos(angle), math.sin(angle)
            along, side = (x * c + y * s) / size, (-x * s + y * c) / size
            notch = 0.10 * np.exp(-(side / 0.07) ** 2) * (along > far)
            inside = 1.0 - np.sqrt(((along - far) / long) ** 2 + (side / (wide * (0.75 + 0.35 * np.clip(along / (far + long), 0, 1)))) ** 2) - notch
            cover = level(inside, -0.02, 0.05)
            # Dark towards the middle of the flower, bright at the rim, with fine lines along the petal
            lines = 0.5 + 0.5 * np.sin(side * 58.0 + 2.0 * np.sin(along * 9.0))
            light = np.clip(0.25 + 1.0 * np.clip(along / (far + long), 0, 1) ** 1.3 - 0.35 * lines * (1.0 - inside), 0.0, 1.0)
            light = light * level(inside, 0.0, 0.16)
            color = mix(mix(dark, middle, np.clip(light * 2.0, 0, 1)[..., None]), bright, np.clip(light * 2.0 - 1.0, 0, 1)[..., None])
            sheet.stamp(where, color * warm, cover, height=0.00012 + 0.00008 * ring, rough=0.62)
    r = np.hypot(x, y)
    sheet.stamp(where, dark * 0.8, level(-r, -0.17, -0.14), height=0.0003)
    for k in range(9):
        a, d = k * 2.4, 0.03 + 0.011 * k
        dot = level(-np.hypot(x - d * math.cos(a), y - d * math.sin(a)), -0.032, -0.018)
        sheet.stamp(where, bright, dot)


def leaf(sheet, u, v, length, wide, angle, color, vein, strength=1.0):
    where, x, y = sheet.patch(u, v, length * 0.62)
    c, s = math.cos(angle), math.sin(angle)
    along, side = (x * c + y * s) / length + 0.5, (-x * s + y * c) / length
    side = side - 0.12 * np.sin(along * math.pi)
    half = wide * np.maximum(np.sin(np.clip(along, 0, 1) * math.pi), 0) ** 0.8 * (1.15 - 0.6 * along)
    cover = level(half - np.abs(side), -0.01, 0.02) * ((along > 0) & (along < 1))
    middle = level(-np.abs(side), -0.022, -0.006) * 0.8
    sheet.stamp(where, mix(np.asarray(color), np.asarray(vein), middle[..., None]), cover * strength, height=0.0001, rough=0.7)


def flower_paper(size, seed=3):
    """Deep blue with orange flowers, old and a little dirty. 1.5 m wide and high"""
    sheet = Sheet("Flower_Paper", size, size, 1.5, rgb(31, 34, 90), 0.86)
    random = np.random.default_rng(seed)
    tone = 0.10 * sheet.noise(seed, 1.0, 8) + 0.10 * sheet.noise(seed + 1, 0.0, 200, 700)
    sheet.tone(1.0 + tone)
    dark, middle, bright = rgb(112, 36, 14), rgb(222, 98, 36), rgb(255, 176, 98)
    blue, light_blue = rgb(48, 54, 132), rgb(74, 82, 172)
    for _ in range(1500):            # A thicket of small leaves behind the flowers
        u, v = random.random(2)
        leaf(sheet, u, v, random.uniform(0.016, 0.042), random.uniform(0.16, 0.26), random.uniform(0, 6.28), mix(blue, light_blue, random.random() ** 1.5), rgb(30, 32, 90), 0.85)
    places = spread_points(64, seed + 5, 0.093)
    order = random.permutation(len(places))
    sizes = np.where(np.arange(len(places)) < 20, 0.066, np.where(np.arange(len(places)) < 42, 0.049, 0.035)) * random.uniform(0.92, 1.1, len(places))
    for number, place in enumerate(places[order]):
        u, v = place
        r, turn = sizes[number], random.uniform(0, 6.28)
        for k in range(random.integers(5, 9)):          # Loose leaves and petals around it
            angle = turn + k * 6.28 / 7 + random.uniform(-0.3, 0.3)
            far = r * random.uniform(1.15, 1.75)
            warm = random.random() < 0.62
            tint = mix(rgb(150, 58, 24), rgb(226, 112, 48), random.random()) if warm else mix(blue, light_blue, random.uniform(0.6, 1.0)) * 1.1
            leaf(sheet, u + far * math.cos(angle) / 1.5, v + far * math.sin(angle) / 1.5, r * random.uniform(0.42, 0.85), random.uniform(0.17, 0.26),
                 angle + random.uniform(-0.7, 0.7), tint, tint * 0.55)
    for number, place in enumerate(places[order]):
        flower(sheet, *place, sizes[number], int(random.integers(5, 8)), random.uniform(0, 6.28), random.uniform(0.86, 1.06), random, dark, middle, bright)

    # The print has faded in places, and is rubbed off on what stands out
    rub = level(sheet.noise(seed + 9, 0.35, 30), 1.1, 2.6) * 0.30
    sheet.paint(rgb(58, 54, 88), rub)
    sheet.tone(1.0 - 0.22 * level(sheet.noise(seed + 10, 1.2, 2, along=1.6), 0.4, 2.4))
    stains = sheet.stains(seed + 11, 0.8, (0.52, 0.44, 0.36), runs=1.8)
    # Sheets of half a metre, whose seams stand up a little
    x = np.arange(size) / size * 3.0 % 1.0
    seam = np.exp(-((np.minimum(x, 1.0 - x)) / 0.0035) ** 2)[None, :] * (0.6 + 0.4 * np.clip(sheet.noise(seed + 12, 1.0, 2, along=0.2), -1, 1))
    sheet.color *= (1.0 - 0.45 * seam)[..., None]
    sheet.height += 0.00022 * seam + 0.00016 * sheet.noise(seed + 13, 0.4, 60, 400) + 0.0014 * level(sheet.noise(seed + 14, 1.6, 3, along=0.35), 0.8, 3.0)
    sheet.rough += 0.05 * sheet.noise(seed + 15, 0.6, 10) + 0.08 * stains
    return sheet


def quiet_paper(size, seed=40):
    """Pale stripes and medallions, for the rooms. The material gives it its colour. 1 m wide and high"""
    sheet = Sheet("Quiet_Paper", size, size, 1.0, (0.62, 0.62, 0.62), 0.86)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    stripe = level(np.cos(x * 2 * math.pi * 8), -0.12, 0.12)
    sheet.tone(0.84 + 0.20 * stripe)
    line = np.exp(-((np.abs((x * 8 + 0.25) % 0.5 - 0.25)) / 0.016) ** 2)
    sheet.paint((0.86, 0.80, 0.70), 0.55 * line)
    for column in range(4):
        for row in range(4):
            u, v = (column + 0.5) / 4 + 0.0, (row + (0.25 if column % 2 else 0.75)) / 4
            where, px, py = sheet.patch(u, v, 0.075)
            r, a = np.hypot(px, py) / 0.05, np.arctan2(py, px)
            shape = 0.62 + 0.30 * np.abs(np.cos(a * 2)) ** 1.5 + 0.10 * np.cos(a * 8)
            cover = level(shape - r, -0.02, 0.04)
            light = 0.42 + 0.42 * level(np.sin(r * 22.0 + 2.5 * np.cos(a * 8)), -0.4, 0.5)
            sheet.stamp(where, np.stack([light, light * 0.97, light * 0.92], 2), cover * 0.85, height=0.00015)
            for k in range(4):
                b = k * math.pi / 2
                leaf(sheet, u + 0.062 * math.cos(b), v + 0.062 * math.sin(b), 0.032, 0.2, b, (0.80, 0.78, 0.72), (0.5, 0.48, 0.45))
    sheet.tone(1.0 + 0.05 * sheet.noise(seed, 0.2, 60, 500) + 0.05 * sheet.noise(seed + 1, 1.2, 2))
    sheet.stains(seed + 2, 1.0, (0.60, 0.48, 0.36), runs=1.8)
    seam = np.exp(-((np.minimum(x * 2 % 1.0, 1.0 - x * 2 % 1.0)) / 0.0035) ** 2)
    sheet.tone(1.0 - 0.35 * seam)
    sheet.height += 0.0002 * seam + 0.00014 * sheet.noise(seed + 3, 0.4, 50, 400) + 0.0012 * level(sheet.noise(seed + 4, 1.6, 3), 0.9, 3.0)
    return sheet


def star_paper(size, seed=60):
    """For the child's room: moons and stars that somebody liked once. 1 m wide and high"""
    sheet = Sheet("Star_Paper", size, size, 1.0, rgb(150, 156, 172), 0.88)
    random = np.random.default_rng(seed)
    places = spread_points(46, seed, 0.105)
    for number, (u, v) in enumerate(places):
        where, x, y = sheet.patch(u, v, 0.05)
        turn = random.uniform(-0.5, 0.5)
        if number < 11:             # A moon with a sleeping face
            r = 0.034
            x, y = (x * math.cos(turn) + y * math.sin(turn)) / r, (-x * math.sin(turn) + y * math.cos(turn)) / r
            moon = np.minimum(1.0 - np.hypot(x, y), np.hypot(x - 0.55, y) - 0.78)
            sheet.stamp(where, rgb(226, 178, 92), level(moon, -0.02, 0.05), 0.0001)
            sheet.stamp(where, rgb(120, 84, 40), level(0.05 - np.abs(moon - 0.05), 0.0, 0.03) * 0.7)
            sheet.stamp(where, rgb(70, 48, 40), level(-np.hypot((x + 0.52), (y - 0.18) * 1.6), -0.10, -0.06))
        else:
            r = random.uniform(0.011, 0.024)
            a, d = np.arctan2(y, x) + turn, np.hypot(x, y) / r
            star = 0.72 - 0.0 * a + 0.28 * np.cos(5 * a) * 1.0
            tint = rgb(232, 196, 120) if random.random() < 0.6 else rgb(196, 120, 96)
            sheet.stamp(where, tint, level(star - d, -0.03, 0.06), 0.0001)
    for _ in range(240):
        u, v = random.random(2)
        where, x, y = sheet.patch(u, v, 0.004)
        sheet.stamp(where, rgb(198, 200, 206), level(-np.hypot(x, y), -0.0022, -0.0012))
    sheet.tone(1.0 + 0.05 * sheet.noise(seed + 1, 0.2, 60, 500))
    sheet.stains(seed + 2, 1.0, (0.58, 0.46, 0.36), runs=1.8)
    # Someone measured how tall they were, and scribbled
    for k in range(5):
        cx, cy, r = random.random(), random.uniform(0.1, 0.4), random.uniform(0.02, 0.05)
        t = np.linspace(0, random.uniform(12, 30), 400)
        px = cx + (r * np.cos(t) * (0.6 + 0.4 * np.sin(t * 0.37)) + 0.0018 * t)
        py = cy + r * np.sin(t * 1.07) * (0.7 + 0.3 * np.cos(t * 0.23))
        scribble(sheet, px, py, 0.0011, rgb(70, 30, 34) if k % 2 else rgb(40, 40, 66), 0.75)
    sheet.height += 0.00014 * sheet.noise(seed + 3, 0.4, 50, 400) + 0.0012 * level(sheet.noise(seed + 4, 1.6, 3), 0.9, 3.0)
    return sheet


def scribble(sheet, u, v, width, color, strength):
    """A line through many points (0 to 1, may go over the edge)"""
    half = max(int(width / sheet.metres * sheet.columns * 2), 2)
    steps = int(np.hypot(np.diff(u), np.diff(v)).sum() * sheet.columns * 1.5) + 2
    t = np.linspace(0, len(u) - 1, steps)
    x, y = np.interp(t, np.arange(len(u)), u) * sheet.columns, np.interp(t, np.arange(len(v)), v) * sheet.rows
    cover = np.zeros((sheet.rows, sheet.columns), np.float32)
    for dy in range(-half, half + 1):
        for dx in range(-half, half + 1):
            d = np.hypot(np.floor(x) + dx + 0.5 - x, np.floor(y) + dy + 0.5 - y) * sheet.metres / sheet.columns
            index = (np.floor(y).astype(int) + dy) % sheet.rows, (np.floor(x).astype(int) + dx) % sheet.columns
            np.maximum.at(cover, index, np.clip(1.4 - d / width, 0.0, 1.0).astype(np.float32))
    sheet.paint(color, cover * strength)


# --- Wood ------------------------------------------------------------------------------------------------------------

def grain(rows, columns, seed, across_metre, metres):
    """Wood whose fibres run along v: -1 to 1, the fine lines, and the dark late wood of the year rings"""
    long = rows / columns
    slow = noise(rows, columns, seed, 1.4, 1, 8, along=6.0 / long)
    y, x = np.mgrid[0:rows, 0:columns].astype(np.float32)
    x = x / columns
    rings = (x * round(across_metre * metres) + 0.55 * slow + 0.25 * noise(rows, columns, seed + 1, 1.2, 3, 40, along=9.0 / long)) % 1.0
    late = level(rings, 0.45, 0.93) * (1.0 - level(rings, 0.94, 1.0))
    fibres = noise(rows, columns, seed + 2, 0.15, 60, 900, along=26.0 / long)
    tone = 0.45 * np.clip(noise(rows, columns, seed + 3, 0.9, 4, 200, along=12.0 / long), -2.5, 2.5) + 0.4 * (late * 2 - 1)
    return tone, fibres, late


def dark_wood(size, seed=100):
    """Varnished, for doors, frames, panels and furniture. The grain runs along v. 0.75 m wide, 1.5 m high"""
    sheet = Sheet("Dark_Wood", size, size // 2, 0.75, rgb(92, 54, 40), 0.42)
    tone, fibres, late = grain(size, size // 2, seed, 26, 0.75)
    sheet.tone(np.clip(1.0 + 0.26 * tone + 0.15 * fibres, 0.3, 2.2))
    sheet.paint(rgb(30, 15, 16), 0.66 * late * level(fibres, -1.4, 0.8))
    pores = level(sheet.noise(seed + 5, 0.0, 200, 900, along=16.0), 1.5, 2.6)
    sheet.paint(rgb(16, 9, 10), 0.6 * pores)
    worn = level(sheet.noise(seed + 6, 1.0, 3), 0.9, 2.6)         # Where hands and shoes took the varnish off
    sheet.paint(rgb(132, 84, 58), 0.30 * worn * (0.6 + 0.4 * np.clip(fibres, -1, 1)))
    dust = level(sheet.noise(seed + 7, 0.8, 5), 0.6, 2.4)
    sheet.paint(rgb(96, 84, 84), 0.10 * dust)
    random = np.random.default_rng(seed + 8)
    for _ in range(46):                                             # Scratches
        u, v, a, length = *random.random(2), random.uniform(-0.6, 0.6) + math.pi / 2 * (random.random() < 0.7), random.uniform(0.02, 0.16)
        t = np.linspace(0, 1, 12)
        scribble(sheet, u + t * length * math.cos(a) / 0.75, v + t * length * math.sin(a) / 1.5 + 0.004 * np.sin(t * 5 + a), 0.0005, rgb(142, 96, 70), random.uniform(0.15, 0.5))
    sheet.height += -0.00010 * pores + 0.00004 * fibres - 0.00010 * late + 0.00016 * sheet.noise(seed + 9, 1.0, 6, 60, along=3.0)
    sheet.rough = np.clip(0.40 + 0.05 * fibres + 0.24 * worn + 0.20 * dust + 0.16 * pores, 0.25, 0.9).astype(np.float32)
    return sheet


def pale_wood(size, seed=140):
    """Paint on wood that chips off, white here. The material gives it its colour. 0.75 m wide, 0.75 m high"""
    sheet = Sheet("Painted_Wood", size, size, 0.75, (0.80, 0.78, 0.74), 0.58)
    tone, fibres, late = grain(size, size, seed, 26, 0.75)
    sheet.tone(1.0 + 0.03 * tone + 0.03 * fibres)
    dirt = level(sheet.noise(seed + 4, 0.8, 3), 0.2, 2.6)
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.62, 0.55, 0.47], np.float32), (0.8 * dirt)[..., None])
    border, number = cells(size, size, 900, seed + 5, bend=7.0, detail=40)
    lost = np.random.default_rng(seed + 6).random(900)[number]
    where = 1.10 - 0.20 * np.clip(sheet.noise(seed + 7, 1.2, 3), -1, 3) - 0.10 * np.clip(sheet.noise(seed + 8, 0.7, 12, 90, along=5.0), -1, 3)
    gone = (lost > where).astype(np.float32)
    soft = gaussian_filter(gone, 0.8, mode="wrap")
    bare = rgb(98, 72, 56) * np.clip(1.0 + 0.25 * tone + 0.16 * fibres, 0.3, 2.0)[..., None]
    sheet.color = mix(sheet.color, bare, soft[..., None])
    rim = np.clip(gaussian_filter(gone, 3.0, mode="wrap") * 2.0, 0, 1) * (1.0 - soft)
    sheet.tone(1.0 - 0.35 * rim * (1 - gone))
    crack = np.exp(-(border / 1.1) ** 2) * level(sheet.noise(seed + 9, 1.0, 4), -0.3, 1.2) * (1 - gone)
    sheet.tone(1.0 - 0.55 * crack)
    sheet.height += -0.00045 * soft + 0.00020 * rim - 0.00025 * crack + 0.00005 * fibres + 0.00006 * sheet.noise(seed + 10, 0.5, 40, 300)
    sheet.rough = np.clip(0.52 + 0.32 * soft + 0.14 * dirt + 0.03 * fibres, 0.3, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.35 * crack - 0.12 * rim, 0, 1).astype(np.float32)
    return sheet


def planks(size, seed=180):
    """Old floor boards that run along v. 2.1 m wide and high: 15 boards"""
    boards, metres = 15, 2.1
    sheet = Sheet("Planks", size, size, metres, rgb(104, 70, 50), 0.55)
    random = np.random.default_rng(seed)
    tone, fibres, late = grain(size, size, seed, 22, metres)
    y, x = np.mgrid[0:size, 0:size]
    board = x * boards // size
    # Every board is cut from another place of the same wood
    shift, side = random.integers(0, size, boards), random.integers(0, size, boards)
    tone, fibres, late = (values[(y + shift[board]) % size, (x + side[board]) % size] for values in (tone, fibres, late))
    joints = np.stack([random.uniform(0.0, 0.48, boards), random.uniform(0.52, 1.0, boards)], 1) * size
    joints[::3, 1] = joints[::3, 0]
    part = (y > joints[board, 0]).astype(int) + (y > joints[board, 1]) * (joints[board, 1] != joints[board, 0])
    piece = random.uniform(0.72, 1.22, (boards, 3)); piece[:, 2] = piece[:, 0]
    warm = random.uniform(-0.05, 0.05, (boards, 3)); warm[:, 2] = warm[:, 0]
    part = np.minimum(part, 2)
    sheet.tone(np.clip((1.0 + 0.20 * tone + 0.11 * fibres) * piece[board, part], 0.25, 2.0))
    sheet.color *= np.stack([1.0 + warm[board, part], np.ones_like(tone), 1.0 - warm[board, part]], 2).astype(np.float32)
    sheet.paint(rgb(40, 24, 22), 0.45 * late * level(fibres, -1.0, 1.0))

    pixel = metres / size
    in_board = (x + 0.5) * boards / size % 1.0
    to_side = np.minimum(in_board, 1.0 - in_board) * metres / boards
    to_joint = np.minimum.reduce([np.abs((y - joints[board, k] + size / 2) % size - size / 2) for k in (0, 1)]) * pixel
    uneven = 0.0009 * np.clip(sheet.noise(seed + 20, 0.6, 20, 200, along=4.0), -1.5, 2.5)
    edge = np.minimum(to_side - uneven, to_joint)
    gap = 1.0 - level(edge, 0.0012, 0.0026)
    worn = np.exp(-(np.maximum(edge, 0) / 0.006) ** 2) * (1 - gap)
    middle = level(sheet.noise(seed + 21, 1.2, 2, along=0.4), -0.2, 2.0)     # Where people walked
    sheet.paint(rgb(150, 112, 84), 0.30 * middle * level(fibres, -1.0, 1.5))
    sheet.paint(rgb(58, 40, 34), 0.35 * worn)
    sheet.paint(rgb(9, 6, 8), gap)
    for b in range(boards):                                                    # Two nails at each end
        for k in range(2):
            for side_, up in ((0.25, 0.022), (0.75, 0.022), (0.25, -0.022), (0.75, -0.022)):
                where, px, py = sheet.patch((b + side_) / boards, (joints[b, k] * pixel + up) / metres, 0.008)
                d = np.hypot(px, py)
                sheet.stamp(where, rgb(22, 16, 18), level(-d, -0.0042, -0.0026), height=-0.0008)
                sheet.stamp(where, rgb(44, 30, 28), level(-d, -0.0078, -0.004) * 0.5)
    for _ in range(90):
        u, v, a, length = *random.random(2), random.normal(math.pi / 2, 0.5), random.uniform(0.03, 0.30)
        t = np.linspace(0, 1, 14)
        scribble(sheet, u + t * length * math.cos(a) / metres, v + t * length * math.sin(a) / metres + 0.002 * np.sin(t * 6 + a), 0.0008, rgb(150, 118, 92), random.uniform(0.1, 0.4))
    dirt = level(sheet.noise(seed + 22, 0.9, 4), 0.3, 2.4)
    sheet.paint(rgb(54, 42, 42), 0.42 * dirt)
    sheet.height += -0.0045 * gap - 0.0012 * worn + 0.00009 * fibres - 0.00022 * late + 0.0004 * np.clip(tone, -1, 1)
    # Old boards are a little hollow
    sheet.height += 0.0010 * (np.abs(in_board - 0.5) * 2.0) ** 2
    sheet.rough = np.clip(0.60 + 0.05 * fibres - 0.12 * middle + 0.22 * dirt + 0.30 * gap, 0.3, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.85 * gap - 0.30 * worn, 0, 1).astype(np.float32)
    return sheet


# --- Carpets ---------------------------------------------------------------------------------------------------------

def carpet(size, seed=220):
    """A runner with a border at both sides, that goes on along v. 1.7 m wide and high. It is made of knots."""
    metres, knots = 1.7, 640
    small = Sheet("Runner", knots, knots, metres, rgb(26, 24, 72), 0.95)
    random = np.random.default_rng(seed)
    y, x = np.mgrid[0:knots, 0:knots].astype(np.float32) / knots
    ground, plum, orange, rust, sand = rgb(24, 23, 70), rgb(52, 26, 72), rgb(214, 100, 40), rgb(140, 50, 26), rgb(240, 160, 90)

    def medallion(u, v, r, petals, turn=0.0, rings=(1.0, 0.64, 0.34)):
        """Rings of single petals around each other"""
        where, px, py = small.patch(u, v, r * 1.15)
        d, a = np.hypot(px, py) / r, np.arctan2(py, px) + turn
        small.stamp(where, ground, (d < 1.10).astype(np.float32))
        for number, ring in enumerate(rings):
            count = max(int(petals * (1.0 - 0.28 * number)), 5)
            across = np.abs((a + 0.4 * number) * count / (2 * math.pi) % 1.0 - 0.5) * 2.0       # 0 in the middle of a petal, 1 between two
            edge = ring * (1.0 - 0.20 * across ** 2.2)
            inner = rings[number + 1] * 0.92 if number + 1 < len(rings) else 0.0
            petal = (d < edge) & (d > inner) & (across < 0.52 + 0.42 * (1.0 - (d / ring - 0.6) ** 2) - 0.10 * (r < 0.05))
            small.stamp(where, (orange, sand, rust)[number % 3], petal.astype(np.float32))
            vein = petal & (across < 0.12) & (d > ring * 0.70) & (r > 0.06)
            small.stamp(where, (rust, rust, sand)[number % 3], vein.astype(np.float32))
        small.stamp(where, sand if len(rings) > 2 else rust, (d < 0.12).astype(np.float32))

    def sprig(u, v, length, angle, color):
        leaf(small, u, v, length, 0.24, angle, color, np.asarray(color) * 0.6)

    # The middle: large medallions, smaller ones between them, and a thicket of leaves and small flowers
    for _ in range(700):
        u, v = random.uniform(0.17, 0.83), random.random()
        sprig(u, v, random.uniform(0.022, 0.05), random.uniform(0, 6.28), mix(plum, rgb(70, 44, 120), random.random()))
    for _ in range(420):
        u, v = random.uniform(0.17, 0.83), random.random()
        sprig(u, v, random.uniform(0.02, 0.045), random.uniform(0, 6.28), mix(rust, orange, random.random()))
    for u, v in spread_points(150, seed + 9, 0.055):
        if 0.185 < u < 0.815:
            r = random.uniform(0.018, 0.032)
            for k in range(3):
                b = random.uniform(0, 6.28)
                sprig(u + (r + 0.012) * math.cos(b) / metres, v + (r + 0.012) * math.sin(b) / metres, 0.034, b, mix(rust, orange, random.random()))
            medallion(u, v, r, 5, random.uniform(0, 6.28), rings=(1.0, 0.45))
    for row in range(3):
        v = (row + 0.5) / 3
        for side in (-1, 1):
            medallion(0.5 + side * 0.230, v, 0.088, 10)
            medallion(0.5 + side * 0.145, v + 1 / 6, 0.070, 9, 0.4)
            medallion(0.5 + side * 0.285, v + 1 / 6, 0.050, 7)
        for k in range(16):
            a = k * math.pi / 8
            sprig(0.5 + 0.106 * math.cos(a), v + 0.106 * math.sin(a), 0.052, a, orange if k % 2 else sand)
        medallion(0.5, v, 0.148, 16, rings=(1.0, 0.70, 0.42, 0.22))
        medallion(0.5, v + 1 / 6, 0.092, 11, 0.2)
    # The border: lines, and a band with small flowers and leaves between them
    for mirrored in (False, True):
        across = 1.0 - x if mirrored else x
        for low, high, color in ((0.0, 0.016, plum), (0.016, 0.024, orange), (0.024, 0.032, ground), (0.032, 0.036, sand), (0.036, 0.122, plum), (0.122, 0.126, sand),
                                 (0.126, 0.136, ground), (0.136, 0.146, orange), (0.146, 0.156, ground)):
            small.paint(color, ((across >= low) & (across < high)).astype(np.float32))
        for k in range(8):
            u, v = 0.079, (k + 0.5) / 8
            for s in (-1, 1):
                sprig(1 - u if mirrored else u, v + s * 0.045, 0.05, math.pi / 2 + s * 0.5, orange)
                sprig((1 - u if mirrored else u) + s * 0.024, v + 0.0625, 0.034, s * 0.6, sand)
                sprig((1 - u if mirrored else u) + s * 0.030, v + 0.030, 0.03, s * 1.2, rust)
            medallion(1 - u if mirrored else u, v, 0.050, 8, rings=(1.0, 0.5))

    # Knots: every one has a colour of its own, and stands up in the middle
    wool = small.color * (1.0 + 0.10 * noise(knots, knots, seed + 1, -0.8)[..., None] + 0.05 * noise(knots, knots, seed + 2, 1.0, 3)[..., None])
    sheet = Sheet("Runner", size, size, metres, rough=0.96)
    ys, xs = np.mgrid[0:size, 0:size].astype(np.float32)
    bend = 0.9 * noise(size, size, seed + 3, 1.0, 20, 400)
    kx, ky = xs / size * knots + bend * 0.35, ys / size * knots + bend * 0.25
    sheet.color = wool[np.floor(ky).astype(int) % knots, np.floor(kx).astype(int) % knots].astype(np.float32)
    dome = np.clip(1.0 - ((kx % 1.0 - 0.5) ** 2 + (ky % 1.0 - 0.5) ** 2) * 2.4, 0, 1)
    tufts = sheet.noise(seed + 4, 0.0, 300, 900)
    sheet.tone(0.62 + 0.46 * dome + 0.06 * tufts)
    worn = level(sheet.noise(seed + 5, 1.2, 2, along=0.5), 0.4, 2.4) * level(0.42 - np.abs(xs / size - 0.5), 0.0, 0.25)
    threads = 0.5 + 0.5 * np.sin(ys / size * knots * math.pi * 2)
    sheet.paint(rgb(96, 74, 74), 0.42 * worn * (0.6 + 0.4 * threads))
    dirt = level(sheet.noise(seed + 6, 1.0, 3), 0.5, 2.4)
    sheet.color *= (1.0 - 0.38 * dirt)[..., None]
    sheet.height = (0.0008 * dome * (1 - 0.6 * worn) + 0.0003 * tufts * (1 - worn) + 0.0030 * noise(size, size, seed + 7, 1.6, 2, 30)).astype(np.float32)
    sheet.open = np.clip(0.74 + 0.30 * dome, 0, 1).astype(np.float32)
    return sheet


# --- Plaster ---------------------------------------------------------------------------------------------------------

def ceiling(size, seed=260):
    """White once. Paint on plaster that cracks and comes off in flakes. 2.6 m wide and high"""
    metres = 2.6
    sheet = Sheet("Ceiling", size, size, metres, rgb(158, 144, 134), 0.92)
    grains = sheet.noise(seed, 0.1, 160, 520)                      # Dabbed on with a brush
    swirl = sheet.noise(seed + 1, 0.8, 30, 200)
    sheet.tone(1.0 + 0.07 * grains + 0.05 * swirl + 0.05 * sheet.noise(seed + 2, 1.0, 2))
    pixel = metres / size
    web, _ = cells(size, size, 13, seed + 3, bend=34.0, detail=24)
    fine, _ = cells(size, size, 120, seed + 4, bend=12.0, detail=60)
    where = level(sheet.noise(seed + 5, 1.2, 2), -0.6, 1.0)
    crack = np.exp(-(web * pixel / (0.0009 + 0.0022 * where)) ** 2) * level(where, 0.05, 0.5)
    hair = np.exp(-(fine * pixel / 0.0011) ** 2) * level(sheet.noise(seed + 6, 1.1, 3), 0.1, 1.4) * 0.8

    # Flakes: small pieces near the cracks are gone. What is left at their edge bends down.
    border, number = cells(size, size, 5200, seed + 7, bend=5.0, detail=120)
    random = np.random.default_rng(seed + 8).random(5200)[number]
    near = np.exp(-(web * pixel / (0.020 + 0.070 * level(sheet.noise(seed + 9, 1.1, 3), 0.0, 1.8))) ** 2) * level(where, 0.25, 0.8)
    gone = (random < near * 1.05 + 0.10 * level(sheet.noise(seed + 10, 1.0, 4), 1.4, 2.2)).astype(np.float32)
    deep = gaussian_filter(gone, 0.9, mode="wrap")
    wide = gaussian_filter(gone, 5.0, mode="wrap")
    rim = np.clip(wide * 2.2, 0, 1) * (1.0 - deep)
    under = rgb(88, 74, 72) * np.clip(1.0 + 0.14 * sheet.noise(seed + 11, 0.4, 40, 400) + 0.12 * swirl, 0.4, 1.6)[..., None]
    sheet.color = mix(sheet.color, under, (0.92 * deep)[..., None]).astype(np.float32)
    # Thin shadows where the paint stands off, and light edges
    shadow = np.clip(np.roll(deep, 3, 0) - deep, 0, 1) + np.clip(np.roll(deep, -3, 0) - deep, 0, 1)
    sheet.paint(rgb(204, 190, 176), 0.55 * np.clip(rim * (1 - shadow), 0, 1))
    sheet.tone(1.0 - 0.45 * np.clip(gaussian_filter(gone, 2.0, mode="wrap") * (deep > 0.5) * 0 + shadow, 0, 1))
    sheet.paint(rgb(16, 11, 16), np.clip(crack + 0.62 * hair * (1 - deep), 0, 1))
    # Water came through once
    sheet.stains(seed + 12, 0.85, (0.62, 0.50, 0.38))
    sheet.height += (0.00050 * grains + 0.0005 * swirl) * (1 - 0.7 * deep) - 0.0026 * deep + 0.0016 * rim - 0.0050 * crack - 0.0012 * hair
    sheet.rough = np.clip(0.90 + 0.04 * grains, 0.6, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.8 * crack - 0.35 * hair - 0.20 * deep, 0, 1).astype(np.float32)
    return sheet


def plaster(size, seed=300):
    """What is behind the wallpaper, and on plain walls: old plaster with stains and trowel marks. 1.5 m wide and high"""
    metres = 1.5
    sheet = Sheet("Plaster", size, size, metres, rgb(150, 134, 120), 0.93)
    sheet.tone(1.0 + 0.08 * sheet.noise(seed, 0.7, 6, 200) + 0.05 * sheet.noise(seed + 1, 0.0, 150, 500))
    sheet.tone(1.0 - 0.24 * level(sheet.noise(seed + 8, 1.0, 2), 0.0, 2.2))
    sheet.stains(seed + 2, 1.0, (0.60, 0.48, 0.38), runs=1.4)
    web, _ = cells(size, size, 26, seed + 3, bend=16.0, detail=30)
    crack = np.exp(-(web * metres / size / 0.0011) ** 2) * level(sheet.noise(seed + 4, 1.1, 2), -0.2, 1.4)
    sheet.paint(rgb(28, 20, 22), 0.85 * crack)
    holes = level(sheet.noise(seed + 5, 0.4, 60, 240), 2.6, 3.2)
    sheet.paint(rgb(60, 46, 42), 0.7 * holes)
    sheet.height += 0.0009 * sheet.noise(seed + 6, 1.0, 5, 60) + 0.00022 * sheet.noise(seed + 7, 0.2, 100, 500) - 0.0024 * crack - 0.0014 * holes
    sheet.open = np.clip(1.0 - 0.5 * crack - 0.4 * holes, 0, 1).astype(np.float32)
    return sheet


def paper(size, seed=330):
    """The back of torn wallpaper, and loose paper: pale, fibrous, with rests of glue. 0.5 m wide and high"""
    sheet = Sheet("Paper", size, size, 0.5, rgb(202, 178, 150), 0.95)
    sheet.tone(1.0 + 0.10 * sheet.noise(seed, 0.8, 4) + 0.06 * sheet.noise(seed + 1, 0.2, 60, 300))
    glue = level(sheet.noise(seed + 2, 0.9, 6, along=0.5), 0.4, 1.6)
    sheet.paint(rgb(146, 112, 84), 0.5 * glue)
    sheet.height += 0.00035 * sheet.noise(seed + 3, 0.7, 10, 200) + 0.0003 * glue
    return sheet


# Where the pieces are in Torn.png: left, bottom, width, height
TORN = dict(
    patches=[(k / 8, 0.5, 1 / 8, 0.5) for k in range(4)],                    # Where paper came off a wall
    strips=[(k / 8, 0.5, 1 / 8, 0.5) for k in range(4, 8)],                  # The paper itself. It hangs from its upper edge
    scraps=[(k / 8, j / 4, 1 / 8, 1 / 4) for j in range(2) for k in range(4)],
    shreds=[(4 / 8, 0.0, 1 / 8, 0.5), (5 / 8, 0.0, 1 / 8, 0.5)],             # Old paint on a door frame
    holes=[(6 / 8, 0.0, 2 / 8, 0.5)])                                        # The plaster fell off, and the laths show


def ragged(random, count, corners):
    """A line of numbers that goes up and down with sharp corners. corners: pairs of (how many, how much)"""
    total = np.zeros(count)
    for number, much in corners:
        at = np.sort(random.random(number))
        at[0], at[-1] = 0.0, 1.0
        total += np.interp(np.linspace(0, 1, count), at, random.uniform(-1, 1, number)) * much
    return total


def around(random, count, corners):
    """The same for an outline: its end meets its beginning"""
    line = ragged(random, count, corners)
    return line - np.linspace(line[0], line[-1], count)


def torn(folder, seed=700):
    """Everything that is torn or has flaked off, cut out along its edges. See TORN."""
    cell, fine = 256, 2                                      # Drawn twice as large, for smooth edges
    pixels = np.zeros((4 * cell, 8 * cell, 4), np.float32)

    def shrink(values):
        rows, columns = values.shape[0] // fine, values.shape[1] // fine
        return values.reshape(rows, fine, columns, fine, *values.shape[2:]).mean((1, 3))

    def put(column, row, color, alpha):
        """column, row: the lower left cell. Colour also goes on beyond the edges, so that no pale lines show there"""
        color, alpha = np.clip(color, 0, 1), np.clip(alpha, 0, 1)
        where = pixels[row * cell:row * cell + alpha.shape[0] // fine, column * cell:column * cell + alpha.shape[1] // fine]
        where[..., 3] = shrink(alpha)
        where[..., :3] = shrink(color)

    def grid(rows, columns):
        return np.mgrid[0:rows, 0:columns].astype(np.float32) + 0.5

    def old_paper(rows, columns, number, along=5.0):
        """The pale back of wallpaper"""
        fibre = noise(rows, columns, number, 0.3, 8, 120, along=along)
        cloud = noise(rows, columns, number + 1, 1.2, 1)
        color = np.empty((rows, columns, 3), np.float32)
        color[:] = rgb(178, 148, 116)
        color *= (1.0 + 0.07 * fibre + 0.08 * cloud)[..., None]
        glue = level(noise(rows, columns, number + 2, 0.8, 3, along=0.5), 0.5, 1.7)
        return mix(color, rgb(112, 80, 58), (0.55 * glue)[..., None])

    def side(random, rows, much=1.0):
        return ragged(random, rows, ((6, 0.09 * much), (15, 0.05 * much), (38, 0.022 * much), (90, 0.009 * much)))

    # Dark places, with the torn edge of the paper around them
    rows, columns = 2 * cell * fine, cell * fine
    y, x = grid(rows, columns)
    for k in range(4):
        random = np.random.default_rng(seed + k)
        v = (np.arange(rows) + 0.5) / rows
        body = np.clip(np.minimum((v - 0.02) / random.uniform(0.10, 0.30), (0.98 - v) / random.uniform(0.06, 0.16)), 0, 1) ** 0.6
        lean = 0.10 * np.sin(v * random.uniform(2, 5) + k)
        left, right = 0.5 + lean - body * (0.36 + side(random, rows)), 0.5 + lean + body * (0.36 + side(random, rows))
        inside = (x / columns > left[:, None]) & (x / columns < right[:, None]) & (body[:, None] > 0) & (x > 6) & (x < columns - 6)
        deep = distance_transform_edt(inside)
        rim = 5.0 + 4.5 * noise(rows, columns, seed + 20 + k, 0.4, 6, 60) + 5.0 * np.clip(noise(rows, columns, seed + 30 + k, 0.8, 3, 20), 0, 3)
        plaster = np.empty((rows, columns, 3), np.float32)
        plaster[:] = rgb(66, 50, 58)
        plaster *= (1.0 + 0.16 * noise(rows, columns, seed + 40 + k, 0.8, 3) + 0.10 * noise(rows, columns, seed + 50 + k, 0.2, 12, 160, along=4.0))[..., None]
        rest = level(noise(rows, columns, seed + 60 + k, 0.5, 5, 60, along=2.5), 1.25, 1.5)          # Paper that is still there
        plaster = mix(plaster, old_paper(rows, columns, seed + 70 + k) * 0.62, (0.8 * rest)[..., None])
        plaster *= (0.40 + 0.60 * level(deep, 0, 46))[..., None]
        edge = 1.0 - level(deep, rim, rim + 2.0)
        color = mix(plaster, old_paper(rows, columns, seed + 80 + k) * 1.10, edge[..., None])
        put(k, 2, color, inside.astype(np.float32))

        # A strip: it is narrow where it still hangs on the wall, and torn into tongues below
        random = np.random.default_rng(seed + 100 + k)
        body = 0.38 * np.clip((1.0 - v) / random.uniform(0.20, 0.36), 0, 1) ** 0.55 + 0.02
        lean = 0.07 * np.sin(v * random.uniform(2, 6) + 2 * k) * (1 - v)
        left, right = 0.5 + lean - body - side(random, rows, 0.9) * np.minimum(body * 3, 1), 0.5 + lean + body + side(random, rows, 0.9) * np.minimum(body * 3, 1)
        tongues = random.integers(2, 4)
        at = np.linspace(0, 1, 2 * tongues + 1) + random.uniform(-0.05, 0.05, 2 * tongues + 1)
        lift = np.where(np.arange(2 * tongues + 1) % 2 == 0, random.uniform(0.22, 0.55, 2 * tongues + 1), random.uniform(0.01, 0.22, 2 * tongues + 1))
        lift[0], lift[-1] = random.uniform(0.35, 0.7, 2)
        lift[1 + 2 * random.integers(tongues)] = 0.012
        below = np.interp((np.arange(columns) + 0.5) / columns, at, lift) + ragged(random, columns, ((14, 0.030), (40, 0.012)))
        bent = x + columns * (0.075 * noise(rows, columns, seed + 120 + k, 1.0, 3, 9) + 0.013 * noise(rows, columns, seed + 130 + k, 0.6, 9, 50))
        below = below[np.clip(bent, 0, columns - 1).astype(int)]
        inside = (x / columns > left[:, None]) & (x / columns < right[:, None]) & (y / rows > below) & (x > 6) & (x < columns - 6)
        deep = distance_transform_edt(inside)
        color = old_paper(rows, columns, seed + 110 + k)
        for _ in range(4):                      # Creases
            a, b = random.uniform(0.1, 0.9), random.uniform(-0.25, 0.25)
            line = np.abs(y / rows - a - b * (x / columns - 0.5)) * rows
            color *= (1.0 - 0.22 * np.exp(-(line / 3.0) ** 2) + 0.10 * np.exp(-((line - 5.0) / 4.0) ** 2))[..., None]
        color *= (1.0 + 0.16 * np.exp(-deep / 4.0) - 0.20 * np.exp(-((deep - 16.0) / 14.0) ** 2))[..., None]
        put(4 + k, 2, color, inside.astype(np.float32))

    # Scraps: some lie with their flowers up
    size = cell * fine
    y, x = grid(size, size)
    flowers = Path(folder) / "Flower_Paper_Color.jpg"
    flowers = np.asarray(Image.open(flowers).convert("RGB"), np.float32)[::-1] / 255.0 if flowers.exists() else None
    for k in range(8):
        random = np.random.default_rng(seed + 200 + k)
        turned, number = random.uniform(-0.5, 0.5), 2 * random.integers(4, 7)
        at = 2 * math.pi * (np.arange(number) + random.uniform(-0.38, 0.38, number)) / number
        far = np.where(np.arange(number) % 2 == 0, random.uniform(0.72, 1.0, number), random.uniform(0.34, 0.70, number))
        outline = np.stack([np.cos(at) * far * 0.90, np.sin(at) * far * 0.58], 1) @ np.array([[math.cos(turned), math.sin(turned)], [-math.sin(turned), math.cos(turned)]])
        page = Image.new("L", (size, size), 0)
        ImageDraw.Draw(page).polygon([tuple(p) for p in (outline * 0.5 + 0.5) * size], fill=255)
        bent = [size * (0.020 * noise(size, size, seed + 220 + 2 * k + j, 0.8, 4, 14) + 0.005 * noise(size, size, seed + 240 + 2 * k + j, 0.6, 14, 50)) for j in (0, 1)]
        inside = moved(np.asarray(page, np.float32) / 255.0, *bent) > 0.5
        inside &= (np.minimum(x, size - x) > 5) & (np.minimum(y, size - y) > 5)
        deep = distance_transform_edt(inside)
        color = old_paper(size, size, seed + 210 + k, 1.5)
        if flowers is not None and k in (2, 5):
            row, column = random.integers(0, flowers.shape[0] - 160, 2)
            piece = np.asarray(Image.fromarray((flowers[row:row + 160, column:column + 160] * 255).astype(np.uint8)).resize((size, size), Image.BICUBIC), np.float32) / 255.0
            color = mix(color, piece * 0.9, level(deep, 5, 9)[..., None])
        color *= (1.0 + 0.14 * np.exp(-deep / 4.0) - 0.18 * np.exp(-((deep - 14.0) / 12.0) ** 2))[..., None]
        put(k % 4, k // 4, color, inside.astype(np.float32))

    # Shreds of old paint, with the shadow that they throw on the frame
    y, x = grid(rows, columns)
    for k in range(2):
        random = np.random.default_rng(seed + 300 + k)
        inside = np.zeros((rows, columns), bool)
        for i in range(9):
            middle, foot, high, wide = random.uniform(0.26, 0.74), 0.03 + 0.62 * (i + random.random()) / 9, random.uniform(0.16, 0.36), random.uniform(0.07, 0.17)
            t = np.clip((v - foot) / high, 0, 1)
            half = wide * np.minimum(t / 0.55, (1 - t) / 0.45) ** 0.8 * ((v > foot) & (v < foot + high))
            across = middle + 0.06 * np.sin(4 * t + random.uniform(0, 6))
            inside |= (x / columns > (across - half)[:, None]) & (x / columns < (across + half)[:, None])
        bent = [columns * (0.050 * noise(rows, columns, seed + 320 + 2 * k + j, 0.8, 5, 18, along=1.6) + 0.011 * noise(rows, columns, seed + 330 + 2 * k + j, 0.6, 18, 60)) for j in (0, 1)]
        inside = moved(inside.astype(np.float32), *bent) > 0.5
        inside &= (np.minimum(x, columns - x) > 14) & (np.minimum(y, rows - y) > 14)
        deep = distance_transform_edt(inside)
        shadow = np.roll(gaussian_filter(inside.astype(np.float32), 7.0), (-14, 9), (0, 1))
        color = old_paper(rows, columns, seed + 310 + k, 7.0) * (1.0 + 0.10 * np.exp(-deep / 3.0) - 0.16 * np.exp(-((deep - 12.0) / 9.0) ** 2))[..., None]
        put(4 + k, 0, mix(np.zeros(3, np.float32) + rgb(12, 8, 14), color, inside.astype(np.float32)[..., None]), np.maximum(inside, 0.75 * shadow))

    # A hole in the plaster
    size = 2 * cell * fine
    y, x = grid(size, size)
    random = np.random.default_rng(seed + 400)
    a, r = np.arctan2(y - size / 2, x - size / 2), np.hypot((y - size / 2) / 0.92, x - size / 2) / (size / 2)
    share = (a / (2 * math.pi)) % 1.0
    out = 0.68 + np.interp(share, np.linspace(0, 1, 400), around(random, 400, ((9, 0.13), (22, 0.08), (60, 0.03), (160, 0.012))), period=1.0)
    outer = r < np.minimum(out + 0.075 + 0.045 * noise(size, size, seed + 401, 0.6, 5, 60), 0.97)
    inside = r < out
    deep = distance_transform_edt(inside)
    lath = (y / size * 13.0 + 0.10 * noise(size, size, seed + 402, 1.2, 1, 6)) % 1.0
    wood = np.exp(-((lath - 0.5) / 0.40) ** 8)
    tone = noise(size, size, seed + 403, 0.3, 10, 200, across=9.0)
    color = rgb(18, 13, 18) + (rgb(112, 80, 62) * (1.0 + 0.16 * tone)[..., None] - rgb(18, 13, 18)) * wood[..., None]
    color *= (0.62 + 0.38 * level(lath, 0.2, 0.7))[..., None]
    crumbs = level(noise(size, size, seed + 404, 0.6, 20, 120), 1.5, 1.8) * (1 - wood)
    color = mix(color, rgb(128, 116, 112), (0.7 * crumbs)[..., None])
    color *= (0.30 + 0.70 * level(deep - 26 * (y > size * 0.5), 0, 60))[..., None]
    broken = rgb(150, 136, 130) * (1.0 + 0.14 * noise(size, size, seed + 405, 0.5, 20, 200))[..., None]
    color = mix(broken, color, inside.astype(np.float32)[..., None])
    put(6, 0, color, outer.astype(np.float32))

    # The colour goes on a little beyond the edges
    solid = pixels[..., 3] > 0.02
    nearest = distance_transform_edt(~solid, return_distances=False, return_indices=True)
    pixels[..., :3] = pixels[..., :3][nearest[0], nearest[1]]
    file = Path(folder) / "Torn.png"
    image = (np.clip(pixels, 0, 1) * 255 + 0.5).astype(np.uint8)
    image[..., :3] &= 0xFC                                   # Fewer different colours make the file a third smaller
    Image.fromarray(image[::-1]).save(file, optimize=True)
    return file


# --- Kitchen and bathroom ----------------------------------------------------------------------------------------------

def enamel(size, seed=640):
    """White metal and china that nobody has cleaned for years: grime, chips, and rust that ran down. 0.9 m wide and high"""
    sheet = Sheet("Enamel", size, size, 0.9, rgb(206, 196, 178), 0.20)
    grime = level(sheet.noise(seed, 0.9, 2), -0.3, 2.2)
    streaks = np.clip(sheet.noise(seed + 1, 0.4, 14, 160, along=12.0), 0, 3)
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.62, 0.52, 0.40], np.float32), np.clip(0.75 * grime + 0.16 * streaks, 0, 1)[..., None])
    sheet.color *= (1.0 + 0.02 * sheet.noise(seed + 2, 0.2, 40, 300))[..., None]
    random = np.random.default_rng(seed + 3)
    for u, v in spread_points(11, seed + 4, 0.08):
        radius = 0.003 + 0.024 * random.random() ** 4
        where, x, y = sheet.patch(u, v, 0.16)
        a = np.arctan2(y, x)
        edge = radius * (1.0 + sum(much * np.sin(n * a + random.uniform(0, 6)) for n, much in ((1, 0.16), (2, 0.18), (4, 0.09), (7, 0.07), (11, 0.05))))
        r = np.hypot(x, y)
        run = np.exp(-(x / (radius * 0.55)) ** 2) * np.where(y < 0, np.exp(y / random.uniform(0.02, 0.07)), 0.0)
        halo = np.exp(-np.clip(r - edge, 0, 1) / (radius * 0.9))
        sheet.stamp(where, rgb(126, 62, 30), np.clip(0.55 * halo + 0.60 * run, 0, 1), rough=0.6)
        sheet.stamp(where, rgb(38, 24, 24), 1.0 - level(r, edge * 0.86, edge), height=-0.0008, rough=0.75)
    hair = cells(size, size, 60, seed + 5, bend=9.0, detail=30)[0]
    sheet.tone(1.0 - 0.30 * np.exp(-(hair / 0.7) ** 2) * level(sheet.noise(seed + 6, 1.0, 3), 0.3, 1.5))
    sheet.rough = np.clip(sheet.rough + 0.26 * grime + 0.05 * streaks, 0.15, 1.0).astype(np.float32)
    return sheet


def tiles(size, seed=360):
    """Small white wall tiles in a running bond, some of them cracked. 0.9 m wide and high: 6 x 12"""
    columns, rows, metres = 6, 12, 0.9
    sheet = Sheet("Wall_Tiles", size, size, metres, rgb(196, 188, 172), 0.16)
    random = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    row = (y * rows).astype(int)
    u = (x * columns + 0.5 * (row % 2)) % columns
    column = u.astype(int)
    du, dv = u % 1.0, y * rows % 1.0
    edge = np.minimum(np.minimum(du, 1 - du) * metres / columns, np.minimum(dv, 1 - dv) * metres / rows)
    joint = 1.0 - level(edge, 0.0014, 0.0026)
    sheet.tone(random.uniform(0.90, 1.05, (rows, columns))[row, column] + 0.02 * sheet.noise(seed, 0.6, 20))
    web, _ = cells(size, size, 60, seed + 1, bend=5.0, detail=40)
    broken = random.random((rows, columns))[row, column] > 0.86
    crack = np.exp(-(web * metres / size / 0.0006) ** 2) * broken
    lost = random.random((rows, columns))[row, column] > 0.985
    sheet.paint(rgb(104, 92, 84), lost.astype(np.float32))
    sheet.paint(rgb(58, 46, 40), 0.9 * joint)
    sheet.paint(rgb(50, 38, 34), 0.85 * crack)
    dirt = level(sheet.noise(seed + 2, 0.7, 3, along=1.6), 0.4, 2.8)
    near = np.exp(-(edge / 0.008) ** 2)
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.60, 0.50, 0.36], np.float32), np.clip(0.75 * dirt + 0.45 * near * (0.4 + dirt), 0, 1)[..., None])
    tilt = random.uniform(-1, 1, (2, rows, columns))[:, row, column]
    sheet.height += -0.0016 * joint - 0.0006 * np.exp(-(edge / 0.0022) ** 2) - 0.003 * lost + 0.0005 * (tilt[0] * (du - 0.5) + tilt[1] * (dv - 0.5)) - 0.0006 * crack
    sheet.rough = np.clip(0.16 + 0.70 * joint + 0.34 * dirt + 0.7 * lost + 0.04 * sheet.noise(seed + 3, 0.6, 8), 0.1, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.45 * joint, 0, 1).astype(np.float32)
    return sheet


def checkers(size, seed=390):
    """Kitchen floor: worn squares, pale and dark. 1.2 m wide and high: 4 x 4"""
    count, metres = 4, 1.2
    sheet = Sheet("Floor_Tiles", size, size, metres, rgb(158, 146, 124), 0.42)
    random = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size * count
    row, column = y.astype(int), x.astype(int)
    dark = (row + column) % 2
    marble = level(sheet.noise(seed, 0.9, 8, 200), 0.6, 2.2)
    sheet.paint(rgb(44, 34, 44), dark.astype(np.float32))
    sheet.paint(rgb(110, 96, 88), 0.35 * marble)
    sheet.tone(random.uniform(0.86, 1.08, (count, count))[row, column] + 0.04 * sheet.noise(seed + 1, 0.6, 20))
    edge = np.minimum(np.minimum(x % 1, 1 - x % 1), np.minimum(y % 1, 1 - y % 1)) * metres / count
    web, number = cells(size, size, 1400, seed + 2, bend=5.0, detail=120)
    chip = (np.random.default_rng(seed + 3).random(1400)[number] > 0.80) & (edge < 0.007)
    joint = np.maximum(1.0 - level(edge, 0.0006, 0.0016), chip)
    sheet.paint(rgb(26, 20, 20), 0.92 * joint)
    dirt = level(sheet.noise(seed + 4, 0.7, 3), 0.0, 2.6)
    sheet.paint(rgb(62, 50, 42), 0.62 * dirt)
    sheet.height += -0.0012 * joint + 0.0004 * sheet.noise(seed + 5, 1.2, 3, 40)
    sheet.rough = np.clip(0.36 + 0.36 * dirt + 0.45 * joint + 0.05 * sheet.noise(seed + 6, 0.5, 12), 0.2, 1.0).astype(np.float32)
    sheet.open = np.clip(1.0 - 0.4 * joint, 0, 1).astype(np.float32)
    return sheet


# --- Cloth -----------------------------------------------------------------------------------------------------------

def cloth(size, seed=420):
    """Woven cloth with small creases and stains. The material gives it its colour. 0.6 m wide and high"""
    metres, threads = 0.6, 300
    sheet = Sheet("Cloth", size, size, metres, (0.74, 0.72, 0.69), 0.93)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size * threads
    over = (np.floor(x) + np.floor(y)) % 2
    weave = np.where(over > 0, np.sin(np.pi * (x % 1.0)), np.sin(np.pi * (y % 1.0)))
    uneven = 0.5 * sheet.noise(seed, 0.2, 100, 500, along=8.0) + 0.5 * sheet.noise(seed + 1, 0.2, 100, 500, across=8.0)
    sheet.tone(0.80 + 0.24 * weave + 0.05 * uneven + 0.05 * sheet.noise(seed + 2, 1.0, 3))
    stains = level(sheet.noise(seed + 3, 1.4, 2), 0.7, 2.2)
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.66, 0.54, 0.40], np.float32), (0.8 * stains)[..., None])
    crease = 1.0 - np.abs(sheet.noise(seed + 4, 1.3, 3, 24))
    sheet.height += 0.00020 * weave + 0.0017 * np.clip(crease, -1, 1) + 0.0002 * uneven
    sheet.open = np.clip(0.80 + 0.24 * weave, 0, 1).astype(np.float32)
    return sheet


# --- Outside ---------------------------------------------------------------------------------------------------------

def siding(size, seed=450):
    """Paint on the boards outside: weathered, with the grain along u. White here: the material gives it its colour. 1.2 m"""
    sheet = Sheet("Siding", size, size, 1.2, (0.86, 0.86, 0.86), 0.62)
    tone, fibres, late = (values.T for values in grain(size, size, seed, 20, 1.2))
    sheet.tone(1.0 + 0.05 * tone + 0.05 * fibres)
    streaks = level(sheet.noise(seed + 1, 0.8, 4, across=4.0), 0.0, 2.6)
    sheet.tone(1.0 - 0.18 * streaks)
    border, number = cells(size, size, 1500, seed + 2, bend=6.0, detail=60)
    lost = np.random.default_rng(seed + 3).random(1500)[number]
    where = 1.08 - 0.16 * np.clip(sheet.noise(seed + 4, 1.2, 3), -1, 3) - 0.08 * np.clip(sheet.noise(seed + 5, 0.7, 12, 90, across=5.0), -1, 3)
    gone = gaussian_filter((lost > where).astype(np.float32), 0.7, mode="wrap")
    sheet.color = mix(sheet.color, np.array([0.60, 0.54, 0.52], np.float32) * np.clip(1.0 + 0.2 * tone + 0.15 * fibres, 0.3, 2.0)[..., None], gone[..., None]).astype(np.float32)
    sheet.height += -0.0004 * gone + 0.00012 * fibres - 0.0002 * late
    sheet.rough = np.clip(0.52 + 0.30 * gone + 0.18 * streaks, 0.3, 1.0).astype(np.float32)
    return sheet


def shingles(size, seed=480):
    """The roof: rows of split shingles, 8 rows in 1.6 m. White here. Rows run along u, and v goes up the roof."""
    rows, columns, metres = 8, 11, 1.6
    sheet = Sheet("Shingles", size, size, metres, (0.78, 0.78, 0.80), 0.85)
    random = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    tone, fibres, late = grain(size, size, seed, 20, metres)
    row = (y * rows).astype(int)
    cuts = np.sort((np.arange(columns)[None, :] + random.uniform(-0.28, 0.28, (rows, columns))) / columns, 1) % 1.0
    cuts = np.sort(cuts, 1)
    number = (x[..., None] > cuts[row]).sum(-1) % columns
    side = np.abs((x[..., None] - cuts[row] + 0.5) % 1.0 - 0.5).min(-1) * metres
    low = random.uniform(-0.010, 0.012, (rows, columns))[row, number]
    up = (y * rows % 1.0) * metres / rows
    gap = 1.0 - level(side, 0.002, 0.005)
    lip = 1.0 - level(up + low, 0.004, 0.012)
    sheet.tone(random.uniform(0.66, 1.12, (rows, columns))[row, number] * np.clip(1.0 + 0.12 * tone + 0.10 * fibres, 0.4, 1.6))
    sheet.paint((0.12, 0.10, 0.13), np.clip(0.85 * gap + 0.65 * lip, 0, 1))
    moss = level(sheet.noise(seed + 1, 1.0, 4), 0.8, 2.2)
    sheet.color *= mix(np.ones(3, np.float32), np.array([0.62, 0.64, 0.50], np.float32), (0.45 * moss)[..., None])
    sheet.height += 0.012 * (1.0 - up / (metres / rows)) * (1 - lip) - 0.006 * gap + random.uniform(-0.002, 0.002, (rows, columns))[row, number] + 0.0004 * fibres
    sheet.open = np.clip(1.0 - 0.5 * gap - 0.4 * lip, 0, 1).astype(np.float32)
    return sheet


def bricks(size, seed=510):
    """Chimney, fireplace and foundation. 0.96 m wide, 0.96 m high: 4 x 12"""
    columns, rows, metres = 4, 12, 0.96
    sheet = Sheet("Bricks", size, size, metres, rgb(128, 74, 58), 0.90)
    random = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    wobble = 0.0022 * sheet.noise(seed, 1.0, 10, 120)
    x, y = x + wobble, y + 0.7 * np.roll(wobble, 311, 0)
    row = (np.floor(y * rows).astype(int)) % rows
    u = (x * columns + 0.5 * (row % 2)) % columns
    column = u.astype(int) % columns
    edge = np.minimum(np.minimum(u % 1, 1 - u % 1) * metres / columns, np.minimum(y * rows % 1, 1 - y * rows % 1) * metres / rows)
    edge += 0.0014 * sheet.noise(seed + 1, 0.6, 30, 200)
    joint = 1.0 - level(edge, 0.0045, 0.0075)
    sheet.tone(random.uniform(0.66, 1.18, (rows, columns))[row, column] * (1.0 + 0.10 * sheet.noise(seed + 2, 0.5, 30, 400)))
    sheet.paint(rgb(112, 100, 92) , 0.92 * joint)
    soot = level(sheet.noise(seed + 3, 1.1, 2), -0.2, 2.2)
    sheet.tone(1.0 - 0.45 * soot)
    holes = level(sheet.noise(seed + 4, 0.3, 80, 400), 1.9, 2.8) * (1 - joint)
    sheet.tone(1.0 - 0.4 * holes)
    sheet.height += -0.0060 * joint - 0.0012 * holes + 0.0005 * sheet.noise(seed + 5, 0.6, 30, 400) + random.uniform(-0.0012, 0.0012, (rows, columns))[row, column]
    sheet.open = np.clip(1.0 - 0.55 * joint - 0.3 * holes, 0, 1).astype(np.float32)
    return sheet


# --- Things that are drawn once ----------------------------------------------------------------------------------------

def person(size, seed, tall=1.0, woman=False, scratched=False):
    """Head and shoulders of somebody on an old photograph: brightness and how much it covers, both 0 to 1. Row 0 is at the top"""
    random = np.random.default_rng(seed)
    x, y = np.meshgrid((np.arange(size) + 0.5) / size - 0.5, 1.0 - (np.arange(size) + 0.5) / size)
    x, y = (x / tall).astype(np.float32), y.astype(np.float32)
    light, cover = np.zeros_like(x), np.zeros_like(x)

    def put(value, shape, soft):
        nonlocal light, cover
        c = level(shape, 0.0, soft)
        light, cover = light * (1 - c) + value * c, np.maximum(cover, c)

    def spot(cx, cy, rx, ry):
        return np.exp(-((x - cx) / rx) ** 2 - ((y - cy) / ry) ** 2)
    middle, jaw = 0.655, random.uniform(0.14, 0.24)
    hair = 0.10 + 0.10 * np.clip(np.sin(x * 120 + 5 * np.sin(y * 17 + seed)), 0, 1) + 0.10 * spot(-0.05, 0.80, 0.06, 0.04)
    if woman:                       # Long hair behind the shoulders
        put(hair, 0.150 - 0.25 * np.maximum(y - 0.70, 0) - np.hypot(x, np.maximum(y - 0.68, 0) * 1.1) - 0.04 * np.maximum(0.6 - y, 0), 0.02)
        cover *= level(y, 0.36, 0.44)
    shoulders = 0.435 - 1.15 * np.abs(x) ** 2.1 - 0.10 * np.abs(x)
    cloth = 0.17 + 0.07 * np.sin(x * 34 + 3 * y) * np.sin(y * 11 + seed) + 0.10 * spot(-0.16, 0.36, 0.10, 0.05)
    put(cloth, np.minimum(shoulders - y, 0.31 + 0.06 * (0.4 - y) - np.abs(x)), 0.02)
    put(0.42 - 1.2 * (x - 0.0), np.minimum(0.054 + 0.10 * np.maximum(0.47 - y, 0) - np.abs(x), 0.56 - y) * (y > 0.40), 0.012)
    if woman:                       # A collar
        put(0.66, 0.030 - np.abs(np.hypot(x * 0.85, y - 0.475) - 0.085) - 2.0 * np.maximum(y - 0.455, 0), 0.012)
    else:                           # Shirt, tie, and the edges of a coat
        put(0.74, np.minimum(0.445 - y, 0.36 * (y - 0.22) - np.abs(x)), 0.012)
        put(0.13, np.minimum(0.425 - y, 0.012 + 0.07 * (0.43 - y) - np.abs(x)), 0.008)
        light = light - 0.10 * np.exp(-((np.abs(x) - 0.42 * (y - 0.20)) / 0.008) ** 2) * (y < 0.44) * cover
    # The head: an egg that is lit from the upper left
    ny = (y - middle) / 0.158
    wide = 0.112 * np.sqrt(np.clip(1.0 - ny ** 2, 0.0, 1.0)) * (1.0 - jaw * np.clip(-ny, 0, 1) ** 1.5)
    nx = x / np.maximum(wide, 1e-3)
    nz = np.sqrt(np.clip(1.0 - np.clip(nx, -1, 1) ** 2 * 0.9 - ny ** 2 * 0.5, 0, 1))
    face = np.clip(0.26 + 0.62 * np.clip(-0.42 * nx + 0.30 * ny + 0.80 * nz, 0, 1), 0, 1)
    for side in (-1, 1):
        put(0.45, 1.0 - np.hypot((x - side * 0.112) / 0.016, (y - 0.655) / 0.030), 0.4)      # Ears
    put(face, np.minimum(wide - np.abs(x), 0.158 - np.abs(y - middle)), 0.008)
    if not scratched:
        for side in (-1, 1):
            light *= 1.0 - 0.42 * spot(side * 0.043, middle + 0.022, 0.032, 0.022)
            light *= 1.0 - 0.88 * spot(side * 0.043, middle + 0.014, 0.019, 0.0095) ** 0.8    # Their eyes are all black
            light *= 1.0 - 0.45 * spot(side * 0.045, middle + 0.048, 0.030, 0.0055)
        light *= 1.0 - 0.32 * spot(0.017, middle - 0.020, 0.010, 0.032)
        light *= 1.0 - 0.45 * spot(0.004, middle - 0.052, 0.018, 0.006)
        light += 0.10 * spot(-0.006, middle - 0.018, 0.007, 0.030)
        light *= 1.0 - 0.62 * spot(0.0, middle - 0.088, 0.030, 0.0052)
        light *= 1.0 - 0.25 * spot(0.0, middle - 0.112, 0.022, 0.008)
    if woman:
        crown = np.minimum(np.maximum(y - 0.735 - 0.55 * (x + 0.02) ** 2 * 10, np.abs(x) - 0.092 + 0.05 * (y - 0.62)), 0.143 - np.hypot(x, np.maximum(y - 0.70, 0) * 1.15))
        put(hair, np.where(y > 0.52, crown, -1), 0.012)
    else:
        put(hair, np.minimum(y - 0.752 - 0.30 * np.abs(x + 0.045) + 0.9 * np.maximum(np.abs(x) - 0.088, 0), 0.124 - np.hypot(x * 0.98, np.maximum(y - 0.700, 0) * 1.02)), 0.010)
    return np.clip(light, 0, 1).astype(np.float32), cover.astype(np.float32)


def bare_tree(u, foot, high, width, height, seed):
    """A tree without leaves: how much it covers. Row 0 is at the top"""
    random = np.random.default_rng(seed)
    image = Image.new("L", (width * 2, height * 2), 0)
    pen = ImageDraw.Draw(image)

    def grow(x, y, angle, length, thick):
        ex, ey = x + math.cos(angle) * length, y - math.sin(angle) * length
        pen.line([(x, y), (ex, ey)], fill=255, width=max(int(thick), 1))
        if length > 0.028 * height * 2:
            for _ in range(random.integers(2, 4)):
                grow(ex, ey, angle + random.normal(0, 0.42), length * random.uniform(0.62, 0.84), thick * 0.62)
    grow(u * width * 2, (1 - foot) * height * 2, math.pi / 2 + random.normal(0, 0.06), high * height * 0.55, 0.030 * height)
    return np.asarray(image.resize((width, height), Image.BOX), np.float32) / 255.0


def photograph(kind, width, height, seed):
    """An old photograph, 0 to 1. Row 0 is at the top here."""
    y, x = np.mgrid[0:height, 0:width].astype(np.float32)
    u, v = x / width, 1.0 - y / height
    random = np.random.default_rng(seed)
    back = 0.40 + 0.18 * np.exp(-((u - 0.5) ** 2 + (v - 0.6) ** 2) * 5.0) + 0.05 * gaussian_filter(random.standard_normal((height, width)).astype(np.float32), 9) * 9
    picture = back

    def put(who, at, low, scale):
        nonlocal picture
        light, cover = who
        n = int(scale * height)
        light, cover = (np.asarray(Image.fromarray(values).resize((n, n), Image.BICUBIC)) for values in (light, cover))
        left, bottom = int(at * width - n / 2), int((1.0 - low) * height)
        for row in range(n):
            r = bottom - n + row
            if 0 <= r < height:
                a, b = max(left, 0), min(left + n, width)
                part = slice(a - left, b - left)
                picture[r, a:b] = picture[r, a:b] * (1 - cover[row, part]) + light[row, part] * cover[row, part]

    if kind == "family":
        for who, at, low, scale in ((person(320, 1), 0.31, 0.17, 0.84), (person(320, 2, woman=True), 0.66, 0.14, 0.80), (person(320, 3), 0.87, -0.02, 0.68),
                                    (person(320, 4, woman=True), 0.14, -0.08, 0.66), (person(320, 5, 1.06), 0.50, -0.17, 0.68)):
            put(who, at, low, scale)
    elif kind == "couple":
        for who, at, low, scale in ((person(320, 6, 0.96), 0.30, 0.03, 0.86), (person(320, 7, 0.94), 0.58, 0.12, 0.90), (person(320, 8, 0.95), 0.84, -0.02, 0.80)):
            put(who, at, low, scale)
    elif kind == "child":
        put(person(320, 9, 1.12, woman=True, scratched=True), 0.5, -0.02, 0.98)
        for _ in range(34):          # Somebody scratched the face out
            a, r = random.uniform(0, 3.14), random.uniform(0.05, 0.13)
            cx, cy = 0.5 + random.normal(0, 0.03), 0.63 + random.normal(0, 0.03)
            d = np.abs((u - cx) * math.sin(a) - (v - cy) * math.cos(a) * height / width) + 9.0 * (np.hypot(u - cx, (v - cy) * height / width) > r)
            picture = np.maximum(picture, 0.95 * np.exp(-(d / 0.0040) ** 2))
    elif kind in ("house", "mother"):
        sky = 0.62 + 0.10 * v + 0.10 * gaussian_filter(random.standard_normal((height, width)).astype(np.float32), 14) * 14
        picture = np.where(v > 0.30, sky, 0.24 + 0.06 * np.sin(u * 60 + v * 160))
        hill = 0.34 + 0.05 * np.sin(u * 5 + 1)
        picture = np.where((v < hill) & (v > 0.27), 0.30, picture)
        if kind == "mother":         # Somebody stands behind the house, and nobody noticed
            for ax, ay, bx, by in ((0.60, 0.52, 0.80, 0.70), (0.80, 0.70, 0.86, 0.30), (0.62, 0.60, 0.52, 0.80), (0.52, 0.80, 0.36, 0.735)):   # Two long arms
                t = np.clip(((u - ax) * (bx - ax) + (v - ay) * (by - ay) * (height / width) ** 2) / ((bx - ax) ** 2 + ((by - ay) * height / width) ** 2), 0, 1)
                d = np.hypot(u - ax - t * (bx - ax), (v - ay - t * (by - ay)) * height / width)
                picture = np.where(d < 0.013, 0.50 - 4.0 * d, picture)
            bend = 0.63 + 0.07 * np.sin((v - 0.45) * 5.0)
            thick = 0.052 - 0.045 * np.clip(v - 0.5, 0, 1)
            picture = np.where((np.abs(u - bend) < thick) & (v > 0.35) & (v < 0.86), 0.58 - 3.2 * np.maximum(u - bend, -0.02) + 0.05 * np.sin(v * 170), picture)
            hx, hy = (u - 0.695) / 0.050, (v - 0.875) / 0.100
            picture = np.where(hx ** 2 * (1.0 - 0.35 * np.clip(-hy, -1, 1) * -1) + hy ** 2 < 1, 0.86 - 0.16 * hx - 0.10 * (hx ** 2 + hy ** 2), picture)
            for side in (-1, 1):
                picture = np.where(((hx - side * 0.44) / 0.27) ** 2 + ((hy - 0.02 - 0.22 * side * (hx - side * 0.44)) / 0.17) ** 2 < 1, 0.03, picture)
        roof = 0.60 + 0.16 - np.abs(u - 0.42) * 0.62
        wall = (np.abs(u - 0.42) < 0.20) & (v > 0.25) & (v < 0.62)
        picture = np.where(wall, 0.52 + 0.05 * np.sin(v * 300), picture)
        picture = np.where((v < roof) & (v > 0.58) & (np.abs(u - 0.42) < 0.25), 0.17, picture)
        for wx in (0.31, 0.42, 0.53):
            for wy in (0.36, 0.51):
                picture = np.where((np.abs(u - wx) < 0.030) & (np.abs(v - wy) < 0.045), 0.10 if (wx, wy) != (0.53, 0.51) else 0.85, picture)
        picture = np.where((np.abs(u - 0.42) < 0.026) & (v > 0.25) & (v < 0.375), 0.07, picture)
        for number, (tx, high) in enumerate(((0.10, 0.62), (0.90, 0.50) if kind == "house" else (0.95, 0.40))):
            picture = mix(picture, 0.13, bare_tree(tx, 0.27, high, width, height, seed * 10 + number))
    elif kind == "sea":
        picture = 0.66 + 0.22 * v + 0.10 * gaussian_filter(random.standard_normal((height, width)).astype(np.float32), (5, 26)) * 20
        picture = np.where(v < 0.42, 0.34 + 0.16 * gaussian_filter(random.standard_normal((height, width)).astype(np.float32), (1.2, 9)) * 9 + 0.2 * np.exp(-((u - 0.6) / 0.07) ** 2), picture)
        ship = (np.abs(u - 0.34) < 0.10 - 0.5 * np.maximum(0.45 - v, 0)) & (v > 0.41) & (v < 0.455)
        picture = np.where(ship, 0.10, picture)
        for mast, top in ((0.30, 0.66), (0.35, 0.74), (0.395, 0.64)):
            picture = np.where((np.abs(u - mast) < 0.0035) & (v > 0.45) & (v < top), 0.12, picture)
            picture = np.where((v > 0.48) & (v < top) & (u > mast) & (u - mast < 0.055 * (top - v) / (top - 0.45)), 0.74, picture)
    elif kind == "flowers":
        picture = 0.22 + 0.10 * v + 0.0 * u
        vase = (np.abs(u - 0.5) < 0.07 + 0.06 * np.sin(np.clip((v - 0.10) / 0.28, 0, 1) * 3.14)) & (v > 0.10) & (v < 0.38)
        picture = np.where(vase, 0.52 - 1.4 * (u - 0.45), picture)
        for _ in range(40):
            cx, cy, r = 0.5 + random.normal(0, 0.14), 0.60 + random.normal(0, 0.11), random.uniform(0.03, 0.065)
            d, a = np.hypot(u - cx, (v - cy) * height / width) / r, np.arctan2(v - cy, u - cx)
            picture = np.where(d < 0.8 + 0.2 * np.cos(a * 5 + cx * 40), 0.35 + 0.5 * d * random.uniform(0.7, 1.1), picture)
    picture = gaussian_filter(picture.astype(np.float32), 1.1)
    edge = np.minimum(np.minimum(u, 1 - u) * width, np.minimum(v, 1 - v) * height)
    picture *= 0.62 + 0.38 * level(edge, 0, 0.16 * min(width, height))
    picture += 0.035 * random.standard_normal(picture.shape)
    spots = gaussian_filter(random.standard_normal((height, width)).astype(np.float32), 5) * 9
    return np.clip(picture + 0.10 * level(spots, 1.0, 2.0), 0, 1)


PHOTOS = {"family": (0.0, 0.5, 0.375, 0.5), "couple": (0.375, 0.5, 0.375, 0.5), "child": (0.75, 0.5, 0.25, 0.375), "house": (0.0, 0.2, 0.4, 0.3),
          "mother": (0.4, 0.2, 0.4, 0.3), "sea": (0.8, 0.2, 0.2, 0.1), "flowers": (0.75, 0.875, 0.125, 0.125)}


def drawing(number, size):
    """What a child has drawn with crayons, 5 different ones"""
    random = np.random.default_rng(900 + number)
    big = size * 3
    image = Image.new("RGB", (big, big), (226, 214, 190))
    pen = ImageDraw.Draw(image)
    red, blue, black, orange, green, pale = (176, 44, 36), (44, 60, 140), (34, 26, 32), (216, 118, 40), (62, 96, 56), (222, 164, 110)

    def line(points, color, width=0.012):
        points = np.asarray(points, float)
        t = np.linspace(0, len(points) - 1, max(int(np.hypot(*np.diff(points, axis=0).T).sum() * 40), 2))
        path = np.stack([np.interp(t, np.arange(len(points)), points[:, k]) for k in (0, 1)], 1)
        path += np.cumsum(random.normal(0, 0.0016, path.shape), 0) * 0.6 + random.normal(0, 0.0016, path.shape)
        pen.line([(x * big, (1 - y) * big) for x, y in path], fill=color, width=max(int(width * big), 2), joint="curve")

    def round_(x, y, r, color, ry=None, fill=False, width=0.012):
        t = np.linspace(0, 6.6, 22)
        line(np.stack([x + r * np.cos(t), y + (ry or r) * np.sin(t)], 1), color, width)
        if fill:                    # Scribbled
            k = np.linspace(-1, 1, 24)
            line(np.stack([x + r * np.sqrt(1 - k * k) * np.where(np.arange(24) % 2, 1, -1), y + (ry or r) * k], 1), color, width)

    def person_(x, y, tall, color):
        round_(x, y + tall * 0.84, tall * 0.13, color)
        line([(x, y + tall * 0.70), (x, y + tall * 0.34)], color)
        line([(x - tall * 0.2, y + tall * 0.50), (x, y + tall * 0.62), (x + tall * 0.2, y + tall * 0.50)], color)
        line([(x - tall * 0.13, y), (x, y + tall * 0.34), (x + tall * 0.13, y)], color)

    def mother(x, y, tall):
        line([(x, y + tall * 0.36), (x + 0.05, y + tall * 0.55), (x - 0.02, y + tall * 0.72), (x + 0.02, y + tall * 0.84)], pale, 0.05)
        round_(x, y + tall * 0.34, tall * 0.15, pale, tall * 0.13, True, 0.02)
        round_(x + 0.02, y + tall * 0.90, tall * 0.085, orange, tall * 0.11, True, 0.018)
        for s in (-1, 1):
            round_(x + 0.02 + s * tall * 0.036, y + tall * 0.90, tall * 0.020, black, tall * 0.030, True, 0.016)
            for k in range(3):
                line([(x + s * tall * 0.10, y + tall * (0.42 - 0.07 * k)), (x + s * tall * (0.26 + 0.05 * k), y + tall * (0.62 - 0.12 * k)), (x + s * tall * (0.30 + 0.07 * k), y)], orange, 0.014)

    def house(x, y, w):
        line([(x, y), (x, y + w), (x + w, y + w), (x + w, y), (x, y)], blue)
        line([(x - 0.03, y + w), (x + w / 2, y + 1.6 * w), (x + w + 0.03, y + w)], red)
        line([(x + 0.4 * w, y), (x + 0.4 * w, y + 0.45 * w), (x + 0.62 * w, y + 0.45 * w), (x + 0.62 * w, y)], black)
    grass = [(k / 30, 0.10 + 0.03 * (k % 2)) for k in range(31)]
    if number == 0:
        line(grass, green); house(0.08, 0.12, 0.26); mother(0.66, 0.12, 0.80); round_(0.14, 0.86, 0.07, orange, fill=True)
    elif number == 1:
        line(grass, green)
        for i, (x, tall, color) in enumerate(((0.13, 0.42, blue), (0.30, 0.38, red), (0.45, 0.24, green), (0.58, 0.20, black))):
            person_(x, 0.12, tall, color)
        mother(0.80, 0.12, 0.74)
    elif number == 2:
        round_(0.5, 0.48, 0.30, orange, 0.38, width=0.02)
        round_(0.5, 0.60, 0.11, pale, 0.13, True, 0.02)
        for s in (-1, 1):
            round_(0.5 + 0.045 * s, 0.60, 0.020, black, 0.034, True)
            line([(0.5 + 0.06 * s, 0.44), (0.5 + 0.20 * s, 0.38), (0.5 + 0.10 * s, 0.26)], pale, 0.025)
        for k in range(5):
            line([(0.5 + 0.30 * math.cos(k * 1.3), 0.48 + 0.38 * math.sin(k * 1.3)), (0.5 + 0.44 * math.cos(k * 1.3 + 0.2), 0.48 + 0.50 * math.sin(k * 1.3 + 0.2))], red)
    elif number == 3:
        for _ in range(9):
            t = np.linspace(0, 22, 90)
            line(np.stack([0.5 + 0.40 * np.sin(t * random.uniform(0.9, 1.3) + random.random() * 6) * random.uniform(0.7, 1), 0.5 + 0.42 * np.sin(t * random.uniform(0.7, 1.1) + random.random() * 6)], 1), black, 0.022)
        for s in (-1, 1):
            round_(0.5 + 0.13 * s, 0.58, 0.055, pale, 0.075, True, 0.024)
    else:
        line([(0.18, 0.06), (0.18, 0.90), (0.62, 0.90), (0.62, 0.06)], black, 0.018)
        for k in range(26):
            line([(0.21, 0.09 + k * 0.031), (0.60, 0.10 + k * 0.031)], black, 0.016)
        round_(0.56, 0.62, 0.075, pale, 0.10, True, 0.02)
        round_(0.545, 0.63, 0.018, black, 0.028, True); round_(0.60, 0.63, 0.018, black, 0.028, True)
        for k in range(4):
            line([(0.60, 0.40 - k * 0.028), (0.70, 0.41 - k * 0.030)], pale, 0.018)
        person_(0.86, 0.06, 0.34, red)
    wax = np.asarray(image.resize((size, size), Image.LANCZOS), np.float32) / 255.0
    paper_ = np.array([226, 214, 190], np.float32) / 255.0
    rough = gaussian_filter(random.standard_normal((size, size)).astype(np.float32), 0.6) * 1.6
    amount = np.clip(np.abs(wax - paper_).sum(-1) * 4, 0, 1) * np.clip(0.86 + 0.34 * rough, 0.35, 1)
    page = mix(np.broadcast_to(paper_, wax.shape), wax, amount[..., None])
    y, x = np.mgrid[0:size, 0:size] / size
    page = page * (0.80 + 0.20 * level(np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y)), 0, 0.10))[..., None]
    fold = np.exp(-((x - 0.5) / 0.006) ** 2) * 0.12
    return np.clip(page - fold[..., None] + 0.01 * rough[..., None], 0, 1)


def clock_face(size):
    """It stopped at ten past three"""
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size * 2 - 1
    y = -y
    r, a = np.hypot(x, y), np.arctan2(x, y)
    face = np.empty((size, size, 3), np.float32)
    face[:] = rgb(206, 186, 146)
    face *= (1.0 - 0.25 * r ** 2 + 0.03 * noise(size, size, 77, 0.8, 3))[..., None]
    ink = rgb(28, 20, 24)

    def put(cover):
        nonlocal face
        face = mix(face, ink, np.clip(cover, 0, 1)[..., None])
    soft = 2.5 / size
    for ring in (0.93, 0.62):
        put(level(-np.abs(r - ring), -0.010 - soft, -0.006))
    for k in range(60):
        d = (a - k * math.pi / 30 + math.pi) % (2 * math.pi) - math.pi
        wide = 0.030 if k % 5 == 0 else 0.007
        put(level(-np.abs(d * r), -wide - soft, -wide) * ((r > (0.66 if k % 5 == 0 else 0.86)) & (r < 0.92)))
    for angle, long, wide in ((math.radians(60), 0.80, 0.022), (math.radians(95), 0.50, 0.034)):
        along, side = x * math.sin(angle) + y * math.cos(angle), x * math.cos(angle) - y * math.sin(angle)
        put(level(-np.abs(side), -wide * (1.15 - along / long) - soft, -wide * (1.15 - along / long) * 0.7) * ((along > -0.12) & (along < long)))
    put(level(-r, -0.06 - soft, -0.05))
    return face


def photographs(size, folder):
    """All of them on one page. PHOTOS says where: left, bottom, width, height"""
    page = np.full((size, size), 0.5, np.float32)
    for number, (kind, (left, bottom, wide, high)) in enumerate(PHOTOS.items()):
        w, h = int(wide * size), int(high * size)
        top = size - int(bottom * size) - h
        page[top:top + h, int(left * size):int(left * size) + w] = photograph(kind, w, h, 700 + number)
    dark, bright = rgb(30, 20, 22), rgb(236, 206, 164)
    image = mix(dark, bright, page[..., None] ** 1.1)
    side = size // 5
    for number in range(5):          # In the lowest row: what a child has drawn
        image[size - side:, number * side:(number + 1) * side] = drawing(number, side)
    top = size - int(0.5 * size)
    image[top:top + side, 4 * side:5 * side] = clock_face(side)
    file = Path(folder) / "Photographs_Color.jpg"
    Image.fromarray((np.clip(image, 0, 1) * 255).astype(np.uint8)).save(file, quality=90)
    return file


def cracked_glass(size, folder, seed=560):
    """Cracks that spread from where something hit the glass of a picture. White lines on nothing, 2 x 2 different ones"""
    image = Image.new("L", (size * 2, size * 2), 0)
    random = np.random.default_rng(seed)
    half = size
    for quarter in range(4):
        ox, oy = (quarter % 2) * half, (quarter // 2) * half
        tile = Image.new("L", (half, half), 0)
        pen = ImageDraw.Draw(tile)
        cx, cy = random.uniform(0.3, 0.7, 2) * half
        count = random.integers(9, 14)
        rays = (np.arange(count) + random.uniform(-0.36, 0.36, count)) * 2 * math.pi / count
        paths = []
        for a in rays:
            p, path = np.array([cx, cy]), [(cx, cy)]
            for _ in range(34):
                a += random.normal(0, 0.07)
                p = p + np.array([math.cos(a), math.sin(a)]) * half * 0.032
                path.append(tuple(p))
            pen.line(path, fill=235, width=max(half // 260, 1) + int(random.random() < 0.4))
            paths.append(path)
        for ring in (2, 4, 7):                                   # Short cracks between the rays
            for first, second in zip(paths, paths[1:] + paths[:1]):
                if random.random() < 0.62 - 0.05 * ring:
                    pen.line([first[ring], second[ring + random.integers(0, 2)]], fill=190, width=max(half // 340, 1))
        image.paste(tile, (ox, oy))
    lines = np.asarray(image.resize((size, size), Image.BOX), np.float32) / 255.0
    alpha = np.clip(lines * 1.5, 0, 1)
    pixels = np.zeros((size, size, 4), np.uint8)
    pixels[..., :3] = 255
    pixels[..., 3] = (alpha * 255).astype(np.uint8)
    file = Path(folder) / "Cracked_Glass.png"
    Image.fromarray(pixels).save(file, optimize=True)
    return file


def shade(folder):
    """Dark at the bottom (v = 0), and nothing at the top: lies over corners and under furniture, because the light of
    the sky, which is the same everywhere, does not know about them"""
    size = 64
    t = (np.arange(size) + 0.5) / size
    alpha = (1.0 - t) ** 2.2
    alpha[-2:] = 0.0
    pixels = np.zeros((size, 8, 4), np.uint8)
    pixels[..., 3] = (np.clip(alpha, 0, 1) * 255 + 0.5).astype(np.uint8)[::-1, None]
    file = Path(folder) / "Shade.png"
    Image.fromarray(pixels).save(file)
    return file


def light(folder):
    """White, with the amount in alpha. Left half: a glow around its middle. Right half: a beam, which is strong at the bottom
    (v = 0), and fades to its sides and its upper end"""
    size = 128
    y, x = (np.mgrid[0:size, 0:size] + 0.5) / size
    glow = np.clip(1.0 - np.hypot(x - 0.5, y - 0.5) * 2.0, 0, 1) ** 1.8
    dust = 0.92 + 0.07 * noise(size, size, 650, 0.8, 4, along=3.0)
    beam = (1.0 - y) ** 0.8 * np.clip(np.sin(np.pi * x), 0, 1) ** 0.8 * np.clip(y / 0.05, 0, 1) * dust
    pixels = np.empty((size, 2 * size, 4), np.uint8)
    pixels[..., :3] = 255
    pixels[..., 3] = (np.clip(np.concatenate([glow, beam], 1), 0, 1) * 255 + 0.5).astype(np.uint8)[::-1]
    file = Path(folder) / "Light.png"
    Image.fromarray(pixels).save(file, optimize=True)
    return file


def dirt(size, folder, seed=600):
    """Grime on window panes: thicker at the edges, wiped in the middle, with runs of old rain. White, with its amount in alpha."""
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    edge = np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y))
    amount = 0.16 + 0.55 * np.exp(-(edge / 0.07) ** 1.2)
    amount += 0.07 * noise(size, size, seed, 0.9, 3) + 0.06 * np.clip(noise(size, size, seed + 1, 0.5, 30, 300, along=10.0), 0, 3)
    amount += 0.05 * np.clip(noise(size, size, seed + 2, 0.0, 60, 400), 0, 3)
    pixels = np.empty((size, size, 4), np.uint8)
    pixels[..., :3] = 255
    pixels[..., 3] = (np.clip(amount, 0.05, 0.85) * 255).astype(np.uint8)[::-1]
    file = Path(folder) / "Window_Dirt.png"
    Image.fromarray(pixels).save(file, optimize=True)
    return file


SHEETS = dict(Flower_Paper=(flower_paper, 2048), Quiet_Paper=(quiet_paper, 1024), Star_Paper=(star_paper, 1024), Dark_Wood=(dark_wood, 2048), Painted_Wood=(pale_wood, 1024),
              Planks=(planks, 2048), Runner=(carpet, 2048), Ceiling=(ceiling, 2048), Plaster=(plaster, 1024), Paper=(paper, 512), Wall_Tiles=(tiles, 1024),
              Floor_Tiles=(checkers, 1024), Cloth=(cloth, 1024), Siding=(siding, 1024), Shingles=(shingles, 1024), Bricks=(bricks, 1024), Enamel=(enamel, 1024))


COARSE = dict(Runner=2, Ceiling=2)                   # How many times fewer pixels their normals have


def make_one(folder, name, quick=False):
    make, size = SHEETS[name]
    return make(size // 2 if quick else size).save(folder, normal_small=COARSE.get(name, 1))


def make_all(folder, quick=False, only=None, say=lambda *words: None):
    """Files by name. Those of a sheet are (colour, normals, surface). Three programs share the work."""
    names = list(only or SHEETS)
    with ProcessPoolExecutor(3) as workers:
        files = dict(zip(names, workers.map(make_one, *zip(*[(folder, name, quick) for name in names]))))
    if not only:
        files["Photographs"] = photographs(1024, folder)
        files["Cracked_Glass"] = cracked_glass(1024, folder)
        files["Shade"] = shade(folder)
        files["Window_Dirt"] = dirt(512, folder)
        files["Torn"] = torn(folder)
        files["Light"] = light(folder)
    for name in names:
        say(f"  {name}: {sum(file.stat().st_size for file in files[name]) / 1e6:.1f} MB")
    return files


if __name__ == "__main__":
    import sys
    import time
    out = Path(__file__).resolve().parent / "out" / "House"
    out.mkdir(parents=True, exist_ok=True)
    start = time.time()
    make_all(out, only=sys.argv[1:] or None, say=print)
    print(f"{time.time() - start:.0f} s, {sum(file.stat().st_size for file in out.glob('*.*g')) / 1e6:.1f} MB")
