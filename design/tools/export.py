#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The design's pictures at the sizes each part of ZyperOS shows them, drawn
from the sources in design/, so no part keeps a copy of its own.

    python3 design/tools/export.py            writes design/export/
    python3 design/tools/export.py --check    fails when design/export/ is not
                                              what it writes, or has more

Each size is drawn again from the source, never a picture resized: Zyper's
head and the lockup by design/tools/genzyper.py from zyperdef's cells, the
sprites by design/tools/pixelart.py from design/pixel/. Pixel art is whole
cells at every size, never smoothed (DESIGN.md 10.1); the word is drawn
again at each size. Commit what it writes.

design/export/web/ is for the site, the Board, the blog and the installer's
page, each at 1x, 2x and 3x (NAME.png, NAME@2x.png, NAME@3x.png). 1x is the
size a page shows it at, in CSS pixels:

  lockup.png         the lockup with the word white, for a dark ground, and
  lockup-light.png   with the word dark, for a light one: 162 x 46, the width
                     the site's header and the download and tip pages show
                     it at (the README's 1405 x 400 box at 162 wide), the head
                     on 17 cells of 2 px
  zyper.png          Zyper's head at rest on res/web/zyper*.svg's box, so it
                     lays over them: 90 x 87, 3 px a cell, as the PIN gate and
                     the blog show it
  wordmark.png       the word alone, white, as big as in the 1x lockup (no
                     page shows it alone yet): 110 x 31
  glyphs/NAME.png    design/pixel/glyphs, 1 px a cell: the Board's .px, an
                     11-cell glyph at 11 px
  toys/NAME.png      design/pixel/toys, 2 px a cell: the Board's pack marks,
                     16 px tall for the bone's 8 cells
  stations/NAME.png  design/pixel/stations, 2 px a cell: the marks of the Board's
                     Control Room stations, 26 to 30 px wide in a
                     station's head
  ranks/NAME.png     design/pixel/ranks with the cell of outline round them,
                     2 px a cell, about what the Board's rank lists show
  art/NAME.webp      whole pictures at their own size, every pixel kept, in a
                     third of a PNG's bytes: the shelf of handhelds
                     (design/illustrations/lineup.png), Favorites' heart,
                     and the README's lockups for the site's header: its
                     head needs their 32 cells to look like Zyper
  things/NAME.png    design/pixel/things with the cell of outline round them,
                     3 px a cell: the blog's steps of an item (board-art.py)

Glyphs, toys and stations are one-color art: they take the color of the text round them
(design/pixel/README.md). Their PNG is a mask, black where a cell is ink and
at 55% where it is the shaded edge; a page shows one as a mask-image over
background-color: currentColor.

design/export/android/res/ is the Android app's (android/app/build.gradle.kts
adds it to the app's res), at mdpi, hdpi, xhdpi, xxhdpi and xxxhdpi, 1, 1.5,
2, 3 and 4 times 1x:

  drawable-*/zyper_lockup.png        the lockup with the word dark, for the
                                     light theme
  drawable-night-*/zyper_lockup.png  with the word white, for the dark one
  drawable-*/zyper_lockup_small.png  the same, 40 dp tall, for the header
  drawable-night-*/zyper_lockup_small.png

  zyper_lockup is 190 x 56 dp, the About screen's: the head on 21 cells of
  2 dp. zyper_lockup_small is 140 x 40 dp, the header's: the head on 15
  cells of 2 dp, three quarters of its height as in the big one. Each is
  drawn at the size it is shown, so a cell is whole pixels at every density.

The PNGs carry no time and no resolution, so a run draws the same bytes with
the same Pillow; --check compares a PNG by its pixels (gendrift.py), so
another Pillow's zlib is no drift.
"""
import argparse
import os
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from PIL import Image  # noqa: E402

import gendrift  # noqa: E402
import genzyper as G  # noqa: E402
import pixelart as px  # noqa: E402

ROOT = HERE.parents[1]
OUT = ROOT / "design" / "export"

WEB_SCALES = (1, 2, 3)
# The web's lockup: 17 cells of 2 px and a margin of 3 make it 46 px tall,
# and it sits in the middle of a box 162 wide, as the README's does in 1405
WEB_LOCKUP = {"n": 17, "cpx": 2, "pad": 3, "width": 162}
# The word alone as big as in that lockup
WORD_H = 31
# Pixels a cell at 1x, and whether the cell of outline goes round it
SPRITES = {"glyphs": (1, False), "toys": (2, False), "stations": (2, False), "ranks": (2, True), "things": (3, True)}
MASK = "#000000"
ART = {"lockup": "brand/lockup.png", "lockup-light": "brand/lockup-light.png",
       "lineup": "illustrations/lineup.png", "favorites": "systems/original/animations/FAVORITES-still.png"}

# The Android app's lockup: 21 cells of 2 dp and a margin of 4 make it
# 56 dp tall, the margin even so it stays whole at hdpi's 1.5
ANDROID_LOCKUP = {"n": 21, "cpx": 2, "pad": 4, "width": 190}
# The header's: 15 cells of 2 dp and a margin of 2 make it 40 dp tall, the
# head three quarters of it as above, and every part whole at hdpi too
ANDROID_LOCKUP_SMALL = {"n": 15, "cpx": 2, "pad": 2, "width": 140}
DENSITIES = (("mdpi", 1), ("hdpi", 1.5), ("xhdpi", 2), ("xxhdpi", 3), ("xxxhdpi", 4))


def named(name, scale):
    return name + ".png" if scale == 1 else "%s@%dx.png" % (name, scale)


def outputs():
    """(path under design/export, a PIL image or a PNG's bytes) for every file"""
    for s in WEB_SCALES:
        yield "web/" + named("lockup", s), G.png_lockup(True, scale=s, **WEB_LOCKUP)
        yield "web/" + named("lockup-light", s), G.png_lockup(False, scale=s, **WEB_LOCKUP)
        yield "web/" + named("zyper", s), G.png_web_head(s)
        yield "web/" + named("wordmark", s), G.png_word(WORD_H, s)
    for name, src in ART.items():
        yield "web/art/%s.webp" % name, Image.open(ROOT / "design" / src).convert("RGBA")
    for folder, (cell, outline) in SPRITES.items():
        for txt in sorted((px.PIXEL / folder).glob("*.txt")):
            rows = px.load("%s/%s" % (folder, txt.stem))
            if outline:
                rows = px.outlined(rows)
            for s in WEB_SCALES:
                yield "web/%s/%s" % (folder, named(txt.stem, s)), px.png(rows, cell * s, MASK)
    for dpi, s in DENSITIES:
        yield "android/res/drawable-%s/zyper_lockup.png" % dpi, G.png_lockup(False, scale=s, **ANDROID_LOCKUP)
        yield "android/res/drawable-night-%s/zyper_lockup.png" % dpi, G.png_lockup(True, scale=s, **ANDROID_LOCKUP)
        yield "android/res/drawable-%s/zyper_lockup_small.png" % dpi, G.png_lockup(False, scale=s, **ANDROID_LOCKUP_SMALL)
        yield "android/res/drawable-night-%s/zyper_lockup_small.png" % dpi, G.png_lockup(True, scale=s, **ANDROID_LOCKUP_SMALL)


def write(into):
    """Every file into the folder `into`; the paths written"""
    made = set()
    for rel, what in outputs():
        path = os.path.join(into, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if isinstance(what, bytes):
            with open(path, "wb") as f:
                f.write(what)
        elif rel.endswith(".webp"):
            what.save(path, "WEBP", lossless=True, exact=True, quality=100, method=6)
        else:
            what.save(path, "PNG")
        made.add(rel)
    return made


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--check", action="store_true", help="compare design/export with what it draws, change nothing")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="design-export-") as fresh:
        made = write(fresh)
        if a.check:
            bad = gendrift.drift(fresh, str(OUT), lambda rel: True)
            for line in bad:
                print("export: design/export/%s" % line, file=sys.stderr)
            if bad:
                print("export: design/export is stale: run make design and commit what it writes", file=sys.stderr)
                return 1
            print("export: design/export is what the design draws (%d files)" % len(made))
            return 0
        # A file whose pixels are the same stays as it is, so another Pillow
        # leaves the tree clean; one no longer written goes
        changed = 0
        for rel in sorted(made):
            src, dst = os.path.join(fresh, rel), OUT / rel
            if dst.is_file() and (gendrift._same_png(src, dst) if rel.endswith((".png", ".webp"))
                                  else dst.read_bytes() == Path(src).read_bytes()):
                continue
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
            changed += 1
        gone = sorted(gendrift._files(str(OUT)) - made) if OUT.is_dir() else []
        for rel in gone:
            (OUT / rel).unlink()
        for d in sorted((p for p in OUT.rglob("*") if p.is_dir()), reverse=True):
            if not any(d.iterdir()):
                d.rmdir()
        print("export: design/export, %d files (%d written, %d removed)" % (len(made), changed, len(gone)))
        return 0


if __name__ == "__main__":
    sys.exit(main())
