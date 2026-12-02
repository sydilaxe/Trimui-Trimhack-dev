#!/usr/bin/env python3
"""A first look at an original tileset: an old module's blue graph-paper map,
with the monsters as painted lead miniatures on round bases. 16x16 pixel
art (shown at 32x32 in the game), drawn here as text: one letter per pixel."""
import sys
from PIL import Image

PAL = {
    '.': None,
    'k': (20, 16, 24),      # outline
    'b': (52, 70, 48),      # base, painted green
    'B': (96, 124, 82),     # base highlight
    's': (226, 176, 132),   # skin
    'S': (178, 124, 88),    # skin shade
    'm': (150, 156, 170),   # lead / steel
    'M': (226, 230, 240),   # steel highlight
    'g': (200, 160, 60),    # gold / brass
    'G': (250, 214, 110),
    'r': (176, 36, 32),     # enamel red
    'R': (230, 80, 60),
    'u': (40, 70, 160),     # enamel blue
    'U': (90, 130, 220),
    'v': (64, 120, 44),     # green
    'V': (118, 176, 70),
    'w': (120, 76, 40),     # wood
    'W': (168, 116, 64),
    'p': (222, 210, 170),   # parchment
    'P': (180, 160, 112),
    'e': (255, 230, 60),    # glowing eye
    'x': (70, 64, 78),      # dark cloth
    'c': (232, 232, 220),   # bone
    'C': (176, 172, 150),
}

FLOOR = (214, 228, 240)
GRID = (130, 168, 210)
INK = (36, 64, 120)


def paper(img, ox, oy):
    for y in range(16):
        for x in range(16):
            c = GRID if (x % 8 == 0 or y % 8 == 0) else FLOOR
            img.putpixel((ox + x, oy + y), c)


def sprite(img, ox, oy, rows, floor=True):
    if floor:
        paper(img, ox, oy)
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            c = PAL.get(ch)
            if c:
                img.putpixel((ox + x, oy + y), c)


def wall(img, ox, oy):
    # the module map's solid wall, cross-hatched in ink
    for y in range(16):
        for x in range(16):
            c = INK if (x + y) % 4 == 0 or (x - y) % 4 == 0 else (58, 92, 150)
            img.putpixel((ox + x, oy + y), c)
    for x in range(16):
        img.putpixel((ox + x, oy + 15), (20, 36, 80))


FIGHTER = [
    "................",
    "......kkkk......",
    ".....kMMmmk.....",
    ".....kmkkmk..k..",
    ".....kssssk.kMk.",
    "..kk..kssk..kMk.",
    ".kuUk.kmmk..kMk.",
    ".kuUukrRRrkkkmk.",
    ".kUgukrRRrksskk.",
    ".kuUukrrrrk.kgk.",
    "..kukkrrrrk..k..",
    "...k.kmk.mk.....",
    ".....kmk.mk.....",
    "...kkbbbbbbkk...",
    "..kBBBbbbbbbbk..",
    "...kkkkkkkkkk...",
]
ORC = [
    "................",
    "................",
    ".....kkkkk......",
    "....kvvvvvk.....",
    "....kvekevk.k...",
    "....kvvVvvk.kmk.",
    ".....kcvck..kmk.",
    "...kkxxxxxkkkmk.",
    "..kvkxwxxxkvvkk.",
    "..kvkxxwxxk.kwk.",
    "...k.xxxxxk..k..",
    ".....kxk.xk.....",
    ".....kxk.xk.....",
    "...kkbbbbbbkk...",
    "..kBBBbbbbbbbk..",
    "...kkkkkkkkkk...",
]
DRAGON = [
    "................",
    "...........kkk..",
    "..........krRek.",
    "..kk.....krRRkk.",
    ".krRk...krRRk...",
    ".kRrRkkkrRRk....",
    "..kRrRrrRRrk....",
    "...krRrRRrRrkk..",
    "..krrRRrrRRrrRk.",
    "..krRkrrrrkrRk..",
    "...kk.krrk.kk...",
    "......krRk..kk..",
    "....kkrrrrkkrk..",
    "...kkbbbbbbbbk..",
    "..kBBBbbbbbbbbk.",
    "...kkkkkkkkkkk..",
]
SKELETON = [
    "................",
    "......kkkk......",
    ".....kccccck....",
    ".....kckkcck....",
    ".....kccccck....",
    "......kcCck..k..",
    "....kk.kck..kmk.",
    "...kcckcCckkkmk.",
    "...k.kckCck.kmk.",
    "......kcCck.kgk.",
    "......kc.ck..k..",
    ".....kck.kck....",
    ".....kck.kck....",
    "...kkbbbbbbkk...",
    "..kBBBbbbbbbbk..",
    "...kkkkkkkkkk...",
]
POTION = [
    "................",
    "................",
    "......kkkk......",
    "......kwWk......",
    "......kkkk......",
    ".......kMk......",
    ".......kMk......",
    ".....kkuUkk.....",
    "....kuUUMUuk....",
    "...kuUUUUMUuk...",
    "...kuUUUUUUuk...",
    "...kuuUUUUuuk...",
    "....kuuuuuuk....",
    ".....kkkkkk.....",
    "................",
    "................",
]
SCROLL = [
    "................",
    "................",
    "..kkkkkkkkkkk...",
    ".kPpppppppppPk..",
    ".kPkkkkkkkkkPk..",
    "..kppppppppk....",
    "..kpkkpkkkpk....",
    "..kppppppppk....",
    "..kpkkkpkkpk....",
    "..kppppppppk....",
    "..kprRpkkkpk....",
    "..kprrpppppk....",
    ".kPkkkkkkkkkPk..",
    ".kPpppppppppPk..",
    "..kkkkkkkkkkk...",
    "................",
]
SWORD = [
    "................",
    ".............kk.",
    "............kMk.",
    "...........kMmk.",
    "..........kMmk..",
    ".........kMmk...",
    "........kMmk....",
    ".......kMmk.....",
    "..kk..kMmk......",
    "..kgkkMmk.......",
    "...kgGgk........",
    "....kgGk........",
    "...kwkkgk.......",
    "..kwk..kgk......",
    "..kk....kk......",
    "................",
]
CHEST = [
    "................",
    "................",
    "................",
    "...kkkkkkkkkk...",
    "..kWWwWWwWWwWk..",
    "..kwwwwwwwwwwk..",
    "..kkkkkkkkkkkk..",
    "..kgwwwwgwwwgk..",
    "..kgwwwkGkwwgk..",
    "..kgwwwkgkwwgk..",
    "..kgwwwwwwwwgk..",
    "..kkkkkkkkkkkk..",
    "................",
    "................",
    "................",
    "................",
]


def symbol(img, ox, oy, kind):
    """the map's own symbols, inked onto the graph paper"""
    paper(img, ox, oy)
    put = lambda x, y, c=INK: img.putpixel((ox + x, oy + y), c)
    if kind == "door":
        for y in range(16):
            for x in range(16):
                if 4 <= x <= 11:
                    img.putpixel((ox + x, oy + y), (58, 92, 150) if x in (4, 11) or y in (0, 15) else FLOOR)
        for y in range(2, 14):
            put(4, y); put(11, y)
        for x in range(4, 12):
            put(x, 2); put(x, 13)
    elif kind == "stairs":
        for i in range(5):
            for x in range(3 + i, 13 - i + 1):
                put(x, 3 + i * 2)
                put(x, 4 + i * 2, GRID)
            put(3 + i, 3 + i * 2); put(12 - i, 3 + i * 2)
    elif kind == "fountain":
        for y in range(16):
            for x in range(16):
                d = (x - 7.5) ** 2 + (y - 7.5) ** 2
                if 18 <= d <= 30:
                    put(x, y)
                elif d < 18:
                    put(x, y, (90, 150, 220) if (x + y) % 3 else (200, 230, 255))
    elif kind == "dark":
        for y in range(16):
            for x in range(16):
                img.putpixel((ox + x, oy + y), (10, 12, 20))


def main():
    out = sys.argv[1]
    tiles = [("paper", None), ("wall", None), ("door", None), ("stairs", None), ("fountain", None),
             ("sprite", FIGHTER), ("sprite", ORC), ("sprite", SKELETON), ("sprite", DRAGON),
             ("sprite", POTION), ("sprite", SCROLL), ("sprite", SWORD), ("sprite", CHEST)]
    # a small room: walls around, the tiles inside
    W, H = 9, 5
    img = Image.new("RGB", (W * 16, H * 16))
    layout = [
        "wwwwwwwww",
        "wFpOpDpSw",
        "d.p.P.R.w",
        "wQpCpXp>w",
        "wwwwwwwww",
    ]
    key = {'F': FIGHTER, 'O': ORC, 'D': DRAGON, 'S': SKELETON, 'P': POTION, 'R': SCROLL,
           'C': CHEST, 'X': SWORD}
    for y, row in enumerate(layout):
        for x, ch in enumerate(row):
            ox, oy = x * 16, y * 16
            if ch == 'w':
                wall(img, ox, oy)
            elif ch == 'd':
                symbol(img, ox, oy, "door")
            elif ch == '>':
                symbol(img, ox, oy, "stairs")
            elif ch == 'Q':
                symbol(img, ox, oy, "fountain")
            elif ch in key:
                sprite(img, ox, oy, key[ch])
            else:
                paper(img, ox, oy)
    img.resize((W * 16 * 4, H * 16 * 4), Image.NEAREST).save(out)


if __name__ == "__main__":
    main()
