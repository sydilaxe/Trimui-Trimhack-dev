#!/usr/bin/env python3
"""Trimhack's sound effects, made from nothing but maths (no samples, so no
licences to track). Writes 16-bit mono WAV files at 22050 Hz.

usage: gensounds.py OUTDIR

Each sound is a short function of time built from a few pieces: tones with
pitch glides, filtered noise, envelopes and an echo. Replace any file in the
game's sounds/ folder with your own WAV to change it."""
import math
import os
import random
import struct
import sys
import wave

RATE = 22050


def silence(sec):
    return [0.0] * int(sec * RATE)


def mix(dst, src, at=0.0, gain=1.0):
    i0 = int(at * RATE)
    need = i0 + len(src)
    if need > len(dst):
        dst.extend([0.0] * (need - len(dst)))
    for i, v in enumerate(src):
        dst[i0 + i] += v * gain
    return dst


def env(n, attack, decay_s, curve=1.0):
    """attack in seconds, then an exponential decay with time constant decay_s"""
    a = max(1, int(attack * RATE))
    out = []
    for i in range(n):
        if i < a:
            out.append((i / a) ** curve)
        else:
            out.append(math.exp(-(i - a) / (decay_s * RATE)))
    return out


def tone(sec, f0, f1=None, shape="sine", attack=0.003, decay=0.1, vib=0.0, vibrate=5.0):
    n = int(sec * RATE)
    f1 = f0 if f1 is None else f1
    e = env(n, attack, decay)
    out, ph = [], 0.0
    for i in range(n):
        t = i / n
        f = f0 * (f1 / f0) ** t
        if vib:
            f *= 1 + vib * math.sin(2 * math.pi * vibrate * i / RATE)
        ph += 2 * math.pi * f / RATE
        if shape == "sine":
            v = math.sin(ph)
        elif shape == "tri":
            v = 2 / math.pi * math.asin(math.sin(ph))
        elif shape == "square":
            v = 0.6 if math.sin(ph) >= 0 else -0.6
        else:  # saw
            v = ((ph / (2 * math.pi)) % 1.0) * 2 - 1
        out.append(v * e[i])
    return out


def noise(sec, cutoff=4000.0, attack=0.002, decay=0.05, hp=0.0, seed=1):
    rnd = random.Random(seed)
    n = int(sec * RATE)
    e = env(n, attack, decay)
    a = 1 - math.exp(-2 * math.pi * cutoff / RATE)
    ahp = 1 - math.exp(-2 * math.pi * hp / RATE) if hp else 0
    lp = lp2 = hpst = 0.0
    out = []
    for i in range(n):
        w = rnd.uniform(-1, 1)
        lp += a * (w - lp)
        lp2 += a * (lp - lp2)
        v = lp2
        if hp:
            hpst += ahp * (v - hpst)
            v -= hpst
        out.append(v * e[i] * 1.8)
    return out


def lowpass(x, cutoff):
    a = 1 - math.exp(-2 * math.pi * cutoff / RATE)
    s, out = 0.0, []
    for v in x:
        s += a * (v - s)
        out.append(s)
    return out


def echo(x, delay=0.12, fb=0.35, wet=0.35, tail=0.6):
    d = int(delay * RATE)
    y = x + [0.0] * int(tail * RATE)
    buf = [0.0] * len(y)
    for i in range(len(y)):
        dv = buf[i - d] if i >= d else 0.0
        buf[i] = y[i] + dv * fb
        y[i] = y[i] + dv * wet
    return y


def bell(sec, f, decay=0.4, partials=((1, 1), (2.76, 0.4), (5.4, 0.2)), seed=0):
    out = silence(sec)
    for ratio, g in partials:
        mix(out, tone(sec, f * ratio, decay=decay / ratio ** 0.5, attack=0.001), gain=g)
    return out


def write(path, x, gain=0.8):
    peak = max(1e-9, max(abs(v) for v in x))
    k = gain / peak
    # a short fade out so nothing clicks
    fade = min(len(x), int(0.01 * RATE))
    for i in range(fade):
        x[len(x) - 1 - i] *= i / fade
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, v * k)) * 32767)) for v in x))


# ---------------------------------------------------------------- the sounds
def s_hit():
    x = tone(0.18, 140, 55, decay=0.05)
    mix(x, noise(0.05, cutoff=2500, decay=0.012, seed=2), gain=0.9)
    return x


def s_miss():
    rnd = random.Random(3)
    n = int(0.28 * RATE)
    out, s1, s2 = [], 0.0, 0.0
    for i in range(n):
        t = i / n
        c = 400 + 2600 * math.sin(math.pi * t)  # a swish: the band rises and falls
        a = 1 - math.exp(-2 * math.pi * c / RATE)
        w = rnd.uniform(-1, 1)
        s1 += a * (w - s1)
        s2 += a * (s1 - s2)
        out.append((s1 - s2) * math.sin(math.pi * t) ** 2)
    return out


def s_kill():
    x = s_hit()
    mix(x, tone(0.4, 260, 70, shape="saw", decay=0.12), at=0.05, gain=0.35)
    return lowpass(x, 3000)


def s_hurt():
    x = tone(0.22, 210, 120, shape="square", decay=0.07)
    mix(x, noise(0.08, cutoff=1500, decay=0.03, seed=4), gain=0.8)
    return lowpass(x, 2200)


def s_door_open():
    # a creak: a buzzy tone wandering in pitch, then the door bumping the wall
    x = tone(0.55, 180, 260, shape="saw", attack=0.05, decay=0.4, vib=0.08, vibrate=11)
    x = lowpass(x, 1400)
    mix(x, tone(0.15, 90, 60, decay=0.05), at=0.5, gain=0.8)
    return x


def s_door_close():
    x = tone(0.25, 110, 50, decay=0.06)
    mix(x, noise(0.04, cutoff=3000, decay=0.01, seed=5), gain=0.5)
    mix(x, noise(0.03, cutoff=5000, decay=0.006, seed=6), at=0.09, gain=0.3)  # the latch
    return echo(x, 0.07, 0.2, 0.25, 0.2)


def s_door_locked():
    x = silence(0.35)
    for k, at in enumerate((0.0, 0.09, 0.17)):
        mix(x, noise(0.04, cutoff=4500, hp=800, decay=0.01, seed=7 + k), at=at)
        mix(x, tone(0.05, 900 - 100 * k, decay=0.012), at=at, gain=0.3)
    return x


def s_kick():
    x = tone(0.3, 95, 40, decay=0.08)
    mix(x, noise(0.12, cutoff=3500, decay=0.03, seed=9), gain=1.2)
    return echo(x, 0.09, 0.25, 0.3, 0.3)


def s_stairs():
    x = silence(0.9)
    for k in range(4):
        step = tone(0.12, 170 - 15 * k, 70, decay=0.035)
        mix(step, noise(0.05, cutoff=1800, decay=0.015, seed=20 + k), gain=0.7)
        mix(x, step, at=0.04 + 0.19 * k, gain=1 - 0.12 * k)
    return echo(lowpass(x, 2500), 0.15, 0.3, 0.3, 0.4)


def s_levelup():
    x = silence(0.9)
    for k, f in enumerate((523.25, 659.25, 783.99, 1046.5)):
        mix(x, tone(0.45, f, shape="tri", decay=0.25), at=0.09 * k, gain=0.6)
    for k in range(6):  # sparkle
        mix(x, tone(0.12, 2000 + 350 * k, decay=0.04), at=0.36 + 0.05 * k, gain=0.12)
    return echo(x, 0.11, 0.3, 0.25, 0.5)


def s_eat():
    x = silence(0.6)
    for k, at in enumerate((0.0, 0.17, 0.33)):
        mix(x, noise(0.11, cutoff=3200, hp=300, attack=0.005, decay=0.03, seed=30 + k), at=at)
        mix(x, tone(0.08, 120, 80, decay=0.03), at=at, gain=0.25)
    return x


def s_drink():
    x = silence(0.7)
    for k, at in enumerate((0.0, 0.28)):
        mix(x, tone(0.16, 280, 650, decay=0.06, attack=0.01), at=at, gain=0.7)  # glug
        mix(x, tone(0.06, 900, 1500, decay=0.02), at=at + 0.12, gain=0.15)       # bubble
    return lowpass(x, 3000)


def s_pray():
    # a soft choir chord swelling and fading (A major, with vibrato)
    n = 2.4
    x = silence(n)
    for f in (220.0, 277.18, 329.63, 440.0, 554.37):
        for det in (-0.004, 0.004):
            v = tone(n, f * (1 + det), shape="tri", attack=0.9, decay=1.2, vib=0.006, vibrate=5.5)
            mix(x, v, gain=0.18)
    return echo(lowpass(x, 2500), 0.21, 0.4, 0.35, 1.2)


def s_death():
    x = silence(2.4)
    for k, f in enumerate((196.0, 174.6, 146.8, 98.0)):
        mix(x, tone(0.9, f, f * 0.97, shape="tri", attack=0.03, decay=0.45), at=0.4 * k, gain=0.6)
    mix(x, noise(1.5, cutoff=300, attack=0.4, decay=0.6, seed=40), gain=0.3)
    return echo(lowpass(x, 1800), 0.25, 0.45, 0.4, 1.5)


def s_pickup():
    x = noise(0.12, cutoff=5000, hp=1200, attack=0.01, decay=0.03, seed=50)  # rustle
    mix(x, tone(0.06, 1400, 1100, decay=0.015), at=0.08, gain=0.3)           # click
    return x


def s_coins():
    x = silence(0.6)
    rnd = random.Random(60)
    for k in range(6):
        f = rnd.uniform(2200, 3600)
        mix(x, bell(0.3, f, decay=0.08, partials=((1, 1), (1.47, 0.5), (2.09, 0.3))),
            at=0.04 * k + rnd.uniform(0, 0.02), gain=0.5)
    return x


SOUNDS = {
    "hit": s_hit, "miss": s_miss, "kill": s_kill, "hurt": s_hurt,
    "door_open": s_door_open, "door_close": s_door_close, "door_locked": s_door_locked,
    "kick": s_kick, "stairs": s_stairs, "levelup": s_levelup, "eat": s_eat, "drink": s_drink,
    "pray": s_pray, "death": s_death, "pickup": s_pickup, "coins": s_coins,
}


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, f in SOUNDS.items():
        write(os.path.join(out, name + ".wav"), f())


if __name__ == "__main__":
    main()
