"""How the person moves: every motion as a formula that gives a pose for each moment.

Feet and hands are told where to be, and the legs and arms are bent to get there. So a foot on the
ground stays on the ground. Everything is measured in metres, seconds and degrees.

Coordinates are Blender's: X to the person's right, Y the way the person faces, Z up.
"""

import numpy as np

import Body

FRAMES_PER_SECOND = 30
WALK_SPEED, RUN_SPEED, CROUCH_SPEED = 1.4, 3.5, 1.1  # Metres per second

X, Y, Z = np.eye(3)


def turn(axis, degrees):
    """A turn around an axis, counterclockwise when the axis points at you."""
    axis = np.asarray(axis, float) / np.linalg.norm(axis)
    a = np.radians(degrees)
    k = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    return np.eye(3) + np.sin(a) * k + (1 - np.cos(a)) * k @ k


def lean(forward=0.0, right=0.0, left_turn=0.0):
    """Bent forward, to the right, and turned to the left."""
    return turn(Z, left_turn) @ turn(Y, right) @ turn(X, -forward)


def unit(v):
    return v / max(np.linalg.norm(v), 1e-9)


def frame(way, pole):
    way = unit(way)
    pole = unit(pole - way * way.dot(pole))
    return np.stack([way, pole, np.cross(way, pole)], -1)


def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3 - 2 * t)


class Rig:
    """The bones as they were made: where each one begins and ends, and what it hangs from."""

    BONES = [  # Name, parent, start, end
        ("Hips", None, (0, 0, 0.955), (0, 0, 1.055)),
        ("Spine", "Hips", (0, 0, 1.055), (0, 0, 1.210)),
        ("Chest", "Spine", (0, 0, 1.210), (0, -0.010, 1.455)),
        ("Neck", "Chest", (0, -0.010, 1.455), (0, 0, 1.550)),
        ("Head", "Neck", (0, 0, 1.550), (0, 0, 1.780)),
        ("Shoulder", "Chest", (0.025, -0.006, 1.425), Body.SHOULDER),
        ("UpperArm", "Shoulder", Body.SHOULDER, Body.ELBOW),
        ("LowerArm", "UpperArm", Body.ELBOW, Body.WRIST),
        ("Hand", "LowerArm", Body.WRIST, Body.WRIST + Body.HAND * 0.17),
        ("UpperLeg", "Hips", Body.HIP, Body.KNEE),
        ("LowerLeg", "UpperLeg", Body.KNEE, Body.ANKLE),
        ("Foot", "LowerLeg", Body.ANKLE, Body.BALL),
        ("Toes", "Foot", Body.BALL, (0.110, 0.200, 0.022)),
    ]
    BOTH_SIDES = ("Shoulder", "UpperArm", "LowerArm", "Hand", "UpperLeg", "LowerLeg", "Foot", "Toes")

    def __init__(self):
        self.bones = {}
        for name, parent, start, end in self.BONES:
            start, end = np.array(start, float), np.array(end, float)
            if name not in self.BOTH_SIDES:
                self.bones[name] = (parent, start, end)
                continue
            for letter, sign in (("L", -1), ("R", 1)):
                above = f"{parent}.{letter}" if parent in self.BOTH_SIDES else parent
                self.bones[f"{name}.{letter}"] = (above, start * [sign, 1, 1], end * [sign, 1, 1])

    def start(self, name):
        return self.bones[name][1]

    def way(self, name):
        return unit(self.bones[name][2] - self.bones[name][1])


RIG = Rig()


class Pose:
    """How far each bone is turned from how it was made, seen in the person's space, and where the hips are."""

    def __init__(self, hips=(0, 0, 0), hips_turn=np.eye(3), spine=np.eye(3), chest=np.eye(3), neck=np.eye(3), head=None):
        self.hips = RIG.start("Hips") + np.asarray(hips, float)
        t = self.turns = {"Hips": hips_turn}
        t["Spine"] = hips_turn @ spine
        t["Chest"] = t["Spine"] @ chest
        t["Neck"] = t["Chest"] @ neck
        t["Head"] = t["Neck"] if head is None else head  # The head is given in the person's space: people keep it level.
        self.places = {}
        for name, (parent, start, _) in RIG.bones.items():
            if name.startswith("Shoulder"):
                t[name] = t["Chest"]

    def place(self, name):
        """Where the bone begins."""
        parent, start, _ = RIG.bones[name]
        if parent is None:
            return self.hips
        return self.place(parent) + self.turns[parent] @ (start - RIG.start(parent))

    def _limb(self, upper, lower, end, pole, pole_made):
        """Turns two bones so that the second one ends at a point. The joint between them points to the pole."""
        a, b = self.place(upper), np.asarray(end, float)
        la = np.linalg.norm(RIG.bones[upper][2] - RIG.bones[upper][1])
        lb = np.linalg.norm(RIG.bones[lower][2] - RIG.bones[lower][1])
        way = b - a
        distance = np.clip(np.linalg.norm(way), abs(la - lb) + 1e-3, (la + lb) * 0.9985)
        way = unit(way)
        side = unit(pole - way * way.dot(pole))
        along = (la * la - lb * lb + distance * distance) / (2 * distance)
        joint = a + way * along + side * np.sqrt(max(la * la - along * along, 0.0))
        self.turns[upper] = frame(joint - a, side) @ frame(RIG.way(upper), pole_made).T
        self.turns[lower] = frame(a + way * distance - joint, side) @ frame(RIG.way(lower), pole_made).T

    def leg(self, letter, ankle, pitch=0.0, out=0.0, toes=None, knee=None):
        """The ankle goes to a point. The pitch lifts the toes, and out turns the foot outwards."""
        sign = 1 if letter == "R" else -1
        heading = turn(Z, -out * sign)
        pole = heading @ Y if knee is None else np.asarray(knee, float)
        self._limb(f"UpperLeg.{letter}", f"LowerLeg.{letter}", ankle, pole, Y)
        self.turns[f"Foot.{letter}"] = heading @ turn(X, pitch)
        self.turns[f"Toes.{letter}"] = heading @ turn(X, pitch if toes is None else toes)

    def arm(self, letter, swing=0.0, spread=8.0, twist=0.0, elbow=12.0, wrist=0.0, raised=0.0, space=None):
        """swing is forward, spread to the side, twist turns the elbow outwards, and wrist bends the hand to the palm."""
        sign = 1 if letter == "R" else -1
        chest = self.turns["Chest"] if space is None else space
        self.turns[f"Shoulder.{letter}"] = self.turns["Chest"] @ turn(Y, -raised * sign)
        out = np.radians(spread)
        way = turn(X, swing) @ np.array([np.sin(out) * sign, 0, -np.cos(out)])
        pole = turn(way, twist * sign) @ turn(X, swing) @ Y
        pole = unit(pole - way * way.dot(pole))
        lower = np.cos(np.radians(elbow)) * way + np.sin(np.radians(elbow)) * pole
        lower_pole = np.cos(np.radians(elbow)) * pole - np.sin(np.radians(elbow)) * way
        self.turns[f"UpperArm.{letter}"] = chest @ frame(way, pole) @ frame(RIG.way(f"UpperArm.{letter}"), Y).T
        self.turns[f"LowerArm.{letter}"] = chest @ frame(lower, lower_pole) @ frame(RIG.way(f"LowerArm.{letter}"), Y).T
        palm = turn(chest @ lower_pole, wrist * sign)
        self.turns[f"Hand.{letter}"] = palm @ self.turns[f"LowerArm.{letter}"]

    def reach(self, letter, wrist, elbow, fingers, thumb, raised=0.0):
        """The wrist goes to a point, with the elbow towards one direction, and the fingers and thumb in others."""
        sign = 1 if letter == "R" else -1
        self.turns[f"Shoulder.{letter}"] = self.turns["Chest"] @ turn(Y, -raised * sign)
        # An arm bends the other way than a leg: away from where the thumb is.
        self._limb(f"UpperArm.{letter}", f"LowerArm.{letter}", wrist, np.asarray(elbow, float), -Y)
        self.turns[f"Hand.{letter}"] = frame(np.asarray(fingers, float), np.asarray(thumb, float)) @ frame(RIG.way(f"Hand.{letter}"), Y).T


# ---- Walking and running

ANKLE_HEIGHT = Body.ANKLE[2]
HEEL, BALL = np.array([0, -0.050, -ANKLE_HEIGHT]), np.array([0, 0.140, -ANKLE_HEIGHT])  # Seen from the ankle


def foot_on_ground(y, pitch):
    """The ankle of a foot whose sole would stand at y, rolled up on its heel (above 0) or on its ball."""
    pivot = HEEL if pitch > 0 else BALL
    return np.array([0, y, ANKLE_HEIGHT]) + pivot - turn(X, pitch) @ pivot


def through(times, values, t):
    """A smooth line through points, at the time t."""
    times, values = np.asarray(times, float), np.asarray(values, float)
    slopes = np.zeros_like(values)
    slopes[1:-1] = ((values[2:] - values[:-2]).T / (times[2:] - times[:-2])).T
    slopes[0] = (values[1] - values[0]) / (times[1] - times[0])
    slopes[-1] = (values[-1] - values[-2]) / (times[-1] - times[-2])
    i = int(np.clip(np.searchsorted(times, t, 'right') - 1, 0, len(times) - 2))
    return hermite(values[i], slopes[i], values[i + 1], slopes[i + 1], times[i + 1] - times[i], (t - times[i]) / (times[i + 1] - times[i]))


def hermite(a, slope_a, b, slope_b, length, s):
    s = np.clip(s, 0, 1)
    return a * (2 * s**3 - 3 * s**2 + 1) + slope_a * length * (s**3 - 2 * s**2 + s) + b * (3 * s**2 - 2 * s**3) + slope_b * length * (s**3 - s**2)


def step(p, stance, begin, travel, strike, flat_until, flat_from, push, high):
    """Where one ankle is (y, z) and how the foot is pitched. p is the share of its round, and it touches down at 0."""
    def on_ground(p):
        if p < flat_until:
            pitch = strike * (1 - smooth(p / flat_until))
        elif p > flat_from:
            pitch = -push * smooth((p - flat_from) / (stance - flat_from) * 0.75) / smooth(0.75)
        else:
            pitch = 0.0
        return np.append(foot_on_ground(begin - travel * p, pitch)[1:], pitch)

    if p <= stance:
        return on_ground(p)
    # In the air: from how it left the ground to how it will touch it, over a point in between
    e = 1e-3
    leave, land = on_ground(stance), on_ground(0.0)
    leaving, landing = (leave - on_ground(stance - e)) / e, (on_ground(e) - land) / e
    landing[2] = 0.0
    times = np.array([stance, *[stance + (1 - stance) * share for share, *_ in high], 1.0])
    points = np.array([leave, *[np.array(point) for _, *point in high], land])
    i = int(np.clip(np.searchsorted(times, p, 'right') - 1, 0, len(times) - 2))
    slopes = np.zeros_like(points)
    slopes[1:-1] = (points[2:] - points[:-2]) / (times[2:] - times[:-2])[:, None]
    slopes[0], slopes[-1] = leaving * [0.6, 1.0, 1.0], landing * [1.0, 0.3, 1.0]
    return hermite(points[i], slopes[i], points[i + 1], slopes[i + 1], times[i + 1] - times[i], (p - times[i]) / (times[i + 1] - times[i]))


def wave(p, shift=0.0):
    """1 at the shift, -1 half a round later."""
    return np.cos(2 * np.pi * (p - shift))


def walk(p):
    """One round: the left foot touches down at 0 and the right one at a half."""
    length = 32 / FRAMES_PER_SECOND
    height = -0.047 - 0.017 * wave(2 * p, 0.10)
    sway = -0.020 * wave(p, 0.31)
    pose = Pose(
        hips=(sway, 0.0, height),
        hips_turn=lean(4, -2.5 * wave(p, 0.27), -6 * wave(p, 0.02)),
        spine=lean(0, 1.5 * wave(p, 0.27), 5 * wave(p, 0.03)),
        chest=lean(1, 1.0 * wave(p, 0.27), 6 * wave(p, 0.04)),
        neck=lean(-2),
        head=lean(1.0 + 0.8 * wave(2 * p, 0.15), 0, -1.0 * wave(p, 0.05)))
    for letter, shift, sign in (("L", 0.0, -1), ("R", 0.5, 1)):
        q = (p - shift) % 1.0
        y, z, pitch = step(q, 0.62, 0.355, WALK_SPEED * length, 20, 0.10, 0.36, 48,
                           [(0.30, -0.235, 0.190, -44), (0.62, 0.120, 0.112, -4), (0.86, 0.350, 0.122, 19)])
        toes = 0.0 if 0.30 < q < 0.62 else min(pitch + (30 * (1 - smooth((q - 0.62) / 0.12)) if q > 0.6 else 0), pitch + 30)
        pose.leg(letter, (sign * 0.078, y, z), pitch, out=6, toes=toes if pitch < 0 else pitch)
        swing = wave(q, 0.54)
        pose.arm(letter, swing=2 + 23 * swing, spread=9, twist=-14 + 4 * swing, elbow=19 + 10 * wave(q, 0.60), wrist=6)
    return pose


def run(p):
    length = 21 / FRAMES_PER_SECOND
    height = -0.060 - 0.040 * wave(2 * p, 0.33)
    pose = Pose(
        hips=(-0.010 * wave(p, 0.17), 0.01, height),
        hips_turn=lean(11, -3 * wave(p, 0.15), -8 * wave(p, 0.95)),
        spine=lean(2, 1.5 * wave(p, 0.15), 7 * wave(p, 0.95)),
        chest=lean(3, 1.5 * wave(p, 0.15), 11 * wave(p, 0.96)),
        neck=lean(-5),
        head=lean(3 + 1.5 * wave(2 * p, 0.40), 0, 0))
    for letter, shift, sign in (("L", 0.0, -1), ("R", 0.5, 1)):
        q = (p - shift) % 1.0
        y, z, pitch = step(q, 0.34, 0.265, RUN_SPEED * length, 7, 0.06, 0.14, 55,
                           [(0.26, -0.440, 0.420, -82), (0.48, -0.150, 0.475, -62), (0.72, 0.270, 0.300, -14), (0.90, 0.370, 0.150, 9)])
        toes = 0.0 if 0.14 < q < 0.34 else pitch + (35 * (1 - smooth((q - 0.34) / 0.15)) if q > 0.3 else 0)
        pose.leg(letter, (sign * 0.058, y, z), pitch, out=4, toes=toes if pitch < 0 else pitch)
        swing = wave(q, 0.50)
        pose.arm(letter, swing=-6 + 42 * swing, spread=13, twist=-22 - 8 * swing, elbow=88 + 16 * wave(q, 0.45), wrist=4, raised=2)
    return pose


def crouch_walk(p):
    """Bent low, under something: short steps, and the hips hardly go up and down."""
    length = 32 / FRAMES_PER_SECOND
    pose = Pose(
        hips=(-0.022 * wave(p, 0.31), -0.075, -0.350 - 0.012 * wave(2 * p, 0.10)),
        hips_turn=lean(40, -2.0 * wave(p, 0.27), -7 * wave(p, 0.02)),
        spine=lean(12, 1.0 * wave(p, 0.27), 5 * wave(p, 0.03)),
        chest=lean(14, 1.0 * wave(p, 0.27), 6 * wave(p, 0.04)),
        neck=lean(-22),
        head=lean(12 + 0.8 * wave(2 * p, 0.15), 0, -1.0 * wave(p, 0.05)))
    for letter, shift, sign in (("L", 0.0, -1), ("R", 0.5, 1)):
        q = (p - shift) % 1.0
        y, z, pitch = step(q, 0.64, 0.330, CROUCH_SPEED * length, 9, 0.10, 0.40, 36,
                           [(0.30, -0.200, 0.180, -34), (0.62, 0.110, 0.130, -6), (0.86, 0.320, 0.110, 9)])
        toes = 0.0 if 0.40 < q < 0.64 else pitch + (22 * (1 - smooth((q - 0.64) / 0.12)) if q > 0.6 else 0)
        pose.leg(letter, (sign * 0.092, y, z), pitch, out=8, toes=toes if pitch < 0 else pitch)
        swing = wave(q, 0.54)
        pose.arm(letter, swing=70 + 15 * swing, spread=13, twist=-16, elbow=42 + 8 * wave(q, 0.60), wrist=6)
    return pose


# ---- Standing

def crouch(p):
    """Bent low and waiting, one foot a little ahead."""
    b = 0.5 - 0.5 * np.cos(4 * np.pi * p)
    s = np.sin(2 * np.pi * p)
    pose = Pose(
        hips=(0.008 * s, -0.095, -0.385 + 0.004 * b),
        hips_turn=lean(41, -0.8 * s, 1.0 * s),
        spine=lean(12 + 0.6 * b, 0.5 * s, 0),
        chest=lean(14 - 1.8 * b, 0.3 * s, 0),
        neck=lean(-22),
        head=lean(11 + 0.8 * np.sin(2 * np.pi * p + 0.7), 0.4 * s, 4 * np.sin(2 * np.pi * p + 0.4)))
    for letter, sign, ahead in (("L", -1, 0.11), ("R", 1, -0.13)):
        pose.leg(letter, (sign * 0.115, Body.ANKLE[1] + ahead, ANKLE_HEIGHT), out=12)
        pose.arm(letter, swing=74 - 0.8 * b, spread=14 + 0.8 * b, twist=-16, elbow=44 + 1.5 * b, wrist=7, raised=0.7 * b)
    return pose


def stand(p, breath=1.0, sway=1.0):
    """Four seconds of doing nothing: breathing, and the weight goes a little from side to side."""
    b = 0.5 - 0.5 * np.cos(4 * np.pi * p)  # Twice in the round
    s = np.sin(2 * np.pi * p) * sway
    pose = Pose(
        hips=(0.014 * s, 0.004 * np.sin(4 * np.pi * p + 1), -0.012 + 0.002 * b),
        hips_turn=lean(1, -1.2 * s, 1.5 * s),
        spine=lean(-0.5 + 0.6 * b * breath, 0.8 * s, -0.8 * s),
        chest=lean(1.5 - 1.8 * b * breath, 0.6 * s, -0.8 * s),
        neck=lean(1),
        head=lean(1.0 + 0.8 * np.sin(2 * np.pi * p + 0.7), 0.6 * s, 3.5 * np.sin(2 * np.pi * p + 0.4)))
    for letter, sign in (("L", -1), ("R", 1)):
        pose.leg(letter, (sign * 0.100, Body.ANKLE[1], ANKLE_HEIGHT), out=9)
        pose.arm(letter, swing=2 - 0.8 * b, spread=9.5 + 0.8 * b, twist=-14, elbow=14 + 1.5 * b, wrist=7, raised=0.7 * b)
    return pose


def waving(p):
    """Two waves in the round. Made for the right arm; the rest just stands there."""
    pose = stand(p * 0.0)
    side = np.sin(4 * np.pi * p)
    pose.turns["Head"] = lean(-1, 3 + 1.5 * side, -4)
    pose.arm("R", swing=8, spread=92 + 3 * side, twist=0, elbow=20, raised=9)
    # The upper arm points to the side, and the forearm goes to and fro above it.
    upper = unit(np.array([0.93, 0.22, -0.10 + 0.05 * side]))
    lower = unit(np.array([0.10 + 0.36 * side, 0.20, 1.0]))
    chest = pose.turns["Chest"]
    pose.turns["UpperArm.R"] = chest @ frame(upper, lower) @ frame(RIG.way("UpperArm.R"), Y).T
    lower_frame = frame(lower, np.array([-1.0, 0.10, 0.10]))  # The palm looks forward, so the thumb points inwards.
    pose.turns["LowerArm.R"] = chest @ lower_frame @ frame(RIG.way("LowerArm.R"), Y).T
    late = np.sin(4 * np.pi * p - 0.7)
    hand = unit(np.array([0.10 + 0.60 * late, 0.16, 1.0]))
    pose.turns["Hand.R"] = chest @ frame(hand, np.array([-1.0, 0.10, 0.10])) @ frame(RIG.way("Hand.R"), Y).T
    return pose


def in_the_air(p):
    """One leg drawn up, the arms out for balance. It moves slowly, for as long as the jump takes."""
    s, c = np.sin(2 * np.pi * p), np.cos(2 * np.pi * p)
    pose = Pose(hips=(0, 0, 0.0), hips_turn=lean(8 + 1.0 * s, 0, -5), spine=lean(3 + 1.5 * c, 0, 3), chest=lean(1, 0, 4),
                neck=lean(-4), head=lean(3 + 1.5 * s))
    pose.leg("L", (-0.085, 0.165 + 0.018 * s, 0.415 + 0.012 * c), pitch=-18 + 4 * c, out=5, toes=-12)
    pose.leg("R", (0.090, -0.235 + 0.022 * c, 0.255 + 0.014 * s), pitch=-52 + 4 * s, out=5, toes=-42)
    pose.arm("L", swing=-18 + 4 * c, spread=48 + 5 * s, twist=-25, elbow=38 + 4 * c, raised=6)
    pose.arm("R", swing=34 + 4 * s, spread=42 + 5 * c, twist=-20, elbow=48 + 4 * s, raised=6)
    return pose


# ---- Getting up. A list of moments, each with what the body does, and smooth lines between them.

def between(moments, t):
    """The numbers of all moments at the time t."""
    times = [moment[0] for moment in moments]
    result = {}
    for key in moments[0][1]:
        values = np.array([moment[1][key] for moment in moments], float)
        # Not past a value that stays the same, or a foot on the ground would slide.
        i = int(np.clip(np.searchsorted(times, t, 'right') - 1, 0, len(times) - 2))
        slopes = np.zeros_like(values)
        for k in range(1, len(times) - 1):
            before = (values[k] - values[k - 1]) / (times[k] - times[k - 1])
            after = (values[k + 1] - values[k]) / (times[k + 1] - times[k])
            slopes[k] = np.where(before * after > 0, 2 * before * after / np.where(before * after > 0, before + after, 1), 0)
        length = times[i + 1] - times[i]
        result[key] = hermite(values[i], slopes[i], values[i + 1], slopes[i + 1], length, (t - times[i]) / length)
    return result


STANDING = dict(hips=(0, 0.004 * np.sin(1), -0.012), lean=1, back=1.0, neck=1, look=1.6,
                left=(-0.100, Body.ANKLE[1], ANKLE_HEIGHT), right=(0.100, Body.ANKLE[1], ANKLE_HEIGHT), pitch_l=0, pitch_r=0, out=9,
                knee_l=(-0.16, 1, 0), knee_r=(0.16, 1, 0), hang_l=1, hang_r=1,
                hand_l=(-0.29, 0.05, 0.85), hand_r=(0.29, 0.05, 0.85), elbow=(0.5, -1, 0), fingers=(0.2, 0.9, -0.2), thumb=(-1, 0.2, 0))


def moment(time, **changes):
    return time, {**STANDING, **changes}


HIPS = RIG.start("Hips")[2]

# Lying on the back with the feet in front. The feet are drawn in and then stay where they are.
FROM_BACK = [
    moment(0.00, hips=(0, -0.470, 0.115 - HIPS), lean=-88, back=0, neck=0, look=-84, left=(-0.13, 0.345, 0.085), right=(0.13, 0.330, 0.085), pitch_l=62, pitch_r=62, out=16, knee_l=(-0.25, 0, 1), knee_r=(0.25, 0, 1),
           hang_l=0, hang_r=0, hand_l=(-0.33, -0.53, 0.050), hand_r=(0.33, -0.53, 0.050), elbow=(0.9, -0.3, -0.3), fingers=(0.25, 1, -0.05), thumb=(-1, 0.25, 0)),
    moment(0.45, hips=(0, -0.462, 0.118 - HIPS), lean=-72, back=22, neck=10, look=-34, left=(-0.12, 0.130, 0.120), right=(0.12, 0.240, 0.100), pitch_l=30, pitch_r=45, out=12, knee_l=(-0.20, 0, 1), knee_r=(0.20, 0, 1),
           hang_l=0, hang_r=0, hand_l=(-0.34, -0.66, 0.045), hand_r=(0.34, -0.66, 0.045), elbow=(0.7, -1, 0.1), fingers=(0.5, 0.8, -0.05), thumb=(-1, 0.6, 0)),
    moment(0.85, hips=(0, -0.430, 0.125 - HIPS), lean=-36, back=30, neck=8, look=-2, left=(-0.11, -0.010, ANKLE_HEIGHT), right=(0.11, 0.020, 0.095), pitch_l=0, pitch_r=8, out=10, knee_l=(-0.20, 0.15, 1), knee_r=(0.20, 0.15, 1),
           hang_l=0, hang_r=0, hand_l=(-0.32, -0.62, 0.040), hand_r=(0.32, -0.62, 0.040), elbow=(0.6, -1, 0.2), fingers=(0.6, 0.6, -0.05), thumb=(-0.8, 0.8, 0)),
    moment(1.15, hips=(0, -0.345, 0.235 - HIPS), lean=8, back=30, neck=-5, look=10, left=(-0.105, Body.ANKLE[1], ANKLE_HEIGHT), right=(0.105, Body.ANKLE[1], ANKLE_HEIGHT), knee_l=(-0.20, 0.8, 0.8), knee_r=(0.20, 0.8, 0.8),
           hang_l=0.0, hang_r=0.0, hand_l=(-0.32, -0.46, 0.100), hand_r=(0.32, -0.46, 0.100), elbow=(0.6, -1, 0.1), fingers=(0.5, 0.6, -0.5), thumb=(-0.8, 0.8, 0)),
    moment(1.50, hips=(0, -0.190, 0.480 - HIPS), lean=38, back=22, neck=-16, look=16, hang_l=0.8, hang_r=0.8, hand_l=(-0.28, 0.20, 0.45), hand_r=(0.28, 0.20, 0.45)),
    moment(1.95, hips=(0, -0.050, 0.800 - HIPS), lean=22, back=10, neck=-8, look=9),
    moment(2.40),
]

# Lying on the front. The arms push, one knee comes forward, and the other foot follows.
FROM_FRONT = [
    moment(0.00, hips=(0, -0.420, 0.110 - HIPS), lean=88, back=-2, neck=-4, look=80, left=(-0.13, -1.230, 0.095), right=(0.13, -1.215, 0.095), pitch_l=-82, pitch_r=-82, out=6,
           knee_l=(-0.3, 0, -1), knee_r=(0.3, 0, -1), hang_l=0, hang_r=0, hand_l=(-0.30, 0.130, 0.045), hand_r=(0.30, 0.130, 0.045), elbow=(0.8, -0.8, 0.5), fingers=(0.05, 1, -0.03), thumb=(-1, 0.05, 0)),
    moment(0.50, hips=(0, -0.440, 0.250 - HIPS), lean=66, back=-10, neck=-20, look=30, left=(-0.12, -1.140, 0.130), right=(0.12, -1.140, 0.130), pitch_l=-62, pitch_r=-62, out=5,
           knee_l=(-0.1, 0.2, -1), knee_r=(0.1, 0.2, -1), hang_l=0, hang_r=0, hand_l=(-0.28, 0.130, 0.040), hand_r=(0.28, 0.130, 0.040), elbow=(0.6, -1, 0.3), fingers=(0.05, 1, -0.03), thumb=(-1, 0.05, 0)),
    moment(0.95, hips=(0, -0.430, 0.490 - HIPS), lean=66, back=12, neck=-24, look=26, left=(-0.11, -0.720, 0.190), right=(0.11, -0.860, 0.130), pitch_l=-40, pitch_r=-60, out=5,
           knee_l=(-0.15, 1, -0.6), knee_r=(0.1, 0.5, -1), hang_l=0, hang_r=0, hand_l=(-0.26, 0.130, 0.040), hand_r=(0.26, 0.130, 0.040), elbow=(0.6, -1, 0.3), fingers=(0.05, 1, -0.03), thumb=(-1, 0.05, 0)),
    moment(1.30, hips=(0, -0.330, 0.560 - HIPS), lean=60, back=22, neck=-24, look=24, left=(-0.10, Body.ANKLE[1], ANKLE_HEIGHT), right=(0.105, -0.700, 0.135), pitch_l=0, pitch_r=-56, out=6,
           knee_l=(-0.25, 1, 0.2), knee_r=(0.15, 1, -0.4), hang_l=0, hang_r=0, hand_l=(-0.25, 0.140, 0.070), hand_r=(0.25, 0.130, 0.040), elbow=(0.6, -1, 0.3), fingers=(0.05, 1, -0.1), thumb=(-1, 0.05, 0)),
    moment(1.65, hips=(0, -0.200, 0.630 - HIPS), lean=42, back=20, neck=-16, look=16, right=(0.105, -0.270, 0.220), pitch_r=-32,
           knee_l=(-0.2, 1, 0), knee_r=(0.15, 1, 0), hang_l=0.7, hang_r=0.6, hand_l=(-0.25, 0.20, 0.42), hand_r=(0.25, 0.16, 0.30)),
    moment(1.98, hips=(0, -0.070, 0.820 - HIPS), lean=20, back=10, neck=-8, look=8, right=(0.100, Body.ANKLE[1], ANKLE_HEIGHT), pitch_r=0),
    moment(2.40),
]


def get_up(moments, t):
    m = between(moments, t)
    pose = Pose(hips=m["hips"], hips_turn=lean(m["lean"]), spine=lean(m["back"] * 0.55 - 0.05), chest=lean(m["back"] * 0.45 + 0.05), neck=lean(m["neck"]), head=lean(m["look"]))
    for letter, side in (("L", "l"), ("R", "r")):
        sign = 1 if letter == "R" else -1
        foot = m["left" if letter == "L" else "right"]
        pitch = float(m[f"pitch_{side}"])
        # The toes stay flat on the ground when the foot stands on its ball.
        toes = pitch if pitch >= 0 or foot[2] > 0.2 else min(0.0, pitch + 60)
        pose.leg(letter, foot, pitch, out=float(m["out"]), toes=toes, knee=m[f"knee_{side}"])
        hang = smooth(float(m[f"hang_{side}"]))
        mirror = np.array([sign, 1, 1])
        if hang < 1:
            pose.reach(letter, m[f"hand_{side}"], m["elbow"] * mirror, m["fingers"] * mirror, m["thumb"] * mirror)
        if hang > 0:
            pushed = {name: pose.turns[f"{name}.{letter}"] for name in ("Shoulder", "UpperArm", "LowerArm", "Hand")} if hang < 1 else None
            pose.arm(letter, swing=2, spread=9.5, twist=-14, elbow=14, wrist=7, space=lean(0) if hang < 1 else None)
            if pushed:
                for name, held in pushed.items():
                    pose.turns[f"{name}.{letter}"] = mix(held, pose.turns[f"{name}.{letter}"], hang)
    return pose


def mix(a, b, share):
    """A turn between two others."""
    difference = a.T @ b
    angle = np.arccos(np.clip((np.trace(difference) - 1) / 2, -1, 1))
    if angle < 1e-5:
        return b
    axis = np.array([difference[2, 1] - difference[1, 2], difference[0, 2] - difference[2, 0], difference[1, 0] - difference[0, 1]])
    if np.linalg.norm(axis) < 1e-6:
        return b if share > 0.5 else a
    return a @ turn(axis, np.degrees(angle) * share)


# Name, how many frames until its end, and the pose at a share of it from 0 to 1. The first seven go round and round.
MOTIONS = [
    ("Idle", 120, stand),
    ("Walk", 32, walk),
    ("Run", 21, run),
    ("Jump", 45, in_the_air),
    ("Wave", 36, waving),
    ("Crouch", 120, crouch),
    ("CrouchWalk", 32, crouch_walk),
    ("GetUpFromBack", 72, lambda p: get_up(FROM_BACK, p * 2.4)),
    ("GetUpFromFront", 72, lambda p: get_up(FROM_FRONT, p * 2.4)),
]
