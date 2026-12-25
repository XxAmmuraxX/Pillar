"""Calculates every sound of The Brood and writes it to Sandbox/assets/audio/brood. Nothing is recorded, it is all formulas.

    python Art/Brood/Sounds.py                 all of them, in about a minute
    python Art/Brood/Sounds.py mother_step     only those whose name begins like this

Every sound has a recipe: a function that gets the length in seconds, i (which of its variations, from 0), and its own random
numbers. Where a recipe begins with a list in brackets, each line of it is one variation. The table at the end of this file
says which recipe belongs to which file, how long it is and how loud. The random numbers only depend on the name, so the
files are always the same, and a change to one sound leaves all others as they are. The tools are in Acoustics.py.
"""

import os

for library in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(library, "1")       # Several sounds are made at once, so each needs only one thread.

import math
import sys
import time
import zlib
from multiprocessing import Pool
from pathlib import Path
from typing import Callable, NamedTuple

import numpy as np

from Acoustics import (RATE, bell, bells, blow, bubbles, cello, chamber, clock, closer, convolve, crack, croon, curve, db, drift, even, finish, flutter,
                       glue, grains, grit, hall, high, larger, low, mix, moments, mouth, moving, peak, pitches, push, put, restless, ring, rushing, sigh, sing, slips,
                       street, strings, swell, thing, through, ticks, uneven, within, write)

FOLDER = Path(__file__).resolve().parent.parent.parent / "Sandbox" / "assets" / "audio" / "brood"


def noise(t, lowest, highest, rng, loop=False, steep=2):
    """A rush of air between two pitches"""
    return even(through(rng.standard_normal(len(t)), lambda f: high(f, lowest, steep) * low(f, highest, steep), loop))


# ================================================================ The mother: steps

def step_giant(length, i, rng):
    """A limb as large as a car takes the weight of a house."""
    t = clock(length)
    n = len(t)
    # Blows (seconds, strength), how soft each of them is, cracks in the asphalt, grit, how high the slabs under it sound
    blows, soft, cracks, dirt, slab = (
        (((0, 1.0), (0.150, 0.42), (0.225, 0.38), (0.315, 0.34), (0.430, 0.28)), 0.030, 2, 0.6, 1.25),      # Her hand, then its fingers
        (((0, 0.62), (0.26, 1.0)), 0.040, 4, 0.9, 0.85),                                                    # Her foot, heel before toes. The road groans.
        (((0, 1.0),), 0.016, 10, 1.6, 1.0),                                                                 # A hard one that breaks the road
        (((0, 0.8), (0.16, 0.7)), 0.095, 0, 0.25, 0.65))[i]                                                 # A very gentle one that mostly moves air
    thump, body, skin = np.zeros(n), np.zeros(n), np.zeros(n)
    for number, (at, strength) in enumerate(blows):
        at += 0.006
        # The ground sinks and swings back, but only once or twice: earth is no drum. The rest of it is noise.
        for tone, last in zip(rng.uniform((26, 36, 49), (31, 43, 60)), (0.19, 0.14, 0.09)):
            sinking = tone * (1 + 0.45 * np.exp(-np.maximum(t - at, 0) / 0.05) + 0.05 * drift(n, 5, rng))
            thump += strength * blow(t, at, soft, last) * np.sin(2 * math.pi * np.cumsum(sinking) / RATE) * rng.uniform(0.7, 1)
        thump += strength * blow(t, at, soft, 0.24) * noise(t, 26, 72, rng) * 2.6
        # The slabs under it, which a small loudspeaker can play too
        slabs = peak(convolve(push(t, at, soft * 0.4), ring(*thing(22, 92 * slab, 620 * slab, 7, rng, fall=0.35))))
        body += strength * (blow(t, at, soft * 0.5, 0.075) * noise(t, 95 * slab, 340 * slab, rng) * 2 + slabs)
        skin += strength * blow(t, at, soft * 0.3, 0.020 if number else 0.026) * noise(t, 250, 1800, rng)
    broken = np.zeros(n)
    for at in 0.008 + soft * 0.6 + 0.85 * rng.random(cracks) ** 2.0:
        broken += crack(t, at, (420, 4200), rng, rng.integers(9, 26), rng.uniform(0.012, 0.055), 4) * rng.uniform(0.3, 1) * math.exp(-1.2 * at)
    settling = (0.05, 0.08, 0.16, 0.02)[i] * blow(t, 0.03, 0.05, 0.5)
    dust = grit(t, int(1000 * dirt), sum(s * blow(t, 0.004 + at, soft, 0.07) for at, s in blows) + settling, (900, 7500), rng)
    rumble = blow(t, 0.01, 0.12, (0.45, 0.60, 0.40, 0.95)[i]) * noise(t, 24, 95, rng) * restless(n, 5, 0.35, rng, 0.2, 2)
    # Window panes and dishes in the houses shiver with it.
    shaken = np.maximum(rumble, 0) ** 2 * np.clip((t - 0.06) / 0.1, 0, 1)
    shiver = grains(t, moments(130, shaken, t, rng), uneven(130, rng), rng.uniform(900, 3600, 130), rng.uniform(0.006, 0.03, 130), rng)
    if i == 1:      # The road groans under her toes.
        own = squeal(t, curve(t, (0.3, 24), (0.75, 62), (1.5, 15)), 0.35, swell(t, 0.30, 0.62, 1.5), spread(128, 8, rng), rng, 8, 700)
    elif i == 2:    # Pieces that jumped up come down again.
        pieces = np.sort(rng.uniform(0.34, 1.15, 26))
        own = convolve(sum(push(t, a, rng.uniform(0.0006, 0.002), rng.uniform(0.1, 1)) for a in pieces), ring(*thing(20, 420, 4200, 6, rng, fall=0.2)))
    else:           # Air that had to make room
        own = rushing(t, 150 + 420 * blow(t, 0, 0.09, 0.22), 260.0, rng) * blow(t, 0, 0.09, (0.10, 0.26)[i // 3])
    ground = glue(mix((thump, 0), (body, (-2, -4, -2, -6)[i])), 1.7)
    above = mix((body, -8), (skin, (-13, -19, -15, -25)[i]), (broken, (-17, -12, -5, None)[i]), (dust, (-19, -15, -10, -28)[i]),
                (own, (-17, -11, -10, -8)[i]), (shiver, -33))
    tail = within(above, street(rng, 0.9), 0.38) + peak(rumble) * db((-13, -11, -13, -6)[i])
    return ground + tail * curve(t, (0, 1), (length - 0.45, 1), (length - 0.03, 0))


def step_thin(length, i, rng):
    """A leg of bone meets the asphalt: a dry, hollow knock, and claws"""
    t = clock(length)
    # Hz of the bone, how long it touches, how soon it rings out, how many claws, when it jumps, when it lands, how much it scrapes
    tone, hard, rings, dull, claws, bounce, at, scrape = (
        (520, 0.0007, 10, 0.42, 1, None, 0.004, 0.2),       # Clean
        (395, 0.0010, 12, 0.50, 2, (0.094, 0.45), 0.004, 0.3),      # It springs back and lands a second time.
        (760, 0.0004, 8, 0.15, 2, None, 0.004, 1.6),        # Light and scratching
        (300, 0.0017, 13, 0.62, 5, None, 0.004, 0.6),       # Heavy, then the claws one by one
        (600, 0.0006, 9, 0.35, 3, None, 0.052, 0.4),        # The claws first
        (430, 0.0009, 10, 0.42, 2, (0.150, 0.6), 0.004, 2.2))[i]    # It slips a little.
    again = push(t, at + bounce[0], hard * 1.5, bounce[1]) if bounce else 0
    force = push(t, at, hard) + again
    bone = convolve(force, ring(*thing(20, tone, 6800, rings, rng, fall=dull, damp=0.10)))
    # The bone is hollow, and the air in it answers.
    hollow = convolve(force, ring([tone * 0.62, tone * 1.38, tone * 2.2], [0.015, 0.009, 0.006], [0.8, 1, -0.5]))
    mass = blow(t, at, 0.005, 0.022) * noise(t, 70, 260, rng)
    settle, when = np.zeros(len(t)), (0.030, 0.124, 0.030, 0.030, 0.0, 0.030)[i]
    soonest, latest = ((0.030, 0.060), (0.024, 0.05), (0.02, 0.04), (0.048, 0.085), (0.010, 0.018), (0.02, 0.05))[i]
    for k in range(claws):
        when += rng.uniform(soonest, latest)
        claw = convolve(push(t, when, rng.uniform(0.0003, 0.0007)), ring(*thing(10, rng.uniform(1300, 2500), 9000, 13, rng, fall=0.45)))
        settle += peak(claw) * rng.uniform(0.45, 1) * 0.9 ** k
    if i == 5:
        slide = swell(t, 0.02, 0.09, 0.155) * restless(len(t), 40, 0.7, rng)
    else:
        slide = 0.45 * swell(t, 0.02, 0.05, min(when + 0.06, length - 0.02))
    scratch = grit(t, int(60 + 220 * scrape), blow(t, at, 0.003, 0.012) + slide, (1500, 10500), rng, (0.0002, 0.0010))
    return within(mix((bone, 0), (hollow, (-4, -3, -9, -2, -5, -4)[i]), (mass, (-15, -12, -21, -6, -14, -11)[i]), (settle, (-14, -13, -9, -8, -5, -13)[i]),
                      (scratch, -22 + 5 * scrape)), street(rng, 0.45), 0.13)


def drag(length, i, rng):
    """Her soft foot is pulled over the asphalt a little: once, and in two short pulls"""
    t = clock(length)
    pull = (curve(t, (0, 0), (0.08, 0.55), (0.45, 1), (0.95, 0.55), (length - 0.15, 0)) if i == 0 else
            curve(t, (0, 0), (0.10, 1), (0.40, 0.5), (0.58, 0.03), (0.72, 0.05), (0.85, 0.85), (1.15, 0.45), (length - 0.12, 0)))
    # So much soft skin does not slide evenly. It holds on, folds up, and jumps forward.
    at, strength = slips(t, 4 + 13 * pull, 0.8, rng)
    strength = strength * np.interp(at, t, pull)
    jumps = sum(s * blow(t, a, 0.012, 0.05 + 0.03 * rng.random()) for a, s in zip(at, strength))
    jerks = through(ticks(t, at, strength), lambda f: bells(f, (66, 104, 163, 255, 390), (22, 34, 50, 90, 160), (1, 1, 0.9, 0.7, 0.4)) * low(f, 700))
    speed = pull * (0.25 + jumps)

    def skin(s, f):     # The faster it slides, the higher it sounds.
        fast = np.interp(s, t, speed)[:, None]
        return bell(f[None], 130 + 330 * fast, 380.0) + 0.16 * bell(f[None], 900 + 900 * fast, 1400.0)

    rub = moving(rng.standard_normal(len(t)), skin) * speed
    stones = grit(t, 620, speed ** 1.5, (900, 6500), rng, (0.0003, 0.0022))
    earth = noise(t, 30, 95, rng) * np.convolve(speed, np.hanning(2205) / 1102, "same")
    return within(mix((jerks, -3), (rub, 0), (stones, -10), (earth, -5)), street(rng, 0.5), 0.2)


# ================================================================ The mother: breath and voice

def pipe(f, metres=4.4, keep=0.55):
    """Her neck: a pipe so long that air echoes in it"""
    return 1 / (1 - keep * np.exp(-f / 700) * np.exp(-2j * math.pi * f * 2 * metres / 343))


def breath_in(length, i, rng):
    """Enormous lungs fill themselves: calm; deep, with loose skin that flutters in the stream; and short, through a wet mouth"""
    t = clock(length)
    n, end = len(t), length - (0.30, 0.36, 0.24)[i]
    loud = curve(t, (0, 0), (0.05, 0.28), (0.30 * end, 0.55), (0.70 * end, 0.95), (0.88 * end, 1), (end, 0.06), (end + 0.12, 0))
    shape = (mouth((0, "M", 2.3), (0.4 * end, "U", 2.1), (0.8 * end, "x", 2.0), (end, "u", 1.8), soft=1.5),
             mouth((0, "u", 2.6), (0.45 * end, "o", 2.2), (0.85 * end, "a", 1.8), (end, "x", 1.6), soft=1.3),
             mouth((0, "x", 2.0), (0.5 * end, "a", 1.8), (0.85 * end, "e", 1.55), (end, "i", 1.5), soft=1.2))[i]
    shiver = flutter(n, (13, 17, 21)[i], curve(t, (0, 0.10), (0.25 * end, 0.2), (0.60 * end, (0.20, 0.70, 0.35)[i]), (end, 0.4)), rng)
    air = lungs(t, loud, shape, shiver, rng, dark=(1.25, 1.05, 0.75)[i], snore=(-22, -11, -20)[i], wet=(-30, -25, -17)[i], drops=(8, 16, 46)[i])
    return within(air, street(rng, 0.6), 0.22)


def breath_out(length, i, rng):
    """And empty themselves: a long sigh through the nose; a fluttering one; and a short one with a trace of voice in it"""
    t = clock(length)
    n, end = len(t), length - 0.25
    loud = (curve(t, (0, 0), (0.12 * end, 0.6), (0.30 * end, 1), (0.60 * end, 0.6), (0.85 * end, 0.2), (end, 0)),
            curve(t, (0, 0), (0.05 * end, 0.8), (0.15 * end, 1), (0.45 * end, 0.55), (0.80 * end, 0.3), (end, 0)),
            curve(t, (0, 0), (0.03 * end, 1), (0.12 * end, 0.8), (0.40 * end, 0.45), (0.75 * end, 0.15), (end, 0)))[i]
    shape = (mouth((0, "x", 2.2), (0.35 * end, "U", 2.0), (end, "M", 2.5), soft=1.6),
             mouth((0, "x", 1.9), (0.15 * end, "a", 1.9), (0.6 * end, "o", 2.2), (end, "u", 2.6), soft=1.3),
             mouth((0, "e", 1.7), (0.12 * end, "a", 1.7), (0.5 * end, "a", 1.9), (end, "o", 2.3), soft=1.2))[i]
    shiver = flutter(n, (11, 15, 24)[i], curve(t, (0, 0.10), (0.35 * end, 0.25), (0.75 * end, (0.25, 0.85, 0.35)[i]), (end, 0.6)), rng)
    breath = lungs(t, loud, shape, shiver, rng, dark=(1.5, 1.2, 0.85)[i], snore=(-24, -12, -26)[i], wet=(-32, -20, -26)[i], drops=(6, 34, 12)[i])
    voice = mother_voice(t, pitches(t, (0, 118), (0.2 * end, 96), (end, 62)), loud * swell(t, 0, 0.12 * end, 0.85 * end), shape, rng,
                         twin=0.3, uneasy=0.02, breath=0.3)
    return within(mix((breath, 0), (voice * shiver, (-40, -26, -7)[i])), street(rng, 0.6), 0.22)


def lungs(t, loud, shape, shiver, rng, dark, snore, wet, drops):
    """A stream of air in a throat so wide that a person could stand in it. snore, wet: dB"""
    air = sigh(loud, shape, rng, dark=dark)
    deep = through(air, pipe)
    # What makes it a breath and not a wind: the bright part of the noise, which shows how the mouth moves
    bright = through(sigh(loud ** 1.3, shape, rng, dark=0.3), lambda f: high(f, 1100) * low(f, 6500))
    rattle = mother_voice(t, pitches(t, (0, 34), (t[-1], 41)), loud ** 1.5, shape, rng, twin=0.7, uneasy=0.05, bright=700, breath=0)
    slime = bubbles(t, moments(drops, loud, t, rng), rng.uniform(0.0025, 0.008, drops), rng, thick=2.6)
    return mix((mix((air, 0), (deep, -4), (bright, -13), (rattle, snore)) * shiver, 0), (slime, wet), (noise(t, 35, 110, rng) * loud, -14))


def mother_voice(t, pitch, loud, shape, rng, apart=9.0, late=0.028, breath=0.12, twin=0.10, uneasy=0.006, bright=1100.0, open=0.70, loop=False):
    """Her voice is two voices from one throat. They sing the same, but never quite together."""
    n, later = len(t), int(late * RATE)
    first = sing(pitch, loud, shape, rng, open, bright, breath, uneasy, 0.05, twin, loop, 7000)
    beside = 2 ** ((apart + 0.5 * apart * drift(n, 0.35, rng)) / 1200)
    second = sing(np.roll(pitch, later) * beside, np.roll(loud, later), shape, rng, open * 1.1, bright * 0.8, 0, uneasy * 1.4, 0.07, twin * 1.5, loop, 7000)
    return first + 0.72 * second


# D, F, E - D, A: her song for the young. The music at the birth is made of the same notes.
D, F, E, A = 73.42, 87.31, 82.41, 55.00


def hum(length, i, rng):
    """Her song: two short lines, and after each of them she has to breathe"""
    t = clock(length)
    n = len(t)
    notes = ((0.45, 2.70, D), (2.70, 4.05, F), (4.05, 6.25, E), (7.55, 9.35, D), (9.35, 12.45, A))
    pitch = pitches(t, *[(time, tone) for start, end, tone in notes for time in (start + 0.30, end - 0.10)], loop=length)
    loud = np.zeros(n)
    for start, end, tone in notes:      # Each note swells a little, and the next one takes it over.
        loud = np.maximum(loud, swell(t, start - 0.12, start + 0.42 * (end - start), end + 0.30, 0.55) * {F: 0.86, A: 1.15}.get(tone, 1.0))
    shaking = curve(t, (0, 0), *[(time, value) for start, end, _ in notes for time, value in ((start + 0.5, 0.0), (end - 0.35, 1.0), (end + 0.05, 0.1))], loop=length)
    pitch = pitch * 2 ** (22 * shaking * np.sin(2 * math.pi * round(4.4 * length) * t / length + 0.5 * drift(n, 0.4, rng)) / 1200)
    # Closed lips, which open on the long notes. A mouth not much larger than a woman's, under such a chest.
    shape = mouth((0, "M", 1.6), (0.9, "M", 1.55), (1.8, "u", 1.50), (2.8, "M", 1.5), (3.3, "u", 1.40), (4.3, "M", 1.5), (5.2, "u", 1.50), (6.2, "M", 1.6),
                  (7.8, "M", 1.55), (8.6, "u", 1.45), (9.5, "M", 1.55), (10.8, "u", 1.6), (12.4, "M", 1.7), loop=length, soft=1.3)
    song = mother_voice(t, pitch, loud, shape, rng, apart=8, bright=3000, open=0.50, breath=0.07, loop=True) * flutter(n, 23, 0.10, rng)
    chest = through(song, lambda f: low(f, 130, 1))
    # Between the lines she breathes in, softly, so as not to wake them.
    pauses = swell(t, 6.35, 7.05, 7.50) + swell(t, 12.75, 13.45, 13.90)
    air = sigh(pauses, mouth((0, "x", 2.0), (6.4, "u", 2.1), (7.4, "x", 1.7), (12.8, "u", 2.1), (13.8, "x", 1.7), loop=length, soft=1.3), rng, dark=0.9, loop=True)
    return within(mix((song, 0), (chest, -15), (air, -20)), street(rng, 0.8), 0.18, loop=True)


def hum_birth(length, i, rng):
    """The same song in her deepest voice. It swells and lets go, like the pain it covers."""
    t = clock(length)
    n, half = len(t), length / 2
    pitch = pitches(t, (0.15, D / 2), (0.95, D / 2), (1.35, F / 2), (1.85, F / 2), (2.25, E / 2), (3.1, D / 2 * 0.94),
                    (half + 0.15, D / 2), (half + 0.8, D / 2), (half + 1.2, F / 2), (half + 1.9, F / 2 * 1.06), (half + 2.4, E / 2), (half + 3.3, A / 2 * 1.15), loop=length)
    strain = swell(t, -0.05, 1.55, 3.45, 0.8) + 1.15 * swell(t, half - 0.05, half + 1.75, half + 3.6, 0.8)
    shape = mouth((0.1, "m", 2.9), (1.5, "o", 2.5), (2.4, "u", 2.7), (3.4, "m", 3.0),
                  (half + 0.1, "m", 2.9), (half + 1.7, "a", 2.6), (half + 2.6, "o", 2.7), (half + 3.5, "m", 3.0), loop=length)
    voice = mother_voice(t, pitch, strain ** 1.2, shape, rng, apart=14, twin=0.08 + 0.35 * np.clip(strain, 0, 1) ** 3, uneasy=0.008 + 0.012 * strain ** 2,
                         bright=600 + 1500 * np.clip(strain, 0, 1.2) ** 2, open=0.80 - 0.28 * np.clip(strain, 0, 1.1), breath=0.14, loop=True)
    shiver = flutter(n, 15, 0.06 + 0.22 * np.clip(strain, 0, 1) ** 2, rng)
    relief = swell(t, 2.75, 3.15, 3.85) + 1.2 * swell(t, half + 2.95, half + 3.3, half + 3.95)
    air = sigh(relief, mouth((0, "x", 2.7), (3.0, "a", 2.7), (3.8, "u", 3.0), (half + 3.2, "a", 2.7), (half + 3.9, "u", 3.0), loop=length, soft=1.5), rng, dark=1.4, loop=True)
    return within(mix((voice * shiver, 0), (air, -17), (noise(t, 30, 80, rng, True) * strain, -16)), street(rng, 0.8), 0.15, loop=True)


def call(length, i, rng):
    """She calls. It carries over the whole street: something between a whale, a cello and a woman. The third is two notes,
    high and low, as mothers everywhere call their children home."""
    t = clock(length)
    n, end = len(t), length - 1.0
    if i == 0:
        pitch = pitches(t, (0, 2 * A * 0.94), (0.35 * end, 2 * D), (0.50 * end, 2 * F), (0.68 * end, 2 * E), (0.88 * end, 2 * D * 0.96), (end, 2 * A * 0.9))
        loud = curve(t, (0, 0), (0.22 * end, 0.55), (0.48 * end, 1), (0.75 * end, 0.7), (end, 0))
        shape = mouth((0, "m", 1.9), (0.25 * end, "u", 1.8), (0.52 * end, "a", 1.7), (0.80 * end, "o", 1.8), (end, "m", 2.0), soft=1.4)
    elif i == 1:
        pitch = pitches(t, (0, D * 1.02), (0.30 * end, D * 1.2), (0.62 * end, 2 * D * 1.12), (0.72 * end, 2 * F), (0.80 * end, 2 * F * 0.97),
                        (0.86 * end, F * 1.02), (end, D * 0.8))        # Here her voice breaks.
        loud = curve(t, (0, 0), (0.20 * end, 0.45), (0.60 * end, 0.9), (0.76 * end, 1), (0.87 * end, 0.55), (end, 0))
        shape = mouth((0, "u", 2.2), (0.45 * end, "o", 1.9), (0.75 * end, "a", 1.6), (0.9 * end, "o", 2.0), (end, "u", 2.3), soft=1.4)
    else:
        pitch = pitches(t, (0, 2 * F * 0.90), (0.10 * end, 2 * F), (0.36 * end, 2 * F * 0.995), (0.46 * end, 2 * D), (0.70 * end, 2 * D * 0.99), (end, 2 * D * 0.90))
        loud = curve(t, (0, 0), (0.12 * end, 0.85), (0.34 * end, 0.9), (0.41 * end, 0.62), (0.52 * end, 1), (0.74 * end, 0.7), (end, 0))
        shape = mouth((0, "u", 1.9), (0.15 * end, "o", 1.7), (0.40 * end, "u", 1.8), (0.55 * end, "o", 1.7), (0.80 * end, "u", 1.9), (end, "m", 2.0), soft=1.5)
    shaking = np.sin(2 * math.pi * np.cumsum(4.9 + 0.5 * drift(n, 1, rng)) / RATE) * curve(t, (0, 0), (0.35 * end, 6), (0.6 * end, 18), (end, 26))
    pitch = pitch * 2 ** ((shaking + 10 * drift(n, 1.6, rng)) / 1200)
    tired = 0.12 + 0.35 * curve(t, (0, 0), (0.7 * end, 0.2), (end, 1))      # At its end her voice becomes rough.
    chest = mother_voice(t, pitch, loud, shape, rng, apart=11, twin=tired, breath=0.12, bright=900 + 3600 * loud ** 2, open=0.60)
    beside = 2 ** (7 / 1200 * (1 + drift(n, 0.8, rng)))
    lips = mouth((0, "u", 1.2), (0.5 * end, "a" if i < 2 else "o", 1.1), (end, "u", 1.2), soft=1.7)
    woman = sing(pitch * 2 * beside, loud ** 1.5, lips, rng, 0.68, 3400, 0.14, 0.007, 0.05)
    bow = noise(t, 600, 3000, rng) * loud ** 1.5 * (1 + 0.4 * drift(n, 22, rng))
    air = sigh(loud ** 1.2, shape, rng, dark=0.9)
    voice = mix((chest, 0), (woman, (-9, -8, -6)[i]), (bow, -31), (air, -23))
    return within(voice, street(rng, 1.7, 17), 0.55)


def notice(length, i, rng):
    """She has noticed something: a sudden soft breath in. Then nothing. The second one hesitates."""
    t = clock(length)
    end = (0.34, 0.46)[i]
    loud = (curve(t, (0, 0), (0.05, 0.4), (end * 0.8, 1), (end, 0.85), (end + 0.022, 0)) if i == 0 else
            curve(t, (0, 0), (0.05, 0.55), (0.15, 0.35), (0.22, 0.45), (end * 0.88, 1), (end, 0.8), (end + 0.02, 0)))
    shape = mouth((0, "u", 2.3), (end * 0.6, "x", 2.0), (end, "e", 1.8), soft=1.3)
    air = sigh(loud, shape, rng, dark=1.0)
    voice = sing(pitches(t, (0, 82), (end, 128 + 20 * i)), loud * 0.5, shape, rng, 0.9, 700, 0.6, 0.03, 0.2)
    lock = convolve(push(t, end + 0.012, 0.004), ring(*thing(6, 190, 1300, 4, rng)))         # The throat shuts.
    return within(mix((air, 0), (through(air, pipe), -7), (noise(t, 1500, 7000, rng) * loud ** 2, -21), (voice, -19), (lock, -17)), street(rng, 0.7), 0.25)


def curious(length, i, rng):
    """Hm? A soft hum that rises at its end. The second one is two hums, the third opens its mouth."""
    t = clock(length)
    n, end = len(t), length - 0.25
    if i == 0:
        pitch = pitches(t, (0, 84), (0.35 * end, 77), (0.60 * end, 84), (end, 131))
        loud = curve(t, (0, 0), (0.10, 0.7), (0.45 * end, 0.75), (0.80 * end, 1), (end, 0))
        shape = mouth((0, "M", 1.5), (0.5 * end, "M", 1.4), (0.85 * end, "u", 1.25), (end, "U", 1.25), soft=1.3)
    elif i == 1:
        pitch = pitches(t, (0, 92), (0.30 * end, 86), (0.46 * end, 90), (0.62 * end, 104), (end, 150))
        loud = curve(t, (0, 0), (0.08, 0.85), (0.32 * end, 0.6), (0.43 * end, 0.06), (0.56 * end, 0.8), (0.82 * end, 1), (end, 0))
        shape = mouth((0, "M", 1.5), (0.45 * end, "M", 1.5), (0.7 * end, "U", 1.3), (end, "M", 1.2), soft=1.3)
    else:
        pitch = pitches(t, (0, 70), (0.25 * end, 75), (0.55 * end, 73), (0.80 * end, 96), (end, 122))
        loud = curve(t, (0, 0), (0.20 * end, 0.6), (0.6 * end, 0.8), (0.85 * end, 1), (end, 0))
        shape = mouth((0, "M", 1.6), (0.35 * end, "U", 1.55), (0.75 * end, "o", 1.35), (end, "u", 1.3), soft=1.3)
    voice = mother_voice(t, pitch * 2 ** (9 * drift(n, 3, rng) / 1200), loud, shape, rng, apart=7, late=0.016, breath=0.10, bright=3000, open=0.50)
    air = sigh(curve(t, (0, 0.1), (0.5 * end, 0.3), (0.95 * end, 1), (length - 0.05, 0)), mouth((0, "m", 1.6), (end, "x", 1.5), soft=1.4), rng, dark=0.9)
    return within(mix((voice, 0), (air, -22)), street(rng, 0.6), 0.2)


def hunt(length, i, rng):
    """The breath turns into a rasp, and the rasp into a voice, and the voice is two, and nearly human."""
    t = clock(length)
    n, end = len(t), length - 0.35
    turn = (0.42, 0.34)[i] * end      # Here the voice comes out of the breath.
    grow = np.clip((t - turn * 0.6) / (0.35 * end), 0, 1)
    grow = grow * grow * (3 - 2 * grow)
    loud = curve(t, (0, 0), (0.10 * end, 0.35), (turn, 0.6), (0.62 * end, 1), (0.82 * end, 0.9), (end, 0))
    if i == 0:
        shape = mouth((0, "h", 1.9), (turn, "x", 1.6), (0.65 * end, "a", 1.35), (0.85 * end, "a", 1.3), (end, "x", 1.5))
        pitch = pitches(t, (0, 62), (turn, 74), (0.60 * end, 128), (0.80 * end, 136), (end, 92))
    else:       # Nearly a word: mine
        shape = mouth((0, "h", 1.8), (turn, "m", 1.6), (turn + 0.18, "m", 1.5), (0.58 * end, "a", 1.3), (0.78 * end, "i", 1.3), (0.90 * end, "n", 1.35), (end, "n", 1.5))
        pitch = pitches(t, (0, 66), (turn, 104), (0.55 * end, 121), (0.75 * end, 112), (end, 78))
    rough = curve(t, (0, 0.7), (turn, 0.8), (0.55 * end, 0.30), (0.75 * end, 0.10), (0.85 * end, 0.3), (end, 0.9))
    pitch = pitch * (1 + 0.012 * drift(n, 7, rng))
    chest = sing(pitch, loud * (0.25 + 0.75 * grow), shape, rng, 0.46, 2600, 0.35, 0.012 + 0.05 * rough ** 2, 0.10 + 0.15 * rough.mean(), rough)
    lips = (mouth((0, "x", 1.1), (0.7 * end, "a", 1.05), (end, "x", 1.1)) if i == 0 else
            mouth((0, "m", 1.1), (turn + 0.2, "m", 1.1), (0.60 * end, "a", 1.05), (0.80 * end, "i", 1.05), (end, "n", 1.1)))
    # The second voice is that of a woman, a fifth above.
    woman = sing(pitch * 1.498 * 2 ** (18 * drift(n, 1.5, rng) / 1200), loud * grow ** 1.5, lips, rng, 0.5, 3200, 0.25, 0.012, 0.08, 0.5 * rough)
    rasp_at, rasp_size = slips(t, 34 + 26 * grow, 0.55, rng)
    clicks = ticks(t, rasp_at, rasp_size)
    rasp = clicks * 30 + rng.standard_normal(n) * through(clicks, lambda f: low(f, 110, 1)) * 40
    rasp = moving(rasp, shape) * loud * (1 - 0.75 * grow)
    air = sigh(loud * (1 - 0.55 * grow), shape, rng, dark=0.6)
    wet = bubbles(t, moments(40, loud * (0.4 + rough), t, rng), rng.uniform(0.0015, 0.006, 40), rng, thick=2.5)
    return within(glue(mix((chest, 0), (woman, -4), (rasp, -5), (air, -10), (wet, -24)), 1.6), street(rng, 0.8), 0.25)


# ================================================================ The mother: body

def creak_skin(length, i, rng):
    """Skin that is stretched, and joints as thick as trees: they groan more than they click"""
    t = clock(length)
    n, end = len(t), length - 0.18
    # How often it slips (time, times per second), how hard it is pulled (time, strength), how rough, how high, how many joints crack
    often, pulled, rough, tone, joints = (
        (((0, 24), (0.35, 62), (0.75, 96), (1, 30)), ((0, 0), (0.15, 0.6), (0.55, 1), (0.85, 0.55), (1, 0)), 0.22, 1.00, 1),
        (((0, 110), (0.3, 72), (0.7, 38), (1, 15)), ((0, 0), (0.08, 1), (0.30, 0.7), (0.70, 0.25), (1, 0)), 0.38, 0.72, 3),
        (((0, 40), (0.5, 150), (0.75, 205), (1, 120)), ((0, 0), (0.30, 0.15), (0.75, 0.8), (0.90, 1), (1, 0)), 0.12, 1.30, 0),
        (((0, 15), (0.30, 44), (0.45, 22), (0.8, 78), (1, 26)), ((0, 0), (0.18, 0.9), (0.36, 0.2), (0.48, 0.15), (0.78, 1), (1, 0)), 0.50, 0.60, 4),
        (((0, 130), (0.25, 84), (0.55, 168), (1, 48)), ((0, 0), (0.10, 0.8), (0.22, 0.25), (0.40, 0.9), (0.52, 0.3), (0.70, 1), (1, 0)), 0.20, 0.90, 2))[i]
    line = curve(t, *[(x * end, y) for x, y in often]) * (1 + 0.06 * drift(n, 9, rng))
    strain = curve(t, *[(x * end, y) for x, y in pulled]) * restless(n, 6, 0.3, rng, 0.2, 2)
    at, strength = slips(t, line, rough, rng)
    # Each slip is soft, because so much has to move. It is more like a bow on a rope than like a click.
    force = through(ticks(t, at, np.minimum(strength, 2.5) ** 0.8 * np.interp(at, t, strain)), lambda f: low(f, 380, 1) * low(f, 2400, 1))
    tones = np.array([88, 134, 201, 292, 415, 600, 860, 1250, 1840]) * tone * rng.uniform(0.93, 1.07, 9)
    gains, sharp = (0.7, 0.9, 1, 1, 1, 0.9, 0.8, 0.7, 0.5), (7, 8, 9, 10, 10, 11, 12, 12, 12)
    bend = curve(t, (0, 1), (0.5 * end, 1.14), (end, 0.94))       # What is under tension sounds higher.

    def body(s, f):
        return sum(g * bell(f[None], (hz * np.interp(s, t, bend))[:, None], hz / q) for hz, g, q in zip(tones, gains, sharp))

    trunk = moving(force, body, frame=2048)
    at2, strength2 = slips(t, 3.7 * line, 0.16, rng)
    skin = lambda f: bells(f, np.array([760, 1180, 1750, 2600]) * tone, (90, 130, 190, 320), (1, 0.8, 0.6, 0.3)) * low(f, 1500, 1)
    leather = through(ticks(t, at2, strength2 * np.interp(at2, t, strain) ** 2), skin)
    rub = noise(t, 240, 1500, rng) * strain * peak(through(ticks(t, at, strength), lambda f: low(f, 25, 1)))
    pops = np.zeros(n)
    for x in rng.uniform(0.15, 0.85, joints) * end:
        pops += crack(t, x, (190, 1500), rng, 6, 0.012, 8) * rng.uniform(0.4, 1)
    return within(mix((trunk, 0), (leather, -14), (rub, -20), (pops, -4 if joints else None)), street(rng, 0.6), 0.2)


def touch(length, i, rng):
    """A large soft hand is laid on wood or on roof tiles, and the fingers settle."""
    t = clock(length)
    # When the fingers arrive, how strongly, how soft they are, and what is under them. Baked clay is short and clear, boards have a hollow behind.
    at, size, soft, under = (
        ((0, 0.062, 0.104, 0.151, 0.192), (1.0, 0.6, 0.7, 0.55, 0.4), 0.010, dict(lowest=112, fall=0.30)),                                  # A wall
        ((0, 0.052, 0.118, 0.171, 0.246), (0.9, 1.0, 0.7, 0.8, 0.6), 0.006, dict(lowest=430, quality=9, fall=0.25, highest=5600)),          # Tiles
        ((0, 0.009, 0.016), (1.0, 0.7, 0.6), 0.008, dict(lowest=165, fall=0.15)),                                                           # One flat pat
        ((0, 0.071, 0.133, 0.262), (0.30, 0.42, 0.55, 1.0), 0.004, dict(lowest=640, quality=7, fall=0.25, highest=6200)),                   # Tiles, the palm last
        ((0, 0.120, 0.186, 0.262, 0.345), (1.0, 0.5, 0.62, 0.5, 0.45), 0.018, dict(lowest=84, fall=0.36)))[i]                               # Slow and heavy
    tiles = i in (1, 3)
    at = 0.005 + np.array(at) * rng.uniform(0.95, 1.05)
    # A fingertip as large as a pillow does not land all at once. Point after point of it comes down.
    points = [(a + soft * d, rng.uniform(0.35, 0.6) * (soft + 0.002), s * rng.uniform(0.4, 1)) for a, s in zip(at, size) for d in np.sort(rng.random(4))]
    wood = knocks(t, points, rng, **under)
    flesh = sum(s * blow(t, a, 0.008, (0.018, 0.014, 0.024, 0.012, 0.030)[i]) * noise(t, 80, 420, rng) for a, s in zip(at, size))
    skin = sum(s * blow(t, a, 0.004, 0.009) * noise(t, 450, 2600, rng) for a, s in zip(at, size))
    loose, rings = ((1100, 5600), 14) if tiles else ((500, 3000), 6)
    rattle = np.zeros(len(t))
    for a, s in zip(at, size):
        rattle += crack(t, a + rng.uniform(0.004, 0.02), loose, rng, 6, 0.018, rings) * s
    creak = np.zeros(len(t))
    if i == 4:
        creak = squeal(t, curve(t, (0.1, 40), (0.3, 92), (length - 0.05, 30)), 0.3, swell(t, 0.10, 0.30, length - 0.08), spread(168, 7, rng), rng, 9, 900)
    air = blow(t, 0.005, 0.02, 0.05) * noise(t, 35, 90, rng)
    return within(mix((flesh, (-5, -9, -3, -8, -4)[i]), (wood, 0), (skin, (-14, -18, -8, -14, -17)[i]), (rattle, -6 if tiles else -19),
                      (creak, -12 if i == 4 else None), (air, -13)), street(rng, 0.4), 0.18)


def belly(length, i, rng):
    """Deep inside her something turns around: gurgling, sliding, and a kick against the wall"""
    t = clock(length)
    n, end = len(t), length - 0.15
    move = np.clip(curve(t, (0, 0), (0.2 * end, 0.8), (0.45 * end, 0.35), (0.7 * end, 1), (end, 0)) * (1 + 0.6 * drift(n, 5, rng)), 0, 2)
    # Bubbles come in groups: one narrow place lets several of them through, each a little higher than the one before.
    groups, fewest, most = ((5, 2, 6), (19, 3, 9), (9, 2, 5))[i]
    at, radii = [], []
    for start in moments(groups, move, t, rng):
        many = rng.integers(fewest, most)
        at.append(start + np.cumsum(rng.uniform(0.012, 0.045, many)))
        radii.append(rng.uniform(0.008, 0.024) * 0.90 ** np.arange(many) * rng.uniform(0.9, 1.1, many))
    at, radii = np.concatenate(at), np.concatenate(radii)
    gurgle = bubbles(t, at[at < end], radii[at < end], rng, thick=3.4, rise=0.10)
    squeeze = mouth((0, "u", 2.6), (0.35 * end, "o", 1.9), (0.6 * end, "u", 2.9), (0.85 * end, "x", 2.0), (end, "u", 3))
    slip_at, strength = slips(t, curve(t, (0, 12), (0.4 * end, 34), (0.7 * end, 17), (end, 40)), 0.5, rng)
    slide = moving(through(ticks(t, slip_at, strength), lambda f: low(f, 420, 1)) * move, squeeze)
    fluid = noise(t, 60, 420, rng) * move * np.clip(0.6 + 0.4 * drift(n, 11, rng), 0, 2)
    kicks = np.zeros(n)
    for x, s in (((0.62, 1.0),), ((0.30, 0.6), (0.44, 1.0)), ((0.20, 0.8), (0.66, 1.0), (0.80, 0.5)))[i]:
        x *= end
        sinking = 58 * (1 + 0.4 * np.exp(-np.maximum(t - x, 0) / 0.03))
        kicks += s * (blow(t, x, 0.020, 0.045) * np.sin(2 * math.pi * np.cumsum(sinking) / RATE) + 0.8 * blow(t, x, 0.012, 0.035) * noise(t, 60, 260, rng))
    inside = mix((gurgle, (-6, 0, -3)[i]), (slide, (-9, -8, 0)[i]), (fluid, -8), (kicks, (2, -6, 0)[i]))
    # All of this is heard through her flesh.
    return through(inside, lambda f: low(f, 620, 1) * low(f, 1800, 1) * (1 + 0.8 * bell(f, 105, 60) + 0.7 * bell(f, 260, 140)))


def tear(length, i, rng):
    """The membrane gives way: a few threads first, then all of them, and what was behind it slides out"""
    t = clock(length)
    end = length - 0.3
    speed = curve(t, (0, 0.03), (0.18 * end, 0.10), (0.36 * end, 0.35), (0.62 * end, 1), (0.80 * end, 0.6), (end, 0.02))
    count = 2600
    at = moments(count, speed ** 1.6 * restless(len(t), 16, 0.6, rng), t, rng)
    # The shorter what is left, the higher it sounds.
    center = np.interp(at, t, curve(t, (0, 900), (0.6 * end, 2100), (end, 3300)))
    threads = grains(t, at, uneven(count, rng), center * 2 ** rng.normal(0, 0.75, count), 0.0003 * 7 ** rng.random(count), rng)
    snaps = sum(crack(t, x, (300, 2600), rng, 9, 0.02, 3) * rng.uniform(0.4, 1) for x in (0.06, 0.15, 0.30, 0.46, 0.60, 0.72) * np.array(end))
    opening = mouth((0, "u", 1.6), (0.5 * end, "x", 1.4), (0.8 * end, "a", 1.1), (end, "u", 1.7), soft=1.6)
    skin = moving(rng.standard_normal(len(t)), opening) * speed ** 1.3 * restless(len(t), 28, 0.5, rng)
    wet = bubbles(t, moments(160, speed * t + 0.06 * swell(t, 0.5 * end, 0.85 * end, end), t, rng), 0.0009 * 11 ** rng.random(160), rng, thick=2.6, rise=0.2)
    slip = noise(t, 90, 480, rng) * swell(t, 0.45 * end, 0.78 * end, end + 0.1) * restless(len(t), 9, 0.5, rng, 0.1, 3)
    return within(mix((threads, 0), (snaps, -7), (skin, -7), (wet, -4), (slip, -8)), street(rng, 0.4), 0.15)


def drop(length, i, rng):
    """Something thick and wet falls to the ground, and a few drops after it"""
    t = clock(length)
    splat = blow(t, 0.004, 0.004, 0.030) * noise(t, 120, 900, rng) + 0.55 * blow(t, 0.004, 0.002, 0.012) * noise(t, 900, 6000, rng)
    thud = blow(t, 0.004, 0.008, 0.045) * np.sin(2 * math.pi * np.cumsum(88 * (1 + 0.6 * np.exp(-t / 0.02))) / RATE)
    # It clings to the ground for a moment.
    hollow = mouth((0, "a", 1.6), (0.07, "u", 1.3), (0.16, "i", 1.5), (0.3, "u", 2.0), soft=1.2)
    suck = moving(rng.standard_normal(len(t)), hollow) * (swell(t, 0.02, 0.06, 0.15) + 0.35 * swell(t, 0.14, 0.18, 0.30))
    close = bubbles(t, 0.006 + 0.13 * rng.random(26) ** 1.8, 0.0016 * 6 ** rng.random(26), rng, thick=2.2, rise=0.4)
    late = np.sort(0.18 + (length - 0.45) * rng.random(9) ** 1.4)
    after = bubbles(t, late, rng.uniform(0.0011, 0.0034, 9), rng, thick=1.6, rise=0.22)
    after = after + 0.003 * grains(t, late, rng.uniform(0.3, 1, 9), rng.uniform(2500, 6000, 9), np.full(9, 0.0012), rng)
    return within(mix((splat, 0), (thud, -2), (suck, -9), (close, -3), (after, -13)), street(rng, 0.4), 0.18)


def fluid(length, i, rng):
    """A warm flood breaks out of her, falls to the ground and runs away"""
    t = clock(length)
    n = len(t)
    flow = curve(t, (0, 0), (0.05, 0.8), (0.16, 1), (0.40, 0.55), (0.75, 0.30), (1.2, 0.17), (length - 0.30, 0.10), (length - 0.05, 0))
    count, uneven_flow = 1700, restless(n, 8, 0.5, rng, 0.1)
    at = moments(count, flow ** 0.8 * uneven_flow, t, rng)
    # The gush has large bubbles, what trickles away later has small ones.
    largest = np.interp(at, t, curve(t, (0, 0.013), (0.3, 0.008), (0.8, 0.0038), (length, 0.0022)))
    many = bubbles(t, at, 0.0007 * (largest / 0.0007) ** rng.random(count), rng, thick=1.8, rise=0.2) * flow ** 0.25

    def gush(s, f):
        return bell(f[None], (480 + 1100 * np.interp(s, t, flow))[:, None], 1100.0) + 0.5 * bell(f, 3600, 4200)[None]

    rush = moving(rng.standard_normal(n), gush) * flow ** 1.3 * restless(n, 14, 0.35, rng, 0.1)
    splash = grit(t, 2200, flow * uneven_flow, (1600, 11000), rng, (0.0003, 0.0016)) * flow ** 0.3
    weight = blow(t, 0.008, 0.05, 0.13) * noise(t, 45, 200, rng)
    lumps = sum(blow(t, x, 0.008, 0.03) * noise(t, 90, 900, rng) * s for x, s in ((0.07, 1), (0.19, 0.7), (0.41, 0.5), (0.70, 0.25)))
    return within(mix((many, 0), (rush, -3), (splash, -10), (weight, -3), (lumps, -5)), street(rng, 0.45), 0.18)


# ================================================================ The children: hands and legs

def boards(rng, lowest=92, quality=3.6, fall=0.5, highest=3800):
    """Floorboards on their joists: a broad, short thud. quality: how long they ring, counted in their own swings. With so
    little of it the tones flow into each other. If a single one stood out, it would sound like a drum."""
    count = round(9 * math.log2(highest / lowest))
    tones = lowest * (highest / lowest) ** (0.65 * np.linspace(0, 1, count) + 0.35 * np.sort(rng.random(count)))
    lasts = quality / (math.pi * tones) * (tones / lowest) ** 0.3 * rng.uniform(0.6, 1.3, count)
    return ring(tones, lasts, (lowest / tones) ** fall * rng.uniform(0.35, 1, count) * rng.choice([-1, 1], count))


def knocks(t, contacts, rng, **wood):
    """Several contacts with the same wood: (time, how long it lasts, strength). Each is at another place, so each wakes other
    tones of it."""
    return sum((convolve(push(t, at, width, strength), boards(rng, **wood)) for at, width, strength in contacts), np.zeros(len(t)))


def child_step(length, i, rng):
    """A bare palm is patted on floorboards. It is damp, so it sticks a little when it is lifted."""
    t = clock(length)
    # How soft the hand is, its weight (dB), when it is lifted, Hz of the floor and how dull it is, how flat the hand lands (dB), contacts
    width, weight, lift, tone, fall, flat, touches = (
        (0.0024, -6, 0.085, 116, 0.40, -7, ((0, 1),)),                                                  # Flat
        (0.0042, -1, 0.130, 82, 0.55, -16, ((0, 1), (0.031, 0.35), (0.046, 0.4), (0.062, 0.3))),        # Soft, then its fingers
        (0.0013, -13, 0.060, 176, 0.22, -4, ((0, 1),)),                                                 # Quick
        (0.0050, 1, 0.155, 72, 0.50, -17, ((0, 1), (0.012, 0.5))),                                      # Heavy
        (0.0019, -9, 0.120, 134, 0.35, -9, ((0, 0.35), (0.013, 0.4), (0.024, 0.45), (0.047, 1))),       # Fingers first
        (0.0030, -4, 0.110, 96, 0.45, -8, ((0, 0.75), (0.052, 1))))[i]                                  # The heel of the hand before the rest
    at = 0.004
    floor = knocks(t, [(at + a, width * rng.uniform(0.85, 1.2), s) for a, s in touches], rng, lowest=tone, fall=fall)
    # Between the hollow of the hand and the wood there is air. It is squeezed out.
    pop = sum(s * blow(t, at + a, 0.002, 0.008) * noise(t, 230 + tone, 850 + 2 * tone, rng) for a, s in touches)
    slap = sum(s * blow(t, at + a, 0.0010, 0.0045) * noise(t, 900, 5600, rng) for a, s in touches)
    pad = blow(t, at + touches[-1][0], 0.005, 0.016) * noise(t, 60, 220, rng)
    peel = np.zeros(len(t))
    if at + lift + 0.03 < length:
        peel = grains(t, at + lift + 0.012 * rng.random(9), uneven(9, rng), rng.uniform(900, 4200, 9), np.full(9, 0.0011), rng)
    return within(mix((floor, 0), (pop, -5), (slap, flat), (pad, weight)) + peel * 0.03, chamber(rng), 0.30)


def child_thin(length, i, rng):
    """Its thin legs tick on the boards: one, two in a row, one that scratches, and three"""
    t = clock(length)
    ticks_at = ((0.004,), (0.004, 0.071), (0.004,), (0.004, 0.052, 0.128))[i]
    hits = list(zip(ticks_at, (1.0, rng.uniform(0.5, 0.8), rng.uniform(0.6, 0.9))))
    contacts = [(a, rng.uniform(0.0003, 0.0006), s) for a, s in hits]
    board = knocks(t, contacts, rng, lowest=(290, 240, 350, 265)[i], quality=5, fall=0.25, highest=6500)
    nail = np.zeros(len(t))
    for a, s in hits:       # The tip is as hard as a fingernail, so it touches for a tenth of a millisecond only.
        tip = push(t, a, rng.uniform(0.00010, 0.00020))
        nail += s * peak(convolve(tip, ring(*thing(14, (1900, 1500, 2500, 1700)[i] * rng.uniform(0.9, 1.1), 11000, 9, rng, fall=0.15))))
    many, slide, loud = (180, swell(t, 0.014, 0.05, 0.14), -3) if i == 2 else (24, swell(t, 0.014, 0.03, 0.05), -24)
    scratch = grit(t, many, slide, (1800, 9000), rng, (0.0002, 0.0009))
    return within(mix((board, 0), (nail, -6), (scratch, loud)), chamber(rng), 0.28)


def child_tap(length, i, rng):
    """Fingers on a wall. It knocks as it has seen it, but not in a way that means anything."""
    t = clock(length)
    taps = (((0, 1), (0.13, 0.7)), ((0, 0.6), (0.045, 0.7), (0.095, 0.8), (0.15, 1)), ((0, 1), (0.21, 0.9)), ((0, 0.5), (0.09, 1), (0.31, 0.45)))[i]
    hits = [(0.004 + a + rng.uniform(-0.006, 0.006) * (a > 0), rng.uniform(0.0009, 0.0016), s) for a, s in taps]
    wall = knocks(t, hits, rng, lowest=(150, 215, 120, 180)[i], quality=4.6, fall=0.30)      # Thin boards or plaster, with nothing behind
    tip = convolve(sum(push(t, a, 0.3 * w, s) for a, w, s in hits), ring(*thing(12, 900, 5600, 4, rng, fall=0.2)))
    soft = sum(s * blow(t, a, 0.002, 0.007) * noise(t, 200, 1100, rng) for a, _, s in hits)
    return within(mix((wall, 0), (tip, -6), (soft, -8)), chamber(rng), 0.32)


def child_fall(length, i, rng):
    """A heavy soft body falls onto the floorboards, and its limbs after it: flat on its side, so that the floor complains; or
    first on its knees, and then it slides a little"""
    t = clock(length)
    # (time, how strong, how long). A body is not a stone: hip, back and shoulder arrive one after the other.
    hits = (((0.006, 0.7, 0.012), (0.021, 1.0, 0.016), (0.047, 0.6, 0.010)) if i == 0 else
            ((0.006, 0.40, 0.007), (0.052, 0.45, 0.007), (0.235, 0.8, 0.013), (0.262, 1.0, 0.018)))
    first = hits[-1][0]
    limbs = [(first + d, rng.uniform(0.14, 0.38) * 0.9 ** k, rng.uniform(0.002, 0.005)) for k, d in enumerate(np.cumsum(rng.uniform(0.045, 0.13, (6, 4)[i])) + 0.07)]
    limbs = [limb for limb in limbs if limb[0] < length - 0.15]
    floor = knocks(t, [(a, w, s) for a, s, w in (*hits, *limbs)], rng, lowest=(64, 78)[i], fall=(0.28, 0.40)[i])
    body = sum(s * blow(t, a, w * 0.6, 0.040) * noise(t, 42, 170, rng) for a, s, w in hits)
    flesh = sum(s * blow(t, a, 0.004, 0.018) * noise(t, 200, 1900, rng) for a, s, w in (*hits, *limbs))
    bones = knocks(t, [(a, 0.0008, s) for a, s, w in limbs], rng, lowest=340, quality=6, fall=0.3, highest=5200)
    air = sigh(blow(t, first + 0.02, 0.03, 0.09), mouth((0, "x", 0.95), (0.4, "u", 1.1)), rng, dark=0.8)      # The breath is knocked out of it.
    if i == 0:
        at, strength = slips(t, 46 * swell(t, first + 0.1, first + 0.3, first + 0.62), 0.5, rng)
        after = through(ticks(t, at, strength), lambda f: bells(f, (260, 410, 690, 1100), (22, 34, 60, 90), (1, 0.9, 0.7, 0.4)))
    else:           # Damp skin on varnish
        after = squeal(t, curve(t, (0.30, 210), (0.42, 330), (0.60, 150)), 0.18, swell(t, 0.29, 0.38, 0.62), (430, 720, 1150, 1900, 3100), rng, 4, 2600)
        after = after + 0.5 * even(noise(t, 500, 4200, rng) * swell(t, 0.27, 0.36, 0.64))
    parts = mix((floor, 0), (body, -6), (flesh, -7), (bones, -10), (air, -20), (after, (-19, -12)[i]))
    return within(parts, chamber(rng, 0.4), 0.33)


# ================================================================ The children: voices

def speak(t, words, size=0.78):
    """Turns syllables into lines. words: (start, seconds, first sound, second sound, Hz at the start, in the middle and at
    the end, loudness[, size]). Returns the pitch, the loudness, the breath before each syllable, and the mouth."""
    tones, shapes, loud, puffs = [], [], np.zeros(len(t)), np.zeros(len(t))
    for start, long, first, second, *hz, strength in [(*w[:7], w[7]) for w in words]:
        opens = start + min(0.07, 0.32 * long)
        closed = dict(m=0.45, n=0.45, b=0.14, d=0.14, g=0.14, w=0.55, h=0.05).get(first, 0.9)
        shapes += [(start, first), (opens, second), (start + 0.92 * long, second)]
        tones += [(start, hz[0]), (start + 0.45 * long, hz[1]), (start + 0.98 * long, hz[2])]
        syllable = curve(t, (start - 0.022, 0), (start + 0.008, closed), (opens - 0.012, closed * 1.15), (opens + 0.018, 1), (start + 0.62 * long, 0.86), (start + long, 0))
        loud = np.maximum(loud, strength * syllable)
        if first == "h":
            puffs = np.maximum(puffs, strength * swell(t, start - 0.045, start + 0.01, opens + 0.03))
        elif first in "bdg":        # The lips burst open.
            puffs = np.maximum(puffs, 0.8 * strength * blow(t, opens - 0.010, 0.003, 0.012))
    sizes = {k: w[8] for k, w in enumerate(words) if len(w) > 8}
    shapes = [(*shape, sizes.get(k // 3, size)) for k, shape in enumerate(shapes)]
    return pitches(t, *tones), loud, puffs, mouth(*shapes, soft=1.8)      # A small soft mouth swallows a lot, so nothing in it whistles.


def child_voice(t, words, rng, size=0.78, deep=0.16, breath=0.10, twin=0.06, uneasy=0.010, open=0.62, tremble=0.0, puff=-13):
    """A child's voice. Under it there is another one that is too deep for it, and sometimes it comes through."""
    n = len(t)
    pitch, loud, puffs, shape = speak(t, words, size)
    if tremble:
        pitch = pitch * 2 ** (tremble * np.sin(2 * math.pi * np.cumsum(7.6 + 1.0 * drift(n, 2, rng)) / RATE) / 1200)
        loud = loud * (1 - 0.0035 * tremble * (0.5 + 0.5 * np.sin(2 * math.pi * np.cumsum(7.6 + 1.0 * drift(n, 2, rng)) / RATE + 1)))
    pitch = pitch * 2 ** (14 * drift(n, 5, rng) / 1200)
    above = sing(pitch, loud, shape, rng, open, 1800 + 3600 * loud, breath, uneasy, 0.07, twin)
    below = sing(pitch * 0.5 * 2 ** (13 * drift(n, 2, rng) / 1200), loud * deep, larger(shape, 1.35), rng, 0.5, 1700, 0.05, 0.016, 0.09, 0.2)
    voice = above + below
    return voice + peak(sigh(puffs, shape, rng, dark=0.25)) * np.abs(voice).max() * db(puff) if puffs.any() else voice


def child_giggle(length, i, rng):
    """It has heard someone laugh, and it likes how that feels: quick, then too deep, then through its nose"""
    t = clock(length)
    words = (
        ((0.05, 0.085, "h", "i", 410, 440, 400, 0.7), (0.19, 0.085, "h", "i", 450, 490, 430, 0.9), (0.325, 0.09, "h", "e", 470, 500, 440, 1.0),
         (0.465, 0.10, "h", "e", 420, 430, 360, 0.7), (0.66, 0.13, "h", "i", 520, 640, 760, 0.28)),
        ((0.05, 0.11, "h", "e", 330, 350, 300, 0.8), (0.24, 0.11, "h", "e", 340, 360, 310, 0.9),
         (0.44, 0.13, "h", "x", 176, 170, 150, 1.0, 1.15), (0.64, 0.17, "h", "x", 158, 150, 122, 0.8, 1.25)),
        ((0.04, 0.10, "n", "n", 390, 420, 380, 0.8), (0.18, 0.09, "n", "n", 430, 450, 400, 1.0), (0.31, 0.09, "n", "n", 440, 470, 400, 0.9),
         (0.45, 0.10, "n", "n", 400, 400, 330, 0.7), (0.66, 0.24, "n", "i", 340, 420, 610, 0.8)))[i]
    voice = child_voice(t, words, rng, deep=(0.12, 0.4, 0.15)[i], breath=0.22, twin=(0.05, 0.25, 0.05)[i])
    snort = sigh(swell(t, 0.52, 0.60, 0.68), mouth((0, "n", 0.8)), rng, dark=0.4) if i == 2 else np.zeros(len(t))
    return within(mix((voice, 0), (snort, -17 if i == 2 else None)), chamber(rng), 0.26)


def child_babble(length, i, rng):
    """It tries out sounds, as babies do. Sometimes another, much larger voice comes out, and it wonders about that."""
    t = clock(length)
    words = (
        ((0.05, 0.17, "b", "a", 330, 345, 300, 0.9), (0.27, 0.24, "b", "a", 310, 330, 235, 1.0)),
        ((0.04, 0.19, "m", "a", 300, 320, 290, 0.8), (0.27, 0.19, "m", "a", 320, 350, 300, 1.0), (0.51, 0.30, "m", "a", 150, 143, 116, 0.95, 1.2)),
        ((0.05, 0.30, "u", "a", 260, 340, 390, 0.9), (0.38, 0.22, "w", "a", 380, 340, 290, 1.0), (0.64, 0.30, "w", "o", 280, 250, 205, 0.8)),
        ((0.04, 0.14, "d", "a", 360, 370, 340, 0.8), (0.21, 0.14, "d", "a", 370, 390, 350, 0.9), (0.38, 0.15, "d", "a", 390, 410, 330, 1.0),
         (0.62, 0.52, "n", "a", 230, 128, 104, 1.0, 1.1)),
        ((0.05, 0.40, "g", "u", 290, 350, 310, 0.9), (0.52, 0.18, "a", "a", 330, 340, 310, 0.8), (0.72, 0.21, "b", "a", 300, 290, 170, 1.0),
         (1.08, 0.40, "x", "e", 300, 330, 520, 0.8)))[i]
    voice = child_voice(t, words, rng, deep=(0.14, 0.30, 0.18, 0.45, 0.16)[i], twin=(0.05, 0.2, 0.05, 0.35, 0.08)[i], breath=0.12)
    spit = bubbles(t, moments(7, np.interp(t, *zip(*[(w[0], 1) for w in words])) * (t < length - 0.2), t, rng), rng.uniform(0.0010, 0.0024, 7), rng, thick=2.2, rise=0.2)
    return within(mix((voice, 0), (spit, -27)), chamber(rng), 0.26)


def child_whimper(length, i, rng):
    """It is afraid, or alone, or both. Small sounds through a closed mouth"""
    t = clock(length)
    words = (
        ((0.05, 0.27, "M", "U", 345, 480, 372, 0.8), (0.40, 0.42, "M", "U", 455, 398, 236, 1.0)),
        ((0.05, 0.13, "M", "M", 470, 500, 440, 0.6), (0.23, 0.13, "M", "U", 485, 505, 430, 0.8), (0.41, 0.46, "M", "x", 500, 455, 270, 1.0)),
        ((0.06, 0.62, "M", "U", 310, 470, 380, 0.9), (0.76, 0.32, "U", "M", 370, 290, 165, 0.8, 0.95)))[i]
    voice = child_voice(t, words, rng, size=0.72, deep=(0.12, 0.10, 0.30)[i], breath=0.34, tremble=(62, 30, 55)[i], open=0.47, uneasy=0.022, twin=(0.10, 0.06, 0.22)[i])
    # Now and then the voice breaks, and only air is left.
    broken = 1 - 0.8 * sum(swell(t, x, x + 0.018, x + 0.045) for x in ((0.21, 0.56), (0.44, 0.70), (0.33, 0.93))[i])
    sniff = sigh(swell(t, *((0.80, 0.90, 0.96), (0.90, 0.98, 1.05), (0.02, 0.05, 0.08))[i]), mouth((0, "x", 0.8), (1.0, "i", 0.8)), rng, dark=0.2, lowest=300)
    return within(mix((voice * broken, 0), (sniff, -18)), chamber(rng), 0.26)


def child_call(length, i, rng):
    """It calls its mother: ma, maa. The first is a question. The second one is not."""
    t = clock(length)
    words = ((0.03, 0.46, "m", "a", 310, 385, 350, 0.75), (0.56, 1.02, "m", "a", 400, 530, 372, 1.0))
    grown = curve(t, (0, 0.05), (0.55, 0.10), (0.95, 0.55), (1.30, 0.30), (1.6, 0.8))
    voice = child_voice(t, words, rng, size=0.80, deep=0.20 + 0.5 * grown, breath=0.07, twin=grown, uneasy=0.010, open=0.44, tremble=9)
    # A cry for help cuts through everything: the ear is made to hear it.
    voice = through(glue(voice, 1.6), lambda f: 1 + 1.6 * bell(f, 3300, 2400))
    return within(voice, street(rng, 1.2, 15), 0.34)


def child_surprise(length, i, rng):
    """A gasp and a small oh; and two gasps, with an oh that is too deep"""
    t = clock(length)
    if i == 0:
        breath = curve(t, (0, 0), (0.02, 0.6), (0.13, 1), (0.165, 0))
        words = ((0.0, 0.14, "i", "i", 520, 610, 700, 0.22), (0.24, 0.24, "u", "o", 370, 420, 540, 1.0))
    else:
        breath = swell(t, 0.0, 0.05, 0.085) + 1.2 * swell(t, 0.095, 0.17, 0.215)
        words = ((0.29, 0.33, "o", "u", 240, 190, 260, 1.0, 0.95),)
    gasp = sigh(breath, mouth((0, "u", 0.9), (0.15, "i", 0.8), (0.25, "o", 0.8)), rng, dark=0.2)
    return within(mix((child_voice(t, words, rng, breath=0.25, deep=0.25), 0), (gasp, -4)), chamber(rng), 0.28)


# When people cough, laugh and cry: (seconds, how strong, how long). The children copy the player's rhythm exactly.
COUGHS = (((0.02, 1.0, 0.25), (0.43, 0.75, 0.26)), ((0.02, 0.75, 0.20), (0.29, 1.0, 0.24), (0.63, 0.5, 0.26)), ((0.02, 0.8, 0.22), (0.36, 0.8, 0.22), (0.70, 0.8, 0.34)))
LAUGH = ((0.04, 0.8), (0.24, 1.0), (0.43, 0.95), (0.63, 0.8), (0.84, 0.6))


def child_cough(length, i, rng):
    """It copies the player's cough. The rhythm is right, and the voice is not: it does not cough, it says a cough."""
    t = clock(length)
    hz, size = ((172, 160, 128), (146, 138, 112), (330, 300, 250))[i], (1.02, 1.15, 0.80)[i]
    words = [(start, long * 0.92, "h", "x" if k % 2 == 0 else "a", *(tone * (1 - 0.05 * k) for tone in hz), strength, size)
             for k, (start, strength, long) in enumerate(COUGHS[i])]
    if i == 2:      # The last one ends as a question: was that right?
        words[-1] = (*words[-1][:4], 300, 330, 500, 0.8, 0.80)
    voice = child_voice(t, words, rng, deep=(0.35, 0.5, 0.2)[i], twin=(0.25, 0.45, 0.1)[i], breath=0.16, open=0.5, puff=-7)
    throat = sum(s * blow(t, a, 0.006, 0.03) * noise(t, 500, 3000, rng) for a, s, _ in COUGHS[i])
    return within(mix((voice, 0), (throat, -17)), chamber(rng), 0.28)


def child_laugh(length, i, rng):
    """It copies a laugh: every ha is the same as the one before, and the last one does not know when to stop."""
    t = clock(length)
    if i == 0:
        words = [(start, 0.13, "h", "a", 131, 131, 127, strength, 1.12) for start, strength in LAUGH]
        words[-1] = (0.84, 0.50, "h", "a", 131, 124, 92, 0.85, 1.12)
    else:
        words = [(start, 0.12, "h", "a", hz, hz * 1.05, hz * 0.9, strength, 0.95) for (start, strength), hz in zip(LAUGH, (290, 290, 290, 146, 290))]
        words += [(1.08, 0.30, "h", "e", 146, 146, 200, 0.6, 1.1)]
    return within(child_voice(t, words, rng, deep=(0.5, 0.3)[i], twin=(0.30, 0.18)[i], breath=0.15, open=0.52, puff=-9), chamber(rng), 0.28)


def child_cry(length, i, rng):
    """It copies crying: the sobs come where they should, but nobody is sad in there."""
    t = clock(length)
    if i == 0:
        words = ((0.05, 0.16, "h", "x", 300, 340, 300, 0.7), (0.27, 0.16, "h", "x", 320, 360, 310, 0.85), (0.49, 0.62, "h", "a", 330, 420, 262, 1.0),
                 (1.32, 0.24, "h", "u", 200, 180, 140, 0.6, 1.1))
        gasps = ((1.14, 1.23, 1.30),)
    else:
        words = ((0.05, 0.72, "u", "a", 262, 392, 330, 0.9), (0.98, 0.15, "h", "x", 300, 310, 280, 0.6), (1.17, 0.15, "h", "x", 290, 300, 270, 0.7),
                 (1.36, 0.42, "h", "a", 280, 196, 131, 0.95, 1.05))
        gasps = ((0.80, 0.90, 0.97),)
    voice = child_voice(t, words, rng, deep=(0.25, 0.45)[i], twin=(0.12, 0.30)[i], breath=0.16, tremble=28, open=0.56, puff=-12)
    gasp = sigh(sum(swell(t, *g) for g in gasps), mouth((0, "x", 0.85), (length, "i", 0.85)), rng, dark=0.2)
    return within(mix((voice, 0), (gasp, -15)), chamber(rng, 0.38), 0.30)


def child_breath(length, i, rng):
    """Quick, through a small nose that is never quite dry"""
    t = clock(length)
    n, beat = len(t), length / 3
    into = sum(s * swell(t, k * beat + 0.04, k * beat + 0.30, k * beat + 0.44) for k, s in enumerate((0.9, 1.0, 0.8)))
    out = sum(s * swell(t, k * beat + 0.48, k * beat + 0.62, k * beat + 1.0, 0.8) for k, s in enumerate((0.75, 0.7, 0.85)))
    moves = ((0.02, "x", 0.92), (0.36, "e", 0.80), (0.55, "x", 0.90), (0.95, "U", 1.0))
    shape = mouth(*[(k * beat + x, sound, size) for k in range(3) for x, sound, size in moves], loop=length, soft=1.6)
    snuffle = flutter(n, 27, 0.18 + 0.30 * np.clip(drift(n, 1.5, rng), 0, 1), rng)
    air = sigh(into, shape, rng, 0.45, True, 380) + 0.62 * sigh(out, shape, rng, 0.75, True, 260)
    wet = bubbles(t, moments(26, into + 0.5 * out, t, rng), rng.uniform(0.0011, 0.0036, 26), rng, thick=3.0, rise=0.15, loop=True)
    tones = pitches(t, *[(k * beat + x, hz) for k in range(3) for x, hz in ((0.5, 330), (0.9, 260))], loop=length)
    small = sing(tones, out ** 2, shape, rng, 0.85, 900, 0.3, 0.02, 0.1, loop=True)
    return within(mix((air * snuffle, 0), (wet, -21), (small, -27)), chamber(rng), 0.22, loop=True)


# ================================================================ The player

def player_cough(length, i, rng):
    """A person coughs: the throat bursts open, air rushes out, and a voice breaks at the end of it."""
    t = clock(length)
    n = len(t)
    burst, tail, voiced, chest = np.zeros(n), np.zeros(n), np.zeros(n), np.zeros(n)
    for start, strength, long in COUGHS[i]:
        burst += strength * blow(t, start, 0.004, 0.026)
        tail += strength * curve(t, (start, 0), (start + 0.03, 0.50), (start + 0.45 * long, 0.36), (start + long, 0))
        voiced += strength * curve(t, (start + 0.004, 0), (start + 0.018, 0.9), (start + 0.07, 0.35), (start + 0.55 * long, 0.45), (start + 0.9 * long, 0))
        chest += strength * blow(t, start, 0.005, 0.014) * noise(t, 85, 290, rng)
    points = [p for start, _, long in COUGHS[i] for p in ((start, 330), (start + 0.05, 235), (start + 0.95 * long, 150))]
    shape = mouth(*[p for start, _, long in COUGHS[i] for p in ((start, "x", 1.10), (start + 0.05, "a", 1.08), (start + long, "x", 1.12))], soft=1.5)
    shut = lambda f: 1 + 1.3 * bell(f, 620, 260) + 1.0 * bell(f, 1420, 420)        # The windpipe under the open throat answers too.
    rush = through(sigh(burst + tail, shape, rng, dark=0.15, lowest=160), shut)
    spray = burst ** 1.2 * noise(t, 1500, 9500, rng)
    crackle = restless(n, 70, 0.7, rng)
    voice = sing(pitches(t, *points), voiced, shape, rng, 0.5, 2600, 0.5, 0.055, 0.35, 0.35)
    slime = bubbles(t, moments(16, tail, t, rng), rng.uniform(0.0012, 0.003, 16), rng, thick=2.6)
    return within(mix((rush * crackle, 0), (voice, -5), (chest, -9), (spray, -11), (slime, -21)), chamber(rng), 0.24)


def step_wood(length, i, rng):
    """A soft shoe on old boards, by someone who doesn't want to be heard"""
    t = clock(length)
    # First contact, when the foot has rolled over, second contact, Hz of the floor, how dull it is
    first, roll, second, tone, fall = (
        (1.0, 0.095, 0.50, 118, 0.34),          # Rolled
        (0.45, 0.066, 1.0, 156, 0.26),          # Toes first
        (1.0, 0.038, 0.8, 100, 0.40),           # Quick
        (0.7, 0.150, 0.75, 86, 0.42),           # Slow, and the board gives
        (0.55, 0.112, 0.70, 185, 0.22))[i]      # Careful, and it squeaks
    contacts = ((0.004, (0.0028, 0.0035, 0.0018, 0.0042, 0.0026)[i], first), (0.004 + roll, (0.0046, 0.0024, 0.0036, 0.0052, 0.0034)[i], second))
    floor = knocks(t, contacts, rng, lowest=tone, fall=fall)
    sole = first * blow(t, 0.004, 0.003, 0.010) * noise(t, 300, 2600, rng) + second * blow(t, 0.004 + roll, 0.008, 0.022) * noise(t, 500, 4200, rng)
    pressed_ = 0.4 * blow(t, 0.004, 0.004, 0.02) + swell(t, roll * 0.5, roll + 0.01, roll + 0.09)
    sand = grit(t, (60, 150, 30, 90, 40)[i], pressed_, (1800, 8500), rng, (0.0002, 0.0009))
    creak, loud = np.zeros(len(t)), None
    if i >= 3:
        often, rough, lowest, loud = ((52, 0.4, 236, -10), (176, 0.12, 470, -12))[i - 3]
        creak = squeal(t, often * swell(t, 0.0, roll, length) + 14, rough, swell(t, 0.03, roll + 0.02, length - 0.04), spread(lowest, 7, rng), rng, 9, 1700)
    return within(mix((floor, 0), (sole, (-10, -8, -12, -8, -9)[i]), (sand, (-21, -14, -25, -20, -22)[i]), (creak, loud)), chamber(rng), 0.30)


def step_street(length, i, rng):
    """The same shoe on asphalt: nothing swings with it, but there is sand under the sole"""
    t = clock(length)
    # First contact, when the foot has rolled over, second contact, how much sand, how loud it slides (dB), the thud from and to (Hz)
    first, roll, second, sand, slide, lowest, highest = (
        (1.0, 0.090, 0.55, 0.8, -22, 85, 330),          # Rolled
        (0.6, 0.125, 0.55, 2.6, -14, 70, 260),          # On sand
        (1.0, 0.034, 0.7, 0.25, -26, 130, 480),         # Quick and dry
        (0.35, 0.074, 1.0, 0.7, -20, 95, 380),          # Toes first
        (0.45, 0.172, 0.7, 1.1, -3, 80, 300))[i]        # It scuffs, and is set down late.
    thud = first * blow(t, 0.004, 0.004, 0.013) * noise(t, lowest, highest, rng)
    thud = thud + second * blow(t, 0.004 + roll, 0.007, 0.016) * noise(t, lowest * 0.9, highest * 0.8, rng)
    rubber = first * blow(t, 0.004, 0.002, 0.007) * noise(t, 450, 2800, rng) + second * blow(t, 0.004 + roll, 0.006, 0.014) * noise(t, 600, 3800, rng)
    press = 0.5 * first * blow(t, 0.004, 0.003, 0.018) + swell(t, roll * 0.55, roll + 0.015, roll + 0.085) + 0.12 * swell(t, 0.02, roll * 0.6, roll)
    stones = grit(t, int(260 * sand), press, (1300, 10500), rng, (0.0002, 0.0014))
    moves = swell(t, 0.018, 0.085, 0.168) if i == 4 else swell(t, roll * 0.7, roll + 0.02, roll + 0.08)
    scuff = noise(t, 1100 if i == 4 else 1600, 7500, rng) * moves * restless(len(t), 45, 0.6, rng)
    return within(mix((thud, 0), (rubber, -9), (stones, (-7, 0, -13, -8, -8)[i]), (scuff, slide)), street(rng, 0.4), 0.13)


def step_grass(length, i, rng):
    """Dry grass at the end of summer: the blades bend under the foot, and rise again"""
    t = clock(length)
    # Pressed down, risen again (seconds), how strongly, how high it sounds, and the layers in dB: earth, rush, blades, leaves
    down, up, rising, bright, soil, wash, blade, leaf = (
        (0.050, 0.20, 0.35, 1.0, 0, -9, -7, -14),               # Short grass
        (0.110, 0.29, 0.75, 0.8, -7, -5, -4, -13),              # Tall grass
        (0.030, 0.13, 0.30, 1.25, 2, -13, -12, -19),            # Quick, on hard earth
        (0.070, 0.23, 0.55, 0.65, -3, -11, -8, 0))[i]           # Among dead leaves
    press = swell(t, 0, down * 0.6, down + 0.09) + rising * swell(t, up - 0.05, up + 0.02, min(up + 0.12, length - 0.01))
    blades = grit(t, (460, 1100, 260, 420)[i], press, (2200 * bright, 12000 * bright), rng, (0.0003, 0.0024))
    leaves = grit(t, (50, 60, 24, 230)[i], press, (900, 3400), rng, (0.0008, 0.0035))
    rush = noise(t, 2400 * bright, 9500 * bright, rng) * press * restless(len(t), 38, 0.55, rng)
    earth = blow(t, 0.006, (0.010, 0.018, 0.005, 0.010)[i], (0.026, 0.030, 0.016, 0.024)[i]) * noise(t, 60 * bright, 200 * bright, rng)
    return within(mix((earth, soil), (rush, wash), (blades, blade), (leaves, leaf)), street(rng, 0.3), 0.08)


def cloth(length, i, rng):
    """Trousers and sleeves while someone crouches, and creeps on"""
    t = clock(length)
    moves = (((0.0, 0.10, 0.30, 1.0),),
             ((0.0, 0.07, 0.19, 0.8), (0.16, 0.26, 0.42, 1.0)),
             ((0.0, 0.16, 0.44, 0.8),),
             ((0.0, 0.05, 0.13, 1.0), (0.13, 0.17, 0.27, 0.6), (0.27, 0.33, 0.45, 0.9)))[i]
    move = sum(s * swell(t, a, b, c) for a, b, c, s in moves)
    folds = restless(len(t), 26, 0.75, rng, 0.03, 4)

    def threads(s, f):
        return bell(f[None], (1100 + 1700 * np.interp(s, t, move))[:, None], 2600.0) + 0.35 * bell(f, 5200, 5200)[None]

    rub = moving(rng.standard_normal(len(t)), threads) * move * folds
    weave = grit(t, 420, move * folds, (1500, 9000), rng, (0.0002, 0.0012), 0.7)
    knee = sum(s * blow(t, b, 0.012, 0.03) * noise(t, 60, 220, rng) for _, b, _, s in moves[-1:])
    return within(mix((rub, 0), (weave, -7), (knee, -9)), chamber(rng, 0.25), 0.12)


def breath_calm(length, i, rng):
    """The player's own breath, through the nose"""
    t = clock(length)
    into, out = swell(t, 0.10, 0.95, 1.65, 0.8), curve(t, (0, 0), (1.95, 0), (2.25, 0.9), (2.7, 0.75), (3.6, 0.25), (4.3, 0), loop=length)
    shape = mouth((0.1, "x", 1.12), (1.2, "e", 1.05), (1.8, "x", 1.1), (2.4, "x", 1.16), (4.2, "U", 1.2), loop=length, soft=1.7)
    air = sigh(into, shape, rng, 0.35, True, 420) + 0.80 * sigh(out, shape, rng, 0.80, True, 260)
    whistle = through(rng.standard_normal(len(t)), lambda f: bell(f, 2350, 420) + bell(f, 3900, 900), True) * (into ** 2 + 0.25 * out ** 2)
    return mix((air * restless(len(t), 9, 0.12, rng, 0, 2), 0), (whistle, -15))


def breath_scared(length, i, rng):
    """Two quick breaths through an open mouth, by someone who tries to be quiet and can't"""
    t = clock(length)
    n, half = len(t), length / 2
    into = swell(t, 0.03, 0.34, 0.50, 0.7) + 0.9 * swell(t, half + 0.02, half + 0.30, half + 0.44, 0.7)
    out = 0.85 * swell(t, 0.58, 0.70, 1.16, 0.7) + swell(t, half + 0.50, half + 0.62, half + 1.18, 0.7)
    shape = mouth((0.05, "u", 1.1), (0.40, "x", 1.0), (0.65, "a", 1.08), (1.1, "x", 1.12),
                  (half + 0.05, "u", 1.1), (half + 0.35, "e", 1.0), (half + 0.6, "a", 1.08), (half + 1.1, "u", 1.12), loop=length, soft=1.25)
    shiver = flutter(n, 9.5, 0.30 + 0.12 * drift(n, 1, rng), rng)
    air = sigh(into, shape, rng, 0.15, True, 330) + 0.9 * sigh(out, shape, rng, 0.55, True, 220)
    voice = sing(pitches(t, (0.6, 215), (1.1, 170), (half + 0.55, 230), (half + 1.1, 175), loop=length), out ** 3, shape, rng, 0.85, 1200, 0.8, 0.03, 0.2, loop=True)
    return mix((air * shiver, 0), (voice * shiver, -17))


def heartbeat(length, i, rng):
    """One double beat, as you hear it inside your own head"""
    t = clock(length)
    beat = np.zeros(len(t))
    for at, strength, tone, last in ((0.008, 1.0, 47, 0.050), (0.292, 0.72, 61, 0.036)):
        s = np.maximum(t - at, 0)
        deep = blow(t, at, 0.022, last) * np.sin(2 * math.pi * np.cumsum(tone * (1 + 0.35 * np.exp(-s / 0.03))) / RATE)
        flesh = blow(t, at, 0.012, last * 0.6) * noise(t, 100, 360, rng)
        beat += strength * (deep + 1.5 * flesh + 0.8 * blow(t, at + 0.004, 0.012, 0.024) * np.sin(2 * math.pi * 3.1 * tone * s))
    rush = noise(t, 90, 420, rng) * (blow(t, 0.05, 0.05, 0.07) + 0.6 * blow(t, 0.33, 0.04, 0.06))       # Blood in the ears
    return through(glue(mix((beat, 0), (rush, -24)), 1.8), lambda f: low(f, 520, 2))


# ================================================================ The house

def squeal(t, speed, rough, strain, tones, rng, sharp=9.0, soft=1500.0, loop=False):
    """Old wood or a hinge that moves: it sticks and slips, and what is around it sings along. tones: Hz of the wood"""
    at, strength = slips(t, speed, rough, rng, loop)
    force = through(ticks(t, at, np.minimum(strength, 3.0) ** 0.8 * np.interp(at, t, strain), loop), lambda f: low(f, soft, 1), loop)
    tones = np.asarray(tones, float)
    return through(force, lambda f: 0.02 + bells(f, tones, tones / sharp, 0.9 ** np.arange(len(tones))), loop)


def spread(lowest, count, rng, step=1.42):
    """Resonances of a piece of wood: each about half as high again as the one before"""
    return lowest * np.cumprod(np.concatenate([[1], rng.uniform(step - 0.14, step + 0.14, count - 1)]))


def latch(t, at, rng, tone=1250.0):
    """A small bolt of metal that jumps"""
    metal = ring(*thing(16, tone, 9000, 24, rng, fall=0.35))
    return convolve(sum(push(t, a, 0.0003, s) for a, s in at), metal)


def door_open(length, i, rng):
    """An old hinge: one that sings, one that groans, and one that hesitates"""
    t = clock(length)
    end = length - 0.16
    # How often it slips (time, times per second), how rough, Hz of the lowest tone, how sharp the tones are
    often, rough, lowest, sharp = (
        (((0.04, 26), (0.22, 95), (0.45, 335), (0.72, 430), (0.90, 250), (1, 60)), 0.035, 390, 9),
        (((0.04, 19), (0.30, 58), (0.60, 104), (0.85, 66), (1, 17)), 0.26, 190, 9),
        (((0.04, 170), (0.18, 440), (0.36, 585), (0.43, 40), (0.55, 34), (0.70, 270), (0.88, 395), (1, 130)), 0.03, 470, 9))[i]
    speed = curve(t, *[(x * end, y) for x, y in often]) * (1 + 0.05 * drift(len(t), 11, rng))
    strain = swell(t, 0.03, 0.55 * end, end, 0.45) * restless(len(t), 7, 0.35, rng, 0.15, 2)
    if i == 2:
        strain = strain * (1 - 0.93 * swell(t, 0.36 * end, 0.45 * end, 0.60 * end))
    hinge = squeal(t, speed, rough, strain, spread(lowest, 8, rng), rng, sharp, 700 if i == 1 else 2400)
    wood = squeal(t, 0.25 * speed + 9, 0.55, strain, spread(118, 7, rng), rng, 8, 700)
    air = noise(t, 60, 380, rng) * strain ** 2
    layers = [(hinge, 0), (wood, (-13, -2, -14)[i]), (air, -25)]
    if i != 1:      # The bolt springs out first.
        layers += [(latch(t, ((0.005, 0.5), (0.041, 1.0)), rng), -9), (convolve(push(t, 0.043, 0.002), boards(rng, 150)), -12)]
    return within(mix(*layers), chamber(rng, 0.38), 0.30)


def door_shut(length, i, rng):
    """Shut softly, so that only the bolt is heard; and shut by someone who runs, so that the whole wall shakes"""
    t = clock(length)
    if i == 0:
        panel = ring(*thing(44, 118, 3200, 6, rng, fall=0.34))
        force = push(t, 0.005, 0.0040, 0.55) + push(t, 0.071, 0.0026, 1.0)
        bolt = latch(t, ((0.064, 0.5), (0.109, 1.0), (0.121, 0.4)), rng, 1500)
        rub = noise(t, 300, 1800, rng) * swell(t, 0.0, 0.035, 0.078)
        return within(mix((convolve(force, panel), 0), (rub, -17), (blow(t, 0.066, 0.008, 0.022) * noise(t, 50, 190, rng), -10), (bolt, 0)), chamber(rng, 0.38), 0.30)
    panel = ring(*thing(60, 74, 5200, 7, rng, fall=0.14))
    force = push(t, 0.005, 0.0009) + push(t, 0.017, 0.0014, 0.6) + 0.35 * push(t, 0.083, 0.002) + 0.16 * push(t, 0.142, 0.002)
    gust = blow(t, 0.004, 0.006, 0.034) * noise(t, 38, 170, rng)
    clap = blow(t, 0.005, 0.0012, 0.013) * noise(t, 420, 4800, rng)
    # The panes and the pictures on the wall
    frame = grit(t, 150, blow(t, 0.006, 0.004, 0.12) * (0.4 + 0.6 * np.sin(2 * math.pi * 14 * t) ** 2), (620, 5200), rng, (0.001, 0.009))
    bolt = latch(t, ((0.006, 1.0), (0.019, 0.7), (0.090, 0.35)), rng, 1180)
    return within(mix((convolve(force, panel), 0), (gust, -3), (clap, -4), (frame, -8), (bolt, -7)), chamber(rng, 0.5), 0.42)


def door_rattle(length, i, rng):
    """Someone who does not understand handles tries one: pushes, shakes it, lets it snap back"""
    t = clock(length)
    n = len(t)

    def shaking(start, soonest, latest, count):
        return start + np.cumsum(rng.uniform(soonest, latest, count))

    if i == 0:
        thumps, snaps = ((0.005, 0.8), (0.46, 1.0), (0.57, 0.6)), (0.40,)
        shakes = np.concatenate([shaking(0.09, 0.026, 0.060, 6), shaking(0.62, 0.022, 0.05, 3)])
    else:
        thumps, snaps = ((0.30, 0.5), (0.72, 0.9), (0.80, 0.5), (0.90, 1.0)), (0.24, 1.0)
        shakes = np.concatenate([shaking(0.005, 0.035, 0.085, 3), shaking(0.42, 0.018, 0.04, 7)])
    door = ring(*thing(36, 92, 2400, 7, rng, fall=0.42))
    knob = ring(*thing(18, 860, 7600, 21, rng, fall=0.35))
    pushes = sum(push(t, a, rng.uniform(0.0035, 0.006), s) + push(t, a + rng.uniform(0.014, 0.024), 0.003, 0.45 * s) for a, s in thumps)
    loose = sum(push(t, a, rng.uniform(0.0002, 0.0005), rng.uniform(0.3, 1.0)) for a in shakes)
    spring, turning = np.zeros(n), np.zeros(n)
    for a in snaps:
        spring += grains(t, a + np.cumsum(np.full(9, 0.0062)), 0.75 ** np.arange(9), 1930.0 * rng.uniform(0.97, 1.03, 9), np.full(9, 0.004), rng)
        turning += swell(t, a - 0.13, a - 0.03, a + 0.01)
    bolt = latch(t, [(a + 0.055, 1.0) for a in snaps], rng, 1350)
    turn = squeal(t, curve(t, (0, 60), (0.5 * length, 150), (length, 80)), 0.35, turning, spread(640, 5, rng), rng, 10, 2600)
    hand = sum(s * blow(t, a, 0.006, 0.02) * noise(t, 120, 900, rng) for a, s in thumps)       # It is a soft hand that does this.
    parts = mix((convolve(pushes, door), 0), (hand, -10), (convolve(loose, knob), -3), (spring, -16), (bolt, -5), (turn, -14))
    return within(parts, chamber(rng, 0.38), 0.32)


def thing_hit(length, i, rng):
    """Something small falls onto floorboards, jumps, and rolls until it lies still: a block of wood, a mug, and a ball"""
    t = clock(length)
    # How it jumps (seconds, strength), how hard it is, its own lowest tone, how many tones it has and how long they ring
    jumps, hard, tone, count, rings = (
        (((0, 1), (0.150, 0.50), (0.235, 0.32), (0.290, 0.20), (0.325, 0.12)), 0.0009, 520, 7, 7),
        (((0, 1), (0.110, 0.45), (0.180, 0.30), (0.225, 0.22), (0.260, 0.15), (0.290, 0.10)), 0.0005, 1150, 9, 26),
        (((0, 1), (0.260, 0.62), (0.450, 0.38), (0.585, 0.22), (0.680, 0.12)), 0.0032, 210, 5, 5))[i]
    hits = [(0.004 + a, hard * rng.uniform(0.85, 1.3), s) for a, s in jumps]
    floor = knocks(t, hits, rng, lowest=(128, 150, 96)[i], quality=4.0, fall=0.40)
    own = np.zeros(len(t))
    for a, w, s in hits:            # It lands on another corner each time.
        own += s * peak(convolve(push(t, a, 0.6 * w), ring(*thing(count, tone * rng.uniform(0.94, 1.07), 7200, rings, rng, fall=0.2))))
    rolls = grit(t, 70, swell(t, hits[-1][0], 0.06, 0.18), (300, 2600), rng, (0.0004, 0.0016))
    return within(mix((floor, 0), (own, (-5, -3, -9)[i]), (rolls, -20)), chamber(rng), 0.30)


def torch_click(length, i, rng):
    """The switch of a torch: down, and it locks"""
    t = clock(length)
    force = push(t, 0.003, 0.00015, 0.55) + push(t, 0.0185, 0.00012, 1.0) + push(t, 0.0235, 0.0003, 0.25)
    switch, body = ring(*thing(18, 1700, 12000, 9, rng, fall=0.0)), ring(*thing(8, 520, 1700, 5, rng, fall=0.3))
    return within(mix((convolve(force, switch), 0), (convolve(force, body), -9)), chamber(rng, 0.2), 0.10)


def board_creak(length, i, rng):
    """One board, one careless step"""
    t = clock(length)
    end = length - 0.13
    # How often it slips (time, times per second), how rough, Hz of the lowest tone, up to which Hz it is sharp, how many dry cracks
    often, rough, lowest, sharp, cracks = (
        (((0, 34), (0.5, 86), (1, 22)), 0.35, 205, 1700, 1),                                                    # A groan
        (((0, 128), (0.4, 236), (1, 82)), 0.12, 330, 1300, 0),                                                  # A squeak
        (((0, 17), (0.35, 27), (0.65, 11), (1, 24)), 0.80, 158, 1700, 4),                                       # Clicks, while the foot is lifted
        (((0, 290), (0.25, 470), (0.45, 350), (0.55, 330), (0.80, 610), (1, 380)), 0.05, 520, 2600, 0),         # Two chirps
        (((0, 58), (0.28, 118), (0.42, 26), (0.62, 52), (1, 14)), 0.45, 262, 1700, 2))[i]                       # It nearly breaks.
    speed = curve(t, *[(x * end, y) for x, y in often]) * (1 + 0.06 * drift(len(t), 10, rng))
    strain = swell(t, 0, (0.45, 0.35, 0.3, 0.5, 0.2)[i] * end, end, 0.5) * restless(len(t), 9, 0.4, rng, 0.1, 2.2)
    if i in (3, 4):     # Two in one
        strain = strain * (1 - 0.95 * swell(t, 0.32 * end, 0.45 * end, 0.58 * end))
    wood = squeal(t, speed, rough, strain, spread(lowest, 8, rng), rng, 9, sharp)
    nail = squeal(t, 2.6 * speed, 0.15, strain ** 2, spread(1150, 4, rng), rng, 14, 3500)
    weight = blow(t, 0.004 if i != 2 else 0.80 * end, 0.02, 0.05) * noise(t, 55, 190, rng)      # The third one springs back when the foot has gone.
    snaps = np.zeros(len(t))
    for x in rng.uniform(0.1, 0.8, cracks):
        snaps += crack(t, x * end, (420, 2800), rng, 7, 0.01, 6) * rng.uniform(0.4, 1)
    return within(mix((wood, 0), (nail, -17), (weight, (-11, -8, -9, -19, -7)[i]), (snaps, -5 if cracks else None)), chamber(rng), 0.30)


def house_groan(length, i, rng):
    """She leans on the house. One beam after the other complains, each with its own voice, some give way, and dust comes down."""
    t = clock(length)
    n, end = len(t), length - 0.3
    lean = curve(t, (0, 0), (0.10 * end, 0.7), (0.35 * end, 1), (0.75 * end, 0.45), (end, 0))
    # For each beam: when it begins, how long, slips per second in the middle, its lowest tone, how rough, how loud. Then the breaks.
    plan, broken = (
        (((0.00, 0.90, 46, 78, 0.30, 1.0), (0.38, 0.46, 88, 172, 0.12, 0.8)),
         (0.31, 0.63)),
        (((0.00, 0.40, 38, 92, 0.40, 0.8), (0.24, 0.52, 112, 143, 0.14, 1.0), (0.60, 0.22, 232, 305, 0.09, 0.6), (0.74, 0.26, 61, 190, 0.35, 0.8)),
         (0.22, 0.58, 0.80)),
        (((0.02, 0.16, 210, 290, 0.10, 0.9), (0.20, 0.15, 128, 182, 0.2, 1.0), (0.40, 0.13, 260, 340, 0.08, 0.8), (0.58, 0.40, 70, 128, 0.35, 1.0)),
         (0.10, 0.19, 0.34, 0.66, 0.74)))[i]
    beams = np.zeros(n)
    for begin, long, top, lowest, rough, strength in plan:
        a, b = begin * end + 0.01, (begin + long) * end
        speed = curve(t, (a, 0.35 * top), (a + 0.45 * (b - a), top), (a + 0.7 * (b - a), 0.86 * top), (b, 0.22 * top)) * (1 + 0.05 * drift(n, 8, rng))
        pull = swell(t, a, a + 0.42 * (b - a), b, 0.7) * restless(n, 5, 0.5, rng, 0.08, 2.2)
        beams += strength * peak(squeal(t, speed, rough, pull, spread(lowest, 8, rng), rng, 11, 1100))
    walls = squeal(t, 9 + 15 * lean, 0.5, lean, spread(47, 6, rng, 1.35), rng, 6, 240)
    press = blow(t, 0.0, 0.16, 0.30) * noise(t, 28, 85, rng)
    breaks = np.zeros(n)
    for x, s in zip(broken, rng.permutation([1.0, 0.8, 0.6, 0.45, 0.35])):
        breaks += crack(t, x * end, (260, 5200), rng, rng.integers(10, 24), rng.uniform(0.010, 0.035), 6) * s
    fall = curve(t, (0, 0), (0.3 * end, 0.1), (0.62 * end, 1), (end, 0.4), (length - 0.08, 0))
    dust = grit(t, 1000, fall * restless(n, 6, 0.6, rng), (2200, 9500), rng, (0.0002, 0.0012))
    bits = sum(push(t, x, 0.0009, rng.uniform(0.2, 1)) for x in moments(16, fall * (t < length - 0.15), t, rng))
    bits = convolve(bits, boards(rng, 170, fall=0.3))
    return within(mix((beams, 0), (walls, -9), (press, -7), (breaks, (-2, -1, 1)[i]), (dust, -21), (bits, -20)), chamber(rng, 0.5), 0.34)


def wardrobe(length, i, rng):
    """Its thin door opens, and closes again behind whoever hides in there. The hangers swing."""
    t = clock(length)
    hang = np.cumsum(rng.uniform(0.035, 0.11, 9)) + (0.10, 0.26)[i]
    heard = hang < length - 0.08
    hangers = np.zeros(len(t))
    for one in range(3):
        clicks = sum(push(t, a, 0.0003, rng.uniform(0.2, 1) * 0.87 ** (k + one)) for k, a in enumerate(hang) if k % 3 == one and heard[k])
        hangers += convolve(clicks, ring(*thing(14, rng.uniform(1500, 2600), 9000, 46, rng, fall=0.3, damp=0.4)))
    rail = convolve(sum(push(t, a, 0.0012, rng.uniform(0.2, 1)) for a in hang[::3] if a < length - 0.08), ring(*thing(10, 420, 2600, 11, rng)))
    thin = ring(*thing(34, (170, 128)[i], 3400, 7, rng, fall=0.38))
    if i == 0:
        end = length - 0.18
        knock = convolve(push(t, 0.005, 0.0016) + push(t, 0.019, 0.0022, 0.5), thin)
        speed = curve(t, (0.04, 95), (0.4 * end, 310), (0.7 * end, 350), (end, 120))
        strain = swell(t, 0.04, 0.4 * end, end, 0.6) * restless(len(t), 8, 0.4, rng, 0.1, 2)
        parts = ((knock, 0), (squeal(t, speed, 0.05, strain, spread(520, 6, rng), rng, 11, 2400), -8), (hangers, -15), (rail, -18))
    else:
        hinge = squeal(t, curve(t, (0, 190), (0.20, 90)), 0.2, swell(t, 0, 0.10, 0.24), spread(480, 6, rng), rng, 11, 2400)
        shut = convolve(push(t, 0.245, 0.0028) + push(t, 0.262, 0.002, 0.45), thin)
        air = blow(t, 0.243, 0.006, 0.025) * noise(t, 60, 260, rng)
        parts = ((hinge, -11), (shut, 0), (hangers, -17), (rail, -18), (air, -6))
    return within(mix(*parts), chamber(rng, 0.26, (1.1, 0.6, 1.9)), 0.42)


def window_tap(length, i, rng):
    """One long finger on a window pane: once, twice, quickly, and once more with the nail drawn down the glass"""
    t = clock(length)
    taps = (((0, 1),), ((0, 0.8), (0.17, 1)), ((0, 0.6), (0.075, 0.8), (0.145, 1)), ((0, 1),))[i]
    pane = ring(*thing(52, (190, 235, 160, 210)[i], 8500, 17, rng, fall=-0.22, damp=0.30))
    nail = ring(*thing(12, 2700, 10500, 12, rng, fall=0.0))
    force = sum(push(t, 0.004 + a, rng.uniform(0.00028, 0.00045), s) for a, s in taps)
    tip = sum(push(t, 0.004 + a, 0.00015, s) for a, s in taps)
    # The putty is old, so the pane buzzes in its frame for a moment.
    at = np.concatenate([0.004 + a + 0.004 + np.cumsum(rng.uniform(0.003, 0.006, 6)) for a, _ in taps])
    strength, many = np.concatenate([s * 0.6 ** np.arange(6) for _, s in taps]), 6 * len(taps)
    buzz = grains(t, at, strength, rng.uniform(900, 3400, many), np.full(many, 0.0015), rng)
    layers = [(convolve(force, pane), 0), (convolve(tip, nail), -7), (buzz, -16)]
    if i == 3:
        draw = swell(t, 0.09, 0.26, length - 0.10, 0.6)
        speed = curve(t, (0.09, 700), (0.25, 1050), (length - 0.1, 620)) * (1 + 0.05 * drift(len(t), 14, rng))
        squeak = squeal(t, speed, 0.07, draw * restless(len(t), 16, 0.5, rng, 0, 2), (1040, 1720, 2350, 3300, 4700), rng, 12, 3500)
        layers += [(squeak, -15), (noise(t, 2500, 9000, rng) * draw, -29)]
    return within(mix(*layers), chamber(rng), 0.24)


def dust(length, i, rng):
    """Old plaster trickles from the ceiling: fine as sand, and then a piece of it that breaks on the boards"""
    t = clock(length)
    n = len(t)
    if i == 0:
        fall = curve(t, (0, 0), (0.06, 1), (0.35, 0.5), (0.7 * length, 0.2), (length - 0.1, 0)) * restless(n, 9, 0.6, rng)
        bits, late = np.sort(rng.uniform(0.05, 0.6, 7)), np.zeros(n)
        strengths = rng.uniform(0.1, 0.4, 7)
    else:
        fall = curve(t, (0, 0), (0.12, 0.25), (0.40, 0.12), (0.46, 1), (0.62, 0.5), (length - 0.08, 0)) * restless(n, 9, 0.6, rng)
        bits = np.concatenate([[0.452], 0.46 + rng.exponential(0.13, 18)])
        bits, late = bits[bits < length - 0.1], crack(t, 0.455, (900, 6500), rng, 30, 0.05, 4)
        strengths = np.concatenate([[1.6], rng.uniform(0.1, 0.8, len(bits) - 1)])
    fine = grit(t, (1700, 1200)[i], fall, (2600, 13000), rng, (0.00015, 0.0009))
    air = noise(t, 2800, 12000, rng) * fall
    floor = convolve(sum(push(t, a, rng.uniform(0.0004, 0.0012), g) for a, g in zip(bits, strengths)), boards(rng, (300, 190)[i], 5, 0.2))
    return within(mix((fine, 0), (air, -12), (floor, (-17, -3)[i]), (late, (None, -5)[i])), chamber(rng), 0.25)


def house_hum(length, i, rng):
    """An empty house: the fridge two rooms away, and the wind in the chimney"""
    t = clock(length)
    n = len(t)
    fridge = np.zeros(n)
    # Mains hum: 60 Hz and its overtones, each trembling on its own
    for k, gain in ((1, 0.5), (2, 1.0), (3, 0.22), (4, 0.42), (5, 0.10), (6, 0.20), (8, 0.10), (10, 0.05)):
        fridge += gain * (1 + 0.16 * drift(n, 1.3, rng)) * np.sin(2 * math.pi * 60 * k * t + 0.35 * drift(n, 0.5, rng) + rng.uniform(0, 6))
    motor = noise(t, 90, 420, rng, True) * (1 + 0.3 * np.sin(2 * math.pi * 30 * t))
    gust = np.clip(0.62 + 0.26 * drift(n, 0.28, rng), 0.15, 1.1)

    def chimney(s, f):      # A pipe that is open at both ends. In a gust it sounds a little higher.
        higher = (0.94 + 0.10 * np.interp(s, t, gust))[:, None]
        return sum(g * bell(f[None], c * higher, w) for c, w, g in ((96, 13, 1.0), (191, 19, 0.7), (287, 26, 0.4), (386, 34, 0.2))) * low(f, 700, 1)

    sides = []
    for side in range(2):
        wind = moving(rng.standard_normal(n), chimney, True, 4096, 2) * gust
        rooms = noise(t, 40, 240, rng, True)
        fridge_here = np.roll(fridge, side * 31) * (1.0, 0.72)[side]
        sides.append(0.30 * even(fridge_here) + 0.10 * even(motor) + 1.0 * even(wind) + 0.45 * even(rooms) + 0.03 * noise(t, 500, 3000, rng, True) * gust)
    return closer(np.stack(sides), 0.3, True)


# ================================================================ The street

def night_wind(length, i, rng):
    """A warm evening wind that goes down the street, from the left to the right"""
    t = clock(length)
    n = len(t)
    gust = np.clip(0.60 + 0.17 * drift(n, 0.17, rng) + 0.07 * drift(n, 0.7, rng), 0.18, 1.0)
    deep = noise(t, 30, 130, rng, True, 1)
    sides = []
    for side in range(2):
        here = np.roll(gust, int(side * 0.9 * RATE)) * restless(n, 1.8, 0.10, rng, 0.3, 2)

        def corners(s, f):      # The faster the air, the higher it sounds. Corners and gutters whistle in it, very softly.
            g = np.interp(s, t, here)[:, None]
            rush = 1 / (1 + (f[None] / (150 + 430 * g)) ** 2) ** 0.85 * high(f, 45, 1)[None]
            return rush + sum(a * g ** 2 * bell(f[None], c * (0.84 + 0.22 * g), w) for a, c, w in ((0.34, 318, 22), (0.22, 497, 30), (0.12, 742, 42)))

        air = moving(rng.standard_normal(n), corners, True, 4096, 2) * here ** 1.7
        leaves = noise(t, 2300, 8000, rng, True, 1) * np.roll(here, int(0.25 * RATE)) ** 2.6 * restless(n, 9, 0.45, rng)
        sides.append(even(air) + 0.35 * even(deep * here) + 0.045 * even(leaves))
    return closer(np.stack(sides), 0.25, True)


def crickets(length, i, rng):
    """Three of them: one near, that chirps slowly, one behind the house, and one far away that never stops"""
    t = clock(length)

    def chirps(count, pulses, gap, long, tone, uneasy):
        out = np.zeros(len(t))
        for k in range(count):
            begin = (k + 0.3) * length / count + rng.normal(0, uneasy)
            strength = rng.uniform(0.75, 1)
            for p in range(pulses - int(rng.random() < 0.25)):
                s = np.arange(int(long * RATE)) / RATE
                shape = np.sin(math.pi * np.clip(s / long, 0, 1)) ** 1.3 * (0.55 + 0.45 * min(p + 1, 3) / 3)
                sweep = tone * (1.018 - 0.035 * s / long) * (1 + rng.normal(0, 0.0015))
                rough = 1 + 0.30 * np.sin(2 * math.pi * rng.uniform(170, 230) * s)      # The teeth of the wing
                note = shape * rough * (np.sin(2 * math.pi * np.cumsum(sweep) / RATE) + 0.05 * np.sin(4 * math.pi * np.cumsum(sweep) / RATE))
                place = int((begin + p * gap + rng.normal(0, 0.0008)) * RATE) + np.arange(len(s))
                out[place % len(t)] += strength * note
        return out

    near = chirps(17, 4, 0.031, 0.019, 4480, 0.012)
    behind = through(chirps(22, 7, 0.0215, 0.013, 2960, 0.008), lambda f: low(f, 3600, 2), True)
    far = through(chirps(round(length * 1.0), round(1 / 0.0275), 0.0275, 0.018, 3790, 0.0), lambda f: low(f, 3500, 2), True) * restless(len(t), 0.4, 0.25, rng, 0.3, 2)
    garden = street(rng, 0.8)
    meadow = noise(t, 2500, 7000, rng, True) * restless(len(t), 3, 0.2, rng, 0.2, 2)
    heard = within(peak(near), garden, 0.30, True) + db(-9) * within(peak(behind), garden, 1.2, True) + db(-17) * within(peak(far), garden, 2.0, True)
    return heard + db(-31) * peak(meadow)


def wires_hum(length, i, rng):
    """Power lines: they hum with the mains, crackle a little, and the wind plays on them"""
    t = clock(length)
    n = len(t)
    mains = np.zeros(n)
    for k, gain in ((1, 0.25), (2, 1.0), (3, 0.12), (4, 0.62), (6, 0.45), (8, 0.22), (10, 0.26), (12, 0.12), (14, 0.10), (18, 0.06), (22, 0.03)):
        mains += gain * restless(n, 2.2, 0.22, rng, 0.1, 2) * np.sin(2 * math.pi * 60 * k * t + 0.5 * drift(n, 0.8, rng) + rng.uniform(0, 6))
    beat = np.clip(np.sin(2 * math.pi * 120 * t), 0, 1) ** 6        # Air breaks down at the top of every wave.
    crackle = noise(t, 1600, 8500, rng, True) * beat * np.clip(0.6 + 0.6 * drift(n, 7, rng), 0, 3)
    crackle = crackle + 0.4 * grit(t, 160, beat * np.clip(0.4 + drift(n, 3, rng), 0, 3), (1800, 8000), rng, (0.0002, 0.0010), loop=True)
    song = np.zeros(n)
    for hz, gain in ((213, 1.0), (326, 0.8), (439, 0.6), (655, 0.35), (871, 0.2)):
        song += gain * through(rng.standard_normal(n), lambda f: bell(f, hz, 2.6 + 0.008 * hz), True) * np.clip(0.4 + 0.7 * drift(n, 0.5, rng), 0, 2)
    return within(0.62 * even(mains) + 0.055 * even(crackle) + 0.75 * even(song), street(rng, 0.5), 0.15, True)


def car_alarm(length, i, rng):
    """The alarm of an old American car: a relay that lets both horns shout, again and again, until the battery is empty"""
    t = clock(length)
    n, beat = len(t), length / 4
    horns, clicks = np.zeros(n), np.zeros(n)
    on = np.zeros(n)
    for k in range(4):
        a = k * beat + 0.012
        on += np.clip((t - a) / 0.010, 0, 1) * np.clip((a + 0.47 - t) / 0.012, 0, 1)
        clicks += push(t, k * beat + 0.004, 0.0004) + push(t, k * beat + 0.012 + 0.47, 0.0004, 0.7)
    # A horn is a steel plate that a magnet pulls down until its own contact opens, 400 times a second. It needs a moment.
    since = np.maximum((t % beat) - 0.012, 0)
    weak = 1 - 0.10 * np.exp(-since / 0.022) - 0.012 * since + 0.0016 * drift(n, 8, rng)
    for tone, plate, gain in ((349.0, ((1180, 240, 0.8), (2050, 300, 1.0), (2900, 420, 0.8), (4300, 700, 0.35)), 1.0),
                              (440.0, ((1420, 260, 0.8), (2380, 340, 1.0), (3350, 480, 0.6), (4900, 800, 0.3)), 0.85)):
        speed = tone * weak
        phase = np.cumsum(speed) / RATE
        phase = phase * round(phase[-1]) / phase[-1]
        at = np.interp(np.arange(0.5, phase[-1]), phase, t)
        at = at + rng.normal(0, 0.000012, len(at))
        pulses = ticks(t, at, np.interp(at, t, on) * (1 + 0.04 * rng.standard_normal(len(at))), True)
        pulses = pulses - 0.72 * ticks(t, (at + 0.46 / tone) % length, np.interp(at, t, on), True)
        shout = through(pulses, lambda f: (0.42 * bell(f, tone * 1.02, 330) + sum(g * bell(f, c, w) for c, w, g in plate)) * low(f, 5200, 2), True)
        horns += gain * even(shout)
    horns = np.tanh(horns * 1.5)
    relay = convolve(clicks, ring(*thing(10, 1400, 7000, 12, rng, fall=0.3)), True)
    hood = lambda f: (1 + 0.5 * bell(f, 240, 90) + 0.5 * bell(f, 620, 150)) * low(f, 6000, 1)        # They sit behind the grille.
    return within(peak(through(horns, hood, True)) + peak(relay) * db(-30), street(rng, 0.9), 0.42, True)


def car_hit(length, i, rng):
    """Something huge and soft hits a parked car: first it is pushed and rocks back, then it is struck, and its window goes"""
    t = clock(length)
    n, soft, lowest = len(t), (0.045, 0.012)[i], (68, 112)[i]
    # Doors and bonnet have more tones than one can count. Paint and seats swallow the deep ones, the middle rings longest.
    tones = lowest * (5200 / lowest) ** (0.5 * np.linspace(0, 1, 130) + 0.5 * np.sort(rng.random(130)))
    lasts = (0.035 + (0.11, 0.22)[i] * np.exp(-0.5 * (np.log2(tones / (300, 780)[i]) / 1.2) ** 2)) * rng.uniform(0.6, 1.4, 130)
    body = ring(tones, lasts, (lowest / tones) ** (0.50, 0.12)[i] * rng.uniform(0.3, 1, 130) * rng.choice([-1, 1], 130))
    # Metal does not bend evenly. It jumps from fold to fold, and every jump is a blow.
    folds = 0.007 + np.sort(np.concatenate([(0.10, 0.035)[i] * rng.random(9), (0.42, 0.16)[i] + (0.09, 0.05)[i] * rng.random((6, 3)[i])]))
    force = 0.5 * push(t, 0.005, soft)
    force = force + sum(push(t, a, rng.uniform(0.0006, 0.0018), rng.uniform(0.2, 0.75) * math.exp(-(1.2, 4)[i] * a)) for a in folds)
    if i == 0:
        force = force + 0.4 * push(t, 0.425, 0.05)
    thud = blow(t, 0.005, soft * 0.7, 0.045) * noise(t, 40, 150, rng) + blow(t, 0.005, soft * 0.5, 0.025) * noise(t, 150, 700, rng)
    # The panel snaps in like the lid of a jar, and its tone falls while it does.
    dent, overtones = np.zeros(n), ((1, 1, 0), (1.58, 0.8, 1), (2.31, 0.7, 2), (3.17, 0.5, 4), (4.4, 0.35, 5))
    for a, tone, fall, s in (((0.012, 210, 0.45, 1.0), (0.11, 150, 0.35, 0.6), (0.43, 185, -0.25, 0.8)), ((0.009, 340, 0.35, 1.0),))[i]:
        line = tone * (1 + fall * np.exp(-np.maximum(t - a, 0) / 0.05) + 0.03 * drift(n, 20, rng))
        dent += s * blow(t, a, 0.006, 0.045) * sum(g * np.sin(2 * math.pi * np.cumsum(line * r) / RATE + p) for r, g, p in overtones)
    shake = np.exp(-t / 0.35) * np.clip(t / 0.02, 0, 1) * (0.35 + 0.65 * np.sin(2 * math.pi * (6.5 * t + 0.2)) ** 2)
    count = (90, 170)[i]
    rattle = grains(t, moments(count, shake, t, rng), uneven(count, rng), 700 * 9 ** rng.random(count), 0.002 * 7 ** rng.random(count), rng)
    window = np.zeros(n)
    if i == 1:
        window = grains(t, 0.015 + rng.exponential(0.16, 120), uneven(120, rng), rng.uniform(2600, 9500, 120), rng.uniform(0.002, 0.018, 120), rng)
    rocking = swell(t, 0.22, 0.40, 0.72) + 0.6 * swell(t, 0.66, 0.82, 1.08)
    springs = squeal(t, 210 + 90 * np.sin(2 * math.pi * 1.7 * t), 0.12, rocking, spread(460, 6, rng), rng, 12, 2600)
    parts = mix((convolve(force, body), 0), (thud, -1), (dent, -7), (rattle, (-15, -9)[i]), (window, (None, -7)[i]), (springs, (-15, -26)[i]))
    return within(glue(parts, 1.6), street(rng, 0.8), 0.28)


def car_drag(length, i, rng):
    """A car is pushed sideways: the tyres stutter over the asphalt and squeal, and metal grinds on it"""
    t = clock(length)
    n = len(t)
    pull = restless(n, 1.2, 0.28, rng, 0.3, 1.8)
    # Rubber holds and lets go about eight times a second, and while it slides it sings: the faster, the higher.
    at, strength = slips(t, 8.0 * pull, 0.45, rng, True)
    slide = fold_blows(t, at, strength, 0.022, 0.055, length)
    tyres = np.zeros(n)
    for lowest, gain in ((470, 1.0), (610, 0.7)):
        speed = lowest * (0.86 + 0.13 * np.clip(slide, 0, 1.6) + 0.04 * drift(n, 2.5, rng))
        tone = squeal(t, speed, 0.008, np.clip(slide, 0, 2) ** 1.4, (lowest, 2 * lowest, 3.1 * lowest, 4.3 * lowest, 6.2 * lowest), rng, 3, 900, True)      # Rubber is soft
        tyres += gain * peak(tone) * restless(n, 40, 0.4, rng, 0.1, 2)
    rubber = noise(t, 260, 2400, rng, True) * slide
    scrape = rng.standard_normal(n) * np.clip(0.4 + 0.5 * drift(n, 30, rng), 0, 3)
    scrape = through(scrape, lambda f: bells(f, *metal_plate(rng)), True) * np.clip(0.55 + 0.6 * drift(n, 2.0, rng), 0, 2)
    stones = grit(t, 1400, 0.3 + slide, (1400, 9500), rng, (0.0003, 0.002), loop=True)
    body = through(ticks(t, at, strength, True), lambda f: bells(f, (52, 78, 121, 190, 305), (12, 16, 22, 30, 50), (1, 1, 0.8, 0.6, 0.4)), True)
    return within(mix((tyres, 0), (rubber, -14), (scrape, -12), (stones, -15), (body, -6), (noise(t, 28, 85, rng, True) * pull, -16)), street(rng, 0.7), 0.25, True)


def fold_blows(t, at, strength, rise, fall, length):
    """Blows on a circle: the last one is still fading when the first one comes again."""
    return sum(s * (blow(t, a, rise, fall) + blow(t, a - length, rise, fall)) for a, s in zip(at, strength))


def metal_plate(rng):
    """The sill of a car: Hz, widths and strengths of its tones"""
    tones, _, gains = thing(42, 240, 7000, 60, rng, fall=0.18, even_spread=0.4)
    return tones, tones / 45, gains


def fence_break(length, i, rng):
    """Wood gives way, and what is left of it falls down"""
    t = clock(length)
    # Breaks (seconds, strength), how thin the wood is (a post sounds lower than a picket), how many pieces fall, and how loudly (dB)
    snaps, thin, pieces, falling = (
        (((0.005, 1.0),), 0.58, 2, -10),                                                                    # A thick post
        (((0.005, 0.8), (0.112, 1.0)), 1.55, 5, -5),                                                        # Two thin pickets
        (((0.005, 0.5), (0.060, 0.8), (0.105, 1.0), (0.165, 0.7), (0.25, 0.9)), 1.0, 8, -3),                # A whole row
        (((0.17, 1.0), (0.42, 0.6)), 0.8, 4, -7))[i]                                                        # One that bends for a while first
    broken, wood = np.zeros(len(t)), np.zeros(len(t))
    for at, s in snaps:
        # The fibres go one by one, then all at once.
        broken += s * peak(crack(t, at, (900 * thin, 8500), rng, 26, 0.022, 4))
        broken += s * 0.7 * peak(crack(t, at + 0.002, (260 * thin, 2400 * thin), rng, 14, 0.030, 7))
        plank = thing(34, rng.uniform(260, 430) * thin, 6800, 10, rng, fall=0.08)
        wood += s * peak(convolve(push(t, at, 0.0003) + push(t, at + 0.004, 0.0007, 0.6), ring(*plank)))
    layers = [(broken, 0), (wood, -5)]
    if i == 3:
        first = sum(swell(t, at - 0.16, at - 0.005, at + 0.01) for at, _ in snaps)
        layers += [(grit(t, 150, first, (600, 5200), rng, (0.0004, 0.003)), -9)]
        layers += [(squeal(t, curve(t, (0, 60), (0.165, 290)), 0.25, swell(t, 0, 0.15, 0.178), spread(420, 6, rng), rng, 10, 2400), -8)]
    fallen = np.zeros(len(t))
    for _ in range(pieces):        # Each hits the ground, and jumps, lower each time.
        at, s, gap = snaps[-1][0] + rng.uniform(0.14, 0.44), rng.uniform(0.4, 1), rng.uniform(0.05, 0.12)
        sound = ring(*thing(26, rng.uniform(300, 720) * thin, 6200, 13, rng, fall=0.12))
        while at < length - 0.14 and s > 0.05:
            fallen += convolve(push(t, at, rng.uniform(0.0006, 0.0013), s), sound)
            at, s, gap = at + gap * rng.uniform(0.85, 1.15), s * rng.uniform(0.4, 0.65), gap * 0.68
    splinters = grit(t, 170, blow(t, snaps[0][0], 0.01, 0.16), (2200, 11000), rng, (0.0003, 0.0022))
    return within(glue(mix(*layers, (fallen, falling), (splinters, -19)), 1.4), street(rng, 0.6), 0.24)


def bush(length, i, rng):
    """Someone pushes a bush aside"""
    t = clock(length)
    # How it is pushed, how bright it sounds, how many leaves and twigs, and how loud the twigs and the branch are (dB)
    push_, size, many, count, snapping, thick = (
        (swell(t, 0, 0.18, 0.55) + 0.4 * swell(t, 0.42, 0.50, length), 1.35, 1700, 2, -14, -20),                    # Dry leaves
        (swell(t, 0, 0.07, 0.22) + 0.9 * swell(t, 0.17, 0.30, length - 0.04), 0.75, 1100, 13, 2, -6),               # Thin branches that break
        (swell(t, 0, 0.35, length - 0.03, 0.7), 1.0, 2300, 3, -10, -14))[i]                                         # Slowly and carefully
    move = push_ * restless(len(t), 15, 0.6, rng, 0.03)
    leaves = grit(t, many, move, (1500 * size, 9500 * size), rng, (0.0004, 0.0032), 0.8)
    rush = rushing(t, size * (2300 + 2300 * push_), 4300.0, rng) * move
    twigs = np.zeros(len(t))
    for x in moments(count, push_ * (t < length - 0.08), t, rng):
        twigs += crack(t, x, (600, 5200), rng, 6, 0.008, 9) * rng.uniform(0.3, 1)
    branch = noise(t, 220, 900, rng) * push_ ** 2 * restless(len(t), 11, 0.6, rng, 0)
    return within(mix((leaves, 0), (rush, -8), (twigs, snapping), (branch, thick)), street(rng, 0.35), 0.10)


def glass_break(length, i, rng):
    """A window breaks: first the blow, then the pane, then the pieces on the ground. The second one is large, and hangs in its
    frame for a moment before it comes down."""
    t = clock(length)
    pane = convolve(push(t, 0.004, 0.0006), ring(*thing(50, (460, 190)[i], 11000, (22, 34)[i], rng, fall=(0.0, 0.16)[i], damp=0.2)))
    burst = crack(t, 0.0045, (2200, 13500), rng, 260, (0.11, 0.17)[i], 45)
    hiss = (blow(t, 0.004, 0.001, 0.030) + 0.4 * blow(t, (0.05, 0.09)[i], 0.01, 0.05)) * noise(t, 2500, 15000, rng)
    pieces, s = np.zeros(len(t)), np.arange(int(0.16 * RATE)) / RATE
    if i == 0:
        count = 70
        lands = 0.04 + (length - 0.42) * rng.beta(1.2, 3.8, count)
        falling = curve(t, (0, 0.2), (0.12, 1), (0.6 * length, 0.4), (length - 0.15, 0))
    else:
        count = 120
        lands = np.concatenate([0.04 + 0.2 * rng.random(30), 0.36 + (length - 0.74) * rng.beta(1.1, 2.6, count - 30)])
        falling = curve(t, (0, 0.5), (0.2, 0.3), (0.37, 1), (0.8, 0.5), (length - 0.15, 0))
    for at, size in zip(lands, rng.random(count) ** 2):     # Large pieces are lower and louder.
        lowest = (2900, 1500)[i] + 5200 * (1 - size) * rng.uniform(0.7, 1.2)
        tones = lowest * np.array([1, rng.uniform(1.35, 1.7), rng.uniform(2.0, 2.6), rng.uniform(2.8, 3.4)])
        tones = tones[tones < 17000]
        lasts = rng.uniform(130, 420) / (math.pi * tones)
        piece = sum(g * np.exp(-s / last) * np.sin(2 * math.pi * hz * s + rng.uniform(0, 6)) for hz, last, g in zip(tones, lasts, (1, 0.7, 0.45, 0.25)))
        put(pieces, piece * np.minimum(s / 0.0002, 1), at, (0.12 + size) * rng.uniform(0.5, 1))
    small = grit(t, (300, 700)[i], falling, (3500, 14000), rng, (0.0006, 0.005))
    thump = blow(t, 0.003, 0.003, 0.025) * noise(t, 130, 800, rng)
    parts = mix((pane, -2), (burst, 0), (hiss, -6), (pieces, (-6, -1)[i]), (small, (-18, -11)[i]), (thump, (-12, -4)[i]))
    return within(parts, street(rng, 0.5), 0.17)


# ================================================================ Music. All of it is in D minor, like her song.

STEPS = ("C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B")
NOTES = {f"{note}{octave}": 440 * 2 ** ((12 * octave + k - 57) / 12) for octave in range(8) for k, note in enumerate(STEPS)}      # In Hz


def section(t, notes, rng, players=5, dark=1100.0, highest=5000.0, loop=False, **how):
    """Low strings. notes: (name or line in Hz, loudness for every sample). They sit from the left to the right."""
    n, out = len(t), np.zeros((2, len(t)))
    for k, (note, loud) in enumerate(notes):
        tone = NOTES[note] if isinstance(note, str) else note
        body, place = cello(rng, dark), (k + 0.5) / len(notes) - 0.5
        # A note that is silent for a while begins anew after that, so only the time in which it sounds is calculated.
        first, size = 0, n
        silent = loud < 1e-4
        if isinstance(note, str) and loop and silent.any():
            begins = np.flatnonzero(silent & ~np.roll(silent, -1))
            if len(begins) == 1:
                first, size = begins[0], min(n - int(silent.sum()) + 2 * RATE // 10, n)
        here = np.roll(loud, -first)[:size]
        for side in range(2):       # Two halves of the section, with instruments and hands of their own
            gain = math.sqrt(0.5 + (0.45 * place if side else -0.45 * place))
            whole = loop and size == n
            heard = np.zeros(n)
            heard[:size] = strings(t[:size], tone, here, rng, players, highest=highest, loop=whole, **how)
            out[side] += gain * np.roll(through(heard, body, loop), first)
    return out


def glass(t, tone, loud, rng, loop=False, flat=0.0):
    """A wet finger on the rim of a glass, and in it something like a voice"""
    n = len(t)
    cents = flat + 3.0 * drift(n, 0.5, rng) + 5 * np.sin(2 * math.pi * round(4.7 * n / RATE) * np.arange(n) / n + drift(n, 0.4, rng))
    line = tone * 2 ** (cents / 1200)
    phase = np.cumsum(line) / RATE
    if loop:
        phase = phase * round(phase[-1]) / phase[-1]
    rim = sum(g * restless(n, 3 + k, 0.16, rng, 0, 2) * np.sin(2 * math.pi * phase * k) for k, g in ((1, 1.0), (2, 0.16), (3, 0.07), (4, 0.02))) * loud
    finger = moving(rng.standard_normal(n), lambda s, f: bell(f[None], np.interp(s, t, line)[:, None] * 2, 260.0), loop, 2048, 2) * loud * 0.10
    voice = croon(line, loud, mouth((0, "U", 1.05)), rng, 1500, loop=loop)
    return rim / math.sqrt(2) + finger + 0.55 * even(voice) * np.sqrt(np.mean(loud ** 2)) * 2.5


def drone_calm(length, i, rng):
    """Dusk. Four soft chords over a D that never moves, a glass that is a little too low, and far away someone who hums"""
    t = clock(length)
    n, part = len(t), length / 4

    def over(k, wide=0.62):      # One chord grows while the one before it fades.
        away = np.abs((t - (k + 0.5) * part + length / 2) % length - length / 2)
        return np.cos(np.clip((away - (0.5 - wide / 2) * part) / (wide * part), 0, 1) * math.pi / 2) ** 2

    def breathe(depth=0.18):
        return restless(n, 0.16, depth, rng, 0.3, 2)

    notes = [("D2", 0.85 * breathe()), ("A2", 0.55 * breathe())]
    notes += [(note, 0.62 * over(k) * breathe()) for k, pair in enumerate((("F3", "A3"), ("E3", "G3"), ("F3", "Bb3"), ("E3", "A3"))) for note in pair]
    low_strings = section(t, notes, rng, 3, 850, 3000, True, spread=5, shake=6)
    wrong = section(t, [("Eb3", 0.5 * over(2, 0.4) ** 2)], rng, 2, 700, 2200, True)        # Something that does not belong there
    rims = np.zeros((2, n))
    for k, (note, flat) in enumerate((("A5", -9), ("D6", -22), ("E6", 4), ("A4", -14))):
        shine = np.clip(0.25 + 0.55 * drift(n, 0.11, rng), 0, 1.5) ** 1.5
        tone = NOTES[note] * 2 ** (flat / 1200) * length        # Swings in the whole loop. Two glasses that are not quite the same beat.
        rim = sum(np.sin(2 * math.pi * round(tone + beat) / length * t + 1.6 * drift(n, 0.9, rng)) for beat in (0, 9 + 4 * k)) * shine * (0.4, 0.22, 0.14, 0.5)[k]
        rims += np.stack([rim * math.cos(0.4 + 0.3 * k), rim * math.sin(0.4 + 0.3 * k)])
    who = np.zeros(n)
    for note, a, b, c in (("D4", 0.52, 0.575, 0.64), ("F4", 0.61, 0.645, 0.685), ("E4", 0.665, 0.73, 0.83)):
        near = swell(t, a * length, b * length, c * length)
        shaking = 12 * near * np.sin(2 * math.pi * round(4.6 * length) * t / length)
        who += croon(NOTES[note] * 2 ** ((shaking - 24) / 1200), near, mouth((0, "U", 1.05)), rng, 1300, loop=True)
    air = np.stack([noise(t, 250, 1400, rng, True, 1) * breathe(0.4) for _ in range(2)])
    dry = even(low_strings) + 0.12 * even(wrong) + 0.15 * even(rims) + 0.05 * even(air)
    return closer(0.7 * dry + 0.75 * convolve(dry + 0.30 * even(np.stack([who, who])), hall(rng, 4.0), True), loop=True)


def drone_fear(length, i, rng):
    """The same D, but now its overtones rub against each other. There is no melody, nothing to hold on to."""
    t = clock(length)
    n = len(t)

    def whole(tone):       # So that it fits into the loop
        return round(tone * length) / length

    base = NOTES["D1"]
    tones = np.zeros((2, n))
    for k in range(2, 27):
        # Each overtone is there twice, with a different distance, so each of them beats at a speed of its own.
        for apart in (0.0, rng.uniform(0.25, 0.9) * (1 + 0.12 * k)):
            focus = np.exp(-0.5 * ((k - 9 - 6.5 * drift(n, 0.13, rng)) / 3.2) ** 2) * 0.8 + 0.8 / k ** 0.8
            phase = 2 * math.pi * whole(base * k * (1 + 0.0004 * k) + apart) * t + 0.6 * math.sqrt(k) * drift(n, 0.8, rng) + rng.uniform(0, 6)
            wave_ = np.sin(phase) * focus * restless(n, 0.9, 0.3, rng, 0, 2) / k ** 0.55
            pan = rng.uniform(0.15, 0.85)
            tones += np.stack([wave_ * math.sqrt(1 - pan), wave_ * math.sqrt(pan)])
    swell_ = np.clip(0.62 + 0.42 * drift(n, 0.12, rng), 0.12, 1.5)
    notes = [("D2", restless(n, 0.2, 0.3, rng, 0.2, 2)), ("Eb2", swell_), ("A2", 0.5 * swell_[::-1]), ("Ab2", 0.4 * np.roll(swell_, n // 3))]
    cluster = section(t, notes, rng, 3, 800, 3000, True, spread=11, shake=4)
    # Bows close to the bridge, trembling
    shiver = np.zeros((2, n))
    for note, turn in (("Eb4", 0.15), ("D4", 0.0), ("A4", 0.55)):
        bow = np.clip(0.55 + 0.6 * np.sin(2 * math.pi * (round(8.2 * length) * t / length + 0.8 * drift(n, 1.5, rng))), 0, 2)
        bow = bow * np.clip(np.roll(0.2 + 0.75 * drift(n, 0.13, rng), int(turn * n)), 0, 2)
        shiver += section(t, [(note, bow)], rng, 3, 3600, 7500, True, spread=16, shake=3)
    shiver = through(shiver, lambda f: high(f, 700, 1), True)
    scrape = np.zeros(n)
    for a in (0.18, 0.67):
        a *= length
        scrape += squeal(t, curve(t, (0, 90), (a, 60), (a + 2.2, 132), (length, 90)), 0.3, swell(t, a, a + 1.3, a + 3.0), spread(233, 9, rng), rng, 30, 1500)
    breath_ = np.stack([noise(t, 70, 300, rng, True) * np.clip(0.6 + 0.5 * drift(n, 0.25, rng), 0, 2) for _ in range(2)])
    dry = even(tones) + 0.75 * even(cluster) + 0.16 * even(shiver) + 0.20 * even(breath_)
    return closer(0.75 * dry + 0.65 * convolve(dry + 0.22 * even(np.stack([scrape, np.roll(scrape, 900)])), hall(rng, 3.4), True), loop=True)


def sting_seen(length, i, rng):
    """She sees you. All strings begin on one note and slide apart, louder and louder. Then they stop."""
    t = clock(length)
    n, stop = len(t), 2.45
    rise = curve(t, (0, 0), (0.05, 0.42), (0.30, 0.30), (1.1, 0.40), (1.9, 0.80), (stop - 0.03, 1.45), (stop + 0.02, 0))
    out = np.zeros((2, n))
    for k, aim in enumerate(("D1", "D2", "Eb2", "Ab2", "A2", "Bb2", "Eb3")):
        start = NOTES["D1"] if aim == "D1" else NOTES["D2"]
        line = pitches(t, (0, start), (0.7, start), (stop - 0.1, NOTES[aim]), (length, NOTES[aim]))
        shakes = np.cumsum(curve(t, (0, 5), (stop, 13.5)) * (1 + 0.1 * drift(n, 2, rng))) / RATE        # The bow trembles, and faster and faster.
        tremble = 1 - curve(t, (0, 0), (0.9, 0.05), (stop, 0.65)) * (0.5 + 0.5 * np.sin(2 * math.pi * shakes + rng.uniform(0, 6)))
        out += section(t, [(line, rise * tremble * (1.0 if k else 1.3))], rng, 3, 1100, 6000, spread=8, shake=7)
        # The harder they press, the sharper it gets.
        out += 0.9 * through(section(t, [(line, rise ** 3 * tremble)], rng, 2, 4200, 9000, spread=12, shake=4), lambda f: high(f, 500, 1))
    knock = blow(t, 0.004, 0.006, 0.07) * noise(t, 45, 210, rng)
    gasp = through(noise(t, 700, 5000, rng), lambda f: bell(f, 1500, 1800)) * swell(t, 1.7, stop - 0.05, stop + 0.02)
    dry = glue(out, 1.2) + db(-10) * peak(knock) + db(-27) * peak(gasp)
    return closer(dry + 0.42 * convolve(dry, hall(rng, 2.4)))


# Her song again, three octaves higher, and what the strings play under it: one chord for each bar of three beats
MELODY = (("D5", 2), ("F5", 1), ("E5", 3), ("D5", 2), ("C5", 1), ("A4", 3), ("Bb4", 2), ("D5", 1), ("F5", 2), ("E5", 1), ("D5", 3), ("Db5", 2.4))
CHORDS = (("D2", "A2", "F3"), ("C2", "A2", "E3"), ("Bb1", "F2", "D3"), ("A1", "F2", "C3"), ("G1", "D2", "Bb2"), ("F2", "A2", "D3"), ("A1", "E2", "D3"), ("A1", "E2", "Db3"))


def birth_theme(length, i, rng):
    """Tender and slow: low strings, and a high voice of glass that sings what she hums to her young"""
    t = clock(length)
    n, bar = len(t), length / 8
    beat = bar / 3
    chords = []
    for k, chord in enumerate(CHORDS):
        away = (t - k * bar + bar) % length - bar       # Seconds since this bar began. The next chord takes over softly.
        loud = np.clip((away + 0.35) / 0.8, 0, 1) * np.clip((bar + 0.42 - away) / 0.8, 0, 1)
        loud = np.sin(loud * math.pi / 2) ** 1.5 * (0.74 + 0.26 * np.sin(math.pi * np.clip(away / bar, 0, 1)))
        chords += [(note, loud * gain) for note, gain in zip(chord, (1.0, 0.62, 0.78))]
    low_strings = np.zeros((2, n))
    for part, players in ((0, 3), (1, 3), (2, 4)):
        low_strings += section(t, chords[part::3], rng, players, 1250, 4200, True, spread=5, shake=10)
    points, loud, at = [], np.zeros(n), 0.0
    for note, beats in MELODY:
        a, b = at * beat, (at + beats) * beat
        points += [(a + 0.16, NOTES[note]), (b - 0.10, NOTES[note])]
        away = (t - a + 1.0) % length - 1.0
        begins, ends = np.clip((away + 0.10) / 0.55, 0, 1), np.clip((away - (b - a) + 0.25) / 0.70, 0, 1)
        note_loud = np.sin(begins * math.pi / 2) ** 2 * np.cos(ends * math.pi / 2) ** 2
        loud = np.maximum(loud, note_loud * (0.80 + 0.20 * np.sin(math.pi * np.clip(away / (b - a), 0, 1))))
        at += beats
    voice = glass(t, pitches(t, *points, loop=length), loud, rng, True, -7)
    # The second glass is an octave lower and always a moment late.
    second = np.roll(glass(t, pitches(t, *points, loop=length) / 2, loud ** 1.5, rng, True, 5), int(0.09 * RATE))
    high_ = np.stack([voice * 0.62 + second * 0.30, voice * 0.78 + second * 0.14])
    dry = even(low_strings) + 0.40 * even(high_)
    return closer(0.72 * dry + 0.80 * convolve(even(low_strings) * 0.8 + 0.62 * even(high_), hall(rng, 3.8), True), loop=True)


# ================================================================ The table

class Sound(NamedTuple):
    recipe: Callable
    length: float      # Seconds
    loud: float        # LUFS: of its loudest 0.4 seconds, or of the whole loop
    rate: int          # Samples per second in the file, see below
    loop: bool = False
    number: int = 0


LOOP = True

# What is close or loud in the world is loud here, so all of it can be played at the same volume.
#
# A file with 44100 samples per second holds tones up to 22050 Hz, which is as high as anybody hears. Fewer samples make smaller
# files, and are enough where nothing is lost: 22050 where the part above 10000 Hz is about 15 LU quieter than the whole or more,
# and 11025 where even the part above 5000 Hz is at least 30 LU quieter (hums, calls from far away, the slow music). That last
# group saves 4.6 MB of 19. A few short ones that are heard close to the ear have 44100 anyway. To change a rate, change the
# number here and run the program for that name.
TABLE = {
    # name               recipe        seconds of each              LUFS  file rate
    "mother_step_giant": (step_giant, (2.20, 2.40, 2.20, 2.40),     -14, 22050),
    "mother_step_thin":  (step_thin,  (0.40, 0.50, 0.30, 0.60, 0.40, 0.60), -22, 22050),
    "mother_drag":       (drag,       (1.40, 1.60),                 -24, 22050),
    "mother_breath_in":  (breath_in,  (2.20, 2.80, 2.00),           -25, 22050),
    "mother_breath_out": (breath_out, (2.60, 3.20, 2.40),           -25, 22050),
    "mother_hum":        (hum,        14.00,                        -26, 11025, LOOP),
    "mother_hum_birth":  (hum_birth,  8.00,                         -25, 11025, LOOP),
    "mother_call":       (call,       (4.60, 4.80, 4.20),           -16, 11025),
    "mother_notice":     (notice,     (1.00, 1.20),                 -25, 22050),
    "mother_curious":    (curious,    (1.20, 1.40, 1.60),           -24, 11025),
    "mother_hunt":       (hunt,       (2.60, 2.80),                 -14, 22050),
    "mother_creak":      (creak_skin, (1.20, 1.00, 0.90, 1.70, 1.40), -25, 22050),
    "mother_touch":      (touch,      (0.44, 0.50, 0.40, 0.46, 0.56), -24, 22050),
    "mother_belly":      (belly,      (1.20, 1.40, 1.60),           -25, 11025),
    "membrane_tear":     (tear,       1.60,                         -19, 22050),
    "wet_drop":          (drop,       1.00,                         -24, 22050),
    "birth_fluid":       (fluid,      2.00,                         -20, 44100),

    "child_step":        (child_step, (0.18, 0.22, 0.14, 0.26, 0.22, 0.18), -28, 44100),
    "child_thin":        (child_thin, (0.16, 0.22, 0.20, 0.28),     -31, 22050),
    "child_tap":         (child_tap,  (0.34, 0.34, 0.42, 0.50),     -28, 22050),
    "child_breath":      (child_breath, 3.30,                       -36, 22050, LOOP),
    "child_giggle":      (child_giggle, (0.90, 1.00, 1.04),         -24, 22050),
    "child_babble":      (child_babble, (0.64, 0.94, 1.08, 1.28, 1.60), -24, 22050),
    "child_whimper":     (child_whimper, (1.04, 1.14, 1.20),        -26, 22050),
    "child_call":        (child_call, 2.00,                         -15, 22050),
    "child_surprise":    (child_surprise, (0.60, 0.74),             -23, 22050),
    "child_cough":       (child_cough, (0.80, 1.00, 1.16),          -22, 22050),
    "child_laugh":       (child_laugh, (1.44, 1.50),                -22, 22050),
    "child_cry":         (child_cry,  (1.70, 1.90),                 -21, 22050),
    "child_fall":        (child_fall, (1.00, 1.16),                 -19, 22050),

    "player_cough":      (player_cough, (0.80, 1.00),               -20, 44100),
    "player_step_wood":  (step_wood,  (0.28, 0.30, 0.26, 0.32, 0.30), -31, 22050),
    "player_step_street": (step_street, (0.24, 0.28, 0.22, 0.30, 0.28), -33, 44100),
    "player_step_grass": (step_grass, (0.34, 0.40, 0.30, 0.38),     -34, 44100),
    "player_cloth":      (cloth,      (0.36, 0.48, 0.50, 0.50),     -38, 44100),
    "player_breath_calm": (breath_calm, 5.00,                       -42, 22050, LOOP),
    "player_breath_scared": (breath_scared, 2.50,                   -33, 22050, LOOP),
    "heartbeat":         (heartbeat,  0.60,                         -25, 11025),

    "door_open":         (door_open,  (1.30, 1.50, 1.40),           -24, 22050),
    "door_shut":         (door_shut,  (0.60, 0.80),                 -20, 22050),
    "door_rattle":       (door_rattle, (1.00, 1.20),                -23, 22050),
    "torch_click":       (torch_click, 0.10,                        -33, 44100),
    "thing_hit":         (thing_hit,  (0.60, 0.70, 1.00),           -23, 22050),
    "board_creak":       (board_creak, (0.60, 0.50, 0.70, 0.44, 0.80), -27, 22050),
    "house_groan":       (house_groan, (2.20, 2.60, 2.40),          -18, 22050),
    "wardrobe":          (wardrobe,   (1.00, 0.90),                 -26, 22050),
    "window_tap":        (window_tap, (0.24, 0.40, 0.36, 0.60),     -25, 22050),
    "dust":              (dust,       (1.00, 1.20),                 -36, 44100),
    "house_hum":         (house_hum,  10.00,                        -44, 11025, LOOP),

    "night_wind":        (night_wind, 20.00,                        -36, 22050, LOOP),
    "crickets":          (crickets,   8.00,                         -40, 22050, LOOP),
    "wires_hum":         (wires_hum,  6.00,                         -40, 22050, LOOP),
    "car_alarm":         (car_alarm,  3.60,                         -16, 22050, LOOP),
    "car_hit":           (car_hit,    (1.50, 1.60),                 -14, 22050),
    "car_drag":          (car_drag,   3.00,                         -19, 22050, LOOP),
    "fence_break":       (fence_break, (0.80, 0.90, 1.20, 1.10),    -17, 22050),
    "bush":              (bush,       (0.70, 0.80, 0.90),           -29, 44100),
    "glass_break":       (glass_break, (1.20, 1.50),                -17, 44100),

    "drone_calm":        (drone_calm, 28.00,                        -30, 11025, LOOP),
    "drone_fear":        (drone_fear, 20.00,                        -27, 11025, LOOP),
    "sting_seen":        (sting_seen, 4.00,                         -14, 22050),
    "birth_theme":       (birth_theme, 24.00,                       -26, 11025, LOOP),
}


def every():
    """All sounds of the table, one for each file"""
    for name, (recipe, lengths, loud, rate, *loop) in TABLE.items():
        if isinstance(lengths, tuple):
            for i, length in enumerate(lengths):
                yield f"{name}_{i + 1}", Sound(recipe, length, loud, rate, False, i)
        else:
            yield name, Sound(recipe, lengths, loud, rate, bool(loop))


def make(job):
    """Calculates one sound and writes its file."""
    name, sound, folder = job
    begin = time.time()
    rng = np.random.default_rng(zlib.crc32(name.encode()))
    samples = finish(sound.recipe(sound.length, sound.number, rng), sound.loud, sound.rate, sound.loop, rng)
    path = Path(folder) / f"{name}.wav"
    write(path, samples, sound.rate)
    return name, time.time() - begin, path.stat().st_size


def main(wanted, folder=FOLDER):
    jobs = [(name, sound, str(folder)) for name, sound in every() if not wanted or name.startswith(tuple(wanted))]
    if not jobs:
        sys.exit(f"No sound begins with {' or '.join(wanted)}.")
    folder.mkdir(parents=True, exist_ok=True)
    jobs.sort(key=lambda job: -job[1].length * (2 if job[1].loop else 1))       # Long ones first, so that no process waits at the end
    begin, size = time.time(), 0
    with Pool(min(4, len(jobs))) as pool:
        for name, seconds, bytes_ in pool.imap_unordered(make, jobs):
            size += bytes_
            print(f"{name:22s} {seconds:5.1f} s", flush=True)
    print(f"{len(jobs)} sounds, {size / 1e6:.1f} MB, in {time.time() - begin:.0f} s")


if __name__ == "__main__":
    main(sys.argv[1:])
