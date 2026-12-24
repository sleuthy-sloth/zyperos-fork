#!/usr/bin/env python3
"""The pixel icons zyperos.com shows (the facts row, the chapters, the install
steps), drawn as the ZyperOS videos draw theirs (video/src/kit/icons.ts): a
20 x 20 grid, flat colours lit from the left and shaded on the right, and an
outline in a dark shade of the icon's own colour. The padlock is the kit's
own, reviewed for the videos; the microSD card is the one microSD ZyperOS
draws: a faint circuit on its face, and no label. Each icon is written at
4 video pixels an art pixel, site/pixel/icons/<name>.png, and the page shows
it at half that size. Zyper running (site/pixel/zyper-run.png) is the launcher's
loading frames in one strip.

    python3 design/tools/site-pixel-icons.py [--sheet OUT.png]

Needs Pillow. Run it again after an icon changes, and commit what it writes.
"""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
N = 20
class G:
    def __init__(s, n=N): s.n=n; s.g=[['.']*n for _ in range(n)]
    def px(s,x,y,c):
        if 0<=x<s.n and 0<=y<s.n: s.g[y][x]=c
    def rect(s,x0,y0,x1,y1,c):
        for y in range(y0,y1+1):
            for x in range(x0,x1+1): s.px(x,y,c)
    def box(s,x0,y0,x1,y1,fill,light,dark):
        s.rect(x0,y0,x1,y1,fill)
        s.rect(x0,y0,x0,y1,light); s.rect(x0,y0,x1,y0,light)
        s.rect(x1,y0,x1,y1,dark); s.rect(x0,y1,x1,y1,dark)
    def disc(s,cx,cy,r,c,ring=None):
        for y in range(s.n):
            for x in range(s.n):
                d=((x-cx)**2+(y-cy)**2)**0.5
                if d<=r+0.3: s.px(x,y,c)
    def ring(s,cx,cy,r0,r1,c,a0=None,a1=None):
        import math
        for y in range(s.n):
            for x in range(s.n):
                d=((x-cx)**2+(y-cy)**2)**0.5
                if r0-0.4<=d<=r1+0.4:
                    if a0 is not None:
                        a=math.degrees(math.atan2(cy-y,x-cx))%360
                        if not (a0<=a<=a1): continue
                    s.px(x,y,c)
    def outline(s):
        out=[r[:] for r in s.g]
        for y in range(s.n):
            for x in range(s.n):
                if s.g[y][x]!='.': continue
                for dx,dy in ((1,0),(-1,0),(0,1),(0,-1)):
                    X,Y=x+dx,y+dy
                    if 0<=X<s.n and 0<=Y<s.n and s.g[Y][X] not in '.#':
                        out[y][x]='#'; break
        s.g=out; return s
    def rows(s): return [''.join(r) for r in s.g]

ICONS={}
LIME={'A':'#dcff7a','B':'#bef23c','C':'#8fb82a'}
CREAM={'D':'#f1f0ea','E':'#c9c7bc','F':'#8f8d84'}
DARK={'H':'#5a5e62','I':'#3a3d40','J':'#26282b'}

# a game cartridge: grey shell, ridges at the top, a lime label
g=G(); g.box(3,2,16,17,'E','D','F'); g.rect(4,3,15,4,'E')
for x in range(5,15,2): g.px(x,3,'F')
g.box(5,6,14,14,'B','A','C'); g.rect(7,8,12,8,'A'); g.rect(7,10,10,10,'C')
g.rect(3,17,16,17,'F'); g.rect(6,16,13,17,'F'); g.px(3,2,'.'); g.px(16,2,'.')
ICONS['cart']=(g.outline(),{**CREAM,**LIME,'#':'#5c5b55'})

# wi-fi: a dot and three lime arcs, gaps between them
g=G(); cx,cy=9.5,15.5
for r0,r1 in ((3.2,4.4),(6.4,7.6),(9.6,10.8)): g.ring(cx,cy,r0,r1,'B',38,142)
g.disc(cx,cy,1.4,'B'); g.rect(9,15,10,15,'A')
ICONS['wifi']=(g.outline(),{**LIME,'#':'#3f5212'})

# a heart, pink, lit at the top left
g=G()
heart=["....................","....................","...#####....#####...","..#AAAAA#..#AAAAA#..","..#AABBBB##BBBBBB#..",".#AABBBBBBBBBBBBBC#.",".#ABBBBBBBBBBBBBBC#.",".#ABBBBBBBBBBBBBBC#.",".#BBBBBBBBBBBBBBBC#.","..#BBBBBBBBBBBBBC#..","...#BBBBBBBBBBBC#...","....#BBBBBBBBBC#....",".....#BBBBBBBC#.....","......#BBBBBC#......",".......#BBBC#.......","........#BC#........",".........##.........","....................","....................","...................."]
ICONS['heart']=(heart,{'#':'#6e1f3a','A':'#ffc2d6','B':'#e8638c','C':'#b23a62'})

# a folder: the tab, the back, the front lit
g=G(); g.box(2,4,8,6,'E','D','F'); g.box(2,6,17,16,'F','E','F'); g.box(2,8,17,16,'B','A','C')
ICONS['folder']=(g.outline(),{**LIME,**CREAM,'#':'#3f5212'})

# a house: a roof, cream walls, a lime door and window
g=G()
for i in range(8): g.rect(9-i,2+i,10+i,2+i,'C' if i==7 else ('A' if i<2 else 'B'))
g.rect(1,9,18,9,'C'); g.box(3,10,16,17,'D','D','F'); g.box(8,12,11,17,'I','H','J'); g.box(12,11,15,13,'B','A','C'); g.px(10,15,'B')
ICONS['house']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#3a3d40'})

# a game box (box art): a case with a picture: sky, hills, a sun
g=G(); g.box(3,1,16,18,'I','H','J'); g.rect(5,3,14,12,'K'); g.rect(5,10,14,12,'B'); g.rect(8,9,11,9,'B'); g.rect(11,4,12,5,'L'); g.rect(5,14,12,14,'E'); g.rect(5,16,9,16,'F')
ICONS['boxart']=(g.outline(),{**LIME,**CREAM,**DARK,'K':'#74b0ff','L':'#ffd84d','#':'#1a1c1b'})

# a floppy disk for saves: dark body, the metal shutter, a cream label
g=G(); g.box(2,2,17,17,'I','H','J'); g.px(17,2,'.'); g.box(6,2,13,7,'E','D','F'); g.rect(10,3,11,6,'I'); g.box(4,10,15,17,'D','D','E'); g.rect(6,12,13,12,'B'); g.rect(6,14,11,14,'F')
ICONS['floppy']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a gamepad: a cream body with round grips, a dark d-pad, two lime buttons
pad=["....................","....................","....................","....................","...##############...","..#DDDDDDDDDDDDDD#..",".#DDDDDDDDDDDDDDDF#.",".#DDDIDDDDDDDDBBDF#.",".#DDDIDDDDDDDDBBDF#.",".#DIIIIIDDDDBBDDDF#.",".#DDDIDDDDDDBBDDDF#.",".#DDDIDDDEEDDDDDDF#.",".#DDDDDDDDDDDDDDDF#.",".#DDDDDFFFFFFDDDDF#.",".#DDDDF######FDDDF#.",".#DDDF#......#FDDF#.","..#FF#........#FF#..","...##..........##...","....................","...................."]
ICONS['pad']=(pad,{**LIME,**CREAM,**DARK,'#':'#5c5b55'})

# a USB-C cable: a plug and its cord curling away
g=G(); g.box(7,1,12,4,'E','D','F'); g.box(6,5,13,11,'I','H','J'); g.rect(8,7,11,7,'B'); g.rect(9,12,10,13,'I')
for (x,y) in [(9,14),(9,15),(8,16),(7,16),(6,17),(5,17),(4,17)]: g.rect(x,y,x+1,y,'H')
ICONS['cable']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a cassette: dark shell, a lime label, two reels
g=G(); g.box(1,4,18,15,'I','H','J'); g.box(3,6,16,10,'B','A','C'); g.disc(6.5,8,1.6,'D'); g.disc(12.5,8,1.6,'D'); g.px(6,8,'I'); g.px(13,8,'I'); g.rect(8,8,11,8,'C'); g.box(5,12,14,15,'H','H','J')
ICONS['cassette']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a battery on its side: cream case, a nub, three lime cells
g=G(); g.box(1,5,16,14,'D','D','F'); g.box(17,8,18,11,'E','D','F'); g.rect(3,7,14,12,'I')
for i in range(3): g.box(4+i*4,8,6+i*4,11,'B','A','C')
ICONS['battery']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#5c5b55'})

# a handheld (a small Brick): dark body, a cream screen, a d-pad and buttons
g=G(); g.box(4,1,15,18,'I','H','J'); g.box(6,3,13,9,'D','D','E'); g.rect(7,5,9,5,'B'); g.rect(7,7,11,7,'F'); g.rect(6,12,8,12,'E'); g.rect(7,11,7,13,'E'); g.box(11,11,12,12,'B','A','C'); g.px(13,13,'E'); g.rect(8,16,11,16,'H')
ICONS['handheld']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a laptop with a lime download arrow on its screen
g=G(); g.box(3,3,16,13,'I','H','J'); g.rect(5,5,14,11,'D'); g.rect(9,5,10,8,'B'); g.rect(6,8,13,8,'B'); g.rect(7,9,12,9,'B'); g.rect(8,10,11,10,'B'); g.rect(9,11,10,11,'B'); g.box(1,14,18,16,'E','D','F'); g.rect(8,15,11,15,'F')
ICONS['laptop']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a power symbol, by hand: a 16-cell circle less a 12-cell one (two cells
# all round), six cells open at the top for its two-cell bar; lit on the top
# and left, shaded on the right and the bottom, as the others
POWER_OUT = {3: (7, 12), 4: (5, 14), 5: (4, 15), 6: (3, 16), 7: (3, 16), 8: (2, 17), 9: (2, 17), 10: (2, 17),
             11: (2, 17), 12: (2, 17), 13: (2, 17), 14: (3, 16), 15: (3, 16), 16: (4, 15), 17: (5, 14), 18: (7, 12)}
POWER_IN = {5: (8, 11), 6: (6, 13), 7: (5, 14), 8: (5, 14), 9: (4, 15), 10: (4, 15), 11: (4, 15), 12: (4, 15),
            13: (5, 14), 14: (5, 14), 15: (6, 13), 16: (8, 11)}
g = G()
for y, (x0, x1) in POWER_OUT.items():
    for x in range(x0, x1 + 1):
        hole = POWER_IN.get(y)
        if (hole and hole[0] <= x <= hole[1]) or (y <= 6 and 7 <= x <= 12):
            continue
        if (x == x0 and x < 9.5 and y < 14) or (y <= 4 and x < 9.5):
            c = 'A'
        elif (x == x1 and x > 9.5) or y >= 16:
            c = 'C'
        else:
            c = 'B'
        g.px(x, y, c)
for y in range(1, 11):
    g.px(9, y, 'A'); g.px(10, y, 'B')
g.px(9, 10, 'B'); g.px(10, 10, 'C')
ICONS['power']=(g.outline(),{**LIME,'#':'#3f5212'})


def lit(shape):
    """A shape's rows (X filled) lit as the kit lights its icons: light (A)
    on the top and left edges, shade (C) on the bottom and right, the rest
    its own colour (B), and the outline round it"""
    g = G(len(shape))
    f = lambda x, y: 0 <= y < len(shape) and 0 <= x < len(shape[y]) and shape[y][x] == "X"
    for y, r in enumerate(shape):
        for x, v in enumerate(r):
            if v == "X":
                g.px(x, y, "C" if not f(x + 1, y) or not f(x, y + 1) else "A" if not f(x - 1, y) or not f(x, y - 1) else "B")
    return g.outline()


def star_shape(n, cx, cy, R, inner):
    """A five-point star on an n x n grid: the cells whose centre is inside
    the star of outer radius R and inner radius R * inner, its top point up"""
    import math
    pts = [(cx + (R if i % 2 == 0 else R * inner) * math.cos(math.radians(-90 + 36 * i)),
            cy + (R if i % 2 == 0 else R * inner) * math.sin(math.radians(-90 + 36 * i))) for i in range(10)]

    def inside(x, y):
        c = False
        for i in range(10):
            (x1, y1), (x2, y2) = pts[i], pts[(i + 1) % 10]
            if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
                c = not c
        return c
    return ["".join("X" if inside(x, y) else "." for x in range(n)) for y in range(n)]


def same_both_sides(shape):
    assert all(r == r[::-1] for r in shape) and all(len(r) == len(shape) for r in shape)
    return shape


# a five-point star, gold as the kit's trophy, with its shine: drawn from the
# star's own geometry on 19 cells, so it has a one-cell point, a true middle
# and the same arms on both sides
star = same_both_sides(star_shape(19, 9, 10.1, 9.2, 0.52))
g = lit(star)
for x, y in ((8, 4), (8, 5), (7, 7)):
    g.px(x, y, 'D')
ICONS['star'] = (g, {'#': '#7a5208', 'A': '#fff1a8', 'B': '#f2c43c', 'C': '#c9891c', 'D': '#fffbe6'})

# a paw print, lime: four toes and the pad, the same on both sides
paw = same_both_sides(["....................", "......XX....XX......", ".....XXXX..XXXX.....", ".....XXXX..XXXX.....",
       ".....XXXX..XXXX.....", "......XX....XX......", "..XX............XX..", ".XXXX..........XXXX.",
       ".XXXX..........XXXX.", ".XXXX..........XXXX.", "..XX....XXXX....XX..", ".......XXXXXX.......",
       "......XXXXXXXX......", ".....XXXXXXXXXX.....", "....XXXXXXXXXXXX....", "....XXXXXXXXXXXX....",
       "....XXXXXXXXXXXX....", ".....XXXX..XXXX.....", "......XX....XX......", "...................."])
ICONS['paw'] = (lit(paw), {**LIME, '#': '#3f5212'})

# a globe, lime: its meridians meeting at the poles and three latitudes, in
# the lime's dark shade, for the languages
def globe_icon():
    import math
    n, c, R, a = 19, 9, 8, 4
    shape = same_both_sides(["".join("X" if math.hypot(x - c, y - c) <= R + 0.3 else "." for x in range(n))
                             for y in range(n)])
    g = lit(shape)
    for y in range(n):
        off = round(a * math.sqrt(max(0, 1 - ((y - c) / R) ** 2)))
        cells = {c, c - off, c + off} | ({x for x in range(n)} if y in (5, 9, 13) else set())
        for x in cells:
            if shape[y][x] == "X":
                g.px(x, y, 'D')
    return g
ICONS['globe'] = (globe_icon(), {**LIME, '#': '#3f5212', 'D': '#5f8a12'})

# an alarm clock for time: a round lime case in front of its two bells, the
# hammer between them, its feet, and a cream face at three o'clock
def clock_icon():
    import math
    n, c, m = 19, 9, 10
    near = lambda x, y, cx, cy, r: math.hypot(x - cx, y - cy) <= r + 0.3
    cells = lambda inside: same_both_sides(["".join("X" if inside(x, y) else "." for x in range(n)) for y in range(n)])
    g = lit(cells(lambda x, y: near(x, y, 4, 3, 2) or near(x, y, n - 5, 3, 2)))
    for x, y in ((8, 1), (9, 1), (10, 1), (9, 2), (5, 16), (4, 17), (13, 16), (14, 17)):
        g.px(x, y, '#')
    for y, row in enumerate(lit(cells(lambda x, y: near(x, y, c, m, 6))).g):
        for x, v in enumerate(row):
            if v != '.':
                g.px(x, y, v)
    for y in range(n):
        for x in range(n):
            if near(x, y, c, m, 4):
                g.px(x, y, 'D' if near(x - 1, y - 1, c, m, 4) else 'E')
    g.rect(c, m - 3, c, m, 'I')
    g.rect(c, m, c + 2, m, 'I')
    return g
ICONS['clock'] = (clock_icon(), {**LIME, **CREAM, **DARK, '#': '#3f5212'})

# Pix's symbol on cells, for the reais on the support page: the four parts of
# the diamond with the lines between them, as Banco Central draws it. Flat, in
# its own teal and with no outline, since it stands small beside a word
_pix = ["........XXXXX........", ".......XXXXXXX.......", "......XXXXXXXXX......", ".....XXXXXXXXXXX.....",
        "....XXXXXXXXXXXXX....", ".......XXXXXXX.......", "..XXXX..XXXXX..XXXX..", ".XXXXXX..XXX..XXXXXX.",
        "XXXXXXXX..X..XXXXXXXX", "XXXXXXXXX...XXXXXXXXX"]
ICONS['pix'] = (_pix + ["X" * 21] + _pix[::-1], {'X': '#32bcad'})

# Discord's mark on cells, white on its blurple, on a rounded tile lit as the
# kit lights its icons: for the README's Discord numbers, beside the site's
# own icons. The mark as Discord draws it: a domed head with its two points,
# the oval eyes, the smile's upturned corners and the feet
tile = same_both_sides(["." * 20, "...XXXXXXXXXXXXXX...", "..XXXXXXXXXXXXXXXX.."] + [".XXXXXXXXXXXXXXXXXX."] * 14 +
                       ["..XXXXXXXXXXXXXXXX..", "...XXXXXXXXXXXXXX...", "." * 20])
clyde = ["....X....X....", "..XXXXXXXXXX..", ".XXXXXXXXXXXX.", ".XXXXXXXXXXXX.", "XXXX..XX..XXXX",
         "XXXX..XX..XXXX", "XXXX..XX..XXXX", "XXXXXXXXXXXXXX", "XXX.XXXXXX.XXX", ".XXX......XXX.",
         "...X......X..."]
assert all(r == r[::-1] for r in clyde)
g = lit(tile)
for y, r in enumerate(clyde):
    for x, v in enumerate(r):
        if v == "X":
            g.px(3 + x, 4 + y, 'D')
ICONS['discord'] = (g, {'#': '#262b78', 'A': '#8c94f7', 'B': '#5865f2', 'C': '#4148c0', 'D': '#ffffff'})

# The two the videos' kit has too (video/src/kit/icons.ts). The microSD card:
# its gold contacts, the notch on its side, and a faint circuit on its face
# (three lines down from the contacts, each to its pad, and one short run, a
# shade above the card). It is the one microSD card ZyperOS draws.
KIT = {"sd": [["..##############..", ".#AAAAAAAAAAAAAA#.", ".#BCBCBCBCBCBCBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BBBBBBBBBBBB##..", ".#BBBBBBBBBBBB#...", ".#BBBBBBBBBBBB##..", ".#BTBTBBBBBBTBBB#.", ".#BTBTBBBBBBTBBB#.", ".#BTBTTTTTTBTBBB#.", ".#BTBBBBBBTBTBBB#.", ".#BTBBBBBBTBPBBB#.", ".#BTTTPBBBTBBBBB#.", ".#BBBBBBBBTBBBBB#.", ".#BBBBBBBBPBBBBB#.", ".#BBPTTTPBBBBBBB#.", ".#BBBBBBBBBBBBBB#.", ".#BBBBBBBBBBBBBB#.", "..##############.."], {"#": "#8f9396", "A": "#4a4d4b", "B": "#2b2d2c", "C": "#f2d27a", "D": "#d9a63e", "T": "#3a3d3b", "P": "#5a5e5b"}], "lock": [["....................", "....................", "........####........", "......##AAAA##......", ".....#AAAAAAAA#.....", "....#AAAAAAAAAA#....", "...#AAA######AAA#...", "...#AA#......#AA#...", "..#AAA#......#AAA#..", "..#AAA#......#AAA#..", "..#AA##########AA#..", ".#BBBBBBBBBBBBBBBB#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCC####CCCCCD#.", ".#BCCCCC####CCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BDDDDDDDDDDDDDDD#.", "..################.."], {"#": "#3a2e08", "A": "#c9c7bc", "B": "#e2ff8a", "C": "#bef23c", "D": "#8fb82a"}]}
for _k, (_rows, _pal) in KIT.items():
    ICONS[_k] = (_rows, _pal)

# people, for the Discord count beside GitHub's star: two figures, the one
# behind darker and set apart by a line, in Discord's blurple, on the star's
# 19 cells (the page shows it at 1x beside the star)
def users_icon():
    n = 19
    cells = lambda rows: {(x, y) for y, (x0, x1) in rows.items() for x in range(x0, x1 + 1)}
    back = cells({2: (12, 14), 3: (11, 15), 4: (11, 15), 5: (11, 15), 6: (12, 14),
                  8: (11, 15), 9: (10, 16), 10: (10, 16), 11: (10, 16), 12: (10, 16), 13: (10, 16), 14: (10, 16)})
    front = cells({3: (6, 9), 4: (5, 10), 5: (5, 10), 6: (5, 10), 7: (5, 10), 8: (6, 9),
                   10: (4, 11), 11: (3, 12), 12: (2, 13), 13: (2, 13), 14: (2, 13), 15: (2, 13), 16: (2, 13)})
    ring = {(x + dx, y + dy) for x, y in front for dx in (-1, 0, 1) for dy in (-1, 0, 1)} - front
    def shade(cs, x, y, light, fill, dark):
        if (x - 1, y) not in cs or ((x, y - 1) not in cs and (x - 1, y - 1) not in cs):
            return light
        return dark if (x + 1, y) not in cs else fill
    g = G(n)
    for x, y in back:
        g.px(x, y, '#' if (x, y) in ring else shade(back, x, y, 'D', 'E', 'F'))
    for x, y in front:
        g.px(x, y, shade(front, x, y, 'A', 'B', 'C'))
    return g.outline()
ICONS['users'] = (users_icon(), {'A': '#b3baff', 'B': '#7c86f7', 'C': '#4f5bd5', 'D': '#6d76d0', 'E': '#5059b8', 'F': '#3a4294', '#': '#1e2365'})

# YouTube's play mark on cells, white on its red, on a wide tile lit as the
# others are: for the support page's "Ask a YouTuber to try it". The mark's
# lower edge is a shade darker, so it stands on the tile
ICONS['youtube'] = ([
    "....................", "....................", "....................", "..################..",
    ".#AAAAAAAAAAAAAAAC#.", "#ABBBBBBBBBBBBBBBBC#", "#ABBBBBDBBBBBBBBBBC#", "#ABBBBBDDDBBBBBBBBC#",
    "#ABBBBBDDDDDBBBBBBC#", "#ABBBBBDDDDDDDBBBBC#", "#ABBBBBDDDDDDEBBBBC#", "#ABBBBBDDDDEBBBBBBC#",
    "#ABBBBBDDEBBBBBBBBC#", "#ABBBBBEBBBBBBBBBBC#", "#ABBBBBBBBBBBBBBBBC#", ".#CCCCCCCCCCCCCCCC#.",
    "..################..", "....................", "....................", "...................."],
    {'#': '#5a0c14', 'A': '#ff8f86', 'B': '#f52b33', 'C': '#b41622', 'D': '#ffffff', 'E': '#ffd3cf'})


# ---- The developer docs' own (docs/index.md, "Look something up") ----------

# a chip, for the parts: a dark body, cream pins on its four sides, a lime core
g=G(); g.box(5,5,14,14,'I','H','J')
for a in (6,9,12):
    g.rect(a,2,a+1,4,'E'); g.rect(a,15,a+1,17,'E'); g.rect(2,a,4,a+1,'E'); g.rect(15,a,17,a+1,'E')
    g.px(a+1,2,'F'); g.px(a+1,17,'F'); g.px(2,a+1,'F'); g.px(17,a+1,'F')
g.box(8,8,11,11,'B','A','C')
ICONS['chip']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# an open book, for the words: two cream pages, a lime cover under them, lines
# of text with one word marked in lime
g=G(); g.box(1,15,18,16,'B','A','C'); g.box(2,4,9,15,'D','D','E'); g.box(10,4,17,15,'D','D','E')
g.rect(9,4,10,15,'F'); g.rect(4,7,7,7,'F'); g.rect(4,9,7,9,'F'); g.rect(4,11,6,11,'F')
g.rect(12,7,15,7,'C'); g.rect(12,9,15,9,'F'); g.rect(12,11,14,11,'F')
ICONS['book']=(g.outline(),{**LIME,**CREAM,'#':'#5c5b55'})

# a magnifying glass, to find something: a lime ring, cream glass with a glint,
# a dark handle down to the right
g=G(); g.disc(8,8,5.6,'B'); g.disc(8,8,3.7,'D')
for y in range(20):
    for x in range(20):
        if g.g[y][x]=='B':
            d=((x-8)**2+(y-8)**2)**0.5
            if x<8 and y<9 and d>4.6: g.px(x,y,'A')
            elif (x>9 or y>11) and d>4.6 and x+y>18: g.px(x,y,'C')
g.px(6,6,'E'); g.px(7,5,'E'); g.px(6,7,'E')
for i in range(5):
    g.rect(12+i,12+i,13+i,13+i,'H')
    g.px(12+i,13+i,'J'); g.px(13+i,12+i,'E')
ICONS['magnifier']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a speech bubble with a question mark, for where to ask: lime, its tail to
# the lower left, the mark dark on it
g=G(); g.box(2,3,17,12,'B','A','C')
for (x,y) in ((2,3),(17,3),(2,12),(17,12)): g.px(x,y,'.')
g.rect(5,13,7,13,'B'); g.rect(5,14,6,14,'B'); g.px(5,15,'C'); g.px(7,13,'C')
for (x0,x1,y) in ((8,11,5),(7,8,6),(11,12,6),(11,12,7),(10,11,8),(9,10,9),(9,10,11)): g.rect(x0,y,x1,y,'J')
ICONS['ask']=(g.outline(),{**LIME,**DARK,'#':'#3f5212'})

# a flask, to test a build: cream glass, a lime liquid in it, two bubbles
g=G(); g.rect(7,2,12,2,'E'); g.rect(8,3,11,7,'D'); g.px(11,3,'E'); g.px(11,4,'E'); g.px(11,5,'E'); g.px(11,6,'E'); g.px(11,7,'E')
for y,(x0,x1) in {8:(7,12),9:(6,13),10:(6,13),11:(5,14),12:(5,14),13:(4,15),14:(4,15),15:(3,16),16:(3,16)}.items():
    g.rect(x0,y,x1,y,'D'); g.px(x1,y,'E')
    if y>=12:
        g.rect(x0+1,y,x1-1,y,'B'); g.px(x0+1,y,'A'); g.px(x1-1,y,'C')
g.rect(3,17,16,17,'F'); g.rect(4,16,15,16,'C'); g.px(9,10,'B'); g.px(10,8,'B'); g.rect(6,12,13,12,'A')
ICONS['flask']=(g.outline(),{**LIME,**CREAM,'#':'#5c5b55'})

# a check mark in a box, for the checks: a lime box, the mark dark on it
g=G(); g.box(2,2,17,17,'B','A','C')
for (x,y) in ((2,2),(17,2),(2,17),(17,17)): g.px(x,y,'.')
for (x,y) in ((5,10),(6,11),(7,12),(8,13),(9,12),(10,11),(11,10),(12,9),(13,8),(14,7)): g.rect(x,y,x,y+1,'J')
ICONS['check']=(g.outline(),{**LIME,**DARK,'#':'#3f5212'})

# a branch that joins the main line, for contributing: three lime points, the
# lines between them cream
g=G(); g.rect(5,6,6,14,'E'); g.px(6,6,'F'); g.rect(7,10,12,11,'E'); g.rect(12,7,13,10,'E'); g.rect(7,11,12,11,'F'); g.rect(13,7,13,10,'F')
for (cx,cy) in ((5.5,4),(5.5,15.5),(12.5,5.5)):
    g.disc(cx,cy,1.9,'B'); g.px(int(cx-1),int(cy-1),'A'); g.px(int(cx+1.5),int(cy+1.5),'C')
ICONS['branch']=(g.outline(),{**LIME,**CREAM,'#':'#3f5212'})


def rows_of(grid):
    return grid.rows() if isinstance(grid, G) else grid


def draw(rows, pal, q):
    w, h = max(len(r) for r in rows), len(rows)
    im = Image.new("RGBA", (w * q, h * q), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            if ch != ".":
                d.rectangle([x * q, y * q, x * q + q - 1, y * q + q - 1], fill=pal[ch])
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sheet", help="also write every icon on one sheet, for a review")
    a = ap.parse_args()
    out = ROOT / "site/pixel/icons"
    out.mkdir(parents=True, exist_ok=True)
    for name, (grid, pal) in ICONS.items():
        draw(rows_of(grid), pal, 4).save(out / f"{name}.png")
    # Zyper running, the tip page's: the launcher's own loading frames, side by side
    frames = [Image.open(f).convert("RGBA") for f in sorted((ROOT / "design/illustrations/loading").glob("zyper-*.png"))]
    w, h = frames[0].size
    strip = Image.new("RGBA", (w * len(frames), h))
    for i, f in enumerate(frames):
        strip.paste(f, (i * w, 0))
    strip.save(out.parent / "zyper-run.png", optimize=True)
    if a.sheet:
        cell, q = 200, 8
        names = list(ICONS)
        sheet = Image.new("RGB", (cell * len(names), cell), "#1b1d1b")
        for i, name in enumerate(names):
            im = draw(rows_of(ICONS[name][0]), ICONS[name][1], q)
            sheet.paste(im, (i * cell + (cell - im.width) // 2, (cell - im.height) // 2), im)
        sheet.save(a.sheet)


if __name__ == "__main__":
    main()
