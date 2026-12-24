#!/usr/bin/env python3
"""Prove src/zypermark.h is what design/tools/zyperdef.py says.

zyperdef.py is the definition and the generators import it, but
src/zyperhead.c cannot: it is C. So design/tools/genzyper.py writes the head's
shapes out, src/zypermark.h, and that file is a copy that can go stale the
moment someone edits the definition and forgets to rerun the generator. The
failure is silent otherwise: the README and the boot animation would show
one Zyper and the menu another. (That the C makes the definition's cells from
them, cell for cell, is tools/zyperhead-check.c's.)

So the check regenerates the header in memory and compares. No PIL needed,
which is why zyperdef.py imports only the standard library: this runs from
`make check` on a machine with nothing installed.

The shelf's heart is still hand-copied in C, from the heart of
tools/markdef.py, which is gone with the marks it drew. This compared
UI_CYAN_* in src/ui.h and MENU_ACCENT in src/main.c with its CYAN as well,
until cyan left the system with DESIGN.md (3.3): the launcher's colors are
the theme's roles now, read from src/design.h, and there is no cyan in them
to compare.

What it compares instead is the one color the mark and the launcher share:
Zyper is drawn on the ground, his eyes and nose knocked out in it, so
zyperdef.BG is Salt & Pepper's **ground** in design/tools/designdef.py, the table
src/design.h is written from. The boot splash and the power-off screen are
his ground and not a theme's; a ground that moved in the tokens without him
would put a seam around the mark at the moment the shelf comes up.

Exits non-zero and prints what drifted. No output when everything agrees.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "design", "tools"))
import zyperdef as z  # noqa: E402
import designdef as d  # noqa: E402

DRAW = os.path.join(ROOT, "src", "zyperdraw.c")
HDR = os.path.join(ROOT, "src", "zypermark.h")
RIG = os.path.join(ROOT, "src", "zyperrig.c")


def defines(text):
    out = {}
    for line in text.splitlines():
        p = line.split()
        if len(p) >= 3 and p[0] == "#define":
            out[p[1]] = float(p[2].rstrip("f"))
    return out


# A number in the header: the shapes are written to the last bit (%r), so
# the C makes the cells the definition does from the same points
NUM = re.compile(r"-?[0-9]+\.[0-9]+(?:e[-+]?[0-9]+)?")


def same_header(have, want):
    """The header as the definition writes it here. Its points come from
    math.cos and math.sin, whose last bit is the C library's: macOS's and
    glibc's differ there (16 cos 126 degrees ends ...186 on one and ...193 on
    the other), so a header written on one computer is the definition's on
    the other to that bit. The text matches but for its numbers, and each
    number to a billionth of itself."""
    if have is None or NUM.sub("#", have) != NUM.sub("#", want):
        return False
    return all(abs(float(a) - float(b)) <= 1e-9 * max(1.0, abs(float(b)))
               for a, b in zip(NUM.findall(have), NUM.findall(want)))


def main():
    bad = []

    want = z.c_header()
    try:
        have = open(HDR).read()
    except OSError:
        have = None
    if not same_header(have, want):
        bad.append("src/zypermark.h is not what design/tools/zyperdef.py draws: "
                   "run python3 design/tools/genzyper.py")

    ground = {role: dict(zip(d.THEMES, v)) for role, *v in d.COLORS}["ground"]
    if tuple(z.BG) != d.rgb(ground["dark"]):
        bad.append("zyperdef.BG is %s but Salt & Pepper's ground in "
                   "design/tools/designdef.py is %s: they are one color"
                   % ("#%02x%02x%02x" % tuple(z.BG), "#" + ground["dark"]))

    # The menu's rig rests at the definition's tilt; it cannot include the
    # header, which holds his vertices
    rig = open(RIG).read()
    m = re.search(r"#define REST_TILT\s+(-?[0-9.]+)f", rig)
    if not m or float(m.group(1)) != z.TILT:
        bad.append("src/zyperrig.c's REST_TILT is %s but design/tools/zyperdef.py's TILT is %g: "
                   "they are one tilt" % (m.group(1) if m else "missing", z.TILT))

    src = open(DRAW).read()
    if "draw_zyper" not in src:
        bad.append("src/zyperdraw.c does not draw Zyper (no draw_zyper)")

    for b in bad:
        print("checkmark:", b, file=sys.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
