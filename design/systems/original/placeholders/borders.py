#!/usr/bin/env python3
"""BORDERS, the File Transfer page's place for Border's Your Own: drawn by
this script on a 32-cell grid, each cell 8 pixels of the 256 one, as Album's
is (screenshots-card.py). A handheld's screen: a band of violet and pink with
ZyperOS's lime at its corners, and a game in the middle, Zyper on the grass
under a star. One pose, as the card's folders have. Original work: shapes
from code, no source image.

    borders.py OUT_DIR    writes BORDERS.png and BORDERS-still.png (256 square)
"""
import sys
from pathlib import Path

from PIL import Image

N, CELL = 32, 8
INK = (28, 26, 36, 255)          # the outline
VIOLET = (125, 99, 184, 255)
VIOLET_LIGHT = (156, 130, 214, 255)
PINK = (232, 120, 168, 255)
LIME = (190, 242, 60, 255)       # ZyperOS's
NIGHT = (44, 52, 92, 255)
GRASS = (90, 168, 69, 255)
GRASS_DARK = (47, 122, 58, 255)
GREY = (150, 150, 158, 255)
GREY_DARK = (96, 96, 106, 255)
WHITE = (246, 240, 224, 255)
STAR = (255, 210, 63, 255)


def box(g, x0, y0, x1, y1, color):
    """Cells x0..x1, y0..y1, both ends in"""
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            g[y][x] = color


def cells():
    g = [[None] * N for _ in range(N)]
    # The screen, its corners left open
    box(g, 2, 5, 29, 26, INK)
    for x, y in ((2, 5), (29, 5), (2, 26), (29, 26)):
        g[y][x] = None
    # The border: bands on the slant, lit along the top
    for y in range(6, 26):
        for x in range(3, 29):
            g[y][x] = PINK if (x + y) // 4 % 2 else VIOLET
    for x in range(3, 29):
        if g[6][x] == VIOLET:
            g[6][x] = VIOLET_LIGHT
    for x, y in ((3, 6), (26, 6), (3, 23), (26, 23)):
        box(g, x, y, x + 2, y + 2, LIME)
    # The game in the middle
    box(g, 7, 9, 24, 22, INK)
    box(g, 8, 10, 23, 21, NIGHT)
    box(g, 8, 20, 23, 20, GRASS)
    box(g, 8, 21, 23, 21, GRASS_DARK)
    box(g, 19, 17, 23, 17, GRASS)
    box(g, 20, 18, 23, 19, GRASS_DARK)
    # Zyper, looking up at a star over the ledge
    box(g, 10, 16, 14, 18, GREY)
    g[15][9] = g[14][9] = GREY
    box(g, 13, 13, 16, 16, GREY)
    g[12][13] = GREY_DARK
    box(g, 15, 15, 17, 16, WHITE)
    g[14][15] = INK
    g[15][17] = INK
    g[19][10] = g[19][14] = WHITE
    box(g, 20, 12, 22, 14, STAR)
    g[12][20] = g[12][22] = g[14][20] = g[14][22] = NIGHT
    return g


def main():
    out = Path(sys.argv[1])
    g = cells()
    small = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    for y in range(N):
        for x in range(N):
            if g[y][x]:
                small.putpixel((x, y), g[y][x])
    img = small.resize((N * CELL, N * CELL), Image.NEAREST)
    img.save(out / 'BORDERS.png', optimize=True)
    img.save(out / 'BORDERS-still.png', optimize=True)


if __name__ == '__main__':
    main()
