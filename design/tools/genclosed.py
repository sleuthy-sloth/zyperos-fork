#!/usr/bin/env python3
"""The TrimUI handhelds' missing-files screen, and the letters of the line
the Brick's start says.

    make genclosed                           the splash's pictures, in plastron,
                                             with the Pillow they are drawn with
    python3 design/tools/genclosed.py --check       whether they are what this draws
                                             (make check-genclosed)
    python3 design/tools/genclosed.py --preview F [CODE [DEVICE]]   one as a PNG
    python3 design/tools/genclosed.py --urls        each language's help page, a line each

The TrimUI handhelds' graphics (and the Brick's and the Smart Pro's Wi-Fi)
need closed files that ZyperOS does not pass on: ZyperOS Installer puts them on
the card, in the boot partition's closed/ (the player's own copy,
docs/building.md, Devices). A card without them all, most often one written
from the image by another tool, can't start the launcher, and the start says
so instead: plastron's init.d/brick (the Brick, the Smart Pro) and
init.d/smartpros find one missing, and the splash shows this until POWER turns
the handheld off. It is the launcher's page (DESIGN.md 5): Zyper beside the
heading; two raised tiles, the steps of ZyperOS Installer's Update card with
what it keeps in one, a QR code to the help page (zyperos.com/fix/, in the
boot screen's language) over its address in the other; what POWER does at the
foot. The words are res/strings' boot.closed_*, the sizes, colors and places
designdef.py's. The code is src/qr.c's, as build-native/qrtext prints it
($QRTEXT), so it is the launcher's own encoder.

It is laid out in the launcher's units and drawn at the panel's own pixels, so
a module of the code and a cell of Zyper are whole pixels and the letters are
sharp: a picture scaled to the framebuffer blurs the code's edges.

Each handheld's picture, one a language, in "TSPZ" (one frame, every row,
each byte less the same byte of the pixel to its left, zlib'd, as plastron's
scripts/make-splash-frames.py writes the Brick's frames):

- brick: its 1024x768 panel, a unit a pixel, into
  plastron/buildroot/package/splash
- smartpro: its 1280x720 framebuffer, 1368x768 units (src/canvas.h), into
  smartpro/
- smartpros: the same, turned to its panel's 720x1280 as
  make-splash-frames.py --smartpros turns its frames (ffmpeg's transpose=2, a
  quarter turn counter-clockwise), into smartpros/

Each is in the theme of the boot animation before it on a card that never
started: Beard, the default, on the Brick and the Smart Pro S; Salt & Pepper
on the Smart Pro, whose animation has that one only.

English's is closed-missing.bin, every other language's
closed-missing-CODE.bin. Chinese, Japanese and Korean in their own faces
(i18n.FONTS), the rest in Lexend.

The start's line (glyphs.bin): which panel the kernel found, said under the
boot animation as the start reads it from the kernel's log (plastron's
init.d/brick, /tmp/splash-say), so a tester sees it without a computer. The
printable ASCII letters in Lexend at 22 px, each an 8-bit coverage block the
splash lays over its frames: "TSPG", u16 height, u16 baseline, u16 first
letter, u16 count, then each letter's u8 advance and its advance x height
bytes.
"""
import functools
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(1, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
import designdef as D   # noqa: E402
import i18n             # noqa: E402
import genzyper         # noqa: E402
import drawnwith        # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "plastron", "buildroot", "package", "splash")

# The Pillow these files are drawn with (design/tools/drawnwith.py): another
# refuses to write them or compare them, and says which it needs; make
# genclosed runs this with PYIMG
DRAWN_WITH = "Pillow 9.0.1, Raqm 0.7.2, HarfBuzz 3.2.0, FreeType 2.11.1"
# Each handheld: its canvas in the launcher's units, its framebuffer or panel,
# its theme, and its picture folder in the package (smartpros' turned to its
# portrait panel)
DEVICES = {
    "brick": {"canvas": (1024, 768), "out": (1024, 768), "light": True, "turn": False, "dir": ""},
    "smartpro": {"canvas": (1368, 768), "out": (1280, 720), "light": False, "turn": False, "dir": "smartpro"},
    "smartpros": {"canvas": (1368, 768), "out": (1280, 720), "light": True, "turn": True, "dir": "smartpros"},
}
# designdef's tokens by name (DESIGN.md 4 to 7)
TYPE = {name: px for name, px, *_ in D.TYPE}
LAYOUT = {name: v for name, v, *_ in D.LAYOUT}
SHAPE = {name: v for name, v, *_ in D.SHAPE}
INSET = {name: v for name, v, *_ in D.SPACE}["inset"]
SHADOW = {name: (drop, blur, alpha) for name, drop, blur, alpha in D.SHADOWS}["focus-small"]
# The layout, in units: how far over a page's places the heading and Zyper sit
# (this page has more under them), the tiles' top and foot, the code's tile on
# a 4:3 and a 16:9 canvas, the code's board from the tile's sides, and the
# steps' lines apart in menu and in meta
HEAD_UP = 40
TILE_TOP, TILE_FOOT = 224, 664
CODE_W = {1024: 352, 1368: 440}
BOARD_PAD = 16
MARK_GAP = 16                    # a step's mark to its words
STEP_LINE = {"menu": 56, "meta": 46}
ADDRESS_LINE = 40
POWER_UP, POWER_PAD, POWER_GAP = 4, 16, 12   # the foot's line over foot-y; its key's sides; the key to the words
ZYPER_CELL = 4.8                 # DESIGN.md 10.1: three of the Pixel 2's pixels at his size on a page
CHECK = ((0.30, 0.52), (0.44, 0.66), (0.71, 0.36))   # src/ds/glyph.c's check, in its box
CHECK_PEN = 0.055
SMOOTH = 4                       # shapes are drawn this many times over and smoothed down
NAMES = ("ZyperOS Installer", "Update card")         # SemiBold in the steps, and kept on one line
QRTEXT = os.environ.get("QRTEXT") or os.path.join(ROOT, "build-native", "qrtext")
LANGUAGES = os.path.join(ROOT, "site", "i18n", "languages.json")


def _rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


# DESIGN.md 3.1's roles in Salt & Pepper (dark) and Beard (light)
DARK = {name: _rgb(dark) for name, _, dark in D.COLORS}
LIGHT = {name: _rgb(light) for name, light, _ in D.COLORS}


@functools.lru_cache(maxsize=None)
def strings():
    return {x.id: x for x in i18n.parse([])}


@functools.lru_cache(maxsize=None)
def zyper_cells(n):
    """Zyper's head on n cells, as he ships: genzyper's frame"""
    return genzyper.frame(n)


def words(code, device="brick"):
    """The missing-files screen's words in a language, for a handheld
    (brick, smartpro, smartpros): the heading, the two steps, what Update
    card keeps and what POWER does (res/strings, boot.closed_*)"""
    def say(key):
        return i18n.get(strings()[key], code)
    return {
        "heading": say("boot.closed_needs"),
        "steps": [say("boot.closed_step%d" % n) for n in (1, 2, 3)],
        "power": say("boot.closed_power_" + device),
    }


def qr_url(code):
    """The help page in a language, as zyperos.com serves it: /fix/ for
    English, /<dir>/fix/ for the others (site/i18n/languages.json's dir)"""
    with open(LANGUAGES, encoding="utf-8") as f:
        dirs = {x["code"]: x["dir"] for x in json.load(f)["languages"]}
    d = dirs[code]
    return "https://zyperos.com/" + (d + "/" if d else "") + "fix/"


@functools.lru_cache(maxsize=None)
def qr_modules(text):
    """text's QR code from src/qr.c (build-native/qrtext): rows of 0 and 1"""
    if not os.access(QRTEXT, os.X_OK):
        sys.exit("genclosed: no %s: run make build-native/qrtext first" % os.path.relpath(QRTEXT, ROOT))
    out = subprocess.run([QRTEXT, text], check=True, capture_output=True, text=True).stdout.split()
    size, rows = int(out[0]), out[1:]
    if len(rows) != size or any(len(r) != size for r in rows):
        sys.exit("genclosed: qrtext gave %d rows for a %d-module code" % (len(rows), size))
    return rows


@functools.lru_cache(maxsize=None)
def font_for(code, size, title=False):
    name = i18n.FONTS.get(code, i18n.LATIN_FONTS)[1 if title else 0]
    return ImageFont.truetype(os.path.join(ROOT, "design", "fonts", name), size)


# Chinese and Japanese break between any two characters, but never before a
# closing mark or after an opening one (kinsoku), and never inside a run of
# Latin letters (ZyperOS, Installer) or of katakana. Japanese hiragana stays
# with the word before it: its ending or its particle (選びます, カードを)
NO_START = set("、。，．：；！？」』）】〕》〉”’ーぁぃぅぇぉっゃゅょァィゥェォッャュョ")
NO_END = set("「『（【〔《〈“‘")
HIRAGANA = "[\u3041-\u3096]"


def _pieces(text):
    """Chinese and Japanese text in the pieces a line may break between"""
    return re.findall(r"[A-Za-z0-9][A-Za-z0-9'\-./]*\s?|[\u30a1-\u30ff]+|.", text)


def _stays(before, word, space):
    """Whether word stays on before's line, in Chinese and Japanese"""
    if word[0] in NO_START or before[-1] in NO_END:
        return True
    if not re.match(HIRAGANA, word):
        return False
    # A line may start with hiragana after a comma or a stop, and after more
    # hiragana; a particle after a space, a name or 」 stays with it
    return space or not re.match(HIRAGANA, before[-1]) and (before[-1] not in NO_START or before[-1] in "」”ー")


def _words(text, cjk, whole=True):
    """text as [(piece, SemiBold, a space before it)], a line may break before
    each: NAMES in SemiBold, whole or a word at a time, the rest at spaces or
    between Chinese and Japanese characters (_pieces)"""
    out, space = [], False
    for part in re.split("(%s)" % "|".join(NAMES), text):
        name = part in NAMES
        for p in ([part] if name and whole else _pieces(part) if cjk and not name else re.findall(r"\s*\S+\s*|\s+", part)):
            word = p.strip()
            if word:
                out.append((word, name, space or p[0] == " "))
            space = p[-1] == " " or (not word and space)
    return out


class Screen:
    """A handheld's screen: laid out in the launcher's units, drawn at its
    framebuffer's pixels (k a unit). Stops the run on words that do not fit,
    and on two parts that touch"""

    def __init__(self, code, device):
        spec = DEVICES[device]
        self.what = "%s on %s" % (code, device)
        self.say = words(code, device)
        self.code, self.cjk = code, code in ("zh-Hans", "ja")
        self.w, self.h = spec["canvas"]
        self.k = spec["out"][0] / self.w
        self.light = spec["light"]
        self.c = LIGHT if self.light else DARK
        self.im = Image.new("RGBA", spec["out"], self.c["ground"] + (255,))
        self.parts = []

    def stop(self, why):
        sys.exit("genclosed: %s: %s" % (self.what, why))

    def px(self, v):
        return int(round(v * self.k))

    def part(self, name, x, y, w, h):
        """A part's box: inside the inset, and clear of every other's"""
        if x < INSET - 1 or y < INSET - 1 or x + w > self.w - INSET + 1 or y + h > self.h - INSET + 1:
            self.stop("the %s is past the inset: %d %d %d %d" % (name, x, y, w, h))
        for other, ox, oy, ow, oh in self.parts:
            if x < ox + ow + 4 and ox < x + w + 4 and y < oy + oh + 4 and oy < y + h + 4:
                self.stop("the %s meets the %s" % (name, other))
        self.parts.append((name, x, y, w, h))

    # Shapes, their edges smoothed

    def _mask(self, x, y, w, h, color, paint):
        """paint(draw, scale) in a box of whole pixels, in color"""
        size = (self.px(w), self.px(h))
        m = Image.new("L", (size[0] * SMOOTH, size[1] * SMOOTH), 0)
        paint(ImageDraw.Draw(m), m.size)
        self.im.paste(Image.new("RGBA", size, color + (255,)), (self.px(x), self.px(y)), m.resize(size, Image.LANCZOS))

    def slab(self, x, y, w, h, radius, color):
        self._mask(x, y, w, h, color, lambda d, s: d.rounded_rectangle(
            (0, 0, s[0] - 1, s[1] - 1), radius * self.k * SMOOTH, fill=255))

    # Words

    def font(self, role, bold=False):
        return font_for(self.code, self.px(TYPE[role]), bold)

    def _fill(self, words, role, bold, limit):
        """words in lines no wider than limit pixels: [(width, [(x, word, font)])]"""
        plain, semi = self.font(role, bold), self.font(role, True)
        space = plain.getlength(" ")
        # A mark right after a word stays with it, and so does what an opening
        # mark opens
        groups = []
        for word, name, sp in words:
            if groups and (_stays(groups[-1][-1][0], word, sp) if self.cjk else not sp):
                groups[-1].append((word, name, sp))
            else:
                groups.append([(word, name, sp)])
        lines, line, x = [], [], 0.0
        for g in groups:
            wide = sum((semi if name else plain).getlength(word) + (space if sp and i else 0)
                       for i, (word, name, sp) in enumerate(g))
            lead = space if line and g[0][2] else 0.0
            if line and x + lead + wide > limit:
                lines.append((x, line))
                line, x, lead = [], 0.0, 0.0
            x += lead
            for i, (word, name, sp) in enumerate(g):
                f = semi if name else plain
                x += space if sp and i else 0
                line.append((x, word, f))
                x += f.getlength(word)
        return lines + [(x, line)]

    def lines(self, text, role, width, bold=False):
        """text in the fewest lines of width, those as even as they go; None
        for one that does not fit. A name breaks only where that saves a line"""
        limit = width * self.k

        def fits(lines):
            return max(w for w, _ in lines) <= limit
        words = _words(text, self.cjk)
        best = self._fill(words, role, bold, limit)
        if len(best) > 2 or not fits(best):
            apart = _words(text, self.cjk, False)
            other = self._fill(apart, role, bold, limit)
            if fits(other) and (not fits(best) or len(other) < len(best)):
                words, best = apart, other
        if not fits(best):
            return None
        for tighter in range(int(limit) - 6, 0, -6):
            even = self._fill(words, role, bold, tighter)
            if len(even) != len(best) or max(w for w, _ in even) > tighter:
                break
            best = even
        return best

    def text(self, name, lines, role, x, middle, step, color):
        """lines from x, step apart about middle"""
        d = ImageDraw.Draw(self.im)
        cap = 0.7 * TYPE[role]
        top = middle - (len(lines) - 1) * step / 2
        self.part(name, x, top - cap / 2, max(w for w, _ in lines) / self.k, (len(lines) - 1) * step + cap)
        for i, (_, line) in enumerate(lines):
            base = self.px(top + i * step + cap / 2)
            for at, word, f in line:
                d.text((round(x * self.k + at), base), word, font=f, fill=color + (255,), anchor="ls")

    # The parts

    def heading(self):
        text, x, y = self.say["heading"], LAYOUT["page-head-x"], LAYOUT["page-head-y"] - HEAD_UP
        lines = self.lines(text, "title", self.w - x - LAYOUT["margin"], True)
        if not lines or len(lines) > 2:
            self.stop("the heading takes more than two lines: %s" % text)
        self.text("heading", lines, "title", x, y, 2 * LAYOUT["page-head-step"], self.c["text"])

    def zyper(self):
        """Zyper beside the heading, glad (nothing is lost), lifted in Beard"""
        cell = max(2, self.px(ZYPER_CELL))
        tall = LAYOUT["page-zyper-h"] * self.k / cell
        rows = min((zyper_cells(n) for n in range(int(tall * 0.7), int(tall * 1.4))),
                   key=lambda f: abs(len(f[2]) - tall))
        box = genzyper.union([rows])
        x = round(LAYOUT["page-zyper-x"] * self.k - box[2] * cell / 2)
        y = round((LAYOUT["page-zyper-y"] - HEAD_UP) * self.k - box[3] * cell / 2)
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        genzyper.draw_cells(layer, rows, box, x, y, cell)
        if self.light:
            drop, blur, alpha = SHADOW
            shade = Image.new("L", self.im.size, 0)
            shade.paste(layer.getchannel("A"), (0, self.px(drop)))
            shade = shade.filter(ImageFilter.GaussianBlur(blur * self.k / 2)).point(lambda v: int(v * alpha))
            self.im.paste(Image.new("RGBA", self.im.size, self.c["ink"] + (255,)), (0, 0), shade)
        self.im.alpha_composite(layer)
        self.part("Zyper", x / self.k, y / self.k, box[2] * cell / self.k, box[3] * cell / self.k)

    def mark(self, x, middle, what):
        """A step's number, or the check of what stays, in the accent's disc"""
        size = LAYOUT["badge"]
        ink, on = (self.c["accent-ink"], self.c["ground"]) if self.light else (self.c["accent"], self.c["on-accent"])
        self.slab(x, middle - size / 2, size, size, size / 2, ink)
        if what == "check":
            def tick(d, s):
                pen = CHECK_PEN * s[0]
                pts = [(a * s[0], b * s[1]) for a, b in CHECK]
                d.line(pts, fill=255, width=int(2 * pen))
                for a, b in pts:
                    d.ellipse((a - pen, b - pen, a + pen, b + pen), fill=255)
            self._mask(x, middle - size / 2, size, size, on, tick)
        else:
            ImageDraw.Draw(self.im).text(
                ((x + size / 2) * self.k, (middle + 0.35 * TYPE["chrome"]) * self.k), what,
                font=font_for("en", self.px(TYPE["chrome"]), True), fill=on + (255,), anchor="ms")

    def steps(self, x, y, w, h):
        """The two steps and what stays, about the middle of their box: in
        menu's size where the language has them in two lines each, else in
        meta's"""
        at = x + LAYOUT["badge"] + MARK_GAP
        gap = LAYOUT["tile-gap"]
        for role, most in (("menu", 2), ("meta", 3)):
            step = STEP_LINE[role]
            said = [self.lines(s, role, x + w - at) for s in self.say["steps"]]
            if all(s and len(s) <= most for s in said) and sum(map(len, said)) * step + 2 * gap <= h:
                break
        else:
            self.stop("the steps do not fit %d by %d" % (w, h))
        tall = sum(map(len, said)) * step
        gap += min(BOARD_PAD, (h - tall - 2 * gap) / 3)
        y += (h - tall - 2 * gap) / 2
        for what, lines in zip(("1", "2", "check"), said):
            self.mark(x, y + step / 2, what)
            self.text("step " + what, lines, role, at, y + len(lines) * step / 2, step, self.c["text"])
            y += len(lines) * step + gap

    def code_tile(self, x, y, w, h):
        """The QR code on its light board, four modules quiet round it and
        whole pixels a module, over its address"""
        url = qr_url(self.code)
        rows = qr_modules(url)
        address = url.replace("https://", "").rstrip("/")
        font = font_for("en", self.px(TYPE["meta"]), True)
        room = (w - 2 * BOARD_PAD) * self.k
        said = [address] if font.getlength(address) <= room else re.findall("^[^/]+|/.*$", address)
        if max(map(font.getlength, said)) > room:
            self.stop("the address does not fit %d: %s" % (w, address))
        under = LAYOUT["related"] + ADDRESS_LINE * len(said)
        across = len(rows) + 8
        module = int(min(w - 2 * BOARD_PAD, h - 2 * BOARD_PAD - under) * self.k) // across
        side = module * across
        left, top = self.px(x + w / 2) - side // 2, self.px(y + (h - side / self.k - under) / 2)
        board = (left / self.k, top / self.k, side / self.k, side / self.k)
        self.slab(*board, SHAPE["radius-key"], LIGHT["surface"])
        self.part("code", *board)
        d = ImageDraw.Draw(self.im)
        for j, row in enumerate(rows):
            for i, on in enumerate(row):
                if on == "1":
                    a, b = left + (i + 4) * module, top + (j + 4) * module
                    d.rectangle((a, b, a + module - 1, b + module - 1), fill=DARK["ground"] + (255,))
        y = board[1] + board[3] + LAYOUT["related"] + ADDRESS_LINE / 2
        for i, line in enumerate(said):
            wide = font.getlength(line) / self.k
            self.part("address", x + (w - wide) / 2, y - 0.35 * TYPE["meta"], wide, 0.6 * TYPE["meta"])
            d.text(((x + w / 2) * self.k, (y + 0.35 * TYPE["meta"]) * self.k), line, font=font,
                   fill=self.c["text"] + (255,), anchor="ms")
            y += ADDRESS_LINE

    def power(self):
        """What POWER does, centered at the foot, POWER as its key (11.9)"""
        before, after = (s.strip() for s in self.say["power"].split("POWER"))
        font, legend = self.font("meta"), font_for("en", self.px(TYPE["chrome"]))
        tall, middle = LAYOUT["hints-row"], LAYOUT["foot-y"] - POWER_UP
        key = legend.getlength("POWER") / self.k + 2 * POWER_PAD
        lead = font.getlength(before) / self.k + POWER_GAP if before else 0
        wide = lead + key + POWER_GAP + font.getlength(after) / self.k
        x = (self.w - wide) / 2
        self.part("POWER line", x, middle - tall / 2, wide, tall)
        ring = SHAPE["frame"]
        self.slab(x + lead, middle - tall / 2, key, tall, tall / 2, self.c["edge"])
        self.slab(x + lead + ring, middle - tall / 2 + ring, key - 2 * ring, tall - 2 * ring, tall / 2 - ring, self.c["raised"])
        d = ImageDraw.Draw(self.im)
        base = (middle + 0.35 * TYPE["meta"]) * self.k
        d.text((x * self.k, base), before, font=font, fill=self.c["text-dim"] + (255,), anchor="ls")
        d.text(((x + lead + key + POWER_GAP) * self.k, base), after, font=font, fill=self.c["text-dim"] + (255,), anchor="ls")
        d.text(((x + lead + key / 2) * self.k, (middle + 0.35 * TYPE["chrome"]) * self.k), "POWER", font=legend,
               fill=self.c["text"] + (255,), anchor="ms")


def draw_screen(code, device="brick"):
    """The screen in a language as a person sees it on a handheld"""
    s = Screen(code, device)
    s.zyper()
    s.heading()
    tall = TILE_FOOT - TILE_TOP
    code_w = CODE_W[s.w]
    code_x = s.w - INSET - code_w
    steps_w = code_x - LAYOUT["tile-gap"] - INSET
    pad = LAYOUT["page-tile-pad"]
    s.slab(INSET, TILE_TOP, steps_w, tall, SHAPE["radius-card"], s.c["raised"])
    s.steps(INSET + pad, TILE_TOP + INSET, steps_w - 2 * pad, tall - 2 * INSET)
    s.slab(code_x, TILE_TOP, code_w, tall, SHAPE["radius-card"], s.c["raised"])
    s.code_tile(code_x, TILE_TOP, code_w, tall)
    s.power()
    return s.im


@functools.lru_cache(maxsize=None)
def draw(code, device="brick"):
    """The picture as the handheld's splash shows it: turned, on the Smart Pro S"""
    im = draw_screen(code, device)
    return im.transpose(Image.ROTATE_90) if DEVICES[device]["turn"] else im


def sub_filter(band, stride):
    """Each byte less the same byte one pixel to the left (row starts kept),
    as plastron's make-splash-frames.py does"""
    out = bytearray(band)
    for start in range(0, len(band), stride):
        row = band[start:start + stride]
        for i in range(4, stride):
            out[start + i] = (row[i] - row[i - 4]) & 0xff
    return bytes(out)


def encode(im):
    """One "TSPZ" frame, every row: the Brick's splash's own format"""
    w, h = im.size
    px = im.convert("RGBA").tobytes("raw", "BGRA")
    data = zlib.compress(sub_filter(px, w * 4), 9)
    band = struct.pack("<HHI", 0, h, len(data)) + data
    header = struct.pack("<4sHHHH", b"TSPZ", w, h, 1, 1)
    return header + struct.pack("<I", len(header) + 4) + band


def name_of(code):
    return "closed-missing.bin" if code == "en" else "closed-missing-%s.bin" % code


GLYPH_SIZE = 22
GLYPH_FIRST, GLYPH_COUNT = 32, 95


def glyphs(size=GLYPH_SIZE):
    """The splash's letters: "TSPG" and each printable ASCII letter's
    coverage, its advance wide, at `size` pixels (the boot screen's tester's
    view draws them at each handheld's scale: design/tools/genbootslow.py)"""
    font = ImageFont.truetype(os.path.join(ROOT, "design", "fonts", "menu.ttf"), size)
    ascent, descent = font.getmetrics()
    height = ascent + descent
    out = bytearray(struct.pack("<4sHHHH", b"TSPG", height, ascent, GLYPH_FIRST, GLYPH_COUNT))
    for c in range(GLYPH_FIRST, GLYPH_FIRST + GLYPH_COUNT):
        adv = max(1, int(round(font.getlength(chr(c)))))
        im = Image.new("L", (adv, height), 0)
        ImageDraw.Draw(im).text((0, ascent), chr(c), font=font, fill=255, anchor="ls")
        out += struct.pack("<B", adv) + im.tobytes()
    return bytes(out)


def write(out):
    for device, spec in DEVICES.items():
        os.makedirs(os.path.join(out, spec["dir"]), exist_ok=True)
        for code in i18n.CODES:
            with open(os.path.join(out, spec["dir"], name_of(code)), "wb") as f:
                f.write(encode(draw(code, device)))
    with open(os.path.join(out, "glyphs.bin"), "wb") as f:
        f.write(glyphs())


def names():
    """Every file write() makes, relative to its folder"""
    return [os.path.join(spec["dir"], name_of(c)) for spec in DEVICES.values() for c in i18n.CODES] + ["glyphs.bin"]


def read_back(code, device):
    """What zbarimg reads off the picture as the panel shows it (turned back
    for the Smart Pro S), or None when the host has no zbarimg"""
    zbar = shutil.which("zbarimg")
    if not zbar:
        return None
    im = draw(code, device)
    if DEVICES[device]["turn"]:
        im = im.transpose(Image.ROTATE_270)
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "p.png")
        im.convert("L").save(path)
        got = subprocess.run([zbar, "--quiet", "--raw", "-Sdisable", "-Sqrcode.enable", path],
                             capture_output=True, text=True).stdout.strip()
    return got


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--preview":
        code = sys.argv[3] if len(sys.argv) > 3 else "en"
        device = sys.argv[4] if len(sys.argv) > 4 else "brick"
        draw(code, device).save(sys.argv[2])
        return 0
    if len(sys.argv) > 1 and sys.argv[1] == "--urls":
        for code in i18n.CODES:
            print(qr_url(code))
        return 0
    if len(sys.argv) > 1 and sys.argv[1] == "--check":
        why = drawnwith.other("genclosed", DRAWN_WITH, "not compared")
        if why:
            print("check-" + why)
            return 1
        with tempfile.TemporaryDirectory() as tmp:
            write(tmp)
            bad = [n for n in names()
                   if not os.path.isfile(os.path.join(OUT, n)) or
                   open(os.path.join(tmp, n), "rb").read() != open(os.path.join(OUT, n), "rb").read()]
        if bad:
            print("check-genclosed: not what design/tools/genclosed.py draws: %s (run it)" % ", ".join(bad))
            return 1
        # ZyperOS Installer's button as its desktop window prints it, in
        # English, in every language (as POWER is)
        unprinted = [c for c in i18n.CODES if "Update card" not in words(c)["steps"][1]]
        if unprinted:
            print("check-genclosed: boot.closed_step2 must say Update card as printed: %s" % ", ".join(unprinted))
            return 1
        # Each code says its language's help page, as a camera reads it
        unread = []
        for device in DEVICES:
            for code in i18n.CODES:
                got = read_back(code, device)
                if got is not None and got != qr_url(code):
                    unread.append("%s %s read %r" % (device, code, got))
        if unread:
            print("check-genclosed: a QR code does not read as its page: %s" % "; ".join(unread))
            return 1
        print("check-genclosed: the missing-files screen in %d languages on the Brick, the Smart Pro and the Smart Pro S%s, and its start's letters, as drawn"
              % (len(i18n.CODES), ", each code read back" if shutil.which("zbarimg") else " (no zbarimg: the codes were not read back)"))
        return 0
    why = drawnwith.other("genclosed", DRAWN_WITH, "nothing written")
    if why:
        print(why, file=sys.stderr)
        return 2
    write(OUT)
    print("genclosed: %d pictures a handheld and glyphs.bin in %s" % (len(i18n.CODES), os.path.relpath(OUT, ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
