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
    # NetHack 5.0's sound effects (package/sounds.txt's @lines)
    ("dog.7z", "ecee65b849048790e963952dd15c74889c89d7c948a629e041caa631886d7662", "dog-sounds", "pauliuw"),
    ("dog-growl.ogg", "75655fe1bb7415dcd5af93fee82224544bdb03580e710b35e7547388281ab3d5", "dog-growl", "bonebrah"),
    ("cat_mewfood.wav", "3550f080882b52e236c8810a353756b2e0395fb7dadf0aeface0a06893cd181f", "cat-purr-meow", "kerzoven"),
    ("cat_mewpurr.wav", "a58487959ee00c812f9f02ca822a668173bcf04a98c6dd98a902514a1d3994ea", "cat-purr-meow", "kerzoven"),
    ("kitten_mew-1.wav", "b9fd201358a8c9ff119e76a12938c093f9b291aaddc9d5610544a41f150c2dc0", "kitten-mew", "antumdeluge"),
    ("80-CC0-creature-SFX_0.zip", "5d4002eea42f278e76543bb36e8ddd2cb978588a13271984191d8228f5d26768", "80-cc0-creature-sfx", "rubberduck"),
    ("80-CC0-RPG-SFX_0.zip", "1c2f06ff4e8563b5b8b745b23cf213c1474142a69bb82bd8f5e10d9b3f7a7bbd", "80-cc0-rpg-sfx", "rubberduck"),
    ("100-CC0-SFX_0.zip", "a5c135878c132f1c59cca54e60061c296cd0ac27ad031ca2c41b8cd5cab3c706", "100-cc0-sfx", "rubberduck"),
    ("sfx_100_v2.zip", "0fc61b4494e2e893c0c015ced4877b3f689c7d84a48cb61daecd7ddb52db797b", "100-cc0-sfx-2", "rubberduck"),
    ("sfx_breaking_and_falling.zip", "e6ee04d91c5f4d30cfda1260d2c9d1faf96fda36319287215fbd07bcb1a80451", "75-cc0-breaking-falling-hit-sfx", "rubberduck"),
    ("water-splash-slime-sfx.zip", "7cd39abb49d4362a37ba18dc0e454c7dc1d08029d4e5b683149046bc237b2eba", "40-cc0-water-splash-slime-sfx", "rubberduck"),
    ("explosion_dull.flac", "a463ff6b4cc37321f646ddbe9ff326aef244dea33d3951bc2a833a27cc611bf9", "dull-explosion", "qubodup"),
    ("laugh-evil-1_0.ogg", "2662d484fd3f174145de1ac7527994d153b109ff8f1ee3ac83591beec58d62e4", "evil-laugh", "antumdeluge"),
    ("maniacal_laughter_pack_1.ogg", "1891b4b843738ee226950dd20b8f1a9bbbc0eaa7a2360c9d94c9cbfe7a21cf86", "maniacal-laughter-pack-1", "nocturnalvanguard"),
    ("steam_hisses.zip", "7dc5ae6f43ef0e9a47b8333e1e1508463cb64877ab06baa0259c643a9ab4677f", "steam-release-sounds", "bart"),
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
                unpack(local, d)


def unpack(archive, d):
    """7z if there is one, else Python's zipfile / py7zr"""
    import shutil
    if shutil.which("7z"):
        subprocess.run(["7z", "x", "-y", "-o" + d, archive], check=True, capture_output=True)
    elif archive.endswith(".zip"):
        import zipfile
        zipfile.ZipFile(archive).extractall(d)
    else:
        import py7zr
        py7zr.SevenZipFile(archive).extractall(d)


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


def punch(x, k=4.0, peak_db=-2.0):
    """soft-clipped (tanh): a spiky recording made fuller, so it carries on a small speaker"""
    x = x / max(1e-9, np.abs(x).max())
    return level(np.tanh(k * x) / np.tanh(k), peak_db=peak_db)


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

    # NetHack 5.0's own sound effects (package/sounds.txt maps se_<name> to these)
    cre = "80-CC0-creature-SFX_0/"
    rpg2 = "80-CC0-RPG-SFX_0/"
    bfh = "sfx_breaking_and_falling/bfh1_"
    wat = "water-splash-slime-sfx/"
    dog = "dog/Dog/"
    cut = lambda x, secs: fade(x[:int(secs * SR)], fout=0.25)
    effect("bark", [fx(X(dog + "Dog Bark%s.wav" % n), peak_db=-4, rms_db=-17) for n in ("", " 2", " 3")]
           + [fx(X(cre + "barking_01.ogg"), peak_db=-4, rms_db=-17)])
    effect("growl", [fx(src(cache, "dog-growl.ogg"), peak_db=-4, rms_db=-18)])
    sad = load(X(dog + "Sad Dog.wav"))
    whines = [ab for ab in segments(sad) if ab[1] - ab[0] > 0.35 * SR][:2]
    effect("whine", [fade(level(sad[a:b], peak_db=-5, rms_db=-19), fout=0.08) for a, b in whines])
    effect("howl", [fx(X(cre + "howl.ogg"), peak_db=-4, rms_db=-18)])
    effect("meow", [fx(src(cache, f), peak_db=-5, rms_db=-19)
                    for f in ("cat_mewfood.wav", "kitten_mew-1.wav", "cat_mewpurr.wav")])
    effect("splash", [punch(fx(X(wat + "splash_%02d.ogg" % i)), k=3, peak_db=-4) for i in (2, 3, 6)])
    effect("bubble", [fx(X(wat + "bubble_%02d.ogg" % i), peak_db=-6, rms_db=-20) for i in (1, 3)])
    effect("glass", [punch(fx(X(bfh + "glass_breaking_%02d.ogg" % i)), k=2.5, peak_db=-3) for i in (1, 2, 5)])
    effect("explosion", [punch(fx(X("100-CC0-SFX_0/explosion.ogg")), k=4, peak_db=-1),
                         seq([(0, fx(src(cache, "explosion_dull.flac"), peak_db=-1), 1.0),
                              (0.05, fx(X(bfh + "rock_falling_02.ogg"), peak_db=-6), 0.7)])])
    effect("rock", [punch(fx(X(bfh + "rock_%s.ogg" % n)), k=6, peak_db=-3)
                    for n in ("breaking_02", "falling_01", "falling_03")])
    effect("thunder", [cut(fx(X("sfx_100_v2/sfx100v2_thunder_01.ogg"), peak_db=-2, rms_db=-15), 3.0)])
    mani = load(src(cache, "maniacal_laughter_pack_1.ogg"))
    laughs = [ab for ab in segments(mani, min_gap=0.4, min_len=0.8) if (ab[1] - ab[0]) < 3.5 * SR][:2]
    effect("laugh", [fx(src(cache, "laugh-evil-1_0.ogg"), peak_db=-4, rms_db=-18)]
           + [fade(level(mani[a:b], peak_db=-4, rms_db=-18), fout=0.1) for a, b in laughs])
    effect("roar", [fx(X(cre + "roar_%02d.ogg" % i), peak_db=-3, rms_db=-16) for i in (1, 3)]
           + [fx(X(rpg2 + "creature_roar_01.ogg"), peak_db=-3, rms_db=-16)])
    effect("hiss", [cut(fx(X("steam_hisses/steam hisses - Marker #%d.wav" % i), peak_db=-6, rms_db=-20), 1.0)
                    for i in (1, 3)])
    effect("chain", [fx(X(rpg2 + "chain_%02d.ogg" % i), peak_db=-4, rms_db=-18) for i in (1, 2, 3)])
    effect("paper", [fx(X("100-CC0-SFX_0/paper_%02d.ogg" % i), peak_db=-6, rms_db=-20) for i in (1, 2, 3)])
    effect("cough", [fx(X(cre + "cough_%02d.ogg" % i), peak_db=-5, rms_db=-19) for i in (1, 2)])
    effect("squelch", [fx(X(rpg2 + "creature_slime_%02d.ogg" % i), peak_db=-5, rms_db=-19) for i in (1, 3, 4)])
    effect("grunt", [fx(X(cre + "grunt_%02d.ogg" % i), peak_db=-4, rms_db=-18) for i in (2, 3)])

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
        seen = set()
        for file, _sha, page, who in SOURCES:
            if page not in seen:
                seen.add(page)
                f.write("  %-36s %s\n" % (page, who))
        f.write("\nThey were trimmed, levelled and looped by tools/sounds/make_sounds.py.\n")
    print("effects:", len([f for f in os.listdir(OUT_FX) if f.endswith(".wav")]),
          "ambience:", len([f for f in os.listdir(OUT_AMB) if f.endswith(".ogg")]))


if __name__ == "__main__":
    main()
