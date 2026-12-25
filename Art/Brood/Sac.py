"""What a child is born in: a bag of thin skin that hangs from a cord, and what is left of it when it has torn. All of it
is moved by the game: the bones of the cord lie in a row, and the bag, the rag and the pool have one or three each.
python Make.py Sac"""

import math

import numpy as np

import Glb
from Limbs import smooth
from Mother import _noises
from Sculpt import unit

HIGH = 2.50           # Of the bag, in metres. Its middle is above the origin, and it stands on the ground.
CORD = 8              # So many bones, half a metre each


def bag(theta, t):
    """A place on the bag. theta goes around it, t from its neck (0) to its lowest point (1)."""
    theta = theta + 1.5 * (1 - t) ** 3                        # The neck is twisted.
    z = HIGH - (HIGH - 0.02) * (1 - np.cos(np.pi * t)) / 2
    round_ = np.sin(np.pi * np.clip(t, 0, 1)) ** 0.80 * (0.60 + 0.42 * t)
    radius = np.maximum(0.92 * round_, 0.13 * smooth(0.10, 0.0, t))
    pleats = 0.055 * np.sin(11 * theta + 2.0 * np.sin(3 * theta)) * smooth(0.62, 0.10, t) * smooth(0.0, 0.07, t)
    points = np.stack([np.cos(theta) * radius, np.sin(theta) * radius * 0.92, z], -1)
    flat = points.reshape(-1, 3)
    lumps = (0.115 * _noises(flat * 1.15, 31) + 0.045 * _noises(flat * 2.9, 32)).reshape(z.shape) * np.sin(np.pi * t) ** 0.6
    # An elbow, a knee, and the back of a head
    for (a, h, much, wide) in ((0.4, 1.35, 0.15, 0.24), (2.3, 0.75, 0.13, 0.22), (3.9, 1.70, 0.12, 0.30), (5.1, 0.95, 0.16, 0.26)):
        middle = np.array([math.cos(a) * 0.8, math.sin(a) * 0.75, h])
        lumps = lumps + much * np.exp(-np.linalg.norm(points - middle, axis=-1) ** 2 / (2 * wide ** 2))
    out = np.stack([np.cos(theta), np.sin(theta), 0 * theta], -1)
    return points + out * (pleats + lumps)[..., None] * np.minimum(radius / 0.3, 1.0)[..., None]


def grid(shape, wraps=True):
    """Triangles between rows of points, seen from outside"""
    rows, count = shape
    a = np.arange(rows - 1)[:, None] * count + np.arange(count if wraps else count - 1)[None]
    b = np.arange(rows - 1)[:, None] * count + (np.arange(count if wraps else count - 1)[None] + 1) % count
    return np.concatenate([np.stack([a, a + count, b + count], -1).reshape(-1, 3), np.stack([a, b + count, b], -1).reshape(-1, 3)])


def normals_of(points, triangles, twins=None):
    flat = np.cross(points[triangles[:, 1]] - points[triangles[:, 0]], points[triangles[:, 2]] - points[triangles[:, 0]])
    normals = np.zeros_like(points)
    for i in range(3):
        np.add.at(normals, triangles[:, i], flat)
    if twins is not None:                                       # Two points in the same place, on both sides of a seam
        normals[twins[:, 0]] = normals[twins[:, 1]] = normals[twins[:, 0]] + normals[twins[:, 1]]
    return unit(normals)


def picture(size, path):
    """Thin orange skin with veins that come down from its neck. Around the bag from left to right, its neck at the top"""
    from PIL import Image
    from scipy.ndimage import gaussian_filter
    x, y = np.meshgrid((np.arange(size) + 0.5) / size, (np.arange(size) + 0.5) / size)
    theta, t = x * 2 * math.pi, 1 - y
    points = bag(theta, t).reshape(-1, 3)

    def waves(scale, seed, bend=0.0):
        p = points * [1, 1, 0.75] * scale                      # Longer from top to bottom
        if bend:
            p = p + np.stack([_noises(points * 1.4, 90), _noises(points * 1.4, 91), 0 * points[:, 0]], 1) * bend
        return _noises(p, seed).reshape(size, size)
    a, b = waves(0.9, 41), waves(2.4, 42)
    veins = np.zeros((size, size))
    for scale, thick, much, seed in ((1.0, 17.0, 1.0, 51), (2.0, 13.0, 0.65, 52), (4.2, 10.0, 0.35, 53)):
        veins = np.maximum(veins, np.clip(1 - np.abs(waves(scale, seed, 0.5)) * thick, 0, 1) * much * np.clip(0.8 + a, 0.2, 1))
    neck = smooth(0.32, 0.04, t)
    wrinkles = np.clip(1 - np.abs(waves(5.5, 61)) * 5, 0, 1) * (0.25 + 0.75 * neck)
    color = np.array([1.0, 0.68, 0.30]) * (1 + 0.16 * a + 0.08 * b)[..., None]
    color = color * (1 - neck[..., None]) + np.array([0.93, 0.62, 0.42]) * neck[..., None]
    color = color * (1 - 0.75 * veins[..., None]) + np.array([0.50, 0.14, 0.09]) * 0.75 * veins[..., None]
    alpha = np.clip(0.26 + 0.10 * a + 0.05 * b + 0.62 * neck + 0.40 * veins + 0.22 * wrinkles, 0, 0.97)
    image = np.concatenate([np.clip(color, 0, 1), alpha[..., None]], 2)
    Image.fromarray((image[::-1] * 255 + 0.5).astype(np.uint8)).save(path)
    high = gaussian_filter(0.6 * veins - 0.7 * wrinkles + 0.35 * a, size / 700, mode=("nearest", "wrap"))
    up, right = np.gradient(high, axis=0) * size * 0.010, np.gradient(high, axis=1) * size * 0.010
    long = np.sqrt(1 + up ** 2 + right ** 2)
    normal = np.stack([-right / long, -up / long, 1 / long], 2) * 0.5 + 0.5
    Image.fromarray((normal[::-1] * 255 + 0.5).astype(np.uint8)).save(path.with_name(path.name.replace("Color", "Normal")))


def make_bag(rows=64, count=72):
    t = np.linspace(0.0, 1.0, rows)[:, None] * np.ones(count + 1)
    theta = np.linspace(0, 2 * math.pi, count + 1)[None] * np.ones((rows, 1))
    points = bag(theta, t)
    points[:, -1] = points[:, 0]
    triangles = grid((rows, count + 1), wraps=False)
    first = np.arange(rows) * (count + 1)
    normals = normals_of(points.reshape(-1, 3), triangles, np.stack([first, first + count], 1))
    normals = normals.reshape(rows, count + 1, 3)
    normals[0], normals[-1] = [0, 0, 1], [0, 0, -1]
    uv = np.stack([theta / (2 * math.pi), 1 - t], -1).reshape(-1, 2)
    z = points.reshape(-1, 3)[:, 2]
    top, low = smooth(1.55, 2.35, z), smooth(1.05, 0.35, z)
    weights = np.stack([1 - top - low, top, low], 1)
    return points.reshape(-1, 3), normals.reshape(-1, 3), uv, triangles, weights


def make_cord(count=20, rows=150):
    """Two veins that are wound around each other, under one skin"""
    z = np.linspace(-0.15, CORD * 0.5 + 0.1, rows)[:, None] * np.ones(count)
    theta = np.linspace(0, 2 * math.pi, count, endpoint=False)[None] * np.ones((rows, 1))
    radius = 0.105 * (1 + 0.26 * np.cos(2 * theta - 7.5 * z)) * (1 + 0.10 * np.sin(5.1 * z)) + 0.05 * np.exp(-(z / 0.25) ** 2)
    points = np.stack([np.cos(theta) * radius, np.sin(theta) * radius, z], -1).reshape(-1, 3)
    triangles = grid((rows, count))[:, ::-1]
    place = np.clip(z.ravel() / 0.5 - 0.5, 0, CORD - 1)
    weights = np.maximum(1 - np.abs(place[:, None] - np.arange(CORD)[None]), 0)
    return points, normals_of(points, triangles), np.zeros((len(points), 2)), triangles, weights


def make_rag(rows=34, count=110):
    """The skin on the ground, in folds"""
    r = np.linspace(0, 1, rows)[:, None] * np.ones(count)
    theta = np.linspace(0, 2 * math.pi, count, endpoint=False)[None] * np.ones((rows, 1))
    circle = np.stack([np.cos(theta), np.sin(theta), 0 * theta], -1).reshape(-1, 3)
    reach = (1.45 + 0.75 * _noises(circle * 1.3, 71) + 0.35 * _noises(circle * 4.0, 72)).reshape(rows, count)
    flat = np.stack([np.cos(theta) * reach * r, np.sin(theta) * reach * r * 0.85, 0 * r], -1)
    p = flat.reshape(-1, 3)
    bent = p * 1.7 + np.stack([_noises(p * 1.2, 73), _noises(p * 1.2, 74), 0 * p[:, 0]], 1) * 0.8
    folds = np.clip(1 - np.abs(_noises(bent, 75)) * 3.2, 0, 1) ** 1.5 * 0.13 + np.clip(1 - np.abs(_noises(bent * 2.2, 76)) * 3.0, 0, 1) ** 1.5 * 0.05
    flat[..., 2] = 0.022 + folds.reshape(rows, count) * (1 - 0.8 * r ** 3)
    triangles = grid((rows, count))
    points = flat.reshape(-1, 3)
    normals = normals_of(points, triangles)
    if normals[:, 2].mean() < 0:
        triangles, normals = triangles[:, ::-1], -normals
    return points, normals, np.stack([points[:, 0] / 3.4 + 0.5, points[:, 1] / 4.6 + 0.35], 1), triangles, np.ones((len(points), 1))


def make_pool(rows=10, count=120):
    r = np.linspace(0, 1, rows)[:, None] * np.ones(count)
    theta = np.linspace(0, 2 * math.pi, count, endpoint=False)[None] * np.ones((rows, 1))
    circle = np.stack([np.cos(theta), np.sin(theta), 0 * theta], -1).reshape(-1, 3)
    reach = (1.95 + 0.95 * _noises(circle * 1.1, 81) + 0.5 * _noises(circle * 2.7, 82)).reshape(rows, count)
    points = np.stack([np.cos(theta) * reach * r, np.sin(theta) * reach * r, 0.012 - 0.010 * r ** 6], -1).reshape(-1, 3)
    triangles = grid((rows, count))
    normals = normals_of(points, triangles)
    if normals[:, 2].mean() < 0:
        triangles, normals = triangles[:, ::-1], -normals
    return points, normals, np.zeros((len(points), 2)), triangles, np.ones((len(points), 1))


def build(folder, blender, quick, make_):
    """Called by Make.py"""
    glb = Glb.Glb("Sac")
    bones = {"Sac.Middle": dict(parent=None, start=(0, 0, 1.25), end=(0, 0, 1.75), up=(0, 1, 0)),
             "Sac.Top": dict(parent="Sac.Middle", start=(0, 0, 2.05), end=(0, 0, 2.5), up=(0, 1, 0)),
             "Sac.Low": dict(parent="Sac.Middle", start=(0, 0, 0.75), end=(0, 0, 0.15), up=(0, 1, 0)),
             "Rag": dict(parent=None, start=(0, 0, 0), end=(0, 0, 1), up=(0, 1, 0)), "Pool": dict(parent=None, start=(0, 0, 0), end=(0, 0, 1), up=(0, 1, 0))}
    # Each bone of the cord begins at its lower end.
    for i in range(CORD):
        bones[f"Cord.{i + 1}"] = dict(parent=None, start=(0, 0, 0.5 * i), end=(0, 0, 0.5 * i + 0.5), up=(0, 1, 0))
    glb.skeleton(bones)
    picture(512 if quick else 2048, folder / "Sac_Color.png")
    color, normal = glb.picture(folder / "Sac_Color.png"), glb.picture(folder / "Sac_Normal.png")
    extras = dict(glassy=1.0, solidDepth=True, translucency=0.6, thinness=1.0, translucencyColor=[1.0, 0.50, 0.20], translucencyDepth=0.35)
    skin = glb.material("Sac Skin", picture=color, normal=normal, roughness=0.14, glow=(1.0, 0.56, 0.16), glow_strength=0.75, glow_picture=color, blend=True, extras=extras)
    torn = glb.material("Sac Rag", picture=color, normal=normal, roughness=0.10, glow=(1.0, 0.50, 0.16), glow_strength=0.12, glow_picture=color, blend=True, two_sided=True, extras=extras)
    wet = glb.material("Sac Pool", color=(0.42, 0.16, 0.07, 0.72), roughness=0.05, glow=(1.0, 0.45, 0.10), glow_strength=0.05, blend=True, extras=dict(glassy=1.0))
    cord = glb.material("Sac Cord", color=(0.86, 0.50, 0.42, 1), roughness=0.22, extras=dict(translucency=0.6, translucencyColor=[1.0, 0.40, 0.20], translucencyDepth=0.10))
    glb.mesh("Sac Skin", [(*make_bag(), skin)], ["Sac.Middle", "Sac.Top", "Sac.Low"])
    glb.mesh("Sac Cord", [(*make_cord(), cord)], [f"Cord.{i + 1}" for i in range(CORD)])
    glb.mesh("Sac Rag", [(*make_rag(), torn)], ["Rag"])
    glb.mesh("Sac Pool", [(*make_pool(), wet)], ["Pool"])
    return glb.write(folder / "Sac.glb")
