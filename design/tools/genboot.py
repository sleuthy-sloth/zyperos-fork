#!/usr/bin/env python3
"""Render ZyperOS's boot animation: the name wakes Zyper up.

Run from the repo root:  python3 design/tools/genboot.py   (or make boot)
                         python3 design/tools/genboot.py --light   Beard's frames only
                         python3 design/tools/genboot.py --smartpro   the Smart Pro's
                         python3 design/tools/genboot.py --r36splus   the R36S Plus's, both themes
                         python3 design/tools/genboot.py --r46h   the R46H's, both themes

Output: its PNG frames in build/boot-frames (1024x768, 60 fps) with
build/boot-frames/loop.txt, and design/illustrations/boot/zyperos-fly.mp4, the intro and the
loop once, H.264. plastron's scripts/make-splash-frames.py takes either, and
prefers the PNG folder, where the flat ground stays cheap.

plastron plays the frames from the moment the panel lights and loops from
the frame loop.txt names (its one line) until the launcher's first frame
replaces them, about 3.3 s later on a Pixel 2. So the animation is an intro
that ends on the lockup and a loop that starts and ends on it, with no seam.

The intro: Zyper is asleep when the panel lights, eyes shut and ears down.
The word writes itself under him, a pen stroke per letter, the lime Z first,
and the writing wakes him: his eyes open as the Z is finished, his ears
perk, and once the word is written he hops up, lands with his head cocked
and puts his tongue out. The loop: he pants, the tongue a cell lower for
half of each beat, three times a second, and blinks once. Only the tongue and the eyes move, so
the loop changes a narrow band of the screen and costs little in plastron's
splash file, which stores the rows of the panel that changed.

Every frame is drawn on twos (30 fps motion): plastron stores a frame that
repeats the one before as nothing, and the splash file stays near 0.9 MB.

Motion follows DESIGN.md section 8: the interface's curves for the word (the
pen's smoothstep), and Zyper's own moves (8.3: hop, tilt, tongue), the only
thing allowed to overshoot and settle. The head, the word and the colors are
design/tools/zyperdef.py's, the word drawn through design/tools/genzyper.py's PIL routines,
so this cannot drift from the README's lockup or from src/zypermark.h. The
word is drawn at 3x and downsampled with LANCZOS: PIL's rasterizer has no
antialiasing of its own.

Zyper is pixel art (DESIGN.md 10): his head is zyperdef's cells(), each pose
put on the cells as the launcher's rig puts one (src/zyperhead.c's
zy_look_at: the tilt to 2 degrees, the tongue to an eighth, one frame shut,
one squashed, the pant a cell), and every move by whole cells. Each
handheld's head is on whole pixels a cell: the frames at 1024x768 are on
cells of 8 on a grid of 8, which the Brick shows as they are and the Pixel 2
and the R36S take as 5 (make-splash-frames.py scales them by area, 5 of 8);
the Smart Pro's are drawn at its own 960x720, on cells of 7 (--smartpro); the
R36S Plus's at 720x540, the 4:3 block of its 720x720 panel at the launcher's
0.703 px a unit, on cells of 5 (--r36splus, both themes: its splash draws
through DRM as the R36S's does, Beard's frames too); the R46H's at 1024x768
on cells of 8, as the Brick's (--r46h, both themes: its 4:3 panel is the
launcher's canvas 1:1, as its splash draws through DRM).
"""

import math
import os
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zyperdef as Z   # noqa: E402
import genzyper as G   # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT_DIR = os.path.join(ROOT, "design", "illustrations", "boot")
TMP_DIR = os.path.join(ROOT, "build", "boot-frames")
# The animation in each theme (DESIGN.md 3.1): plastron's splash plays the one
# the card's Appearance asks for (DESIGN.md 11.21). Salt & Pepper's is the
# original, on Zyper's own ground; Beard's is on its ground, the word in the
# cap's dark and the Z in accent-ink (tools/zyperdef.word_colors, the
# README's light lockup), and
# Zyper with the focus-small shadow of DESIGN.md 7 under him, as the light
# loading loop has it (design/tools/genloading.py): on Beard's ground his beard and
# brows are nearly its own color, and the shadow gives him his edge.
THEMES = {
    "dark": dict(ground=Z.BG, on_dark=True, dir=TMP_DIR),
    "light": dict(ground=(230, 228, 218), on_dark=False, dir=TMP_DIR + "-light"),
}
# The sizes the frames are drawn at: (the share of 1024x768, px a cell). The
# Pixel 2's, the R36S's and the Brick's from the first; the Smart Pro's at its
# 960x720 (its splash pads it to 1280x720), Salt & Pepper only, as its splash
# has it; the R36S Plus's at 720x540 (its splash pads it to 720x720, the 4:3
# block in the middle of its 1:1 canvas, as the launcher lays a one-piece
# screen out), on whole cells of 5 as the Smart Pro's take 7 of 7.5.
# And the R46H's at 1024x768, the 4:3 panel the launcher draws 1:1: the
# drawing's own, on its cells of 8.
SIZES = {"": (1.0, 8), "smartpro": (960 / 1024.0, 7), "r36splus": (720 / 1024.0, 5), "r46h": (1.0, 8)}
# focus-small in Beard, in the launcher's units (1 px here): 8 down, 20 blur
# (src/blur.h's box, as a Gaussian of the same spread), ink at 18%
SHADOW_Y, SHADOW_A = 8.0, 0.18
SHADOW_SIGMA = math.sqrt(3 * (21 * 21 - 1) / 12.0)
SHADOW_SOFTEN, SHADOW_FADE = 0.20 / 11.2, 0.25 / 11.2   # per px of lift, as genloading's per 7 panel px

W, H = 1024, 768
SS = 3                             # supersample factor

FPS = 60
INTRO = 60                         # frames, 1.0 s
LOOP = 120                         # frames, 2.0 s: six pants
PANT = 20                          # frames a pant, three a second
WORD_W = 560.0                     # px, the word across the screen
WORD_BASE = 0.79 * H               # px, its baseline
HEAD_H = 300.0                     # px, his tilted height, at rest
HEAD_CY = 0.40 * H                 # px, his center


def cl(t): return max(0.0, min(1.0, t))


def ease_out(t):
    """DESIGN.md's out: the quintic ease-out."""
    return 1.0 - (1.0 - cl(t)) ** 5


def smooth(t):
    """DESIGN.md's turn: smoothstep, for a pen drawing a stroke."""
    t = cl(t)
    return t * t * (3.0 - 2.0 * t)


def span(n, a, b):
    """Where frame n is between frames a and b, 0..1."""
    return cl((n - a) / float(b - a))


# ---- the animation -------------------------------------------------------------
#
# A frame is (pose, letter, Zyper's alpha): his pose for zyperdef.head and
# the transform, and each letter's share drawn, 0..1.

REST = {"tilt": Z.TILT, "tongue": 1.0}


def intro(n):
    up = math.sin(math.pi * span(n, 26, 46))      # the hop, 333 ms
    land = span(n, 44, 50)                        # the squash as he lands
    pose = {
        "scale": 0.92 + 0.08 * ease_out(span(n, 0, 10)),
        "blink": 1.0 - smooth(span(n, 12, 18)),
        "ears": -8.0 + 14.0 * ease_out(span(n, 16, 28)) - 6.0 * smooth(span(n, 40, 52)),
        "bob": -14.0 * (1.0 - ease_out(span(n, 0, 12))) + 30.0 * up,
        "squash": 1.0 - 0.06 * math.sin(math.pi * land),
        "tilt": Z.TILT * ease_out(span(n, 30, 46)),
        "tongue": ease_out(span(n, 46, 58)),
    }
    # 200 ms a letter, 67 ms apart: the word is written by frame 38
    return pose, lambda i: smooth(span(n, 2 + 4 * i, 14 + 4 * i)), ease_out(span(n, 0, 8))


def blink(k, at, close=3, hold=1, open_=4):
    """0..1..0: the eyes shut in `close` frames, held, open in `open_`."""
    u = k - at
    if u < 0 or u >= close + hold + open_:
        return 0.0
    if u < close:
        return smooth((u + 1) / float(close))
    if u < close + hold:
        return 1.0
    return 1.0 - smooth((u - close - hold + 1) / float(open_))


def loop(k):
    """Frame k of the loop; loop(0) and loop(LOOP) are the lockup at rest."""
    s = 0.5 - 0.5 * math.cos(2 * math.pi * (k % PANT) / float(PANT))
    pose = dict(REST, tongue=1.0, pant=s, blink=blink(k, 64))
    return pose, lambda i: 1.0, 1.0


# ---- drawing -------------------------------------------------------------------

def partial(stroke, t):
    """The first t of a stroke, by length for a line, by angle for an arc."""
    if t >= 1.0:
        return stroke
    if stroke[0] == "a":
        _, cx, cy, rx, ry, a0, a1 = stroke
        return ("a", cx, cy, rx, ry, a0, a0 + (a1 - a0) * t)
    pts = stroke[1]
    left = stroke_len(stroke) * t
    out = [pts[0]]
    for i in range(len(pts) - 1):
        sl = math.dist(pts[i], pts[i + 1])
        if left >= sl:
            out.append(pts[i + 1])
            left -= sl
            continue
        f = left / sl if sl else 0.0
        out.append((pts[i][0] + (pts[i + 1][0] - pts[i][0]) * f,
                    pts[i][1] + (pts[i + 1][1] - pts[i][1]) * f))
        break
    return ("l", out)


def stroke_len(stroke):
    if stroke[0] == "a":
        _, cx, cy, rx, ry, a0, a1 = stroke
        return abs(a1 - a0) / 360.0 * math.pi * (rx + ry)
    pts = stroke[1]
    return sum(math.dist(pts[i], pts[i + 1]) for i in range(len(pts) - 1))


def draw_word(d, letter, on_dark=True, scale=1.0):
    """The word, each letter drawn to its share, its strokes in order by
    length, as a pen would."""
    letters, ww = Z.word()
    k = WORD_W * scale / ww * SS
    x0, base = (W / 2.0 - WORD_W / 2.0) * scale * SS, WORD_BASE * scale * SS
    cols = Z.word_colors(on_dark)
    for i, ch, dx, strokes in letters:
        left = letter(i) * sum(stroke_len(s) for s in strokes)
        for s in strokes:
            if left <= 0:
                break
            sl = stroke_len(s)
            G.draw_stroke(d, partial(s, min(1.0, left / sl) if sl else 1.0), cols[i],
                          lambda x, y: (x0 + x * k, base + y * k), k, dx)
            left -= sl


def look(pose):
    """The pose on the cells, as the launcher's rig puts one there
    (src/zyperhead.c's zy_look_at)"""
    tongue = max(0, min(8, Z.jround(pose.get("tongue", 1.0) * 8.0)))
    return dict(tilt=2 * Z.jround(pose.get("tilt", Z.TILT) / 2.0), tongue=tongue / 8.0,
                ears=Z.jround(pose.get("ears", 0.0)),
                squash=Z.SQUASH if pose.get("squash", 1.0) < 0.985 else 1.0,
                shut=pose.get("blink", 0.0) >= 0.5,
                pant=pose.get("tongue", 1.0) > 0.5 and pose.get("pant", 0.0) > 0.5,
                outline=True)


def grid_top(pose):
    """His grid's top in the 1024x768 drawing, in units, as zyper() puts it
    there: the frames the slow start's lines over him (plastron's
    slowline.h) have their room measured on, Beard's shadow over him too.
    Another size's own cells can round his middle half a cell higher than
    that (the R36S Plus's cells of 5 at 0.703 put him 3.6 units up, and
    Beard's shadow under the help's letters), so zyper() never puts him over
    it: its nearest whole cell there, a tie going down, away from the
    lines"""
    scale, cell = SIZES[""]
    n = Z.jround(Z.VW * HEAD_H * scale * pose.get("scale", 1.0) / (Z.ZH * cell))
    k = cell * n / Z.VW
    return (Z.jround((HEAD_CY * scale + (Z.VY - Z.ZCY) * k) / cell) * cell + cell) / scale


def zyper(pose, size, scale, cell, bob=None):
    """Zyper by pose, RGBA, on cells of `cell` px: his head `scale` of the
    1024x768 drawing's and `pose`'s own scale (n cells the fewer, as the
    launcher grows him), its middle where it rests, the grid on whole cells,
    moved up by `bob` px (the pose's) to the nearest whole cell."""
    n = Z.jround(Z.VW * HEAD_H * scale * pose.get("scale", 1.0) / (Z.ZH * cell))
    i0, j0, rows = Z.cells(n, **look(pose))
    k = cell * n / Z.VW                             # px a unit
    gx = Z.jround((W / 2.0 * scale + (Z.VX - Z.ZCX) * k) / cell) * cell
    # a cell lower than his middle would put him: the cell round him is on
    # top of his ears, and his top (and Beard's shadow over it) stays under
    # the slow start's lines over him (plastron's slowline.h); and never over
    # the 1024x768 drawing's place for him, on this size's nearest whole cell
    # (grid_top)
    gy = max(Z.jround((HEAD_CY * scale + (Z.VY - Z.ZCY) * k) / cell) * cell + cell,
             Z.jround(grid_top(pose) * scale / cell) * cell)
    if bob is None:
        bob = pose.get("bob", 0.0)
    gy -= Z.jround(bob * scale / cell) * cell
    im = Image.new("RGBA", size, (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c is not None:
                px, py = gx + (i0 + x) * cell, gy + (j0 + y) * cell
                d.rectangle([px, py, px + cell - 1, py + cell - 1], fill=Z.PIXEL_RGB[c] + (255,))
    return im


def shadow(pose, alpha, size, scale, cell):
    """Beard's focus-small shadow: his silhouette where he rests (no bob),
    lowered and blurred, ink at its alpha; softer and lighter as a hop lifts
    him off the page, as design/tools/genloading.py's"""
    lift = max(0.0, Z.jround(pose.get("bob", 0.0) * scale / cell) * cell / scale)
    sil = zyper(pose, size, scale, cell, bob=0.0).getchannel("A")
    moved = Image.new("L", sil.size, 0)
    moved.paste(sil, (0, int(round(SHADOW_Y * scale))))
    blur = moved.filter(ImageFilter.GaussianBlur(SHADOW_SIGMA * scale * (1.0 + SHADOW_SOFTEN * lift)))
    k = SHADOW_A * max(0.0, 1.0 - SHADOW_FADE * lift) * alpha
    layer = Image.new("RGBA", sil.size, Z.INK + (0,))
    layer.putalpha(blur.point(lambda v: int(v * k + 0.5)))
    return layer


def render(frame, theme="dark", device=""):
    t = THEMES[theme]
    scale, cell = SIZES[device]
    size = (Z.jround(W * scale), Z.jround(H * scale))
    pose, letter, alpha = frame
    im = Image.new("RGBA", (size[0] * SS, size[1] * SS), t["ground"] + (255,))
    draw_word(ImageDraw.Draw(im), letter, t["on_dark"], scale)
    im = im.resize(size, Image.LANCZOS)
    if alpha > 0:
        if not t["on_dark"]:
            im = Image.alpha_composite(im, shadow(pose, alpha, size, scale, cell))
        L = zyper(pose, size, scale, cell)
        if alpha < 1:
            L.putalpha(L.getchannel("A").point(lambda v: int(v * alpha)))
        im = Image.alpha_composite(im, L)
    return im.convert("RGB")


def main():
    if "--light" in sys.argv[1:]:
        frames_only("light")
        return
    if "--smartpro" in sys.argv[1:]:
        frames_only("dark", "smartpro")
        return
    if "--r36splus" in sys.argv[1:]:
        frames_only("dark", "r36splus")
        frames_only("light", "r36splus")
        return
    if "--r46h" in sys.argv[1:]:
        frames_only("dark", "r46h")
        frames_only("light", "r46h")
        return
    if len(sys.argv) == 3 and sys.argv[1] == "--frame-light":
        render(loop(0), "light").save(sys.argv[2])
        return
    os.makedirs(OUT_DIR, exist_ok=True)
    if os.path.isdir(TMP_DIR):
        shutil.rmtree(TMP_DIR)
    os.makedirs(TMP_DIR)
    # on twos: an odd frame is the even one before it, saved again
    frames = [intro(n) for n in range(INTRO)] + [loop(k) for k in range(LOOP)]
    for i, f in enumerate(frames):
        if i % 2 == 0:
            im = render(f)
        im.save(os.path.join(TMP_DIR, "f%04d.png" % i))
    # the seam: the frame after the loop's last is its first
    assert repr(loop(0)[0]) == repr(loop(LOOP)[0]) == repr(dict(REST, tongue=1.0, pant=0.0, blink=0.0))
    with open(os.path.join(TMP_DIR, "loop.txt"), "w") as f:
        f.write("%d\n" % INTRO)
    mp4 = os.path.join(OUT_DIR, "zyperos-fly.mp4")
    subprocess.run([
        find_ffmpeg(), "-y", "-loglevel", "error",
        "-framerate", str(FPS), "-start_number", "0",
        "-i", os.path.join(TMP_DIR, "f%04d.png"),
        "-frames:v", str(len(frames)), "-fps_mode", "passthrough",
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20",
        "-movflags", "+faststart", mp4,
    ], check=True)
    print("%s  %d frames (intro %d, loop %d), %d bytes" % (
        mp4, len(frames), INTRO, LOOP, os.path.getsize(mp4)))


def frames_only(theme, device=""):
    """The animation's PNG frames and loop.txt in one theme's folder (and
    one handheld's, for the Smart Pro), for plastron's
    scripts/make-splash-frames.py (no video)"""
    out = THEMES[theme]["dir"] + ("-" + device if device else "")
    if os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(out)
    frames = [intro(n) for n in range(INTRO)] + [loop(k) for k in range(LOOP)]
    for i, f in enumerate(frames):
        if i % 2 == 0:
            im = render(f, theme, device)
        im.save(os.path.join(out, "f%04d.png" % i))
    with open(os.path.join(out, "loop.txt"), "w") as f:
        f.write("%d\n" % INTRO)
    print("%s  %d frames (intro %d, loop %d)" % (out, len(frames), INTRO, LOOP))


def find_ffmpeg():
    for cand in ("/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg"):
        if os.path.exists(cand):
            return cand
    found = shutil.which("ffmpeg")
    if not found:
        sys.exit("ffmpeg not found on PATH")
    return found


if __name__ == "__main__":
    main()
