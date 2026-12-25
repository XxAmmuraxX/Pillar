"""The shape of the person: skin, clothes and hair as formulas, turned into meshes.

Every part is a function that says how far a point is from its surface (below 0: inside). Such
functions are easy to blend into each other, and the direction in which they grow gives perfectly
smooth normals, even on a mesh with few triangles.

Coordinates are Blender's: X to the person's right, Y the way the person faces, Z up. In metres.
"""

import numpy as np

# Where the joints are, on the right side or in the middle. The left side is the mirror image.
ARM = np.array([0.7071, 0.0, -0.7071])  # The arms are half raised, so that shoulders bend well both ways.
SHOULDER = np.array([0.178, -0.008, 1.415])
ELBOW = SHOULDER + ARM * 0.275
WRIST = ELBOW + (ARM + [0.0, 0.10, 0.0]) / np.linalg.norm(ARM + [0.0, 0.10, 0.0]) * 0.245
HAND = (WRIST - ELBOW) / np.linalg.norm(WRIST - ELBOW)  # The way the fingers point
HIP = np.array([0.090, 0.0, 0.915])
KNEE = np.array([0.098, 0.012, 0.495])
ANKLE = np.array([0.100, -0.018, 0.085])
BALL = np.array([0.108, 0.118, 0.022])


def length(v):
    return np.sqrt(np.einsum('...i,...i->...', v, v))


def cone(p, a, b, ra, rb, flat=1.0):
    """A stick from a to b that is ra thick at one end and rb at the other. flat squeezes it along Y."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    if flat != 1.0:
        middle = a[1]
        p, a, b = p.copy(), a.copy(), b.copy()
        p[..., 1] = (p[..., 1] - middle) / flat
        b[1] = (b[1] - middle) / flat
        a[1] = 0.0
    way = b - a
    t = np.clip(np.einsum('...i,i->...', p - a, way) / way.dot(way), 0.0, 1.0)
    distance = length(p - a - t[..., None] * way) - (ra + (rb - ra) * t)
    return distance * min(flat, 1.0)


def ball(p, center, radii):
    """An egg with a radius for each axis."""
    q = (p - np.asarray(center, float)) / np.asarray(radii, float)
    size = length(q)
    slope = length(q / np.asarray(radii, float))
    return np.where(slope > 1e-9, size * (size - 1.0) / np.maximum(slope, 1e-9), -min(radii))


def join(a, b, k):
    """Both together, with the corner between them filled in as far as k."""
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b + (a - b) * h - k * h * (1.0 - h)


def cut(a, b, k):
    """What is inside of both, with the edge rounded."""
    return -join(-a, -b, k)


def side(p):
    """Both sides are the same, so work out only one."""
    q = p.copy()
    q[..., 0] = np.abs(q[..., 0])
    return q


def plane(p, point, normal):
    """Below 0 on the side that the normal points away from."""
    normal = np.asarray(normal, float)
    return np.einsum('...i,i->...', p - np.asarray(point, float), normal / np.linalg.norm(normal))


# ---- The body

def torso(p):
    q = side(p)
    d = ball(q, (0.0, -0.004, 0.965), (0.152, 0.108, 0.125))
    d = join(d, cone(q, (0.0, 0.0, 1.02), (0.0, 0.0, 1.15), 0.128, 0.128, 0.76), 0.05)
    d = join(d, ball(q, (0.0, -0.004, 1.275), (0.158, 0.112, 0.175)), 0.06)
    d = join(d, cone(q, (0.0, -0.010, 1.385), (0.142, -0.010, 1.400), 0.072, 0.054, 0.95), 0.05)
    d = join(d, ball(q, (0.062, 0.062, 1.310), (0.078, 0.052, 0.066)), 0.05)
    d = join(d, cone(q, (0.0, -0.020, 1.475), (0.135, -0.014, 1.425), 0.034, 0.040), 0.04)
    d = join(d, ball(q, (0.068, -0.062, 0.925), (0.082, 0.066, 0.088)), 0.04)
    return d


def neck(p):
    return cone(p, (0.0, -0.014, 1.41), (0.0, 0.004, 1.56), 0.056, 0.051)


def arm(p):
    q = side(p)
    d = ball(q, SHOULDER + [-0.004, 0.0, -0.004], (0.054, 0.052, 0.054))
    d = join(d, cone(q, SHOULDER, ELBOW, 0.047, 0.037), 0.03)
    d = join(d, cone(q, ELBOW, WRIST, 0.038, 0.0245), 0.02)
    d = join(d, ball(q, ELBOW + (WRIST - ELBOW) * 0.27, (0.041, 0.040, 0.041)), 0.03)
    return d


def hand(p):
    q = side(p)
    forward = np.array([0.0, 1.0, 0.0]) - HAND * HAND[1]
    forward /= np.linalg.norm(forward)       # Where the thumb is
    back = np.cross(HAND, forward)           # The back of the hand looks up and outwards.
    if back[2] < 0:
        back = -back

    def at(along, across, up):
        return WRIST + HAND * along + forward * across + back * up

    d = cone(q, WRIST - HAND * 0.03, WRIST + HAND * 0.015, 0.0245, 0.022)
    # The palm is a flat box with round corners.
    local = np.stack([np.einsum('...i,i->...', q - at(0.050, 0.0, 0.0), axis) for axis in (HAND, forward, back)], -1)
    box = np.abs(local) - np.array([0.030, 0.026, 0.0045])
    palm = length(np.maximum(box, 0.0)) + np.minimum(box.max(-1), 0.0) - 0.0105
    d = join(d, palm, 0.022)
    for across, reach in ((0.0285, 0.066), (0.0100, 0.074), (-0.0090, 0.068), (-0.0270, 0.054)):
        knuckle, bend = at(0.080, across, 0.001), at(0.080 + reach * 0.55, across * 0.97, -0.004)
        d = join(d, cone(q, knuckle, bend, 0.0105, 0.0095), 0.007)
        d = join(d, cone(q, bend, at(0.080 + reach * 0.96, across * 0.93, -0.017), 0.0095, 0.0080), 0.004)
    d = join(d, cone(q, at(0.022, 0.018, -0.004), at(0.058, 0.047, -0.012), 0.014, 0.0110), 0.014)
    d = join(d, cone(q, at(0.058, 0.047, -0.012), at(0.090, 0.056, -0.018), 0.0110, 0.0092), 0.005)
    return d


def leg(p):
    q = side(p)
    d = cone(q, HIP, KNEE, 0.074, 0.052)
    d = join(d, ball(q, (0.095, 0.016, 0.70), (0.066, 0.069, 0.17)), 0.05)
    d = join(d, cone(q, KNEE, ANKLE, 0.050, 0.036), 0.02)
    d = join(d, ball(q, (0.102, -0.026, 0.355), (0.049, 0.053, 0.125)), 0.04)
    return d


def grown(formula):
    """A head that is a little too large looks friendlier."""
    pivot, size = np.array([0.0, 0.0, 1.535]), 1.075
    return lambda p: formula((p - pivot) / size + pivot) * size


def face(p):
    q = side(p)
    d = ball(q, (0.0, 0.000, 1.655), (0.0790, 0.0950, 0.0960))            # The skull
    d = join(d, ball(q, (0.0, 0.024, 1.598), (0.0580, 0.0680, 0.0620)), 0.040)  # The jaw
    d = join(d, ball(q, (0.0, 0.074, 1.554), (0.0200, 0.0170, 0.0140)), 0.030)  # The chin
    d = join(d, ball(q, (0.040, 0.060, 1.618), (0.0200, 0.0200, 0.0180)), 0.030)  # Cheeks
    nose = cone(q, (0.0, 0.092, 1.655), (0.0, 0.1080, 1.623), 0.0070, 0.0110)
    nose = join(nose, ball(q, (0.0085, 0.099, 1.6185), (0.0075, 0.0085, 0.0065)), 0.008)
    d = join(d, nose, 0.014)
    # The eyes lie a little deeper than the brow.
    d = -join(-d, ball(q, (0.034, 0.118, 1.645), (0.0240, 0.0260, 0.0160)), 0.022)
    ear = ball(q, (0.0815, -0.004, 1.632), (0.0120, 0.0200, 0.0300))
    ear = -join(-ear, ball(q, (0.0950, 0.004, 1.634), (0.0085, 0.0110, 0.0190)), 0.006)
    return join(d, ear, 0.008)


head = grown(face)


def body(p):
    """Everything as one piece without clothes. Only for working out how it follows the bones."""
    d = join(torso(p), neck(p), 0.03)
    d = join(d, head(p), 0.02)
    d = join(d, arm(p), 0.03)
    d = join(d, hand(p), 0.008)
    d = join(d, leg(p), 0.03)
    return join(d, shoe(p), 0.02)


# ---- What is seen. Clothes are the body, only a little larger, and end at clean edges.

def shoe(p):
    q = side(p)
    heel, toe = np.array([ANKLE[0], -0.040, 0.050]), np.array([0.109, 0.142, 0.036])
    d = cone(q, heel, toe, 0.041, 0.037)
    d = join(d, ball(q, (0.110, 0.140, 0.030), (0.045, 0.066, 0.036)), 0.02)
    d = join(d, cone(q, ANKLE + [0.0, 0.0, 0.0], ANKLE + [0.0, -0.004, 0.035], 0.042, 0.042), 0.03)
    return cut(d, 0.012 - q[..., 2], 0.008)


def sole(p):
    q = side(p)
    flat = q.copy()
    flat[..., 2] = 0.0
    d = cone(flat, (0.100, -0.036, 0.0), (0.111, 0.140, 0.0), 0.0440, 0.0480)
    return cut(d, np.abs(q[..., 2] - 0.0115) - 0.0115, 0.007)


def shirt(p):
    q = side(p)
    d = torso(p) - 0.010
    d = join(d, leg(p) - 0.016, 0.03)
    d = join(d, cone(q, (0.0, -0.006, 0.880), (0.0, 0.0, 1.12), 0.184, 0.142, 0.80), 0.05)  # It hangs loose.
    end = SHOULDER + (ELBOW - SHOULDER) * 0.62
    sleeve = join(ball(q, SHOULDER, (0.066, 0.064, 0.066)), cone(q, SHOULDER, end + ARM * 0.05, 0.060, 0.056), 0.02)
    sleeve = cut(sleeve, plane(q, end, ARM), 0.006)
    d = join(d, sleeve, 0.028)
    d = cut(d, 0.905 - q[..., 2], 0.008)
    # The collar: a round opening for the neck
    across, along = np.array([1.0, 0.0, 0.0]), np.array([0.0, 0.94, -0.34])
    from_middle = q - np.array([0.0, 0.000, 1.468])
    u, v = np.einsum('...i,i->...', from_middle, across), np.einsum('...i,i->...', from_middle, along)
    w = np.einsum('...i,i->...', from_middle, np.cross(across, along))
    round_the_neck = np.sqrt(u ** 2 + (v * 0.92) ** 2)
    d = cut(d, -np.maximum(round_the_neck - 0.068, -w - 0.03 + 0.6 * np.maximum(-v, 0.0)), 0.006)
    return join(d, np.sqrt((round_the_neck - 0.0690) ** 2 + (w * 0.8) ** 2) - 0.0085, 0.010)


def trousers(p):
    q = side(p)
    legs = join(cone(q, HIP + [0.002, 0.0, 0.0], KNEE + [0.002, 0.0, 0.0], 0.083, 0.067), ball(q, (0.097, 0.014, 0.70), (0.076, 0.079, 0.18)), 0.05)
    legs = join(legs, cone(q, KNEE + [0.002, 0.0, 0.0], ANKLE + [0.003, 0.004, 0.0], 0.068, 0.058), 0.03)
    d = join(join(torso(p), leg(p), 0.03) - 0.007, legs, 0.03)
    d = cut(d, q[..., 2] - 0.98, 0.01)
    return cut(d, 0.093 - q[..., 2], 0.010)


def skin_head(p):
    return cut(join(head(p), neck(p), 0.022), 1.435 - p[..., 2], 0.01)


def skin_arms(p):
    q = side(p)
    start = SHOULDER + (ELBOW - SHOULDER) * 0.42
    return cut(join(arm(p), hand(p), 0.008), -plane(q, start, ARM), 0.01)


def hairdo(p):
    q = side(p)
    d = ball(q, (0.0, -0.006, 1.668), (0.0915, 0.1060, 0.1050))
    d = join(d, ball(q, (0.0, -0.050, 1.615), (0.0720, 0.0560, 0.0660)), 0.03)
    # Parted on one side, and combed up from the forehead
    d = join(d, ball(p, (-0.022, 0.066, 1.742), (0.0600, 0.0400, 0.0260)), 0.03)
    d = join(d, ball(p, (0.034, 0.058, 1.738), (0.0420, 0.0380, 0.0230)), 0.018)
    free = ball(q, (0.0, 0.122, 1.612), (0.0820, 0.1000, 0.1000))
    free = join(free, ball(q, (0.082, 0.030, 1.590), (0.0400, 0.0540, 0.0640)), 0.02)
    free = join(free, ball(q, (0.090, -0.010, 1.600), (0.0300, 0.0360, 0.0500)), 0.02)
    d = cut(d, -free, 0.012)
    return cut(d, 1.560 - q[..., 2] + q[..., 1] * 0.1, 0.01)


hair = grown(hairdo)


def on_face(shape, height):
    """Something flat that lies on the face, seen from the front as this shape."""
    def formula(p):
        q = side(p)
        flat = q.copy()
        flat[..., 1] = 0.0
        return cut(cut(face(p) - height, shape(flat), height), -face(p) - 0.004, 0.001)
    return grown(formula)


eyes = on_face(lambda q: ball(q, (0.0335, 0.0, 1.6430), (0.0088, 0.0088, 0.0130)), 0.0022)
brows = on_face(lambda q: join(cone(q, (0.0190, 0.0, 1.6690), (0.0340, 0.0, 1.6735), 0.0032, 0.0034),
                               cone(q, (0.0340, 0.0, 1.6735), (0.0490, 0.0, 1.6690), 0.0034, 0.0022), 0.004), 0.0030)
mouth = on_face(lambda q: join(cone(q, (0.0, 0.0, 1.5870), (0.0120, 0.0, 1.5882), 0.0022, 0.0021),
                               cone(q, (0.0120, 0.0, 1.5882), (0.0225, 0.0, 1.5930), 0.0021, 0.0015), 0.004), 0.0012)


# Name, formula, box around it, size of the cells it is found with, triangles, colour
PARTS = [
    ("Head", skin_head, ((-0.11, -0.12, 1.42), (0.11, 0.14, 1.79)), 0.0040, 1300, "skin"),
    ("Arms", skin_arms, ((-0.68, -0.09, 0.86), (0.68, 0.13, 1.40)), 0.0036, 1700, "skin"),
    ("Hair", hair, ((-0.12, -0.14, 1.53), (0.12, 0.14, 1.82)), 0.0045, 560, "hair"),
    ("Eyes", eyes, ((-0.055, 0.05, 1.625), (0.055, 0.12, 1.680)), 0.0013, 96, "eyes"),
    ("Brows", brows, ((-0.065, 0.05, 1.665), (0.065, 0.12, 1.700)), 0.0011, 100, "hair"),
    ("Mouth", mouth, ((-0.035, 0.05, 1.580), (0.035, 0.12, 1.610)), 0.0009, 80, "mouth"),
    ("Shirt", shirt, ((-0.42, -0.19, 0.87), (0.42, 0.19, 1.52)), 0.0060, 1500, "shirt"),
    ("Trousers", trousers, ((-0.23, -0.18, 0.06), (0.23, 0.18, 1.02)), 0.0060, 1300, "trousers"),
    ("Shoes", shoe, ((-0.17, -0.11, 0.0), (0.17, 0.23, 0.18)), 0.0045, 560, "shoes"),
    ("Soles", sole, ((-0.18, -0.11, -0.02), (0.18, 0.22, 0.04)), 0.0040, 260, "soles"),
]


def slope(formula, points, step=2e-4):
    """The direction in which the distance grows: the normal."""
    normals = np.stack([formula(points + step * axis) - formula(points - step * axis) for axis in np.eye(3)], -1)
    return normals / np.maximum(length(normals), 1e-12)[..., None]


def corner_normals(formula, points, triangles):
    """A normal for each corner of each triangle: that of the formula, but at an edge that of its own side."""
    at_points = slope(formula, points)
    corners = points[triangles]
    middle = corners.mean(1, keepdims=True)
    faces = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    faces /= np.maximum(length(faces), 1e-12)[:, None]
    normals = at_points[triangles]
    inwards = slope(formula, corners * 0.7 + middle * 0.3)
    fits = np.einsum('tci,ti->tc', normals, faces) > 0.75
    result = np.where(fits[..., None], normals, inwards)
    wrong = np.einsum('tci,ti->tc', result, faces) < 0.5
    return np.where(wrong[..., None], faces[:, None, :], result)


def find_surface(formula, low, high, cell):
    """Surface nets: one point in each cell that the surface goes through, then pulled onto it."""
    low, high = np.asarray(low, float), np.asarray(high, float)
    # Mirror the grid too, so that both halves become the same.
    counts = np.ceil((high - low) / cell).astype(int) + 1
    if abs(low[0] + high[0]) < 1e-9:
        half = int(np.ceil(high[0] / cell))
        xs = (np.arange(-half, half + 1)) * cell
    else:
        xs = low[0] + np.arange(counts[0]) * cell
    ys, zs = low[1] + np.arange(counts[1]) * cell, low[2] + np.arange(counts[2]) * cell
    values = np.empty((len(xs), len(ys), len(zs)))
    for start in range(0, len(xs), 32):
        x, y, z = np.meshgrid(xs[start:start + 32], ys, zs, indexing='ij')
        values[start:start + 32] = formula(np.stack([x, y, z], -1))
    inside = values < 0

    shape = np.array(values.shape)
    corners = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    sums, counted = np.zeros((*(shape - 1), 3)), np.zeros(shape - 1)
    def view(array, corner):
        return array[tuple(slice(c, s - 1 + c) for c, s in zip(corner, shape))]
    for a in corners:
        for axis in range(3):
            if a[axis]:
                continue
            b = tuple(1 if i == axis else c for i, c in enumerate(a))
            va, vb = view(values, a), view(values, b)
            crossed = (va < 0) != (vb < 0)
            t = np.where(crossed, va / np.where(crossed, va - vb, 1.0), 0.0)
            for i in range(3):
                sums[..., i] += np.where(crossed, a[i] + (t if i == axis else 0.0), 0.0)
            counted += crossed
    used = counted > 0
    numbers = np.full(used.shape, -1)
    numbers[used] = np.arange(used.sum())
    places = np.argwhere(used)
    points = np.stack([xs[places[:, 0]], ys[places[:, 1]], zs[places[:, 2]]], -1) + sums[used] / counted[used][:, None] * cell

    quads = []
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        first = [slice(1, -1)] * 3
        first[axis] = slice(0, -1)
        second = list(first)
        second[axis] = slice(1, None)
        a, b = inside[tuple(first)], inside[tuple(second)]
        where = np.argwhere(a != b)
        flips = a[a != b]
        where[:, u] += 1
        where[:, v] += 1
        around = []
        for du, dv in ((1, 1), (0, 1), (0, 0), (1, 0)):
            cellplace = where.copy()
            cellplace[:, u] -= du
            cellplace[:, v] -= dv
            around.append(numbers[tuple(cellplace.T)])
        faces = np.stack(around, -1)
        quads.append(np.where(flips[:, None], faces, faces[:, ::-1]))
    quads = np.concatenate(quads)

    for _ in range(4):
        points -= slope(formula, points) * np.clip(formula(points), -cell, cell)[:, None]
    return points, quads
