"""The workshop of the sounds: noise and filters, things that ring, crack, creak and drip, voices, rooms, and loudness.

A sound is an array of numbers, 44100 of them per second: (samples) for mono, (2, samples) for stereo. A loop is
calculated on a circle: what still rings at its end goes on at its beginning, so nobody hears where it starts again.
"""

import math
import wave

import numpy as np
from scipy.fft import irfft, next_fast_len, rfft, rfftfreq
from scipy.interpolate import PchipInterpolator
from scipy.signal import lfilter

RATE = 44100      # Everything is calculated at this rate. The files may have a lower one.
AIR = 343.0       # Metres that sound travels in a second


# ---------------------------------------------------------------- Lines: how something changes over time

def clock(length):
    """The time of every sample, in seconds"""
    return np.arange(round(length * RATE)) / RATE


def curve(t, *points, loop=None):
    """A smooth line through points of (time, value) that never goes beyond them. loop: after how many seconds it repeats."""
    x, y = np.array(points, float).T
    if loop:
        x, y = np.concatenate([x - loop, x, x + loop]), np.concatenate([y, y, y])
    return np.clip(PchipInterpolator(x, y)(np.clip(t, x[0], x[-1])), y.min(), y.max())


def pitches(t, *points, loop=None):
    """The same for pitches in Hz: a step of a third is as large above as it is below."""
    return np.exp(curve(t, *[(time, math.log(value)) for time, value in points], loop=loop))


def drift(n, speed, rng):
    """A line that wanders around 0, about as far as 1, speed times per second. Its end fits its beginning."""
    few = min(n, max(int(40 * speed * n / RATE), 32))       # So slow a line does not need every sample.
    k = np.arange(1, max(min(int(3 * speed * n / RATE) + 2, few // 2), 3))
    spectrum = np.zeros(few // 2 + 1, complex)
    spectrum[k] = (rng.standard_normal(len(k)) + 1j * rng.standard_normal(len(k))) * np.exp(-0.5 * (k * RATE / n / speed) ** 2)
    line = irfft(spectrum, few)
    return stretch(line / max(line.std(), 1e-12), n)


def restless(n, speed, depth, rng, least=0.05, most=3.0):
    """A line that wanders around 1. Whatever is multiplied by it stops sounding like a machine."""
    return np.clip(1 + depth * drift(n, speed, rng), least, most)


def stretch(line, n):
    """The same line with n points. Its end leads to its beginning."""
    return line if len(line) == n else np.interp(np.arange(n) * (len(line) / n), np.arange(len(line) + 1), np.append(line, line[0]))


def blow(t, at, rise, fall):
    """How strong a blow is over time: it grows during rise, then sinks to a third every fall seconds."""
    up = np.clip((t - at) / rise, 0, 1)
    return up * up * (3 - 2 * up) * np.exp(-np.maximum(t - at - rise, 0) / fall)


def swell(t, start, top, end, power=1.0):
    """From nothing to 1 and back, without corners"""
    up, down = np.clip((t - start) / (top - start), 0, 1), np.clip((end - t) / (end - top), 0, 1)
    return (np.sin(up * math.pi / 2) ** 2 * np.sin(down * math.pi / 2) ** 2) ** power


def flutter(n, speed, depth, rng):
    """Loose skin in a stream of air: loudness that dips again and again, never in quite the same rhythm"""
    phase = np.cumsum(speed * (1 + 0.22 * drift(n, 3.0, rng))) / RATE
    whole = max(round(phase[-1]), 1)
    dips = (0.5 + 0.5 * np.cos(2 * math.pi * phase * whole / phase[-1])) ** 1.7
    return 1 - np.clip(depth * (1 + 0.45 * drift(n, 2.0, rng)), 0, 0.95) * dips


# ---------------------------------------------------------------- Filters: a complex gain for every frequency f

def low(f, cut, poles=2):
    """Lets through what is below cut."""
    s, gain = 1j * np.asarray(f) / cut, 1.0
    for k in range(poles):
        gain = gain / (s - np.exp(1j * math.pi * (2 * k + poles + 1) / (2 * poles)))
    return gain


def high(f, cut, poles=2):
    """Lets through what is above cut."""
    return low(-cut * cut / np.maximum(f, 1e-3), cut, poles)


def bell(f, center, width):
    """Lets through what is around center."""
    f = np.maximum(f, 1e-3)
    return 1 / (1 + 1j * (f / center - center / f) * center / width)


def bells(f, centers, widths, gains):
    """Several of them next to each other: a wooden board, a door, a body"""
    return sum(g * bell(f, c, w) for c, w, g in zip(centers, widths, gains))


def through(x, response, loop=False):
    """Sends a sound through a filter that stays the same."""
    n = x.shape[-1]
    size = n if loop else next_fast_len(n + min(n, RATE // 2) + 64)
    f = rfftfreq(size, 1 / RATE)
    if len(f) > 65537:      # Filters are smooth lines, so steps of a third of a Hz are enough.
        few = np.linspace(0, RATE / 2, 65537)
        gain = np.asarray(response(few), complex)
        gain = np.interp(f, few, gain.real) + 1j * np.interp(f, few, gain.imag)
    else:
        gain = response(f)
    return irfft(rfft(x, size) * gain, size)[..., :n]


def moving(x, response, loop=False, frame=1024, ring=4):
    """Sends a sound through a filter that changes. response(t, f): gains for the times t (rows) and the frequencies f."""
    n, hop = len(x), frame // 4
    size = next_fast_len(frame * ring)
    window = 0.5 - 0.5 * np.cos(2 * math.pi * np.arange(frame) / frame)
    starts = np.arange(0, n, hop) if loop else np.arange(hop - frame, n, hop)
    front = 0 if loop else frame
    padded = np.concatenate([x, x[:frame]]) if loop else np.concatenate([np.zeros(front), x, np.zeros(frame)])
    # The windows add up to 1 everywhere, also where the last one of a loop meets the first.
    total = np.zeros(len(padded) + frame)
    for start in starts + front:
        total[start:start + frame] += window
    if loop:
        total[:frame] += total[n:n + frame]
        total[n:n + frame] = total[:frame]
    f, out = rfftfreq(size, 1 / RATE), np.zeros(len(padded) + size)
    padded = padded / np.maximum(total[:len(padded)], 1e-9)
    so_far = np.concatenate([[0], np.cumsum(np.abs(padded))])
    starts = starts[so_far[starts + front + frame] > so_far[starts + front]]       # Silence stays silence.
    for block in np.array_split(starts, max(len(starts) // 24, 1)):       # Small blocks stay in the cache.
        pieces = np.stack([padded[s + front:s + front + frame] for s in block]) * window
        pieces = irfft(rfft(pieces.astype(np.float32), size) * response((block + frame / 2) / RATE, f), size)
        for start, piece in zip(block + front, pieces):
            out[start:start + size] += piece
    return fold(out, n) if loop else out[front:front + n]


def rushing(t, center, width, rng, loop=False, **how):
    """A rush of air around a pitch that moves. center: Hz for every sample"""
    return moving(rng.standard_normal(len(t)), lambda s, f: bell(f[None], np.interp(s, t, center)[:, None], width), loop, **how)


def fold(x, n):
    """Lays what is longer than the loop on its beginning again."""
    out = np.zeros(n)
    for start in range(0, len(x), n):
        piece = x[start:start + n]
        out[:len(piece)] += piece
    return out


def convolve(x, answer, loop=False):
    """Every sample of x sets off the whole answer."""
    n = x.shape[-1]
    if loop:
        answer = fold(answer, n) if answer.ndim == 1 else np.stack([fold(a, n) for a in answer])
    size = n if loop else next_fast_len(n + answer.shape[-1])
    return irfft(rfft(x, size) * rfft(answer, size), size)[..., :n]


# ---------------------------------------------------------------- Mixing

def peak(x):
    """Its highest point becomes 1."""
    return x / max(np.abs(x).max(), 1e-12)


def even(x):
    """As loud on average as a sound of 0.25"""
    return x * 0.25 / max(np.sqrt(np.mean(x * x)), 1e-12)


def db(value):
    """Decibels as a factor: -6 is half as high, -20 is a tenth."""
    return 10 ** (value / 20)


def mix(*layers):
    """layers: (sound, dB). Each is first made equally high, so the numbers say how they stand to each other. None: without it"""
    return sum(peak(x) * db(gain) for x, gain in layers if gain is not None)


def put(out, x, at, gain=1.0):
    """Adds a short sound to a long one, at a time in seconds. What does not fit is left out."""
    start = round(at * RATE)
    skip = max(-start, 0)
    piece = x[skip:max(len(out) - start, 0)]
    out[start + skip:start + skip + len(piece)] += piece * gain
    return out


def level(x, loud, share=1.0, seconds=0.12, loop=False):
    """Makes a sound as loud as loud says, at every moment. A mouth that closes swallows sound, which would spoil the line.
    share: 0 leaves it as it is."""
    def calm(power):
        return np.maximum(through(power, lambda f: np.exp(-0.5 * (math.pi * f * seconds) ** 2), loop), 0)
    now, wanted = calm(x * x), calm(loud * loud * np.ones(len(x)))
    return x * ((wanted / wanted.max() + 1e-7) / (now / max(now.max(), 1e-20) + 1e-7)) ** (share / 2)


def glue(x, drive):
    """Soft saturation: the loudest parts are pressed together, as on tape."""
    return np.tanh(peak(x) * drive) / math.tanh(drive)


# ---------------------------------------------------------------- Things that are hit

def push(t, at, width, strength=1.0):
    """The force of one contact. A hard thing touches for a tenth of a millisecond, a large soft one for 50."""
    s = (t - at) / width
    return np.where((s > 0) & (s < 1), np.sin(math.pi * np.clip(s, 0, 1)) ** 2, 0.0) * strength / (width * RATE * 0.5)


def ring(tones, lasts, gains):
    """The answer of a thing to a blow: many tones that start together and fade. lasts: seconds until each is at a third."""
    out = np.zeros(int(min(7 * np.max(lasts), 6.0) * RATE) + 2)
    for tone, last, gain in zip(tones, lasts, gains):
        s = np.arange(min(int(7 * last * RATE) + 2, len(out))) / RATE
        out[:len(s)] += gain * np.exp(-s / last) * np.sin(2 * math.pi * tone * s)
    return out


def thing(count, lowest, highest, quality, rng, fall=1.0, even_spread=0.6, damp=0.0):
    """Tones of a thing made of one material. quality: how long it rings, counted in its own swings (flesh 2, boards 15,
    dry wood 40, sheet metal 150, glass 500). fall: how much weaker the high tones are. damp: how much sooner they end."""
    steps = np.linspace(0, 1, count) * even_spread + np.sort(rng.random(count)) * (1 - even_spread)
    tones = lowest * (highest / lowest) ** steps
    lasts = quality / (math.pi * tones) * (lowest / tones) ** damp * rng.uniform(0.6, 1.4, count)
    gains = (lowest / tones) ** fall * rng.uniform(0.25, 1.0, count) * rng.choice([-1, 1], count)
    return tones, lasts, gains


def moments(count, density, t, rng):
    """Random times that are more frequent where density is higher"""
    total = np.cumsum(np.maximum(density, 0))
    return np.sort(np.interp(rng.random(count) * total[-1], total, t))


def grains(t, at, strengths, tones, lasts, rng, loop=False):
    """Thousands of tiny knocks: grit, splinters, leaves, drops. One tone and one length for each."""
    n = len(t)
    out = np.zeros(n + int(6 * np.max(lasts) * RATE) + 2)
    order = np.argsort(lasts)
    phases = rng.uniform(0, 2 * math.pi, len(at))
    for part in np.array_split(order, max(len(order) // 400, 1)):
        size = int(6 * lasts[part].max() * RATE) + 2
        s = np.arange(size) / RATE
        attack = np.minimum(s * RATE / 3, 1)
        knocks = np.exp(-s / lasts[part, None]) * np.sin(2 * math.pi * tones[part, None] * s + phases[part, None]) * attack * strengths[part, None]
        where = np.round(at[part] * RATE).astype(int)[:, None] + np.arange(size)
        out += np.bincount(np.clip(where, 0, len(out) - 1).ravel(), knocks.ravel(), minlength=len(out))
    return fold(out, n) if loop else out[:n]


def uneven(count, rng, strength=1.0):
    """Strengths of tiny events: most are weak, a few are strong, as in everything that crackles."""
    return np.minimum(rng.pareto(2.2 / strength, count) + 0.12, 9.0)


def grit(t, count, density, tones, rng, lasts=(0.0003, 0.002), strength=1.0, loop=False):
    """Small hard things between two surfaces"""
    return grains(t, moments(count, density, t, rng), uneven(count, rng, strength), tones[0] * (tones[1] / tones[0]) ** rng.random(count),
                  lasts[0] * (lasts[1] / lasts[0]) ** rng.random(count), rng, loop)


def crack(t, at, tones, rng, pieces=14, length=0.03, quality=5.0):
    """Something brittle gives way: one sharp break, and smaller ones that follow sooner at first, later more slowly."""
    delays = length * (np.exp(rng.random(pieces) * 3.2) - 1) / (math.exp(3.2) - 1)
    delays[0] = 0.0
    strengths = uneven(pieces, rng) * np.exp(-delays / length * 1.5)
    strengths[0] = strengths.max() * 1.6
    pitch = tones[0] * (tones[1] / tones[0]) ** rng.random(pieces)
    return grains(t, at + delays, strengths, pitch, quality / (math.pi * pitch) * rng.uniform(0.6, 1.5, pieces), rng)


# ---------------------------------------------------------------- Things that stick and slip: hinges, boards, skin

def slips(t, speed, rough, rng, loop=False):
    """Two surfaces under tension hold on to each other, give way, hold on again. speed: how often per second.
    rough: 0 for a hinge that sings, 1 for a beam that cracks irregularly. The longer it held, the stronger it slips."""
    n = len(t)
    speed, rough = np.broadcast_to(speed, n), np.broadcast_to(rough, n)
    tension = np.cumsum(speed) / RATE
    level, needs = 0.0, []
    while level < tension[-1]:
        here = min(int(np.searchsorted(tension, level)), n - 1)
        needs.append(max(1 + rough[here] * (rng.standard_exponential() - 0.85), 0.12))
        level += needs[-1]
    needs = np.array(needs)
    if loop:
        needs *= tension[-1] / needs.sum()
    levels = np.cumsum(needs)
    keep = levels < tension[-1]
    return np.interp(levels[keep], tension, t), needs[keep] ** 1.4


def ticks(t, at, strengths, loop=False):
    """One sharp impulse for each time, also between two samples"""
    n, place = len(t), np.asarray(at) * RATE
    first = np.floor(place).astype(int)
    part = place - first
    out = np.bincount(np.clip(first, 0, n), strengths * (1 - part), minlength=n + 2) + np.bincount(np.clip(first + 1, 0, n + 1), strengths * part, minlength=n + 2)
    return fold(out, n) if loop else out[:n]


# ---------------------------------------------------------------- Wet things

def bubbles(t, at, radii, rng, thick=1.0, rise=0.12, loop=False):
    """Bubbles in a liquid. Large ones are low, and each rises in pitch while it comes up. radii in metres; thick: 1 is
    water, 3 is slime."""
    n = len(t)
    out = np.zeros(n + RATE)
    for start, radius in zip(at, radii):
        fading = (0.13 / radius + 0.0072 * radius ** -1.5) * thick
        s = np.arange(int(min(6 / fading, 0.6) * RATE)) / RATE
        phase = 2 * math.pi * 3.0 / radius * s * (1 + 0.5 * rise * fading * s)
        attack = np.minimum(s * 3.0 / radius * 2, 1)
        place = int(start * RATE)
        out[place:place + len(s)] += np.exp(-fading * s) * np.sin(phase) * attack * radius ** 1.1 * rng.uniform(0.3, 1.0)
    return fold(out, n) if loop else out[:n]


# ---------------------------------------------------------------- Voices

# The mouth of a woman for some sounds: four resonances, where the nose swallows sound (270: nowhere), how soft they are.
# M and U are for humming: lips just closed, and just open.
MOUTHS = {
    "a": (850, 1300, 2750, 3900, 270, 1.0), "e": (560, 2050, 2850, 4000, 270, 1.0), "i": (330, 2600, 3200, 4200, 270, 1.0),
    "o": (500, 900, 2700, 3800, 270, 1.0), "u": (350, 780, 2600, 3700, 270, 1.1), "x": (560, 1550, 2700, 3900, 270, 1.1),
    "m": (290, 1150, 2350, 3500, 850, 1.9), "n": (300, 1650, 2650, 3700, 1450, 1.9), "h": (640, 1500, 2700, 3900, 270, 2.2),
    "b": (230, 850, 2350, 3500, 270, 1.6), "g": (260, 1950, 2300, 3600, 270, 1.5), "d": (260, 1850, 2850, 3900, 270, 1.5),
    "w": (310, 640, 2450, 3600, 270, 1.2), "M": (310, 980, 2400, 3500, 640, 1.5), "U": (350, 830, 2500, 3600, 420, 1.2),
}


def mouth(*shapes, size=1.0, soft=1.0, loop=None):
    """A throat and a mouth that move from one sound to the next. shapes: (time, letter) or (time, letter, size).
    size: how long they are, compared with a woman's. Everything resonates lower in a large one."""
    times = np.array([s[0] for s in shapes], float)
    sizes = [s[2] if len(s) > 2 else size for s in shapes]
    values = np.array([[*np.log(np.array(MOUTHS[s[1]][:5], float) / large), MOUTHS[s[1]][5], math.log(large)] for s, large in zip(shapes, sizes)])
    if loop:
        times, values = np.concatenate([times - loop, times, times + loop]), np.concatenate([values] * 3)
    line = PchipInterpolator(times, values) if len(times) > 1 else lambda t: np.repeat(values, len(t), 0)

    def response(t, f):
        now = line(np.clip(t, times[0], times[-1])).astype(np.float32)
        tones, hole, wide, scale = np.exp(now[:, :4]), np.exp(now[:, 4:5]), now[:, 5:6] * np.float32(soft), np.exp(now[:, 6:7])
        f = np.asarray(f, np.float32)[None]
        square = f * f

        def pole(tone, width):
            out = np.empty((len(now), f.shape[1]), np.complex64)
            out.real, out.imag = 1 - square / tone ** 2, f * (width / tone ** 2)
            return out

        def width(tone):
            real = np.minimum(tone * scale, 9000)      # Of a tone that a woman's mouth would have
            return (48 + 28 * (real / 1000) ** np.float32(1.6)) / scale

        # A plain tube has resonances without end. The first four are moved to where this sound has them.
        length, dull = 0.145 * scale, np.minimum(wide, 1.6)
        loss = width(np.maximum(f, 1)) * (dull * length * math.pi / AIR).astype(np.float32)
        turn = f * (length * 2 * math.pi / AIR).astype(np.float32)
        tube = np.empty(turn.shape, np.complex64)
        tube.real, tube.imag = np.cosh(loss) * np.cos(turn), np.sinh(loss) * np.sin(turn)
        above, below = pole(hole, 110 * wide / scale), pole(270 / scale, 110 * wide / scale) * tube
        for k in range(4):
            plain, tone = (2 * k + 1) * AIR / (4 * length), tones[:, k:k + 1]
            above *= pole(plain, width(plain) * dull)
            below *= pole(tone, width(tone) * wide)
        return above / below

    return response


def sing(pitch, loud, shape, rng, open=0.6, bright=3500.0, breath=0.04, uneasy=0.006, shimmer=0.05, twin=0.0, loop=False, highest=12000.0):
    """A voice. The folds in a throat open and shut again and again, and every pulse rings through the mouth as it is at
    that moment. pitch and loud: one number for each sample. shape: what mouth() returns.
    open: 0.4 is a pressed voice, 0.9 a sigh. bright: Hz up to which the pulses are sharp. breath: air that escapes, at 1
    it is as loud as the voice.
    uneasy, shimmer: how much each pulse differs in time and strength. twin: every second pulse is different, so
    another voice an octave lower shines through. highest: Hz up to which there is anything to calculate."""
    n = len(pitch)
    open, bright, breath, uneasy, twin = (np.broadcast_to(np.asarray(v, float), n) for v in (open, bright, breath, uneasy, twin))
    pitch = pitch * (1 + 0.7 * uneasy * drift(n, 6.0, rng))
    phase = np.cumsum(pitch) / RATE
    if loop:
        phase = phase * (2 * max(round(phase[-1] / 2), 1) / phase[-1])
    at = np.interp(np.arange(0.5, phase[-1]), phase, np.arange(n))
    here = np.minimum(at.astype(int), n - 1)
    count, other = len(at), np.where(np.arange(len(at)) % 2, 1.0, -1.0)
    at = at + RATE / pitch[here] * (0.55 * uneasy[here] * rng.standard_normal(count) + 0.07 * twin[here] * other)
    strength = loud[here] * np.maximum(1 + shimmer * rng.standard_normal(count), 0.1) * (1 + 0.5 * twin[here] * other)
    before = int(2.2 * RATE / pitch.min())
    size = next_fast_len(before + int(0.14 * RATE + 1.2 * RATE / pitch.min()))
    f, out = rfftfreq(size, 1 / RATE).astype(np.float32), np.zeros(before + n + size + 4)
    f = f[f < highest]
    heard = np.flatnonzero(strength > 1e-5)
    for some in np.array_split(heard, max(len(heard) // 24, 1)) if len(heard) else []:
        tone = (pitch[here[some], None] * 0.72 / open[here[some], None]).astype(np.float32)
        g = f[None] / tone
        # Slowly open, suddenly shut: the same resonance as a string's, but backwards in time
        source = np.conj(1j * g / (1 - g * g + 1j * g / 1.25)) / tone / (1 + 1j * f[None] / bright[here[some], None].astype(np.float32))
        start = np.floor(at[some]).astype(int)
        turn = f[None] * (-2 * math.pi / RATE * (at[some] - start)[:, None]).astype(np.float32)
        pulses = irfft(source * shape(at[some] / RATE, f) * (np.cos(turn) + 1j * np.sin(turn)), size) * strength[some, None]
        for place, pulse in zip(start % n if loop else start, pulses):
            # What comes before the pulse is at the end of the circle.
            out[place:place + before] += pulse[size - before:]
            out[place + before:place + size] += pulse[:size - before]
    if loop:
        voice = np.roll(fold(out, n), -before)
    else:
        voice = out[before:before + n]
    # Air that rushes through while the folds are open
    gap = (0.5 + 0.5 * np.cos(2 * math.pi * (phase - 0.38))) ** 1.5
    if breath.max() > 0:
        air = rng.standard_normal(n) * loud * breath * (0.35 + gap) * 1.15e-4
        voice = voice + moving(air, shape, loop, 2048, 3)
    return level(voice, loud, 0.65, 0.2, loop) * 200


def croon(line, loud, shape, rng, bright=1500.0, count=14, loop=False):
    """A high, soft voice, put together from its overtones. sing() takes long for so many pulses, and up there an ear
    cannot tell them apart anyway. shape: a mouth that does not move."""
    n, few = len(line), len(line) // 64 + 1
    f = np.linspace(0, 12000, 2400)
    gains = np.abs(shape(np.zeros(1), f)[0]) / np.sqrt(1 + (f / bright) ** 2)
    phase = np.cumsum(line * (1 + 0.0016 * drift(n, 7, rng))) / RATE
    if loop:
        phase *= round(phase[-1]) / phase[-1]
    slow, out = line[::64][:few], np.zeros(n)
    for k in range(1, count + 1):
        if k * slow.max() < 11000:
            strength = np.interp(k * slow, f, gains) * restless(len(slow), 5 * 64, 0.13, rng, 0, 2)
            out += stretch(strength, n) / k * np.sin(2 * math.pi * k * phase + rng.uniform(0, 6))
    return out * loud


def larger(shape, factor):
    """The same mouth in a larger head"""
    return lambda t, f: shape(t, np.asarray(f) * factor)


def sigh(loud, shape, rng, dark=1.0, loop=False, lowest=40.0):
    """Air without a voice, through a throat and a mouth. dark: how much weaker the high part of the noise is.
    lowest: Hz. A person's mouth is too small to let deep sounds out, hers is not."""
    n = len(loud)
    air = through(rng.standard_normal(n), lambda f: (1 + (f / 400) ** 2) ** (-0.25 * dark) * high(f, lowest), loop)
    return level(moving(air * loud, shape, loop), loud, 1.0, 0.15, loop)


# ---------------------------------------------------------------- Strings

def strings(t, tone, loud, rng, players=6, spread=6.0, shake=9.0, highest=6000.0, loop=False):
    """Several players bow the same note: each is a little beside it, and shakes the finger at a speed of their own.
    tone: Hz (or one number for each sample), spread and shake in hundredths of a semitone."""
    n, out = len(t), np.zeros(len(t))
    lowest = float(np.min(tone))
    partials = np.arange(1, max(int(highest / lowest), 2))
    steps = np.arange(4097) / 4096
    saw = (np.sin(2 * math.pi * steps[:, None] * partials) / partials * np.exp(-1.5 * (partials * lowest / highest) ** 2)).sum(1)
    few, slow = n // 64 + 1, RATE / (n // 64 + 1) * n / RATE       # What hands do is slow: every 64th sample is enough.
    for _ in range(players):
        swings = round(rng.uniform(4.6, 6.0) * n / RATE)
        shaking = np.sin(2 * math.pi * swings * np.arange(few) / few + 0.5 * drift(few, 0.5 * slow, rng) + rng.uniform(0, 6))
        shaking = shaking * np.clip(0.7 + 0.5 * drift(few, 0.4 * slow, rng), 0, 1.6)
        cents = rng.normal(0, spread) + 0.45 * spread * drift(few, 0.35 * slow, rng) + shake * shaking + 1.2 * drift(few, 18.0 * slow, rng)
        phase = np.cumsum(tone * stretch(2 ** (cents / 1200), n)) / RATE
        if loop:
            phase *= round(phase[-1]) / phase[-1]
        phase += rng.random()
        out += np.interp(phase - np.floor(phase), steps, saw) * stretch(np.clip(1 + 0.22 * drift(few, 1.1 * slow, rng), 0.2, 2), n)
    return out / math.sqrt(players) * loud


def cello(rng, dark=1400.0):
    """The wooden body of a large string instrument"""
    centers = np.concatenate([[98, 175, 215, 290], np.exp(rng.uniform(math.log(330), math.log(3200), 20))])
    widths, gains = centers / rng.uniform(5, 14, 24), np.concatenate([[0.8, 1.2, 1.0, 0.9], rng.uniform(0.25, 1.0, 20)]) * rng.choice([-1, 1], 24)
    return lambda f: (0.30 + bells(f, centers, widths, gains)) * low(f, dark, 2) * high(f, 45)


# ---------------------------------------------------------------- Rooms

def fading(length, seconds, rng, low_cut=80.0):
    """Echoes without number that fade: longer for low sounds than for high ones. seconds: until nothing is heard any more"""
    t = clock(length)
    out = np.zeros(len(t))
    for lowest, highest, share in ((low_cut, 300, 1.15), (300, 1200, 1.0), (1200, 3500, 0.75), (3500, 9000, 0.45)):
        part = through(rng.standard_normal(len(t)), lambda f: high(f, lowest) * low(f, highest))
        out += part * np.exp(-6.9 * t / (seconds * share))
    return out


def unit(answer):
    """All echoes together become as strong as the sound itself."""
    return answer / np.sqrt(np.sum(answer ** 2, axis=-1, keepdims=True).mean())


def street(rng, seconds=0.7, wide=13.0):
    """What a street of wooden houses answers: soft echoes from the fronts on both sides, back and forth, and a short tail"""
    t = clock(seconds * 1.1)
    out = np.zeros(len(t))
    place = rng.uniform(0.35, 0.65)
    near, far = wide * place / AIR * 2, wide * (1 - place) / AIR * 2
    for delay, gain in ((near, 1.0), (far, 0.85), (near + far, 0.55), (2 * near + far, 0.36), (near + 2 * far, 0.32), (2 * near + 2 * far, 0.22)):
        cut = 3800 * gain ** 0.7
        smear = rng.standard_normal(int(0.014 * RATE)) * np.exp(-np.arange(int(0.014 * RATE)) / (0.003 * RATE))
        echo = through(np.concatenate([smear, np.zeros(400)]), lambda f: low(f, cut, 2) * high(f, 90, 1))
        put(out, echo / np.sqrt(np.sum(echo ** 2)), delay * rng.uniform(0.97, 1.03), gain)
    tail = fading(seconds * 1.1, seconds, rng, 110) * np.clip((t - 0.02) / 0.06, 0, 1)
    return unit(unit(out) + 0.55 * unit(tail))


def chamber(rng, seconds=0.32, size=(4.3, 3.6, 2.5)):
    """A small room with wooden walls: many echoes within the first moments, then nearly nothing"""
    size, ear, voice = np.array(size), rng.uniform(0.25, 0.75, 3) * size, rng.uniform(0.2, 0.8, 3) * size
    t = clock(seconds * 1.15)
    out = np.zeros(len(t))
    for i in np.ndindex(5, 5, 5):
        image = np.array(i) - 2
        where = np.where(image % 2 == 0, voice, size - voice) + image * size
        way, bounces = np.linalg.norm(where - ear), np.abs(image).sum()
        if bounces and way / AIR < seconds * 0.4:
            put(out, np.array([0.25, 0.5, 0.25]) * rng.choice([-1, 1], p=[0.25, 0.75]), way / AIR, 0.72 ** bounces / way)
    out = through(out, lambda f: low(f, 5200, 1) * high(f, 70, 1))
    tail = fading(seconds * 1.15, seconds, rng, 70) * np.clip(t / 0.03, 0, 1)
    return unit(unit(out) + 0.6 * unit(tail))


def hall(rng, seconds=3.0):
    """A large soft space for the music, different on the left and on the right"""
    t = clock(seconds * 1.1)
    sides = np.stack([fading(seconds * 1.1, seconds, rng, 60) for _ in range(2)])
    return unit(sides * np.clip((t - 0.012) / 0.05, 0, 1) ** 1.5)


def within(x, answer, amount, loop=False):
    """A sound together with what the room answers. amount: how loud the answer is, 1 is as loud as the sound itself."""
    return x + amount * convolve(x, answer, loop)


def closer(x, share=0.4, loop=False):
    """Both ears hear the same musicians, so some of each side belongs to the other one as well: share. Below 150 Hz nearly
    all of it does. Deep tones have no direction, and if they differ, they tug at the ears."""
    middle, side = (x[0] + x[1]) / 2, (x[0] - x[1]) / 2
    side = through(side, lambda f: (1 - share) * (1 - 0.85 / (1 + (f / 150) ** 4)), loop)
    return np.stack([middle + side, middle - side])


# ---------------------------------------------------------------- Loudness and files

def weighted(x, rate):
    """As an ear hears it: deep sounds count less, high ones a little more (ITU-R BS.1770)."""
    for tone, gain, q, shelf in ((1681.974, 3.99984, 0.7071752, True), (38.13547, 0.0, 0.5003270, False)):
        k = math.tan(math.pi * tone / rate)
        a = np.array([1 + k / q + k * k, 2 * (k * k - 1), 1 - k / q + k * k])
        if shelf:
            vh = 10 ** (gain / 20)
            vb = vh ** 0.4996667741545416
            b = np.array([vh + vb * k / q + k * k, 2 * (k * k - vh), vh - vb * k / q + k * k])
        else:
            b = np.array([1.0, -2.0, 1.0]) * a[0]
        x = lfilter(b / a[0], a / a[0], x)
    return x


def loudness(x, rate, loop=False):
    """In LUFS. For a loop: of all of it. For anything else: of its loudest 0.4 seconds, because an ear does the same."""
    if loop:
        heard = weighted(np.concatenate([x, x], -1), rate)[..., x.shape[-1]:]
        power = np.mean(heard ** 2, -1)
    else:
        wide = int(0.4 * rate)
        pad = [(0, 0)] * (x.ndim - 1) + [(wide, wide)]
        total = np.cumsum(weighted(np.pad(x, pad), rate) ** 2, -1)
        power = (total[..., wide:] - total[..., :-wide]) / wide
    return -0.691 + 10 * math.log10(max(np.max(power.sum(0) if x.ndim > 1 else power), 1e-12))


def pressed(x, ceiling, share=0.6):
    """Leaves everything below that share of the ceiling as it is, and bends the rest so that it never goes over it."""
    knee = share * ceiling
    over = np.abs(x) - knee
    return np.where(over > 0, np.sign(x) * (knee + (ceiling - knee) * np.tanh(np.maximum(over, 0) / (ceiling - knee))), x)


def slower(x, rate, loop):
    """The same sound with fewer samples per second"""
    if rate == RATE:
        return x
    n = x.shape[-1]
    wanted = round(n * rate / RATE)
    pad = 0 if loop else RATE // rate * 2048
    size = n + pad
    spectrum = rfft(x, size)
    size = round(size * rate / RATE)
    f = np.arange(size // 2 + 1) / (size / 2)
    return irfft(spectrum[..., :size // 2 + 1] * (0.5 + 0.5 * np.cos(math.pi * np.clip((f - 0.90) / 0.10, 0, 1))), size)[..., :wanted] * rate / RATE


def finish(x, wanted, rate, loop, rng, lowest=24.0, start=0.0015, end=0.06):
    """As loud as wanted (LUFS), never above -1 dB, without steps at its ends, as whole numbers of 16 bits."""
    if not loop:
        x = x * np.minimum(np.arange(x.shape[-1]) / (0.0005 * RATE), 1)
    x = through(x, lambda f: high(f, lowest, 2), loop)
    gain = most = db(wanted - loudness(x, RATE, loop))
    for _ in range(8):      # What is pressed becomes quieter, so it needs a little more, but not much more.
        gain = min(gain * db(wanted - loudness(pressed(x * gain, db(-1.1)), RATE, loop)), most * db(5))
    # With fewer samples, sharp peaks become a little higher again.
    x = pressed(slower(pressed(x * gain, db(-1.1)), rate, loop), db(-1.05), 0.9)
    if not loop:
        n = x.shape[-1]
        first, last = max(int(start * rate), 2), int(min(end, 0.25 * n / rate) * rate)
        x = x - np.mean(x, -1, keepdims=True)
        x[..., :first] *= 0.5 - 0.5 * np.cos(math.pi * np.arange(first) / first)
        x[..., n - last:] *= 0.5 + 0.5 * np.cos(math.pi * np.arange(1, last + 1) / last)
    grain = rng.random(x.shape) - rng.random(x.shape)       # Hides the steps between whole numbers
    whole = np.round(x * 32767 + grain * (np.abs(x) > 1e-5))
    return np.clip(whole, -32767, 32767).astype(np.int16)


def write(path, samples, rate):
    with wave.open(str(path), "wb") as file:
        file.setnchannels(1 if samples.ndim == 1 else 2)
        file.setsampwidth(2)
        file.setframerate(rate)
        file.writeframes((samples if samples.ndim == 1 else samples.T).astype("<i2").tobytes())
