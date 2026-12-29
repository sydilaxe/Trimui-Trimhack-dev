"""NetHack's tile lists joined to its monster and object tables. The names here
are the keys of the Super-duper NetHack models (tools/superduper)."""
import re

SHARE = "/win/share/"


def names(nh, which):
    text = open(nh + SHARE + which + ".txt", encoding="latin-1").read()
    return re.findall(r"^# tile \d+ \((.*)\)$", text, re.M)


def tables(path):
    """(objects in table order, monsters) from dumpdata's output"""
    objs, mons = [], []
    for line in open(path):
        line = line.rstrip("\n")
        if line.startswith("O "):
            _, _i, cls, mat, color, _sub, rest = line.split(" ", 6)
            name, descr = rest.split("|")
            objs.append(dict(cls=int(cls), mat=int(mat), color=int(color), name=name, descr=descr))
        elif line.startswith("M "):
            _, _i, _let, color, _size, name = line.split(" ", 5)
            mons.append(dict(color=int(color), name=name.split("|")[0]))
    return objs, mons


def object_tiles(nh, data):
    """one entry for each tile of objects.txt: key, name, descr, cls, mat, color"""
    objs, _ = tables(data)
    out, at, seen = [], 0, {}
    for n in names(nh, "objects"):
        real, descr = n.split(" / ")[-1], n.split(" / ")[0]
        o = None
        for i in range(at, len(objs)):   # the tiles follow the table; some tiles have no object of their own
            if objs[i]["name"] == real:
                o, at = objs[i], i + 1
                break
        if o is None:   # an extra appearance (scroll labels, wands): like the object before it
            o = dict(objs[max(at - 1, 0)], name=real, descr=descr)
            if objs[at:at + 1] and objs[at]["name"] == "" and objs[at]["descr"]:
                o = dict(objs[at], name=real)
                at += 1
        k = "%d:%s" % (o["cls"], n)
        seen[k] = seen.get(k, 0) + 1
        out.append(dict(key="obj:" + k + ("#%d" % seen[k] if seen[k] > 1 else ""), name=real, descr=descr,
                        cls=o["cls"], mat=o["mat"], color=o["color"]))
    return out


def wanted(nh, data):
    return dict(objects=object_tiles(nh, data))
