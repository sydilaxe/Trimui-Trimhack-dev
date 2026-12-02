#!/usr/bin/env python3
"""The third look: an earthy faerie-tale dungeon, painted rather than
outlined, in the spirit of 1970s-80s faerie illustration. Every tile is
drawn large with soft shapes, given paper grain and the darker edges a
watercolour wash dries with, then shrunk to 32x32 (shown 1:1 on the Brick).

Original drawings: gnarled, long-nosed folk with big eyes, root-and-moss
walls, a mossy earth floor. Nothing is traced from anyone's work."""
import math
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

T = 32          # tile size in the game
S = 8           # drawn S times larger, then shrunk
BIG = T * S

# an earthy, muted palette
def mul(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


def mute(c, k=0.8):
    """take some saturation out: towards the colour's own grey"""
    g = sum(c) / 3
    return tuple(int(g + (v - g) * k) for v in c)


MOSS = mute((92, 108, 58))
MOSS_L = mute((138, 150, 84))
OLIVE = mute((120, 112, 66))
OCHRE = mute((180, 140, 82))
UMBER = (88, 62, 42)
UMBER_D = (54, 38, 28)
BARK = mute((110, 84, 58))
VIOLET = mute((100, 82, 108))
VIOLET_L = mute((140, 120, 146))
SLATE = mute((98, 112, 118))
BONE = (218, 202, 168)
SKIN = mute((186, 150, 108))
SKIN_G = mute((132, 140, 92))      # a goblin's green-grey
EYE = (168, 140, 84)       # a dull glint, not a cartoon eye
EMBER = mute((206, 112, 52))
RUST = mute((150, 66, 44))
WATER = mute((90, 126, 132))
WATER_L = (160, 190, 180)


def rng(seed):
    return random.Random(seed)


# ---------------------------------------------------------------- painting
class Painter:
    """draws on a large RGBA layer; finish() makes it look painted"""

    def __init__(self, seed=0):
        self.img = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)
        self.r = rng(seed)

    def P(self, pts):
        return [(x * S, y * S) for x, y in pts]

    def blob(self, cx, cy, rx, ry, col, wobble=0.12, n=28, rot=0.0, shade=True):
        """a rounded form, lit from the upper left: dark core, then lighter
        layers pulled towards the light"""
        if shade and rx > 1.2 and ry > 1.2:
            st = self.r.getstate()
            self._blob(cx, cy, rx, ry, mul(col, 0.72), wobble, n, rot)
            self.r.setstate(st)
            self._blob(cx - rx * 0.10, cy - ry * 0.12, rx * 0.86, ry * 0.84, col, wobble, n, rot)
            self.r.setstate(st)
            self._blob(cx - rx * 0.28, cy - ry * 0.32, rx * 0.42, ry * 0.38, mul(col, 1.12), wobble, n, rot)
            return
        self._blob(cx, cy, rx, ry, col, wobble, n, rot)

    def _blob(self, cx, cy, rx, ry, col, wobble=0.12, n=28, rot=0.0):
        pts = []
        for i in range(n):
            a = 2 * math.pi * i / n
            k = 1 + self.r.uniform(-wobble, wobble)
            x = math.cos(a) * rx * k
            y = math.sin(a) * ry * k
            xr = x * math.cos(rot) - y * math.sin(rot)
            yr = x * math.sin(rot) + y * math.cos(rot)
            pts.append((cx + xr, cy + yr))
        self.d.polygon(self.P(pts), fill=col)

    def poly(self, pts, col, shade=True):
        """a flat shape (cloth, blades): a darker band along its lower right"""
        if shade:
            self.d.polygon(self.P([(x + 0.5, y + 0.6) for x, y in pts]), fill=mul(col, 0.7))
        self.d.polygon(self.P(pts), fill=col)

    def limb(self, pts, w0, w1, col, shade=True):
        """a tapering, slightly crooked limb along a path, its far side in shadow"""
        if shade and max(w0, w1) > 1.0:
            self._limb([(x + 0.25 * w0, y + 0.3 * w0) for x, y in pts], w0, w1, mul(col, 0.7))
            self._limb([(x - 0.12 * w0, y - 0.15 * w0) for x, y in pts], w0 * 0.8, w1 * 0.8, col)
            self._limb([(x - 0.3 * w0, y - 0.32 * w0) for x, y in pts], w0 * 0.3, w1 * 0.3, mul(col, 1.13))
            return
        self._limb(pts, w0, w1, col)

    def _limb(self, pts, w0, w1, col):
        for i in range(len(pts) - 1):
            (x0, y0), (x1, y1) = pts[i], pts[i + 1]
            steps = 8
            for s in range(steps + 1):
                t = (i + s / steps) / (len(pts) - 1)
                w = w0 + (w1 - w0) * t
                x = x0 + (x1 - x0) * s / steps
                y = y0 + (y1 - y0) * s / steps
                self.d.ellipse([(x - w / 2) * S, (y - w / 2) * S, (x + w / 2) * S, (y + w / 2) * S], fill=col)

    def dot(self, x, y, r, col):
        self.d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=col)

    def finish(self, seed=0):
        return watercolour(self.img, seed)


def watercolour(img, seed=0):
    """paper grain, darker dried edges, a little softness; then shrink"""
    r = rng(seed + 99)
    alpha = img.split()[3]
    # the wash dries darker at its edges
    edge = ImageChops.subtract(alpha, alpha.filter(ImageFilter.MinFilter(9)))
    edge = edge.filter(ImageFilter.GaussianBlur(3))
    rgb = img.convert("RGB")
    # the form is lit from above: shade it down towards the feet
    grad = Image.linear_gradient("L").resize(img.size).point(lambda v: 255 - int(v * 0.42))
    rgb = ImageChops.multiply(rgb, Image.merge("RGB", (grad,) * 3).point(lambda v: min(255, v + 40)))
    dark = Image.new("RGB", img.size, (40, 28, 22))
    rgb = Image.composite(dark, rgb, edge.point(lambda v: int(v * 0.55)))
    # grain: blotchy light and dark
    grain = Image.effect_noise(img.size, 36).filter(ImageFilter.GaussianBlur(3))
    grain = grain.point(lambda v: 128 + (v - 128) // 3)
    rgb = ImageChops.overlay(rgb, Image.merge("RGB", (grain, grain, grain)))
    rgb = rgb.filter(ImageFilter.GaussianBlur(0.8))
    out = rgb.convert("RGBA")
    out.putalpha(alpha.filter(ImageFilter.GaussianBlur(1.5)))
    # a soft dark rim (a painter's shadow line) so a figure reads on any floor
    rim = alpha.filter(ImageFilter.MaxFilter(13)).filter(ImageFilter.GaussianBlur(3))
    shadow = Image.new("RGBA", img.size, (22, 16, 14, 0))
    shadow.putalpha(rim.point(lambda v: int(v * 0.8)))
    shadow.alpha_composite(out)
    return shadow.resize((T, T), Image.LANCZOS)


# ---------------------------------------------------------------- ground
def floor(seed=0):
    """worn flagstones, low in contrast so the folk and things stand out;
    a little moss in the cracks"""
    p = Painter(seed)
    base = (76, 68, 58)
    p.d.rectangle([0, 0, BIG, BIG], fill=(46, 40, 34))           # the cracks
    for (x0, y0, x1, y1) in ((0.6, 0.6, 15.4, 15.4), (16.6, 0.6, 31.4, 15.4),
                             (0.6, 16.6, 15.4, 31.4), (16.6, 16.6, 31.4, 31.4)):
        k = p.r.uniform(-6, 6)
        c = tuple(int(v + k) for v in base)
        p.d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=2 * S, fill=c)
    for _ in range(3):
        p.blob(p.r.choice([16, p.r.uniform(2, 30)]), p.r.choice([16, p.r.uniform(2, 30)]), 1.6, 0.8,
               (70, 82, 50), 0.4)
    img = p.img
    grain = Image.effect_noise(img.size, 40).filter(ImageFilter.GaussianBlur(5))
    rgb = ImageChops.overlay(img.convert("RGB"), Image.merge("RGB", (grain,) * 3))
    return rgb.filter(ImageFilter.GaussianBlur(2)).resize((T, T), Image.LANCZOS).convert("RGBA")


def wall(seed=0):
    """old stone grown over with roots and lichen"""
    p = Painter(seed)
    p.d.rectangle([0, 0, BIG, BIG], fill=UMBER_D)
    for row in range(4):
        for col in range(3):
            x = col * 11 + (5 if row % 2 else 0) + p.r.uniform(-1, 1)
            y = row * 8 + 4
            p.blob(x, y, 5.2, 3.4, p.r.choice([(84, 82, 76), (96, 92, 84), (74, 74, 72)]), 0.14)
    for _ in range(1):  # a root over the stones
        x = p.r.uniform(2, 30)
        pts = [(x, -2)]
        for k in range(5):
            x += p.r.uniform(-4, 4)
            pts.append((x, k * 8 + 4))
        p.limb(pts, 1.6, 0.5, mul(BARK, 0.8))
    for _ in range(3):  # lichen
        p.blob(p.r.uniform(0, 32), p.r.uniform(0, 32), 1.2, 0.8, p.r.choice([MOSS, mul(OCHRE, 0.8)]), 0.4, shade=False)
    out = p.finish(seed)
    bg = Image.new("RGBA", (T, T), UMBER_D + (255,))
    bg.alpha_composite(out)
    return bg


def door(seed=0):
    """a round-topped plank door with a knot and an iron ring"""
    p = Painter(seed)
    p.poly([(7, 31), (7, 12), (10, 6), (16, 3), (22, 6), (25, 12), (25, 31)], BARK)
    for x in (12, 16, 20):
        p.limb([(x, 5), (x + 0.4, 31)], 0.6, 0.6, UMBER)
    p.blob(13, 19, 1.4, 2, UMBER_D, 0.3)
    p.d.ellipse([19.5 * S, 17 * S, 23 * S, 21 * S], outline=(60, 60, 60), width=int(0.9 * S))
    return p.finish(seed)


def stairs_down(seed=0):
    """a hole among roots, steps going down into the dark"""
    p = Painter(seed)
    p.blob(16, 17, 13, 10, (24, 18, 16), 0.15)
    for i in range(4):
        p.blob(16, 10 + i * 4, 10 - i * 2, 1.6, UMBER if i % 2 else BARK, 0.1)
    for a in (0.3, 2.4, 3.6, 5.6):
        x, y = 16 + math.cos(a) * 12, 17 + math.sin(a) * 9
        p.limb([(x, y), ((x + 16) / 2 + 2, (y + 17) / 2), (16 + math.cos(a) * 5, 17 + math.sin(a) * 4)], 2, 0.6, BARK)
    return p.finish(seed)


def fountain(seed=0):
    """a spring in a ring of mossy stones"""
    p = Painter(seed)
    for i in range(10):
        a = 2 * math.pi * i / 10
        p.blob(16 + math.cos(a) * 11, 17 + math.sin(a) * 9, 3.2, 2.6, p.r.choice([SLATE, MOSS]), 0.2)
    p.blob(16, 17, 8.5, 6.5, WATER, 0.08)
    p.blob(14, 15, 3, 1.4, WATER_L, 0.2)
    p.blob(19, 19, 1.6, 0.8, WATER_L, 0.2)
    return p.finish(seed)


# ---------------------------------------------------------------- folk and beasts
def wanderer(seed=1):
    """the hero: an adventurer in a mail shirt and a long cloak, a sword up,
    a round shield, a weathered face under a helm"""
    p = Painter(seed)
    p.poly([(9, 31), (10, 15), (16, 12), (22, 15), (23, 31)], (96, 58, 44))   # cloak
    p.poly([(11.5, 30), (12, 17), (16, 15), (20, 17), (20.5, 30)], (128, 132, 136))  # mail
    for y in range(18, 30, 2):
        p.limb([(12.5, y), (19.5, y)], 0.35, 0.35, (96, 100, 104))
    p.limb([(13.5, 29), (13, 31.5)], 2.2, 2.6, UMBER)                # boots
    p.limb([(18.5, 29), (19, 31.5)], 2.2, 2.6, UMBER)
    p.limb([(12, 22), (20, 21.5)], 1.2, 1.2, OCHRE)                  # belt
    p.limb([(21, 17), (24, 13)], 2.2, 1.8, (128, 132, 136))          # sword arm
    p.poly([(23.5, 13), (25, 1.5), (26.5, 13)], (200, 206, 200))     # blade
    p.limb([(22, 13.5), (28, 12.5)], 1.2, 1.2, OCHRE)                # guard
    p.blob(9.5, 21, 4.6, 5.2, (118, 50, 40), 0.05)                   # shield
    p.blob(9.5, 21, 1.4, 1.6, OCHRE, 0.1)
    p.blob(16, 10, 3.4, 3.8, SKIN, 0.06)                             # face
    p.poly([(15.8, 10), (17.4, 13), (15.6, 12.4)], (160, 118, 82))   # nose
    p.dot(14.8, 9.6, 0.6, (30, 24, 20)); p.dot(17.2, 9.6, 0.6, (30, 24, 20))
    p.blob(16, 6.8, 4, 2.6, (128, 132, 136), 0.05)                   # helm
    p.limb([(16, 4), (16, 8.4)], 0.8, 0.8, (96, 100, 104))
    return p.finish(seed)


def goblin(seed=2):
    """long ears and nose, big yellow eyes, a ragged coat, a knobbly club"""
    p = Painter(seed)
    p.poly([(22, 15), (27, 4), (28.4, 5), (24, 15.6)], (150, 150, 140))   # notched blade
    p.limb([(21, 16), (24, 15)], 1.2, 1.2, BARK)
    p.poly([(10, 30), (11, 18), (16, 15), (21, 18), (23, 30), (20, 27), (17, 30), (14, 27)], OLIVE)
    p.poly([(12, 19), (16, 17), (20, 19), (19.5, 24), (12.5, 24)], (112, 96, 80))  # a scrap of leather
    p.limb([(11, 19), (9, 24), (10, 27)], 2, 1.4, SKIN_G)            # arms
    p.limb([(21, 19), (22, 15)], 2, 1.4, SKIN_G)
    p.limb([(13, 29), (12, 31)], 1.8, 2.4, SKIN_G)                   # feet
    p.limb([(19, 29), (20, 31)], 1.8, 2.4, SKIN_G)
    p.poly([(11, 10), (5.5, 7.5), (10.5, 12.5)], SKIN_G)              # ears
    p.poly([(21, 10), (26.5, 7.5), (21.5, 12.5)], SKIN_G)
    p.blob(16, 11, 5, 4.6, SKIN_G, 0.1)                             # head
    p.poly([(15.4, 10.6), (14.4, 16), (17.2, 13)], mul(SKIN_G, 0.85))  # nose
    p.dot(13.4, 10, 0.9, EYE); p.dot(18.6, 10, 0.9, EYE)
    p.dot(13.6, 10.1, 0.4, (24, 16, 12)); p.dot(18.8, 10.1, 0.4, (24, 16, 12))
    p.limb([(13, 14.4), (15.6, 15), (18.4, 14.4)], 0.5, 0.5, (60, 40, 32), shade=False)  # mouth
    return p.finish(seed)


def troll(seed=3):
    """huge, mossy and stooped, like a boulder that got up"""
    p = Painter(seed)
    p.blob(16, 19, 12, 10, (96, 104, 84), 0.15)                     # body
    for _ in range(7):
        p.blob(p.r.uniform(6, 26), p.r.uniform(11, 26), 2.4, 1.6, MOSS, 0.35)
    p.limb([(6, 18), (4, 25), (5, 30)], 4, 3, (96, 104, 84))         # long arms
    p.limb([(26, 18), (28, 25), (27, 30)], 4, 3, (96, 104, 84))
    p.blob(16, 9, 5.5, 4.5, (110, 116, 92), 0.1)                    # small head
    p.poly([(15, 9), (14, 15), (18, 11)], (90, 96, 74))             # nose
    p.dot(13.8, 8.2, 0.55, EYE); p.dot(18.2, 8.2, 0.55, EYE)
    p.limb([(11, 30), (11, 31.5)], 4, 4.5, (80, 86, 70))
    p.limb([(21, 30), (21, 31.5)], 4, 4.5, (80, 86, 70))
    return p.finish(seed)


def wyrm(seed=4):
    """a red dragon: crouched, wings up, a long knobbly neck and crest"""
    p = Painter(seed)
    p.poly([(15, 17), (6, 3), (9, 11), (3, 8), (8, 15), (2, 15), (12, 21)], (120, 52, 40))  # wing
    p.poly([(9, 11), (6, 3), (7.5, 9)], (150, 70, 50))
    p.blob(17, 21, 8, 6, RUST, 0.1)                                  # body
    p.limb([(10, 24), (4, 27), (3, 30), (8, 30)], 3, 1, RUST)        # tail
    p.limb([(20, 17), (22, 11), (21, 6)], 4, 3, (170, 80, 52))       # neck
    for (x, y) in ((21.5, 14), (22, 10.5), (21.5, 7)):
        p.poly([(x - 1, y), (x - 3.2, y - 1.6), (x - 0.4, y - 1.6)], OCHRE)   # crest
    p.blob(23, 5, 4, 2.6, (170, 80, 52), 0.08, rot=-0.2)             # head
    p.poly([(25.5, 4), (30, 5.5), (25.5, 7)], (170, 80, 52))         # snout
    p.poly([(21, 3.4), (19, 0.6), (22.4, 2.6)], BONE)                # horn
    p.dot(23.4, 4.4, 0.55, EYE)
    p.limb([(13, 25), (12, 30)], 2.6, 2.2, RUST)                     # legs
    p.limb([(21, 25), (22, 30)], 2.6, 2.2, RUST)
    return p.finish(seed)


# ---------------------------------------------------------------- things
def potion(seed=5):
    """a round glass flask, half full of something ruby, stoppered"""
    p = Painter(seed)
    p.blob(16, 21, 7.5, 7.5, (118, 132, 130), 0.03)                  # glass
    p.poly([(9, 21), (23, 21), (21.5, 26.5), (16, 28.6), (10.5, 26.5)], (112, 30, 40))  # potion
    p.limb([(10, 21), (22, 21)], 0.8, 0.8, (196, 70, 90))
    p.poly([(14, 15), (14, 8), (18, 8), (18, 15)], (150, 168, 170))  # neck
    p.blob(16, 6.6, 2.6, 2, BARK, 0.12)                              # cork
    p.blob(12.6, 18, 1, 2.4, (230, 236, 236), 0.2)                   # shine
    return p.finish(seed)


def scroll(seed=6):
    """a curled sheet of bark-paper tied with a red cord"""
    p = Painter(seed)
    p.poly([(7, 9), (25, 7), (26, 24), (8, 26)], BONE)
    p.blob(7.5, 17.5, 2, 9, (196, 178, 140), 0.05)
    p.blob(25.5, 15.5, 2, 9, (196, 178, 140), 0.05)
    for y in (12, 15, 18, 21):
        p.limb([(11, y + 0.3), (21, y - 0.4)], 0.5, 0.5, (120, 96, 70))
    p.limb([(16, 7), (16.5, 26)], 1, 1, RUST)
    p.blob(16.3, 17, 1.6, 1.4, RUST, 0.2)
    return p.finish(seed)


def blade(seed=7):
    """a leaf-shaped sword with a root-wound hilt"""
    p = Painter(seed)
    p.poly([(23, 4), (27, 3), (26, 7), (14, 21), (11, 19)], (168, 176, 170))
    p.poly([(24, 5), (26, 4), (25.6, 6), (14.5, 19.5)], (214, 220, 210))
    p.limb([(9, 17), (17, 24)], 1.6, 1.6, OCHRE)                    # guard
    p.limb([(13, 21), (6, 28)], 2, 1.6, BARK)                       # hilt
    p.dot(5.6, 28.4, 1.4, OCHRE)
    return p.finish(seed)


def chest(seed=8):
    """a box of bark and old iron, a little lopsided"""
    p = Painter(seed)
    p.poly([(5, 14), (27, 12), (27, 27), (5, 28)], BARK)
    p.blob(16, 13, 11.4, 4, (126, 96, 64), 0.05)
    p.limb([(5, 18), (27, 16.5)], 1.2, 1.2, (70, 70, 72))
    p.limb([(11, 12), (11, 28)], 1.2, 1.2, (70, 70, 72))
    p.limb([(21, 11), (21, 27)], 1.2, 1.2, (70, 70, 72))
    p.blob(16, 19, 1.6, 2, OCHRE, 0.1)
    return p.finish(seed)


def main():
    out = sys.argv[1]
    layout = ["wwwwwwwww", "wFpGpDpTw", "d.p.P.R.w", "wQpCpXp>w", "wwwwwwwww"]
    things = {'F': wanderer, 'G': goblin, 'D': wyrm, 'T': troll, 'P': potion, 'R': scroll,
              'C': chest, 'X': blade}
    W, H = len(layout[0]), len(layout)
    img = Image.new("RGBA", (W * T, H * T))
    for y, row in enumerate(layout):
        for x, ch in enumerate(row):
            seed = y * 31 + x
            if ch == 'w':
                tile = wall(seed)
            elif ch == 'd':
                tile = floor(seed)
                tile.alpha_composite(door(seed))
            elif ch == '>':
                tile = floor(seed)
                tile.alpha_composite(stairs_down(seed))
            elif ch == 'Q':
                tile = floor(seed)
                tile.alpha_composite(fountain(seed))
            else:
                tile = floor(seed)
                if ch in things:
                    tile.alpha_composite(things[ch](seed))
            img.alpha_composite(tile, (x * T, y * T))
    img.convert("RGB").resize((W * T * 2, H * T * 2), Image.NEAREST).save(out)


if __name__ == "__main__":
    main()
