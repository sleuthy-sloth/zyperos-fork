#!/usr/bin/env python3
"""Zyper from the side, for the web: design/illustrations/zyper-side/*.png.

The launcher draws his whole body in C (src/zyperbody.c, Try It's hero), so
this compiles that very file and writes the poses the site and the Board
show, each a strip of frames side by side with a pixel for a cell. A page
shows a strip at whole multiples of its size with image-rendering: pixelated,
so it is sharp on any screen.

    walk   walking, 12 frames, one for each cell the ground goes by
    run    running, 26 frames, one for each cell the ground goes by: a paw goes
           10.45 cells back while it is down, 0.4 of a step (RUN's reach there)
    stand  standing, his tail wagging, 8 frames
    fly    flying in his cape, 6 frames of its ripple

His cape is the accent the player chose; here it is ZyperOS's lime, with the
lining mixed from it as src/stickcal_screen.c does.

    design/tools/genzyperside.py [--check]

Needs Pillow and a C compiler (CC=, else cc).
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "design/illustrations/zyper-side"
ACCENT = 0xBEF23C
PROGRAM = r"""
#include <stdio.h>
#include "zyper.h"
static void put(const zy_body_pose *p, unsigned now)
{
	static uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
	zy_body(p, now, c);
	zy_outline(&c[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	fwrite(c, 1, sizeof c, stdout);
}
int main(void)
{
	int i;
	for (i = 1; i < ZY_COLORS; i++) printf("%06x ", (unsigned)zy_rgb[i]);
	printf("%d %d\n", ZY_BODY_COLS, ZY_BODY_ROWS);
	/* A whole step is 2 of phase; the wag and the ripple go by the clock */
	for (i = 0; i < ZY_WALK_CELLS; i++) put(&(zy_body_pose){ .phase = i * 2.0f / ZY_WALK_CELLS, .gait = ZY_BODY_WALK, .squash = 1, .pant = 0.8f, .wag = 0.6f }, (unsigned)(i * 285.6f / ZY_WALK_CELLS));
	for (i = 0; i < 26; i++) put(&(zy_body_pose){ .phase = i * 2.0f / 26, .gait = ZY_BODY_RUN, .squash = 1, .ear = 0.4f, .pant = 1, .wag = 0.6f }, (unsigned)(i * 285.6f / 26));
	for (i = 0; i < 8; i++) put(&(zy_body_pose){ .gait = ZY_BODY_STAND, .squash = 1, .pitch = 0.2f, .wag = 1, .pant = 0.8f }, (unsigned)(i * 285.6f / 8));
	for (i = 0; i < 6; i++) put(&(zy_body_pose){ .squash = 1, .pitch = 0.3f, .ear = 1, .pant = 0.8f, .fly = 1, .rock = -0.35f, .cape = 1, .cape_fly = 1 }, (unsigned)(i * 166.7f / 6));
	return 0;
}
"""
STRIPS = (("walk", 12), ("run", 26), ("stand", 8), ("fly", 6))


def strips():
    with tempfile.TemporaryDirectory() as tmp:
        main, exe = Path(tmp) / "side.c", Path(tmp) / "side"
        main.write_text(PROGRAM)
        subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-ffp-contract=off", "-I", str(ROOT / "src"), str(main),
                        str(ROOT / "src/zyperbody.c"), str(ROOT / "src/zyperhead.c"), "-lm", "-o", str(exe)], check=True)
        data = subprocess.run([str(exe)], check=True, stdout=subprocess.PIPE).stdout
    head, data = data.split(b"\n", 1)
    *rgb, w, h = head.decode().split()
    w, h = int(w), int(h)
    rgb = [int(v, 16) for v in rgb]
    edge = rgb[6]  # ZY_OUT
    rgb[8] = ACCENT
    rgb[9] = sum(((ACCENT >> s & 255) * 11 + (edge >> s & 255) * 9) // 20 << s for s in (16, 8, 0))
    colors = [(0, 0, 0, 0)] + [(v >> 16, v >> 8 & 255, v & 255, 255) for v in rgb]
    at = 0
    for name, n in STRIPS:
        frames = []
        for _ in range(n):
            im = Image.new("RGBA", (w, h))
            im.putdata([colors[c] for c in data[at:at + w * h]])
            frames.append(im)
            at += w * h
        # One box for all of a strip's frames, so he keeps his place
        boxes = [f.getbbox() for f in frames]
        box = (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))
        bw = box[2] - box[0]
        strip = Image.new("RGBA", (bw * n, box[3] - box[1]))
        for i, f in enumerate(frames):
            strip.paste(f.crop(box), (i * bw, 0))
        yield name, n, strip


def main():
    check = "--check" in sys.argv[1:]
    bad = 0
    for name, n, im in strips():
        path = OUT / (name + ".png")
        if check:
            if not path.exists() or Image.open(path).convert("RGBA").tobytes() != im.tobytes():
                print("genzyperside: %s is not what src/zyperbody.c draws" % path.relative_to(ROOT), file=sys.stderr)
                bad = 1
        else:
            OUT.mkdir(parents=True, exist_ok=True)
            im.save(path, optimize=True)
            print("%s: %d frames of %d x %d" % (name, n, im.width // n, im.height))
    return bad


if __name__ == "__main__":
    sys.exit(main())
