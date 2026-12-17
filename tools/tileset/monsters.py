"""Fendeep stage 2: the monsters, painted.

Every monster is drawn from a body plan chosen by its class (NetHack's
monster letter) and shaped by what NetHack says about it: its colour, its
size and words in its name (a lord wears a crown, a wizard a pointed hat, a
soldier a helm and spear, a dwarf a beard). Nothing is copied from another
tileset: these are Trimhack's own drawings, made here in code.

monster_tile(m, seed) -> a 32x32 RGBA tile (see-through round the figure).
m is a dict: name, cls (NetHack's monster class number), color, size."""
import math

from PIL import Image

import sample_fae as F
from sample_fae import (BIG, BONE, EYE, MOSS, OCHRE, RUST, S, SKIN, SKIN_G, T, UMBER,
                        UMBER_D, Painter, mul, mute)

# NetHack's monster classes (monsym.h order, from 1)
(ANT, BLOB, COCKATRICE, DOG, EYE_, FELINE, GREMLIN, HUMANOID, IMP, JELLY, KOBOLD, LEPRECHAUN,
 MIMIC, NYMPH, ORC, PIERCER, QUADRUPED, RODENT, SPIDER, TRAPPER, UNICORN, VORTEX, WORM, XAN,
 LIGHT, ZRUTY, ANGEL, BAT, CENTAUR, DRAGON, ELEMENTAL, FUNGUS, GNOME, GIANT, INVISIBLE,
 JABBERWOCK, KOP, LICH, MUMMY, NAGA, OGRE, PUDDING, QUANTMECH, RUSTMONST, SNAKE, TROLL, UMBER_,
 VAMPIRE, WRAITH, XORN, YETI, ZOMBIE, HUMAN, GHOST, GOLEM, DEMON, EEL, LIZARD, WORM_TAIL) = range(1, 60)

# NetHack's colours, muted a little less than the objects': creatures should read
NHC = [mute(c, 0.8) for c in [
    (60, 54, 62), (156, 50, 42), (74, 128, 58), (126, 92, 56), (62, 80, 150), (136, 64, 130),
    (56, 126, 134), (156, 154, 146), (156, 154, 146), (206, 126, 52), (114, 176, 84),
    (214, 190, 84), (104, 136, 206), (196, 106, 186), (114, 186, 192), (230, 226, 214)]]

STEEL = (156, 160, 162)
STEEL_D = (104, 108, 112)
GOLD = (200, 164, 76)
LEATHER = (112, 78, 50)
WOOD = (122, 88, 56)
WHITE = (222, 218, 206)
INK = (28, 20, 18)
GLOW = (236, 220, 140)
RED_EYE = (220, 70, 40)
HAIR = [(70, 50, 34), (150, 110, 60), (40, 32, 28), (176, 150, 96), (120, 60, 36)]

SKINS = {
    "human": SKIN, "elf": mute((214, 190, 150)), "dwarf": mute((180, 124, 96)),
    "gnome": mute((168, 128, 90)), "hobbit": mute((196, 150, 110)), "orc": mute((120, 128, 88)),
    "kobold": mute((150, 92, 64)), "dead": mute((140, 150, 120)), "undead": mute((168, 160, 140)),
    "demon": mute((150, 56, 44)), "blue": mute((90, 110, 160)), "grey": (130, 130, 124),
}


def c(i):
    return NHC[(i or 0) % 16] if i is not None else NHC[7]


def has(name, *words):
    return any(w in name for w in words)


# ---------------------------------------------------------------- a scaled painter
class Fig:
    """a Painter whose drawings are made at full height and scaled to the
    monster's size, standing on the same ground line"""

    def __init__(self, seed, k=1.0, ox=0.0, ground=30.5):
        self.p = Painter(seed)
        self.r = self.p.r
        self.k, self.ox, self.g = k, ox, ground

    def X(self, x, y):
        return (16 + (x - 16) * self.k + self.ox, self.g + (y - self.g) * self.k)

    def pts(self, pts):
        return [self.X(x, y) for x, y in pts]

    def blob(self, cx, cy, rx, ry, col, wobble=0.12, n=28, rot=0.0, shade=True):
        x, y = self.X(cx, cy)
        self.p.blob(x, y, rx * self.k, ry * self.k, col, wobble, n, rot, shade)

    def poly(self, pts, col, shade=True):
        self.p.poly(self.pts(pts), col, shade)

    def limb(self, pts, w0, w1, col, shade=True):
        self.p.limb(self.pts(pts), w0 * self.k, w1 * self.k, col, shade)

    def dot(self, x, y, r, col):
        X, Y = self.X(x, y)
        self.p.dot(X, Y, max(0.35, r * self.k), col)

    def eyes(self, x0, x1, y, r=0.7, col=INK, glint=None):
        for x in (x0, x1):
            if glint:
                self.dot(x, y, r * 1.5, glint)
            self.dot(x, y, r, col)

    def finish(self, seed):
        return self.p.finish(seed)


SIZE_K = {0: 0.62, 1: 0.76, 2: 0.84, 3: 0.95, 4: 1.0, 5: 1.0, 6: 1.0, 7: 1.0}


def fig(m, seed, k=None, **kw):
    return Fig(seed, SIZE_K.get(m["size"], 0.84) if k is None else k, **kw)


# ---------------------------------------------------------------- upright folk
def folk(f, skin, cloth, o):
    """a standing figure. o: dict of options
    build: thin / normal / stocky / broad; robe; legs; hat; weapon; shield;
    beard; hair; ears; eyes; wings; tail; horns; cape; trim"""
    if SEX == "female" and o.get("face") not in ("skull", "hood") and not o.get("snakes"):
        # NetHack 5.0's female tile: no beard, long hair
        o = dict(o, beard=None, longhair=True)
        if not o.get("hair"):
            o["hair"] = F.rng(int(f.r.random() * 1e6)).choice(HAIR)
    build = o.get("build", "normal")
    w = {"thin": 0.85, "normal": 1.0, "stocky": 1.18, "broad": 1.35}[build]
    cx = 16
    hw = 4.6 * w           # half the width at the shoulders
    top = o.get("top", 15)  # the shoulders
    head_y = top - 4.6
    trim = o.get("trim", mul(cloth, 0.75))
    # behind: wings, cape, tail
    if o.get("wings") == "bat":
        wc = o.get("wingcol", mul(skin, 0.7))
        for s in (-1, 1):
            f.poly([(cx + s * 3, top + 2), (cx + s * 14, top - 8), (cx + s * 13, top + 2),
                    (cx + s * 15.5, top + 6), (cx + s * 10, top + 5), (cx + s * 11, top + 10),
                    (cx + s * 4, top + 6)], wc)
            f.limb([(cx + s * 3, top + 2), (cx + s * 14, top - 8)], 0.9, 0.5, mul(wc, 0.7), shade=False)
    elif o.get("wings") == "feather":
        wc = o.get("wingcol", WHITE)
        for s in (-1, 1):
            f.poly([(cx + s * 3, top + 1), (cx + s * 12, top - 10), (cx + s * 15, top - 4),
                    (cx + s * 13, top + 6), (cx + s * 8, top + 12), (cx + s * 4, top + 7)], wc)
            for i in range(3):
                f.limb([(cx + s * (6 + i * 2.6), top - 2 - i * 2), (cx + s * (6 + i * 2), top + 8 - i * 2)],
                       0.4, 0.3, mul(wc, 0.82), shade=False)
    if o.get("cape"):
        cc = o["cape"]
        f.poly([(cx - hw - 1.4, top + 1), (cx - hw - 3, 30.5), (cx + hw + 3, 30.5), (cx + hw + 1.4, top + 1)], cc)
    if o.get("tail"):
        tc = o.get("tailcol", skin)
        f.limb([(cx + 2, 25), (cx + 8, 27), (cx + 11, 23), (cx + 12, 19)], 1.4, 0.5, tc)
        f.poly([(cx + 11, 19.5), (cx + 13.6, 17), (cx + 12.8, 20.8)], tc)
    # legs and feet
    legcol = o.get("legs", mul(cloth, 0.8))
    boots = o.get("boots", UMBER)
    if not o.get("robe") and not o.get("nolegs"):
        for s in (-1, 1):
            f.limb([(cx + s * 2.2 * w, 23), (cx + s * 2.4 * w, 29.5)], 2.4 * w, 2.2 * w, legcol)
            f.limb([(cx + s * 2.4 * w, 29.2), (cx + s * 2.4 * w + s * 0.8, 30.6)], 2.4 * w, 2.8 * w, boots)
    # body
    if o.get("robe"):
        hem = 30.5 if not o.get("nolegs") else 27
        if o.get("ragged"):
            f.poly([(cx - hw, top + 1), (cx - hw - 3, hem), (cx - hw, hem - 2), (cx - 2, hem + 0.5), (cx, hem - 2.5),
                    (cx + 2.5, hem + 0.5), (cx + hw, hem - 2), (cx + hw + 3, hem), (cx + hw, top + 1)], cloth)
        else:
            f.poly([(cx - hw, top + 1), (cx - hw - 2.4, hem), (cx + hw + 2.4, hem), (cx + hw, top + 1)], cloth)
            f.limb([(cx - hw - 2.2, hem - 0.6), (cx + hw + 2.2, hem - 0.6)], 0.9, 0.9, trim, shade=False)
        if o.get("belt", True):
            f.limb([(cx - hw + 0.6, top + 8), (cx + hw - 0.6, top + 8)], 1.0, 1.0, o.get("beltcol", trim))
    else:
        f.poly([(cx - hw, top + 1), (cx - hw + 0.4, 24), (cx + hw - 0.4, 24), (cx + hw, top + 1)], cloth)
        if o.get("mail"):
            for y in range(int(top + 3), 24, 2):
                f.limb([(cx - hw + 1, y), (cx + hw - 1, y)], 0.35, 0.35, mul(cloth, 0.8), shade=False)
        if o.get("bare"):
            f.blob(cx, top + 4, hw - 0.6, 3.2, skin, 0.08)
        f.limb([(cx - hw + 0.5, 22.5), (cx + hw - 0.5, 22.5)], 1.1, 1.1, o.get("beltcol", LEATHER))
        if o.get("pattern") == "flowers":
            for (x, y) in ((cx - 2, top + 3.5), (cx + 2, top + 6), (cx - 1, top + 8.5)):
                f.dot(x, y, 0.9, (214, 80, 90))
                f.dot(x, y, 0.35, (240, 220, 90))
    # arms
    arm = o.get("arm", cloth)
    hand = o.get("hand", skin)
    weapon = o.get("weapon")
    # the left arm (the figure's right): hangs, or holds a shield
    f.limb([(cx - hw + 0.2, top + 1.5), (cx - hw - 1.4, top + 6.5), (cx - hw - 1.2, top + 9.5)], 2.0 * w, 1.6 * w, arm)
    f.dot(cx - hw - 1.2, top + 10.2, 1.1 * w, hand)
    if o.get("shield"):
        sc = o["shield"]
        f.blob(cx - hw - 1.6, top + 8, 3.6, 4.4, sc, 0.05)
        f.blob(cx - hw - 1.6, top + 8, 1.1, 1.3, mul(sc, 1.3) if sc != GOLD else STEEL, 0.1)
    # the right arm holds the weapon up
    wx, wy = cx + hw + 2.2, top + 5.6
    if weapon:
        f.limb([(cx + hw - 0.2, top + 1.5), (cx + hw + 1.6, top + 4.6), (wx, wy)], 2.0 * w, 1.6 * w, arm)
        draw_held(f, weapon, wx, wy)
        f.dot(wx, wy, 1.1 * w, hand)
    else:
        f.limb([(cx + hw - 0.2, top + 1.5), (cx + hw + 1.4, top + 6.5), (cx + hw + 1.2, top + 9.5)], 2.0 * w, 1.6 * w, arm)
        f.dot(cx + hw + 1.2, top + 10.2, 1.1 * w, hand)
    # neck, head, face
    f.limb([(cx, top + 1), (cx, top - 1.4)], 2.2, 2.2, skin)
    if o.get("hair") and o.get("longhair"):
        hc = o["hair"]
        f.poly([(cx - 4.2, head_y - 1), (cx - 5, top + 4), (cx + 5, top + 4), (cx + 4.2, head_y - 1)], hc)
    if o.get("ears") == "pointy":
        for s in (-1, 1):
            f.poly([(cx + s * 3, head_y), (cx + s * 6.4, head_y - 2.8), (cx + s * 3.2, head_y + 1.6)], skin)
    elif o.get("ears") == "long":
        for s in (-1, 1):
            f.poly([(cx + s * 3, head_y - 0.4), (cx + s * 8.4, head_y - 2.4), (cx + s * 3.4, head_y + 1.8)], skin)
    face = o.get("face", "plain")
    if face == "skull":
        f.blob(cx, head_y, 3.4, 3.8, BONE, 0.05)
        f.dot(cx - 1.3, head_y - 0.2, 1.0, INK)
        f.dot(cx + 1.3, head_y - 0.2, 1.0, INK)
        f.limb([(cx - 1.2, head_y + 2.4), (cx + 1.2, head_y + 2.4)], 0.5, 0.5, INK, shade=False)
    elif face == "hood":
        f.blob(cx, head_y, 4.0, 4.4, o.get("hoodcol", cloth), 0.06)
        f.blob(cx, head_y + 0.8, 2.6, 2.8, (14, 10, 10), 0.1, shade=False)
        f.eyes(cx - 1.1, cx + 1.1, head_y + 0.6, 0.5, o.get("eyes", GLOW))
    else:
        f.blob(cx, head_y, 3.3, 3.7, skin, 0.06)
        if face == "snout":
            f.blob(cx + 0.4, head_y + 1.6, 2.2, 1.5, mul(skin, 0.9), 0.1)
            f.dot(cx - 0.4, head_y + 1.2, 0.35, INK); f.dot(cx + 1.2, head_y + 1.2, 0.35, INK)
        elif face != "flat":
            f.poly([(cx - 0.1, head_y - 0.2), (cx + 1.0 * o.get("nose", 1), head_y + 2.2), (cx - 0.5, head_y + 1.8)], mul(skin, 0.82))
        ec = o.get("eyes", INK)
        f.eyes(cx - 1.25, cx + 1.25, head_y - 0.4, 0.5, ec, glint=o.get("glint"))
        if o.get("fangs"):
            f.poly([(cx - 0.9, head_y + 2.3), (cx - 0.5, head_y + 3.4), (cx - 0.2, head_y + 2.3)], WHITE, shade=False)
            f.poly([(cx + 0.9, head_y + 2.3), (cx + 0.5, head_y + 3.4), (cx + 0.2, head_y + 2.3)], WHITE, shade=False)
        if o.get("tusks"):
            for s in (-1, 1):
                f.poly([(cx + s * 1.2, head_y + 2.2), (cx + s * 2.2, head_y + 0.6), (cx + s * 1.8, head_y + 2.4)], BONE, shade=False)
    if o.get("beard"):
        bc = o["beard"]
        f.poly([(cx - 3, head_y + 0.8), (cx - 2.4, head_y + 5.6), (cx, head_y + 7.6), (cx + 2.4, head_y + 5.6), (cx + 3, head_y + 0.8),
                (cx + 1.6, head_y + 2.2), (cx - 1.6, head_y + 2.2)], bc)
    if o.get("hair") and face not in ("hood", "skull"):
        hc = o["hair"]
        f.blob(cx, head_y - 2.6, 3.5, 1.8, hc, 0.15)
        if o.get("longhair"):
            for s in (-1, 1):
                f.limb([(cx + s * 3, head_y - 2), (cx + s * 3.6, head_y + 2), (cx + s * 3.4, head_y + 5)], 1.6, 1.0, hc)
    if o.get("goggles"):
        f.limb([(cx - 3.3, head_y - 0.6), (cx + 3.3, head_y - 0.6)], 0.6, 0.6, (50, 46, 44), shade=False)
        for ex in (cx - 1.4, cx + 1.4):
            f.dot(ex, head_y - 0.5, 1.15, (50, 46, 44))
            f.dot(ex, head_y - 0.5, 0.75, (150, 210, 190))
    if o.get("snakes"):
        for i in range(7):
            a = math.pi * (1.05 + i * 0.15)
            x0, y0 = cx + math.cos(a) * 3, head_y - 1 + math.sin(a) * 3
            f.limb([(x0, y0), (cx + math.cos(a) * 6, head_y - 1 + math.sin(a) * 5.4),
                    (cx + math.cos(a + 0.3) * 7.4, head_y - 1 + math.sin(a + 0.3) * 6.4)], 1.0, 0.6, (90, 130, 70))
    if o.get("horns"):
        hc = o.get("horncol", BONE)
        for s in (-1, 1):
            f.limb([(cx + s * 2.2, head_y - 2.4), (cx + s * 4.2, head_y - 5), (cx + s * 3.6, head_y - 7)], 1.3, 0.4, hc)
    draw_hat(f, o.get("hat"), cx, head_y, o)
    # in front
    if o.get("lamp"):
        f.dot(cx - hw - 1.2, top + 12, 1.6, GLOW)


def draw_hat(f, hat, cx, hy, o):
    if not hat:
        return
    if hat == "crown":
        f.poly([(cx - 3.4, hy - 2.2), (cx - 3.6, hy - 5.4), (cx - 1.8, hy - 3.8), (cx, hy - 6), (cx + 1.8, hy - 3.8),
                (cx + 3.6, hy - 5.4), (cx + 3.4, hy - 2.2)], GOLD)
        f.dot(cx, hy - 3.4, 0.6, (180, 40, 50))
    elif hat == "circlet":
        f.limb([(cx - 3.3, hy - 2), (cx + 3.3, hy - 2)], 0.9, 0.9, GOLD)
    elif hat == "helm":
        f.blob(cx, hy - 1.8, 3.8, 2.8, o.get("helmcol", STEEL), 0.05)
        f.limb([(cx, hy - 1.6), (cx, hy + 1.4)], 0.8, 0.8, mul(o.get("helmcol", STEEL), 0.7))
    elif hat == "winged":
        f.blob(cx, hy - 1.8, 3.8, 2.8, STEEL, 0.05)
        for s in (-1, 1):
            f.poly([(cx + s * 3, hy - 2.4), (cx + s * 7, hy - 6.4), (cx + s * 5.6, hy - 2.4), (cx + s * 7, hy - 3.4)], WHITE)
    elif hat == "horned":
        f.blob(cx, hy - 1.8, 3.8, 2.8, STEEL_D, 0.05)
        for s in (-1, 1):
            f.limb([(cx + s * 3.2, hy - 2.2), (cx + s * 6, hy - 4), (cx + s * 6.2, hy - 6.4)], 1.3, 0.5, BONE)
    elif hat == "pointed":
        hc = o.get("hatcol", (70, 60, 120))
        f.poly([(cx - 5.4, hy - 1.8), (cx + 1.4, hy - 11.5), (cx + 5.4, hy - 1.8)], hc)
        f.blob(cx, hy - 1.9, 5.6, 1.1, hc, 0.05)
        if o.get("stars"):
            f.dot(cx - 0.4, hy - 5, 0.5, GOLD); f.dot(cx + 1.6, hy - 7.6, 0.4, GOLD)
    elif hat == "cap":           # a gnome's tall soft cap
        hc = o.get("hatcol", (150, 50, 42))
        f.poly([(cx - 4, hy - 1.4), (cx + 4.4, hy - 9), (cx + 4, hy - 1.4)], hc)
    elif hat == "hood":
        hc = o.get("hatcol", (80, 70, 60))
        f.poly([(cx - 4, hy + 2), (cx - 4.2, hy - 2.6), (cx, hy - 5), (cx + 4.2, hy - 2.6), (cx + 4, hy + 2),
                (cx + 3, hy - 1.4), (cx - 3, hy - 1.4)], hc)
    elif hat == "fedora":
        f.blob(cx, hy - 2.2, 5.6, 1.0, (120, 90, 56), 0.05)
        f.blob(cx, hy - 3.6, 3.2, 2.0, (120, 90, 56), 0.05)
        f.limb([(cx - 3, hy - 2.8), (cx + 3, hy - 2.8)], 0.6, 0.6, (60, 40, 30), shade=False)
    elif hat == "straw":
        f.blob(cx, hy - 2.2, 6.0, 1.2, (204, 176, 104), 0.05)
        f.blob(cx, hy - 3.4, 3.0, 1.6, (204, 176, 104), 0.05)
    elif hat == "kabuto":
        f.blob(cx, hy - 1.8, 4.2, 2.6, (60, 50, 50), 0.05)
        f.poly([(cx - 3, hy - 3), (cx - 4.6, hy - 7.6), (cx, hy - 3.6), (cx + 4.6, hy - 7.6), (cx + 3, hy - 3)], GOLD)
    elif hat == "bandana":
        f.blob(cx, hy - 2.4, 3.6, 1.5, (150, 40, 40), 0.1)
    elif hat == "mitre":
        f.poly([(cx - 3.2, hy - 1.8), (cx - 2.6, hy - 7), (cx, hy - 9), (cx + 2.6, hy - 7), (cx + 3.2, hy - 1.8)], WHITE)
        f.limb([(cx, hy - 8.5), (cx, hy - 2)], 0.7, 0.7, GOLD, shade=False)
    elif hat == "cowl":
        f.poly([(cx - 4.4, hy + 3), (cx - 4.4, hy - 2.6), (cx, hy - 5.4), (cx + 4.4, hy - 2.6), (cx + 4.4, hy + 3)],
               o.get("hatcol", (70, 66, 60)))
        f.blob(cx, hy + 0.4, 2.8, 3.2, o.get("facecol", (20, 14, 14)), 0.08, shade=False)


def draw_held(f, wpn, x, y):
    """a weapon or tool held at x,y, upright"""
    if wpn == "sword":
        f.poly([(x - 0.7, y), (x - 0.4, y - 11), (x, y - 12.5), (x + 0.4, y - 11), (x + 0.7, y)], (204, 208, 204))
        f.limb([(x - 2.2, y - 0.6), (x + 2.2, y - 0.6)], 0.9, 0.9, GOLD)
    elif wpn == "dagger":
        f.poly([(x - 0.5, y), (x, y - 6), (x + 0.5, y)], (204, 208, 204))
    elif wpn == "spear":
        f.limb([(x, y + 7), (x, y - 12)], 0.8, 0.8, WOOD)
        f.poly([(x - 1, y - 11.5), (x, y - 15), (x + 1, y - 11.5)], STEEL)
    elif wpn == "trident":
        f.limb([(x, y + 7), (x, y - 11)], 0.8, 0.8, (160, 150, 120))
        for d in (-1.6, 0, 1.6):
            f.limb([(x + d, y - 10.6), (x + d, y - 14)], 0.5, 0.5, STEEL)
        f.limb([(x - 1.6, y - 10.6), (x + 1.6, y - 10.6)], 0.5, 0.5, STEEL)
    elif wpn == "axe":
        f.limb([(x, y + 3), (x, y - 10)], 0.9, 0.9, WOOD)
        f.poly([(x, y - 9.6), (x + 4, y - 12), (x + 4.4, y - 6), (x, y - 7)], STEEL)
    elif wpn == "club":
        f.limb([(x, y + 1), (x + 1, y - 9)], 1.0, 2.6, WOOD)
    elif wpn == "staff":
        f.limb([(x, y + 9), (x, y - 13)], 0.9, 0.9, WOOD)
        f.dot(x, y - 13.4, 1.3, (120, 190, 220))
    elif wpn == "pick":
        f.limb([(x, y + 2), (x, y - 9)], 0.8, 0.8, WOOD)
        f.limb([(x - 4, y - 8), (x, y - 9.6), (x + 4, y - 8)], 1.0, 0.5, STEEL)
    elif wpn == "bow":
        f.limb([(x + 1, y - 9), (x + 3, y - 4), (x + 3, y + 1), (x + 1, y + 6)], 0.9, 0.9, WOOD)
        f.limb([(x + 1, y - 9), (x + 1, y + 6)], 0.3, 0.3, WHITE, shade=False)
    elif wpn == "mace":
        f.limb([(x, y + 1), (x, y - 7)], 0.8, 0.8, WOOD)
        f.blob(x, y - 8.4, 1.8, 1.8, STEEL, 0.1)
    elif wpn == "scythe":
        f.limb([(x, y + 8), (x, y - 12)], 0.8, 0.8, (90, 80, 70))
        f.limb([(x, y - 12), (x - 6, y - 11), (x - 9, y - 8)], 1.2, 0.3, STEEL)
    elif wpn == "camera":
        f.blob(x + 0.6, y - 0.4, 2.0, 1.4, (50, 50, 54), 0.05)
        f.dot(x + 0.6, y - 0.4, 0.7, (140, 160, 190))
    elif wpn == "whip":
        f.limb([(x, y), (x + 3, y - 4), (x + 6, y - 2), (x + 7, y + 3)], 0.7, 0.3, LEATHER)
    elif wpn == "flail":
        f.limb([(x, y + 1), (x, y - 6)], 0.8, 0.8, WOOD)
        f.limb([(x, y - 6), (x + 2.6, y - 8.4)], 0.3, 0.3, STEEL_D, shade=False)
        f.blob(x + 3.4, y - 9, 1.5, 1.5, STEEL, 0.15)
    elif wpn == "syringe":
        f.limb([(x, y), (x + 0.8, y - 5)], 1.1, 1.1, (200, 220, 214))
        f.limb([(x + 0.2, y - 1.6), (x + 0.6, y - 4.2)], 0.7, 0.7, (110, 200, 90), shade=False)
        f.limb([(x + 0.8, y - 5), (x + 1.1, y - 7.4)], 0.25, 0.2, STEEL, shade=False)
    elif wpn == "wand":
        f.limb([(x, y), (x + 1, y - 6)], 0.7, 0.7, (170, 160, 150))
        f.dot(x + 1.1, y - 6.6, 1.0, GLOW)
    elif wpn == "lamp":
        f.blob(x, y + 1, 1.6, 2.0, GLOW, 0.1)
    elif wpn == "coins":
        f.blob(x, y + 0.6, 1.8, 1.2, GOLD, 0.2)


# ---------------------------------------------------------------- people: what each one wears
def person(m, seed):
    """@ and the other folk who stand like people (h, G, K, k, o, l, n, i, Q, ...)"""
    n, cl = m["name"], m["cls"]
    cloth = c(m["color"])
    skin = SKINS["human"]
    o = {}
    r = F.rng(seed)
    female = has(n, "woman", "priestess", "nymph", "nurse", "valkyrie", "Medusa", "Norn", "Neferet",
                 "succubus", "Oracle", "queen", "Elwing", "erinys", "watch captain") and "incubus" not in n
    hair = r.choice(HAIR)
    # the race
    if has(n, "elf", "Elvenking", "Earendil", "Elwing"):
        skin, o["ears"], o["build"] = SKINS["elf"], "pointy", "thin"
        hair = r.choice([(214, 196, 140), (60, 46, 36), (170, 120, 70)])
    elif has(n, "dwarf"):
        skin, o["build"], o["beard"] = SKINS["dwarf"], "stocky", r.choice([(150, 70, 40), (90, 70, 56), (190, 160, 110)])
        o["hat"], o["weapon"] = "helm", "pick" if "lord" not in n else "axe"
    elif has(n, "hobbit"):
        skin, o["build"] = SKINS["hobbit"], "stocky"
        o["boots"] = mul(SKINS["hobbit"], 0.8)
    elif has(n, "gnome") or cl == GNOME:
        skin, o["build"], o["nose"] = SKINS["gnome"], "stocky", 1.8
        o["hat"], o["hatcol"] = "cap", cloth
        o["beard"] = WHITE if "lord" in n or "king" in n or "Gnome" in n else r.choice([(180, 170, 150), (120, 90, 60)])
        cloth = mul(OCHRE, 0.8) if cl == GNOME else cloth
    elif cl == ORC or has(n, "orc", "Uruk", "snaga", "Goblin"):
        skin, o["ears"], o["tusks"], o["build"] = SKINS["orc"], "pointy", True, "stocky"
        o["eyes"] = RED_EYE
        cloth = mul(cloth, 0.8)
        o["weapon"] = "club" if "hill" in n else r.choice(["axe", "club", "spear"])
        if "goblin" in n:
            skin, o["ears"], o["build"], o["tusks"] = SKIN_G, "long", "thin", False
            o["eyes"] = EYE
    elif cl == KOBOLD:
        skin, o["face"], o["build"] = mul(cloth, 1.0), "snout", "thin"
        cloth, o["tail"], o["eyes"] = LEATHER, True, RED_EYE
        o["weapon"] = "spear"
    elif cl == LEPRECHAUN:
        o["hat"], o["hatcol"], o["beard"] = "pointed", (60, 120, 60), (180, 80, 40)
        cloth = (66, 126, 66)
        o["weapon"] = "coins"
    elif cl == NYMPH:
        cloth, o["hair"], o["longhair"] = cloth, hair, True
        o["robe"], o["build"] = True, "thin"
        o["ears"] = "pointy"
    elif cl == IMP:
        skin, o["horns"], o["tail"], o["ears"] = mul(cloth, 1.0), True, True, "pointy"
        o["bare"], cloth, o["eyes"] = True, mul(cloth, 0.7), GLOW
        o["build"] = "thin"
        if n == "imp" or "quasit" in n:
            o["wings"] = "bat"
    elif cl == QUANTMECH and "genetic" in n:
        # NetHack 5.0's genetic engineer: a lab coat, goggles, a syringe of green
        o["hat"], o["weapon"], cloth = None, "syringe", (214, 216, 210)
        o["robe"], o["belt"], o["goggles"] = True, False, True
        o["hair"] = (60, 46, 36)
    elif cl == QUANTMECH:
        o["hat"], o["weapon"], cloth = None, "wand", (190, 190, 180)
        o["robe"], o["glint"] = True, (140, 200, 220)
    elif cl == GREMLIN and "gargoyle" in n:
        skin, o["horns"], o["eyes"], o["build"] = (132, 130, 124), True, RED_EYE, "stocky"
        o.update(bare=True, wings="bat", wingcol=(100, 98, 94), fangs=True, tail=True)
        cloth = (110, 108, 102)
        o["legs"], o["arm"], o["boots"] = cloth, skin, mul(cloth, 0.8)
    elif cl == GREMLIN:
        skin, o["ears"], o["eyes"], o["build"] = (74, 120, 70), "long", RED_EYE, "thin"
        o["bare"] = True
        cloth = (70, 100, 60)
    elif cl == HUMANOID:   # h: dwarves, hobbits, bugbears, mind flayers
        if "bugbear" in n:
            skin, o["face"], o["build"], cloth = (150, 110, 64), "snout", "broad", (110, 80, 50)
            o["weapon"], o["ears"] = "mace", "pointy"
        elif "mind flayer" in n:
            skin, o["robe"], cloth = (150, 110, 170), True, cloth
            o["eyes"], o["face"] = (240, 240, 230), "flat"
            o["tentacles"] = True
    # the trade, from the name
    if has(n, "wizard", "apprentice", "Wizard of Yendor", "Neferet", "Thoth Amon", "Dark One", "mage", "Shaman"):
        if cloth in (NHC[7], NHC[8], NHC[15]):
            cloth = (72, 62, 122)
        o.update(robe=True, hat="pointed", hatcol=mul(cloth, 0.9), weapon="staff", stars=True)
        o["beard"] = o.get("beard") or (WHITE if "Yendor" in n or "Thoth" in n else None)
        if "Yendor" in n:
            o["hatcol"], cloth, o["eyes"] = (60, 40, 100), (70, 48, 110), RED_EYE
    elif has(n, "monk", "Grand Master", "Master Kaen", "abbot", "roshi"):
        o.update(robe=True, belt=True, hair=None)
        cloth = (176, 110, 48) if "abbot" not in n else (110, 76, 50)
    elif has(n, "acolyte", "aligned priest"):
        o.update(robe=True, weapon="mace")
    elif has(n, "priest", "Arch Priest"):
        o.update(robe=True, hat="mitre" if has(n, "high", "Arch") else None, weapon="mace")
    elif has(n, "healer", "nurse", "attendant", "Hippocrates"):
        o.update(robe=True)
        cloth = WHITE
        o["trim"] = (180, 50, 50)
        o["weapon"] = "wand" if "healer" in n else None
    elif has(n, "knight", "King Arthur", "page"):
        o.update(mail=True, hat="helm", shield=(120, 50, 44), weapon="sword")
        cloth = STEEL
        if "Arthur" in n:
            o["hat"] = "crown"
    elif has(n, "valkyrie", "warrior", "Norn"):
        o.update(mail=True, hat="winged", shield=(140, 120, 80), weapon="sword")
        cloth = STEEL
    elif has(n, "samurai", "Lord Sato", "Ashikaga", "ronin"):
        o.update(hat="kabuto", weapon="sword", mail=False)
        cloth = (150, 50, 44) if "samurai" in n else cloth
    elif has(n, "ninja", "rogue", "thug", "Master of Thieves", "Master Assassin", "Assassin"):
        o.update(hat="hood", hatcol=(50, 46, 50), weapon="dagger")
        cloth = (60, 56, 60) if "ninja" in n else (90, 70, 56)
    elif has(n, "ranger", "hunter", "Orion"):
        o.update(hat="hood", hatcol=(70, 100, 60), weapon="bow", cape=(70, 100, 60))
        cloth = (90, 80, 56)
    elif has(n, "barbarian", "chieftain", "Pelias"):
        o.update(bare=True, weapon="axe", build="broad", hair=(120, 70, 40), longhair=True)
        cloth = (110, 80, 50)
    elif has(n, "caveman", "cavewoman", "neanderthal", "Shaman Karnov"):
        o.update(weapon="club", build="stocky", hair=(70, 50, 36), longhair=True)
        o["beard"] = (70, 50, 36) if not female else None
        cloth = (126, 96, 60)
    elif has(n, "archeologist", "student", "Lord Carnarvon"):
        o.update(hat="fedora", weapon="pick")
        cloth = (150, 126, 84)
    elif has(n, "tourist", "guide", "Twoflower"):
        o.update(hat="straw", weapon="camera", pattern="flowers")
        cloth = (90, 150, 190)
    elif has(n, "soldier", "sergeant", "lieutenant", "captain", "guard", "watchman", "watch captain"):
        o.update(hat="helm", weapon="spear", mail=True)
        if has(n, "lieutenant", "captain"):
            o["weapon"], o["cape"] = "sword", (130, 40, 40)
        if "watch" in n:
            o["helmcol"], o["weapon"] = (120, 110, 90), "club"
    elif has(n, "shopkeeper", "Croesus"):
        o.update(weapon="coins")
        o["beard"] = (90, 70, 50)
        if "Croesus" in n:
            o["hat"], cloth = "crown", (150, 40, 130)
    elif has(n, "Oracle"):
        o.update(robe=True, hat="cowl", hatcol=(110, 70, 140), facecol=SKIN)
        cloth = (110, 70, 140)
    elif has(n, "Medusa"):
        o.update(robe=True, snakes=True, eyes=(200, 220, 80))
        skin = (110, 140, 96)
    elif has(n, "prisoner"):
        o.update(bare=False, ragged=True)
        cloth = (120, 110, 100)
    elif has(n, "doppelganger"):
        skin, o["face"] = (180, 180, 190), "flat"
        cloth = (150, 150, 160)
    elif has(n, "Elvenking", "elf-lord", "Earendil"):
        o.update(weapon="sword", cape=(60, 90, 60))
    elif "elf" in n:
        o.update(weapon="bow" if "Woodland" in n else "sword")
    # rank
    if has(n, "lord", "lady", "king", "queen", "Elvenking", "chieftain", "Lord ", "Master", "King"):
        if o.get("hat") in (None, "helm", "cap", "hood"):
            o["hat"] = "crown" if has(n, "king", "King", "queen") else "circlet"
    if female and not o.get("hair") and not o.get("snakes"):
        o["hair"], o["longhair"] = hair, True
    elif not o.get("hair") and cl == HUMAN and not o.get("hat"):
        o["hair"] = hair
    if "mind flayer" in n:
        o["hat"] = None
    f = fig(m, seed)
    folk(f, skin, cloth, o)
    if o.get("tentacles"):
        for d in (-1.4, -0.4, 0.6, 1.6):
            f.limb([(16 + d, 12.4), (16 + d * 1.3, 15), (16 + d, 17)], 0.8, 0.4, (130, 90, 150))
    return f


# ---------------------------------------------------------------- big folk: giants, ogres, trolls, yeti
def brute(m, seed):
    n, cl = m["name"], m["cls"]
    cloth = c(m["color"])
    o = {"build": "broad"}
    skin = SKIN
    if cl == GIANT:
        skin = {"stone": (140, 138, 130), "hill": (160, 120, 90), "fire": (190, 90, 60), "frost": (170, 190, 210),
                "storm": (120, 130, 170), "ettin": (150, 120, 100), "titan": (200, 180, 140),
                "minotaur": (120, 80, 56)}.get(next((k for k in ("stone", "hill", "fire", "frost", "storm", "ettin",
                                                                 "titan", "minotaur") if k in n), ""), (170, 130, 96))
        o.update(weapon="club", beard=mul(skin, 0.6), bare=True)
        cloth = (110, 86, 60)
        if "minotaur" in n:
            o.update(horns=True, face="snout", beard=None, weapon="axe")
        if "titan" in n:
            o.update(hat="circlet", robe=True, weapon="staff")
            cloth = (200, 196, 180)
    elif cl == OGRE:
        skin = (150, 120, 80)
        o.update(weapon="club", tusks=True, bare=True)
        cloth = (110, 86, 60)
        if "king" in n:
            o["hat"] = "crown"
        elif "lord" in n:
            o["hat"] = "helm"
    elif cl == TROLL:
        skin = {"ice": (170, 190, 200), "rock": (130, 126, 120), "water": (80, 130, 140),
                "Olog": (70, 80, 66)}.get(next((k for k in ("ice", "rock", "water", "Olog") if k in n), ""), (110, 122, 90))
        o.update(bare=True, nose=2, ears="long", eyes=RED_EYE)
        cloth = mul(skin, 0.7)
    elif cl == YETI:
        skin = c(m["color"]) if "ape" not in n else (120, 90, 64)
        if "yeti" in n:
            skin = (220, 220, 214)
        if "sasquatch" in n:
            skin = (120, 96, 70)
        o.update(bare=True, face="snout", build="broad")
        cloth = skin
        o["legs"], o["boots"], o["arm"] = skin, mul(skin, 0.8), skin
    f = fig(m, seed)
    if "ettin" in n:
        folk(f, skin, cloth, o)
        f.blob(20.6, 10, 2.8, 3.2, skin, 0.08)
        f.eyes(19.6, 21.6, 9.6, 0.5)
        return f
    folk(f, skin, cloth, o)
    if cl == TROLL or cl == YETI:
        for _ in range(4):
            f.blob(f.r.uniform(12, 20), f.r.uniform(16, 22), 1.4, 0.9, mul(skin, 0.8) if cl == YETI else MOSS, 0.4, shade=False)
    return f


# ---------------------------------------------------------------- the dead and the not quite
def undead(m, seed):
    n, cl = m["name"], m["cls"]
    cloth = c(m["color"])
    f = fig(m, seed)
    if cl == ZOMBIE:
        race = next((k for k in ("kobold", "gnome", "orc", "dwarf", "elf", "human", "ettin", "giant") if k in n), "human")
        skin = {"kobold": (120, 110, 80), "gnome": (140, 120, 90), "orc": (110, 120, 90), "dwarf": (150, 120, 100),
                "elf": (170, 176, 150), "human": SKINS["dead"], "ettin": (130, 120, 100), "giant": (140, 130, 110)}[race]
        if "ghoul" in n:
            skin = (150, 150, 130)
        folk(f, skin, mul(cloth, 0.7), {"ragged": False, "eyes": (220, 220, 140), "build": "thin",
                                         "legs": (80, 70, 60), "nose": 0.5})
        f.limb([(12, 20), (17, 18)], 0.5, 0.5, (60, 40, 40), shade=False)       # a tear
        f.limb([(19.6, 17.4), (22, 16.6)], 2.0, 1.6, skin)                        # reaching arm
    elif cl == MUMMY:
        wrap = (200, 186, 150) if "giant" not in n else (180, 168, 140)
        folk(f, wrap, wrap, {"face": "flat", "eyes": (30, 20, 16), "glint": (210, 190, 80), "legs": wrap,
                             "boots": mul(wrap, 0.9), "arm": wrap, "build": "normal"})
        for y in range(8, 30, 2):
            f.limb([(11, y + f.r.uniform(-0.5, 0.5)), (21, y + 0.8)], 0.35, 0.35, mul(wrap, 0.75), shade=False)
    elif cl == VAMPIRE:
        skin = (200, 196, 190)
        folk(f, skin, (40, 30, 36), {"cape": (110, 20, 30), "fangs": True, "eyes": RED_EYE, "hair": (24, 20, 20),
                                      "hat": "circlet" if "lord" in n else None})
        f.poly([(11, 13), (9.6, 9), (13, 13.4)], (110, 20, 30))  # the high collar
        f.poly([(21, 13), (22.4, 9), (19, 13.4)], (110, 20, 30))
    elif cl == LICH:
        robe = cloth if "master" not in n else (70, 30, 90)
        hat = "crown" if has(n, "master", "arch") else None
        folk(f, BONE, robe, {"robe": True, "face": "skull", "hat": hat, "weapon": "staff", "arm": robe,
                             "hand": BONE})
    elif cl == WRAITH:
        folk(f, (40, 40, 40), (40, 36, 44), {"robe": True, "ragged": True, "nolegs": True, "face": "hood",
                                              "hoodcol": (40, 36, 44), "eyes": (150, 220, 230), "belt": False,
                                              "hand": (100, 100, 110)})
        f.blob(16, 29, 6, 1.4, (60, 60, 70), 0.3, shade=False)
    elif cl == GHOST:
        if "shade" in n:
            folk(f, (30, 30, 34), (30, 30, 34), {"robe": True, "nolegs": True, "face": "hood", "hoodcol": (30, 30, 34),
                                                  "belt": False, "eyes": (200, 200, 220)})
        else:
            pale = (200, 206, 214)
            f.blob(16, 15, 7, 9, pale, 0.08)
            f.poly([(9, 15), (8, 28), (11, 26), (13, 29), (16, 26.4), (19, 29), (21, 26), (24, 28), (23, 15)], pale)
            f.dot(13.4, 12.6, 1.4, (40, 40, 56)); f.dot(18.6, 12.6, 1.4, (40, 40, 56))
            f.blob(16, 17.4, 1.2, 1.6, (40, 40, 56), 0.1, shade=False)
    return f


# ---------------------------------------------------------------- spirits from above and below
def angel(m, seed):
    n = m["name"]
    cloth = WHITE if "Angel" in n or "Aleax" in n else c(m["color"])
    skin = (220, 200, 160)
    wings = "feather"
    o = {"robe": True, "wings": wings, "weapon": "sword", "hair": (220, 196, 120), "glint": GLOW,
         "trim": GOLD, "beltcol": GOLD}
    if "couatl" in n:
        return serpent(m, seed, feathered=True)
    if "ki-rin" in n:
        return beast(m, seed)
    if "Archon" in n:
        o["hat"] = "crown"
    f = fig(m, seed)
    folk(f, skin, cloth, o)
    f.blob(16, 6.4, 3.0, 0.8, (240, 220, 130), 0.1, shade=False)   # a halo
    return f


def demon(m, seed):
    n = m["name"]
    col = c(m["color"])
    if has(n, "water demon"):
        skin = (80, 120, 140)
    elif has(n, "ice devil"):
        skin = (170, 190, 210)
    elif has(n, "bone devil"):
        skin = BONE
    elif has(n, "djinni"):
        skin = (100, 140, 180)
    elif has(n, "mail daemon"):
        skin = (100, 110, 150)
    else:
        skin = mul(col, 1.0) if col != NHC[7] else SKINS["demon"]
    o = {"horns": True, "tail": True, "eyes": GLOW, "bare": True, "build": "broad",
         "wings": "bat", "fangs": True}
    cloth = mul(skin, 0.7)
    if has(n, "succubus", "incubus"):
        o.update(build="thin", hair=(40, 26, 30), longhair="succubus" in n, bare=False, fangs=False)
        cloth = (120, 30, 60)
    if has(n, "marilith"):
        return serpent(m, seed, torso=(skin, {"horns": False, "hair": (40, 30, 30), "longhair": True,
                                              "weapon": "sword"}))
    if has(n, "vrock"):
        o.update(face="snout", horns=False, wingcol=(90, 80, 70))
    if has(n, "hezrou", "nalfeshnee"):
        o.update(face="snout", build="broad", wings=None if "hezrou" in n else "bat")
    if has(n, "erinys"):
        o.update(build="thin", hair=(30, 20, 20), longhair=True, weapon="whip", horns=False)
    if has(n, "balrog"):
        o.update(weapon="whip", wingcol=(60, 30, 26))
        skin = (140, 50, 30)
    if has(n, "pit fiend"):
        o.update(weapon="trident")
    if has(n, "Orcus"):
        o.update(weapon="wand", hat="crown", face="skull")
    if has(n, "Asmodeus", "Baalzebub", "Dispater", "Geryon", "Demogorgon", "Yeenoghu", "Juiblex"):
        o["hat"] = "crown"
    if has(n, "Yeenoghu"):
        o.update(face="snout", weapon="flail")
    if has(n, "Geryon"):
        return serpent(m, seed, torso=(skin, {"horns": True, "hat": "crown", "wings": "bat"}))
    if has(n, "Juiblex"):
        return blob(m, seed)
    if has(n, "Demogorgon"):
        o["face"] = "snout"
    if has(n, "djinni"):
        o.update(horns=False, tail=False, wings=None, nolegs=True, robe=True, hat=None, fangs=False)
        cloth = (90, 130, 170)
    if has(n, "mail daemon"):
        o.update(wings="bat", weapon="coins")
    if has(n, "sandestin"):
        o.update(wings=None, horns=False)
    # the Riders
    if has(n, "Death"):
        o = {"robe": True, "face": "skull", "weapon": "scythe", "hat": "cowl", "hatcol": (24, 22, 24),
             "facecol": BONE, "belt": False, "hand": BONE}
        skin, cloth = BONE, (24, 22, 24)
    elif has(n, "Pestilence"):
        o = {"robe": True, "face": "hood", "hoodcol": (80, 96, 50), "eyes": (190, 220, 80), "belt": False}
        skin, cloth = (120, 140, 80), (80, 96, 50)
    elif has(n, "Famine"):
        o = {"robe": True, "face": "skull", "build": "thin", "hat": "cowl", "hatcol": (100, 76, 50),
             "facecol": BONE, "belt": True}
        skin, cloth = BONE, (100, 76, 50)
    f = fig(m, seed)
    folk(f, skin, cloth, o)
    if has(n, "djinni"):
        f.limb([(16, 26), (14, 28), (17, 30), (15, 31)], 3, 0.8, (90, 130, 170))
    return f


def golem(m, seed):
    n = m["name"]
    mats = [("straw", (196, 170, 100)), ("paper", (220, 212, 190)), ("rope", (150, 120, 80)),
            ("gold", GOLD), ("leather", LEATHER), ("wood", WOOD), ("flesh", (170, 110, 96)),
            ("clay", (150, 100, 70)), ("stone", (140, 138, 130)), ("glass", (150, 180, 190)),
            ("iron", (110, 112, 118))]
    col = next((cc for k, cc in mats if k in n), c(m["color"]))
    f = fig(m, seed)
    # a blocky, heavy figure
    f.limb([(13, 24), (13, 30)], 3.4, 3.4, mul(col, 0.9))
    f.limb([(19, 24), (19, 30)], 3.4, 3.4, mul(col, 0.9))
    f.blob(16, 18, 7, 6.6, col, 0.06, n=8)
    f.limb([(9.5, 14), (7.4, 20), (8, 25)], 3.2, 3.0, mul(col, 0.95))
    f.limb([(22.5, 14), (24.6, 20), (24, 25)], 3.2, 3.0, mul(col, 0.95))
    f.blob(16, 9, 3.8, 3.4, col, 0.05, n=8)
    f.eyes(14.6, 17.4, 8.6, 0.6, (40, 30, 24), glint=(230, 200, 100) if "flesh" not in n else None)
    if "straw" in n or "rope" in n:
        for _ in range(8):
            x, y = f.r.uniform(10, 22), f.r.uniform(12, 24)
            f.limb([(x, y), (x + f.r.uniform(-2, 2), y + 2)], 0.35, 0.35, mul(col, 0.7), shade=False)
    if "flesh" in n:
        f.limb([(12, 15), (20, 21)], 0.4, 0.4, (70, 40, 40), shade=False)
        f.limb([(14, 7.4), (18, 7.4)], 0.4, 0.4, (70, 40, 40), shade=False)
    if "stone" in n or "clay" in n:
        f.limb([(13, 16), (16, 19), (15, 22)], 0.4, 0.4, mul(col, 0.6), shade=False)
    if "glass" in n:
        f.blob(13.6, 15.6, 1.2, 2.6, (230, 240, 244), 0.2, shade=False)
    return f


# ---------------------------------------------------------------- four legs
def beast(m, seed, o=None):
    """a four-legged animal seen from the side, facing left"""
    n, cl = m["name"], m["cls"]
    o = dict(o or {})
    col = c(m["color"])
    if col == NHC[7] or col == NHC[8]:
        col = (150, 140, 124)
    if has(n, "displacer"):
        col = (86, 96, 150)   # a dusky blue-black panther, light enough to read
    kind = o.get("kind")
    if not kind:
        kind = {DOG: "dog", FELINE: "cat", UNICORN: "horse", RODENT: "rodent", RUSTMONST: "bug", LIZARD: "lizard",
                QUADRUPED: "ox", CENTAUR: "horse", UMBER_: "bug", XORN: "bug"}.get(cl, "dog")
        if cl == QUADRUPED:
            if has(n, "rothe", "titanothere", "baluchitherium", "mastodon", "wumpus", "leocrotta"):
                kind = "ox"
            if has(n, "mastodon", "mumak"):
                kind = "elephant"
        if has(n, "horse", "pony", "warhorse", "ki-rin"):
            kind = "horse"
        if cl == LIZARD and has(n, "crocodile"):
            kind = "lizard"
        if has(n, "hell hound", "jackal", "wolf", "coyote", "fox", "dog", "warg", "Cerberus"):
            kind = "dog"
        if cl == RODENT:
            kind = "rodent"
        if has(n, "bear"):
            kind = "bear"
    f = fig(m, seed)
    # proportions by kind: body length, height, leg length
    L, H, leg, neck = {"dog": (8, 3.6, 6, 0), "cat": (8, 3.2, 5, 0), "horse": (9, 4.2, 8, 1), "rodent": (7.4, 4.4, 3.2, 0),
                       "ox": (10, 5.4, 6, 0), "elephant": (10, 7, 7, 0), "lizard": (9, 2.4, 2.6, 0),
                       "bear": (9, 5, 5, 0), "bug": (8, 5, 3.6, 0)}[kind]
    by = 30.5 - leg - H * 0.6
    cx = 17
    belly = mul(col, 0.85)
    # tail first (behind)
    tx = cx + L
    if kind in ("dog", "cat"):
        bush = kind == "dog"
        f.limb([(tx - 1, by - 1), (tx + 3, by - 3.6), (tx + 4.4, by - 7 if kind == "cat" else by - 4)],
               2.4 if bush else 1.3, 1.6 if bush else 0.9, col)
    elif kind == "horse":
        f.limb([(tx - 1, by - 1.4), (tx + 2.6, by + 2), (tx + 2.4, by + 7)], 2.6, 1.0, o.get("mane", mul(col, 0.6)))
    elif kind == "rodent":
        f.limb([(tx - 1, by + 1), (tx + 3.4, by + 3), (tx + 6, by + 2)], 0.8, 0.4, (190, 150, 140))
    elif kind == "lizard":
        f.limb([(tx - 2, by), (tx + 3, by + 1.4), (tx + 6, by + 0.6)], 2.4, 0.6, col)
    elif kind in ("ox", "elephant", "bear"):
        f.limb([(tx - 1, by - 1), (tx + 1.6, by + 3)], 0.7, 0.5, mul(col, 0.7))
    # far legs, darker
    for lx in (cx - L + 2.6, cx + L - 2.4):
        f.limb([(lx + 1.2, by + H * 0.3), (lx + 1.6, 30.2)], 2.0 if kind not in ("ox", "elephant", "bear") else 3.0,
               1.6 if kind not in ("ox", "elephant", "bear") else 2.8, mul(col, 0.7))
    # body
    f.blob(cx, by, L, H, col, 0.08)
    f.blob(cx + 0.6, by + H * 0.5, L * 0.7, H * 0.36, belly, 0.1, shade=False)
    if o.get("spots") or has(n, "leopard", "jaguar", "lynx"):
        for _ in range(7):
            f.dot(f.r.uniform(cx - L + 2, cx + L - 2), f.r.uniform(by - H * 0.6, by + H * 0.4), 0.6, mul(col, 0.55))
    if has(n, "tiger"):
        for i in range(5):
            x = cx - L + 3 + i * 3
            f.limb([(x, by - H * 0.8), (x - 1, by + H * 0.3)], 0.6, 0.4, (50, 36, 26), shade=False)
    # near legs
    for lx in (cx - L + 2.6, cx + L - 2.4):
        thick = 2.2 if kind not in ("ox", "elephant", "bear") else 3.2
        f.limb([(lx, by + H * 0.3), (lx - 0.2, 30.2)], thick, thick * 0.8, col)
        if kind in ("horse", "ox"):
            f.limb([(lx - 0.2, 29.6), (lx - 0.2, 30.8)], thick * 0.9, thick * 0.9, (50, 40, 34))
    # neck and head (facing left)
    hx = cx - L - 0.8
    if kind == "horse":
        f.limb([(cx - L + 3, by - 1), (hx, by - 6), (hx - 1, by - 9)], 3.4, 2.6, col)
        f.limb([(cx - L + 4, by - 2.4), (hx + 1.6, by - 8), (hx + 0.6, by - 10)], 1.6, 1.0, o.get("mane", mul(col, 0.6)))
        f.blob(hx - 2.4, by - 9.4, 3.0, 1.8, col, 0.06, rot=0.3)
        f.dot(hx - 1.6, by - 10.2, 0.5, INK)
        f.poly([(hx - 0.6, by - 11), (hx + 0.2, by - 13), (hx + 0.8, by - 10.6)], col)
        if cl == UNICORN or o.get("horn"):
            f.limb([(hx - 2.2, by - 10.6), (hx - 4.6, by - 15.4)], 0.9, 0.2, o.get("horncol", (230, 220, 180)))
    elif kind == "elephant":
        f.blob(hx + 1, by - 2, 4.4, 4.2, col, 0.06)
        f.limb([(hx - 1.4, by - 0.6), (hx - 3, by + 4), (hx - 2.4, by + 8)], 2.2, 1.2, col)
        f.poly([(hx + 1, by + 0.6), (hx - 3.6, by + 2.4), (hx, by + 1.6)], BONE)
        f.dot(hx - 0.2, by - 3, 0.5, INK)
        f.blob(hx + 3, by - 2, 2.2, 3.4, mul(col, 0.85), 0.1)
    else:
        hy = by - H * 0.7
        hr = {"dog": 2.6, "cat": 2.4, "rodent": 2.4, "ox": 3.4, "lizard": 2.0, "bear": 3.2, "bug": 3.2}[kind]
        f.blob(hx, hy, hr, hr * 0.9, col, 0.08)
        snout = {"dog": 3, "cat": 1.0, "rodent": 2.6, "ox": 2.2, "lizard": 3.4, "bear": 2.2, "bug": 0.6}[kind]
        f.blob(hx - hr * 0.6 - snout * 0.5, hy + 0.8, snout * 0.7 + 0.6, hr * 0.5, mul(col, 0.95), 0.08)
        f.dot(hx - hr * 0.6 - snout - 0.1, hy + 0.4, 0.55, INK)  # nose
        ec = RED_EYE if has(n, "hell hound", "warg", "Cerberus", "wumpus") else (EYE if kind == "cat" else INK)
        f.dot(hx - hr * 0.3, hy - hr * 0.35, 0.55, ec)
        if kind in ("dog", "cat", "rodent", "bear"):
            pointy = kind in ("dog", "cat") and not has(n, "large dog", "bear")
            for dx in (0.6, 2.0):
                if pointy:
                    f.poly([(hx + dx - 1, hy - hr * 0.6), (hx + dx, hy - hr * 1.6), (hx + dx + 1, hy - hr * 0.5)], mul(col, 0.9))
                else:
                    f.dot(hx + dx, hy - hr * 0.7, 1.0, mul(col, 0.9))
        if kind == "ox" or has(n, "rothe"):
            for dx in (-0.4, 1.6):
                f.limb([(hx + dx, hy - hr * 0.6), (hx + dx - 1, hy - hr * 1.4), (hx + dx - 2.6, hy - hr * 1.5)], 1.0, 0.4, BONE)
        if kind == "cat" and has(n, "lion"):
            f.blob(hx + 1.4, hy + 0.4, hr * 1.5, hr * 1.4, mul(col, 0.7), 0.25)
            f.blob(hx, hy, hr, hr * 0.9, col, 0.08)
            f.dot(hx - hr * 0.3, hy - hr * 0.35, 0.55, EYE)
        if cl == RUSTMONST and "rust" in n:
            for s in (-1, 1):
                f.limb([(hx - 1, hy - 1), (hx - 3 + s, hy - 5), (hx - 5 + s * 2, hy - 6)], 0.6, 0.3, mul(col, 0.8))
        if cl == RUSTMONST and "disenchanter" in n:
            f.poly([(hx + 2, hy - 2), (cx + 3, by - H - 2.6), (cx + 6, by - H)], (150, 160, 210))
        if cl == UMBER_:
            f.eyes(hx - 1.2, hx + 0.8, hy - 0.8, 0.8, INK, glint=GLOW if "umber" in n else (200, 200, 240))
            f.poly([(hx - 3, hy + 1.6), (hx - 5, hy + 3.4), (hx - 2.4, hy + 2.6)], BONE)
        if has(n, "displacer"):
            # NetHack 5.0's displacer beast: two shoulder tentacles with barbed pads,
            # and a faint second image beside it (it is never quite where it seems)
            arcs = [[(cx - L + 5, by - H * 0.5), (cx - L + 4, by - H - 5), (cx - 1, by - H - 9.5), (cx + 3, by - H - 9)],
                    [(cx - L + 7, by - H * 0.5), (cx - 1, by - H - 3), (cx + 6, by - H - 5), (cx + 10, by - H - 2.5)]]
            for arc in arcs:
                f.limb(arc, 1.3, 0.7, mul(col, 0.9))
                ex, ey = arc[-1]
                f.blob(ex, ey, 1.9, 1.3, mul(col, 1.3), 0.2)
                f.dot(ex + 0.9, ey - 0.3, 0.35, BONE)
            f.dot(hx - hr * 0.3, hy - hr * 0.35, 0.6, (120, 220, 150))
        if has(n, "Cerberus"):
            for dy in (-3.6, 3.0):
                f.blob(hx + 1, hy + dy, hr * 0.9, hr * 0.8, col, 0.08)
                f.dot(hx - 0.4, hy + dy - 0.6, 0.55, RED_EYE)
    if cl == CENTAUR:
        # a person's torso on the horse's shoulders
        tx, ty = cx - L + 3.4, by - 3
        skin = SKIN
        cloth = c(m["color"])
        f.poly([(tx - 3.4, ty + 1), (tx - 3, ty - 7), (tx + 3, ty - 7), (tx + 3.4, ty + 1)], cloth)
        f.limb([(tx + 3, ty - 6.4), (tx + 5, ty - 3)], 1.8, 1.4, skin)
        f.limb([(tx - 3, ty - 6.4), (tx - 5.6, ty - 4), (tx - 6, ty - 8)], 1.8, 1.4, skin)
        draw_held(f, "bow" if "forest" in n or "plains" in n else "spear", tx - 6, ty - 8)
        f.limb([(tx, ty - 7), (tx, ty - 8.6)], 1.8, 1.8, skin)
        f.blob(tx, ty - 10.6, 2.6, 2.9, skin, 0.06)
        f.blob(tx, ty - 12.6, 2.7, 1.3, (80, 60, 40), 0.15)
        f.dot(tx - 1.2, ty - 10.8, 0.4, INK)
    return f


def xorn(m, seed):
    """a barrel of stone on three stubby legs, three arms and a mouth on top"""
    col = (120, 112, 100)
    f = fig(m, seed)
    for x in (11, 16, 21):
        f.limb([(x, 26), (x, 30.4)], 3, 3.2, mul(col, 0.8))
    for a in (-1, 0, 1):
        f.limb([(16 + a * 6.4, 14), (16 + a * 9, 9), (16 + a * 10, 6)], 2.2, 1.4, mul(col, 0.95))
    f.blob(16, 19, 8, 8.6, col, 0.06, n=12)
    for y in (16, 20, 24):
        f.limb([(8.6, y), (23.4, y + 0.4)], 0.4, 0.4, mul(col, 0.7), shade=False)
    f.blob(16, 11.6, 4.4, 1.6, (44, 30, 28), 0.1, shade=False)
    for i in range(5):
        x = 12.6 + i * 1.7
        f.poly([(x, 10.6), (x + 0.8, 12.4), (x + 1.6, 10.6)], BONE, shade=False)
    f.eyes(11, 21, 14.6, 0.7, INK, glint=GLOW)
    f.dot(16, 14.6, 0.7, INK)
    return f


# ---------------------------------------------------------------- creeping and crawling
def insect(m, seed):
    n, cl = m["name"], m["cls"]
    col = c(m["color"])
    f = fig(m, seed, k=max(0.86, SIZE_K.get(m["size"], 0.8)))
    if cl == XAN and "grid bug" in n:
        f.blob(16, 22, 4.4, 3.4, (130, 70, 150), 0.02, n=4, rot=math.pi / 4)
        for s in (-1, 1):
            f.limb([(16 + s * 3, 22), (16 + s * 7, 22)], 0.6, 0.6, (130, 70, 150), shade=False)
            f.limb([(16, 22 + s * 3), (16, 22 + s * 6.4)], 0.6, 0.6, (130, 70, 150), shade=False)
        f.eyes(14.6, 17.4, 21, 0.6, GLOW)
        return f
    if cl == SPIDER and "centipede" in n:
        for i in range(6):
            x = 6 + i * 3.6
            y = 23 + math.sin(i * 1.1) * 1.4
            for s in (-1, 1):
                f.limb([(x, y), (x - 1, y + s * 3.2 + 1)], 0.6, 0.4, mul(col, 0.8), shade=False)
            f.blob(x, y, 2.2, 1.9, col, 0.06)
        f.eyes(4.6, 6.2, 22, 0.45, INK)
        return f
    if cl == SPIDER and "scorpion" in n:
        body = (150, 70, 40) if col in (NHC[7], NHC[8]) else col
        for s_ in (-1, 1):
            for i in range(4):
                x = 13 + i * 2.6
                f.limb([(x, 22), (x + s_ * 0.6, 22 + s_ * 4), (x - 1.4, 22 + s_ * 6)], 0.7, 0.4, mul(body, 0.7))
            f.limb([(10, 22 + s_ * 1.4), (6, 22 + s_ * 4.6), (4, 22 + s_ * 3.4)], 1.4, 1.0, body)
            f.blob(3.6, 22 + s_ * 3.6, 1.8, 1.2, body, 0.1)
        f.limb([(19, 21), (25, 20), (28, 15), (26, 11), (23, 12)], 2.2, 1.2, body)
        f.poly([(23.6, 11), (21, 12.6), (23.4, 13.4)], (40, 30, 26))
        f.blob(15, 22, 5, 3, body, 0.06)
        f.eyes(11.6, 12.8, 21, 0.4, INK)
        return f
    if cl == SPIDER:
        body = col if "cave" not in n else (110, 100, 90)
        for s in (-1, 1):
            for i in range(4):
                a = 0.55 + i * 0.42
                kx, ky = 16 + s * (5 + i * 0.6), 17 - 3 + i * 2
                f.limb([(16 + s * 2, 18 + i * 0.8), (kx + s * 2.4, ky - 3.6 + i * 0.4), (16 + s * (9 + i * 1.3), 26 + i * 1.2)],
                       1.0, 0.5, mul(body, 0.7))
        f.blob(16, 22, 5.6, 5.2, body, 0.06)
        f.blob(16, 15.4, 3.4, 3.0, mul(body, 1.08), 0.06)
        if "giant" in n:
            f.poly([(14, 20), (16, 25), (18, 20)], (170, 40, 30), shade=False)
        for x in (14.6, 15.6, 16.4, 17.4):
            f.dot(x, 14.6, 0.4, RED_EYE)
        return f
    if cl == ANT:
        bee = has(n, "bee")
        beetle = "beetle" in n
        if beetle:
            for s in (-1, 1):
                for i in range(3):
                    f.limb([(16 + s * 4, 19 + i * 3), (16 + s * 9, 22 + i * 3), (16 + s * 10, 27 + i * 1.4)], 1.0, 0.5, mul(col, 0.6))
            f.blob(16, 21, 7, 8, col, 0.04)
            f.limb([(16, 14), (16, 28.6)], 0.5, 0.5, mul(col, 0.6), shade=False)
            f.blob(16, 12.6, 4, 2.8, mul(col, 0.8), 0.06)
            for s in (-1, 1):
                f.limb([(16 + s * 2, 11), (16 + s * 4, 7), (16 + s * 2.6, 5.6)], 1.0, 0.4, mul(col, 0.7))
            return f
        for s in (-1, 1):
            for i in range(3):
                x = 12 + i * 4
                f.limb([(x, 22), (x - 1.6, 26 + s * 0), (x - 2.6, 30)], 0.7, 0.5, mul(col, 0.6), shade=False)
        f.blob(22, 21, 5, 3.8, col, 0.08)                    # abdomen
        if bee:
            for x in (20, 22.6, 25):
                f.limb([(x, 17.6), (x, 24.4)], 0.9, 0.9, (40, 34, 30), shade=False)
            f.poly([(26.6, 21), (29.6, 22), (26.4, 22.6)], INK, shade=False)
            for dx in (0, 3):
                f.blob(14 + dx, 13.4, 3.4, 2.2, (210, 220, 220), 0.1, rot=-0.5, shade=False)
        f.blob(15, 20.6, 2.6, 2.2, col, 0.08)                # thorax
        f.blob(9.6, 19, 2.8, 2.6, col, 0.08)                 # head
        f.dot(8.6, 18.4, 0.6, INK)
        f.limb([(8.4, 17.2), (6.6, 13.4), (5, 12.6)], 0.5, 0.3, mul(col, 0.7), shade=False)
        f.limb([(9.6, 16.8), (9.4, 12.8), (8.2, 11.6)], 0.5, 0.3, mul(col, 0.7), shade=False)
        if "fire" in n:
            f.dot(22, 20, 1.4, (240, 170, 60))
        return f
    return f


def serpent(m, seed, feathered=False, torso=None):
    """snakes, nagas and anything with a long coiling body"""
    n, cl = m["name"], m["cls"]
    col = c(m["color"])
    if torso:
        col = mul(torso[0], 0.8)
    f = fig(m, seed)
    belly = mul(col, 1.25)
    # the coil, from the tail end
    pts = [(25, 29), (20, 30), (11, 29.6), (7, 27), (9, 24), (16, 24.6), (22, 23.4), (23, 20), (19, 17.6)]
    f.limb(pts, 1.4, 4.2, col)
    f.limb([(x, y + 1.2) for x, y in pts[3:]], 0.8, 1.6, belly, shade=False)
    if cl == SNAKE or feathered or cl == NAGA and torso is None and "hatchling" in n:
        if "cobra" in n:
            f.blob(17, 13, 4.2, 4.8, col, 0.06)
            f.blob(17, 13.4, 2.2, 3.2, belly, 0.1, shade=False)
        f.limb([(19, 17.6), (17, 14), (16.4, 10.6)], 3.6, 3.0, col)
        f.blob(15.4, 9.6, 3.2, 2.4, col, 0.06, rot=-0.2)
        f.eyes(14.2, 16.4, 8.8, 0.5, EYE if "cobra" not in n else RED_EYE)
        f.limb([(12.4, 10.6), (10.4, 11.4)], 0.3, 0.3, (190, 50, 50), shade=False)
        for _ in range(6):
            x, y = f.r.choice(pts[1:])
            f.dot(x + f.r.uniform(-1, 1), y - 0.8, 0.6, mul(col, 0.65))
        if feathered:
            for s in (-1, 1):
                f.poly([(18, 18), (18 + s * 10, 10), (18 + s * 8, 18), (18 + s * 4, 22)], (110, 180, 150))
        return f
    # nagas and the like: a head (or a torso) on the coil
    if torso:
        skin, o = torso
        folk_upper(f, skin, o)   # the upper body only: the coil is its legs
        return f
    # a naga: a human-ish head on the serpent body
    f.limb([(19, 17.6), (18, 13)], 4.2, 4.0, col)
    f.blob(18, 9.6, 3.6, 3.8, SKIN if "golden" not in n else (210, 180, 100), 0.06)
    f.eyes(16.8, 19.2, 9.2, 0.5, EYE if "hatchling" not in n else INK)
    f.blob(18, 6.6, 3.8, 1.8, mul(col, 0.7), 0.15)  # a hood of scales
    return f


def folk_upper(f, skin, o):
    """a torso and head rising from a coil (mariliths, Geryon)"""
    cx, top = 18, 12
    hw = 4.2
    if o.get("wings") == "bat":
        for s in (-1, 1):
            f.poly([(cx + s * 3, top + 2), (cx + s * 12, top - 8), (cx + s * 11, top + 2), (cx + s * 13, top + 6),
                    (cx + s * 4, top + 6)], mul(skin, 0.6))
    f.poly([(cx - hw, top + 1), (cx - hw + 0.6, 20), (cx + hw - 0.6, 20), (cx + hw, top + 1)], skin)
    # many arms for a marilith
    for i, dy in enumerate((0, 3)):
        for s in (-1, 1):
            f.limb([(cx + s * hw, top + 1.6 + dy), (cx + s * (hw + 3), top - 1 + dy), (cx + s * (hw + 4.4), top - 4 + dy)],
                   1.6, 1.2, skin)
            if o.get("weapon") and i == 0:
                draw_held(f, "sword", cx + s * (hw + 4.4), top - 3 + dy)
    hy = top - 4.4
    if o.get("hair") and o.get("longhair"):
        f.poly([(cx - 4, hy - 1), (cx - 4.6, top + 4), (cx + 4.6, top + 4), (cx + 4, hy - 1)], o["hair"])
    f.blob(cx, hy, 3.2, 3.6, skin, 0.06)
    f.eyes(cx - 1.2, cx + 1.2, hy - 0.4, 0.5, GLOW)
    if o.get("horns"):
        for s in (-1, 1):
            f.limb([(cx + s * 2, hy - 2.6), (cx + s * 4, hy - 5), (cx + s * 3.4, hy - 7)], 1.2, 0.4, BONE)
    draw_hat(f, o.get("hat"), cx, hy, o)


def worm(m, seed):
    n = m["name"]
    col = c(m["color"])
    f = fig(m, seed, k=0.8 if "long" in n or "purple" in n else 0.6)
    segs = [(26, 27), (22, 28.4), (18, 28), (14.4, 26), (12, 22.6), (12.4, 18.6)]
    for i, (x, y) in enumerate(segs):
        f.blob(x, y, 3.4 - i * 0.05, 3.0, col if i % 2 else mul(col, 0.88), 0.05)
    hx, hy = 13, 15.4
    f.blob(hx, hy, 4.0, 3.6, col, 0.05)
    f.blob(hx - 0.6, hy - 1, 2.4, 2.2, (40, 20, 20), 0.1, shade=False)
    for a in range(0, 360, 45):
        r = math.radians(a)
        f.poly([(hx - 0.6 + math.cos(r) * 2.2, hy - 1 + math.sin(r) * 2.0),
                (hx - 0.6 + math.cos(r) * 1.0, hy - 1 + math.sin(r) * 0.9),
                (hx - 0.6 + math.cos(r + 0.3) * 2.2, hy - 1 + math.sin(r + 0.3) * 2.0)], BONE, shade=False)
    return f


def worm_tail(m, seed):
    col = c(m["color"])
    f = fig(m, seed, k=0.8)
    for i, (x, y) in enumerate([(8, 24), (13, 25.6), (18, 25.4), (23, 24)]):
        f.blob(x, y, 3.4, 3.0, col if i % 2 else mul(col, 0.88), 0.05)
    return f


def fish(m, seed):
    n = m["name"]
    col = c(m["color"])
    f = fig(m, seed)
    if "jellyfish" in n:
        for i in range(5):
            x = 11 + i * 2.5
            f.limb([(x, 18), (x + f.r.uniform(-1.4, 1.4), 24), (x + f.r.uniform(-1.4, 1.4), 29)], 0.6, 0.3,
                   (170, 160, 210), shade=False)
        f.blob(16, 15, 7, 5, (160, 150, 210), 0.06)
        f.blob(14, 13, 3, 1.6, (220, 220, 240), 0.2, shade=False)
        return f
    if "kraken" in n:
        for i in range(6):
            x = 8 + i * 3.4
            f.limb([(x, 19), (x + f.r.uniform(-3, 3), 25), (x + f.r.uniform(-2, 2), 30)], 2.0, 0.6, mul(col, 0.9))
        f.blob(16, 12, 7.4, 7.4, col, 0.06)
        f.eyes(13, 19, 14, 0.9, INK, glint=EYE)
        return f
    eel = has(n, "eel")
    # the water it swims in
    f.blob(16, 27.4, 12, 3.4, (60, 96, 110), 0.12, shade=False)
    f.blob(13, 26.6, 4, 0.6, (140, 180, 180), 0.2, shade=False)
    if eel:
        f.limb([(27, 26), (23, 22), (17, 25), (11, 21), (7, 17)], 1.0, 3.0, col)
        f.dot(6.6, 16.4, 0.6, EYE)
        if "electric" in n:
            f.limb([(20, 16), (22, 13), (21, 12), (24, 8)], 0.5, 0.5, (240, 230, 120), shade=False)
        return f
    shark = "shark" in n
    L = 10 if shark else 7
    f.poly([(16 + L - 1, 21), (16 + L + 4, 16), (16 + L + 3, 21), (16 + L + 4, 26)], mul(col, 0.85))
    f.blob(16, 21, L, 4.2 if shark else 4.6, col, 0.06)
    f.blob(16.6, 22.8, L * 0.7, 1.8, mul(col, 1.3), 0.1, shade=False)
    if shark:
        f.poly([(14, 17.4), (17, 11), (19, 17.4)], mul(col, 0.85))
    else:
        f.poly([(14, 17), (17, 14), (20, 17.4)], mul(col, 0.85))
    f.dot(16 - L + 2.6, 20, 0.7, INK)
    f.limb([(16 - L + 1, 22.4), (16 - L + 3.6, 22.8)], 0.5, 0.5, (40, 20, 20), shade=False)
    if "piranha" in n:
        for x in (16 - L + 1.6, 16 - L + 2.6):
            f.poly([(x, 22.2), (x + 0.4, 23.4), (x + 0.8, 22.2)], WHITE, shade=False)
    return f


# ---------------------------------------------------------------- the winged
def flyer(m, seed):
    n, cl = m["name"], m["cls"]
    col = c(m["color"])
    f = fig(m, seed, k=max(0.66, SIZE_K.get(m["size"], 0.8)))
    if cl == BAT:
        if has(n, "raven"):
            col = (44, 40, 50)
            f.poly([(16, 18), (4, 10), (8, 19), (14, 22)], mul(col, 0.9))
            f.poly([(16, 18), (28, 10), (24, 19), (18, 22)], mul(col, 0.9))
            f.blob(16, 19, 3.4, 4.2, col, 0.06)
            f.poly([(14.4, 24), (16, 28), (17.6, 24)], col)
            f.blob(16, 14, 2.4, 2.2, col, 0.06)
            f.poly([(14.6, 14.6), (16, 17.6), (17.4, 14.6)], (60, 56, 50))
            f.eyes(15, 17, 13.4, 0.4, EYE)
            return f
        wing = mul(col, 0.8)
        for s in (-1, 1):
            f.poly([(16 + s * 2, 17), (16 + s * 7, 11), (16 + s * 13, 12), (16 + s * 11, 16), (16 + s * 12, 20),
                    (16 + s * 8, 18.4), (16 + s * 6, 21), (16 + s * 3, 19.6)], wing)
            f.limb([(16 + s * 2, 17), (16 + s * 7, 11), (16 + s * 13, 12)], 0.6, 0.4, mul(col, 0.6), shade=False)
        f.blob(16, 18, 2.8, 3.6, col, 0.06)
        for s in (-1, 1):
            f.poly([(16 + s * 1, 15), (16 + s * 2.6, 11.6), (16 + s * 2.4, 15.4)], col)
        f.eyes(15, 17, 16.4, 0.4, RED_EYE if "vampire" in n else EYE)
        return f
    if cl == COCKATRICE:
        f.limb([(20, 22), (25, 19), (27, 24), (24.4, 28)], 1.6, 0.5, (90, 130, 70))   # the serpent tail
        f.blob(16, 21, 5.4, 4.6, col, 0.08)
        f.poly([(13, 19), (19, 15.6), (20.6, 21), (15, 22.6)], mul(col, 0.8))       # wing
        for x in (14, 17):
            f.limb([(x, 25), (x, 30)], 0.6, 0.6, (200, 160, 60), shade=False)
            f.limb([(x - 1.4, 30.3), (x + 1.4, 30.3)], 0.5, 0.5, (200, 160, 60), shade=False)
        f.blob(11.6, 15, 2.8, 2.6, col, 0.06)
        f.poly([(9.4, 14.4), (6.6, 15.6), (9.4, 16.4)], (210, 170, 60))
        f.poly([(10.6, 12.6), (11.6, 10), (12.6, 12.6)], (190, 50, 40))
        f.dot(11, 14.4, 0.5, INK)
        return f
    if cl == DRAGON:
        return dragon(m, seed)
    if cl == JABBERWOCK:
        return dragon(m, seed, jabber=True)
    return f


def dragon(m, seed, jabber=False):
    n = m["name"]
    col = c(m["color"])
    if "silver" in n:
        col = (190, 196, 200)
    if "shimmering" in n:
        col = (150, 180, 200)
    baby = "baby" in n
    f = fig(m, seed, k=0.66 if baby else 1.0)
    dark = mul(col, 0.66)
    hi = mul(col, 1.2)
    if not baby:
        f.poly([(15, 17), (6, 3), (9, 11), (3, 8), (8, 15), (2, 15), (12, 21)], dark)
        f.poly([(9, 11), (6, 3), (7.5, 9)], col)
    f.blob(17, 21, 8, 6, col, 0.1)
    f.blob(18, 23.4, 5.4, 2.6, hi, 0.1, shade=False)
    f.limb([(10, 24), (4, 27), (3, 30), (8, 30)], 3, 1, col)
    f.limb([(20, 17), (22, 11), (21, 6)], 4, 3, col)
    for (x, y) in ((21.5, 14), (22, 10.5), (21.5, 7)):
        f.poly([(x - 1, y), (x - 3.2, y - 1.6), (x - 0.4, y - 1.6)], OCHRE if not jabber else (90, 60, 120))
    f.blob(23, 5, 4, 2.6, col, 0.08, rot=-0.2)
    f.poly([(25.5, 4), (30, 5.5), (25.5, 7)], col)
    f.poly([(21, 3.4), (19, 0.6), (22.4, 2.6)], BONE)
    f.dot(23.4, 4.4, 0.6, RED_EYE if jabber else EYE)
    f.limb([(13, 25), (12, 30)], 2.6, 2.2, col)
    f.limb([(21, 25), (22, 30)], 2.6, 2.2, col)
    if jabber:
        for s in (0, 1.6):
            f.limb([(24 + s, 2.4), (26 + s, -0.4)], 0.5, 0.3, (90, 60, 120), shade=False)
        f.poly([(26, 7), (29, 9.6), (25.6, 8.4)], WHITE, shade=False)
    return f


# ---------------------------------------------------------------- shapeless things
def blob(m, seed):
    n, cl = m["name"], m["cls"]
    col = c(m["color"])
    f = fig(m, seed, k=max(0.7, SIZE_K.get(m["size"], 0.8)))
    if cl == JELLY:
        f.blob(16, 22, 8, 7, col, 0.08)
        f.blob(13.4, 19, 2.6, 1.6, mul(col, 1.4), 0.2, shade=False)
        if "spotted" in n:
            for _ in range(5):
                f.dot(f.r.uniform(11, 21), f.r.uniform(19, 26), 0.9, mul(col, 0.6))
        if "ochre" in n:
            f.blob(16, 24, 7, 2.4, mul(col, 0.8), 0.2, shade=False)
        return f
    if cl == PUDDING or has(n, "Juiblex"):
        f.blob(16, 25, 12, 5, col, 0.18)
        f.blob(16, 21, 8, 5, col, 0.2)
        f.blob(12, 20, 2.6, 1.4, mul(col, 1.3), 0.3, shade=False)
        if "Juiblex" in n:
            f.eyes(13, 19, 21, 1.0, RED_EYE, glint=GLOW)
        return f
    if cl == BLOB:
        if "acid" in n:
            col = (150, 190, 80)
        f.blob(16, 24, 7, 5, col, 0.14)
        f.blob(14, 22, 2, 1.2, mul(col, 1.4), 0.3, shade=False)
        if "gelatinous" in n:
            f.blob(16, 20, 9, 9, (140, 190, 190), 0.02, n=4, rot=math.pi / 4)
            f.dot(14, 20, 1.6, BONE)
            f.dot(18, 23, 1.0, (160, 160, 160))
        if "quivering" in n:
            f.eyes(14, 18, 22, 0.6, INK)
        return f
    if cl == EYE_:
        if "sphere" in n:
            f.blob(16, 17, 7, 7, col, 0.04)
            f.blob(13.6, 14.6, 2.6, 2.2, mul(col, 1.3), 0.2, shade=False)
            f.dot(16, 17, 2.2, (40, 30, 30))
            return f
        if "beholder" in n:
            for i in range(6):
                a = math.pi * (1.1 + i * 0.16)
                f.limb([(16, 14), (16 + math.cos(a) * 9, 15 + math.sin(a) * 9)], 0.6, 0.6, col)
                f.dot(16 + math.cos(a) * 9.4, 15 + math.sin(a) * 9.4, 1.0, WHITE)
        f.blob(16, 17, 7.4, 7.2, (220, 214, 196), 0.03)
        iris = col if col not in (NHC[7], NHC[8]) else (90, 130, 170)
        if "floating" in n:
            iris = (70, 110, 170)
        if "flaming" in n:
            iris = (220, 110, 40)
        if "freezing" in n:
            iris = (150, 190, 220)
        f.dot(15.6, 17, 3.8, iris)
        f.dot(15.6, 17, 1.6, INK)
        f.dot(14.4, 15.6, 0.7, WHITE)
        f.limb([(9, 16), (8, 13)], 0.4, 0.3, (170, 60, 60), shade=False)
        return f
    if cl == FUNGUS:
        if has(n, "lichen"):
            for _ in range(9):
                f.blob(f.r.uniform(9, 23), f.r.uniform(18, 28), 2.6, 1.8, (140, 160, 110), 0.3)
            return f
        if "mold" in n:
            for _ in range(10):
                f.blob(f.r.uniform(9, 23), f.r.uniform(20, 28), 2.4, 2.0, col, 0.35)
            for _ in range(6):
                f.dot(f.r.uniform(10, 22), f.r.uniform(19, 26), 0.6, mul(col, 1.4))
            return f
        # mushrooms and the violet fungus
        f.limb([(16, 30), (16, 18)], 3.4, 2.6, (210, 200, 176))
        f.blob(16, 16, 8, 4.6, col, 0.08)
        for _ in range(5):
            f.dot(f.r.uniform(11, 21), f.r.uniform(13, 17), 0.8, mul(col, 1.4))
        if "violet" in n:
            for s in (-1, 1):
                f.limb([(16 + s * 2, 22), (16 + s * 7, 20), (16 + s * 9, 25)], 1.0, 0.5, col)
        if "shrieker" in n:
            f.blob(16, 22, 1.4, 1.8, (60, 30, 30), 0.1, shade=False)
        return f
    if cl == VORTEX:
        tint = {"dust": (170, 150, 110), "ice": (190, 214, 230), "energy": (200, 200, 250), "steam": (210, 214, 216),
                "fire": (230, 120, 50), "fog": (176, 180, 184)}
        col = next((v for k, v in tint.items() if k in n), col)
        for i in range(5):
            y = 27 - i * 4
            r = 2.4 + i * 1.6
            f.blob(16 + math.sin(i) * 1.4, y, r, 1.6, mul(col, 0.8 + i * 0.08), 0.2, shade=False)
        for i in range(3):
            f.limb([(16 - 6 + i * 4, 10 + i * 2), (16 + 4 - i * 2, 14 + i * 3)], 0.5, 0.5, mul(col, 1.25), shade=False)
        if "energy" in n:
            f.limb([(12, 8), (14, 13), (12.6, 14), (16, 20)], 0.6, 0.6, (250, 250, 160), shade=False)
        return f
    if cl == LIGHT:
        glow = (240, 230, 150) if "yellow" in n else (210, 220, 250)
        for r in (8, 6, 4):
            f.blob(16, 17, r, r, mul(glow, 0.7 + (8 - r) * 0.08), 0.05, shade=False)
        f.dot(16, 17, 2.4, (255, 255, 240))
        return f
    if cl == ELEMENTAL:
        return elemental(m, seed)
    if cl == TRAPPER:
        f.blob(16, 25, 12, 4.4, mul(col, 0.8) if "lurker" not in n else (60, 60, 60), 0.15)
        f.blob(16, 23.6, 9, 2.2, mul(col, 1.1) if "lurker" not in n else (80, 80, 80), 0.2, shade=False)
        f.eyes(13, 19, 22.6, 0.6, EYE)
        return f
    if cl == PIERCER:
        f.poly([(9, 4), (23, 4), (16, 29)], mul(col, 0.9) if col != NHC[7] else (140, 136, 128))
        f.poly([(11, 4), (16, 4), (15.4, 24)], mul(col, 1.15) if col != NHC[7] else (170, 166, 158), shade=False)
        f.eyes(14.4, 17.6, 12, 0.6, EYE)
        return f
    if cl == MIMIC:
        f.poly([(5, 14), (27, 12), (27, 27), (5, 28)], (122, 88, 56))
        f.blob(16, 13, 11.4, 4, (140, 104, 70), 0.05)
        f.limb([(5, 18), (27, 16.5)], 1.2, 1.2, (70, 70, 72))
        f.poly([(6, 18.6), (26, 17.2), (26, 21), (6, 22.4)], (60, 20, 24))
        for i in range(7):
            x = 7 + i * 2.8
            f.poly([(x, 18.4), (x + 1.2, 20.6), (x + 2.4, 18.4)], WHITE, shade=False)
        f.eyes(11, 21, 14, 0.8, INK, glint=EYE)
        return f
    if cl == ZRUTY:
        return brute(dict(m, cls=YETI, color=3), seed)
    return f


def elemental(m, seed):
    n = m["name"]
    f = fig(m, seed)
    if "air" in n:
        col = (200, 214, 224)
        for i in range(6):
            f.blob(16 + math.sin(i * 1.3) * 2, 28 - i * 4, 3 + i * 1.2, 2.0, mul(col, 0.8 + i * 0.05), 0.25, shade=False)
        f.eyes(14, 18, 9, 0.6, (60, 80, 100))
    elif "fire" in n:
        for i, cc in enumerate([(180, 60, 30), (220, 110, 40), (240, 190, 80)]):
            w = 9 - i * 2.6
            f.poly([(16 - w, 30), (16 - w * 0.6, 18 - i * 2), (16 - w * 0.4, 22), (16, 5 + i * 4), (16 + w * 0.4, 20),
                    (16 + w * 0.6, 14 - i * 2), (16 + w, 30)], cc, shade=False)
        f.eyes(14, 18, 18, 0.6, (60, 20, 10))
    elif "earth" in n:
        col = (126, 104, 80)
        f.blob(16, 21, 9, 9, col, 0.2, n=9)
        f.limb([(8, 16), (4, 22), (5, 28)], 4, 3.4, col)
        f.limb([(24, 16), (28, 22), (27, 28)], 4, 3.4, col)
        f.blob(16, 9, 5, 4, mul(col, 1.1), 0.15, n=8)
        f.eyes(14, 18, 8.6, 0.7, (40, 30, 20), glint=GLOW)
        for _ in range(4):
            f.blob(f.r.uniform(10, 22), f.r.uniform(15, 26), 1.6, 1.2, (100, 110, 70), 0.3, shade=False)
    elif "water" in n:
        col = (80, 130, 160)
        f.blob(16, 25, 10, 5, col, 0.12)
        f.blob(16, 15, 6, 9, col, 0.1)
        f.blob(13.6, 12, 2, 3, (170, 210, 220), 0.2, shade=False)
        f.eyes(14, 18, 11, 0.6, (20, 40, 60))
    else:  # stalker
        f.blob(16, 18, 6, 10, (120, 120, 120), 0.1, shade=False)
        f.eyes(14, 18, 11, 0.6, (240, 240, 240))
    return f


# ---------------------------------------------------------------- choosing
def painter_for(m):
    cl = m["cls"]
    if cl in (HUMAN, GNOME, KOBOLD, LEPRECHAUN, NYMPH, ORC, HUMANOID, IMP, QUANTMECH, GREMLIN):
        return person
    if cl in (GIANT, OGRE, TROLL, YETI):
        return brute
    if cl in (ZOMBIE, MUMMY, VAMPIRE, LICH, WRAITH, GHOST):
        return undead
    if cl == ANGEL:
        return angel
    if cl == DEMON:
        return demon
    if cl == GOLEM:
        return golem
    if cl == XORN:
        return xorn
    if cl in (DOG, FELINE, UNICORN, RODENT, QUADRUPED, CENTAUR, RUSTMONST, UMBER_):
        return beast
    if cl == LIZARD:
        return lizard
    if cl in (ANT, SPIDER, XAN):
        return insect
    if cl in (SNAKE, NAGA):
        return serpent
    if cl == WORM:
        return worm
    if cl == WORM_TAIL:
        return worm_tail
    if cl == EEL:
        return fish
    if cl in (BAT, COCKATRICE, DRAGON, JABBERWOCK):
        return flyer
    if cl in (BLOB, JELLY, PUDDING, EYE_, FUNGUS, VORTEX, LIGHT, ELEMENTAL, TRAPPER, PIERCER, MIMIC, ZRUTY):
        return blob
    return None


def lizard(m, seed):
    n = m["name"]
    if "crocodile" in n:
        return beast(dict(m, size=4), seed, {"kind": "lizard"})
    if "chameleon" in n:
        return beast(m, seed, {"kind": "lizard", "spots": True})
    if "newt" in n:
        return beast(dict(m, size=0), seed, {"kind": "lizard"})
    return beast(m, seed, {"kind": "lizard"})


# which of NetHack 5.0's two tiles is being painted: "male", "female" or None
SEX = None


def monster_tile(m, seed, sex=None):
    """the painted tile, or None to keep the classic one. sex: NetHack 5.0's
    male or female tile (folk get long hair and no beard on the female one)"""
    global SEX
    SEX = sex
    if m["cls"] == KOP:
        return kop_tile(m, seed)
    fn = painter_for(m)
    if fn is None:
        return None
    f = fn(m, seed)
    t = f.finish(seed)
    if "displacer" in m["name"]:
        # its blurred double, a little behind and to the side
        ghost = t.copy()
        ghost.putalpha(ghost.split()[3].point(lambda v: v * 35 // 100))
        out = t.copy()
        out.paste((0, 0, 0, 0), (0, 0) + t.size)
        out.alpha_composite(ghost, (5, -1))
        out.alpha_composite(t)
        t = out
    return t


def kop_tile(m, seed):
    n = m["name"]
    f = fig(m, seed)
    hat = "helm" if "Kaptain" not in n else "crown"
    folk(f, SKIN, (60, 70, 130), {"hat": hat, "helmcol": (50, 60, 110), "weapon": "club", "beltcol": (40, 40, 40),
                                   "build": "stocky" if "Kommissioner" in n else "normal",
                                   "beard": (60, 46, 36) if "Sergeant" in n else None})
    f.dot(13.4, 17.6, 0.7, GOLD)   # the badge
    return f.finish(seed)
