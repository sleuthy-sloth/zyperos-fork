#!/usr/bin/env python3
"""
Turns ZyperOS's boot animation, its flyby, into the frames the splash plays.

Runs on the Mac, not in the build: it needs FFmpeg, and the result is small
enough to keep in the repository (buildroot/package/splash/frames.bin), so
the image build never has to decode video. Rerun it when the animation
changes:

    scripts/make-splash-frames.py [path/to/zyperos-fly.mp4]
    scripts/make-splash-frames.py --brick [path/to/zyperos-fly.mp4]
    scripts/make-splash-frames.py --smartpro [path/to/zyperos-fly.mp4]

The boot animation is ZyperOS's design/illustrations/boot/zyperos-fly.mp4, from its
design/tools/genboot.py, at 60 fps: the name from the first frame, and Zyper. Without --brick the frames are the Pixel 2's
(frames.bin, for splash.c); --brick makes the TrimUI Brick's (frames-brick.bin,
for splash-fb.c): its panel is the video's own 1024x768 landscape, so the
frames are only encoded.

The input may also be the folder of PNG frames genboot.py leaves in ZyperOS's
build/boot-frames: lossless, so the flat ground stays one run where the
video's compression noise broke it up (on the Brick, an earlier animation took
7.6 MB from the video and 5.1 from the frames).

The video is 1024x768 landscape. Each frame is scaled to 640x480 and turned
90 degrees counter-clockwise onto the panel's 480x640, the way ZyperOS draws,
so the splash only copies. An animation that plays once ends on the ZyperOS
logo held still; frames from the first one that already matches the last are
left out, and the splash keeps showing the last one it has.

A folder of frames may hold loop.txt, one line: the index of the first frame
of a loop. Frames before it are an intro, played once; from it to the last
they play over and over until ZyperOS is ready (its SIGUSR1), so the last
frame must lead into that first one as if it were the next. Every frame is
kept then. The Brick plays a looping animation once through and holds its
last frame.

Format, little-endian, the Pixel 2's (splash.c):
    "TSPY", u16 width, u16 height, u16 frames, u16 fps, u16 loop, u16 0
    u32 offset of each frame and of one more, from the start of the file
    per frame: its band, as in the Brick's below
loop is the index of the loop's first frame, or frames when there is no loop,
and the extra band, after the last frame's, goes from the last frame back to
the loop's first (no rows when there is no loop). Bands rather than whole
frames because a loop stays on screen for the whole boot: an idle Zyper
changes a little of the frame, and whole frames, as runs, made a second of it
5.7 MB ("TSPL", which this was until 2026-11-04).

--first-start DIR turns the first start's line and bar (ZyperOS's
design/illustrations/boot/first-start/, from its design/tools/genfirststart.py; its DESIGN.md 11.20)
into first-start.bin, for splash.c: the splash lays them over the loop while
the image's init copies ZyperOS onto the card, and fills the bar.

    scripts/make-splash-frames.py --first-start [path/to/res/boot/first-start]

It writes first-start.bin from the folder's Salt & Pepper pictures and
first-start-light.bin from its light/, Beard's, each on its theme's ground:
English's. Each other language ZyperOS has (its res/strings, src/i18n.h) is
a folder of its code beside them, setup.png and update.png, and becomes
first-start-CODE.bin and first-start-light-CODE.bin, with the same bar.png:
the splash shows the one the card's language asks for (zylang, or the
copy's line; ZyperOS's DESIGN.md 11.20), English where it has none.

Format, little-endian:
    "TSPC", u16 x, u16 y, u16 w, u16 h: the panel's rect the pictures cover
    u16 bar_x0, bar_x1, bar_y0, bar_y1: the bar in it, the rect's own pixels
    u16 count (3), u16 0
    per picture: u32 length, then that many bytes of zlib: the rect's XRGB
    pixels, row by row, laid on the ground
The pictures are setup.png's line and empty bar, update.png's, and bar.png's
full bar. The bar fills left to right on the landscape screen, which is from
the bottom of its rows up on the panel (turned counter-clockwise): bar_y1
first.

--light writes the Pixel 2's frames-light.bin instead of frames.bin, from
ZyperOS's Beard frames (design/tools/genboot.py --light, build/boot-frames-light):
the splash plays the one the card's Appearance asks for (ZyperOS's DESIGN.md
11.21).

    scripts/make-splash-frames.py --light path/to/build/boot-frames-light

With --brick too it writes the Brick's frames-brick-light.bin, from the same
Beard frames at their own 1024x768, for splash-fb.c:

    scripts/make-splash-frames.py --brick --light path/to/build/boot-frames-light

--r36s turns the Pixel's frames and first-start pictures back to the
landscape 640x480 they were scaled to, which is how the R36S's panel scans
(no quarter turn). Written under package/splash/r36s/. The bar then fills
left to right; splash.c does that when the bar is wider than it is tall.
The bar and the ground round the line come from each Pixel picture itself.
It writes package/splash/r36s/SOURCES, the sha256 of each Pixel file it read
and of each file it made, and --r36s-check (make check-splash-r36s) fails
when they differ: run --r36s again after the Pixel's art changes.

The Smart Pro's (--smartpro, smartpro/frames.bin) is the Brick's format at its
framebuffer's 1280x720: the animation at the launcher's own scale there (its
768-unit canvas on 720 rows, 0.9375), 960x720 in the middle, on the
animation's own ground beside it, the colour of the first frame's corner.
Zyper and the word are drawn in the middle of a flat ground, so this is the
animation as a 1368-unit canvas would draw it. ZyperOS's genboot.py
--smartpro draws its frames at that 960x720 already (build/boot-frames-
smartpro), so Zyper's pixel cells stay whole: the scale does nothing to them.

The Smart Pro S's (--smartpros, with --light for Beard's) is the Pixel's
format, for splash.c through its DRM display: the Smart Pro's picture
(960x720 in the middle of 1280x720, on the animation's own ground) turned 90
degrees counter-clockwise onto its 720x1280 panel as it scans, the way
ZyperOS draws there, into package/splash/smartpros/. --first-start-smartpros
turns genfirststart.py --panel 960x720's pictures (build/first-start-
smartpros) the same way, the bar filling down the panel as it fills left
to right on the turned picture.

    scripts/make-splash-frames.py --smartpros [path/to/zyperos-fly.mp4]
    scripts/make-splash-frames.py --smartpros --light [build/boot-frames-light]
    scripts/make-splash-frames.py --first-start-smartpros [build/first-start-smartpros]

The R36S Plus's (--r36splus, with --light for Beard's) is the Pixel's format,
for splash.c, at its 720x720 panel as it scans: the animation at the
launcher's own scale there (0.703 px a unit), 720x540 in the middle, on the
animation's own ground above and below it, as the launcher lays a one-piece
screen out on its 1024x1024 canvas. ZyperOS's genboot.py --r36splus draws
those 720x540 frames on whole cells of 5 (build/boot-frames-r36splus and
build/boot-frames-light-r36splus, the defaults here). They go in
package/splash/r36s/720x720/, the folder the R36S's card carries for the Plus
(splash.c takes the folder named for the mode the panel came up in,
src/paneldir.h). --first-start-r36splus writes that folder's first start
pictures the same way, from genfirststart.py --panel 720x540's
build/first-start-r36splus: landscape, the bar filling left to right.

    scripts/make-splash-frames.py --r36splus [build/boot-frames-r36splus]
    scripts/make-splash-frames.py --r36splus --light [build/boot-frames-light-r36splus]
    scripts/make-splash-frames.py --first-start-r36splus [build/first-start-r36splus]

The R46H's (--r46h, with --light for Beard's) is the same format at its 1024x768
panel as it scans: the animation at the launcher's own scale there (1:1), the
4:3 block the whole panel, no ground above or below it. ZyperOS's genboot.py
--r46h draws those frames on cells of 8 (build/boot-frames-r46h and
build/boot-frames-light-r46h, the defaults here). They go in
package/splash/r36s/1024x768/, the folder the R36S's card carries for the R46H.
--first-start-r46h writes that folder's first start pictures the same way,
from genfirststart.py --panel 1024x768's build/first-start-r46h.

    scripts/make-splash-frames.py --r46h [build/boot-frames-r46h]
    scripts/make-splash-frames.py --r46h --light [build/boot-frames-light-r46h]
    scripts/make-splash-frames.py --first-start-r46h [build/first-start-r46h]

The Brick's (--brick) is "TSPZ" instead, for splash-fb.c: the same header and
offsets, then per frame only the band of rows that changed from the frame
before (frame 0 whole), as u16 first row, u16 rows, u32 length, and that
many bytes of zlib: the band's XRGB pixels, each byte less the same byte of
the pixel to its left (as PNG's Sub filter does), so the wordmark costs one
frame and the bars' smooth fade compresses. Runs alone made the flyby 7.8 MB:
the fade has no two pixels alike.
"""
import os
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_VIDEO = os.path.expanduser("~/Developer/ZyperOS/res/boot/zyperos-fly.mp4")
PACKAGE = os.path.join(HERE, "..", "buildroot", "package", "splash")
DEFAULT_FIRST_START = os.path.expanduser("~/Developer/ZyperOS/res/boot/first-start")
FPS = 60
# The tree this script is in (plastron/scripts), whose build/ genboot.py and
# genfirststart.py draw the R36S Plus's into
TREE = os.path.normpath(os.path.join(HERE, "..", ".."))
# The other panels the R36S's card runs, by the flag that names each: the
# panel, and the 4:3 block's place on it (rows above it; none on a 4:3 panel)
PANELS = {"r36splus": (720, 720, 90), "r46h": (1024, 768, 0)}
# The Smart Pro S's: its 720x1280 panel as it scans, turned from the Smart
# Pro's 1280x720 picture, whose 960x720 animation sits SPS_PAD from its left
SPS_W, SPS_H, SPS_PAD = 720, 1280, 160
SPS_DIR = os.path.join(PACKAGE, "smartpros")


def main():
    args = sys.argv[1:]
    if args and args[0] == "--first-start":
        first_start(args[1] if len(args) > 1 else DEFAULT_FIRST_START)
        return
    if args and args[0] == "--r36s":
        r36s_landscape()
        return
    if args and args[0] == "--r36s-check":
        r36s_check()
        return
    for name in PANELS:
        if args and args[0] == "--first-start-" + name:
            first_start_panel(name, args[1] if len(args) > 1 else os.path.join(TREE, "build", "first-start-" + name))
            return
    if args and args[0] == "--first-start-smartpros":
        first_start_smartpros(args[1] if len(args) > 1 else os.path.join(TREE, "build", "first-start-smartpros"))
        return
    brick = "--brick" in args
    smartpro = "--smartpro" in args
    smartpros = "--smartpros" in args
    panel = next((n for n in PANELS if "--" + n in args), None)
    light = "--light" in args
    args = [a for a in args if a not in ["--brick", "--smartpro", "--smartpros", "--light"] + ["--" + n for n in PANELS]]
    video = args[0] if args else (
        os.path.join(TREE, "build", "boot-frames-light-" + panel if light else "boot-frames-" + panel) if panel
        else DEFAULT_VIDEO)
    fps = FPS
    loop = None
    if os.path.isdir(video) and os.path.exists(os.path.join(video, "loop.txt")):
        with open(os.path.join(video, "loop.txt")) as f:
            loop = int(f.read().split()[0])
    if brick:
        W, H, OUT = 1024, 768, os.path.join(PACKAGE, "frames-brick-light.bin" if light else "frames-brick.bin")
        vf = "fps=%d" % fps
    elif smartpros:
        W, H, OUT = SPS_W, SPS_H, os.path.join(SPS_DIR, "frames-light.bin" if light else "frames.bin")
        vf = "fps=%d,scale=960:720:flags=lanczos,pad=1280:720:%d:0:color=0x%s,transpose=2" % (
            fps, SPS_PAD, ground_of(video))
    elif smartpro:
        W, H, OUT = 1280, 720, os.path.join(PACKAGE, "smartpro", "frames.bin")
        vf = "fps=%d,scale=960:720:flags=lanczos,pad=1280:720:160:0:color=0x%s" % (fps, ground_of(video))
    elif panel:
        W, H, y = PANELS[panel]
        OUT = os.path.join(panel_dir(panel), "frames-light.bin" if light else "frames.bin")
        # genboot.py's frames are already the 4:3 block's size; any other size is scaled
        vf = "fps=%d,scale=%d:%d:flags=lanczos,pad=%d:%d:0:%d:color=0x%s" % (
            fps, W, H - 2 * y, W, H, y, ground_of(video))
    else:
        W, H, OUT = 480, 640, os.path.join(PACKAGE, "frames-light.bin" if light else "frames.bin")
        vf = "scale=640:480:flags=area,transpose=2,fps=%d" % fps
    source = ["-i", video]
    if os.path.isdir(video):
        source = ["-framerate", str(fps), "-start_number", "0",
                  "-i", os.path.join(video, "f%04d.png")]
    raw = subprocess.run(
        ["ffmpeg", "-v", "error"] + source + [
         "-vf", vf,
         "-f", "rawvideo", "-pix_fmt", "bgr0", "-"],
        check=True, stdout=subprocess.PIPE).stdout
    size = W * H * 4
    frames = [raw[i:i + size] for i in range(0, len(raw) - size + 1, size)]

    # Up to the first frame that is already the finished logo, then the last
    # frame itself. "Already" within a tolerance: the held frames differ by
    # the video's compression noise, at most 10 of 255 from frame 46 of
    # ZyperOS's earlier boot animation on (measured 2026-10-01), where the logo
    # still settling was off by up to 120.
    if loop is None:
        last = frames[-1]
        keep = len(frames) - 1
        while keep > 1 and max(abs(a - b) for a, b in zip(frames[keep - 1], last)) <= 12:
            keep -= 1
        frames = frames[:keep] + [last]
    elif not 0 < loop < len(frames):
        sys.exit("loop.txt: the loop starts at frame %d of %d" % (loop, len(frames)))

    if brick or smartpro:
        os.makedirs(os.path.dirname(OUT), exist_ok=True)
        write_bands(OUT, frames, W, H, fps)
    else:
        os.makedirs(os.path.dirname(OUT), exist_ok=True)
        write_bands(OUT, frames, W, H, fps, loop=len(frames) if loop is None else loop)


def ground_of(video):
    """The animation's ground: its first frame's top left pixel, RRGGBB. A
    2x2 crop, of which the first pixel: FFmpeg refuses a 1x1 one of a 4:2:0
    video, whose chroma comes in 2x2 blocks"""
    source = ["-i", os.path.join(video, "f0000.png")] if os.path.isdir(video) else ["-i", video]
    px = subprocess.run(["ffmpeg", "-v", "error"] + source + ["-frames:v", "1", "-vf", "crop=2:2:0:0",
                         "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                        check=True, stdout=subprocess.PIPE).stdout
    return "%02x%02x%02x" % (px[0], px[1], px[2])


def first_start(folder):
    """first-start.bin and first-start-light.bin from ZyperOS's
    design/illustrations/boot/first-start, and a pair for each language's folder in it (see
    the top)"""
    first_start_one(folder, folder, "dark", "first-start.bin")
    first_start_one(folder, os.path.join(folder, "light"), "light", "first-start-light.bin")
    for code in sorted(os.listdir(folder)):
        if code == "light" or not os.path.isfile(os.path.join(folder, code, "setup.png")):
            continue
        first_start_one(folder, os.path.join(folder, code), "dark", "first-start-%s.bin" % code,
                        os.path.join(folder, "bar.png"))
        first_start_one(folder, os.path.join(folder, "light", code), "light",
                        "first-start-light-%s.bin" % code, os.path.join(folder, "light", "bar.png"))


def first_start_one(folder, pics_dir, theme, name, bar_png=None):
    W, H = 480, 640
    geo = {}
    with open(os.path.join(folder, "first-start.txt")) as f:
        for line in f:
            w = line.split()
            if w and not w[0].startswith("#"):
                geo[w[0]] = [int(v) for v in w[1:]]
    ground = geo["ground." + theme]
    pics = []
    for pic in ("setup", "update", "bar"):
        path = bar_png if pic == "bar" and bar_png else os.path.join(pics_dir, pic + ".png")
        raw = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", path,
             "-vf", "transpose=2", "-f", "rawvideo", "-pix_fmt", "bgra", "-"],
            check=True, stdout=subprocess.PIPE).stdout
        if len(raw) != W * H * 4:
            sys.exit("%s.png: not 640x480" % pic)
        pics.append(raw)
    # The rect: every pixel any of them draws
    xs, ys = [], []
    for raw in pics:
        for y in range(H):
            row = raw[y * W * 4:(y + 1) * W * 4]
            hit = [x for x in range(W) if row[x * 4 + 3]]
            if hit:
                ys.append(y); xs += [hit[0], hit[-1]]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    # The bar, landscape (bx, by, bw, bh) on 640x480, turned counter-clockwise:
    # landscape x is the panel's row 639 - x, landscape y its column
    bx, by, bw, bh = geo["bar"]
    bar = (by - x0, by + bh - x0, 640 - (bx + bw) - y0, 640 - bx - y0)
    out = bytearray(b"TSPC" + struct.pack("<HHHH", x0, y0, x1 - x0, y1 - y0))
    out += struct.pack("<HHHHHH", *bar, len(pics), 0)
    for raw in pics:
        px = bytearray()
        for y in range(y0, y1):
            for x in range(x0, x1):
                b, g, r, a = raw[(y * W + x) * 4:(y * W + x) * 4 + 4]
                mix = lambda c, gr: (c * a + gr * (255 - a) + 127) // 255
                px += bytes((mix(b, ground[2]), mix(g, ground[1]), mix(r, ground[0]), 0))
        data = zlib.compress(bytes(px), 9)
        out += struct.pack("<I", len(data)) + data
    path = os.path.join(PACKAGE, name)
    with open(path, "wb") as f:
        f.write(out)
    print("%s: rect %d,%d %dx%d, bar cols %d-%d rows %d-%d, %d bytes" % (
        os.path.normpath(path), x0, y0, x1 - x0, y1 - y0, *bar, len(out)))


def sub_filter(band, stride):
    """Each byte less the same byte one pixel to the left (row starts kept)."""
    out = bytearray(band)
    for start in range(0, len(band), stride):
        row = band[start:start + stride]
        for i in range(4, stride):
            out[start + i] = (row[i] - row[i - 4]) & 0xff
    return bytes(out)


def band(f, prev, w, h):
    """The rows of f that differ from prev (all of them with no prev), packed:
    u16 first row, u16 rows, u32 length, then the Sub-filtered rows, zlib'd."""
    stride = w * 4
    if prev is None:
        first, rows = 0, h
    else:
        changed = [y for y in range(h)
                   if f[y * stride:(y + 1) * stride] != prev[y * stride:(y + 1) * stride]]
        first, rows = (changed[0], changed[-1] - changed[0] + 1) if changed else (0, 0)
    rowsdata = bytes(f[first * stride:(first + rows) * stride])
    data = zlib.compress(sub_filter(rowsdata, stride), 9) if rows else b""
    return struct.pack("<HHI", first, rows, len(data)) + data


def undo_sub(band, stride):
    band = bytearray(band)
    for start in range(0, len(band), stride):
        for i in range(4, stride):
            band[start + i] = (band[start + i] + band[start + i - 4]) & 0xff
    return bytes(band)


def panel_dir(name):
    """package/splash/r36s/<w>x<h>: the folder the R36S's card carries for
    the handheld that PANELS' flag names"""
    w, h, _ = PANELS[name]
    return os.path.join(PACKAGE, "r36s", "%dx%d" % (w, h))


def first_start_panel(name, folder):
    """package/splash/r36s/<w>x<h>/first-start*.bin: genfirststart.py --panel
    720x540's (1024x768's) pictures, landscape as the panel scans, in the 4:3
    block's place in the middle of a taller panel (the whole of a 4:3 one),
    every language and both themes, as first_start() makes the Pixel's"""
    pairs = [("", "dark", "first-start.bin", None), ("light", "light", "first-start-light.bin", None)]
    for code in sorted(os.listdir(folder)):
        if code != "light" and os.path.isfile(os.path.join(folder, code, "setup.png")):
            pairs.append((code, "dark", "first-start-%s.bin" % code, os.path.join(folder, "bar.png")))
            pairs.append((os.path.join("light", code), "light", "first-start-light-%s.bin" % code,
                          os.path.join(folder, "light", "bar.png")))
    out = panel_dir(name)
    os.makedirs(out, exist_ok=True)
    for sub, theme, file, bar_png in pairs:
        first_start_landscape(name, folder, os.path.join(folder, sub), theme, os.path.join(out, file), bar_png)


def first_start_landscape(name, folder, pics_dir, theme, out_path, bar_png=None):
    """One TSPC file for a panel that scans landscape (no turn): the
    pictures' rect moved down by the 4:3 block's place onto the panel"""
    PW, PH, PY = PANELS[name]
    W, H = PW, PH - 2 * PY
    geo = {}
    with open(os.path.join(folder, "first-start.txt")) as f:
        for line in f:
            w = line.split()
            if w and not w[0].startswith("#"):
                geo[w[0]] = [int(v) for v in w[1:]]
    ground = geo["ground." + theme]
    pics = []
    for pic in ("setup", "update", "bar"):
        path = bar_png if pic == "bar" and bar_png else os.path.join(pics_dir, pic + ".png")
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "rawvideo", "-pix_fmt", "bgra", "-"],
                             check=True, stdout=subprocess.PIPE).stdout
        if len(raw) != W * H * 4:
            sys.exit("%s: not %dx%d" % (path, W, H))
        pics.append(raw)
    xs, ys = [], []
    for raw in pics:
        for y in range(H):
            row = raw[y * W * 4:(y + 1) * W * 4]
            hit = [x for x in range(W) if row[x * 4 + 3]]
            if hit:
                ys.append(y)
                xs += [hit[0], hit[-1]]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    bx, by, bw, bh = geo["bar"]
    bar = (bx - x0, bx + bw - x0, by - y0, by + bh - y0)
    if not (0 <= bar[0] < bar[1] <= x1 - x0 and 0 <= bar[2] < bar[3] <= y1 - y0):
        sys.exit("%s: bar %s outside the rect" % (out_path, bar))
    out = bytearray(b"TSPC" + struct.pack("<HHHH", x0, y0 + PY, x1 - x0, y1 - y0))
    out += struct.pack("<HHHHHH", *bar, len(pics), 0)
    for raw in pics:
        px = bytearray()
        for y in range(y0, y1):
            for x in range(x0, x1):
                b, g, r, a = raw[(y * W + x) * 4:(y * W + x) * 4 + 4]
                mix = lambda c, gr: (c * a + gr * (255 - a) + 127) // 255
                px += bytes((mix(b, ground[2]), mix(g, ground[1]), mix(r, ground[0]), 0))
        data = zlib.compress(bytes(px), 9)
        out += struct.pack("<I", len(data)) + data
    with open(out_path, "wb") as f:
        f.write(out)
    print("%s: rect %d,%d %dx%d, bar %d-%d x %d-%d, %d bytes" % (
        os.path.normpath(out_path), x0, y0 + PY, x1 - x0, y1 - y0, *bar, len(out)))


def first_start_smartpros(folder):
    """package/splash/smartpros/first-start*.bin: genfirststart.py --panel
    960x720's pictures, in the middle of the Smart Pro's 1280x720 picture,
    turned counter-clockwise onto the Smart Pro S's 720x1280 panel, every
    language and both themes, as first_start() makes the Pixel's"""
    pairs = [("", "dark", "first-start.bin", None), ("light", "light", "first-start-light.bin", None)]
    for code in sorted(os.listdir(folder)):
        if code != "light" and os.path.isfile(os.path.join(folder, code, "setup.png")):
            pairs.append((code, "dark", "first-start-%s.bin" % code, os.path.join(folder, "bar.png")))
            pairs.append((os.path.join("light", code), "light", "first-start-light-%s.bin" % code,
                          os.path.join(folder, "light", "bar.png")))
    os.makedirs(SPS_DIR, exist_ok=True)
    for sub, theme, name, bar_png in pairs:
        first_start_turned(folder, os.path.join(folder, sub), theme, os.path.join(SPS_DIR, name), bar_png)


def first_start_turned(folder, pics_dir, theme, out_path, bar_png=None):
    """One TSPC file for the Smart Pro S's turned panel: each 960x720
    picture padded to 1280x720 at SPS_PAD and turned 90 degrees
    counter-clockwise (landscape x is the panel's row 1279 - x, landscape y
    its column), as first_start_one() turns the Pixel's"""
    W, H, LW = SPS_W, SPS_H, SPS_H
    geo = {}
    with open(os.path.join(folder, "first-start.txt")) as f:
        for line in f:
            w = line.split()
            if w and not w[0].startswith("#"):
                geo[w[0]] = [int(v) for v in w[1:]]
    ground = geo["ground." + theme]
    pics = []
    for pic in ("setup", "update", "bar"):
        path = bar_png if pic == "bar" and bar_png else os.path.join(pics_dir, pic + ".png")
        raw = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", path,
             "-vf", "format=rgba,pad=%d:%d:%d:0:color=black@0,transpose=2" % (LW, W, SPS_PAD),
             "-f", "rawvideo", "-pix_fmt", "bgra", "-"],
            check=True, stdout=subprocess.PIPE).stdout
        if len(raw) != W * H * 4:
            sys.exit("%s.png: not 960x720" % pic)
        pics.append(raw)
    xs, ys = [], []
    for raw in pics:
        for y in range(H):
            row = raw[y * W * 4:(y + 1) * W * 4]
            hit = [x for x in range(W) if row[x * 4 + 3]]
            if hit:
                ys.append(y); xs += [hit[0], hit[-1]]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    bx, by, bw, bh = geo["bar"]
    bx += SPS_PAD
    bar = (by - x0, by + bh - x0, LW - (bx + bw) - y0, LW - bx - y0)
    out = bytearray(b"TSPC" + struct.pack("<HHHH", x0, y0, x1 - x0, y1 - y0))
    out += struct.pack("<HHHHHH", *bar, len(pics), 0)
    for raw in pics:
        px = bytearray()
        for y in range(y0, y1):
            for x in range(x0, x1):
                b, g, r, a = raw[(y * W + x) * 4:(y * W + x) * 4 + 4]
                mix = lambda c, gr: (c * a + gr * (255 - a) + 127) // 255
                px += bytes((mix(b, ground[2]), mix(g, ground[1]), mix(r, ground[0]), 0))
        data = zlib.compress(bytes(px), 9)
        out += struct.pack("<I", len(data)) + data
    with open(out_path, "wb") as f:
        f.write(out)
    print("%s: rect %d,%d %dx%d, bar cols %d-%d rows %d-%d, %d bytes" % (
        os.path.normpath(out_path), x0, y0, x1 - x0, y1 - y0, *bar, len(out)))


def read_frames(path):
    """The Pixel's TSPY file, every frame whole."""
    data = open(path, "rb").read()
    magic, w, h, count, fps, loop, _pad = struct.unpack_from("<4sHHHHHH", data, 0)
    if magic != b"TSPY":
        sys.exit("%s: not the Pixel's frames" % path)
    offsets = struct.unpack_from("<%dI" % (count + 1), data, 16)
    stride = w * 4
    frames, prev = [], bytearray(h * stride)
    for i in range(count):
        at = offsets[i]
        first, rows, length = struct.unpack_from("<HHI", data, at)
        if rows:
            raw = undo_sub(zlib.decompress(data[at + 8:at + 8 + length]), stride)
            prev[first * stride:(first + rows) * stride] = raw
        frames.append(bytes(prev))
    return w, h, fps, loop, frames


def turn_landscape(frame, pw, ph):
    """Undo the Pixel's 90 degree counter-clockwise turn: 480x640 back to 640x480."""
    lw, lh = ph, pw
    out = bytearray(lw * lh * 4)
    for py in range(ph):
        for px in range(pw):
            src = (py * pw + px) * 4
            lx, ly = (lw - 1) - py, px
            dst = (ly * lw + lx) * 4
            out[dst:dst + 4] = frame[src:src + 4]
    return bytes(out)


def read_first(path):
    data = open(path, "rb").read()
    if data[:4] != b"TSPC":
        sys.exit("%s: not a first-start picture" % path)
    x, y, w, h, bx0, bx1, by0, by1, count, _pad = struct.unpack_from("<10H", data, 4)
    read_first.bar = (bx0, bx1, by0, by1)
    at, pics = 24, []
    for _ in range(count):
        length = struct.unpack_from("<I", data, at)[0]
        at += 4
        pics.append(zlib.decompress(data[at:at + length]))
        at += length
    return x, y, w, h, pics


def r36s_landscape():
    """package/splash/r36s/: the Pixel's boot pictures on a 640x480 panel."""
    out_dir = os.path.join(PACKAGE, "r36s")
    os.makedirs(out_dir, exist_ok=True)
    for src, name in (("frames.bin", "frames.bin"), ("frames-light.bin", "frames-light.bin")):
        w, h, fps, loop, frames = read_frames(os.path.join(PACKAGE, src))
        if (w, h) != (480, 640):
            sys.exit("%s: expected 480x640, got %dx%d" % (src, w, h))
        turned = [turn_landscape(f, w, h) for f in frames]
        write_bands(os.path.join(out_dir, name), turned, 640, 480, fps, loop=loop)
    for name in r36s_first_starts():
        x, y, w, h, pics = read_first(os.path.join(PACKAGE, name))
        # The bar where the Pixel's picture has it, turned back: its rect's
        # rows y.. on the portrait panel are the landscape screen's columns
        # from the right, its columns x.. the landscape's rows
        bx0, bx1, by0, by1 = read_first.bar
        bar = (640 - y - by1, x + bx0, by1 - by0, bx1 - bx0)
        # The ground round the line: the picture's own corner, which the
        # Pixel's rect starts on (dark or light, the theme's)
        ground = bytes(pics[0][:3]) + b"\0"
        turned = []
        for pic in pics:
            full = bytearray(ground * (480 * 640))
            stride = w * 4
            for row in range(h):
                src = row * stride
                dst = ((y + row) * 480 + x) * 4
                full[dst:dst + stride] = pic[src:src + stride]
            turned.append(turn_landscape(bytes(full), 480, 640))
        xs, ys = [], []
        for raw in turned:
            for yy in range(480):
                row = raw[yy * 640 * 4:(yy + 1) * 640 * 4]
                hit = [xx for xx in range(640) if row[xx * 4:xx * 4 + 3] != ground[:3]]
                if hit:
                    ys.append(yy)
                    xs += [hit[0], hit[-1]]
        x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
        bx, by, bw, bh = bar
        local = (bx - x0, bx + bw - x0, by - y0, by + bh - y0)
        if not (0 <= local[0] < local[1] <= x1 - x0 and 0 <= local[2] < local[3] <= y1 - y0):
            sys.exit("%s: bar %s outside the rect %d,%d %dx%d" % (name, local, x0, y0, x1 - x0, y1 - y0))
        out = bytearray(b"TSPC" + struct.pack("<HHHH", x0, y0, x1 - x0, y1 - y0))
        out += struct.pack("<HHHHHH", *local, len(turned), 0)
        rw, rh = x1 - x0, y1 - y0
        for raw in turned:
            px = bytearray()
            for yy in range(y0, y1):
                px += raw[(yy * 640 + x0) * 4:(yy * 640 + x1) * 4]
            if len(px) != rw * rh * 4:
                sys.exit("%s: rect size" % name)
            data = zlib.compress(bytes(px), 9)
            out += struct.pack("<I", len(data)) + data
        dest = os.path.join(out_dir, name)
        with open(dest, "wb") as f:
            f.write(out)
        print("%s: rect %d,%d %dx%d, bar %d-%d x %d-%d, %d bytes" % (
            os.path.normpath(dest), x0, y0, rw, rh, *local, len(out)))
    with open(os.path.join(out_dir, "SOURCES"), "w") as f:
        f.write(r36s_sources())
    print("%s: the Pixel's files these were made from" % os.path.join(out_dir, "SOURCES"))


def r36s_first_starts():
    return [n for n in sorted(os.listdir(PACKAGE)) if n.startswith("first-start") and n.endswith(".bin")]


def r36s_sources():
    """package/splash/r36s/SOURCES: the sha256 of each of the Pixel's files
    the R36S's are made from, so a change to the Pixel's art shows them
    stale (--r36s-check, make check-splash-r36s)"""
    import hashlib
    lines = ["# The Pixel 2's files package/splash/r36s/ was made from",
             "# (scripts/make-splash-frames.py --r36s writes this)"]
    names = ["frames.bin", "frames-light.bin"] + r36s_first_starts()
    for name in names:
        with open(os.path.join(PACKAGE, name), "rb") as f:
            lines.append("%s  %s" % (hashlib.sha256(f.read()).hexdigest(), name))
    lines.append("# And what it made from them, package/splash/r36s/")
    for name in names:
        try:
            with open(os.path.join(PACKAGE, "r36s", name), "rb") as f:
                lines.append("%s  r36s/%s" % (hashlib.sha256(f.read()).hexdigest(), name))
        except OSError:
            lines.append("missing  r36s/%s" % name)
    return "\n".join(lines) + "\n"


def r36s_check():
    """Fails when the R36S's pictures are not the Pixel's of now: a Pixel file
    changed, added or gone since --r36s made them, or one of the R36S's
    changed or missing"""
    out_dir = os.path.join(PACKAGE, "r36s")
    try:
        kept = open(os.path.join(out_dir, "SOURCES")).read()
    except OSError:
        sys.exit("check-splash-r36s: package/splash/r36s/SOURCES is missing")
    now = r36s_sources()
    if kept != now:
        old = set(kept.splitlines()) - set(now.splitlines())
        new = set(now.splitlines()) - set(kept.splitlines())
        for line in sorted(old | new):
            print("check-splash-r36s: %s %s" % ("was" if line in old else "now", line))
        sys.exit("check-splash-r36s: the R36S's boot pictures are stale against the Pixel 2's;"
                 " run python3 plastron/scripts/make-splash-frames.py --r36s")
    print("check-splash-r36s: the R36S's %d boot pictures are the Pixel 2's of now" % (2 + len(r36s_first_starts())))


def write_bands(out_path, frames, w, h, fps, loop=None):
    """The Brick's "TSPZ" with loop None, else the Pixel's "TSPY": the same
    bands, with the loop's first frame in the header and the band from the
    last frame back to it after the rest."""
    frames = [bytearray(f) for f in frames]
    for f in frames:
        f[3::4] = b"\xff" * (len(f) // 4)      # opaque: the display blends by alpha
    encoded = [band(f, frames[n - 1] if n else None, w, h) for n, f in enumerate(frames)]
    if loop is None:
        header = struct.pack("<4sHHHH", b"TSPZ", w, h, len(encoded), fps)
    else:
        header = struct.pack("<4sHHHHHH", b"TSPY", w, h, len(encoded), fps, loop, 0)
        encoded.append(band(frames[loop], frames[-1], w, h) if loop < len(frames)
                       else struct.pack("<HHI", 0, 0, 0))
    offset = len(header) + 4 * len(encoded)
    table = bytearray()
    for e in encoded:
        table += struct.pack("<I", offset)
        offset += len(e)
    with open(out_path, "wb") as out:
        out.write(header + table + b"".join(encoded))
    print("%s: %d frames%s, changed bands only, %.2f MB" % (
        os.path.relpath(out_path), len(frames),
        ", looping from %d" % loop if loop is not None and loop < len(frames) else "",
        offset / 1e6))


if __name__ == "__main__":
    main()
