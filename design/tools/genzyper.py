#!/usr/bin/env python3
"""Export Zyper and the ZyperOS lettering everywhere a still of them is kept.

    python3 design/tools/genzyper.py

Writes, from design/tools/zyperdef.py alone:

  design/brand/lockup.png    the head beside the word, transparent, for the README
  design/brand/lockup-light.png  the same with the word dark, for a light page
  design/brand/zyper.png     the head alone, transparent
  design/brand/icon.svg      the same head, square, a cell a unit: the big
                           icons' (design/tools/site-art.sh, installer/tools/icons.sh)
  design/brand/wordmark.png  the word alone, transparent
  res/web/mark.svg         the lockup, Over The Hare's logo
  res/web/mark-light.svg   the same with the word dark, for the page in Beard
  res/web/icon.svg         the head on fewer cells, square, the favicon and
                           the small icons'
  res/web/zyper.svg        the head, on the PIN gate and beside the name
  res/web/zyper-shut.svg   the same with the eyes shut, laid over it while a
                           PIN is typed and for a blink
  res/web/zyper-wrong.svg  the head the other way with the tongue in, laid
                           over it at a wrong PIN
  res/web/zyper-land.svg   the hop's landing, squashed, for the right PIN
  src/zypermark.h          the head's shapes and extent, for src/zyperhead.c

design/tools/export.py draws the lockup, the head and the word again with
these functions at the sizes the web pages and the Android app show them
(design/export/).

Zyper is pixel art wherever he is (DESIGN.md 10): the head is zyperdef's
cells(), a grid of square cells with the cell round him, at a size picked for
each file, as the launcher picks one for each place. A PNG draws each cell as
a square of whole pixels; an SVG as squares of one unit with crisp edges, its
width and height in the page a whole number of pixels a cell where it can be.
The stills of one place (zyper*.svg) share one box, so they lay exactly over
each other.

The word stays the smooth lettering: round-capped strokes, drawn at 4x and
downsampled with LANCZOS in a PNG (PIL's rasterizer has no antialiasing of its
own) and as stroked paths in an SVG, the same model, so the two cannot drift.

Transparent PNGs, because GitHub renders the README on a light or a dark
ground depending on the reader; the word is in the beard's white, which is
for a dark ground, and the README's header is a dark card for that reason.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zyperdef as Z  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SS = 4

# The sizes, in cells across the grid (zyperdef.VW) and a cell's pixels. The
# README's lockup and head are big enough for the eyes' light (n 30 and up);
# the web page's head is the File Transfer page's, 3 CSS pixels a cell (the
# R36S video's n 26); the logo and the favicon are as small as he still reads.
README_N, README_CPX = 32, 10       # lockup.png: 400 px tall...
LOCKUP_W = 1405                     # ...and this wide, the size the site's header,
                                    # the blog and the videos lay it out at
HEAD_N = 32                         # zyper.png: the biggest whole cell in 512,
                                    # and readme/icon.svg, the big icons
WEB_N, WEB_CPX = 26, 3              # zyper*.svg on the PIN gate
MARK_N, MARK_CPX = 16, 2            # mark.svg in the web page's sidebar
ICON_N = 16                         # web/icon.svg, the favicon and the icons
                                    # too small for HEAD_N's cells


# ---- the cells ------------------------------------------------------------------

def frame(n, **pose):
    """His head on n cells, with the cell round him: (i0, j0, rows), the box's
    corner in cells and its rows of color names (None for no cell)."""
    return Z.cells(n, outline=True, **pose)


def union(frames):
    """The box all of `frames` fit in, in cells: (i0, j0, w, h)."""
    i0 = min(f[0] for f in frames)
    j0 = min(f[1] for f in frames)
    i1 = max(f[0] + len(f[2][0]) for f in frames)
    j1 = max(f[1] + len(f[2]) for f in frames)
    return i0, j0, i1 - i0, j1 - j0


def runs(f, box):
    """{color name: [(x, y, length)]}, a frame's cells as runs along its
    rows, in cells from the box's corner."""
    i0, j0, rows = f
    out = {}
    for y, row in enumerate(rows):
        x = 0
        while x < len(row):
            c = row[x]
            if c is None:
                x += 1
                continue
            e = x
            while e < len(row) and row[e] == c:
                e += 1
            out.setdefault(c, []).append((i0 - box[0] + x, j0 - box[1] + y, e - x))
            x = e
    return out


def draw_cells(im, f, box, x, y, cpx):
    """A frame's cells onto `im`, the box's corner at (x, y), whole pixels."""
    d = ImageDraw.Draw(im)
    for c, rs in runs(f, box).items():
        col = Z.PIXEL_RGB[c] + (255,)
        for cx, cy, n in rs:
            d.rectangle([x + cx * cpx, y + cy * cpx, x + (cx + n) * cpx - 1, y + (cy + 1) * cpx - 1],
                        fill=col)


def svg_cells(f, box, x=0.0, y=0.0, k=1.0):
    """A frame's cells as one path per color, the box's corner at (x, y) and
    a cell k units a side."""
    out = []
    for c in Z.PIXEL:
        rs = runs(f, box).get(c)
        if not rs:
            continue
        d = "".join("M%s %sh%sv%sh-%sz" % (num(x + cx * k), num(y + cy * k), num(n * k), num(k), num(n * k))
                    for cx, cy, n in rs)
        out.append('<path fill="%s" d="%s"/>' % (Z.hexf(Z.PIXEL_RGB[c]), d))
    return "".join(out)


def num(v):
    return ("%.2f" % v).rstrip("0").rstrip(".")


# ---- the word -----------------------------------------------------------------

class WholeLines:
    """Pillow's drawing core with its wide slanted lines on the same pixels on
    every computer. Pillow finds where a row meets a slanted edge in single
    precision, dy * slope + x0 in one expression, which a compiler rounds once
    on arm64 (a fused multiply-add) and twice on x86_64: an edge passing
    exactly between two pixels fell to one side on a Mac and to the other on
    GitHub's runners (the Z's diagonal in wordmark@2x.png, 2026-12-22). Here
    the same four corners' rows are found in whole numbers. All else is
    Pillow's own: a level or an upright line has no slope to round."""

    def __init__(self, core):
        self.core = core

    def __getattr__(self, name):
        return getattr(self.core, name)

    def draw_lines(self, xy, ink, width=0):
        flat = [v for p in xy for v in (p if isinstance(p, (tuple, list)) else (p,))]
        points = list(zip(flat[::2], flat[1::2]))
        for a, b in zip(points, points[1:]):
            (x0, y0), (x1, y1) = [(int(x), int(y)) for x, y in (a, b)]
            if width < 2 or x0 == x1 or y0 == y1:
                self.core.draw_lines([a, b], ink, width)
            else:
                for left, y, right in slanted_rows(x0, y0, x1, y1, width):
                    self.core.draw_rectangle((left, y, right, y), ink, 1)


def slanted_rows(x0, y0, x1, y1, width):
    """(left, y, right) for each row of a slanted line `width` wide, its
    corners where Pillow's ImagingDrawWideLine puts them; a pixel the edge
    leaves half out is out"""
    def near(v):
        return int(math.copysign(math.ceil(abs(v) - 0.5), v))
    dx, dy = x1 - x0, y1 - y0
    lo, hi = (r / math.hypot(dx, dy) for r in ((width - 1) // 2, width // 2))
    corners = [(x0 - near(lo * dy), y0 + near(hi * dx)), (x1 - near(lo * dy), y1 + near(hi * dx)),
               (x1 + near(hi * dy), y1 - near(lo * dx)), (x0 + near(hi * dy), y0 - near(lo * dx))]
    edges = [sorted(e, key=lambda c: c[1]) for e in zip(corners, corners[1:] + corners[:1]) if e[0][1] != e[1][1]]
    for y in range(min(c[1] for c in corners), max(c[1] for c in corners) + 1):
        # each edge's x on this row, a fraction n / m
        at = [(p[0] * (q[1] - p[1]) + (y - p[1]) * (q[0] - p[0]), q[1] - p[1])
              for p, q in edges if p[1] <= y <= q[1]]
        left = min((2 * n + m) // (2 * m) for n, m in at)
        right = max(-((m - 2 * n) // (2 * m)) for n, m in at)
        if left <= right:
            yield left, y, right


def draw_stroke(d, stroke, col, T, k, dx=0.0):
    w = Z.STROKE * k
    if stroke[0] == "l":
        P = [T(x + dx, y) for x, y in stroke[1]]
        d.line(P, fill=col + (255,), width=int(round(w)), joint="curve")
        ends = [P[0], P[-1]]
    else:
        _, cx, cy, rx, ry, a0, a1 = stroke
        x0, y0 = T(cx + dx - rx, cy - ry); x1, y1 = T(cx + dx + rx, cy + ry)
        d.arc([x0 - w / 2, y0 - w / 2, x1 + w / 2, y1 + w / 2], a0, a1,
              fill=col + (255,), width=int(round(w)))
        ends = [T(*Z.arc_point(cx + dx, cy, rx, ry, a)) for a in (a0, a1)]
    for x, y in ends:
        d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=col + (255,))


def draw_word(d, x0, base, k, on_dark=True):
    d.draw = WholeLines(d.draw)
    cols = Z.word_colors(on_dark)
    letters, _ = Z.word()
    for i, ch, dx, strokes in letters:
        for s in strokes:
            draw_stroke(d, s, cols[i], lambda x, y: (x0 + x * k, base + y * k), k, dx)


def svg_word(x0, base, k, on_dark=True):
    cols = Z.word_colors(on_dark)
    letters, _ = Z.word()
    out = []
    for i, ch, dx, strokes in letters:
        d = []
        for s in strokes:
            if s[0] == "l":
                d.append("M" + "L".join("%.2f %.2f" % (x0 + (x + dx) * k, base + y * k)
                                        for x, y in s[1]))
            else:
                _, cx, cy, rx, ry, a0, a1 = s
                sx, sy = Z.arc_point(cx + dx, cy, rx, ry, a0)
                if a1 - a0 >= 360:
                    # a full circle is two half arcs: one A command cannot close
                    mx, my = Z.arc_point(cx + dx, cy, rx, ry, a0 + 180)
                    d.append("M%.2f %.2fA%.2f %.2f 0 1 1 %.2f %.2fA%.2f %.2f 0 1 1 %.2f %.2f"
                             % (x0 + sx * k, base + sy * k, rx * k, ry * k,
                                x0 + mx * k, base + my * k, rx * k, ry * k,
                                x0 + sx * k, base + sy * k))
                else:
                    ex, ey = Z.arc_point(cx + dx, cy, rx, ry, a1)
                    d.append("M%.2f %.2fA%.2f %.2f 0 %d 1 %.2f %.2f"
                             % (x0 + sx * k, base + sy * k, rx * k, ry * k,
                                1 if a1 - a0 > 180 else 0, x0 + ex * k, base + ey * k))
        out.append('<path d="%s" fill="none" stroke="%s" stroke-width="%.2f" '
                   'stroke-linecap="round" stroke-linejoin="round"/>'
                   % ("".join(d), Z.hexf(cols[i]), Z.STROKE * k))
    return "".join(out)


def png_word(height, scale=1):
    """The word `height` pixels tall; `scale` draws it again that many times
    bigger, the size worked out at 1x, so 2x is twice 1x to the pixel."""
    _, ww = Z.word()
    pad = Z.STROKE
    k = height * SS / (Z.CAPH + 45 + 2 * pad)
    W = int(round((ww + 2 * pad) * k / SS))
    if scale != 1:
        W, height, k = whole(W * scale), whole(height * scale), k * scale
    im = Image.new("RGBA", (W * SS, height * SS), (0, 0, 0, 0))
    draw_word(ImageDraw.Draw(im), pad * k, (Z.CAPH + pad) * k, k)
    return im.resize((W, height), Image.LANCZOS)


def whole(v):
    """v as an int, when it is one: a scale that leaves a cell or a size
    between pixels is no size to draw at"""
    if v != int(v):
        raise ValueError("%s is not a whole number of pixels at this scale" % v)
    return int(v)


# ---- the lockup -----------------------------------------------------------------

def lockup_layout(n, cpx, pad=None):
    """The head at the left on n cells of cpx pixels, the word to its right,
    its cap height two fifths of the head's height, as the lockup always was.
    In pixels: the frame and its box, the head's corner, the word's origin
    and scale, and the whole size."""
    f = frame(n)
    box = union([f])
    hw, hh = box[2] * cpx, box[3] * cpx
    if pad is None:
        pad = round(hh / 14)
    kw = 0.42 * hh / Z.CAPH
    _, ww = Z.word()
    wx = pad + hw + 0.16 * hh
    base = pad + hh / 2 + Z.CAPH / 2 * kw
    W = wx + (ww + Z.STROKE) * kw + pad
    return f, box, (pad, pad), (wx, base, kw), (W, hh + 2 * pad)


def png_lockup(on_dark=True, n=README_N, cpx=README_CPX, width=LOCKUP_W, pad=None, scale=1):
    """The lockup laid out on n cells of cpx pixels, in the middle of a
    `width` wide box (the README's by default). `scale` draws that same
    layout again that many times bigger: the same cells, each cpx * scale
    pixels, and the word drawn again at its size, never a picture resized.
    It may be 1.5 where the cells, the margin and the box stay whole."""
    f, box, (hx, hy), (wx, base, kw), (W, H) = lockup_layout(n, cpx, pad)
    # in the middle of the size it is laid out at, whole pixels
    dx = (width - round(W)) // 2
    W = width
    if scale != 1:
        W, H, cpx = whole(W * scale), whole(H * scale), whole(cpx * scale)
        hx, hy, dx = whole(hx * scale), whole(hy * scale), whole(dx * scale)
        wx, base, kw = wx * scale, base * scale, kw * scale
    im = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    draw_word(ImageDraw.Draw(im), (wx + dx) * SS, base * SS, kw * SS, on_dark)
    im = im.resize((W, H), Image.LANCZOS)
    draw_cells(im, f, box, hx + dx, hy, cpx)
    return im


def svg_lockup(on_dark=True):
    """The lockup at its size in the web page and the installer, a cell
    MARK_CPX pixels and a pixel round it; the SVG's units are those pixels,
    so the page shows it at its viewBox's height and every cell is whole."""
    f, box, (hx, hy), (wx, base, kw), (W, H) = lockup_layout(MARK_N, MARK_CPX, pad=1)
    W = round(W)
    inner = svg_cells(f, box, hx, hy, MARK_CPX) + svg_word(wx, base, kw, on_dark)
    return svg_doc((0, 0, W, H), inner, "ZyperOS", cells=False)


def svg_doc(box, inner, label, cells=True):
    x0, y0, x1, y1 = box
    crisp = ' shape-rendering="crispEdges"' if cells else ""
    return ('<svg viewBox="%s %s %s %s" xmlns="http://www.w3.org/2000/svg"%s '
            'role="img" aria-label="%s">%s</svg>\n'
            % (num(x0), num(y0), num(x1 - x0), num(y1 - y0), crisp, label, inner))


# ---- the head alone -----------------------------------------------------------

def png_head(size, n):
    """The head on n cells, as big as whole pixels a cell fit in `size`,
    in the middle of a transparent square."""
    f = frame(n)
    box = union([f])
    cpx = size // max(box[2], box[3])
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw_cells(im, f, box, (size - box[2] * cpx) // 2, (size - box[3] * cpx) // 2, cpx)
    return im


def svg_icon(n):
    """The head in a square a cell wider than he is, a cell a unit: a
    favicon is drawn into a square whatever we say, so the box is chosen
    here, where the cells can stay whole."""
    f = frame(n)
    box = union([f])
    side = max(box[2], box[3]) + 2
    # He is turned a little, so his nose sits left of the middle of his
    # bounding box. The icons center on the nose instead, the one thing a
    # face is read by, moving him in whole cells (a half cell would blur).
    dx = min(int(round(side / 2 - nose_center(f))), side - box[2])
    return svg_doc((0, 0, side, side), svg_cells(f, box, dx, (side - box[3]) // 2),
                   "Zyper")


def nose_center(f):
    """The column of the middle of his nose, in cells from the frame's left
    edge. The nose is the third of the head's dark ink shapes from the top
    (the eyes come first, the mouth last)."""
    rows = f[2]
    seen, shapes = set(), []
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c != "ink" or (x, y) in seen:
                continue
            todo, cells = [(x, y)], []
            seen.add((x, y))
            while todo:
                a, b = todo.pop()
                cells.append((a, b))
                for p in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                    if (0 <= p[1] < len(rows) and 0 <= p[0] < len(rows[p[1]])
                            and p not in seen and rows[p[1]][p[0]] == "ink"):
                        seen.add(p)
                        todo.append(p)
            shapes.append(cells)
    assert len(shapes) == 4, "expected two eyes, a nose and a mouth"
    xs = [a for a, _ in shapes[2]]
    return (min(xs) + max(xs) + 1) / 2


# The PIN gate's poses, DESIGN.md 10: at rest, the eyes shut while the PIN is
# typed and for a blink, the other way with his tongue in at a wrong PIN (the
# rest tilt's mirror, less), and a hop's landing at the right one
WEB_POSES = (
    ("zyper.svg", {}),
    ("zyper-shut.svg", {"shut": True}),
    ("zyper-wrong.svg", {"tilt": -8.0, "tongue": 0.0}),
    ("zyper-land.svg", {"squash": Z.SQUASH}),
)


def web_box():
    """The box all the PIN gate's poses fit in, in cells: zyper*.svg's"""
    return union([frame(WEB_N, **pose) for _, pose in WEB_POSES])


def png_web_head(scale=1, **pose):
    """The PIN gate's head as a PNG, on zyper*.svg's box, so it lays over
    them: WEB_CPX pixels a cell, times `scale` (whole cells, never a
    picture resized)"""
    box = web_box()
    cpx = whole(WEB_CPX * scale)
    im = Image.new("RGBA", (box[2] * cpx, box[3] * cpx), (0, 0, 0, 0))
    draw_cells(im, frame(WEB_N, **pose), box, 0, 0, cpx)
    return im


def web_heads():
    frames = [(name, frame(WEB_N, **pose)) for name, pose in WEB_POSES]
    box = union([f for _, f in frames])
    return box, [(name, svg_doc((0, 0, box[2], box[3]), svg_cells(f, box), "Zyper"))
                 for name, f in frames]


def main():
    rd = os.path.join(ROOT, "design", "brand")
    web = os.path.join(ROOT, "res", "web")
    os.makedirs(rd, exist_ok=True)
    # Two lockups: GitHub picks one by the reader's color scheme through a
    # <picture> element in the README, since the word is white for a dark
    # ground and the cap's dark for a light one.
    png_lockup().save(os.path.join(rd, "lockup.png"), dpi=(144, 144))
    png_lockup(on_dark=False).save(os.path.join(rd, "lockup-light.png"), dpi=(144, 144))
    png_head(512, HEAD_N).save(os.path.join(rd, "zyper.png"), dpi=(144, 144))
    png_word(320).save(os.path.join(rd, "wordmark.png"), dpi=(144, 144))
    open(os.path.join(rd, "icon.svg"), "w").write(svg_icon(HEAD_N))
    print("  design/brand/lockup.png lockup-light.png zyper.png wordmark.png icon.svg")
    # Two lockups for Over The Hare as for the README: the page wears Beard
    # or Salt & Pepper as the browser asks, and picks the one for its ground.
    box, heads = web_heads()
    for name, doc in [("mark.svg", svg_lockup()), ("mark-light.svg", svg_lockup(False)),
                      ("icon.svg", svg_icon(ICON_N))] + heads:
        open(os.path.join(web, name), "w").write(doc)
    print("  res/web/mark.svg mark-light.svg icon.svg %s (%d x %d px)"
          % (" ".join(n for n, _ in heads), box[2] * WEB_CPX, box[3] * WEB_CPX))
    open(os.path.join(ROOT, "src", "zypermark.h"), "w").write(Z.c_header())
    print("  src/zypermark.h")


if __name__ == "__main__":
    main()
