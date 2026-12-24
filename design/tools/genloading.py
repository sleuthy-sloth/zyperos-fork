#!/usr/bin/env python3
"""Zyper waits: the loading animation, his pixel head from the mark's own shapes.

    make genloading                             design/illustrations/loading/ and design/illustrations/loading/light/,
                                                with the Pillow they are drawn with
    python3 design/tools/genloading.py --check         whether they are what it draws
                                                (make check-genloading)
    python3 design/tools/genloading.py --preview DIR   GIFs and contact sheets of every
                                                loop in both themes, for choosing

A port or a standalone emulator can take most of a minute to start (Stardew
Valley's Mono). port_loading_screen() in src/main.c draws the game's cover on
its own blurred backdrop, with the system, the game's name and "Starting." in
a column beside it, and plastron's splash holds that still; this is the small
loop splash plays over it so the screen is seen to be alive. Zyper's frame
sits at the left edge of the column, under the words, where the launcher
leaves it free: (504, 528) in the 1024x768 drawing space, loading.txt's x 315
y 330.

The frames are PNGs with transparency in PANEL pixels, the GKD Pixel 2's
640x480 landscape, not the launcher's 1024x768 drawing space: splash draws
straight to the framebuffer. loading.txt beside them says how many, how fast
and where. Zyper is pixel art here as everywhere (DESIGN.md 10): his head is
design/tools/zyperdef.py's cells(), the launcher's own, on cells of 3 panel pixels,
the size the launcher gives a head this big, with the cell round him. Each
cell is a square of whole pixels, so nothing is resampled, and the loop is
seamless, its last frame leading back into its first.

Two themes (DESIGN.md 3.1), two sets of frames, the same size, so a player
treats them alike. The launcher writes the word `light` or `dark` to
/tmp/zyperos-theme (src/themefile.h):

  dark   Salt & Pepper, design/illustrations/loading/zyper-NN.png. Zyper as he was drawn, on
         the ground #111310; he needs nothing else (DESIGN.md 10).
  light  Beard, design/illustrations/loading/light/zyper-NN.png. The same Zyper with the
         focus-small shadow of DESIGN.md 7 baked in: on Beard's ground
         #e6e4da his beard and brows are nearly the ground's own color, and
         the shadow is what gives him an edge (DESIGN.md 10).

The shadow is ink at 18%, 5 px down (8 units), blurred as 20 units are
blurred in src/blur.h, cast by his silhouette. It stays on the page: it is
the shadow of the head where it rests, and when a hop lifts him off the page
it does not go with him, it softens and lightens as a shadow does when what
casts it rises. At the bottom of each hop it is exactly the token; a shadow
that went up with him would be a drop shadow on a sticker that slides, where
this is a head that leaves the page and comes back to it.

Both sets are on one canvas, found by drawing both and keeping what they
touch, with the head where the first version's 96x96 frame had it: his
middle at its middle, his chin 9 px from its foot (6 then: the cell round
him is the 3 more).

Nothing here is redrawn. tools/zyperdef.cells() takes the tilt, the tongue,
the ear swing, the tongue's sideways offset and the squash as arguments; a
loop is a function of the phase that chooses them, plus a hop in whole cells.
"""
import math
import os
import shutil
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zyperdef as Z   # noqa: E402
import gendrift        # noqa: E402
import drawnwith       # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "design", "illustrations", "loading")

# The Pillow these files are drawn with (design/tools/drawnwith.py): another
# refuses to write them or compare them, and says which it needs; make
# genloading runs this with PYIMG
DRAWN_WITH = "Pillow 9.0.1, Raqm 0.7.2, HarfBuzz 3.2.0, FreeType 2.11.1"

PANEL_PER_UNIT = 640 / 1024.0           # DESIGN.md 2: 0.625 panel px to a unit

# Where the launcher puts his frame, in its 1024x768 drawing space: the left
# edge of the text column, under the words (port_loading_screen,
# 6cb4ef2). 504 and 528 units are whole panel pixels.
CORNER_UNITS = (504, 528)
CORNER = (int(CORNER_UNITS[0] * PANEL_PER_UNIT + 0.5), int(CORNER_UNITS[1] * PANEL_PER_UNIT + 0.5))

# ---- the two themes ------------------------------------------------------------
#
# DESIGN.md 3.2 (design/tools/designdef.py): the roles the loading
# screen is drawn from, per theme. `word` is what the launcher writes to
# /tmp/zyperos-theme, `dir` where the frames are, under design/illustrations/loading/.

THEMES = [
    #  word     name             dir      ground           text           text-dim
    ("light", "Beard",         "light", (230, 228, 218), (26, 28, 26),  (90, 93, 90)),
    ("dark",  "Salt & Pepper", "",      (17, 19, 16),    (228, 226, 216), (150, 153, 152)),
]
THEME = dict((t[0], dict(zip(("word", "name", "dir", "ground", "text", "dim"), t)))
             for t in THEMES)

INK = (17, 19, 16)                       # the role `ink`, #111310, in both

# DESIGN.md 7, focus-small in Beard: 8 units down, 20 blur, ink at 18%.
SHADOW_Y_UNITS, SHADOW_BLUR_UNITS, SHADOW_A = 8, 20, 0.18
SHADOW_Y = SHADOW_Y_UNITS * PANEL_PER_UNIT          # 5.0 px
# src/blur.h makes a shadow of three boxes, each `blur` + 1 units wide, whose
# variance is 3 * (w*w - 1) / 12: a Gaussian of 10.49 units for 20, which is
# 6.56 px here (CSS would draw 10, and the launcher is what the eye compares).
_W = SHADOW_BLUR_UNITS + 1
SHADOW_SIGMA = math.sqrt(3 * (_W * _W - 1) / 12.0) * PANEL_PER_UNIT
# What a hop does to it, per px of lift off the page: wider, and lighter.
SHADOW_SOFTEN = 0.20 / 7.0               # sigma +20% at the top of a 7 px hop
SHADOW_FADE = 0.25 / 7.0                 # alpha -25% there

FRAME = 96                              # px, square, the frame the head was drawn in
HEAD_H = 76.0                           # his resting height inside it
# His chin, in that frame: 6 px from its foot in the first version, and a
# cell higher now, for the cell round him, so the canvas stays the size the
# launcher keeps free (portload.c's LOAD_ZYPER_W and _H)
FOOT = FRAME - 9
# The grid a head HEAD_H px tall gets on the panel: n cells across, 3 px each
GRID_N, CPX = Z.grid(HEAD_H / PANEL_PER_UNIT, PANEL_PER_UNIT)
HOP = 7.0                               # px, the top of a hop

# ---- the loops ---------------------------------------------------------------
#
# Each returns, for a phase t in [0,1): (tilt, tongue, ear_swing, tongue_dx,
# bob_px, squash). bob is up in panel pixels, drawn to the nearest whole cell;
# squash is zyperdef's, about his chin.

def _s(t): return math.sin(2 * math.pi * t)
def _c(t): return math.cos(2 * math.pi * t)


def loop_bounce(t):
    """Two little hops a second: up and back down for three quarters of each,
    then a frame squashed on the ground; the ears in as he rises and out as
    he lands, the tongue swinging once a loop. Head straight, not cocked: my
    call, 2026-11-03, so the hop reads as the motion rather than the tilt. As
    I picked it in the pixel Zyper lab (2026-12-05)."""
    ph = (2.0 * t) % 1.0
    tdx = Z.jround(4.0 * _s(t))
    if ph < 0.75:
        up = math.sin(math.pi * ph / 0.75)
        return 0.0, 1.0, -8.0 * up, tdx, HOP * up, 1.0
    return 0.0, 1.0, 6.0, tdx, 0.0, Z.SQUASH


def loop_tilt(t):
    """The head cocks from one side to the other and back, the brow lifting on
    the high side, the tongue swinging the other way. Slower, the listening
    wait."""
    tilt = Z.TILT * _c(t)
    ears = 2.0 * abs(_c(t)) - 1.0
    return tilt, 1.0, ears, Z.jround(-6.0 * _c(t)), 1.5 * abs(_s(t)), 1.0


LOOPS = {
    "bounce": (loop_bounce, 12, 12),       # frames, fps: a one-second loop
    "tilt":   (loop_tilt, 16, 10),         # 1.6 s
}
CHOSEN = "bounce"


# ---- the canvas ---------------------------------------------------------------
#
# The frame the head was drawn in was 96 px square with the chin 6 px from its
# foot. Beard's shadow reaches farther than that, so both themes' frames are
# on one larger canvas, and the head is on it where it was: the old 96x96 frame
# sits in from the canvas's left and top edges by `left` and `top`.

class Canvas(object):
    def __init__(self, left, top, right, bottom):
        self.left, self.top, self.right, self.bottom = left, top, right, bottom
        self.w = FRAME + left + right
        self.h = FRAME + top + bottom


def _round_up(n, k):
    return int(math.ceil(n / float(k))) * k


_CANVAS = {}


def canvas(name):
    """The smallest canvas, to 4 px, that holds everything either theme draws
    in this loop with one transparent pixel to spare, found by drawing it on
    a big one. Wider the same each side, so he stays in the middle."""
    if name not in _CANVAS:
        big = Canvas(64, 64, 64, 64)
        fn, n, _ = LOOPS[name]
        x0 = y0 = 1 << 30
        x1 = y1 = -(1 << 30)
        for i in range(n):
            for theme in ("dark", "light"):
                bb = _layers(fn, i / float(n), theme, big)[0].getchannel("A").getbbox()
                x0, y0 = min(x0, bb[0]), min(y0, bb[1])
                x1, y1 = max(x1, bb[2]), max(y1, bb[3])
        # in the old frame's coordinates
        x0 -= big.left; y0 -= big.top
        x1 -= big.left + FRAME; y1 -= big.top + FRAME
        side = _round_up(max(-x0, x1, 0) + 1, 4)
        _CANVAS[name] = Canvas(side, _round_up(max(-y0, 0) + 1, 4),
                               side, _round_up(max(y1, 0) + 1, 4))
    return _CANVAS[name]


# ---- the head -----------------------------------------------------------------

def head_frame(loop_fn, t, cv, lift=None):
    """Zyper alone, RGBA, on the canvas, his cells whole pixels. `lift`
    replaces the loop's bob (in px up, zero for the head where it rests):
    the shadow is cast by the head at rest. The grid stays put from frame to
    frame: its corner is where his resting middle and chin land on the old
    frame's, and a hop moves him by whole cells."""
    tilt, tongue, ears, tdx, bob, squash = loop_fn(t)
    if lift is not None:
        bob = lift
    i0, j0, rows = Z.cells(GRID_N, tilt=tilt, tongue=tongue, tdx=tdx, ears=ears,
                           squash=squash, outline=True)
    k = CPX * GRID_N / Z.VW                       # px a unit
    gx = Z.jround(cv.left + FRAME / 2.0 - (Z.ZCX - Z.VX) * k)
    gy = Z.jround(cv.top + FOOT - (Z.CHIN - Z.VY) * k) - Z.jround(bob / CPX) * CPX
    im = Image.new("RGBA", (cv.w, cv.h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c is not None:
                px, py = gx + (i0 + x) * CPX, gy + (j0 + y) * CPX
                d.rectangle([px, py, px + CPX - 1, py + CPX - 1], fill=Z.PIXEL_RGB[c] + (255,))
    return im


def shadow_layer(loop_fn, t, cv):
    """The focus-small shadow under Zyper at phase t, RGBA, ink with the
    shadow's alpha: his silhouette where he rests, lowered SHADOW_Y, blurred,
    at SHADOW_A, all softened and lightened by how far this frame has lifted
    him. PIL's GaussianBlur takes the standard deviation."""
    lift = max(0.0, Z.jround(loop_fn(t)[4] / CPX) * CPX)
    sil = head_frame(loop_fn, t, cv, lift=0.0).getchannel("A")
    moved = Image.new("L", sil.size, 0)
    moved.paste(sil, (0, int(round(SHADOW_Y))))
    blur = moved.filter(ImageFilter.GaussianBlur(SHADOW_SIGMA * (1.0 + SHADOW_SOFTEN * lift)))
    k = SHADOW_A * (1.0 - SHADOW_FADE * lift)
    layer = Image.new("RGBA", sil.size, INK + (0,))
    layer.putalpha(blur.point(lambda v: int(v * k + 0.5)))
    return layer


def _layers(loop_fn, t, theme, cv):
    """(frame, shadow) for the theme: the frame is RGBA; Salt & Pepper's has no
    shadow, and Beard's has it composed under the head."""
    if theme == "dark":
        return head_frame(loop_fn, t, cv), None
    head = head_frame(loop_fn, t, cv)
    sh = shadow_layer(loop_fn, t, cv)
    out = Image.alpha_composite(sh, head)
    # where nothing is drawn, nothing: not ink at alpha 0
    out.paste((0, 0, 0, 0), mask=out.getchannel("A").point(lambda v: 255 if v == 0 else 0))
    return out, sh


def frames(name, theme):
    fn, n, fps = LOOPS[name]
    cv = canvas(name)
    return [_layers(fn, i / float(n), theme, cv)[0] for i in range(n)], fps


def gif(name, theme, path, scale=2):
    fr, fps = frames(name, theme)
    g = THEME[theme]["ground"]
    out = []
    for f in fr:
        bg = Image.new("RGBA", f.size, g + (255,))
        bg.alpha_composite(f)
        out.append(bg.convert("RGB").resize((f.width * scale, f.height * scale), Image.NEAREST))
    out[0].save(path, save_all=True, append_images=out[1:], duration=int(1000 / fps), loop=0)


def sheet(name, theme, path, scale=1):
    fr, fps = frames(name, theme)
    g = THEME[theme]["ground"]
    w, h = fr[0].size
    s = Image.new("RGB", (w * len(fr), h), g)
    for i, f in enumerate(fr):
        cell = Image.new("RGBA", f.size, g + (255,))
        cell.alpha_composite(f)
        s.paste(cell.convert("RGB"), (i * w, 0))
    if scale != 1:
        s = s.resize((s.width * scale, s.height * scale), Image.NEAREST)
    s.save(path)


def arg(flag, n=1):
    if flag in sys.argv:
        i = sys.argv.index(flag)
        if i + n < len(sys.argv):
            return sys.argv[i + 1:i + 1 + n]
        sys.exit("%s needs %d argument%s" % (flag, n, "" if n == 1 else "s"))
    return None


def write(out):
    """The chosen loop's frames in both themes and loading.txt, into `out`:
    design/illustrations/loading, or a temp folder for --check"""
    cv = canvas(CHOSEN)
    _, n, fps = LOOPS[CHOSEN]
    for th in THEMES:
        folder = os.path.join(out, th[2])
        os.makedirs(folder, exist_ok=True)
        for old in os.listdir(folder):
            if old.startswith("zyper-") and old.endswith(".png"):
                os.remove(os.path.join(folder, old))
        fr, _ = frames(CHOSEN, th[0])
        for i, f in enumerate(fr):
            f.save(os.path.join(folder, "zyper-%02d.png" % i), optimize=True)
    with open(os.path.join(out, "loading.txt"), "w") as f:
        f.write(
            "# Zyper's loading loop. Written by design/tools/genloading.py; edit that.\n"
            "loop %s\n"
            "frames %d\n"
            "fps %d\n"
            "# Every frame, in both themes: this size, RGBA, in panel pixels.\n"
            "size %dx%d\n"
            "#\n"
            "# Which set: the word in /tmp/zyperos-theme, `light` or `dark`\n"
            "# (src/themefile.h). A missing file, or any other word, is light,\n"
            "# as the launcher reads it. The frames of a theme are in its dir,\n"
            "# under this folder, as zyper-00.png to zyper-%02d.png.\n"
            "#   light  Beard          dir light  ground #e6e4da, Zyper's\n"
            "#          focus-small shadow (8 down, 20 blur, ink 18%%) is in\n"
            "#          the frames: composite them over the still, nothing else.\n"
            "#   dark   Salt & Pepper  dir .      ground #111310\n"
            "# The ground is the theme's, as the launcher's still has it under\n"
            "# its backdrop; it is here for a player that needs a color, and\n"
            "# the old 'ground 7 8 12' was the launcher's before the themes.\n"
            "# It is not what goes under a frame: see the corner.\n"
            "dir.light light\n"
            "dir.dark .\n"
            "ground.light %d %d %d\n"
            "ground.dark %d %d %d\n"
            "#\n"
            "# Panel pixels, 640x480 landscape, the frame's top-left corner:\n"
            "# (%d, %d) in the launcher's 1024x768 drawing space, the left edge\n"
            "# of the text column, under the words. port_loading_screen() in\n"
            "# the launcher leaves this %dx%d area free\n"
            "# of text and of the cover.\n"
            "# The still under it is not flat: it has the cover blurred as a\n"
            "# backdrop and the cover lifted, so the splash must copy the\n"
            "# still back under the frame before each frame, not fill the\n"
            "# area with the ground, which would show as a box.\n"
            "x %d\ny %d\n"
            % (CHOSEN, n, fps, cv.w, cv.h, n - 1,
               THEME["light"]["ground"][0], THEME["light"]["ground"][1], THEME["light"]["ground"][2],
               THEME["dark"]["ground"][0], THEME["dark"]["ground"][1], THEME["dark"]["ground"][2],
               CORNER_UNITS[0], CORNER_UNITS[1], cv.w, cv.h, CORNER[0], CORNER[1]))
    return cv, n, fps


def check():
    """design/illustrations/loading against a fresh drawing of it"""
    tmp = tempfile.mkdtemp(prefix="genloading-")
    try:
        write(tmp)
        bad = gendrift.drift(tmp, OUT, lambda rel: rel == "loading.txt" or
                             os.path.basename(rel).startswith("zyper-"))
    finally:
        shutil.rmtree(tmp)
    for b in bad:
        print("check-genloading: design/illustrations/loading/" + b, file=sys.stderr)
    if bad:
        print("check-genloading: run python3 design/tools/genloading.py", file=sys.stderr)
        return 1
    print("check-genloading: design/illustrations/loading is what design/tools/genloading.py draws")
    return 0


def main():
    if "--check" in sys.argv:
        why = drawnwith.other("genloading", DRAWN_WITH, "not compared")
        if why:
            print("check-" + why, file=sys.stderr)
            sys.exit(1)
        sys.exit(check())
    pd = arg("--preview")
    if pd:
        pd = pd[0]
        os.makedirs(pd, exist_ok=True)
        for name in LOOPS:
            cv = canvas(name)
            for word in THEME:
                gif(name, word, os.path.join(pd, "loop-%s-%s.gif" % (name, word)))
                sheet(name, word, os.path.join(pd, "sheet-%s-%s.png" % (name, word)))
            print("  %s: %d frames at %d fps, canvas %dx%d" % (name, LOOPS[name][1], LOOPS[name][2], cv.w, cv.h))
        return

    why = drawnwith.other("genloading", DRAWN_WITH, "nothing written")
    if why:
        print(why, file=sys.stderr)
        sys.exit(2)
    cv, n, fps = write(OUT)
    print("  design/illustrations/loading, design/illustrations/loading/light: %d frames each, %dx%d at %d fps, loading.txt"
          % (n, cv.w, cv.h, fps))


if __name__ == "__main__":
    main()
