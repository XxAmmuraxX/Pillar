"""Makes a creature of the brood from its formulas: python Make.py Mother [--quick] [--again] [--blender <blender.exe>]

Finds the skin, leaves out triangles, lays it flat, calculates the textures, ties it to the bones, writes
out/<name>/<name>.glb, and imports that into the project. Takes a few minutes. --quick makes a coarse one in a minute or two.
--again takes the skin and the textures of last time, and only does what comes after. See README.md."""

import argparse
import importlib
import os
import pickle
import shutil
import subprocess
import sys
import time
from pathlib import Path

import numpy as np

import Bake
import Glb
import Mesh
from Sculpt import unit

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
AGAIN = False
clock = time.time()


def say(*words):
    print(f"{time.time() - clock:6.1f} s ", *words, flush=True)


def find_blender(given):
    for path in (given, os.environ.get("BLENDER"), *sorted(Path("C:/Program Files/Blender Foundation").glob("Blender */blender.exe"), reverse=True), "blender"):
        if path and (path == "blender" or Path(path).exists()):
            return str(path)


def flatten(blender, jobs):
    """Runs Flatten.py for several jobs at once."""
    running = [subprocess.Popen([blender, "--background", "--factory-startup", "--python-exit-code", "1", "--python", str(HERE / "Flatten.py"), "--", *map(str, job)],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for job in jobs]
    for process in running:
        output, _ = process.communicate()
        if process.returncode:
            sys.exit(output[-3000:])


def reduce(blender, folder, name, points, faces, wanted, weight=None, factor=1.0):
    more = {} if weight is None else dict(weight=weight, factor=factor)
    np.savez(folder / f"{name}.many.npz", points=points.astype(np.float32), faces=faces.astype(np.int32), **more)
    flatten(blender, [("decimate", folder / f"{name}.many.npz", folder / f"{name}.few.npz", wanted)])
    few = np.load(folder / f"{name}.few.npz")
    (folder / f"{name}.many.npz").unlink()
    return few["points"].astype(float), few["faces"]


def clean(points, faces):
    """Without triangles that have no size, and points that nothing uses"""
    good = (faces[:, 0] != faces[:, 1]) & (faces[:, 1] != faces[:, 2]) & (faces[:, 2] != faces[:, 0])
    faces = faces[good]
    used = np.zeros(len(points), bool)
    used[faces] = True
    return Mesh.keep(points, faces, used)


def split_corners(points, faces, uv, *more):
    """One point for each place in the texture. more: values per point that are copied along."""
    corner = np.concatenate([faces.reshape(-1, 1).astype(float), np.round(uv.reshape(-1, 2) * 65536)], 1)
    _, first, number = np.unique(corner, axis=0, return_index=True, return_inverse=True)
    source = faces.reshape(-1)[first]
    return points[source], uv.reshape(-1, 2)[first], number.reshape(-1, 3), [values[source] for values in more]


def bake(art, maker, folder, name, points, normals, faces, uv, size, most=0.06):
    """Colour, normals, and shade + roughness + thinness, as files"""
    from PIL import Image
    owner, where, twice = Bake.cover(uv, size)
    covered = owner >= 0
    say(f"  {name}: {covered.mean():.0%} of the picture is used, {twice / max(covered.sum(), 1):.2%} twice")
    count = int(covered.sum())
    owner, where = owner[covered], where[covered]
    body = art.body()
    places, facing, slopes, hollow = np.empty((count, 3)), np.empty((count, 3)), np.empty((count, 2)), np.empty((count, 2))
    Bake.surface(owner, where, faces.astype(np.int64), points, normals, uv.astype(float), body, most, places, facing, slopes, hollow)
    say(f"  {name}: normals")

    # Shade and thickness change slowly, so every second pixel is enough.
    rows, columns = np.nonzero(covered)
    some = (rows % 2 == 0) & (columns % 2 == 0)
    shade, depth = np.empty(some.sum()), np.empty(some.sum())
    Bake.shade_and_depth(places[some], facing[some], body, shade, depth)
    half = np.zeros((size // 2, size // 2, 2), np.float32)
    half_covered = np.zeros((size // 2, size // 2), bool)
    half[rows[some] // 2, columns[some] // 2] = np.stack([shade, depth], 1)
    half_covered[rows[some] // 2, columns[some] // 2] = True
    from scipy.ndimage import gaussian_filter
    half, = Bake.spread([half], half_covered)
    half = np.stack([gaussian_filter(half[..., i], 0.8) for i in range(2)], 2)
    full = half[rows // 2, columns // 2].astype(float)
    say(f"  {name}: shade and thickness")

    color, rough = np.empty((count, 3)), np.empty(count)
    Bake.paint(places, facing, hollow, full[:, 0], full[:, 1], maker.marks(art, places), maker.blood(art), maker.LOOK, maker.COLORS, color, rough)
    say(f"  {name}: colours")

    def picture(values, channels):
        image = np.zeros((size, size, channels), np.uint8)
        image[covered] = np.clip(values * 255 + 0.5, 0, 255).astype(np.uint8)
        return image
    normal = picture(np.concatenate([slopes * 0.5 + 0.5, np.sqrt(np.maximum(1 - (slopes ** 2).sum(1, keepdims=True), 0)) * 0.5 + 0.5], 1), 3)
    thin = np.exp(-np.maximum(full[:, 1] - 0.02, 0) / (0.30 * art.size))
    surface = picture(np.stack([full[:, 0], rough, thin], 1), 3)
    color, normal, surface = Bake.spread([picture(color, 3), normal, surface], covered)
    files = []
    # Row 0 of these is at the bottom; image files begin at the top.
    for kind, image, small in (("Color", color, 1), ("Normal", normal, 1), ("Surface", surface, 2)):
        image = Image.fromarray(image[::-1])
        if small > 1:
            image = image.resize((size // small, size // small), Image.BOX)
        files.append(folder / f"{name}_{kind}.jpg")
        image.save(files[-1], quality=95 if kind == "Normal" else 92, subsampling=0)
    say(f"  {name}: files")
    return files


def make_skin(art, maker, folder, blender, cell, triangles, thin=0.045, names=("Body",), size=4096, small=1024, soften=2):
    """The whole skin. Gives a list of parts per set of textures: (points, normals, uv, triangles, weights), and their files"""
    if AGAIN and (folder / "skin.pickle").exists():
        return pickle.loads((folder / "skin.pickle").read_bytes())
    points, quads, lost = Mesh.find_skin(art, cell, thin)
    piece = Mesh.pieces_of(len(points), quads)
    points, quads = Mesh.keep(points, quads, piece == 0)
    say(f"skin: {len(points)} points, {lost} holes, {piece.max()} loose bits left out")
    points, faces = reduce(blender, folder, "skin", points, quads, triangles, maker.importance(art, points), maker.CARE)
    points, faces = clean(points, faces)
    body = art.body()
    Mesh.settle(points, body, thin, 1, 5, cell)
    normals = art.normals(points, thin, 1, max(0.6 * cell, 0.006))
    say(f"coarse skin: {len(faces)} triangles")

    centers = points[faces].mean(1)
    label = maker.charts(art, centers, *Mesh.limbs_of(art, centers)).astype(str)
    kinds, number = np.unique(label, return_inverse=True)
    number, chart, area = Mesh.smooth_charts(points, faces, number, least=0.10 * art.size ** 2)
    base = maker.follow(list(art.bones.bones), points)
    bones, weights = Mesh.weigh(art, points, faces, base, soften)
    say(f"{len(kinds)} kinds of patches, {chart.max() + 1} patches")

    of_picture = np.array([maker.picture_of(kind) for kind in kinds])[number]
    parts, jobs = [], []
    for picture in range(len(names)):
        mine = of_picture == picture
        used = np.zeros(len(points), bool)
        used[faces[mine]] = True
        own = np.cumsum(used) - 1
        _, own_chart = np.unique(chart[mine], return_inverse=True)
        shares = np.array([maker.share(kinds[number[mine][own_chart == c][0]]) for c in range(own_chart.max() + 1)])
        source, target = folder / f"{names[picture]}.in.npz", folder / f"{names[picture]}.uv.npz"
        np.savez(source, points=points[used].astype(np.float32), faces=own[faces[mine]].astype(np.int32), chart=own_chart.astype(np.int32), share=shares)
        jobs.append(("unwrap", source, target))
        parts.append((used, own[faces[mine]], own_chart, area[mine], kinds[number[mine]]))
    flatten(blender, jobs)
    say("laid flat")

    result, files = [], []
    for picture, (used, own_faces, own_chart, own_area, own_kind) in enumerate(parts):
        uv = np.load(folder / f"{names[picture]}.uv.npz")["uv"].astype(float)
        for c, size_, even, wrong in Mesh.layout_quality(points[used], own_faces, uv, own_chart, own_area):
            if (even < 0.35 or wrong > 0.02) and size_ > 1.0:
                print(f"         {names[picture]}: patch {own_kind[own_chart == c][0]} of {size_:.0f} m2 is uneven ({even:.2f}), {wrong:.1%} inside out")
        p, uv_, f, (n, w) = split_corners(points[used], own_faces, uv, normals[used], weights[used])
        result.append((p, n, uv_, f, w))
        files.append(bake(art, maker, folder, names[picture], p, n, f, uv_[f], size if picture < 2 else small, most=max(0.06 * art.size, 1.5 * cell)))
    (folder / "skin.pickle").write_bytes(pickle.dumps((result, files, bones)))
    return result, files, bones


def bring_in(folder, name):
    """Puts the finished model into the project. Files that are there already keep their IDs."""
    tools = sorted(ROOT.glob("bin/*/ImportModel/ImportModel.exe"), key=lambda path: path.stat().st_mtime) + sorted(ROOT.glob("bin/*/ImportModel/ImportModel"))
    if not tools:
        say("Not imported: build the target ImportModel first.")
        return
    target = ROOT / "Sandbox" / "assets"
    done = subprocess.run([str(tools[-1]), str(folder / f"{name}.glb"), str(target), f"models/{name}"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    print(*done.stdout.strip().splitlines()[-1:], sep="\n")
    if done.returncode:
        sys.exit(done.stdout[-3000:])
    if (folder / "Skin_Pores.png").exists():      # Not a part of the model, because it repeats
        shutil.copy(folder / "Skin_Pores.png", target / "models" / name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("creature")
    parser.add_argument("--quick", action="store_true")
    parser.add_argument("--again", action="store_true")
    parser.add_argument("--blender")
    parser.add_argument("--out", default=str(HERE / "out"))
    parser.add_argument("--keep-out", action="store_true", help="don't import it into the project")
    options = parser.parse_args()
    AGAIN = options.again
    folder = Path(options.out) / options.creature
    folder.mkdir(parents=True, exist_ok=True)
    maker = importlib.import_module(options.creature)
    size = maker.build(folder, find_blender(options.blender), options.quick, sys.modules[__name__])
    say(f"{folder / (options.creature + '.glb')}: {size / 1e6:.1f} MB")
    if not options.keep_out:
        bring_in(folder, options.creature)
