#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Zyper says thank you: design/illustrations/zyper-thanks.png, the picture of
the tip and the monthly support on Stripe's payment page.

He sits with a heart over him, from the side as the site shows him: his head
is the first standing frame of zyper-side/stand.png (genzyperside.py), read
from it, and the body under it is drawn here. A grid of 40 x 40 cells at 28 px
a cell, as Stripe wants a picture of 1000 px or more, on the payment page's
own color, so no box shows round it. Stripe shows it 226 px wide for a tip and
28 px for the monthly support.

Stripe keeps its own copy: after a change, put the new file on the ZyperOS
products there.

    design/tools/genzyperthanks.py [--check]

Needs Pillow.
"""
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zyperdef as zd  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SIDE = ROOT / "design/illustrations/zyper-side/stand.png"
OUT = ROOT / "design/illustrations/zyper-thanks.png"
STAND_FRAMES = 8
N, CELL = 40, 28
PAGE = (245, 244, 238)  # #f5f4ee, Stripe's page (Settings, Branding, Checkout)
KEY = {
    "k": zd.OUT, "c": zd.CAP, "g": zd.COAT, "b": zd.BEARD, "l": zd.LIME,
    "m": (123, 153, 52),    # lime in shade, as in his cape
    "h": (226, 61, 104),    # the heart, in shade, and its light
    "s": (172, 36, 80),
    "w": (255, 196, 208),
}
AT = (2, 9)  # where he sits; a cell of him is a cell of the standing frame

# His head in the standing frame: (first row, end row, first column)
HEAD = ((0, 9, 18), (9, 16, 25))
SIDE_X = 2  # the strip's empty columns before his tail
BODY_Y = 9
BODY = [
    "..................kgggggg",
    ".................kggggggg",
    "................kgggggggk",
    "..............kgggggggggk",
    "............kkgggggggggk.",
    "...........kgggggggggggk.",
    "..........kggggggggggggk.",
    ".........kggggggggggggk..",
    "........kgggggggggggggk..",
    ".......kggggggggggggggk..",
    ".......kggggggggggggggk..",
    "..kk..kgggkkkkgggggggck..",
    ".kggk.kggkggggkgkgggcck..",
    ".kggggggkggggggkkbbbggk..",
    "..kkkggkgggggggkkbbbggk..",
    "....kggkgggggggkkbbbggk..",
    "....kgggkkkkkkkkkbbbggk..",
    "....kggkbbbbbbbbkbbbggk..",
    ".....kkkkkkkkkkkkkkkkk...",
]
HEART = [
    "..kk...kk..",
    ".khhk.khhk.",
    "khwhhkhhhhk",
    "khwhhhhhhsk",
    "khhhhhhhhsk",
    ".khhhhhssk.",
    "..khhhssk..",
    "...khssk...",
    "....ksk....",
    ".....k.....",
]
SMALL_HEART = [
    ".k.k.",
    "khkhk",
    "khhhk",
    ".khk.",
    "..k..",
]


def put(im, rows, x0, y0):
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c != ".":
                im.putpixel((x0 + x, y0 + y), KEY[c])


def head(im):
    strip = Image.open(SIDE).convert("RGBA")
    frame = strip.crop((0, 0, strip.width // STAND_FRAMES, strip.height))
    for top, end, left in HEAD:
        for y in range(top, end):
            for x in range(left + SIDE_X, frame.width):
                r, g, b, a = frame.getpixel((x, y))
                if a:
                    im.putpixel((AT[0] + x - SIDE_X, AT[1] + y), (r, g, b))


def picture():
    im = Image.new("RGB", (N, N), PAGE)
    put(im, ["." + "l" * 32, "l" * 34, "." + "m" * 32], 3, 35)  # the rug
    put(im, BODY, AT[0], AT[1] + BODY_Y)
    head(im)
    put(im, HEART, 5, 5)
    put(im, SMALL_HEART, 17, 3)
    for x, y in ((3, 19), (34, 4)):
        put(im, [".l.", "lll", ".l."], x, y)
    return im.resize((N * CELL, N * CELL), Image.NEAREST)


def main():
    im = picture()
    if "--check" in sys.argv[1:]:
        if not OUT.exists() or Image.open(OUT).convert("RGB").tobytes() != im.tobytes():
            print("genzyperthanks: %s is not what it draws" % OUT.relative_to(ROOT), file=sys.stderr)
            return 1
        return 0
    im.save(OUT, optimize=True)
    print("%s: %d x %d" % (OUT.relative_to(ROOT), *im.size))
    return 0


if __name__ == "__main__":
    sys.exit(main())
