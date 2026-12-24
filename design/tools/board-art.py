#!/usr/bin/env python3
"""The Board's pixel scenes, from design/pixel/ (design/tools/pixelart.py reads it).

Zyper's head is res/web/zyper.svg as design/tools/genzyper.py draws it; the things
beside him are design/pixel/things/, each with the one cell of outline round it
that he has (DESIGN.md 10.1). Writes:

    portal/public/board/dev-art.svg     For developers: Zyper at his laptop
    portal/public/board/letter.svg      the envelope Zyper brings on "Check your
                                        email" (things/step-new)
    portal/public/board/rank-*.svg      each rank's mark (design/pixel/ranks/):
                                        pup, barker, fetcher, tracker, guard,
                                        leader
    portal/public/board/mail-*.png      the Board's emails (portal/src/letter.js):
                                        the five steps of an item at 12 px a cell,
                                        shown at 4, and Zyper at 9, shown at 3:
                                        whole pixels at 1x and 3x
The blog's five steps of an item (new, board, progress, test, released) are
design/tools/export.py's (design/export/web/things/step-*.png), with the rest
of the pixel art at every size.

    python3 design/tools/board-art.py            write them
    python3 design/tools/board-art.py --check    fail if what is written is stale

Run it again after a sprite or Zyper's head changes, and commit what it
writes.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pixelart as px  # noqa: E402

ROOT = px.ROOT
# The ranks in order, as RANKS in portal/src/bones.js
RANK_ART = ("pup", "barker", "fetcher", "tracker", "guard", "leader")
# The five steps of an item, in the emails
STEPS = ("new", "board", "progress", "test", "released")


def zyper():
    """Zyper's head as rows of palette letters: zyper.svg's paths are whole cells."""
    text = (ROOT / "res/web/zyper.svg").read_text()
    w, h = map(int, re.search(r'viewBox="0 0 (\d+) (\d+)"', text).groups())
    letter = {v.lower(): k for k, v in px.palette().items() if v and v.startswith("#")}
    c = [["."] * w for _ in range(h)]
    for fill, d in re.findall(r'<path fill="(#[0-9A-Fa-f]{6})" d="([^"]+)"', text):
        if fill.lower() not in letter:
            raise SystemExit(f"board-art: Zyper's {fill} is not in design/pixel/palette.txt")
        for x, y, n in re.findall(r"M(\d+) (\d+)h(\d+)", d):
            for i in range(int(n)):
                c[int(y)][int(x) + i] = letter[fill.lower()]
    return ["".join(r) for r in c]


def outputs():
    dev = px.place(61, 29, [(zyper(), 0, 0), (px.outlined(px.load("things/laptop")), 29, 8)])
    yield ROOT / "portal/public/board/dev-art.svg", px.svg(dev).encode()
    yield ROOT / "portal/public/board/letter.svg", px.svg(px.outlined(px.load("things/step-new"))).encode()
    for name in RANK_ART:
        yield ROOT / f"portal/public/board/rank-{name}.svg", px.svg(px.outlined(px.load(f"ranks/{name}"))).encode()
    for name in STEPS:
        yield ROOT / f"portal/public/board/mail-{name}.png", px.png(px.outlined(px.load(f"things/step-{name}")), 12)
    yield ROOT / "portal/public/board/mail-zyper.png", px.png(zyper(), 9)


def main():
    check = "--check" in sys.argv
    stale = []
    for path, data in outputs():
        if check:
            if not path.is_file() or path.read_bytes() != data:
                stale.append(str(path.relative_to(ROOT)))
        else:
            path.write_bytes(data)
    if stale:
        raise SystemExit("board-art: stale, run design/tools/board-art.py: " + ", ".join(stale))
    print("board-art: " + ("up to date" if check else "dev-art.svg, the ranks' marks and the emails' mail-*.png"))


if __name__ == "__main__":
    main()
