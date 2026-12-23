#!/usr/bin/env python3
"""ALLGAMES, the home's All Games group: a placeholder drawn by this script,
a crate of games on a 32-cell grid, each cell 8 pixels of the 256 one: four
cartridges standing in it, one with ZyperOS's lime label, and a disc at the
back with a sheen across it. Two poses, 400 ms each, as Favorites' heart
beats: the crate at rest, then the lime cartridge popped up out of it.
Original work: shapes from code, no source image. A real design comes later.

    allgames-card.py OUT_DIR    writes ALLGAMES.png (the 512 x 256 atlas, two
                                poses) and ALLGAMES-still.png (the first, 256)
"""
import math
import sys
from pathlib import Path

from PIL import Image

N, CELL = 32, 8
INK = (28, 26, 36, 255)          # the outline, the disc's hole and the crate's slot
SHELL = (132, 136, 146, 255)
SHELL_LIGHT = (176, 180, 190, 255)
SHELL_DARK = (94, 98, 108, 255)
PAPER = (246, 240, 224, 255)     # each label's lit edge
LIME = (190, 242, 60, 255)       # ZyperOS's, the cartridge that pops up
BLUE = (91, 143, 214, 255)
PURPLE = (138, 111, 192, 255)
RED = (214, 86, 74, 255)
SILVER = (214, 217, 223, 255)    # the disc
SHEEN_BLUE = (159, 212, 240, 255)
SHEEN_PINK = (242, 184, 212, 255)
DISC_X, DISC_Y = 23, 11          # the disc's centre


def rect(g, x0, y0, x1, y1, color):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            g[y][x] = color


def disc(g):
    """Standing at the back: silver, a sheen across its top left, its hub"""
    for y in range(3, 20):
        for x in range(15, 32):
            dx, dy = x + .5 - DISC_X, y + .5 - DISC_Y
            d = math.hypot(dx, dy)
            if d > 7.6:
                continue
            if d > 6.7 or d < 1.3:
                color = INK
            elif d < 2.4:
                color = SHELL
            else:
                a = math.atan2(dy, dx)
                if -2.5 < a < -1.9:
                    color = SHEEN_BLUE
                elif -1.9 <= a < -1.4:
                    color = LIME
                elif -1.4 <= a < -0.9:
                    color = SHEEN_PINK
                elif d > 5.6:
                    color = SHELL_LIGHT
                else:
                    color = SILVER
            g[y][x] = color


def cart(g, x0, top, label):
    """Standing in the crate, six cells wide: an ink edge, the shell lit at
    its top, a label with its top edge lit; the crate hides its foot"""
    rect(g, x0, top, x0 + 5, 21, INK)
    rect(g, x0 + 1, top + 1, x0 + 4, 21, SHELL)
    rect(g, x0 + 1, top + 1, x0 + 4, top + 1, SHELL_LIGHT)
    rect(g, x0 + 1, top + 3, x0 + 4, top + 7, label)
    rect(g, x0 + 1, top + 3, x0 + 4, top + 3, PAPER)


def crate(g):
    """Its rim lit, its front in shell with three boards, a slot for a hand"""
    rect(g, 2, 17, 29, 29, INK)
    rect(g, 3, 18, 28, 28, SHELL)
    rect(g, 3, 18, 28, 18, SHELL_LIGHT)
    for y in (22, 26, 28):
        rect(g, 3, y, 28, y, SHELL_DARK)
    rect(g, 6, 20, 25, 20, INK)


def pose(up):
    g = [[None] * N for _ in range(N)]
    disc(g)
    cart(g, 4, 9, BLUE)
    cart(g, 9, 4 if up else 7, LIME)
    cart(g, 14, 10, PURPLE)
    cart(g, 19, 12, RED)
    crate(g)
    img = Image.new('RGBA', (N * CELL, N * CELL), (0, 0, 0, 0))
    px = img.load()
    for y in range(N):
        for x in range(N):
            if g[y][x]:
                for j in range(CELL):
                    for i in range(CELL):
                        px[x * CELL + i, y * CELL + j] = g[y][x]
    return img


def main():
    out = Path(sys.argv[1])
    a, b = pose(False), pose(True)
    atlas = Image.new('RGBA', (512, 256), (0, 0, 0, 0))
    atlas.paste(a, (0, 0))
    atlas.paste(b, (256, 0))
    atlas.save(out / 'ALLGAMES.png', optimize=True)
    a.save(out / 'ALLGAMES-still.png', optimize=True)


if __name__ == '__main__':
    main()
