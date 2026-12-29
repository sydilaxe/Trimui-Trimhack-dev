#!/usr/bin/env python3
"""Packs Super-duper NetHack's models (package/superduper, tools/superduper)
for the game, and says how each flat Lamplit tile is drawn (lamplit.c).

usage: lamplit.py NETHACK_DIR DATA_TXT MODELS.sdm.gz OUT.3d OUT_TILES.txt
  OUT.3d         the models, and which one each of NetHack's tiles is (src/r3d.c reads it)
  OUT_TILES.txt  a line for each tile: kind, model, colour, two numbers
"""
import gzip
import re
import struct
import sys

import tilenames

WALLS = ["main", "mines", "gehennom", "knox", "sokoban"]
ARMS = dict(vertical=3, horizontal=12, tlcorn=10, trcorn=6, blcorn=9, brcorn=5, tuwall=13, tdwall=14, tlwall=7,
            trwall=11)   # 1 up, 2 down, 4 left, 8 right
ARMS["cross wall"] = 15
GROUND = {"floor of a room": (0, 256), "dark part of a room": (0, 200), "corridor": (1, 230), "lit corridor": (1, 320),
          "no door": (0, 230), "pool": (2, 256), "water": (2, 220), "molten lava": (3, 256), "wall of lava": (3, 200),
          "ice": (4, 256), "cloud": (5, 256), "air": (6, 256)}
# NetHack 5.0.1's names for monsters the models know by older ones, and the nearest for
# those NetHack lists but never makes
ALIAS = {"cave dweller": "caveman", "cleric": "priest", "high cleric": "high priest", "aligned cleric": "priest",
         "dwarf leader": "dwarf lord", "dwarf ruler": "dwarf king", "gnome leader": "gnome lord",
         "gnome ruler": "gnome king", "kobold leader": "kobold lord", "ogre leader": "ogre lord",
         "ogre tyrant": "ogre king", "vampire leader": "vampire lord", "vampire mage": "vampire lord",
         "elf-noble": "elf-lord", "elven monarch": "Elvenking", "amorous demon": "incubus",
         "Goblin King": "hill orc", "High-elf": "Grey-elf", "shimmering dragon": "silver dragon",
         "baby shimmering dragon": "baby silver dragon", "vorpal jabberwock": "jabberwock", "Cerberus": "hell hound",
         "beholder": "floating eye"}
EXPL = ["dark", "noxious", "muddy", "wet", "magical", "fiery", "frosty"]
POS = ["top left", "top center", "top right", "middle left", "middle center", "middle right", "bottom left",
       "bottom center", "bottom right"]


def read_models(path):
    b, p, out = gzip.open(path, "rb").read(), 8, {}
    assert b[:4] == b"SDM1", "not a model export: " + path
    for _ in range(struct.unpack_from("<I", b, 4)[0]):
        n = b[p]
        name = b[p + 1:p + 1 + n].decode("ascii")
        cut, _z, nv, nf = struct.unpack_from("<BBII", b, p + 1 + n)
        p += 11 + n
        end = p + nv * 6 + nf * 10
        out[name] = (cut, nv, nf, b[p:end])
        p = end
    return out


def fixed(name, model):
    """glass and soft shadows, which only a graphics card draws, as plain colours"""
    cut, nv, nf, raw = model
    if name not in ("other:fountain", "other:tree"):
        return model
    out, n = bytearray(raw[:nv * 6]), 0
    for i in range(nf):
        a, b, c, r, g, bl, fl = struct.unpack_from("<3H4B", raw, nv * 6 + i * 10)
        if fl & 4:
            if name == "other:tree":   # the shadow painted under it: ours is a real one
                continue
            r, g, bl, fl = 72, 132, 196, fl & ~4   # the fountain's water
        out += struct.pack("<3H4B", a, b, c, r, g, bl, fl)
        n += 1
    return cut, nv, n, bytes(out)


def other(name):
    """(kind, model key or None, a, b) for a tile of other.txt"""
    m = re.match(r"(\w+) walls (.*)$", name)
    if m:
        return "W", None, WALLS.index(m.group(1)), ARMS[m.group(2)]
    if name in GROUND:
        return ("G", None) + GROUND[name]
    m = re.match(r"(.*) zap (\d) (\d)$", name)
    if m:
        return "Z", None, int(m.group(2)) - 1, int(m.group(3))
    m = re.match(r"explosion (\w+) (.*)$", name)
    if m:
        return "X", None, EXPL.index(m.group(1)), POS.index(m.group(2))
    return "P", "other:" + name.replace("branch ", ""), 0, 0


def main():
    nh, data, src, out3d, outtiles = sys.argv[1:6]
    models = read_models(src)
    _, mons = tilenames.tables(data)
    color = {m["name"]: m["color"] for m in mons}
    tiles, missing = [], []

    def add(kind, key, c=7, a=0, b=0):
        if key and key not in models and key[4:] in ALIAS:
            key = "mon:" + ALIAS[key[4:]]
        if key is not None and key not in models:
            if kind != "P":
                missing.append(key)
            kind, key = "F", None
        tiles.append((kind, key, c, a, b))

    monsters = [n.partition(",")[0] for n in tilenames.names(nh, "monsters")]
    for n in monsters:
        add("M", "mon:" + n if n != "invisible monster" else None, color.get(n, 7)) if n != "invisible monster" \
            else tiles.append(("F", None, 7, 0, 0))
    for o in tilenames.object_tiles(nh, data):
        add("O", o["key"], o["color"])
    for n in tilenames.names(nh, "other"):
        kind, key, a, b = other(n)
        if key is None:
            tiles.append((kind, None, 7, a, b))
        else:
            add(kind, key)
    for n in monsters:   # NetHack 5.0's tile2bmp ends with every monster again: its statue
        add("S", "mon:" + n) if n != "invisible monster" else tiles.append(("F", None, 7, 0, 0))
    if missing:
        print("lamplit: no model for", ", ".join(sorted(set(missing))), file=sys.stderr)

    used = sorted({t[1] for t in tiles if t[1]})
    index = {k: i for i, k in enumerate(used)}
    b = bytearray(b"L3D1" + struct.pack("<I", len(tiles)))
    for t in tiles:
        b += struct.pack("<h", index[t[1]] if t[1] else -1)
    b += b"\0" * (-len(b) % 4)
    b += struct.pack("<I", len(used))
    for k in used:
        cut, nv, nf, raw = fixed(k, models[k])
        b += bytes([len(k)]) + k.encode() + struct.pack("<BII", cut, nv, nf)
        if len(b) & 1:
            b += b"\0"
        b += raw
    open(out3d, "wb").write(b)
    with open(outtiles, "w") as f:
        for kind, key, c, x, y in tiles:
            f.write("%s %d %d %d %d\n" % (kind, index[key] if key else -1, c, x, y))
    print("lamplit: %d tiles, %d models, %d bytes" % (len(tiles), len(used), len(b)))


if __name__ == "__main__":
    main()
