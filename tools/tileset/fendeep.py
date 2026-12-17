#!/usr/bin/env python3
"""Fendeep: Trimhack's own painted tileset. Makes fendeep.bmp, 32x32 tiles
in NetHack's tile order (the order of win/share/{monsters,objects,other}.txt,
the same as nhtiles.bmp), 40 to a row.

usage: fendeep.py NETHACK_DIR DATA_TXT OUT.bmp [PREVIEW.png]
  NETHACK_DIR  the NetHack source (for the tile lists and the classic tiles)
  DATA_TXT     the output of dumpdata (object and monster tables)

Terrain tiles are opaque. Objects, monsters, traps and effects are painted
over a transparent ground and saved with magenta (255,0,255) where the
ground shows through: the game draws the floor first, then these over it.
Monsters are painted by monsters.py from NetHack's monster table. Anything
not painted is NetHack's classic tile, repainted in Fendeep's palette and grain.
"""
import math
import random
import re
import sys
import zlib

from PIL import Image, ImageChops, ImageDraw, ImageFilter

import monsters
import sample_fae as F
from sample_fae import BIG, S, T, Painter, mul, mute

KEY = (255, 0, 255)
PER_ROW = 40

# NetHack's colours (CLR_BLACK..CLR_WHITE), muted for paint
NHCOL = [mute(c, 0.75) for c in [
    (52, 48, 56), (150, 46, 40), (70, 120, 56), (122, 88, 52), (56, 72, 140), (128, 60, 124),
    (52, 120, 128), (150, 148, 140), (150, 148, 140), (200, 120, 50), (110, 170, 80),
    (210, 186, 80), (100, 130, 200), (190, 100, 180), (110, 180, 186), (226, 222, 210)]]

STEEL = (150, 154, 156)
STEEL_L = (204, 208, 206)
IRON = (92, 94, 98)
WOOD = (122, 88, 56)
WOOD_D = (86, 60, 40)
LEATHER = (112, 78, 50)
CLOTH = (120, 104, 84)
GOLD = (196, 160, 72)
SILVER = (196, 198, 202)
BONE = (214, 200, 168)
PAPER = (210, 196, 160)
GLASS = (120, 136, 136)
FLESH = (150, 84, 70)
DARK = (24, 18, 16)

# NetHack's materials (objclass.h) as paint
MAT = {1: (120, 100, 70), 2: (150, 110, 80), 3: FLESH, 4: PAPER, 5: CLOTH, 6: LEATHER, 7: WOOD,
       8: BONE, 9: (190, 180, 160), 10: STEEL, 11: STEEL, 12: (170, 110, 70), 13: SILVER,
       14: GOLD, 15: (210, 214, 216), 16: (140, 150, 154), 17: GLASS, 18: (170, 190, 200),
       19: GLASS, 20: (150, 146, 140), 21: (130, 126, 120)}


def col(i):
    return NHCOL[i % 16] if i is not None else NHCOL[7]


# ---------------------------------------------------------------- tile lists
def read_tiles(path):
    """[(name, 16x16 RGB rows)] from a win/share tile text file"""
    tiles, pal, name, rows = [], {}, None, []
    for line in open(path):
        line = line.rstrip("\n")
        m = re.match(r"^(\S+) = \((\d+), (\d+), (\d+)\)", line)
        if m:
            pal[m.group(1)] = tuple(int(m.group(i)) for i in (2, 3, 4))
            continue
        m = re.match(r"# tile \d+ \((.*)\)", line)
        if m:
            name, rows = m.group(1), []
            continue
        if name is not None and line.startswith("{"):
            continue
        if name is not None and line.startswith("}"):
            tiles.append((name, [[pal.get(ch, (0, 0, 0)) for ch in r] for r in rows]))
            name = None
            continue
        if name is not None and line.strip() and not line.startswith("#"):   # 5.0 has #_ notes
            rows.append(line.strip())
    return tiles


def read_data(path):
    objs, mons = {}, []
    for line in open(path):
        line = line.rstrip("\n")
        if line.startswith("O "):
            _, i, cls, mat, c, sub, rest = line.split(" ", 6)
            name, descr = rest.split("|")
            objs.setdefault(name, dict(cls=int(cls), mat=int(mat), color=int(c), sub=int(sub),
                                       name=name, descr=descr, idx=int(i)))
        elif line.startswith("M "):
            _, i, let, c, size, name = line.split(" ", 5)
            male = female = name
            sex = "-"
            if "|" in name:   # NetHack 5.0: neutral|male|female|sex
                name, male, female, sex = name.split("|")
                male, female = male or name, female or name
            mons.append(dict(cls=int(let), color=int(c), size=int(size), name=name,
                             male=male, female=female, sex=sex))
    return objs, mons


# ---------------------------------------------------------------- finishing
def keyed(rgba):
    """an RGBA tile to RGB with the magenta key where it is see-through"""
    out = Image.new("RGB", rgba.size, KEY)
    dark = Image.new("RGB", rgba.size, DARK)
    a = rgba.split()[3]
    solid = Image.composite(rgba.convert("RGB"), dark, a)
    mask = a.point(lambda v: 255 if v >= 90 else 0)
    out.paste(solid, (0, 0), mask)
    return out


def classic(rows, seed=0):
    """NetHack's own 16x16 tile, painted over: Fendeep's palette and grain.
    Its black background becomes see-through."""
    img = Image.new("RGBA", (16, 16))
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c == (0, 0, 0) or c == (71, 108, 108):
                img.putpixel((x, y), (0, 0, 0, 0))
            else:
                img.putpixel((x, y), mute(c, 0.72) + (255,))
    big = img.resize((BIG, BIG), Image.NEAREST)
    return F.watercolour(big, seed)


# ---------------------------------------------------------------- terrain
def opaque(fn, *a, **k):
    t = fn(*a, **k)
    if t.mode == "RGBA":
        bg = Image.new("RGBA", t.size, DARK + (255,))
        bg.alpha_composite(t)
        t = bg
    return t.convert("RGB")


def on_floor(painted, seed, dark=False):
    f = F.floor(seed)
    if dark:
        f = ImageChops.multiply(f.convert("RGB"), Image.new("RGB", f.size, (120, 120, 130))).convert("RGBA")
    f.alpha_composite(painted)
    return f.convert("RGB")


def stone_wall(seed, kind="dungeon"):
    """dressed stone; the Mines rough rock, Gehennom with embers in the
    cracks, Ludios fine-cut, Sokoban neat blocks"""
    p = Painter(seed)
    pal = {"dungeon": [(84, 82, 76), (96, 92, 84), (74, 74, 72)],
           "mine": [(98, 80, 60), (84, 68, 52), (110, 92, 68)],
           "gehennom": [(64, 40, 36), (52, 34, 32), (76, 46, 40)],
           "knox": [(116, 112, 100), (128, 124, 110), (104, 100, 92)],
           "sokoban": [(78, 88, 104), (88, 98, 112), (70, 80, 96)]}[kind]
    gap = {"gehennom": (150, 60, 30), "mine": (40, 30, 24)}.get(kind, (36, 30, 26))
    p.d.rectangle([0, 0, BIG, BIG], fill=gap)
    if kind == "mine":
        for _ in range(9):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), p.r.uniform(5, 9), p.r.uniform(4, 7),
                   p.r.choice(pal), 0.3)
    else:
        bh = 8 if kind != "sokoban" else 8
        for row in range(5):
            for c in range(4):
                x = c * 11 + (5 if row % 2 else 0) - 5 + p.r.uniform(-0.6, 0.6)
                y = row * bh
                w = 5.3 if kind != "knox" else 5.5
                p.blob(x + 5, y + 4, w, 3.5, p.r.choice(pal), 0.06 if kind in ("knox", "sokoban") else 0.14)
    if kind == "dungeon":
        if p.r.random() < 0.5:
            x = p.r.uniform(4, 28)
            p.limb([(x, -1), (x + p.r.uniform(-3, 3), 12), (x + p.r.uniform(-4, 4), 26)], 1.4, 0.5,
                   mul(F.BARK, 0.8))
        for _ in range(3):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), 1.2, 0.8,
                   p.r.choice([F.MOSS, mul(F.OCHRE, 0.8)]), 0.4, shade=False)
    if kind == "gehennom":
        for _ in range(4):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), 0.8, 0.5, (230, 120, 50), 0.3, shade=False)
    if kind == "knox":
        for _ in range(2):
            p.blob(p.r.uniform(2, 30), p.r.uniform(2, 30), 0.9, 0.6, GOLD, 0.2, shade=False)
    out = p.finish(seed)
    bg = Image.new("RGBA", (T, T), gap + (255,))
    bg.alpha_composite(out)
    return bg.convert("RGB")


def ground(seed, kind):
    """floors that are not flagstone"""
    p = Painter(seed)
    if kind == "corridor":
        p.d.rectangle([0, 0, BIG, BIG], fill=(52, 44, 36))
        for _ in range(9):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), p.r.uniform(2, 5), p.r.uniform(1.5, 3),
                   p.r.choice([(66, 56, 44), (58, 50, 40), (72, 62, 48)]), 0.4, shade=False)
        for _ in range(4):
            p.blob(p.r.uniform(2, 30), p.r.uniform(2, 30), 0.9, 0.6, (96, 92, 84), 0.2)
    elif kind == "stone":
        p.d.rectangle([0, 0, BIG, BIG], fill=(8, 7, 7))
    elif kind in ("pool", "water"):
        deep = kind == "water"
        p.d.rectangle([0, 0, BIG, BIG], fill=(30, 50, 58) if deep else (44, 70, 76))
        for _ in range(6):
            y = p.r.uniform(2, 30)
            x = p.r.uniform(-2, 24)
            p.limb([(x, y), (x + 4, y - 0.6), (x + 8, y)], 0.7, 0.7, (90, 126, 130), shade=False)
    elif kind == "ice":
        p.d.rectangle([0, 0, BIG, BIG], fill=(170, 196, 204))
        for _ in range(4):
            x, y = p.r.uniform(0, 32), p.r.uniform(0, 32)
            p.limb([(x, y), (x + p.r.uniform(-8, 8), y + p.r.uniform(-8, 8))], 0.5, 0.3,
                   (120, 150, 164), shade=False)
        p.blob(10, 9, 5, 2, (214, 230, 236), 0.3, shade=False)
    elif kind == "lava":
        p.d.rectangle([0, 0, BIG, BIG], fill=(110, 30, 16))
        for _ in range(10):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), p.r.uniform(2, 5), p.r.uniform(1.5, 3),
                   p.r.choice([(210, 90, 30), (240, 150, 50), (150, 40, 20)]), 0.4, shade=False)
        for _ in range(5):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), 2.5, 1.6, (40, 22, 18), 0.4)
    elif kind == "air":
        p.d.rectangle([0, 0, BIG, BIG], fill=(150, 176, 196))
        for _ in range(3):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), 7, 2.4, (200, 214, 224), 0.4, shade=False)
    elif kind == "cloud":
        p.d.rectangle([0, 0, BIG, BIG], fill=(110, 116, 120))
        for _ in range(6):
            p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), 6, 4, (160, 164, 166), 0.4, shade=False)
    img = p.img
    grain = Image.effect_noise(img.size, 36).filter(ImageFilter.GaussianBlur(4))
    rgb = ImageChops.overlay(img.convert("RGB"), Image.merge("RGB", (grain,) * 3))
    return rgb.filter(ImageFilter.GaussianBlur(2)).resize((T, T), Image.LANCZOS)


def feature(name, seed, altar=(160, 152, 136)):
    """the furniture of the dungeon, painted over a transparent ground"""
    p = Painter(seed)
    if name == "staircase up":
        for i in range(5):
            w = 11 - i * 1.4
            p.blob(16, 26 - i * 4.5, w, 2.4, mul((120, 112, 100), 1 + i * 0.05), 0.05)
        p.limb([(5, 28), (9, 6)], 1.2, 1.2, IRON)
        p.limb([(27, 28), (23, 6)], 1.2, 1.2, IRON)
    elif name == "staircase down":
        p.blob(16, 17, 13, 11, (14, 10, 10), 0.1)
        for i in range(4):
            p.blob(16, 9 + i * 4.2, 10 - i * 2, 1.8, (110 - i * 18, 100 - i * 18, 90 - i * 16), 0.06)
    elif name in ("ladder up", "ladder down"):
        if name == "ladder down":
            p.blob(16, 18, 11, 9, (14, 10, 10), 0.1)
        p.limb([(10, 31), (10, 1)], 1.6, 1.6, WOOD)
        p.limb([(22, 31), (22, 1)], 1.6, 1.6, WOOD)
        for y in range(4, 31, 5):
            p.limb([(10, y), (22, y)], 1.2, 1.2, WOOD_D)
    elif name == "altar":
        p.poly([(5, 28), (6, 14), (26, 14), (27, 28)], (130, 124, 112))
        p.poly([(4, 15), (16, 11), (28, 15), (16, 18)], altar)
        for x in (10, 22):
            p.limb([(x, 14), (x, 8)], 1.6, 1.4, BONE)
            p.blob(x, 6.6, 0.9, 1.6, (240, 190, 90), 0.2, shade=False)
    elif name == "grave":
        p.blob(16, 25, 11, 4, (64, 56, 44), 0.2)
        p.poly([(10, 24), (10, 9), (16, 5), (22, 9), (22, 24)], (120, 118, 110))
        p.limb([(16, 9), (16, 19)], 1, 1, (80, 78, 74), shade=False)
        p.limb([(13, 12), (19, 12)], 1, 1, (80, 78, 74), shade=False)
        p.blob(12, 22, 2.5, 1.4, F.MOSS, 0.3)
    elif name == "throne":
        p.poly([(8, 30), (8, 4), (12, 1), (20, 1), (24, 4), (24, 30)], (110, 70, 54))
        p.poly([(6, 30), (6, 17), (26, 17), (26, 30)], (128, 84, 62))
        p.poly([(10, 17), (10, 6), (22, 6), (22, 17)], (120, 40, 40))
        for x in (8, 24):
            p.blob(x, 4, 1.4, 1.4, GOLD, 0.1)
    elif name == "sink":
        p.blob(16, 18, 11, 8, (140, 140, 136), 0.06)
        p.blob(16, 17, 8, 5, (70, 96, 100), 0.06)
        p.limb([(16, 6), (16, 11)], 1.6, 1.4, STEEL)
    elif name == "fountain":
        return F.fountain(seed)
    elif name == "tree":
        p.limb([(16, 31), (15, 22), (17, 14)], 6, 3, (90, 66, 46))
        p.limb([(15, 24), (8, 18), (5, 12)], 2.4, 1, (90, 66, 46))
        p.limb([(17, 20), (24, 14), (27, 9)], 2.4, 1, (90, 66, 46))
        for _ in range(9):
            p.blob(p.r.uniform(6, 26), p.r.uniform(3, 15), p.r.uniform(3, 6), p.r.uniform(2.5, 5),
                   p.r.choice([F.MOSS, mul(F.MOSS, 0.8), F.OLIVE]), 0.3)
    elif name == "iron bars":
        for x in range(4, 31, 6):
            p.limb([(x, 0), (x, 32)], 1.8, 1.8, IRON)
        for y in (6, 26):
            p.limb([(0, y), (32, y)], 1.6, 1.6, IRON)
    elif "door" in name or "drawbridge" in name:
        return door_like(name, seed)
    return p.finish(seed)


def door_like(name, seed):
    p = Painter(seed)
    vertical = name.startswith("vertical")
    if name == "no door":
        p.poly([(2, 0), (6, 0), (6, 32), (2, 32)], (100, 96, 88))
        p.poly([(26, 0), (30, 0), (30, 32), (26, 32)], (100, 96, 88))
        return p.finish(seed)
    if "drawbridge" in name:
        if "open" in name:
            for i in range(6):
                if vertical:
                    p.poly([(2 + i * 5, 0), (6.4 + i * 5, 0), (6.4 + i * 5, 32), (2 + i * 5, 32)], mul(WOOD, 0.9 + 0.05 * (i % 2)))
                else:
                    p.poly([(0, 2 + i * 5), (32, 2 + i * 5), (32, 6.4 + i * 5), (0, 6.4 + i * 5)], mul(WOOD, 0.9 + 0.05 * (i % 2)))
        else:
            p.poly([(1, 1), (31, 1), (31, 31), (1, 31)], WOOD_D)
            for k in (8, 16, 24):
                p.limb([(k, 1), (k, 31)] if not vertical else [(1, k), (31, k)], 0.8, 0.8, mul(WOOD_D, 0.7))
            p.limb([(4, 4), (28, 28)], 1.2, 1.2, IRON)
            p.limb([(28, 4), (4, 28)], 1.2, 1.2, IRON)
        return p.finish(seed)
    is_open = "open" in name
    if not is_open:   # a closed plank door filling the doorway
        if vertical:
            p.poly([(9, 1), (23, 1), (23, 31), (9, 31)], WOOD)
            for y in (8, 16, 24):
                p.limb([(9, y), (23, y)], 0.6, 0.6, WOOD_D, shade=False)
            p.d.ellipse([18 * S, 14 * S, 21 * S, 18 * S], outline=IRON, width=int(0.8 * S))
        else:
            p.poly([(1, 9), (31, 9), (31, 23), (1, 23)], WOOD)
            for x in (8, 16, 24):
                p.limb([(x, 9), (x, 23)], 0.6, 0.6, WOOD_D, shade=False)
            p.d.ellipse([14 * S, 17 * S, 18 * S, 20 * S], outline=IRON, width=int(0.8 * S))
    else:            # swung open: the door against the frame
        if vertical:
            p.poly([(9, 2), (12, 2), (12, 30), (9, 30)], WOOD)
            p.poly([(20, 0), (23, 0), (23, 32), (20, 32)], (100, 96, 88))
        else:
            p.poly([(2, 9), (30, 9), (30, 12), (2, 12)], WOOD)
            p.poly([(0, 20), (32, 20), (32, 23), (0, 23)], (100, 96, 88))
    return p.finish(seed)


TRAPS = {}


def trap(name, seed):
    """traps drawn over the ground: what you would see on the floor"""
    p = Painter(seed)
    n = name
    if n in ("arrow trap", "dart trap"):
        for x in (9, 16, 23):
            p.blob(x, 16, 1.4, 4, (30, 24, 20), 0.1, shade=False)
        p.limb([(6, 26), (22, 8)], 1, 0.7, WOOD)
        p.poly([(21, 6), (26, 5), (24, 10)], STEEL)
    elif n == "falling rock trap":
        for (x, y, r) in ((12, 10, 4), (20, 14, 3), (15, 22, 5)):
            p.blob(x, y, r, r * 0.8, (120, 114, 104), 0.2)
    elif n == "squeaky board":
        for i in range(4):
            p.poly([(4, 6 + i * 5.5), (28, 5 + i * 5.5), (28, 9.6 + i * 5.5), (4, 10.6 + i * 5.5)], mul(WOOD, 0.85 + 0.06 * (i % 2)))
    elif n == "bear trap":
        p.d.ellipse([7 * S, 9 * S, 25 * S, 25 * S], outline=IRON, width=int(1.6 * S))
        for a in range(0, 360, 30):
            x, y = 16 + math.cos(math.radians(a)) * 9, 17 + math.sin(math.radians(a)) * 8
            p.poly([(x, y), (16 + (x - 16) * 0.6, 17 + (y - 17) * 0.6 - 0.8), (16 + (x - 16) * 0.6, 17 + (y - 17) * 0.6 + 0.8)], STEEL_L)
    elif n == "land mine":
        p.blob(16, 18, 7, 4, (70, 70, 66), 0.08)
        p.blob(16, 16, 2, 1.2, (150, 40, 30), 0.1)
    elif n == "rolling boulder trap":
        p.blob(16, 16, 10, 10, (124, 118, 108), 0.12)
        p.limb([(6, 28), (26, 28)], 0.8, 0.8, (60, 50, 40), shade=False)
    elif n == "sleeping gas trap":
        for x in (10, 16, 22):
            p.blob(x, 22, 1.4, 0.8, (30, 24, 20), 0.1, shade=False)
            p.blob(x + 1, 13, 3, 5, (150, 120, 170), 0.4, shade=False)
    elif n == "rust trap":
        p.blob(16, 20, 8, 4, (90, 60, 44), 0.3, shade=False)
        for x in (12, 17, 21):
            p.blob(x, 10 + (x % 3), 1, 1.8, (110, 140, 150), 0.1)
    elif n == "fire trap":
        p.blob(16, 24, 6, 2, (40, 30, 26), 0.2)
        p.poly([(10, 24), (13, 10), (16, 4), (19, 11), (22, 24)], (210, 100, 40))
        p.poly([(13, 24), (15, 14), (16, 9), (18, 15), (19, 24)], (240, 190, 90))
    elif n in ("pit", "spiked pit", "hole", "trap door"):
        if n == "trap door":
            p.poly([(6, 6), (26, 6), (26, 26), (6, 26)], WOOD_D)
            p.d.rectangle([6 * S, 6 * S, 26 * S, 26 * S], outline=IRON, width=int(1.2 * S))
            p.blob(22, 16, 1.2, 1.2, IRON, 0.1)
        else:
            p.blob(16, 17, 12 if n != "hole" else 9, 10 if n != "hole" else 8, (16, 12, 10), 0.18)
            p.blob(16, 12, 10, 3, (60, 46, 36), 0.2)
            if n == "spiked pit":
                for x in (9, 13, 17, 21):
                    p.poly([(x, 24), (x + 1.5, 15), (x + 3, 24)], STEEL)
    elif n in ("teleportation trap", "level teleporter", "magic portal", "anti-magic field",
               "polymorph trap", "magic trap"):
        c = {"teleportation trap": (150, 100, 190), "level teleporter": (210, 130, 60),
             "magic portal": (140, 200, 200), "anti-magic field": (110, 110, 120),
             "polymorph trap": (110, 170, 90), "magic trap": (220, 190, 90)}[n]
        p.d.ellipse([4 * S, 6 * S, 28 * S, 28 * S], outline=c, width=int(1.2 * S))
        p.d.ellipse([8 * S, 10 * S, 24 * S, 24 * S], outline=mul(c, 0.8), width=int(0.7 * S))
        for a in range(0, 360, 45):
            x, y = 16 + math.cos(math.radians(a)) * 10, 17 + math.sin(math.radians(a)) * 9
            p.blob(x, y, 0.9, 0.9, c, 0.1, shade=False)
        if n == "magic portal":
            for k in range(30):
                a = k * 0.5
                r = k * 0.32
                p.blob(16 + math.cos(a) * r, 17 + math.sin(a) * r * 0.9, 0.7, 0.7, (200, 230, 230), 0.1, shade=False)
        if n == "polymorph trap":
            for k, cc in enumerate([(200, 90, 80), (90, 140, 200), (210, 190, 80)]):
                p.blob(12 + k * 4, 17, 1.6, 1.6, cc, 0.2)
    elif n == "web":
        for a in range(0, 360, 45):
            p.limb([(16, 16), (16 + math.cos(math.radians(a)) * 16, 16 + math.sin(math.radians(a)) * 16)], 0.4, 0.4, (210, 210, 200), shade=False)
        for r in (4, 8, 12):
            pts = [(16 + math.cos(math.radians(a)) * r, 16 + math.sin(math.radians(a)) * r) for a in range(0, 405, 45)]
            p.limb(pts, 0.35, 0.35, (210, 210, 200), shade=False)
    elif n == "statue trap":
        p.blob(16, 28, 7, 2, (110, 106, 100), 0.1)
        p.blob(16, 18, 5, 9, (150, 146, 138), 0.15)
        p.blob(16, 7, 3.4, 3.6, (160, 156, 148), 0.1)
    elif n == "vibrating square":
        p.poly([(7, 7), (25, 7), (25, 25), (7, 25)], (150, 70, 170))
        p.poly([(11, 11), (21, 11), (21, 21), (11, 21)], (210, 140, 220))
    else:
        return None
    return p.finish(seed)


# ---------------------------------------------------------------- effects
ZAPCOL = [(200, 210, 240), (230, 120, 40), (210, 236, 246), (160, 110, 200), (40, 36, 40),
          (250, 240, 170), (120, 190, 70), (190, 210, 60)]   # missile fire cold sleep death lightning gas acid


def beam(color, direction, width=3.0, glow=True):
    """a beam crossing the tile: | - \\ /"""
    p = Painter(0)
    pts = {0: [(16, -1), (16, 33)], 1: [(-1, 16), (33, 16)], 2: [(-1, -1), (33, 33)],
           3: [(33, -1), (-1, 33)]}[direction]
    if glow:
        p.limb(pts, width * 2.4, width * 2.4, mul(color, 0.7), shade=False)
    p.limb(pts, width, width, color, shade=False)
    p.limb(pts, width * 0.35, width * 0.35, mul(color, 1.3), shade=False)
    img = p.img.filter(ImageFilter.GaussianBlur(S * 0.6))
    return img.resize((T, T), Image.LANCZOS)


def blast(color, part, seed):
    """one of the nine tiles of a 3x3 explosion"""
    big = Image.new("RGBA", (BIG * 3, BIG * 3), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    r = random.Random(seed)
    cx = cy = BIG * 1.5
    for k in range(70):
        a = r.uniform(0, 2 * math.pi)
        dist = r.uniform(0, BIG * 1.35) * (k / 70) ** 0.6
        x, y = cx + math.cos(a) * dist, cy + math.sin(a) * dist
        rad = r.uniform(BIG * 0.12, BIG * 0.32) * (1.2 - dist / (BIG * 1.5))
        c = mul(color, r.uniform(0.7, 1.25))
        d.ellipse([x - rad, y - rad, x + rad, y + rad], fill=c + (220,))
    big = big.filter(ImageFilter.GaussianBlur(S * 1.2))
    px, py = part % 3, part // 3
    tile = big.crop((px * BIG, py * BIG, (px + 1) * BIG, (py + 1) * BIG))
    return tile.resize((T, T), Image.LANCZOS)


def fleshy(part, seed):
    """the inside of something that has swallowed you: 8 tiles around you"""
    p = Painter(seed)
    p.d.rectangle([0, 0, BIG, BIG], fill=(96, 40, 44))
    for _ in range(8):
        p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), p.r.uniform(3, 7), p.r.uniform(2, 5),
               p.r.choice([(130, 56, 60), (110, 46, 52), (150, 76, 76)]), 0.35)
    for _ in range(4):
        x = p.r.uniform(0, 32)
        p.limb([(x, 0), (x + p.r.uniform(-6, 6), 32)], 1, 0.6, (150, 60, 90))
    return p.finish(seed)


POSITIONS = ["top left", "top center", "top right", "middle left", "middle center", "middle right",
             "bottom left", "bottom center", "bottom right"]
WALLPARTS = {"vertical": "vertical wall", "horizontal": "horizontal wall", "tlcorn": "top left corner wall",
             "trcorn": "top right corner wall", "blcorn": "bottom left corner wall",
             "brcorn": "bottom right corner wall", "cross wall": "cross wall", "tuwall": "tuwall",
             "tdwall": "tdwall", "tlwall": "tlwall", "trwall": "trwall"}
ALTARCOL = {"unaligned": (150, 146, 140), "chaotic": (170, 70, 60), "neutral": (110, 150, 90),
            "lawful": (210, 200, 160), "other": (130, 110, 170)}


def other_tile_nh5(name, seed, classic_rows):
    """NetHack 5.0's names for the map tiles, and the tiles 3.6.7 doesn't have.
    None: the name is the same as 3.6.7's"""
    if name in ("stone", "unexplored", "nothing"):
        return ground(seed, "stone")
    m = re.match(r"(main|mines|gehennom|knox|sokoban) walls (.*)", name)
    if m:
        return stone_wall(seed, {"main": "dungeon", "mines": "mine"}.get(m.group(1), m.group(1)))
    m = re.match(r"engraving in a (room|corridor)", name)
    if m:
        under = F.floor(seed).convert("RGBA") if m.group(1) == "room" else other_tile("lit corridor", seed, classic_rows).convert("RGBA")
        under.alpha_composite(engraving(seed))
        return under.convert("RGB")
    m = re.match(r"branch (staircase|ladder) (up|down)", name)
    if m:
        # the stairs to another branch: the same steps, a lamp beside them
        t = feature("%s %s" % m.groups(), seed)
        p = Painter(seed + 1)
        p.blob(27, 6, 1.6, 2.2, (240, 190, 90), 0.2, shade=False)
        p.limb([(27, 8), (27, 13)], 0.8, 0.8, IRON)
        t.alpha_composite(p.finish(seed + 1))
        return on_floor(t, seed)
    m = re.match(r"(\w+) altar", name)
    if m and m.group(1) in ALTARCOL:
        return on_floor(feature("altar", seed, ALTARCOL[m.group(1)]), seed)
    if name == "wall of lava":
        lava = ground(seed, "lava")
        return ImageChops.multiply(lava, Image.new("RGB", lava.size, (200, 150, 140)))
    m = re.match(r"\w+(?: \w+)? zap (\d) (\d)", name)
    if m:
        return keyed(beam(ZAPCOL[int(m.group(1)) - 1], int(m.group(2))))
    m = re.match(r"explosion (\w+) (.+)", name)
    if m and m.group(2) in POSITIONS:
        c = {"dark": (70, 50, 96), "noxious": (110, 150, 60), "muddy": (130, 100, 60), "wet": (90, 140, 190),
             "magical": (170, 110, 210), "fiery": (230, 120, 40), "frosty": (200, 226, 240)}[m.group(1)]
        return keyed(blast(c, POSITIONS.index(m.group(2)), zlib.crc32(m.group(1).encode()) & 0xffff))
    if name in ("trapped door", "trapped chest"):
        return keyed(classic(classic_rows, seed))
    return None


def engraving(seed):
    """words scratched into the ground"""
    p = Painter(seed)
    r = p.r
    for row in range(3):
        x = r.uniform(4, 8)
        y = 10 + row * 6
        while x < 26:
            w = r.uniform(2, 5)
            p.limb([(x, y + r.uniform(-0.5, 0.5)), (x + w, y + r.uniform(-0.5, 0.5))], 0.7, 0.6,
                   (40, 34, 30), shade=False)
            x += w + r.uniform(1.2, 2.5)
    return p.finish(seed)


def other_tile(name, seed, classic_rows):
    t = other_tile_nh5(name, seed, classic_rows)
    if t is not None:
        return t
    if name in ("dark part of a room",) and seed == 0:
        return ground(seed, "stone")
    walls = {"vertical wall", "horizontal wall", "top left corner wall", "top right corner wall",
             "bottom left corner wall", "bottom right corner wall", "cross wall", "tuwall", "tdwall",
             "tlwall", "trwall"}
    if name in walls:
        return stone_wall(seed)
    m = re.match(r"sub (\w+) walls \d+", name)
    if m:
        return stone_wall(seed, m.group(1))
    if name == "floor of a room":
        return F.floor(seed).convert("RGB")
    if name == "dark part of a room":
        f = F.floor(seed).convert("RGB")
        return ImageChops.multiply(f, Image.new("RGB", f.size, (110, 110, 124)))
    if name == "corridor":
        g = ground(seed, "corridor")
        return ImageChops.multiply(g, Image.new("RGB", g.size, (150, 150, 160)))
    if name == "lit corridor":
        return ground(seed, "corridor")
    for k in ("pool", "water", "ice", "air", "cloud"):
        if name == k:
            return ground(seed, k)
    if name == "molten lava":
        return ground(seed, "lava")
    feats = {"staircase up", "staircase down", "ladder up", "ladder down", "altar", "grave", "throne",
             "sink", "fountain", "tree", "iron bars", "no door"}
    if name in feats or "door" in name:
        return on_floor(feature(name, seed), seed)
    if "drawbridge" in name:
        under = ground(seed, "water").convert("RGBA") if "open" not in name else F.floor(seed)
        under.alpha_composite(door_like(name, seed))
        return under.convert("RGB")
    t = trap(name, seed)
    if t is not None:
        return keyed(t)
    m = re.match(r"zap (\d) (\d)", name)
    if m:
        return keyed(beam(ZAPCOL[int(m.group(1))], int(m.group(2))))
    beams = {"vertical beam": 0, "horizontal beam": 1, "left slant beam": 2, "right slant beam": 3}
    if name in beams:
        return keyed(beam((220, 220, 210), beams[name]))
    if name == "dig beam":
        return keyed(beam((150, 120, 90), 0, 4))
    if name == "flash beam":
        return keyed(beam((250, 250, 230), 0, 6))
    m = re.match(r"explosion (\w+) (\d)", name)
    if m:
        c = {"noxious": (110, 150, 60), "muddy": (130, 100, 60), "wet": (90, 140, 190),
             "magical": (170, 110, 210), "fiery": (230, 120, 40), "frosty": (200, 226, 240)}[m.group(1)]
        return keyed(blast(c, int(m.group(2)), zlib.crc32(m.group(1).encode()) & 0xffff))
    if name.startswith("explosion "):
        return keyed(blast((230, 120, 40), ["top left", "top centre", "top right", "middle left",
                                            "middle center", "middle right", "bottom left",
                                            "bottom center", "bottom right"].index(name[10:]), 7))
    if name.startswith("swallow"):
        return fleshy(name, seed).convert("RGB")
    m = re.match(r"warning (\d)", name)
    if m:
        p = Painter(seed)
        c = [(230, 230, 220), (230, 160, 170), (220, 90, 80), (200, 50, 50), (170, 70, 180), (220, 80, 220)][int(m.group(1))]
        p.blob(16, 16, 3 + int(m.group(1)) * 0.8, 3 + int(m.group(1)) * 0.8, c, 0.15)
        return keyed(p.finish(seed))
    if name in ("shield1", "shield2", "shield3", "shield4"):
        p = Painter(seed)
        for _ in range(7):
            p.blob(p.r.uniform(6, 26), p.r.uniform(6, 26), 1.2, 1.2, (230, 230, 250), 0.1, shade=False)
        return keyed(p.finish(seed))
    if name == "poison cloud":
        p = Painter(seed)
        for _ in range(6):
            p.blob(p.r.uniform(6, 26), p.r.uniform(6, 26), 6, 4, (110, 150, 70), 0.4, shade=False)
        return keyed(p.finish(seed))
    if name in ("boom left", "boom right"):
        p = Painter(seed)
        p.limb([(8, 24), (16, 8), (24, 24)] if name == "boom left" else [(8, 8), (16, 24), (24, 8)], 2.2, 2.2, WOOD)
        return keyed(p.finish(seed))
    if name == "valid position":
        p = Painter(seed)
        p.d.rectangle([2 * S, 2 * S, 30 * S, 30 * S], outline=(220, 200, 120), width=int(1.2 * S))
        return keyed(p.img.resize((T, T), Image.LANCZOS))
    return keyed(classic(classic_rows, seed))


# ---------------------------------------------------------------- objects
def k(words, text):
    return any(w in text for w in words)


def draw_weapon(p, o):
    n = o["name"]
    metal = MAT.get(o["mat"], STEEL)
    hi = mul(metal, 1.25)
    if k(("arrow", "ya", "crossbow bolt"), n):
        for dx in (-3, 0, 3):
            p.limb([(6 + dx, 27), (24 + dx, 6)], 0.9, 0.9, WOOD, shade=False)
            p.poly([(23 + dx, 4), (27 + dx, 4), (25 + dx, 9)], metal)
            p.poly([(5 + dx, 25), (8 + dx, 30), (8.6 + dx, 26)], (200, 196, 180))
    elif n in ("dart",):
        p.limb([(8, 24), (22, 10)], 1, 1, metal)
        p.poly([(6, 22), (10, 28), (10, 24)], (170, 50, 40))
    elif "shuriken" in n:
        for a in range(0, 360, 90):
            r = math.radians(a)
            p.poly([(16, 16), (16 + math.cos(r) * 11, 16 + math.sin(r) * 11), (16 + math.cos(r + 0.6) * 4, 16 + math.sin(r + 0.6) * 4)], metal)
        p.blob(16, 16, 2, 2, IRON, 0.1)
    elif n == "boomerang":
        p.limb([(6, 22), (14, 9), (26, 12)], 2.6, 2.6, WOOD)
    elif k(("spear", "javelin", "trident", "lance"), n):
        p.limb([(6, 28), (24, 7)], 1.4, 1.4, WOOD)
        if "trident" in n:
            for d in (-3, 0, 3):
                p.limb([(23 + d * 0.7, 8 + d * 0.7), (27 + d * 0.7, 2 + d * 0.7)], 0.9, 0.9, metal)
        else:
            p.poly([(22, 9), (28, 2), (26, 10)] if "lance" not in n else [(20, 11), (29, 1), (24, 13)], metal)
    elif k(("dagger", "knife", "athame", "scalpel", "stiletto", "crysknife", "worm tooth"), n):
        blade = BONE if "tooth" in n or "crysknife" in n else metal
        p.poly([(14, 18), (24, 6), (25.5, 7.5), (16, 20)], blade)
        p.limb([(11, 16), (19, 23)], 1.2, 1.2, GOLD if "athame" in n else IRON)
        p.limb([(14, 20), (8, 26)], 1.8, 1.6, LEATHER)
    elif k(("axe",), n) and "poleaxe" not in n:
        p.limb([(9, 28), (21, 6)], 1.6, 1.6, WOOD)
        p.poly([(17, 9), (25, 4), (27, 13), (20, 14)], metal)
        if "battle" in n or "double" in n:
            p.poly([(18, 12), (10, 8), (10, 17)], metal)
    elif k(("sword", "saber", "scimitar", "katana", "tsurugi", "runesword"), n):
        long_ = k(("long", "two-handed", "broad", "tsurugi", "runesword", "katana"), n)
        tip = (27, 3) if long_ else (23, 8)
        curved = k(("scimitar", "saber", "katana", "tsurugi"), n)
        if curved:
            p.limb([(13, 19), (19, 11), tip], 2.2, 1.0, metal)
        else:
            p.poly([(12.5, 18.5), (tip[0] - 1.6, tip[1] - 0.2), tip, (14.5, 20.5)], metal)
            p.poly([(13.5, 19.5), (tip[0] - 0.6, tip[1] + 0.4), (14.2, 20)], hi)
        p.limb([(9, 16), (17, 24)], 1.4, 1.4, GOLD if "elven" in n or "runesword" in n else IRON)
        p.limb([(13, 20), (7, 26)], 2, 1.6, LEATHER)
        p.dot(6.4, 26.6, 1.3, GOLD)
    elif k(("polearm", "poleaxe", "halberd", "bardiche", "voulge", "guisarme", "glaive", "ranseur",
            "spetum", "partisan", "fauchard", "lucern", "bec de corbin", "pick", "mattock",
            "pole cleaver", "pole sickle", "pruning", "pronged", "beaked", "hooked"), n):
        p.limb([(5, 30), (23, 4)], 1.4, 1.4, WOOD)
        p.poly([(19, 7), (27, 2), (25, 12)], metal)
        p.poly([(20, 6), (14, 4), (17, 10)], metal)
    elif k(("mace", "morning star", "flail"), n):
        p.limb([(8, 27), (18, 13)], 1.8, 1.6, WOOD)
        p.blob(21, 9, 4.4, 4.4, metal, 0.08)
        if "star" in n or "flail" in n:
            for a in range(0, 360, 45):
                r = math.radians(a)
                p.poly([(21 + math.cos(r) * 4, 9 + math.sin(r) * 4), (21 + math.cos(r) * 7, 9 + math.sin(r) * 7), (21 + math.cos(r + 0.3) * 4, 9 + math.sin(r + 0.3) * 4)], metal)
    elif "hammer" in n:
        p.limb([(9, 28), (19, 9)], 1.6, 1.6, WOOD)
        p.poly([(13, 6), (25, 9), (23, 15), (11, 12)], metal)
    elif k(("club", "aklys", "quarterstaff", "staff"), n):
        if "staff" in n:
            p.limb([(5, 29), (27, 3)], 1.8, 1.8, WOOD)
        else:
            p.limb([(8, 27), (22, 8)], 2, 4.4, WOOD)
    elif "hose" in n:
        p.limb([(6, 24), (12, 14), (20, 20), (26, 8)], 2, 2, (60, 60, 60))
    elif "whip" in n:
        p.limb([(8, 26), (12, 20)], 2, 1.6, LEATHER)
        p.limb([(12, 20), (20, 14), (26, 18), (22, 26)], 0.9, 0.4, LEATHER)
    elif k(("bow", "yumi"), n) and "crossbow" not in n:
        p.limb([(10, 3), (17, 10), (18, 16), (17, 22), (10, 29)], 1.6, 1.6, WOOD)
        p.limb([(10, 3), (10, 29)], 0.4, 0.4, (220, 214, 190), shade=False)
    elif "crossbow" in n:
        p.limb([(16, 6), (16, 29)], 2, 2, WOOD)
        p.limb([(6, 10), (16, 7), (26, 10)], 1.4, 1.4, IRON)
    elif "sling" in n:
        p.limb([(8, 6), (14, 18), (18, 18), (24, 6)], 0.6, 0.6, LEATHER, shade=False)
        p.blob(16, 19, 3, 1.6, LEATHER, 0.1)
    else:
        return False
    return True


def draw_armor(p, o):
    n, sub = o["name"], o["sub"]
    c = col(o["color"]) if o["mat"] not in (10, 11, 12) else MAT[o["mat"]]
    if "dragon scale" in n:
        c = col(o["color"])
        if "scales" in n:
            for i in range(7):
                p.blob(9 + (i % 3) * 7, 10 + (i // 3) * 7, 4, 3.2, mul(c, 0.9 + 0.1 * (i % 2)), 0.1)
            return True
    if sub == 0 or sub == 6:      # suits and shirts
        p.poly([(8, 8), (13, 5), (19, 5), (24, 8), (27, 15), (23, 16), (22, 29), (10, 29), (9, 16), (5, 15)], c)
        if o["mat"] in (10, 11, 12, 13, 14, 15) or "mail" in n:
            for y in range(9, 28, 2):
                p.limb([(10, y), (22, y)], 0.35, 0.35, mul(c, 0.75), shade=False)
        if "dragon scale" in n:
            for i in range(10):
                p.blob(11 + (i % 3) * 4.5, 10 + (i // 3) * 5, 2, 1.6, mul(c, 1.15), 0.1, shade=False)
    elif sub == 1:                # shields
        if "small" in n or "buckler" in n:
            p.blob(16, 16, 9, 9, c, 0.05)
            p.blob(16, 16, 2.4, 2.4, STEEL, 0.1)
        else:
            p.poly([(7, 5), (25, 5), (25, 16), (16, 29), (7, 16)], c)
            p.limb([(16, 6), (16, 27)], 1, 1, mul(c, 1.25), shade=False)
            if "reflection" in n or "polished" in o["descr"]:
                p.blob(13, 11, 3, 2, (230, 234, 236), 0.2, shade=False)
    elif sub == 2:                # helmets, hats
        if k(("hat", "fedora", "cornuthaum", "dunce", "cap"), n + o["descr"]) and "skull" not in o["descr"]:
            if k(("conical", "cornuthaum", "dunce"), n + o["descr"]):
                p.poly([(8, 26), (16, 3), (24, 26)], c)
            else:
                p.blob(16, 18, 8, 5, c, 0.05)
                p.blob(16, 23, 12, 2.4, mul(c, 0.9), 0.05)
        else:
            p.blob(16, 17, 9, 9, c, 0.04)
            p.poly([(6, 18), (26, 18), (26, 27), (6, 27)], mul(c, 0.85))
            p.limb([(16, 9), (16, 21)], 1.2, 1.2, mul(c, 0.7), shade=False)
            if "plumed" in o["descr"]:
                p.limb([(16, 8), (20, 3), (25, 4)], 2, 1, (150, 40, 40))
    elif sub == 3:                # gloves
        for dx in (-5, 5):
            p.poly([(12 + dx, 28), (11 + dx, 14), (13 + dx, 8), (19 + dx, 8), (20 + dx, 28)], c)
    elif sub == 4:                # boots
        for dx in (-5, 5):
            p.poly([(12 + dx, 6), (18 + dx, 6), (18 + dx, 22), (23 + dx, 24), (23 + dx, 28), (12 + dx, 28)], c)
    elif sub == 5:                # cloaks
        p.poly([(11, 4), (21, 4), (27, 29), (5, 29)], c)
        p.poly([(13, 5), (19, 5), (16, 9)], mul(c, 0.7))
    else:
        return False
    return True


AMULET_SHAPES = {"circular": "o", "spherical": "o", "oval": "0", "triangular": "^", "pyramidal": "^",
                 "square": "s", "concave": "c", "hexagonal": "h", "octagonal": "h"}


def draw_object(o, seed):
    p = Painter(seed)
    n, cls, d = o["name"], o["cls"], o["descr"]
    c = col(o["color"])
    if cls == 2 and draw_weapon(p, o):
        pass
    elif cls == 3 and draw_armor(p, o):
        pass
    elif cls == 4:     # rings: a band and a stone
        band = MAT.get(o["mat"], GOLD) if o["mat"] in (11, 12, 13, 14, 15) else GOLD
        p.d.ellipse([9 * S, 11 * S, 23 * S, 25 * S], outline=band, width=int(2.2 * S))
        p.blob(16, 10, 3.2, 3, c, 0.06)
        p.blob(15, 9, 1, 0.8, mul(c, 1.4), 0.2, shade=False)
    elif cls == 5:     # amulets: a chain and a pendant
        p.limb([(8, 3), (12, 12), (16, 15), (20, 12), (24, 3)], 0.6, 0.6, GOLD, shade=False)
        shape = next((v for kk, v in AMULET_SHAPES.items() if kk in d), "o")
        pc = (150, 140, 120) if "cheap" in n else c if o["color"] != 7 else (170, 150, 110)
        if shape == "^":
            p.poly([(9, 28), (16, 15), (23, 28)], pc)
        elif shape == "s":
            p.poly([(10, 16), (22, 16), (22, 28), (10, 28)], pc)
        elif shape == "h":
            p.blob(16, 22, 6, 6, pc, 0.0, n=6 if "hex" in d else 8)
        elif shape == "0":
            p.blob(16, 22, 4.6, 6.6, pc, 0.04)
        else:
            p.blob(16, 22, 6, 6, pc, 0.04)
        p.blob(14, 20, 1.4, 1.2, mul(pc, 1.4), 0.2, shade=False)
    elif cls == 6:
        draw_tool(p, o)
    elif cls == 7:
        draw_food(p, o)
    elif cls == 8:     # potions: a flask, its liquid the description's colour
        shape = o["idx"] % 3
        liquid = c if "clear" not in d and n != "water" else (150, 170, 176)
        if shape == 0:
            p.blob(16, 21, 7.5, 7.5, GLASS, 0.03)
            p.poly([(9, 21), (23, 21), (21.5, 26.5), (16, 28.6), (10.5, 26.5)], liquid)
        elif shape == 1:
            p.poly([(10, 12), (22, 12), (23, 28), (9, 28)], GLASS)
            p.poly([(9.6, 18), (22.4, 18), (23, 28), (9, 28)], liquid)
        else:
            p.poly([(16, 10), (25, 27), (7, 27)], GLASS)
            p.poly([(11, 19), (21, 19), (25, 27), (7, 27)], liquid)
        p.poly([(14, 15), (14, 7), (18, 7), (18, 15)], GLASS)
        p.blob(16, 6, 2.4, 1.8, WOOD, 0.12)
        p.blob(12.6, 19, 0.9, 2.2, (226, 232, 232), 0.2, shade=False)
        if k(("bubbly", "effervescent", "fizzy"), d):
            for _ in range(4):
                p.dot(p.r.uniform(12, 20), p.r.uniform(20, 26), 0.6, (230, 230, 230))
        if k(("smoky", "cloudy", "murky"), d):
            p.blob(16, 6, 4, 2, (150, 150, 150), 0.4, shade=False)
    elif cls == 9:     # scrolls
        if n == "mail":
            p.poly([(5, 9), (27, 9), (27, 25), (5, 25)], PAPER)
            p.poly([(5, 9), (16, 18), (27, 9)], mul(PAPER, 0.85))
            p.blob(16, 18, 1.8, 1.8, (150, 40, 40), 0.1)
        else:
            p.poly([(7, 9), (25, 7), (26, 24), (8, 26)], PAPER)
            p.blob(7.5, 17.5, 2, 9, mul(PAPER, 0.9), 0.05)
            p.blob(25.5, 15.5, 2, 9, mul(PAPER, 0.9), 0.05)
            if "unlabeled" not in d and n != "blank paper":
                for y in (12, 15, 18, 21):
                    p.limb([(11, y + 0.3), (21, y - 0.4)], 0.5, 0.5, (110, 86, 64), shade=False)
                seal = NHCOL[(zlib.crc32(d.encode()) % 6) + 1] if d else (150, 40, 40)
                p.blob(16.3, 17, 1.6, 1.4, seal, 0.2)
    elif cls == 10:    # spellbooks: the cover the description gives
        cover = c
        if n == "Book of the Dead":
            cover = (50, 40, 40)
        p.poly([(7, 6), (24, 5), (26, 27), (9, 28)], cover)
        p.poly([(24, 5), (26, 7), (27.6, 28), (26, 27)], PAPER)
        p.limb([(10, 6), (11.6, 27)], 1, 1, mul(cover, 0.7), shade=False)
        if k(("gold", "silver", "bronze", "copper", "glittering", "shining", "jeweled"), d) or n == "Book of the Dead":
            p.blob(17, 16, 3, 3, GOLD if "silver" not in d else SILVER, 0.1)
        if n == "Book of the Dead":
            p.blob(17, 15, 2.2, 2.6, BONE, 0.1)
    elif cls == 11:    # wands: a rod of the material the description names
        rod = c if o["color"] not in (8,) else WOOD
        p.limb([(7, 26), (25, 7)], 1.8, 1.6, rod)
        p.dot(25.4, 6.4, 1.4, mul(rod, 1.3))
        if "jeweled" in d:
            p.blob(25, 7, 1.8, 1.8, (60, 150, 90), 0.1)
        if "runed" in d:
            for t in (0.3, 0.5, 0.7):
                p.dot(7 + 18 * t, 26 - 19 * t, 0.5, GOLD)
    elif cls == 12:    # gold
        for (x, y) in ((11, 21), (17, 23), (21, 18), (14, 16), (19, 13)):
            p.blob(x, y, 3.6, 2, GOLD, 0.05)
            p.blob(x - 0.6, y - 0.5, 1.6, 0.8, (230, 200, 110), 0.1, shade=False)
    elif cls == 13:    # gems and stones
        if o["mat"] == 21:   # mineral: grey stones, rocks, flint
            if n == "rock":
                for (x, y, r) in ((12, 20, 3.4), (19, 18, 2.6), (16, 24, 2.2)):
                    p.blob(x, y, r, r * 0.8, (120, 116, 108), 0.25)
            else:
                p.blob(16, 18, 7, 6, (122, 122, 118), 0.12)
        else:
            gc = c if o["color"] != 15 else (224, 230, 236)
            p.poly([(10, 14), (16, 9), (22, 14), (16, 25)], gc)
            p.poly([(10, 14), (16, 9), (16, 14)], mul(gc, 1.25))
            p.poly([(16, 14), (22, 14), (16, 25)], mul(gc, 0.75))
            p.dot(13.6, 12.4, 0.8, (240, 240, 240))
    elif cls == 14:    # boulder, statue
        if n == "boulder":
            p.blob(16, 17, 13, 12, (124, 118, 108), 0.12)
            p.blob(10, 14, 2.4, 1.6, F.MOSS, 0.3, shade=False)
        else:
            p.blob(16, 28, 7, 2, (110, 106, 100), 0.1)
            p.blob(16, 18, 5, 9, (150, 146, 138), 0.15)
            p.blob(16, 7, 3.4, 3.6, (160, 156, 148), 0.1)
    elif cls == 15:    # heavy iron ball
        p.blob(16, 18, 9, 9, IRON, 0.03)
        p.blob(13, 15, 2.6, 2, (150, 152, 156), 0.2, shade=False)
    elif cls == 16:    # chain
        for i in range(5):
            x, y = 6 + i * 5, 22 - i * 3
            p.d.ellipse([(x - 2.6) * S, (y - 1.8) * S, (x + 2.6) * S, (y + 1.8) * S], outline=IRON, width=int(1.1 * S))
    elif cls == 17:    # venom
        for _ in range(6):
            p.blob(p.r.uniform(9, 23), p.r.uniform(10, 24), p.r.uniform(1.6, 3.4), p.r.uniform(1.2, 2.6),
                   (150, 170, 60) if "acid" in n else (110, 130, 90), 0.4)
    else:
        return None
    return p.finish(seed)


def draw_tool(p, o):
    n, d = o["name"], o["descr"]
    c = col(o["color"])
    if k(("box", "chest"), n):
        p.poly([(5, 14), (27, 12), (27, 27), (5, 28)], WOOD if "ice" not in n else (190, 200, 206))
        p.blob(16, 13, 11.4, 4, mul(WOOD, 1.1), 0.05)
        p.limb([(5, 18), (27, 16.5)], 1.2, 1.2, IRON)
        p.blob(16, 19, 1.6, 2, GOLD, 0.1)
    elif k(("bag", "sack"), n + d):
        p.blob(16, 21, 9, 8, CLOTH if "oilskin" not in n else (90, 96, 70), 0.12)
        p.poly([(12, 13), (20, 13), (18, 8), (14, 8)], mul(CLOTH, 0.9))
        p.limb([(12, 13), (20, 13)], 0.8, 0.8, LEATHER, shade=False)
    elif k(("candle",), n):
        for x in (12, 20):
            p.poly([(x - 2, 28), (x - 2, 13), (x + 2, 13), (x + 2, 28)], BONE if "wax" in n else (200, 190, 150))
            p.blob(x, 10, 1, 2, (240, 190, 90), 0.2, shade=False)
    elif k(("lamp", "lantern"), n + d):
        if "lantern" in n:
            p.poly([(10, 10), (22, 10), (22, 26), (10, 26)], IRON)
            p.poly([(12, 12), (20, 12), (20, 24), (12, 24)], (230, 170, 70))
            p.limb([(12, 9), (16, 4), (20, 9)], 0.8, 0.8, IRON, shade=False)
        else:
            p.blob(15, 21, 8, 4.4, GOLD if "magic" in n else (150, 120, 70), 0.06)
            p.limb([(22, 20), (28, 16)], 1.6, 1, GOLD)
            p.blob(28, 13.6, 1, 2, (240, 190, 90), 0.2, shade=False)
    elif "whistle" in n:
        p.limb([(8, 18), (22, 14)], 3, 2.4, STEEL if "tin" in d else (150, 140, 110))
    elif "mirror" in n:
        p.blob(16, 13, 7, 8, (170, 180, 186), 0.03)
        p.limb([(16, 21), (16, 30)], 2, 1.6, WOOD)
        p.blob(13, 10, 2, 3, (230, 236, 238), 0.2, shade=False)
    elif "crystal ball" in n:
        p.blob(16, 15, 9, 9, (150, 170, 190), 0.02)
        p.poly([(8, 27), (24, 27), (21, 23), (11, 23)], WOOD)
        p.blob(12, 11, 2.6, 2, (226, 236, 240), 0.2, shade=False)
    elif k(("lenses", "blindfold", "towel"), n):
        if "lenses" in n:
            for x in (10, 22):
                p.d.ellipse([(x - 5) * S, 11 * S, (x + 5) * S, 21 * S], outline=IRON, width=int(1.2 * S))
            p.limb([(15, 16), (17, 16)], 1, 1, IRON, shade=False)
        else:
            p.poly([(4, 12), (28, 10), (28, 20), (4, 22)], c if "towel" in n else (40, 40, 44))
    elif "saddle" in n:
        p.blob(16, 18, 11, 6, LEATHER, 0.1)
        p.blob(10, 13, 3, 3, LEATHER, 0.1)
    elif "leash" in n:
        p.limb([(6, 8), (14, 18), (24, 14), (26, 24)], 1, 1, LEATHER)
        p.d.ellipse([22 * S, 22 * S, 30 * S, 30 * S], outline=LEATHER, width=int(1 * S))
    elif "stethoscope" in n:
        p.limb([(10, 6), (10, 18), (16, 24), (22, 18), (22, 6)], 0.8, 0.8, (60, 60, 60))
        p.blob(16, 27, 3, 2, STEEL, 0.1)
    elif k(("tinning kit", "tin opener", "can of grease"), n):
        p.poly([(9, 10), (23, 10), (23, 26), (9, 26)], STEEL)
        p.blob(16, 10, 7, 2, STEEL_L, 0.05)
    elif "figurine" in n:
        p.blob(16, 26, 6, 2, (120, 100, 80), 0.1)
        p.blob(16, 17, 4, 7, (150, 120, 90), 0.15)
        p.blob(16, 8, 2.6, 2.8, (160, 130, 100), 0.1)
    elif "marker" in n:
        p.limb([(8, 26), (23, 8)], 2.6, 2.2, (150, 40, 40))
        p.poly([(22, 9), (27, 4), (24, 11)], (40, 40, 40))
    elif "unicorn horn" in n:
        p.poly([(10, 28), (24, 3), (15, 29)], (230, 226, 210))
        for t in range(5):
            p.limb([(10.5 + t * 2.6, 26 - t * 4.6), (14.5 + t * 2.2, 27 - t * 4.6)], 0.4, 0.4, (170, 166, 150), shade=False)
    elif k(("key", "lock pick", "credit card"), n):
        if "credit" in n:
            p.poly([(7, 11), (25, 11), (25, 22), (7, 22)], (90, 130, 170))
        else:
            p.d.ellipse([6 * S, 10 * S, 14 * S, 18 * S], outline=STEEL, width=int(1.4 * S))
            p.limb([(14, 14), (27, 14)], 1.4, 1.4, STEEL)
            p.limb([(23, 14), (23, 19)], 1.2, 1.2, STEEL)
    elif k(("flute", "horn", "harp", "bugle", "drum"), n + d):
        if "drum" in n + d:
            p.blob(16, 18, 9, 7, (150, 60, 50), 0.05)
            p.blob(16, 13, 9, 3, (210, 196, 160), 0.05)
        elif "harp" in n + d:
            p.limb([(8, 28), (8, 6), (24, 12), (24, 28)], 2, 1.6, GOLD if "magic" in n else WOOD)
            for x in range(11, 23, 3):
                p.limb([(x, 9 + (x - 8) * 0.35), (x, 28)], 0.3, 0.3, (220, 214, 190), shade=False)
        elif "flute" in n:
            p.limb([(6, 24), (26, 8)], 1.6, 1.6, WOOD)
        else:
            p.limb([(8, 24), (16, 18), (22, 10)], 1.4, 4.4, BONE if "horn" in n else GOLD)
    elif k(("pick-axe", "grappling"), n):
        p.limb([(8, 28), (20, 8)], 1.6, 1.6, WOOD)
        p.limb([(12, 6), (20, 8), (28, 13)], 1.6, 0.8, IRON)
    elif "camera" in n:
        p.poly([(7, 11), (25, 11), (25, 24), (7, 24)], (60, 60, 64))
        p.blob(16, 18, 4, 4, (120, 140, 150), 0.05)
    elif "bell" in n:
        p.poly([(10, 26), (12, 12), (16, 8), (20, 12), (22, 26)], GOLD if "Opening" in n else (150, 120, 70))
        p.blob(16, 27, 1.6, 1.4, IRON, 0.1)
    elif "candelabrum" in n:
        p.limb([(16, 28), (16, 14)], 1.8, 1.6, GOLD)
        p.limb([(8, 14), (16, 18), (24, 14)], 1.2, 1.2, GOLD)
        for x in (8, 12, 16, 20, 24):
            p.blob(x, 10, 0.8, 1.6, (240, 190, 90), 0.2, shade=False)
    elif k(("Orb", "Eye", "Eyes", "Hand", "Mitre", "Sceptre", "Bell", "Candelabrum"), n):
        p.blob(16, 16, 8, 8, c, 0.05)
    elif "tin" in n:
        p.poly([(9, 12), (23, 12), (23, 26), (9, 26)], STEEL)
    else:
        p.blob(16, 18, 7, 6, c, 0.1)


def draw_food(p, o):
    n = o["name"]
    c = col(o["color"])
    if "corpse" in n:
        p.blob(16, 20, 10, 5, (120, 70, 60), 0.2)
        p.limb([(8, 19), (4, 15)], 1.4, 1, (120, 70, 60))
    elif "egg" in n:
        p.blob(16, 18, 5.6, 7, (226, 214, 190), 0.02)
    elif k(("apple", "orange", "pear", "melon", "lemon"), n):
        p.blob(16, 18, 7, 7 if "pear" not in n else 8, c, 0.05)
        p.limb([(16, 11), (17, 7)], 0.8, 0.6, WOOD)
        p.blob(20, 8, 2.4, 1.2, F.MOSS, 0.1, shade=False)
    elif "banana" in n:
        p.limb([(7, 14), (14, 22), (24, 20)], 2.6, 2, (210, 190, 80))
    elif "carrot" in n:
        p.poly([(10, 10), (14, 9), (24, 26)], (210, 120, 50))
        p.blob(10, 8, 3, 2, F.MOSS, 0.2)
    elif k(("slime mold", "lump of royal jelly"), n):
        p.blob(16, 19, 8, 6, c, 0.2)
    elif k(("pie", "cake", "pancake", "cookie", "candy", "lembas", "cram", "ration"), n):
        if "pie" in n or "pancake" in n:
            p.blob(16, 19, 10, 5, (210, 180, 120), 0.05)
            p.blob(16, 17, 8, 3, (240, 230, 210) if "cream" in n else (190, 150, 90), 0.1)
        elif "candy" in n:
            p.poly([(6, 14), (26, 12), (26, 20), (6, 22)], (150, 50, 50))
        elif "cookie" in n:
            p.blob(16, 18, 7, 4, (210, 170, 100), 0.1)
        else:
            p.poly([(7, 12), (25, 11), (25, 24), (7, 25)], (196, 176, 120) if "lembas" not in n else (200, 206, 160))
            p.limb([(7, 18), (25, 17)], 0.8, 0.8, (120, 100, 70), shade=False)
    elif k(("meat", "tripe", "meatball"), n):
        p.blob(16, 19, 9, 6 if "ring" not in n else 3, (150, 70, 60), 0.2)
        p.blob(13, 17, 3, 1.6, (200, 140, 130), 0.2, shade=False)
    elif k(("kelp", "eucalyptus", "wolfsbane", "garlic"), n):
        if "garlic" in n:
            p.blob(16, 20, 6, 6, (226, 220, 200), 0.1)
        else:
            p.limb([(8, 26), (16, 16), (24, 6)], 1, 0.6, F.MOSS)
            for t in (0.3, 0.55, 0.8):
                p.blob(8 + 16 * t + 2, 26 - 20 * t, 3, 1.6, F.MOSS_L, 0.2)
    elif "tin" in n:
        p.poly([(9, 12), (23, 12), (23, 26), (9, 26)], STEEL)
        p.blob(16, 12, 7, 2, STEEL_L, 0.05)
    else:
        p.blob(16, 18, 8, 6, c, 0.15)


def object_tile(name, seed, objs, classic_rows):
    real = name.split(" / ")[-1]
    o = objs.get(real)
    if o is None:
        # extra appearances (scroll labels, dragon colours the build leaves out)
        if name.isupper() or name in ("unlabeled",):
            o = dict(cls=9, mat=4, color=7, sub=0, name="scroll", descr=name, idx=0)
        elif "dragon scale" in name:
            o = dict(cls=3, mat=8, color=15, sub=0 if "mail" in name else 0, name=name, descr="", idx=0)
    # NetHack 5.0's "generic" objects are the class symbols (']', '!', ...): kept
    if o is None or o["cls"] == 1 or o["name"].startswith("generic "):
        return keyed(classic(classic_rows, seed))
    painted = draw_object(o, seed)
    if painted is None:
        return keyed(classic(classic_rows, seed))
    return keyed(painted)


def statue(t):
    """a monster's tile carved in stone: its shading in grey, the key kept"""
    key = Image.new("RGB", t.size, KEY)
    see = ImageChops.difference(t, key).convert("L").point(lambda v: 255 if v > 8 else 0)
    g = t.convert("L").point(lambda v: int(70 + v * 0.75))
    stone = Image.merge("RGB", (g, g.point(lambda v: int(v * 0.98)), g.point(lambda v: int(v * 0.94))))
    out = key.copy()
    out.paste(stone, (0, 0), see)
    return out


# ---------------------------------------------------------------- the sheet
def main():
    nh, data, out = sys.argv[1], sys.argv[2], sys.argv[3]
    preview = sys.argv[4] if len(sys.argv) > 4 else None
    share = nh + "/win/share/"
    objs, mons = read_data(data)
    tiles = []
    # monsters.txt follows NetHack's monster table, with tiles for some monsters
    # this build leaves out (never shown): walk the two together
    # NetHack 5.0 has a male and a female tile for each monster ("giant ant,male")
    mi = 0
    for name, rows in read_tiles(share + "monsters.txt"):
        name, _, sex = name.partition(",")
        m = mons[mi] if mi < len(mons) and mons[mi]["name"] == name else None
        t = None
        if m and sex:
            # a monster that is always one sex looks the same on both tiles
            paint = sex if m["sex"] == "-" else None
            seed = len(tiles) - (1 if sex == "female" else 0)
            t = monsters.monster_tile(dict(m, name=m[sex]), seed, paint)
        elif m:
            t = monsters.monster_tile(m, len(tiles))
        if m and sex != "male":
            mi += 1
        tiles.append(keyed(t) if t is not None else keyed(classic(rows, len(tiles))))
    assert mi == len(mons), "monster %d (%s) has no tile" % (mi, mons[mi]["name"])
    nmon = len(tiles)
    for name, rows in read_tiles(share + "objects.txt"):
        tiles.append(object_tile(name, len(tiles), objs, rows))
    other = read_tiles(share + "other.txt")
    for i, (name, rows) in enumerate(other):
        t = other_tile(name if i else "dark part of a room", i, rows)
        tiles.append(t.convert("RGB") if t.mode != "RGB" else t)
    if nmon > len(mons) + 20:
        # NetHack 5.0's tile2bmp ends with every monster again in grey: statues
        for i in range(nmon):
            tiles.append(statue(tiles[i]))
    n = len(tiles)
    rows_ = (n + PER_ROW - 1) // PER_ROW
    sheet = Image.new("RGB", (PER_ROW * T, rows_ * T), KEY)
    for i, t in enumerate(tiles):
        sheet.paste(t, ((i % PER_ROW) * T, (i // PER_ROW) * T))
    sheet.save(out)
    print("fendeep: %d tiles, %dx%d" % (n, sheet.width, sheet.height))
    if preview:
        # what the tiles look like on the floor: keyed tiles over flagstones
        prev = sheet.copy()
        flo = F.floor(1).convert("RGB")
        for i, t in enumerate(tiles):
            x, y = (i % PER_ROW) * T, (i // PER_ROW) * T
            px = t.load()
            if any(px[a, b] == KEY for a in range(0, T, 4) for b in range(0, T, 4)):
                bg = flo.copy()
                mask = Image.eval(t.convert("L"), lambda v: 0)
                m = Image.new("L", (T, T), 0)
                mp = m.load()
                for b in range(T):
                    for a in range(T):
                        mp[a, b] = 0 if px[a, b] == KEY else 255
                bg.paste(t, (0, 0), m)
                prev.paste(bg, (x, y))
        prev.save(preview)


if __name__ == "__main__":
    main()
