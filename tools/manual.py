#!/usr/bin/env python3
"""Trimhack's manual as a PDF: docs/manual.md with its pictures, printed by headless Chrome / Chromium.

    tools/manual.py --check                             its commands, game menu and buttons are the game's
    tools/manual.py --out build/Trimhack-Manual.pdf     the same, then the PDF (make manual)

The PDF needs markdown-it-py (pip install markdown-it-py) and Chrome or Chromium ($CHROME, else found)."""
import argparse
import glob
import html
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANUAL = os.path.join(ROOT, "docs", "manual.md")

CSS = """
@page { size: A4; margin: 17mm 17mm 19mm;
        @bottom-center { content: "Trimhack " var(--v) "   \\B7   " counter(page); font: 8.5pt sans-serif; color: #777; } }
html { font: 10.3pt/1.5 "DejaVu Sans", "Liberation Sans", Arial, sans-serif; color: #1c1c1c; }
body { margin: 0; }
h1 { font-size: 24pt; line-height: 1.2; margin: 0 0 4px; }
h2 { font-size: 15.5pt; border-bottom: 2px solid #3454a4; padding-bottom: 3px; margin: 26px 0 10px; }
h3 { font-size: 12pt; margin: 16px 0 6px; }
h1, h2, h3 { break-after: avoid; }
p, li { orphans: 3; widows: 3; }
a { color: #28479a; text-decoration: none; }
code { font: 9pt "DejaVu Sans Mono", monospace; background: #eef0f5; padding: 0 3px; border-radius: 2px; }
table { border-collapse: collapse; width: 100%; margin: 8px 0 14px; font-size: 9.2pt; }
th, td { border: 1px solid #d0d4dd; padding: 3.5px 7px; vertical-align: top; text-align: left; }
th { background: #14171f; color: #fff; }
td:first-child { width: 32%; }
tr { break-inside: avoid; }
thead { display: table-header-group; }
img { display: block; width: 62%; margin: 10px auto 14px; border-radius: 4px; break-inside: avoid; }
.version { color: #666; margin: 0 0 18px; }
"""


def die(msg):
    sys.exit("manual: " + msg)


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


def strings(text):
    return re.findall(r'"((?:[^"\\]|\\.)*)"', text)


def section(text, heading):
    """what is under a heading, up to the next one"""
    m = re.search(r"(?m)^" + re.escape(heading) + r"\n(.*?)(?=^##|\Z)", text, re.S | re.M)
    return m.group(1) if m else die(f"no '{heading}' in docs/manual.md")


def rows(text):
    return [r for r in re.findall(r"(?m)^\| (.+?) \|", text)][1:]


def same(what, manual, game):
    if manual != game:
        missing, extra = [x for x in game if x not in manual], [x for x in manual if x not in game]
        die(f"{what} aren't the game's: missing {missing}, not in the game {extra}" if missing or extra else
            f"{what} are in another order than the game's: {game}")


def check(text):
    cfg = read("src", "tui_cfg.c")
    cats = strings(re.search(r"tui_cat_names\[\] = \{(.*?)\};", cfg, re.S).group(1))
    cmds = re.findall(r'\{"\w+", "([^"]+)", "(?:[^"\\]|\\.)*", (\d)\}', cfg)
    if len(cats) != 6 or len(cmds) < 60:
        die("the commands weren't found in src/tui_cfg.c")
    for i, cat in enumerate(cats):
        same(f"the {cat} commands", rows(section(text, "### " + cat)), [n for n, c in cmds if int(c) == i])
    menu = re.search(r"static int game_menu\(void\)\n\{\n.*?labels\[\] = \{(.*?)\};", read("src", "wintrimui.c"), re.S)
    same("the game menu's choices", rows(section(text, "## The game menu")), strings(menu.group(1)) if menu else [])
    # the buttons' first commands: the row of each names what the command is
    first = strings(re.search(r"def\[HK_COUNT\] = \{(.*?)\};", cfg).group(1))
    words = {"fire": "fire", "apply": "apply", "travel": "travel", "cast": "cast", "zoom": "zoom", "msglog": "message log"}
    for b, c in zip(strings(re.search(r"tui_hk_names\[HK_COUNT\] = \{(.*?)\};", cfg).group(1)), first):
        if not re.search(rf"(?m)^\| \*\*{b}\*\* \| [^|]*{words.get(c, '?')}[^|]*\* \|", text):
            die(f"{b} is '{c}' at first in the game; the buttons' table says something else")
    for p in re.findall(r"!\[[^\]]*\]\(([^)]+)\)", text):
        if not os.path.exists(os.path.join(ROOT, "docs", p)):
            die(f"docs/{p} isn't there")
    print(f"manual: {len(cmds)} commands, the game menu and the buttons are the game's")


def find_chrome():
    cands = [os.environ.get("CHROME")] + [shutil.which(n) for n in
                                          ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser")]
    cands += sorted(glob.glob("/opt/pw-browsers/chromium-*/chrome-linux*/chrome"))
    return next((c for c in cands if c and os.path.exists(c)), None)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true", help="only the check, no PDF")
    ap.add_argument("--version", help="the version on it (default: src/version.h's)")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "Trimhack-Manual.pdf"))
    a = ap.parse_args()
    with open(MANUAL, encoding="utf-8") as f:
        text = f.read()
    check(text)
    if a.check:
        return
    from markdown_it import MarkdownIt
    chrome = find_chrome() or die("no Chrome or Chromium found (set CHROME)")
    version = html.escape(a.version or re.search(r'TRIMHACK_VERSION "([^"]+)"', read("src", "version.h")).group(1))
    body = MarkdownIt("commonmark", {"html": False}).enable("table").render(text)
    body = body.replace("</h1>", f'</h1>\n<p class="version">For version {version}</p>', 1)
    page = (f'<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>Trimhack {version}: the manual</title>'
            f'<style>:root {{ --v: "{version}"; }}{CSS}</style></head><body>{body}</body></html>')
    out = os.path.abspath(a.out)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    if os.path.exists(out):
        os.remove(out)
    with tempfile.TemporaryDirectory() as work:
        shutil.copytree(os.path.join(ROOT, "docs", "manual"), os.path.join(work, "manual"))
        with open(os.path.join(work, "manual.html"), "w", encoding="utf-8") as f:
            f.write(page)
        r = subprocess.run([chrome, "--headless", "--no-sandbox", "--disable-gpu", "--no-pdf-header-footer",
                            f"--print-to-pdf={out}", "file://" + os.path.join(work, "manual.html")],
                           capture_output=True, text=True, timeout=180)
    if r.returncode or not os.path.exists(out) or os.path.getsize(out) < 10000:
        die(f"printing failed ({r.returncode}):\n{r.stderr[-2000:]}")
    print(f"manual: {out} ({os.path.getsize(out) // 1024} KB)")


if __name__ == "__main__":
    main()
