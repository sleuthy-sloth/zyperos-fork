#!/usr/bin/env python3
"""Shurastey, the golden retriever who plays with Zyper: his definition.

Zyper's friend in zyperos.com's Player 2 demo (design/tools/genfetch.py), from
his side, as pixel art on cells: flat shapes in a few colors and one cell of
outline round him, the way src/zyperbody.c draws Zyper, so the two stand in
one picture as one hand's work. A golden retriever's shape, learned from
photographs of the breed and of him: a deep chest, a broad head with a long
muzzle, ears that hang, a plumed tail, and lighter feathering under his
belly, on his chest, behind his legs and under his tail. Nothing here is
taken from a photograph.

He faces right on COLS x ROWS cells, his middle between columns COLS/2 - 1
and COLS/2, the ground under row ROWS - 2: Zyper's frame, a little larger,
since he is the larger dog. A cell takes a shape's color when two of its
four quarter points are in it, as Zyper's cells do.

    pose(...)                 his cells in one pose: rows of color names
    FRAMES                    the poses a game needs, by name (frames())
    design/tools/shurasteydef.py --sheet OUT.png [--cape]
                              every frame on one sheet (needs Pillow)

The colors are named here, COLORS. `cape` and `capein` have none: the cape is
the color whoever draws him gives it, as Zyper's is.
"""
import math
import sys

COLS, ROWS = 76, 54
GROUND = ROWS - 2            # the row his paws stand over
# His coat, a deep red gold as in his photographs, its shade (the far legs,
# his ears), and the lighter feathering; ink, tongue and outline are Zyper's own (design/tools/zyperdef.py)
COLORS = {
    "gold": (210, 142, 62),
    "gold2": (168, 102, 42),
    "cream": (238, 194, 124),
}
ZYPER = ("ink", "tongue", "out", "shine")   # names taken from Zyper's colors
# His car, the white Fusca he travelled in: its body and shade, its glass, its
# metal, its roof tent, its lights, and its stickers (the paw is ZyperOS's lime)
CAR = {
    "car": (242, 240, 232),
    "car2": (198, 203, 208),
    "glass": (74, 98, 124),
    "glass2": (150, 186, 214),
    "chrome": (150, 153, 152),
    "tent": (44, 47, 50),
    "tent2": (84, 89, 94),
    "turn": (240, 150, 50),
    "lamp": (255, 226, 122),
    "tail": (214, 78, 70),
    "flag": (46, 158, 84),
    "flag2": (255, 214, 66),
    "badge": (52, 112, 200),
    "paw": (190, 242, 60),
    "paw2": (127, 168, 39),
}
CAR_COLS, CAR_ROWS = 104, 52
UPPER, LOWER = 7.0, 7.0      # a leg's two parts, cells
STAND = UPPER + LOWER        # his shoulder and hip over the ground, standing


# ---- shapes: polygons in cells, x to his front, y up from the ground ------------

def ellipse(cx, cy, rx, ry, n=22):
    return [(cx + rx * math.cos(2 * math.pi * i / n), cy + ry * math.sin(2 * math.pi * i / n)) for i in range(n)]


def capsule(a, b, r, n=8):
    """A thick line from a to b with round ends"""
    ang = math.atan2(b[1] - a[1], b[0] - a[0])
    pts = [(b[0] + r * math.cos(ang - math.pi / 2 + math.pi * i / n), b[1] + r * math.sin(ang - math.pi / 2 + math.pi * i / n)) for i in range(n + 1)]
    pts += [(a[0] + r * math.cos(ang + math.pi / 2 + math.pi * i / n), a[1] + r * math.sin(ang + math.pi / 2 + math.pi * i / n)) for i in range(n + 1)]
    return pts


def turn(pts, about, angle):
    c, s = math.cos(angle), math.sin(angle)
    return [(about[0] + (x - about[0]) * c - (y - about[1]) * s, about[1] + (x - about[0]) * s + (y - about[1]) * c) for x, y in pts]


def inside(poly, x, y):
    hit = False
    j = len(poly) - 1
    for i in range(len(poly)):
        (xi, yi), (xj, yj) = poly[i], poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            hit = not hit
        j = i
    return hit


def leg(top, upper, lower):
    """A leg from `top`: each part's angle from straight down, + toward his
    front. Gives the knee and the paw."""
    knee = (top[0] + UPPER * math.sin(upper), top[1] - UPPER * math.cos(upper))
    paw = (knee[0] + LOWER * math.sin(lower), knee[1] - LOWER * math.cos(lower))
    return knee, paw


# ---- a pose ------------------------------------------------------------------------

def pose(fore=(0.05, 0.05), fore_low=None, hind=(-0.08, -0.08), hind_low=None, lift=None,
         pitch=0.0, rock=0.0, head=0.0, mouth=0.0, tail=0.5, ear=0.0, shut=False,
         sit=False, lie=False, down=False, bow=False, squash=1.0, cape=0.0, cape_fly=0.0, ripple=0.0, breath=0.0):
    """His cells. fore and hind: the near and the far leg's upper angle;
    *_low the lower parts' (the same when not given). lift: his body's height
    over standing (found so that his lowest paw is on the ground when not
    given). pitch: his body, + his front up; rock: all of him, + his nose
    up; head: + up; mouth: 0 shut to 1 wide, his tongue out past 0.3; tail:
    0 down, 0.5 level behind him, 1 up; ear: 0 hanging to 1 blown back.
    sit, lie (down: his head on his paws), bow: the play bow. cape 0 to 1,
    cape_fly hanging 0 to streaming 1, ripple its phase."""
    fore_low = fore_low or fore
    hind_low = hind_low or hind
    shapes = []                     # (color, polygon), painted in this order
    add = lambda color, poly: shapes.append((color, poly))

    hip_y = sh_y = STAND
    hip_x, sh_x = -10.0, 8.0
    if sit:
        hip_y, hip_x, sh_y, sh_x = 6.5, -7.0, 18.0, 4.5
    if lie:
        hip_y = sh_y = 6.0
    if bow:
        sh_y, sh_x = 6.5, 9.0
    hip, sh = (hip_x, hip_y), (sh_x, sh_y)

    legs = []                       # (far?, top, knee, paw)
    if not lie:
        if not bow:
            for far, a, b in ((True, fore[1], fore_low[1]), (False, fore[0], fore_low[0])):
                legs.append(("fore", far, sh, *leg(sh, a, b)))
        if not sit:
            for far, a, b in ((True, hind[1], hind_low[1]), (False, hind[0], hind_low[0])):
                legs.append(("hind", far, hip, *leg(hip, a, b)))
    if lift is None:
        low = min([p[4][1] for p in legs] + ([STAND] if not legs else []))
        lift = -low + 1.3 if legs and not (sit or bow) else 0.0
    up = lambda p: (p[0], p[1] + lift)
    hip, sh = up(hip), up(sh)
    back = (hip[0], hip[1] + 6.0)
    wither = (sh[0], sh[1] + 5.5)

    # His tail: a plume from his rump, cream under it
    rump = (hip[0] - 5.5, hip[1] + 8.0)
    ang = math.radians(215 - tail * 95)
    tip = (rump[0] + 14 * math.cos(ang), rump[1] + 14 * math.sin(ang))
    mid = ((rump[0] + tip[0]) / 2, (rump[1] + tip[1]) / 2)
    under = (math.cos(ang - math.pi / 2), math.sin(ang - math.pi / 2))
    if under[1] > 0:
        under = (-under[0], -under[1])
    add("cream", [rump, (mid[0] + under[0] * 5.2, mid[1] + under[1] * 5.2), (tip[0] + under[0] * 2.4, tip[1] + under[1] * 2.4), tip])
    add("gold", capsule(rump, tip, 2.1))

    # The far legs, darker
    for kind, far, top, knee, paw in legs:
        if far:
            add("gold2", capsule(up(top) if False else (top[0], top[1] + lift), up(knee), 2.7))
            add("gold2", capsule(up(knee), up(paw), 2.1))
            add("gold2", ellipse(paw[0] + 1.0, paw[1] + lift + 0.2, 2.7, 1.5))
    if sit:
        add("gold2", capsule((sh[0] + 1.0, sh[1] - 2.0), (sh[0] + 2.0, 1.6), 2.2))
        add("gold2", ellipse(sh[0] + 3.0, 1.7, 2.6, 1.5))
    # His body: hips to shoulders, and the deep chest
    add("gold", capsule(back, wither, 7.0 + breath * 0.5))
    add("gold", ellipse(sh[0] + 0.5, sh[1] + 3.2, 7.6, 8.6))
    add("gold", ellipse(hip[0] + 0.5, hip[1] + 4.5, 7.4, 7.6))
    # Feathering: under his belly and on his chest
    if bow:
        # In the bow his belly slopes from his hips down to his chest: the
        # feathers lie along it, inside him
        add("cream", [(hip[0] + 3, hip[1] - 0.6), (sh[0] - 3, sh[1] - 0.2), (sh[0] - 4, sh[1] - 2.6), (hip[0] + 4, hip[1] - 2.8)])
    else:
        belly = min(hip[1], sh[1]) - 1.6
        add("cream", [(hip[0] + 3, belly + 1.8), (sh[0] - 2, belly + 1.8 + (sh[1] - hip[1]) * 0.6), (sh[0] - 3, belly - 0.4 + (sh[1] - hip[1]) * 0.6), (hip[0] + 5, belly - 0.4)])
    add("cream", ellipse(sh[0] + 5.6, sh[1] + 1.5, 2.6, 5.4))
    if sit or lie:
        # His hind leg folded under him, its paw to his front
        add("gold", ellipse(hip[0] + (2.5 if sit else 3.5), hip[1] - 0.5, 6.2 if sit else 6.6, 5.6))
        add("gold", capsule((hip[0] + 4, 1.9), (hip[0] + (8.0 if sit else 10.5), 1.9), 1.9))
    if lie or bow:
        # His fore legs along the ground
        add("gold", capsule((sh[0] + 1.5, sh[1] - 3.2), (sh[0] + 13.5, 1.9), 2.1))
    # The near legs, with their feathers behind
    for kind, far, top, knee, paw in legs:
        if not far:
            t, k, p = (top[0], top[1] + lift), up(knee), up(paw)
            add("cream", [(t[0] - 2.6, t[1] - 0.5), (k[0] - 3.9, k[1] + 0.6), (k[0] - 1.5, k[1] - 0.8)])
            add("gold", capsule(t, k, 2.8))
            add("gold", capsule(k, p, 2.2))
            add("gold", ellipse(p[0] + 1.0, p[1] + 0.2, 2.8, 1.6))
    if sit:
        add("gold", capsule((sh[0] + 3.5, sh[1] - 2.0), (sh[0] + 5.0, 1.6), 2.3))
        add("gold", ellipse(sh[0] + 6.0, 1.8, 2.8, 1.6))

    # His cape, from his shoulders: over his back, or streaming behind him
    if cape > 0:
        neck0 = (wither[0] + 1.5, wither[1] + 5.6)
        if cape_fly > 0.5:
            pts_top, pts_low = [], []
            for i in range(11):
                u = i / 10
                x = neck0[0] - u * 31 * cape
                wave = math.sin(ripple * 2 * math.pi - u * 5.5) * 1.9 * u
                pts_top.append((x, neck0[1] + 0.8 + u * 4.5 + wave))
                pts_low.append((x, neck0[1] - 3.6 + u * 1.0 + wave))
            add("capein", pts_top + pts_low[::-1])
            add("cape", pts_top + [(x, y + 2.2) for x, y in pts_low[::-1]])
        else:
            sway = cape_fly * 3
            hang = [(neck0[0] + 0.5, neck0[1] + 0.5), (wither[0] - 5, wither[1] + 7.3), (back[0] - 2 - sway, back[1] + 7.4),
                    (back[0] - 7.5 - sway * 1.5, back[1] + 2.0 * cape), (back[0] - 6 - sway, back[1] - 2.5 * cape),
                    (back[0] + 1, back[1] + 3.2), (wither[0] - 2, wither[1] + 2.6), (neck0[0] + 1.5, neck0[1] - 3.6)]
            add("cape", hang)
            add("capein", [hang[3], hang[4], hang[5], (back[0] + 0.5, back[1] + 4.6), (back[0] - 5 - sway, back[1] + 0.2)])

    # His neck and head, turned about his shoulders
    base = (wither[0] + 1.0, wither[1] + 3.0)
    hc = (sh[0] + 9.5, sh[1] + 17.5)
    if down:
        hc = (sh[0] + 8.0, 6.4)
    head_shapes = []
    hadd = lambda color, poly: head_shapes.append((color, poly))
    hadd("gold", capsule(base, (hc[0] - 2.5, hc[1] - 2.0), 5.2))
    hadd("cream", ellipse(base[0] + 4.3, base[1] + 0.5, 2.4, 4.2))
    hadd("gold", ellipse(hc[0], hc[1], 6.9, 6.3))
    # His jaw, open by `mouth`, and his tongue
    hadd("gold2", turn(capsule((hc[0] + 3.5, hc[1] - 4.3), (hc[0] + 9.4, hc[1] - 4.6), 1.5), (hc[0] + 3.5, hc[1] - 4.0), -mouth * 0.5))
    if mouth > 0.3 and not shut:
        hadd("tongue", turn(ellipse(hc[0] + 8.2, hc[1] - 5.6 - mouth * 1.2, 1.7, 2.2 + mouth), (hc[0] + 3.5, hc[1] - 4.0), -mouth * 0.25))
    hadd("gold", capsule((hc[0] + 4.0, hc[1] - 1.2), (hc[0] + 10.2, hc[1] - 1.6), 3.0))
    hadd("cream", capsule((hc[0] + 6.0, hc[1] - 2.6), (hc[0] + 10.4, hc[1] - 2.9), 1.5))
    hadd("ink", ellipse(hc[0] + 12.6, hc[1] - 0.5, 1.7, 1.5))
    if shut:
        hadd("ink", [(hc[0] + 1.2, hc[1] + 1.3), (hc[0] + 4.2, hc[1] + 1.3), (hc[0] + 4.2, hc[1] + 0.5), (hc[0] + 1.2, hc[1] + 0.5)])
    else:
        hadd("ink", ellipse(hc[0] + 2.9, hc[1] + 1.4, 1.25, 1.35))
        hadd("shine", [(hc[0] + 2.9, hc[1] + 2.2), (hc[0] + 3.9, hc[1] + 2.2), (hc[0] + 3.9, hc[1] + 1.4), (hc[0] + 2.9, hc[1] + 1.4)])
    # His ear: hanging, or blown back
    ear_shape = [(hc[0] - 4.2, hc[1] + 4.6), (hc[0] - 0.2, hc[1] + 4.2), (hc[0] + 0.6, hc[1] - 1.5), (hc[0] - 1.8, hc[1] - 6.2), (hc[0] - 5.4, hc[1] - 4.6)]
    hadd("gold2", turn(ear_shape, (hc[0] - 2.2, hc[1] + 4.2), -ear * 1.15))
    for color, poly in head_shapes:
        add(color, turn(poly, base, head) if not down else poly)

    # All of him: his body's pitch about his hips, then the whole turn
    out = []
    for color, poly in shapes:
        if pitch:
            poly = turn(poly, (hip[0], hip[1] + 4), pitch)
        if rock:
            poly = turn(poly, (0, STAND + 4 + lift), rock)
        if squash != 1.0:
            poly = [(x, y * squash) for x, y in poly]
        out.append((color, poly))
    # No part of him is cut off under his grid (its last row is the one under
    # the ground's line): a pose that reaches lower (a jump with his nose up
    # and his hind legs trailing) is raised by whole cells until it does not
    rise = round(-1 - min(y for _, poly in out for _, y in poly))
    if rise > 0:
        out = [(color, [(x, y + rise) for x, y in poly]) for color, poly in out]
    return cells(out)


def fusca(turn_of_wheel=0):
    """His Fusca from its side, its nose to the right, on CAR_COLS x CAR_ROWS
    cells, the ground under row CAR_ROWS - 2. The shape that makes it one:
    the roof's one long curve down to the rear bumper, the short round nose,
    the two fenders standing out of the body with the running board between
    them, the lamp on the front one. As his was: white, white wheels with
    dark middles, the wide black tent on the roof rack, a flag and a round
    sticker of ours, a paw, on the door and a picture on the rear panel. No word and no
    maker's mark on it. turn_of_wheel 0 or 1: the wheels' two frames."""
    sh = []
    add = lambda color, poly: sh.append((color, poly))
    box = lambda x0, y0, x1, y1: [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    # The roof rack: its feet and rail, and the tent, as long as the roof
    for x in (-19, -6, 8):
        add("tent", box(x, 32.5, x + 1.6, 37))
    add("tent", box(-29, 36.4, 19, 38.0))
    add("tent", [(-27, 39.2), (-26, 38.0), (15, 38.0), (16, 39.2), (16, 46.2), (14.5, 47.6), (-25.5, 47.6), (-27, 46.2)])
    add("tent2", box(-25.5, 46.4, 14.5, 47.6))
    add("tent2", box(-27, 41.4, 16, 42.2))
    # The body: one line from the rear bumper over the round roof, down the
    # steep glass, along the high round nose and down to the front bumper
    add("car", [(-44.6, 7), (-45.4, 10), (-44.6, 13.6), (-42.4, 17.6), (-39, 21.4), (-34.6, 24.8), (-29, 28), (-22, 31),
                (-14.5, 33.4), (-7, 34.8), (0, 35.2), (7, 34.6), (12, 32.6), (15.4, 29.4), (18.6, 25), (21.2, 21.2), (27, 21.2),
                (33, 20.4), (38, 18.6), (42, 15.8), (44.8, 12.4), (45.8, 9.4), (45.6, 7)])
    add("car2", box(-19, 7, 19, 8.6))
    # The windows: the rear one, round at its back, and the door's
    add("glass", [(-15.5, 22.2), (0, 22.2), (0, 32.2), (-6.5, 31.6), (-11.5, 29), (-14.8, 25.2)])
    add("glass", [(3, 22.2), (18.4, 22.2), (15.2, 27.4), (11.4, 30.8), (3, 32.2)])
    add("glass2", [(4.8, 30.4), (8.8, 30.4), (6, 24.4), (4.8, 24.4)])
    add("glass2", [(-11, 29), (-8, 29), (-10.3, 24.4), (-12.7, 24.4)])
    # The door: its two lines and its handle; the mirror at the front post
    add("car2", box(1.1, 9.5, 1.9, 22.2))
    add("car2", box(20.3, 10.5, 21.1, 21))
    add("chrome", box(3.4, 19.4, 6.4, 20.4))
    add("chrome", box(20.6, 22, 23.4, 24.6))
    # The stickers, each flat on its panel: a round one of ours on the door, a
    # bone on ZyperOS's lime; the flag at the door's front corner; and a
    # picture on the rear panel, a white peak under a blue sky
    add("paw2", ellipse(9.5, 13.6, 5.3, 5.3))
    add("paw", ellipse(9.5, 13.6, 4.3, 4.3))
    add("ink", box(7.4, 13.0, 11.6, 14.2))
    for dx in (-2.4, 2.4):
        for dy in (-0.8, 0.8):
            add("ink", ellipse(9.5 + dx, 13.6 + dy, 0.9, 0.9))
    add("flag", box(15, 17, 20, 21))
    add("flag2", [(17.5, 20.6), (19.6, 19), (17.5, 17.4), (15.4, 19)])
    add("badge", ellipse(17.5, 19, 0.8, 0.8))
    add("glass2", box(-15, 10.6, -4, 19.6))
    add("flag", box(-15, 10.6, -4, 12.6))
    add("car", [(-13, 12.6), (-9.5, 17.6), (-6, 12.6)])
    add("lamp", ellipse(-6, 17.4, 1.0, 1.0))
    # The wheels, each under its fender's arch: the dark of the arch, a tire,
    # the white wheel and its dark middle, and two slots that turn
    arc = lambda cx, cy, rx, ry, a0, a1, n=14: [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
    for x in (-28, 28):
        add("ink", arc(x, 7.6, 8.9, 8.9, 0, 180))
        add("out", ellipse(x, 7.6, 7.7, 7.7))
        add("car", ellipse(x, 7.6, 4.9, 4.9))
        add("tent", ellipse(x, 7.6, 2.3, 2.3))
        for dx, dy in (((0, 3.6), (0, -3.6)) if turn_of_wheel else ((3.6, 0), (-3.6, 0))):
            add("car2", ellipse(x + dx, 7.6 + dy, 0.7, 0.7))
    # The fenders: each a band round its wheel, standing out of the body, its
    # edge shaded; lower than the nose, as a Fusca's are
    for x in (-28, 28):
        for color, grow in (("car2", 0.9), ("car", 0.0)):
            add(color, arc(x, 7.6, 12.9 + grow, 9.9 + grow, -11, 191) + arc(x, 7.6, 8.9, 8.9, 191, -11))
    # The running board between them
    add("chrome", box(-16.6, 5.0, 16.6, 6.6))
    # The lamp at the front fender's nose, the small light on its top, and
    # the rear light on the rear fender's tail
    add("chrome", ellipse(38.4, 12.6, 2.8, 3.0))
    add("lamp", ellipse(38.7, 12.6, 1.9, 2.2))
    add("turn", ellipse(30.5, 18.0, 1.3, 0.9))
    add("tail", ellipse(-39.4, 12.4, 1.4, 2.2))
    # The bumpers: a short bar at each end
    add("chrome", capsule((45.4, 8.2), (47.6, 8.2), 1.2))
    add("chrome", capsule((-47.2, 8.2), (-45, 8.2), 1.2))
    return cells(sh, CAR_COLS, CAR_ROWS)


def cells(shapes, COLS=COLS, ROWS=ROWS):
    """The shapes on the grid: a cell takes the last shape that holds two of
    its four quarter points; then one cell of outline round him"""
    GROUND = ROWS - 2
    grid = [[None] * COLS for _ in range(ROWS)]
    boxes = [(min(x for x, _ in p), max(x for x, _ in p), min(y for _, y in p), max(y for _, y in p)) for _, p in shapes]
    for row in range(ROWS):
        for col in range(COLS):
            x0, y0 = col - COLS / 2, GROUND - row          # the cell's lower left, y up
            got = None
            for (color, poly), (bx0, bx1, by0, by1) in zip(shapes, boxes):
                if x0 + 1 < bx0 or x0 > bx1 or y0 + 1 < by0 or y0 > by1:
                    continue
                n = sum(inside(poly, x0 + dx, y0 + dy) for dx in (0.25, 0.75) for dy in (0.25, 0.75))
                if n >= 2:
                    got = color
            grid[row][col] = got
    out = [list(r) for r in grid]
    for row in range(ROWS):
        for col in range(COLS):
            if grid[row][col] is None and any(0 <= row + dy < ROWS and 0 <= col + dx < COLS and grid[row + dy][col + dx]
                                              for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                out[row][col] = "out"
    return out


# ---- the poses a game needs ---------------------------------------------------------

def walk(p, cape=0.0):
    s, c = math.sin(2 * math.pi * p), math.cos(2 * math.pi * p)
    swing = 0.42
    # Diagonal pairs: the near fore leg with the far hind one; a leg bends as it comes forward
    f = (swing * s, -swing * s)
    h = (-swing * s - 0.05, swing * s - 0.05)
    fl = (f[0] - 0.55 * max(0, c), f[1] - 0.55 * max(0, -c))
    hl = (h[0] - 0.55 * max(0, -c), h[1] - 0.55 * max(0, c))
    return dict(fore=f, fore_low=fl, hind=h, hind_low=hl, tail=0.62 + 0.08 * s, cape=cape, cape_fly=0.3)


def run(p, cape=0.0):
    s, c = math.sin(2 * math.pi * p), math.cos(2 * math.pi * p)
    # A gallop: his fore legs reach as his hind legs push, then all four gather under him
    f = (0.95 * s + 0.1, 0.95 * s - 0.12)
    h = (-0.9 * s - 0.1, -0.9 * s + 0.12)
    fl = (f[0] - 0.9 * max(0, -c) - 0.1, f[1] - 0.9 * max(0, -c) - 0.1)
    hl = (h[0] - 0.8 * max(0, c) - 0.2, h[1] - 0.8 * max(0, c) - 0.2)
    return dict(fore=f, fore_low=fl, hind=h, hind_low=hl, pitch=0.07 * s, tail=0.52, ear=0.55, mouth=0.9, head=-0.05,
                cape=cape, cape_fly=0.7 if cape else 0, ripple=p)


def frames(cape=1.0):
    """{name: pose arguments}: the game's frames, in a cape or without one.
    His mouth is shut in most of them: his tongue is out when he runs, barks
    and bows to play."""
    out = {}
    for i in range(8):
        out[f"stand{i}"] = dict(tail=0.72 + 0.2 * math.sin(2 * math.pi * i / 8), cape=cape)
    for i in range(12):
        out[f"walk{i}"] = walk(i / 12, cape)
        out[f"run{i}"] = run(i / 12, cape)
    for i in range(8):
        out[f"sit{i}"] = dict(sit=True, tail=0.3 + 0.1 * math.sin(2 * math.pi * i / 8), cape=cape)
    # A jump: his hind paws push off, his legs gather over the top (as high as
    # the frames before and after it, which are raised by 3), his fore paws land
    out["jump0"] = dict(fore=(1.0, 0.8), fore_low=(0.2, 0.0), hind=(-0.9, -0.7), lift=0, rock=0.3, ear=0.3, tail=0.4, cape=cape, cape_fly=0.4)
    out["jump1"] = dict(fore=(0.9, 0.7), fore_low=(-0.5, -0.7), hind=(0.3, 0.5), hind_low=(-0.9, -0.7), lift=3, ear=0.5, tail=0.5, cape=cape, cape_fly=0.5 if cape < 1 else 0.49)
    out["jump2"] = dict(fore=(0.7, 0.5), fore_low=(0.5, 0.3), hind=(-0.7, -0.5), hind_low=(-1.0, -0.8), lift=0, rock=-0.25, ear=1, tail=0.75, cape=cape, cape_fly=1)
    out["squash"] = dict(fore=(0.25, 0.3), fore_low=(-0.25, -0.2), hind=(0.3, 0.35), hind_low=(-0.45, -0.4), tail=0.4, cape=cape)
    out["lie"] = dict(lie=True, tail=0.45, cape=cape)
    for name, rock in (("flyu", 0.33), ("fly", 0.0), ("flyd", -0.33)):
        for i in range(6):
            out[f"{name}{i}"] = dict(fore=(1.45, 1.3), hind=(-1.4, -1.25), lift=0, rock=rock, ear=1, tail=0.5, head=-0.1,
                                     cape=cape, cape_fly=1, ripple=i / 6)
    out["doze"] = dict(lie=True, down=True, tail=0.35)
    out["sleep0"] = dict(lie=True, down=True, shut=True, mouth=0, tail=0.3)
    out["sleep1"] = dict(lie=True, down=True, shut=True, mouth=0, tail=0.3, breath=1)
    out["bark"] = dict(head=0.32, mouth=1.0, tail=0.85, cape=cape)
    out["up"] = dict(head=0.6, tail=0.8, cape=cape)
    out["bow"] = dict(bow=True, pitch=0.0, tail=0.95, mouth=0.8, head=0.15, cape=cape)
    return out


def main():
    from PIL import Image
    out = sys.argv[sys.argv.index("--sheet") + 1]
    cape = 1.0 if "--cape" in sys.argv else 0.0
    rgb = dict(COLORS, ink=(17, 19, 16), tongue=(214, 118, 146), out=(43, 45, 44), shine=(245, 244, 238),
               cape=(92, 184, 245), capein=(70, 121, 155))
    fr = frames(cape)
    cols = 8
    rows_n = (len(fr) + cols - 1) // cols
    im = Image.new("RGB", (cols * COLS, rows_n * ROWS), (120, 190, 110))
    for i, (name, args) in enumerate(fr.items()):
        grid = pose(**args)
        for y, r in enumerate(grid):
            for x, v in enumerate(r):
                if v:
                    im.putpixel((i % cols * COLS + x, i // cols * ROWS + y), rgb[v])
    im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(out)


if __name__ == "__main__":
    main()
