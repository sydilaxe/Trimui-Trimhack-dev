#!/usr/bin/env python3
"""Fendeep's paint for the 3D view: its stones, flags, earth, water and lava
as surfaces that repeat without a seam. Makes a plain file: for each surface of
r3d.h (R3T_*), VARS pictures of 64x64 RGB. The pictures of one surface agree at
their edges, so any may stand beside any other.

usage: fendeep3d.py OUT"""
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

import sample_fae as F
from sample_fae import BIG, S, mul

VARS = 4
TS = 64
WALLS = {"main": [(84, 82, 76), (96, 92, 84), (74, 74, 72)], "mine": [(98, 80, 60), (84, 68, 52), (110, 92, 68)],
         "gehennom": [(64, 40, 36), (52, 34, 32), (76, 46, 40)], "knox": [(116, 112, 100), (128, 124, 110), (104, 100, 92)],
         "sokoban": [(78, 88, 104), (88, 98, 112), (70, 80, 96)]}


class Painter(F.Painter):
    """what runs off one side comes in at the other"""

    def _blob(self, cx, cy, *a, **k):
        st = self.r.getstate()
        for dx in (-32, 0, 32):
            for dy in (-32, 0, 32):
                self.r.setstate(st)
                super()._blob(cx + dx, cy + dy, *a, **k)

    def _limb(self, pts, *a):
        for dx in (-32, 0, 32):
            for dy in (-32, 0, 32):
                super()._limb([(x + dx, y + dy) for x, y in pts], *a)


def wrapped(img, *filters):
    n, p = img.size[0], 24
    big = Image.new(img.mode, (n + 2 * p, n + 2 * p))
    for x in (p - n, p, p + n):
        for y in (p - n, p, p + n):
            big.paste(img, (x, y))
    for f in filters:
        big = big.filter(f)
    return big.crop((p, p, p + n, p + n))


def finish(p, gap, gain, edges=True):
    """Fendeep's watercolour (sample_fae.py), without its light from above: the lamp does that here"""
    a = p.img.split()[3]
    bg = Image.new("RGB", p.img.size, gap)
    if edges:
        e = ImageChops.subtract(a, wrapped(a, ImageFilter.MinFilter(9)))
        e = wrapped(e, ImageFilter.GaussianBlur(3)).point(lambda v: int(v * .55))
        rgb = Image.composite(Image.new("RGB", a.size, (40, 28, 22)), p.img.convert("RGB"), e)
    else:
        rgb = p.img.convert("RGB")
    bg.paste(rgb, (0, 0), a)
    r = random.Random(5)
    g = Image.frombytes("L", (BIG, BIG), r.randbytes(BIG * BIG))
    g = wrapped(g, ImageFilter.GaussianBlur(4))
    g = g.point(lambda v: max(0, min(255, 128 + (v - 128) * 3)))
    out = ImageChops.overlay(bg, Image.merge("RGB", (g,) * 3))
    out = wrapped(out, ImageFilter.GaussianBlur(1.5)).resize((TS, TS), Image.BOX)
    return out.point(lambda v: min(255, int(v * gain)))


def moss(p, v, n, spots):
    r = random.Random(900 + v)
    for _ in range(n):
        x, y = spots(r)
        for _ in range(3):
            p.blob(x + r.uniform(-1.5, 1.5), y + r.uniform(-1, 1), r.uniform(.7, 1.8), r.uniform(.5, 1.1),
                   r.choice([(84, 96, 58), (98, 108, 66), (74, 84, 50)]), .4, shade=False)


def wall(kind, v):
    p, pal = Painter(31), WALLS[kind]
    gap = {"gehennom": (150, 60, 30), "mine": (40, 30, 24)}.get(kind, (36, 30, 26))
    if kind == "mine":
        for i in range(16):
            p.blob(i % 4 * 8 + p.r.uniform(-1, 1), i // 4 * 8 + p.r.uniform(-1, 1), p.r.uniform(5, 7),
                   p.r.uniform(4.5, 6), p.r.choice(pal), .25)
    else:
        neat = kind in ("knox", "sokoban")
        for row in range(4):
            for c in range(3):
                p.blob((c + (.5 if row % 2 else 0)) * 32 / 3 + 5.3 + (0 if neat else p.r.uniform(-.4, .4)), row * 8 + 4,
                       5.2, 3.7, p.r.choice(pal), .05 if neat else .12)
    if kind == "main":   # damp at the foot, and here and there a root
        moss(p, v, 1 + v % 3, lambda r: (r.uniform(6, 26), r.uniform(25, 30)))
        if v == 3:
            p.limb([(13, 4), (15, 11), (13, 18), (16, 25)], 1.3, .5, mul(F.BARK, .8))
    return finish(p, gap, 1.5)


def cap(kind, v):
    """a wall's top, and where the view cuts it: plain, never courses of stone, or it looks like one more wall"""
    p, c = Painter(47), WALLS[kind][0]
    for i in range(16):
        p.blob(i % 4 * 8 + p.r.uniform(-2, 2), i // 4 * 8 + p.r.uniform(-2, 2), 6, 5, mul(c, p.r.uniform(.8, .95)), .3, shade=False)
    if kind == "main":
        moss(p, v, v % 3, lambda r: (r.uniform(6, 26), r.uniform(6, 26)))
    return finish(p, mul(c, .85), 1.2, False)


def floor(v):
    p, r = Painter(11), random.Random(70 + v)
    for x in (0, 16):
        for y in (0, 16):
            c = mul((76, 68, 58), 1 + r.uniform(-.09, .09))
            p.d.rounded_rectangle([(x + .6) * S, (y + .6) * S, (x + 15.4) * S, (y + 15.4) * S], radius=2 * S, fill=c)
    moss(p, v + 20, v % 2 + (v == 3), lambda q: q.choice([(16, q.uniform(5, 27)), (q.uniform(5, 27), 16)]))
    return finish(p, (40, 34, 29), 1.45)


def earth():
    p = Painter(3)
    for _ in range(14):
        p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), p.r.uniform(2, 5), p.r.uniform(1.5, 3),
               p.r.choice([(66, 56, 44), (58, 50, 40), (72, 62, 48)]), .4, shade=False)
    for _ in range(5):
        p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), .9, .6, (96, 92, 84), .2)
    return finish(p, (52, 44, 36), 1.35, False)


def flat(kind):
    p = Painter(8)
    r = p.r
    if kind == "water":
        for i in range(8):
            y, x = i * 4 + r.uniform(0, 2), r.uniform(0, 32)
            p.limb([(x, y), (x + 4, y - .6), (x + 8, y)], .7, .7, (90, 126, 130), shade=False)
        return finish(p, (40, 66, 74), 1.5, False)
    if kind == "lava":
        for _ in range(16):
            p.blob(r.uniform(0, 32), r.uniform(0, 32), r.uniform(2, 5), r.uniform(1.5, 3),
                   r.choice([(210, 90, 30), (240, 150, 50), (150, 40, 20)]), .4, shade=False)
        for _ in range(6):
            p.blob(r.uniform(0, 32), r.uniform(0, 32), 2.5, 1.6, (40, 22, 18), .4)
        return finish(p, (110, 30, 16), 1, False)
    if kind == "ice":
        for _ in range(5):
            x, y = r.uniform(0, 32), r.uniform(0, 32)
            p.limb([(x, y), (x + r.uniform(-8, 8), y + r.uniform(-8, 8))], .5, .3, (120, 150, 164), shade=False)
        return finish(p, (170, 196, 204), 1.1, False)
    for _ in range(8):
        p.blob(r.uniform(0, 32), r.uniform(0, 32), 6, 3.5, (160, 164, 166) if kind == "cloud" else (110, 134, 154), .4, shade=False)
    return finish(p, (110, 116, 120) if kind == "cloud" else (70, 96, 116), 1.1, False)


def main():
    sheets = [[floor(v) for v in range(VARS)]]
    sheets += [[s] * VARS for s in [earth()] + [flat(k) for k in ("water", "lava", "ice", "cloud", "air")]]
    sheets += [[wall(k, v) for v in range(VARS)] for k in WALLS]
    sheets += [[cap(k, v) for v in range(VARS)] for k in WALLS]
    with open(sys.argv[1], "wb") as f:
        for row in sheets:
            for im in row:
                f.write(im.tobytes())


if __name__ == "__main__":
    main()
