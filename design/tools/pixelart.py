#!/usr/bin/env python3
"""ZyperOS's pixel art, read from design/pixel/ (its README says the format).

One place for every sprite drawn on cells, so the launcher, the website, the
Board and the blog draw the same bug, the same bone, the same laptop. This
module reads a sprite and its palette and writes it out for each of them:

    load("glyphs/bug")          the rows, as strings of palette letters
    outlined(rows)              the rows with one cell of outline round them
    svg(rows) / png(rows, n)    an SVG on whole cells, or a PNG of n px a cell
    c_header(names, guard)      a C header of the rows, for the launcher

    python3 design/tools/pixelart.py c glyphs/bug things/laptop > src/foo.h
    python3 design/tools/pixelart.py svg things/laptop --outline > laptop.svg
    python3 design/tools/pixelart.py clock > src/clockart.h
    python3 design/tools/pixelart.py clock-rules > src/clockrules.h

Colors named in capitals in palette.txt are Zyper's own (design/tools/zyperdef.py),
so his head and the things beside him stay one palette. Python's standard
library only.
"""
import importlib.util
import re
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PIXEL = ROOT / "design/pixel"


def _zyperdef():
    spec = importlib.util.spec_from_file_location("zyperdef", ROOT / "design/tools/zyperdef.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def palette():
    """letter -> "#rrggbb", "text" or "text55" (one-color art), None for empty."""
    zd = _zyperdef()
    out = {}
    for line in (PIXEL / "palette.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        letter, color = line.split()[:2]
        if color == "none":
            out[letter] = None
        elif color.startswith("#") or color.startswith("text"):
            out[letter] = color
        else:
            out[letter] = "#%02X%02X%02X" % getattr(zd, color)
    return out


def load(name):
    """A sprite's rows, every row as wide as the widest; lines from # are notes."""
    rows = [r for r in (PIXEL / f"{name}.txt").read_text().splitlines() if r and not r.startswith("#")]
    w = max(len(r) for r in rows)
    pal = palette()
    for r in rows:
        bad = set(r) - set(pal)
        if bad:
            raise SystemExit(f"pixelart: {name} uses {''.join(sorted(bad))}, which palette.txt has no color for")
    return [r.ljust(w, ".") for r in rows]


def outlined(rows):
    """One cell of outline (k) round the thing, a cell of margin added for it."""
    w = len(rows[0]) + 2
    g = ["." * w] + ["." + r + "." for r in rows] + ["." * w]
    h = len(g)
    out = [list(r) for r in g]
    for y in range(h):
        for x in range(w):
            if g[y][x] == "." and any(0 <= y + dy < h and 0 <= x + dx < w and g[y + dy][x + dx] not in ".k"
                                      for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                out[y][x] = "k"
    return ["".join(r) for r in out]


def place(w, h, parts):
    """A scene: parts are (rows, x, y), later ones over earlier ones."""
    c = [["."] * w for _ in range(h)]
    for rows, ox, oy in parts:
        for y, r in enumerate(rows):
            for x, v in enumerate(r):
                if v != ".":
                    c[oy + y][ox + x] = v
    return ["".join(r) for r in c]


def _fill(v, pal):
    color = pal[v]
    if color == "text":
        return 'fill="currentColor"'
    if color == "text55":
        return 'fill="currentColor" fill-opacity=".55"'
    return f'fill="{color}"'


def svg(rows, extra=' aria-hidden="true"'):
    """Whole-cell rectangles, one path a color, crisp at any whole-cell size."""
    pal = palette()
    h, w = len(rows), len(rows[0])
    by = {}
    for y, r in enumerate(rows):
        for m in re.finditer(r"([^.])\1*", r):
            n = len(m.group(0))
            by.setdefault(m.group(1), []).append(f"M{m.start()} {y}h{n}v1h-{n}z")
    paths = "".join(f'<path {_fill(v, pal)} d="{"".join(d)}"/>' for v, d in by.items())
    return (f'<svg viewBox="0 0 {w} {h}" xmlns="http://www.w3.org/2000/svg" '
            f'shape-rendering="crispEdges"{extra}>{paths}</svg>\n')


def png(rows, cell, ink=None):
    """A transparent PNG, cell px a cell. One-color art has no color of its own:
    only with `ink`, an "#rrggbb" its cells are drawn in (its shaded edge at 55%
    alpha), for a mask a page colors as it likes."""
    pal = palette()
    raw = bytearray()
    for r in rows:
        line = bytearray()
        for v in r:
            color = pal[v]
            if color is None:
                line += b"\0\0\0\0" * cell
            elif color.startswith("text"):
                if ink is None:
                    raise SystemExit("pixelart: one-color art takes the text's color: draw it as SVG")
                alpha = 255 if color == "text" else 140
                line += bytes((int(ink[1:3], 16), int(ink[3:5], 16), int(ink[5:7], 16), alpha)) * cell
            else:
                line += bytes((int(color[1:3], 16), int(color[3:5], 16), int(color[5:7], 16), 255)) * cell
        for _ in range(cell):
            raw += b"\0" + line

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    w, h = len(rows[0]) * cell, len(rows) * cell
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def c_header(names, guard="ZYPEROS_PIXELART_H"):
    """The sprites as C: each a row-string array, and the palette as 0xRRGGBB
    (one-color art's letters as -1, the text's color, and -2, it at 55%)."""
    pal = palette()
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */",
           "/* GENERATED by design/tools/pixelart.py from design/pixel/: edit the sprites there. */",
           f"#ifndef {guard}", f"#define {guard}", ""]
    out.append("static const struct { char letter; long rgb; } PIXEL_PALETTE[] = {")
    for k, v in pal.items():
        if v is None:
            continue
        rgb = "-1" if v == "text" else "-2" if v == "text55" else "0x" + v[1:]
        out.append(f"\t{{'{k}', {rgb}}},")
    out += ["};", ""]
    for name in names:
        rows = load(name)
        ident = "PIXEL_" + re.sub(r"\W", "_", name).upper()
        out.append(f"/* {name}: {len(rows[0])} x {len(rows)} cells */")
        out.append(f"#define {ident}_W {len(rows[0])}")
        out.append(f"#define {ident}_H {len(rows)}")
        out.append(f"static const char *const {ident}[] = {{")
        out += [f'\t"{r}",' for r in rows]
        out += ["};", ""]
    out.append(f"#endif /* {guard} */")
    return "\n".join(out) + "\n"


def clock_sky():
    """design/pixel/clock-sky.txt as C: a row an hour, its colors as 0xRRGGBB"""
    out = ["/* The clock screensaver's colors through a day (design/pixel/clock-sky.txt) */",
           "static const struct { short minute; unsigned top, mid, low, far, near, hill, grass, light; short stars; } PIXEL_CLOCK_SKY[] = {"]
    was = -1
    for line in (PIXEL / "clock-sky.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        at, *colors, stars = line.split()
        minute = int(at[:2]) * 60 + int(at[3:])
        if len(colors) != 8 or minute <= was or any(not re.fullmatch(r"[0-9A-F]{6}", c) for c in colors):
            raise SystemExit(f"pixelart: clock-sky.txt: {line}")
        was = minute
        out.append("\t{ %d, %s, %d }," % (minute, ", ".join("0x" + c for c in colors), int(stars)))
    return "\n".join(out + ["};", ""])


def clock_colors():
    """design/pixel/clock-colors.txt as C: each color as its three numbers, for (rgb){ ... }"""
    pal = palette()
    out = ["/* The clock screensaver's own colors (design/pixel/clock-colors.txt): red, green, blue */"]
    seen = set()
    for line in (PIXEL / "clock-colors.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        name, value = line.split()[:2]
        if value.startswith("="):
            value = (pal.get(value[1:]) or "")[1:]
        if not re.fullmatch(r"[a-z0-9-]+", name) or name in seen or not re.fullmatch(r"[0-9A-Fa-f]{6}", value):
            raise SystemExit(f"pixelart: clock-colors.txt: {line}")
        seen.add(name)
        out.append("#define PIXEL_CLOCK_INK_%s %d, %d, %d" % (name.upper().replace("-", "_"), *(int(value[i:i + 2], 16) for i in (0, 2, 4))))
    return "\n".join(out + [""])


def _clock_scenes():
    """design/pixel/clock-scenes.txt: its pace as {name: number}, and its scenes as rows of fields"""
    pace, scenes = {}, []
    for line in (PIXEL / "clock-scenes.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        part = line.split()
        if part[0].startswith("@"):
            pace[part[0][1:]] = float(part[1])
            continue
        name, seconds, when, where, sky, season, day = part[:7]
        try:
            row = (name, int(round(float(seconds) * 1000)), {"day": 1, "night": 2, "minute": 3, "visit": 3}[when], {"both": 0, "valley": 1, "maringa": 2}[where],
                   {"any": 0, "fair": 1}[sky], {"any": 0, "spring": 1, "summer": 2, "autumn": 4, "winter": 8}[season],
                   {"any": 0, "october31": 4, "easter": 5, "may23": 9}[day], {"minute": 1, "visit": 2}.get(when, 0))
        except (KeyError, ValueError):
            raise SystemExit(f"pixelart: clock-scenes.txt: {line}")
        if not re.fullmatch(r"[a-z0-9]+", name) or name in [s[0] for s in scenes]:
            raise SystemExit(f"pixelart: clock-scenes.txt: {line}")
        scenes.append(row)
    if set(pace) != {"turn", "begin", "minute", "frame", "busy", "visit"}:
        raise SystemExit("pixelart: clock-scenes.txt: its pace is turn, begin, minute, frame, busy and visit")
    return pace, scenes


def clock_scenes():
    """The scenes as C, for src/clockart.h: each one's place in the order and its length, and the table"""
    _, scenes = _clock_scenes()
    out = ["/* What Zyper gets up to (design/pixel/clock-scenes.txt), in its order: when is 1 by day, 2 by night, 3 either;",
           " * where 0 both, 1 the valley, 2 Maringa; season a bit a season it is for, spring first; day the one day it is for;",
           " * own 1 for one that a minute of its own asks for, 2 for one of a friend's visit */"]
    for i, s in enumerate(scenes):
        out.append("#define PIXEL_CLOCK_SCENE_%s %d" % (s[0].upper(), i))
    out.append("static const struct { const char *name; unsigned ms; unsigned char when, where, fair, season, day, own; } PIXEL_CLOCK_SCENES[] = {")
    out += ['\t{ "%s", %d, %d, %d, %d, %d, %d, %d },' % s for s in scenes]
    return "\n".join(out + ["};", ""])


def clock_rules():
    """src/clockrules.h: the clock screensaver's pace and how many scenes it has, for src/clockscene.h"""
    pace, scenes = _clock_scenes()
    guard = "ZYPEROS_CLOCKRULES_H"
    return "\n".join(["/* SPDX-License-Identifier: GPL-3.0-only */",
                      "/* GENERATED by design/tools/pixelart.py from design/pixel/clock-scenes.txt: edit it there. */",
                      f"#ifndef {guard}", f"#define {guard}", "",
                      "#define CLOCKSCENE_TURN_MS  %du" % round(pace["turn"] * 1000),
                      "#define CLOCKSCENE_EGG_AT   %du" % round(pace["begin"] * 1000),
                      "#define CLOCKSCENE_OWN_AT   %du" % round(pace["minute"] * 1000),
                      "#define CLOCKSCENE_FRAME_MS %du" % round(pace["frame"]),
                      "#define CLOCKSCENE_BUSY_MS  %du" % round(pace["busy"]),
                      "#define CLOCKSCENE_VISIT_MIN %d" % round(pace["visit"]),
                      "#define CLOCKSCENE_EGGS     %d" % len(scenes), "", f"#endif /* {guard} */", ""])


def clock_header():
    """src/clockart.h: the clock screensaver's digits and Game Videos', every things/clock-* sprite, and its sky"""
    names = [f"glyphs/{k}-{n}" for k in ("clock", "time") for n in (*range(10), "colon")] + sorted("things/" + p.stem for p in (PIXEL / "things").glob("clock-*.txt"))
    guard = "ZYPEROS_CLOCKART_H"
    end = f"#endif /* {guard} */\n"
    return c_header(names, guard)[:-len(end)] + clock_sky() + "\n" + clock_colors() + "\n" + clock_scenes() + "\n" + end


def main(argv):
    if argv[1:] == ["clock-rules"]:
        sys.stdout.write(clock_rules())
        return
    if argv[1:] == ["clock"]:
        sys.stdout.write(clock_header())
        return
    if len(argv) < 3 or argv[1] not in ("c", "svg"):
        raise SystemExit(__doc__)
    if argv[1] == "c":
        sys.stdout.write(c_header(argv[2:]))
    else:
        rows = load(argv[2])
        sys.stdout.write(svg(outlined(rows) if "--outline" in argv else rows))


if __name__ == "__main__":
    main(sys.argv)
