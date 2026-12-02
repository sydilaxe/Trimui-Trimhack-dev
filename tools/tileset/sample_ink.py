#!/usr/bin/env python3
"""The second look: pen and ink on parchment, like the line art in old
rulebooks. The same figures as sample.py, redrawn: black ink outlines,
shading as cross-hatching, and only a little spot colour (enamel reds,
greens, blues and gold stay, everything else becomes paper or ink)."""
import sys
from PIL import Image
import sample as S

PAPER = (226, 210, 168)
PAPER2 = (206, 186, 140)  # the paper's grain / faint rule lines
INK = (34, 26, 22)
SPOT = {  # what keeps its colour, muted like a spot-colour print
    'r': (150, 40, 30), 'R': (190, 70, 50), 'v': (70, 100, 50), 'V': (110, 140, 70),
    'u': (50, 70, 120), 'U': (90, 110, 160), 'g': (170, 130, 50), 'G': (210, 170, 80),
    'e': (190, 40, 30),
}
# light pixels become paper, mid tones a light hatch, dark tones a dense hatch
LIGHT = set("MGcpsWBU")
MID = set("mSCPwgV")
DARK = set("bxk")


def page(img, ox, oy):
    for y in range(16):
        for x in range(16):
            img.putpixel((ox + x, oy + y), PAPER2 if (y % 8 == 7 and x % 2 == 0) else PAPER)


def hatch(x, y, dense):
    return (x + y) % 2 == 0 if dense else (x + y) % 3 == 0


def ink_sprite(img, ox, oy, rows):
    page(img, ox, oy)
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == '.':
                continue
            if ch == 'k':
                c = INK
            elif ch in SPOT:
                c = SPOT[ch]
            elif ch in LIGHT:
                c = PAPER
            elif ch in MID:
                c = INK if hatch(x, y, False) else PAPER
            else:
                c = INK if hatch(x, y, True) else PAPER
            img.putpixel((ox + x, oy + y), c)


def ink_wall(img, ox, oy):
    # a solid wall: dense diagonal hatching, ruled along its edge
    for y in range(16):
        for x in range(16):
            img.putpixel((ox + x, oy + y), INK if (x + y) % 3 == 0 or (x - y) % 3 == 0 else PAPER2)


def ink_symbol(img, ox, oy, kind):
    page(img, ox, oy)
    put = lambda x, y, c=INK: img.putpixel((ox + x, oy + y), c)
    if kind == "door":
        for y in range(16):
            put(4, y); put(11, y)
        for x in range(4, 12):
            put(x, 0); put(x, 15)
        for y in range(3, 13, 3):
            for x in range(5, 11):
                put(x, y)
    elif kind == "stairs":
        for i in range(5):
            for x in range(3 + i, 13 - i):
                put(x, 3 + i * 2)
    elif kind == "fountain":
        for y in range(16):
            for x in range(16):
                d = (x - 7.5) ** 2 + (y - 7.5) ** 2
                if 18 <= d <= 30:
                    put(x, y)
                elif d < 18 and (x * 2 + y) % 4 == 0:
                    put(x, y, SPOT['u'])


def main():
    out = sys.argv[1]
    W, H = 9, 5
    img = Image.new("RGB", (W * 16, H * 16))
    layout = ["wwwwwwwww", "wFpOpDpSw", "d.p.P.R.w", "wQpCpXp>w", "wwwwwwwww"]
    key = {'F': S.FIGHTER, 'O': S.ORC, 'D': S.DRAGON, 'S': S.SKELETON, 'P': S.POTION,
           'R': S.SCROLL, 'C': S.CHEST, 'X': S.SWORD}
    for y, row in enumerate(layout):
        for x, ch in enumerate(row):
            ox, oy = x * 16, y * 16
            if ch == 'w':
                ink_wall(img, ox, oy)
            elif ch == 'd':
                ink_symbol(img, ox, oy, "door")
            elif ch == '>':
                ink_symbol(img, ox, oy, "stairs")
            elif ch == 'Q':
                ink_symbol(img, ox, oy, "fountain")
            elif ch in key:
                ink_sprite(img, ox, oy, key[ch])
            else:
                page(img, ox, oy)
    img.resize((W * 16 * 4, H * 16 * 4), Image.NEAREST).save(out)


if __name__ == "__main__":
    main()
