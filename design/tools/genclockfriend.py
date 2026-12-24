#!/usr/bin/env python3
"""Zyper's friend on the clock screensaver: his cells and his car's, for the launcher.

Shurastey's one definition is design/tools/shurasteydef.py. Nothing of him is
drawn here: this asks that file for the poses the clock's visit needs
(DESIGN.md 11.37) and writes them as C, src/clockfriend.h, for
src/clockfriend.c to draw. His colors and his car's are that file's too.

    design/tools/genclockfriend.py > src/clockfriend.h     (make design does)
    design/tools/genclockfriend.py --sheet OUT.png          every frame on one
                                                            sheet, to look at

A frame is kept as its rows' runs, cut to the box he fills: a count, then for
each run how many cells and which color (0 is no cell).
"""
import math
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import shurasteydef as sd  # noqa: E402

# ---- the poses the visit needs --------------------------------------------------
#
# A name with a number is a loop: his tail's wag, his legs' beat, his ears in
# the wind. His mouth is shut at rest; his tongue is out when he runs, rides
# and bows to play, and when he is out of breath.
wag = lambda i, n, mid, far: mid + far * math.sin(2 * math.pi * i / n)
OWN = sd.frames(0.0)
F = {}
for i in range(8):
    F[f"stand{i}"] = dict(tail=wag(i, 8, .72, .2))
for i in range(8):
    F[f"lie{i}"] = dict(lie=True, tail=wag(i, 8, .45, .14))
for i in range(8):
    F[f"bow{i}"] = dict(bow=True, tail=wag(i, 8, .9, .1), mouth=.8, head=.15)
for i in range(8):
    F[f"near{i}"] = dict(tail=wag(i, 8, .72, .2), head=-.12)                       # nose to nose
for i in range(8):
    F[f"pant{i}"] = dict(tail=wag(i, 8, .72, .2), mouth=.6 + .15 * (i & 1))       # out of breath
for i in range(8):
    F[f"watch{i}"] = dict(sit=True, tail=wag(i, 8, .3, .1), head=.18)              # sitting, his eyes on the sky
for i in range(12):
    F[f"run{i}"] = sd.run(i / 12)
for i in range(4):
    F[f"ride{i}"] = dict(sit=True, tail=.34, mouth=.9, ear=.55 + .2 * math.sin(math.pi * i / 2), head=.05)
for i in range(4):
    F[f"sniff{i}"] = dict(tail=wag(i, 4, .6, .12), head=-.55)
F["quiet"] = dict(tail=.6)
for k in ("jump0", "jump1", "jump2", "squash"):
    F[k] = OWN[k]
F["liequiet"] = dict(lie=True, tail=.4)
F["lieyawn"] = dict(lie=True, tail=.4, mouth=1, head=.2, shut=True)
F["down"] = dict(lie=True, down=True, tail=.3)
F["sleep0"] = OWN["sleep0"]
F["sleep1"] = OWN["sleep1"]

# A color its number: none, his three, the four he shares with Zyper (the
# launcher has those: src/zyper.h), then his car's
SHARED = ("ink", "tongue", "out", "shine")
NAMES = [*sd.COLORS, *SHARED, *sd.CAR]
INDEX = {n: i + 1 for i, n in enumerate(NAMES)}


def runs(grid):
    """(x0, y0, w, h, bytes): the grid's filled box, and its rows as runs"""
    cells = [(x, y) for y, r in enumerate(grid) for x, v in enumerate(r) if v]
    x0, x1 = min(x for x, _ in cells), max(x for x, _ in cells)
    y0, y1 = min(y for _, y in cells), max(y for _, y in cells)
    out = []
    for y in range(y0, y1 + 1):
        row, pairs = [INDEX[v] if v else 0 for v in grid[y][x0:x1 + 1]], []
        while row and row[-1] == 0:
            row.pop()
        for c in row:
            if pairs and pairs[-1][1] == c and pairs[-1][0] < 255:
                pairs[-1][0] += 1
            else:
                pairs.append([1, c])
        out += [len(pairs)] + [v for p in pairs for v in p]
    return x0, y0, x1 - x0 + 1, y1 - y0 + 1, out


def place(car, names):
    """Where the cells of those colors are on his car: cells from its middle toward its nose, and over the ground"""
    return [(x - sd.CAR_COLS / 2 + .5, sd.CAR_ROWS - 2 - y) for y, r in enumerate(car) for x, v in enumerate(r) if v in names]


def sheet(path, grids, cars):
    rgb = dict(sd.COLORS, ink=(17, 19, 16), tongue=(214, 118, 146), out=(43, 45, 44), shine=(245, 244, 238), **sd.CAR)
    cols, S = 10, 3
    rows_n = (len(grids) + cols - 1) // cols
    W, H = cols * sd.COLS, rows_n * sd.ROWS + sd.CAR_ROWS
    img = [[(120, 190, 110)] * W for _ in range(H)]
    for i, g in enumerate(grids.values()):
        for y, r in enumerate(g):
            for x, v in enumerate(r):
                if v:
                    img[i // cols * sd.ROWS + y][i % cols * sd.COLS + x] = rgb[v]
    for i, g in enumerate(cars):
        for y, r in enumerate(g):
            for x, v in enumerate(r):
                if v:
                    img[rows_n * sd.ROWS + y][i * sd.CAR_COLS + x] = rgb[v]
    raw = b"".join(b"\0" + b"".join(bytes(p) * S for p in r) for r in img for _ in range(S))
    chunk = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W * S, H * S, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def main(argv):
    grids = {k: sd.pose(**v) for k, v in F.items()}
    cars = [sd.fusca(0), sd.fusca(1)]
    for k, g in grids.items():
        if any(r[0] or r[-1] for r in g) or any(g[0]):
            raise SystemExit(f"genclockfriend: {k} reaches the edge of his grid")
    if "--sheet" in argv:
        sheet(argv[argv.index("--sheet") + 1], grids, cars)
        return 0
    guard = "ZYPEROS_CLOCKFRIEND_H"
    colors = dict(sd.COLORS, **sd.CAR)
    data, frames = [], []
    for g in [*grids.values(), *cars]:
        x0, y0, w, h, r = runs(g)
        frames.append((len(data), x0, y0, w, h))
        data += r
    tent = place(cars[0], ("tent", "tent2"))
    top = max(y for _, y in tent)
    roof = [x for x, y in tent if y == top]
    lamp = place(cars[0], ("lamp",))
    mean = lambda v: round(sum(v) / len(v))
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */",
           "/* GENERATED by design/tools/genclockfriend.py from design/tools/shurasteydef.py: edit him there. */",
           f"#ifndef {guard}", f"#define {guard}", "",
           "/* Zyper's friend and his car, for the clock screensaver (src/clockfriend.c). He faces right on",
           " * FRIEND_COLS x FRIEND_ROWS cells, the ground under row FRIEND_ROWS - 2; his car's nose is to the right",
           " * on FRIEND_CAR_COLS x FRIEND_CAR_ROWS, the ground under row FRIEND_CAR_ROWS - 2. */",
           f"#define FRIEND_COLS {sd.COLS}", f"#define FRIEND_ROWS {sd.ROWS}",
           f"#define FRIEND_CAR_COLS {sd.CAR_COLS}", f"#define FRIEND_CAR_ROWS {sd.CAR_ROWS}",
           "/* On his car: the middle of its roof tent's top and its lamp, cells from its middle toward its nose",
           " * and over the ground */",
           f"#define FRIEND_ROOF_X {mean(roof)}", f"#define FRIEND_ROOF_UP {top + 1}",
           f"#define FRIEND_LAMP_X {mean([x for x, _ in lamp])}", f"#define FRIEND_LAMP_UP {mean([y for _, y in lamp])}", "",
           "/* A cell's color: 0xRRGGBB, or one he shares with Zyper (src/zyper.h) */",
           "enum { FRIEND_INK = -1, FRIEND_TONGUE = -2, FRIEND_OUT = -3, FRIEND_SHINE = -4 };",
           "static const int FRIEND_RGB[] = { 0, " + ", ".join(
               "FRIEND_" + n.upper() if n in SHARED else "0x%02X%02X%02X" % colors[n] for n in NAMES) + " };", "",
           "/* His frames, then his car's two (its wheels' turn) */",
           "enum { " + ", ".join("FRIEND_" + k.upper() for k in grids) + ", FRIEND_FRAMES, FRIEND_CAR = FRIEND_FRAMES };",
           "/* Where a frame's runs begin, and the box they fill on its grid */",
           "static const struct { unsigned at; unsigned char x, y, w, h; } FRIEND_FRAME[] = {"]
    names = [*grids, "his car", "his car, its wheels turned"]
    out += ["\t{ %d, %d, %d, %d, %d },   /* %s */" % (*f, n) for f, n in zip(frames, names)]
    out += ["};", "/* For each row: how many runs, then each run's length and color */", "static const unsigned char FRIEND_RUNS[] = {"]
    out += ["\t" + ", ".join(str(v) for v in data[i:i + 32]) + "," for i in range(0, len(data), 32)]
    out += ["};", "", f"#endif /* {guard} */", ""]
    sys.stdout.write("\n".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
