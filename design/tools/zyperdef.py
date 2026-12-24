"""Zyper, the mark of ZyperOS, and the ZyperOS lettering: one definition.

Zyper was a miniature schnauzer. Drawn from his photo, what made him him: a
dark cap over the forehead and around the eyes, a white muzzle bridge that
runs down between the eyes into the beard, long white brows that droop
outward past the eyes, soft natural ears folded forward with a sliver of pink
showing, a short mid-grey coat, the head tilted the way he listened, and the
tongue out to one side. Flat shapes, put on a grid of square cells wherever
he is drawn (pixel art, the R36S video's look): he has to read at 16 px in a
browser tab and at 300 px on the boot screen.

The lettering is the system's own, not a font: seven letters as round-capped,
round-joined strokes on a cap height of 100, with the Z in the accent and the
rest in the beard's white. Nothing here is borrowed from ZyperOS's mark, and
the accent is new - lime, well clear of every card accent in
config/systems.cfg and of the launcher's cyan, which the menus keep.

This module is the source and imports nothing outside the standard library,
so tools/checkmark.py can run it on any machine:

  design/tools/genzyper.py  draws it into res/readme and res/web, and writes
                     src/zypermark.h (the shapes, since C cannot import this)
  design/tools/genboot.py   animates it into the boot splash
  tools/checkmark.py proves src/zypermark.h still matches

Design units: y DOWN, the head about its own origin, the word on a baseline
at y = 0 with the cap at -100, the x-height at -60 and descenders to +45.
"""
import math

BG     = (17, 19, 16)         # the ground, the launcher's own
INK    = BG                   # eyes, nose, the open mouth: knocked out
CAP    = (82, 86, 88)         # the dark cap, and the ears
COAT   = (150, 153, 152)      # the short grey coat
BEARD  = (228, 226, 216)      # brows, muzzle bridge, beard; and the word
PINK   = (222, 146, 158)      # the ear insides
TONGUE = (214, 118, 146)
OUT    = (43, 45, 44)         # the pixel head's outline, a cell round him
SHINE  = (245, 244, 238)      # the light in a big pixel eye
LIME   = (190, 242, 60)       # the accent: the Z
LIME_INK = (71, 107, 0)       # the Z on a light ground: DESIGN.md's accent-ink
                              # in Beard, 4.9:1 there, where lime is 1.03:1

TILT = 10.0                   # degrees, clockwise, the way he cocked his head
BROW_LIFT = 8.0               # the brow on the high side rises this much
TONGUE_Y0 = 54.0              # where the tongue leaves the mouth; it retracts
                              # toward this line in the shutdown animation


def _circ(cx, cy, r, n=28):
    return [(cx + r * math.cos(2 * math.pi * i / n),
             cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def _arc(cx, cy, rx, a0, a1, n=12, ry=None):
    ry = rx if ry is None else ry
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def _mirror(pts):
    return [(-x, y) for x, y in reversed(pts)]


def rotate(shapes, deg, about=(0.0, 0.0)):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    ax, ay = about
    return [(col, [((x - ax) * c - (y - ay) * s + ax,
                    (x - ax) * s + (y - ay) * c + ay) for x, y in p])
            for col, p in shapes]


def _swing(pts, deg, about):
    """Rotate points about a pivot: an ear about its fold."""
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    ax, ay = about
    return [((x - ax) * c - (y - ay) * s + ax, (x - ax) * s + (y - ay) * c + ay)
            for x, y in pts]


def head(tilt=TILT, tongue=1.0, brow_lift=None, ear_swing=0.0, blink=0.0,
         tongue_dx=0.0, mouth=0.0):
    """(color, points) for every shape, back to front. `tilt` in degrees;
    `tongue` 0..1 is how far it is out; the brow lift follows the tilt
    unless given. The last three are for animation and change nothing at
    their defaults: `ear_swing` lifts both ear tips outward by that many
    degrees about the fold (negative lets them hang closer), `blink` 0..1
    closes the eyes, flattening each to a tenth of its height at 1, and
    `tongue_dx` moves the tongue sideways in design units, and `mouth` 0..1
    shuts the mouth onto its top line, to a tenth of its depth at 1 (asleep,
    on the charging screen; the tongue goes in with it, `tongue` 0). The
    mouth shuts as the tongue goes in, too, so he never shows an empty one:
    the tongue all the way in is a mouth shut as asleep."""
    if brow_lift is None:
        brow_lift = BROW_LIFT * (tilt / TILT if TILT else 0.0)
    S = []
    # the head, coat grey, a little wider at the cheeks
    S.append((COAT, [(-78, -96), (78, -96), (92, -60), (92, 28), (-92, 28), (-92, -60)]))
    # the dark cap: the forehead down to the brow line, dipping between the eyes
    S.append((CAP, [(-78, -96), (78, -96), (92, -60), (92, -30), (60, -36), (28, -46),
                    (0, -40), (-28, -46), (-60, -36), (-92, -30), (-92, -60)]))
    # ears: natural, folded forward, hanging down the side of the head with
    # the tip pointing down and out; a sliver of pink where the fold opens
    ear = [(-50, -100), (-96, -104), (-118, -70), (-112, -10), (-92, -20), (-78, -60)]
    pink = [(-68, -96), (-94, -98), (-106, -70), (-98, -46), (-84, -72)]
    if ear_swing:
        ear = _swing(ear, ear_swing, (-50, -100))
        pink = _swing(pink, ear_swing, (-50, -100))
    S.append((CAP, ear)); S.append((CAP, _mirror(ear)))
    S.append((PINK, pink)); S.append((PINK, _mirror(pink)))
    # the white muzzle bridge, narrow, between the eyes, running into the beard
    S.append((BEARD, [(-9, -48), (9, -48), (18, -10), (-18, -10)]))
    # eyes, on the coat under the brows
    eye = _circ(-32, -22, 10)
    if blink:
        eye = [(x, -22 + (y + 22) * (1.0 - 0.9 * min(1.0, blink))) for x, y in eye]
    S.append((INK, eye)); S.append((INK, _mirror(eye)))
    # brows: two tufts rising from the bridge, drooping at the outer end past
    # the eye; the one on the high side of the tilt lifts
    brow = [(-10, -50), (-22, -62), (-54, -66), (-78, -56), (-90, -36), (-82, -34),
            (-66, -46), (-44, -46), (-20, -42)]
    S.append((BEARD, brow))
    S.append((BEARD, [(-x, y - brow_lift) for x, y in reversed(brow)]))
    # the beard: wide, soft, hanging well below the chin
    br = [(0, -12), (30, -12), (66, 6), (90, 40), (90, 76), (76, 108), (54, 122),
          (38, 112), (20, 130), (0, 122)]
    S.append((BEARD, br + [(-x, y) for x, y in reversed(br[1:-1])]))
    # the open mouth, and the nose
    mo = [(-40, 44), (40, 44)] + _arc(0, 44, 40, 0, 180, 14, ry=MOUTH_DEPTH)[1:-1]
    shut = max(min(1.0, mouth), 1.0 - tongue)
    if shut > 0:
        mo = [(x, MOUTH_Y + (y - MOUTH_Y) * (1.0 - MOUTH_SHUT * shut)) for x, y in mo]
    S.append((INK, mo))
    S.append((INK, [(-24, -14), (24, -14), (26, 0), (14, 14), (-14, 14), (-26, 0)]))
    # the tongue, last, hanging out to his left; scaled toward TONGUE_Y0 so
    # it can be drawn going back in
    tx = 12 + tongue_dx
    tongue_pts = [(tx - 16, TONGUE_Y0), (tx + 16, TONGUE_Y0)] + _arc(tx, 94, 16, 0, 180, 10)
    S.append((TONGUE, [(x, TONGUE_Y0 + (y - TONGUE_Y0) * tongue) for x, y in tongue_pts]))
    return rotate(S, tilt) if tilt else S


def bbox(shapes):
    xs = [x for _, p in shapes for x, _ in p]
    ys = [y for _, p in shapes for _, y in p]
    return min(xs), min(ys), max(xs), max(ys)


# ---- the lettering ----------------------------------------------------------
#
# A letter is an advance and a list of strokes. A stroke is ("l", points), a
# polyline with round joins and round caps, or ("a", cx, cy, rx, ry, a0, a1),
# an elliptical arc from angle a0 to a1 clockwise on screen (PIL's and SVG's
# sense, y down), with round caps. Every stroke is STROKE wide.

STROKE = 19.0
GAP = 24.0
CAPH = 100.0

LETTERS = {
    "Z": (78, [("l", [(0, -100), (78, -100), (0, 0), (78, 0)])]),
    "y": (64, [("l", [(0, -60), (32, 0)]),
               ("l", [(64, -60), (8, 45)])]),
    "p": (58, [("l", [(0, -60), (0, 45)]),
               ("l", [(0, -60), (28, -60)]),
               ("l", [(0, 0), (28, 0)]),
               ("a", 28, -30, 30, 30, -90, 90)]),
    "e": (60, [("l", [(2, -30), (58, -30)]),
               ("a", 30, -30, 30, 30, 40, 360)]),
    "r": (50, [("l", [(0, -60), (0, 0)]),
               ("a", 28, -32, 28, 28, 180, 335)]),
    "O": (92, [("a", 46, -50, 46, 50, 0, 360)]),
    "S": (68, [("a", 34, -75, 32, 25, 90, 335),
               ("a", 34, -25, 32, 25, -90, 155)]),
}

WORD = "ZyperOS"


def word(text=WORD):
    """[(index, char, x_offset, strokes)] and the total width."""
    out, x = [], 0.0
    for i, ch in enumerate(text):
        adv, strokes = LETTERS[ch]
        out.append((i, ch, x, strokes))
        x += adv + (GAP if i < len(text) - 1 else 0)
    return out, x


def word_colors(on_dark=True):
    """On a dark ground the Z in lime and the rest in the beard's white; on a
    light one the Z in accent-ink, lime's dark green, and the rest in the
    cap's dark, since lime itself all but vanishes on a light ground."""
    if on_dark:
        return [LIME if ch == "Z" else BEARD for ch in WORD]
    return [LIME_INK if ch == "Z" else CAP for ch in WORD]


def arc_point(cx, cy, rx, ry, a):
    return (cx + rx * math.cos(math.radians(a)), cy + ry * math.sin(math.radians(a)))


# ---- the shapes, for C ---------------------------------------------------------
#
# src/zyperhead.c makes the pixel head in C, from head()'s shapes, posed as
# head() poses them; C cannot import this, so design/tools/genzyper.py writes them
# into src/zypermark.h, and tools/checkmark.py regenerates it to prove it is
# current. What moves with a pose is written as head() moves it: one ear, one
# pink and one brow, the other the mirror; the tongue as offsets from where it
# hangs, `tx`; the mouth open. The eyes are stamped on the cells, so only their
# middles are needed.

MOUTH_Y = 44.0                 # the mouth's top line, which it shuts onto
MOUTH_SHUT = 0.9
MOUTH_DEPTH = 34.0             # the open mouth, below its top line
EAR_FOLD = (-50.0, -100.0)
EYE = (32.0, -22.0)            # the right eye's middle; the left's is its mirror


def _c_pts(name, pts):
    return ("static const zs_pt %s[] = {\n" % name
            + "".join("\t{ %r, %r },\n" % (float(x), float(y)) for x, y in pts) + "};")


def c_header():
    """src/zypermark.h: head()'s shapes untilted with the tongue out, the ears
    still and the mouth open, and the numbers that pose them."""
    S = head(tilt=0.0, tongue=1.0, brow_lift=0.0)
    names = ["coat", "cap", "ear", None, "pink", None, "bridge", None, None,
             "brow", None, "beard", "mouth", "nose", None]
    tongue = [(-16.0, TONGUE_Y0), (16.0, TONGUE_Y0)] + [
        (16 * math.cos(math.radians(0 + (180 - 0) * i / 10)),
         94 + 16 * math.sin(math.radians(0 + (180 - 0) * i / 10))) for i in range(11)]
    o = ["/* Zyper's head, the shapes his pixel head is made of. Generated by",
         " * design/tools/genzyper.py from design/tools/zyperdef.py, which is the definition: edit",
         " * that and rerun it. tools/checkmark.py fails when this file and the",
         " * definition disagree, and tools/zyperhead-check.c when src/zyperhead.c's",
         " * cells and the definition's do.",
         " *",
         " * ZYPER_H and ZYPER_W are his resting extent, tilted ZYPER_TILT_DEG, which",
         " * a caller sizes and places him by, and (ZYPER_CX, ZYPER_CY) its middle,",
         " * in design units about the head's origin. The shapes, for",
         " * src/zyperhead.c alone (ZYPER_SHAPES), are untilted with the tongue out,",
         " * the ears still and the mouth open, posed there as head() poses them: an",
         " * ear, a pink and a brow, each other one their mirror, and the tongue as",
         " * offsets from where it hangs. */",
         "#define ZYPER_TILT_DEG %.1ff" % TILT,
         "#define ZYPER_H %.1ff" % ZH,
         "#define ZYPER_W %.1ff" % ZW,
         "#define ZYPER_CX %.3ff" % ZCX,
         "#define ZYPER_CY %.3ff" % ZCY,
         "/* The grid's frame: his resting extent and 6 units round it, to a tenth */",
         "#define ZYPER_VX (%.1ff)" % VX,
         "#define ZYPER_VY (%.1ff)" % VY,
         "#define ZYPER_VW %.1ff" % VW,
         "",
         "#ifdef ZYPER_SHAPES",
         ] + ["#define ZS_%s (%r)" % (k, float(v)) for k, v in (
             ("VX", VX), ("VY", VY), ("VW", VW), ("ZCX", ZCX), ("ZCY", ZCY), ("ZH", ZH),
             ("TILT", TILT), ("BROW_LIFT", BROW_LIFT), ("TONGUE_Y0", TONGUE_Y0),
             ("TONGUE_X", 12.0), ("MOUTH_Y", MOUTH_Y), ("MOUTH_SHUT", MOUTH_SHUT),
             ("EAR_FOLD_X", EAR_FOLD[0]), ("EAR_FOLD_Y", EAR_FOLD[1]),
             ("EYE_X", EYE[0]), ("EYE_Y", EYE[1]), ("SQUASH", SQUASH))] + [
         "/* Where the tongue hangs, ZS_TONGUE_X, is head()'s; and its mouth, as",
         " * thick as ZS_MOUTH_DEPTH below its top line when open */",
         "#define ZS_MOUTH_DEPTH (%r)" % 34.0,
         "/* The cells' colors, 0xRRGGBB, in src/zyper.h's order */",
         "#define ZS_RGB { 0, " + ", ".join("0x%02X%02X%02X" % PIXEL_RGB[k] for k in PIXEL) + " }",
         "",
         "typedef struct { double x, y; } zs_pt;"]
    for name, (_, pts) in zip(names, S):
        if name:
            o.append(_c_pts("zs_" + name, pts))
    o.append(_c_pts("zs_tongue", tongue))
    o.append("#endif")
    return "\n".join(o) + "\n"


def hexf(rgb):
    return "#%02X%02X%02X" % rgb


# ---- the pixel head -----------------------------------------------------------
#
# Zyper as ZyperOS draws him: these shapes put on a grid of square cells, the
# R36S video's method, every pose of him made the same way at any size. The
# launcher does it in C (src/zyperhead.c), the tools here; tools/zyperhead-
# check.c holds the two to the same cells.
#
# The grid is VW wide over the video's frame, his resting extent and 6 units
# round it, to a tenth: n cells across it, a cell u = VW / n units. A cell is
# looked at in 4 x 4 points: under 7 of the 16 in a shape it is empty, else it
# is the color most of them are in (the first seen of two as many); the ink
# from 4 points, so a thin dark line stays, the tongue from 5. The eyes are not
# sampled: each is stamped, 2 cells wide and 3 tall with a light cell at its
# top left from n 30, 2 x 2 under it, where the sampled eye is, a little out
# and up, and moved off the nose or the mouth when it would touch one along a
# side. A shut eye is a dash of 3 cells, its outer end a cell up (2 cells under
# n 30). A mouth thinner than a cell, shut or nearly, is not sampled either: its
# lower edge is drawn corner to corner as a joined line of cells. Then a cell
# of OUT round him on the four sides.
#
# His pose on the grid: `tilt` degrees, `tongue` 0 to 1 out, `tdx` the tongue
# sideways in units, `ears` degrees, `mouth` 0 to 1 shut (asleep), `squash` his
# height about his chin (the width going the other way), `shut` the eyes,
# `pant` the tongue a cell lower, `outline` the cell round him.

VX, VY, VW = -114.6, -125.1, 248.9
# His resting extent (ZYPER_H, ZYPER_W, its middle ZYPER_CX, ZYPER_CY), as the
# launcher has always sized and placed him by: to a tenth and a thousandth
_X0, _Y0, _X1, _Y1 = bbox(head())
ZH, ZW = round(_Y1 - _Y0, 1), round(_X1 - _X0, 1)
ZCX, ZCY = round((_X0 + _X1) / 2, 3), round((_Y0 + _Y1) / 2, 3)
CHIN = ZCY + ZH / 2
SQUASH = 0.94                  # the one squashed frame, a hop's landing

# The cells' colors, by name and in src/zyper.h's order (0 is no cell)
PIXEL = ("coat", "cap", "pink", "beard", "ink", "tongue", "out", "shine")
PIXEL_RGB = {"coat": COAT, "cap": CAP, "pink": PINK, "beard": BEARD, "ink": INK,
             "tongue": TONGUE, "out": OUT, "shine": SHINE}
# head()'s shapes, by color name; and which are the eyes, the mouth, the tongue
KINDS = ("coat", "cap", "cap", "cap", "pink", "pink", "beard", "ink", "ink",
         "beard", "beard", "beard", "ink", "ink", "tongue")
S_EYES, S_MOUTH, S_TONGUE = (7, 8), 12, 14


def jround(v):
    """Half up, as the launcher and the lab round a place on the grid."""
    return math.floor(v + 0.5)


def grid(h, sc):
    """The grid for a head `h` units tall (the launcher's 1024 x 768 units) on
    a panel of `sc` pixels a unit: n, and a cell's pixels. A cell is 2, 3 or 4
    of the GKD Pixel 2's pixels (0.625 a unit) by size, up to 80 units, up to
    160, past that; on another panel as many of its own as are nearest that
    size."""
    cref = 2 if h <= 80 else 3 if h <= 160 else 4
    n = max(10, jround(VW * h * 0.625 / (ZH * cref)))
    return n, max(1, jround(cref / 0.625 * sc))


def _crossings(p, y):
    """Where the edges of `p` cross the line at `y`: a point on it is inside
    when an odd number of these are past it (the even-odd rule)."""
    out = []
    j = len(p) - 1
    for i in range(len(p)):
        xi, yi = p[i]
        xj, yj = p[j]
        if (yi > y) != (yj > y):
            out.append((xj - xi) * (y - yi) / (yj - yi) + xi)
        j = i
    return out


def cells(n, tilt=TILT, tongue=1.0, tdx=0.0, ears=0.0, mouth=0.0, squash=1.0,
          shut=False, pant=False, outline=False):
    """His head on n cells across VW: (i0, j0, rows), the cell box's corner
    in cells from VX, VY and its rows of color names (None for no cell)."""
    u = VW / n
    sq = squash
    wide = 1 / math.sqrt(sq) if sq != 1 else 1

    def xf(x, y):
        return ZCX + (x - ZCX) * wide, CHIN + (y - CHIN) * sq

    S = [[KINDS[i], i, p] for i, (_, p) in enumerate(
        head(tilt=tilt, tongue=tongue, ear_swing=ears, tongue_dx=tdx, mouth=mouth))]
    if pant:
        S[S_TONGUE][2] = [(x, y + u) for x, y in S[S_TONGUE][2]]
    if tongue == 0:
        S = [s for s in S if s[1] != S_TONGUE]
    T = []
    for k, i, p in S:
        if i in S_EYES:
            continue
        if sq != 1:
            p = [xf(x, y) for x, y in p]
        xs = [x for x, _ in p]
        ys = [y for _, y in p]
        T.append((k, i, p, min(xs), min(ys), max(xs), max(ys)))
    shutby = max(min(1, mouth), 1 - tongue)
    mline = None
    if MOUTH_DEPTH * (1 - MOUTH_SHUT * shutby) * sq < u:
        mline = next(t[2] for t in T if t[1] == S_MOUTH)
        T = [t for t in T if t[1] != S_MOUTH]
    X0 = min(t[3] for t in T); Y0 = min(t[4] for t in T)
    X1 = max(t[5] for t in T); Y1 = max(t[6] for t in T)
    i0 = math.floor((X0 - VX) / u) - 1
    i1 = math.ceil((X1 - VX) / u) + 1
    j0 = math.floor((Y0 - VY) / u) - 1
    j1 = math.ceil((Y1 - VY) / u) + 1
    w, h = i1 - i0, j1 - j0
    xs = [[VX + (i0 + px + (sx + .5) / 4) * u for sx in range(4)] for px in range(w)]
    g = []
    for py in range(h):
        top = [[None] * 4 for _ in range(w)]
        rows = []
        for sy in range(4):
            y = VY + (j0 + py + (sy + .5) / 4) * u
            row = [None] * (4 * w)
            for k, _, p, x0, y0, x1, y1 in T:
                if not (y0 <= y <= y1):
                    continue
                cr = _crossings(p, y)
                for px in range(w):
                    for sx in range(4):
                        x = xs[px][sx]
                        if x0 <= x <= x1 and sum(1 for c in cr if x < c) % 2:
                            row[4 * px + sx] = k
            rows.append(row)
        out = []
        for px in range(w):
            cnt = {}
            cov = 0
            for sy in range(4):
                for sx in range(4):
                    k = rows[sy][4 * px + sx]
                    if k:
                        cnt[k] = cnt.get(k, 0) + 1
                        cov += 1
            col = None
            if cov >= 7:
                bn = -1
                for k, v in cnt.items():
                    if v > bn:
                        bn, col = v, k
                if cnt.get("ink", 0) >= 4:
                    col = "ink"
                elif cnt.get("tongue", 0) >= 5:
                    col = "tongue"
            out.append(col)
        g.append(out)

    def at(x, y):
        return 0 <= y < h and 0 <= x < w

    if mline:
        path = [(math.floor((x - VX) / u - i0), math.floor((y - VY) / u - j0))
                for x, y in mline[1:] + mline[:1]]
        for (x, y), (x1, y1) in zip(path, path[1:]):
            dx, dy = abs(x1 - x), -abs(y1 - y)
            stx, sty = (1 if x < x1 else -1), (1 if y < y1 else -1)
            e = dx + dy
            while True:
                if at(x, y) and g[y][x] and g[y][x] != "tongue":
                    g[y][x] = "ink"
                if x == x1 and y == y1:
                    break
                e2 = 2 * e
                if e2 >= dy:
                    e += dy
                    x += stx
                if e2 <= dx:
                    e += dx
                    y += sty

    def put(x, y, c):
        if at(x, y) and g[y][x]:
            g[y][x] = c

    big = n >= 30
    c, s = math.cos(math.radians(tilt)), math.sin(math.radians(tilt))
    for ex0, ey0, side in ((-32, -22, -1), (32, -22, 1)):
        ex, ey = ex0 * c - ey0 * s, ex0 * s + ey0 * c
        if sq != 1:
            ex, ey = xf(ex, ey)
        cx = (ex - VX) / u - i0 + side * .7
        cy = (ey - VY) / u - j0 - .6
        if shut:
            y = jround(cy)
            x0 = jround(cx - (1.5 if big else 1))
            for x in range(x0, x0 + (3 if big else 2)):
                put(x, y, "ink")
            if big:
                put(x0 + (0 if side < 0 else 2), y - 1, "ink")
            continue
        x0, y0 = jround(cx - 1), jround(cy - (1.5 if big else 1))
        eh = 3 if big else 2

        def clean(ax, ay):
            for y in range(ay - 1, ay + eh + 1):
                for x in range(ax - 1, ax + 3):
                    in_eye = ay <= y < ay + eh and ax <= x < ax + 2
                    corner = y in (ay - 1, ay + eh) and x in (ax - 1, ax + 2)
                    if in_eye and not (at(x, y) and g[y][x]):
                        return False
                    if not in_eye and not corner and at(x, y) and g[y][x] == "ink":
                        return False
            return True

        for dx, dy in ((0, 0), (side, 0), (0, -1), (side, -1), (0, 1), (side, 1)):
            if clean(x0 + dx, y0 + dy):
                x0 += dx
                y0 += dy
                break
        for y in range(y0, y0 + eh):
            for x in range(x0, x0 + 2):
                put(x, y, "ink")

        def light(x, y):
            return at(x, y) and g[y][x] in ("beard", "shine")

        if big and not light(x0, y0 - 1) and not light(x0 - 1, y0):
            put(x0, y0, "shine")
    if outline:
        _outline(g, w, h)
    return i0, j0, g


def _outline(g, w, h):
    def on(x, y):
        return 0 <= y < h and 0 <= x < w and g[y][x] and g[y][x] != "out"

    for y in range(h):
        for x in range(w):
            if not g[y][x] and (on(x - 1, y) or on(x + 1, y) or on(x, y - 1) or on(x, y + 1)):
                g[y][x] = "out"


def check_frames():
    """The frames tools/zyperhead-check.c makes in C and holds to these: every
    size class and both eye sizes, tilts both ways, the tongue in, going and
    out, and each of the rest of a pose alone and together."""
    extras = ({}, {"shut": True}, {"pant": True}, {"squash": True}, {"asleep": True},
              {"ears": -8}, {"tdx": 4}, {"ears": 7, "tdx": -3},
              {"squash": True, "pant": True}, {"shut": True, "asleep": True})
    k = 0
    for n in (10, 12, 16, 20, 24, 26, 29, 30, 31, 36, 40, 47, 52, 64, 80):
        for tilt in (-18, -8, 0, 10, 18):
            for tongue in (0, 4, 7, 8):
                o = dict(tilt=tilt, tongue=tongue, tdx=0, ears=0, asleep=False, squash=False,
                         shut=False, pant=False, outline=k % 2 == 0)
                o.update(extras[k % len(extras)])
                k += 1
                yield n, o


def check_text():
    """check_frames() as lines: the pose, then the box and its cells, a digit
    a cell in src/zyper.h's colors, rows split by '/'."""
    code = {None: "0"}
    code.update({k: str(i + 1) for i, k in enumerate(PIXEL)})
    out = []
    for n, o in check_frames():
        i0, j0, g = cells(n, tilt=o["tilt"], tongue=o["tongue"] / 8, tdx=o["tdx"], ears=o["ears"],
                          mouth=1.0 if o["asleep"] else 0.0, squash=SQUASH if o["squash"] else 1.0,
                          shut=o["shut"], pant=o["pant"], outline=o["outline"])
        out.append("%d %d %d %d %d %d %d %d %d %d %d %d %d %d %s" % (
            n, o["tilt"], o["tongue"], o["tdx"], o["ears"], o["asleep"], o["squash"], o["shut"],
            o["pant"], o["outline"], i0, j0, len(g[0]), len(g),
            "/".join("".join(code[c] for c in r) for r in g)))
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    import sys
    if sys.argv[1:] == ["cells"]:
        sys.stdout.write(check_text())
    else:
        sys.exit("usage: zyperdef.py cells   (the frames tools/zyperhead-check.c holds C to)")
