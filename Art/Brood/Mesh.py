"""From a sculpture to a mesh: finds the skin, says how every point follows the bones, and calculates the textures.
Blender only has to leave out triangles, lay out the texture and write the file; Make.py calls it."""

import math

import numpy as np
from numba import njit, prange

from Sculpt import BAND, CELL, TUBE, _egg, _field, _slope, _tube, unit

BLOCK = 16


@njit(cache=True, parallel=True)
def _sample_blocks(blocks, low, cell, body, thin):
    values = np.empty((len(blocks), BLOCK + 1, BLOCK + 1, BLOCK + 1), np.float32)
    for n in prange(len(blocks)):
        for i in range(BLOCK + 1):
            for j in range(BLOCK + 1):
                for k in range(BLOCK + 1):
                    d = _field(low[0] + (blocks[n, 0] * BLOCK + i) * cell, low[1] + (blocks[n, 1] * BLOCK + j) * cell, low[2] + (blocks[n, 2] * BLOCK + k) * cell, body, thin, 1)
                    values[n, i, j, k] = d if d != 0.0 else 1e-7
    return values


@njit(cache=True, parallel=True)
def _find_blocks(counts, low, size, body, thin):
    near = np.zeros((counts[0], counts[1], counts[2]), np.bool_)
    reach = size * 0.87 * 1.15
    for i in prange(counts[0]):
        for j in range(counts[1]):
            for k in range(counts[2]):
                d = _field(low[0] + (i + 0.5) * size, low[1] + (j + 0.5) * size, low[2] + (k + 0.5) * size, body, thin, 1)
                near[i, j, k] = abs(d) < min(reach, BAND - 1e-6)
    return near


@njit(cache=True)
def _place_points(blocks, values, low, cell):
    """One point in each cell that the skin goes through, in the middle of where it crosses the cell's edges"""
    numbers = np.full((len(blocks), BLOCK, BLOCK, BLOCK), -1, np.int32)
    count = 0
    for turn_ in range(2):
        if turn_ == 1:
            points = np.empty((count, 3))
        count = 0
        for n in range(len(blocks)):
            v = values[n]
            for i in range(BLOCK):
                for j in range(BLOCK):
                    for k in range(BLOCK):
                        inside = 0
                        for a in range(2):
                            for b in range(2):
                                for c in range(2):
                                    inside += v[i + a, j + b, k + c] < 0
                        if inside == 0 or inside == 8:
                            continue
                        if turn_ == 1:
                            x = y = z = 0.0
                            hits = 0
                            for a in range(2):
                                for b in range(2):
                                    p, q = v[i, j + a, k + b], v[i + 1, j + a, k + b]
                                    if (p < 0) != (q < 0):
                                        x, y, z, hits = x + p / (p - q), y + a, z + b, hits + 1
                                    p, q = v[i + a, j, k + b], v[i + a, j + 1, k + b]
                                    if (p < 0) != (q < 0):
                                        x, y, z, hits = x + a, y + p / (p - q), z + b, hits + 1
                                    p, q = v[i + a, j + b, k], v[i + a, j + b, k + 1]
                                    if (p < 0) != (q < 0):
                                        x, y, z, hits = x + a, y + b, z + p / (p - q), hits + 1
                            points[count, 0] = low[0] + (blocks[n, 0] * BLOCK + i + x / hits) * cell
                            points[count, 1] = low[1] + (blocks[n, 1] * BLOCK + j + y / hits) * cell
                            points[count, 2] = low[2] + (blocks[n, 2] * BLOCK + k + z / hits) * cell
                            numbers[n, i, j, k] = count
                        count += 1
    return points, numbers


@njit(cache=True)
def _join_points(blocks, values, numbers, table):
    """Four points around every edge that the skin crosses"""
    def number(n, i, j, k):
        if i >= 0 and j >= 0 and k >= 0:
            return numbers[n, i, j, k]
        a, b, c = blocks[n, 0], blocks[n, 1], blocks[n, 2]
        if i < 0:
            a, i = a - 1, i + BLOCK
        if j < 0:
            b, j = b - 1, j + BLOCK
        if k < 0:
            c, k = c - 1, k + BLOCK
        if a < 0 or b < 0 or c < 0:
            return -1
        other = table[a, b, c]
        return numbers[other, i, j, k] if other >= 0 else -1

    quads = []
    lost = 0
    for n in range(len(blocks)):
        v = values[n]
        for i in range(BLOCK):
            for j in range(BLOCK):
                for k in range(BLOCK):
                    s = v[i, j, k] < 0
                    for axis in range(3):
                        if axis == 0:
                            e = v[i + 1, j, k] < 0
                            if s == e:
                                continue
                            a, b, c, d = number(n, i, j - 1, k - 1), number(n, i, j, k - 1), number(n, i, j, k), number(n, i, j - 1, k)
                        elif axis == 1:
                            e = v[i, j + 1, k] < 0
                            if s == e:
                                continue
                            a, b, c, d = number(n, i - 1, j, k - 1), number(n, i - 1, j, k), number(n, i, j, k), number(n, i, j, k - 1)
                        else:
                            e = v[i, j, k + 1] < 0
                            if s == e:
                                continue
                            a, b, c, d = number(n, i - 1, j - 1, k), number(n, i, j - 1, k), number(n, i, j, k), number(n, i - 1, j, k)
                        if min(a, b, c, d) < 0:
                            lost += 1
                            continue
                        quads.append((a, b, c, d) if s else (d, c, b, a))
    result = np.empty((len(quads), 4), np.int32)
    for i in range(len(quads)):
        for a in range(4):
            result[i, a] = quads[i][a]
    return result, lost


@njit(cache=True, parallel=True)
def settle(points, body, thin, fine, steps, most):
    """Pulls points onto the skin."""
    for n in prange(len(points)):
        for _ in range(steps):
            x, y, z = points[n, 0], points[n, 1], points[n, 2]
            d = _field(x, y, z, body, thin, fine)
            if abs(d) < 1e-5 or abs(d) >= BAND - 1e-6:
                break
            nx, ny, nz = _slope(x, y, z, body, thin, fine, 0.004)
            d = min(max(d, -most), most)
            points[n, 0], points[n, 1], points[n, 2] = x - nx * d, y - ny * d, z - nz * d


def find_skin(art, cell=0.02, thin=0.045):
    """The skin as points and quads. Lines thinner than thin are left for the textures."""
    body = art.body()
    size = cell * BLOCK
    counts = np.ceil((art.high - art.low) / size).astype(np.int64)
    near = _find_blocks(counts, art.low, size, body, thin)
    blocks = np.argwhere(near).astype(np.int64)
    values = _sample_blocks(blocks, art.low, cell, body, thin)
    # Where the skin leaves a block into one that was left out, that one is needed too.
    for _ in range(8):
        missing = []
        for axis in range(3):
            for side in (0, BLOCK):
                face = np.take(values, side, axis=axis + 1) < 0
                crossed = face.any((1, 2)) & ~face.all((1, 2))
                beside = blocks[crossed].copy()
                beside[:, axis] += 1 if side else -1
                beside = beside[((beside >= 0) & (beside < counts)).all(1)]
                missing.append(beside[~near[tuple(beside.T)]])
        missing = np.unique(np.concatenate(missing), axis=0)
        if not len(missing):
            break
        near[tuple(missing.T)] = True
        blocks, values = np.concatenate([blocks, missing]), np.concatenate([values, _sample_blocks(missing, art.low, cell, body, thin)])
    table = np.full(tuple(counts), -1, np.int64)
    table[tuple(blocks.T)] = np.arange(len(blocks))
    points, numbers = _place_points(blocks, values, art.low, cell)
    quads, lost = _join_points(blocks, values, numbers, table)
    settle(points, body, thin, 1, 4, cell)
    return points, quads, lost


def pieces_of(count, faces):
    """Which of the separate surfaces every point belongs to, the largest first"""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    a, b = np.concatenate([faces[:, i] for i in range(faces.shape[1])]), np.concatenate([faces[:, (i + 1) % faces.shape[1]] for i in range(faces.shape[1])])
    number, label = connected_components(coo_matrix((np.ones(len(a), bool), (a, b)), (count, count)), directed=False)
    order = np.argsort(-np.bincount(label, minlength=number))
    rank = np.empty(number, int)
    rank[order] = np.arange(number)
    return rank[label]


def keep(points, faces, wanted):
    """Only the points that are wanted, and the faces between them"""
    numbers = np.cumsum(wanted) - 1
    faces = faces[wanted[faces].all(1)]
    return points[wanted], numbers[faces]


# ---------------------------------------------------------------- Following the bones

@njit(cache=True, parallel=True)
def _weigh(points, body, chain_of, chain_bones, chain_starts, chain_soft, chain_long, reach, base, weights):
    """Adds up for every point how much it follows each bone, over all solids near it"""
    (pieces, piece_info, shapes, groups, lines, line_info, starts, items, line_starts, line_items, low, counts, feel) = body
    for n in prange(len(points)):
        x, y, z = points[n, 0], points[n, 1], points[n, 2]
        i, j, k = int((x - low[0]) / CELL), int((y - low[1]) / CELL), int((z - low[2]) / CELL)
        cell = (i * counts[1] + j) * counts[2] + k
        begin, end = starts[cell], starts[cell + 1]
        least = 9.0
        for turn_ in range(2):
            at = begin
            while at < end:
                shape = piece_info[items[at], 1]
                best, s = 9.0, 0.0
                while at < end and piece_info[items[at], 1] == shape:
                    piece = items[at]
                    at += 1
                    if shapes[shape, 0] != 0:
                        continue
                    if piece_info[piece, 0] == 0:
                        d, t, _ = _tube(x, y, z, pieces[piece])
                        if d < best:
                            best, s = d, pieces[piece, 32] + (pieces[piece, 33] - pieces[piece, 32]) * t
                    else:
                        best = min(best, _egg(x, y, z, pieces[piece]))
                if best > 8.0:
                    continue
                if turn_ == 0:
                    least = min(least, best)
                    continue
                pull = math.exp(-max(best - least, 0.0) / reach[shape])
                if pull < 0.01:
                    continue
                chain = chain_of[shape]
                if chain < 0:
                    for b in range(base.shape[1]):
                        weights[n, b] += pull * base[n, b]
                    continue
                # Along the chain: each bone gives way to the next around the place where that one begins.
                rest = 1.0
                for b in range(chain_long[chain] - 1, -1, -1):
                    if b == 0:
                        share = rest
                    else:
                        soft = max(chain_soft[chain, b], 1e-4)
                        t = min(max((s - chain_starts[chain, b]) / soft + 0.5, 0.0), 1.0)
                        share = rest * t * t * (3 - 2 * t)
                    weights[n, chain_bones[chain, b]] += pull * share
                    rest -= share


def weigh(art, points, triangles, base, soften=2):
    """How much each point follows each bone. base: the weights for solids without a chain of their own."""
    names = list(art.bones.bones)
    chains = art.bones.chains
    longest = max(len(names_) for names_, _, _ in chains.values())
    chain_of = np.full(len(art.shapes), -1)
    bones, starts, soft, long = np.zeros((len(chains), longest), int), np.zeros((len(chains), longest)), np.zeros((len(chains), longest)), np.zeros(len(chains), int)
    for number, (shape, (own, begin, blend)) in enumerate(chains.items()):
        chain_of[shape] = number
        long[number] = len(own)
        bones[number, :len(own)] = [names.index(name) for name in own]
        starts[number, :len(own)], soft[number, :len(own)] = begin, blend
    reach = np.array([0.30 * shape['k'] + 0.22 * art.group_blend[shape['part']] + 0.008 for shape in art.shapes])
    weights = np.zeros((len(points), len(names)))
    _weigh(np.asarray(points, float), art.body(), chain_of, bones, starts, soft, long, reach, base, weights)
    weights /= np.maximum(weights.sum(1, keepdims=True), 1e-12)
    edges = np.concatenate([triangles[:, [0, 1]], triangles[:, [1, 2]], triangles[:, [2, 0]]])
    for _ in range(soften):
        sums, counted = np.zeros_like(weights), np.zeros(len(points))
        for a, b in (edges.T, edges.T[::-1]):
            np.add.at(sums, a, weights[b])
            np.add.at(counted, a, 1)
        weights = 0.6 * weights + 0.4 * sums / np.maximum(counted, 1)[:, None]
    # Four bones for each point
    least = np.sort(weights, axis=1)[:, -4][:, None]
    weights = np.where((weights >= least) & (weights > 0.004), weights, 0.0)
    return names, weights / weights.sum(1, keepdims=True)


# ---------------------------------------------------------------- Laying the skin flat

def limbs_of(art, points):
    """The name of the limb that each point belongs to, on which half of it (1 is the side where its bones' backs are), and
    the nearest bone of that limb"""
    ids, where = art.probe(points, 1)
    is_tube = np.array([shape['kind'] == TUBE for shape in art.shapes])[ids[:, 0, 1]]
    names = sorted({shape['limb'] for shape in art.shapes})
    of_shape = np.array([names.index(shape['limb']) for shape in art.shapes])
    limb = of_shape[ids[:, 0, 1]]
    half, nearest = np.ones(len(points), int), np.full(len(points), "", object)
    for number, name in enumerate(names):
        mine = limb == number
        own_names = [key for key, bone in art.bones.bones.items() if bone['limb'] == name]
        own = [art.bones.bones[key] for key in own_names]
        if not mine.any() or not own:
            continue
        start, end, up = (np.array([bone[key] for bone in own]) for key in ('start', 'end', 'up'))
        way = end - start
        up = unit(up - unit(way) * (up * unit(way)).sum(1, keepdims=True))
        p = points[mine]
        t = np.clip(((p[:, None] - start) * way).sum(2) / np.maximum((way ** 2).sum(1), 1e-9), 0, 1)
        off = p[:, None] - (start + way * t[..., None])
        best = np.argmin((off ** 2).sum(2), axis=1)
        rows = np.arange(len(p))
        # A tube knows where its own back is. For everything else, the bone does.
        half[mine] = np.where(is_tube[mine], np.cos(where[mine, 0, 2]), (off[rows, best] * up[best]).sum(1)) >= 0
        nearest[mine] = np.array(own_names, object)[best]
    return np.array(names)[limb], half, nearest


def neighbours(triangles):
    """Pairs of triangles that share an edge, and that edge's two points"""
    edges = np.sort(np.concatenate([triangles[:, [0, 1]], triangles[:, [1, 2]], triangles[:, [2, 0]]]), 1)
    owner = np.tile(np.arange(len(triangles)), 3)
    order = np.lexsort((edges[:, 1], edges[:, 0]))
    edges, owner = edges[order], owner[order]
    same = (edges[1:] == edges[:-1]).all(1)
    return np.stack([owner[:-1][same], owner[1:][same]], 1), edges[1:][same]


def smooth_charts(points, triangles, label, rounds=12, least=0.10):
    """Straightens the borders between charts, and gives small patches to their neighbours. least: in square metres"""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    pairs, edges = neighbours(triangles)
    length = np.linalg.norm(points[edges[:, 0]] - points[edges[:, 1]], axis=1)
    n = len(triangles)
    beside = coo_matrix((np.concatenate([length, length]), (np.concatenate([pairs[:, 0], pairs[:, 1]]), np.concatenate([pairs[:, 1], pairs[:, 0]]))), (n, n)).tocsr()
    area = 0.5 * np.linalg.norm(np.cross(points[triangles[:, 1]] - points[triangles[:, 0]], points[triangles[:, 2]] - points[triangles[:, 0]]), axis=1)
    count = label.max() + 1
    own = np.asarray(beside.sum(1)).ravel() * 0.34
    for _ in range(rounds):
        votes = beside @ coo_matrix((np.ones(n), (np.arange(n), label)), (n, count)).tocsr() + coo_matrix((own, (np.arange(n), label)), (n, count)).tocsr()
        label = np.asarray(votes.argmax(1)).ravel()
    for _ in range(12):
        inside = label[pairs[:, 0]] == label[pairs[:, 1]]
        number, piece = connected_components(coo_matrix((np.ones(inside.sum(), bool), pairs[inside].T), (n, n)), directed=False)
        size = np.bincount(piece, area, number)
        if (size >= least).all():
            break
        small = np.flatnonzero(size < least)
        changed = False
        border = coo_matrix((np.concatenate([length[~inside]] * 2), (np.concatenate([piece[pairs[~inside, 0]], piece[pairs[~inside, 1]]]),
                                                                    np.concatenate([label[pairs[~inside, 1]], label[pairs[~inside, 0]]]))), (number, count)).tocsr()
        for p in small:
            row = border.getrow(p)
            if row.nnz:
                label[piece == p] = row.indices[np.argmax(row.data)]
                changed = True
        if not changed:
            break
    return label, piece, area


def layout_quality(points, triangles, uv, chart, area):
    """For every chart how evenly it is spread: the texture's share of the 10 % that got least, against the middle"""
    a, b, c = uv[:, 0], uv[:, 1], uv[:, 2]
    flat = 0.5 * ((b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0]))
    result = []
    for number in np.unique(chart):
        mine = chart == number
        density = np.abs(flat[mine]) / np.maximum(area[mine], 1e-12)
        result.append((number, area[mine].sum(), np.percentile(density, 10) / max(np.median(density), 1e-12), min((flat[mine] > 0).mean(), (flat[mine] < 0).mean())))
    return result
