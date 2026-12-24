#!/usr/bin/env python3
"""The two handhelds the home page's YouTube popup plays on (site/videos.css), cut from the site's own
night room, site/pixel/room.png, one pixel a cell, their screens empty and their keys set anew:

- player.png, the white widescreen one, for a window wider than tall: 188 x 83 cells, its screen
  112 x 63 of them, 16:9
- player-brick.png, the TrimUI Brick, for a window taller than wide: 73 x 110 cells, a millimetre
  each (the videos draw it from the launcher's own 3D model), its screen 65 x 49 of them, 4:3

Each also in the shell the dark theme shows (-dark). The Brick is graphite in the room; the light
theme's is the purple of the site's 3D one, on the same cells.

    python3 design/tools/site-player.py

Needs Pillow. Run it again after room.png changes, and commit what it writes.
"""
from pathlib import Path

from PIL import Image

PIXEL = Path(__file__).resolve().parents[2] / "site/pixel"
CELL = 3  # room.png's pixels a cell
OUT = (17, 19, 16)  # the outline, one cell round each handheld
ROOM = Image.open(PIXEL / "room.png").convert("RGB")


def near(a, b, by=10):
    return sum(abs(p - q) for p, q in zip(a, b)) < by


def cut(x0, y0, w, h):
    """A handheld's cells, and those round it: what the outline keeps out, from the edge in"""
    g = {(x, y): ROOM.getpixel((x0 + x * CELL + 1, y0 + y * CELL + 1)) for x in range(w) for y in range(h)}
    todo, clear = [p for p in g if p[0] in (0, w - 1) or p[1] in (0, h - 1)], set()
    while todo:
        p = todo.pop()
        if p in clear or p not in g or near(g[p], OUT):
            continue
        clear.add(p)
        x, y = p
        todo += [(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)]
    return g, clear


def fill(g, x0, y0, w, h, color):
    for x in range(x0, x0 + w):
        for y in range(y0, y0 + h):
            g[x, y] = color


def save(name, g, clear, shell):
    w, h = max(x for x, _ in g) + 1, max(y for _, y in g) + 1
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    for p, c in g.items():
        if p not in clear:
            im.putpixel(p, shell(p, c) + (255,))
    im.save(PIXEL / f"{name}.png", optimize=True)
    print(name, im.size)


# Their keys. In the room each falls between two cells in its own way, so an arrow, a letter or a ring
# stands a cell off; here every key is a shape of an odd size, even on both sides of its middle cell
ROUND = ["..#####..", ".#hhhoo#.", "#hhooooo#", "#hoooooo#", "#ooooooo#", "#ooooooo#", "#ooooooo#", ".#ooooo#.", "..#####.."]
SMALL = ["..###..", ".#hhh#.", "#ooooo#", "#ooooo#", "#ooooo#", ".#ooo#.", "..###.."]
PILL = [".#######.", "#ohhhhho#", "#ooooooo#", "#ooooooo#", ".#######."]
LETTERS = {"A": [".=.", "=.=", "===", "=.=", "=.="], "B": ["==.", "=.=", "==.", "=.=", "==."],
           "X": ["=.=", "=.=", ".=.", "=.=", "=.="], "Y": ["=.=", "=.=", ".=.", ".=.", ".=."]}
HOLES = ["c.c.c.c", ".......", ".c.c.c."]


def pad():
    """The cross, 21 cells each way and 9 across an arm with its outline: an arrow two cells from each
    end, on the axis, and the dimple in the middle"""
    r, a = 10, 4
    cross = lambda x, y, e=0: min(abs(x), abs(y)) <= a - e and max(abs(x), abs(y)) <= r - e
    rows = [["#" if cross(x, y) and not cross(x, y, 1) else "o" if cross(x, y) else "." for x in range(-r, r + 1)] for y in range(-r, r + 1)]
    for y in range(-r + 1, r):
        for x in range(-r + 1, r):
            if cross(x, y, 1) and (not cross(x, y - 1, 1) or not cross(x - 1, y, 1)):
                rows[y + r][x + r] = "h"  # the light on each edge that looks up or left
    for t in (-1, 0, 1):
        for x, y in ((t, -6), (t, 6), (-6, t), (6, t)):
            rows[y + r][x + r] = "="
        for u in (-1, 0, 1):
            rows[t + r][u + r] = "m"
    for x, y in ((0, -7), (0, 7), (-7, 0), (7, 0)):
        rows[y + r][x + r] = "="
    return ["".join(row) for row in rows]


def key(g, ink, rows, cx, cy, letter=None, shadow=True):
    """A shape on a handheld with its middle cell at cx, cy, and its shadow a cell down and right"""
    w, h = len(rows[0]), len(rows)
    x0, y0 = cx - w // 2, cy - h // 2
    cells = {(x0 + x, y0 + y): c for y, row in enumerate(rows) for x, c in enumerate(row) if c != "."}
    if shadow:
        for x, y in cells:
            g[x + 1, y + 1] = ink["s"]
    if letter:
        cells.update({(cx - 1 + x, cy - 2 + y): c for y, row in enumerate(LETTERS[letter]) for x, c in enumerate(row) if c != "."})
    g.update({p: ink[c] for p, c in cells.items()})


# The widescreen one. Its picture in the room is a third of a cell wider than 112: that is bezel here
wide, round_wide = cut(507, 413, 188, 83)
fill(wide, 37, 9, 114, 63, (29, 31, 33))
fill(wide, 34, 72, 120, 3, (29, 31, 33))
fill(wide, 38, 9, 112, 63, (12, 14, 13))
INK = {"#": OUT, "o": (43, 45, 44), "h": (79, 82, 80), "m": (35, 37, 36), "=": (154, 157, 155), "s": (189, 187, 176)}
fill(wide, 7, 18, 22, 22, (241, 240, 234))
key(wide, INK, pad(), 17, 28)
fill(wide, 157, 16, 26, 26, (241, 240, 234))
for name, x, y in (("X", 169, 20), ("Y", 161, 28), ("A", 177, 28), ("B", 169, 36)):
    key(wide, INK, ROUND, x, y, name)
SHELL = {(241, 240, 234): (58, 62, 64), (255, 255, 255): (90, 94, 98), (201, 199, 188): (38, 40, 43), (214, 212, 200): (38, 40, 43)}


def dark(_, c):
    if min(c) > 170 and max(c) - min(c) < 40:
        return min(SHELL.items(), key=lambda kv: sum(abs(p - q) for p, q in zip(kv[0], c)))[1]
    return c


save("player", wide, round_wide, lambda _, c: c)
save("player-dark", wide, round_wide, dark)

# The Brick
brick, round_brick = cut(264, 329, 73, 110)
fill(brick, 4, 4, 65, 49, (7, 8, 10))
INK = {"#": OUT, "o": (35, 36, 39), "h": (58, 60, 64), "m": (26, 27, 30), "=": (162, 166, 172), "s": (27, 28, 31)}
fill(brick, 2, 58, 68, 46, (59, 62, 68))
fill(brick, 3, 104, 66, 1, (59, 62, 68))
key(brick, INK, pad(), 15, 72)
for name, x, y in (("X", 56, 64), ("Y", 48, 72), ("A", 64, 72), ("B", 56, 80)):
    key(brick, INK, ROUND, x, y, name)
for x in 31, 41:  # F1 and F2, as far from the middle, cell 36, as each other
    key(brick, INK, PILL, x, 63, shadow=False)
for x in 26, 36, 46:  # MENU, SELECT and START
    key(brick, INK, SMALL, x, 101)
for x0 in 8, 58:  # the speakers
    for y, row in enumerate(HOLES):
        for x, c in enumerate(row):
            if c == "c":
                brick[x0 + x, 98 + y] = (30, 32, 35)
# The purple one: a color for each of the graphite's
PURPLE = {(59, 62, 68): (97, 92, 143), (44, 46, 51): (71, 66, 112), (90, 95, 104): (146, 141, 190), (75, 79, 86): (118, 113, 164),
          (35, 36, 39): (82, 77, 126), (58, 60, 64): (118, 113, 164), (162, 166, 172): (190, 186, 224), (27, 28, 31): (60, 56, 96),
          (26, 27, 30): (71, 66, 112), (30, 32, 35): (44, 41, 74), (110, 115, 123): (146, 141, 190)}
PILLS = {(35, 36, 39): (228, 226, 216), (58, 60, 64): (255, 255, 255)}  # F1 and F2 are white on it


def purple(p, c):
    if 26 <= p[0] <= 46 and 61 <= p[1] <= 67:
        return PILLS.get(c, PURPLE.get(c, c))
    return PURPLE.get(c, c)


save("player-brick", brick, round_brick, purple)
save("player-brick-dark", brick, round_brick, lambda _, c: c)
