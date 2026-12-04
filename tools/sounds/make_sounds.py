#!/usr/bin/env python3
"""Trimhack's sounds, from recordings in the public domain (CC0), all from
OpenGameArt. Downloads the packs below (checked by SHA-256), picks takes,
trims, levels and writes:

  package/sounds/<name>.wav, <name>2.wav ...   effects: 16-bit mono 22050 Hz;
                                               the game picks one take at random
  package/ambience/<name>.ogg                  ambience loops: mono 22050 Hz Vorbis,
                                               made seamless with a crossfade
  package/sounds/CREDITS.txt

The results are committed, so the build doesn't need this (or the internet);
run it again to change the choices.

usage: make_sounds.py CACHE_DIR      (needs ffmpeg, 7z and numpy)
"""
import hashlib
import os
import subprocess
import sys
import urllib.request

import numpy as np

SR = 22050
OGA = "https://opengameart.org/sites/default/files/"
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
OUT_FX = os.path.join(ROOT, "package", "sounds")
OUT_AMB = os.path.join(ROOT, "package", "ambience")

# (file, sha256, OpenGameArt page, author) -- every one CC0
SOURCES = [
    ("rpg_sound_pack.zip", "f80754a9c04854e30c9da89d0186540ad097309d98b41387b6e83029e2601421", "rpg-sound-pack", "artisticdude"),
    ("RPGsounds_Kenney.zip", "3ae398ad63e293f9c450bda22d5d81c3af69c74df66fc1400f33c012c0bbc231", "50-rpg-sound-effects", "Kenney"),
    ("independent_nu_ljudbank-hits_and_punches.7z", "641c65d2e1a00002171c23e2c6fa14e925ae4c12db09d3f79d130a4538916032", "37-hitspunches", "Independent.nu"),
    ("sword_-_starninjas_1.zip", "87a1fe1cfeee5f282fe06a7a9c25ab9ebf24b7674fe19171b7f2762dffb628c1", "20-sword-sound-effects-attacks-and-clashes", "StarNinjas"),
    ("qubodup-DoorSet.7z", "88502c82451a646fa4bc1b9021a26bbd3441b2850a613784a05336067b11a25d", "door-open-door-close-set", "qubodup"),
    ("DoorLockSounds.zip", "c23d31653224d70edfcd086d82f2c3d463756b5a66f576e63ed5b819058ea443", "door-lock-sounds", "OpenGameArt contributor"),
    ("crunch_-_tito.zip", "92017d0e4130d5b3fb4622ae9c17f4b4c099f5fdd08ea7c3322cea9e0b81f85f", "7-eating-crunches", "StarNinjas"),
    ("qubodup-bottle-and-drink-sounds.7z", "6d2b9dade6ff4c20cbe2b2a7c405cd219b901bfce7045b28f5ba8b8683c7a5e7", "liquid-bottle-drink-set", "qubodup"),
    ("death%20pain%20grunts.wav", "3f00fba827f20ff9ccea1bc07d2c21ab8d3a36e81b48a6005cf8459f02779586", "grunts-male-death-and-pain", "OpenGameArt contributor"),
    ("curemagic.zip", "5a0d60a13444d719d05bb496aceac3d749a925259297f1828a51563ee2e465d8", "cure-magic", "OpenGameArt contributor"),
    ("mousebyte_chimeyui.7z", "6272bac49c8f3e9aa251a8c9e974a2e7f5756119657d0414197baeb129b0c549", "chimey-ui-sounds", "mousebyte"),
    ("dungeon_ambient_1_0.ogg", "df491823e4877371c34dbda4e9321cd83a4a14fa7573cee0ebca1ae423b70e6e", "loopable-dungeon-ambience", "OpenGameArt contributor"),
    ("atmosbasement.mp3_.flac", "247c0ef181c8ba8d190a6194f6ea02d9defb23b70194c52c7f9187b5b7b1cc61", "dripping-water-loop", "OpenGameArt contributor"),
    ("park_ambience_river.wav", "da0c0c9b1249a83a1611cc116d5737b0864a8db9f45f1ae8dcc079d0f7c0bbbf", "park-ambiences", "OpenGameArt contributor"),
    ("fire.wav", "85ca0cc60d0c037fff8b185e31ad1fcdbda6ce45eee17c3ee1318d1b8f59e330", "fireplace-sound-loop", "OpenGameArt contributor"),
    ("windy_ambiance_0.ogg", "3ae3bcf15ae9d698eaad4effe4f76f245f9d25650eab7b082460e22975f9eee2", "windy-ambient-noise", "OpenGameArt contributor"),
    ("deep_rumble.ogg", "fd107cd69bb2204e07325a2505ef2be74d7ba2432b0f3a8763f46c0c1cee4e12", "underwater-or-space-engine-rumble", "OpenGameArt contributor"),
    ("underwater_or_space_engine_0.ogg", "cfb74a2ae95a9c8119c06e32ddae0ae1e111d4d8ad5e776bf668df14e55909ea", "underwater-or-space-engine-rumble", "OpenGameArt contributor"),
    ("ambient_horror.wav", "23b0da9d4c92e58f76f88dc852579dabcc7acfe84a4ade7de6e01ce7e59b9c25", "ambient-horror", "OpenGameArt contributor"),
]


# ---------------------------------------------------------------- fetching
def fetch(cache):
    os.makedirs(cache, exist_ok=True)
    for f, sha, _page, _who in SOURCES:
        local = os.path.join(cache, f.replace("%20", "_"))
        if not os.path.exists(local):
            print("downloading", f)
            urllib.request.urlretrieve(OGA + f, local)
        h = hashlib.sha256(open(local, "rb").read()).hexdigest()
        if h != sha:
            sys.exit("%s: checksum %s, expected %s" % (f, h, sha))
        if local.endswith((".zip", ".7z")):
            d = os.path.join(cache, "x", os.path.splitext(os.path.basename(local))[0])
            if not os.path.isdir(d):
                os.makedirs(d)
                subprocess.run(["7z", "x", "-y", "-o" + d, local], check=True, capture_output=True)


def src(cache, rel):
    return os.path.join(cache, rel)


# ---------------------------------------------------------------- audio helpers
def load(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).astype(np.float64)


def trim(x, db=-45.0, pad=0.02):
    """drop the silence before and after"""
    thr = 10 ** (db / 20) * max(1e-9, np.abs(x).max())
    on = np.nonzero(np.abs(x) > thr)[0]
    if not len(on):
        return x
    a = max(0, on[0] - int(pad * SR))
    b = min(len(x), on[-1] + int(pad * 4 * SR))
    return x[a:b]


def fade(x, fin=0.003, fout=0.03):
    x = x.copy()
    n = min(len(x), int(fin * SR))
    x[:n] *= np.linspace(0, 1, n)
    n = min(len(x), int(fout * SR))
    x[-n:] *= np.linspace(1, 0, n)
    return x


def level(x, peak_db=-1.0, rms_db=None):
    """to a peak (and, for an even loudness across takes, no louder than an RMS)"""
    pk = np.abs(x).max()
    if pk <= 0:
        return x
    g = 10 ** (peak_db / 20) / pk
    if rms_db is not None:
        rms = np.sqrt(np.mean(x ** 2)) * g
        target = 10 ** (rms_db / 20)
        if rms > target:
            g *= target / rms
    return x * g


def seq(parts):
    """[(seconds, samples, gain)] mixed into one"""
    n = max(int(t * SR) + len(s) for t, s, _ in parts)
    out = np.zeros(n)
    for t, s, g in parts:
        i = int(t * SR)
        out[i:i + len(s)] += s * g
    return out


def lowpass(x, hz):
    a = 1 - np.exp(-2 * np.pi * hz / SR)
    y = np.empty_like(x)
    s = 0.0
    for i, v in enumerate(x):
        s += a * (v - s)
        y[i] = s
    return y


def write_wav(name, x):
    import wave
    x = np.clip(x, -1, 1)
    with wave.open(os.path.join(OUT_FX, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())


def effect(name, takes):
    """name.wav, name2.wav ... one per take"""
    for i, x in enumerate(takes):
        write_wav(name if i == 0 else "%s%d" % (name, i + 1), x)


def loop(name, x, seconds=None, start=0.0, xfade=2.0, rms_db=-24.0):
    """a seamless loop: the tail crossfaded into the head; levelled by RMS"""
    if seconds:
        x = x[int(start * SR):int((start + seconds + xfade) * SR)]
    n = int(xfade * SR)
    body, tail = x[:-n].copy(), x[-n:]
    ramp = np.linspace(0, 1, n)
    body[:n] = body[:n] * np.sqrt(ramp) + tail * np.sqrt(1 - ramp)
    rms = np.sqrt(np.mean(body ** 2))
    body *= 10 ** (rms_db / 20) / max(rms, 1e-9)
    body = np.clip(body, -0.98, 0.98)
    tmp = os.path.join(OUT_AMB, name + ".tmp.wav")
    import wave
    with wave.open(tmp, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((body * 32767).astype("<i2").tobytes())
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", tmp, "-c:a", "libvorbis", "-q:a", "2",
                    os.path.join(OUT_AMB, name + ".ogg")], check=True)
    os.remove(tmp)


def segments(x, thr_db=-36, min_gap=0.15, min_len=0.12):
    w = int(SR * 0.01)
    n = len(x) // w
    env = np.sqrt(np.mean(x[:n * w].reshape(n, w) ** 2, axis=1) + 1e-12)
    on = 20 * np.log10(env + 1e-9) > thr_db
    segs, i, gap = [], 0, int(min_gap / 0.01)
    while i < n:
        if on[i]:
            j = i
            while j < n and on[j:j + gap].any():
                j += 1
            if (j - i) * 0.01 >= min_len:
                segs.append((i * w, j * w))
            i = j
        else:
            i += 1
    return segs


# ---------------------------------------------------------------- the choices
def main():
    cache = sys.argv[1]
    fetch(cache)
    X = lambda rel: src(cache, "x/" + rel)
    for d in (OUT_FX, OUT_AMB):
        os.makedirs(d, exist_ok=True)
        for f in os.listdir(d):
            if f.endswith((".wav", ".ogg")):
                os.remove(os.path.join(d, f))

    fx = lambda p, **k: level(fade(trim(load(p))), **k)
    hits = "independent_nu_ljudbank-hits_and_punches/hits/hit%02d.mp3.flac"
    rpg = "rpg_sound_pack/RPG Sound Pack/"
    ken = "RPGsounds_Kenney/OGG/"
    door = "qubodup-DoorSet/qubodup-DoorSet/flac/qubodup-Door%s%02d.flac"
    drink = "qubodup-bottle-and-drink-sounds/qubodup-bottle-and-drink-sounds/"

    # fighting: your blows, your misses, a kill, being hit
    effect("hit", [fx(X(hits % i), peak_db=-3, rms_db=-16) for i in (1, 3, 7, 10, 12)])
    effect("miss", [fx(X(rpg + "battle/%s.wav" % s), peak_db=-6, rms_db=-20) for s in ("swing", "swing2", "swing3")])
    effect("kill", [fx(X(hits % i), peak_db=-1, rms_db=-13) for i in (8, 2)])
    grunts = load(src(cache, "death_pain_grunts.wav"))
    segs = segments(grunts)
    pain = [fade(level(grunts[a:b], peak_db=-4, rms_db=-17), fout=0.05) for a, b in (segs[i] for i in (2, 3, 10, 15))]
    effect("hurt", [seq([(0, fx(X(hits % h), peak_db=-6, rms_db=-19), 1.0), (0.04, p, 0.8)])
                    for h, p in zip((4, 5, 6, 11), pain)])
    a, b = segs[1]
    effect("death", [fade(level(grunts[a:b], peak_db=-1, rms_db=-14), fout=0.3)])
    # doors and kicks
    effect("door_open", [fx(X(door % ("Open", i)), peak_db=-3, rms_db=-18) for i in (1, 2, 3)])
    effect("door_close", [fx(X(door % ("Close", i)), peak_db=-3, rms_db=-17) for i in (1, 2, 3)])
    effect("door_locked", [fx(X("DoorLockSounds/DoorLockSounds/LockedDoorHandleJiggle.wav"), peak_db=-3, rms_db=-18)])
    effect("kick", [fx(X(hits % i), peak_db=-1, rms_db=-14) for i in (9, 13)])
    # stairs: four footsteps going away
    steps = [fx(X(ken + "footstep%02d.ogg" % i), peak_db=-6) for i in range(10)]
    effect("stairs", [seq([(0.33 * k, lowpass(steps[(v * 4 + k) % 10], 4000 - 600 * k), 1 - 0.18 * k) for k in range(4)])
                      for v in range(2)])
    # the things you do with things
    effect("levelup", [fx(X("mousebyte_chimeyui/Chime_LevelUp.mp3"), peak_db=-4, rms_db=-18)])
    effect("eat", [fx(X("crunch_-_tito/crunch.%d.ogg" % i), peak_db=-4, rms_db=-18) for i in (1, 2, 3)])
    effect("drink", [seq([(0, fx(X(drink + "bottle-open-%02d.flac" % i), peak_db=-8), 1.0),
                          (0.35, fx(X(drink + "swallow-%02d.flac" % i), peak_db=-4, rms_db=-18), 1.0)])
                     for i in (1, 2, 3)])
    effect("pray", [fx(X("curemagic/Cure%d.wav" % i), peak_db=-5, rms_db=-20) for i in (1, 3)])
    effect("pickup", [fx(X(ken + s), peak_db=-6, rms_db=-20)
                      for s in ("cloth1.ogg", "cloth3.ogg", "handleSmallLeather.ogg", "beltHandle1.ogg")])
    effect("coins", [fx(X(ken + "handleCoins.ogg"), peak_db=-5, rms_db=-19),
                     fx(X(ken + "handleCoins2.ogg"), peak_db=-5, rms_db=-19),
                     fx(X(rpg + "inventory/coin.wav"), peak_db=-5, rms_db=-19)])

    # ambience loops (the game layers and crossfades them; src/tui_audio.c)
    loop("cave", load(src(cache, "dungeon_ambient_1_0.ogg")), rms_db=-24)
    loop("drips", load(src(cache, "atmosbasement.mp3_.flac")), rms_db=-26)
    loop("water", load(src(cache, "park_ambience_river.wav")), seconds=45, start=60, rms_db=-25)
    loop("fire", load(src(cache, "fire.wav")), rms_db=-24)
    loop("wind", load(src(cache, "windy_ambiance_0.ogg")), seconds=60, start=20, rms_db=-25)
    loop("rumble", load(src(cache, "deep_rumble.ogg")), seconds=50, start=10, rms_db=-24)
    loop("ether", load(src(cache, "underwater_or_space_engine_0.ogg")), seconds=50, start=10, rms_db=-27)
    loop("dread", load(src(cache, "ambient_horror.wav")), rms_db=-26)

    with open(os.path.join(OUT_FX, "CREDITS.txt"), "w") as f:
        f.write("Trimhack's sounds are recordings released into the public domain (CC0),\n"
                "from OpenGameArt (https://opengameart.org/content/<page>). Thank you:\n\n")
        for file, _sha, page, who in SOURCES:
            f.write("  %-36s %s\n" % (page, who))
        f.write("\nThey were trimmed, levelled and looped by tools/sounds/make_sounds.py.\n")
    print("effects:", len([f for f in os.listdir(OUT_FX) if f.endswith(".wav")]),
          "ambience:", len([f for f in os.listdir(OUT_AMB) if f.endswith(".ogg")]))


if __name__ == "__main__":
    main()
