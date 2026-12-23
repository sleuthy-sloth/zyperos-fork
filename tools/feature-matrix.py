#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""What each handheld has, what it lacks and why, made from the files that
say it: docs/feature-matrix.md, the same as data in docs/feature-matrix.json
(the Board's Control Room draws it), and the checklist in docs/porting.md
("What a new handheld needs"). Never a table kept by hand.

    python3 tools/feature-matrix.py           write them (make feature-matrix)
    python3 tools/feature-matrix.py --check   make check-feature-matrix

It reads, for every handheld in config/handhelds:
  - its profile, src/device/<id>_profile.c, its values from the C compiler
    (a small program linked with every profile prints them, so a profile
    written with a macro reads as any other), and the comment over each
    field from its text: a cell that is no Yes gives that comment as its
    reason;
  - its image's build, src/device/<image>_build.c: the helpers its payload
    carries and its sticks' reader (a handheld another's image carries is
    that image's, config/handhelds' "id image");
  - its image's Buildroot config as plastron merges it: the flavor's
    DEFCONFIG, then its FRAGMENTS in order, the last word on a package
    winning (plastron/scripts/build.sh), with the comment over a package
    that is not set; and the parts of it the launcher asks about, the "has"
    line plastron's package/zyperos writes (plat_system_has);
  - its card's start script, sd/<image>/device.sh: its HAS_ lines, what the
    system turns on;
  - its kernel: its patches and its config, as its image builds it;
  - config/feature-gaps, by hand, what no source says: whether a No is no
    hardware or work not done, and what waits for a try on a real one;
  - config/devices (a release carries it), the installers' data
    (android/app/src/main/assets/installer-data.json, which
    tools/installer-data.py writes from the installer's tables), its page
    in docs/devices/ and its entry in site/devices.json;
  - its material, the group at the table's end: the parts of a complete
    port as tools/port-complete.py looks for them (its 3D model, poster and
    pictures, its page, its share picture, the README, the guide, a post),
    so the table and make check-port-complete cannot say two things;
  - config/feature-coming, by hand: the features that are in work and not
    in main yet, each with where it is made and the file that says it has
    come.

Each row of ROWS is a feature: its name, the rule that makes each cell Yes,
Partly or No (config/feature-gaps then says which kind of No it is), the
fields, helpers, packages and parts it reads, and what a port adds and
checks for it (the checklist). --check fails, saying what to
do, when:
  - a file it writes is not what it writes now (make feature-matrix);
  - a profile cannot be read: it does not compile, or the compiler gives a
    field that the reading of its comments did not see;
  - a No has no line in config/feature-gaps, a cell that is no Yes has no
    reason, or a line there no longer fits its cell;
  - src/device/profile.h has a field, or src/device/build.h a helper, that
    no row reads and FACTS does not name, or a device.sh a HAS_ line: a new
    feature comes with its row;
  - plastron has a package, or the "has" line a part, that no row reads and
    PLUMBING does not name; or a row reads a field, helper, package or part
    that is gone;
  - a handheld contradicts itself: its profile says it has what its image
    lacks the part for (a row's `needs`), unless KNOWN names it with why;
    a KNOWN line no handheld meets any more fails too, so the list only
    goes down;
  - a feature of config/feature-coming is in main (the file it names is in
    the tree): it gets its row and its rule here, and its block there goes,
    so a coming row cannot stay by mistake."""
import importlib.util
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import handhelds  # noqa: E402  config/handhelds
import plastron_flavors  # noqa: E402  plastron's flavor files

DEV = ROOT / "src" / "device"
BR = ROOT / "plastron" / "buildroot"
OUT = ROOT / "docs" / "feature-matrix.md"
DATA = ROOT / "docs" / "feature-matrix.json"
PORTING = ROOT / "docs" / "porting.md"
START = "<!-- What a new handheld needs: make feature-matrix writes this list from tools/feature-matrix.py -->"
END = "<!-- The end of what a new handheld needs -->"
INSTALLER_DATA = ROOT / "android" / "app" / "src" / "main" / "assets" / "installer-data.json"
ZYPEROS_MK = BR / "package" / "zyperos" / "zyperos.mk"

GAPS = ROOT / "config" / "feature-gaps"
COMING = ROOT / "config" / "feature-coming"

YES, PARTLY, NO = "Yes", "Partly", "No"
HARDWARE, CHOICE = "No (hardware)", "No (by choice)"
UNBUILT, UNTRIED = "Not built yet", "Not tried yet"
# config/feature-gaps' words for them. untried is on in its image; waiting is
# off there until somebody has felt or measured it on a real one
GAP_STATES = {"none": HARDWARE, "choice": CHOICE, "unbuilt": UNBUILT, "waiting": UNTRIED, "untried": UNTRIED,
              "part": PARTLY}
GAP_WORDS = ", ".join(list(GAP_STATES)[:-1]) + " or " + list(GAP_STATES)[-1]


# ---- C: the profile's fields, and the comments over them -----------------

def strip_comments(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S)


def struct_members(body, prefix=""):
    """The members of a C struct's body, nested anonymous structs as
    "outer.inner", in order"""
    body = strip_comments(body)
    out, depth, decl = [], 0, ""
    for ch in body:
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
        if ch == ";" and depth == 0:
            out += declared(decl.strip(), prefix)
            decl = ""
        else:
            decl += ch
    return out


def declared(decl, prefix):
    if not decl:
        return []
    m = re.match(r"struct\s*\{(.*)\}\s*(\w+)$", decl, re.S)
    if m:
        return struct_members(m.group(1), prefix + m.group(2) + ".")
    names = []
    for part in decl.split(","):
        words = re.findall(r"[A-Za-z_]\w*", re.sub(r"\[[^\]]*\]", "", part))
        if words:
            names.append(prefix + words[-1])
    return names


def typedef_struct(text, name):
    """The body of `typedef struct [tag] { ... } name;`, comments left out"""
    text = strip_comments(text)
    for m in re.finditer(r"typedef\s+struct\s*\w*\s*\{", text):
        depth, i = 1, m.end()
        while depth:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        if re.match(r"\s*" + name + r"\s*;", text[i:]):
            return text[m.end():i - 1]
    raise SystemExit(f"feature-matrix: no typedef struct {name} in src/device/profile.h")


def profile_fields():
    """Every field of device_profile, dev_chords' as chords.<name>"""
    text = (DEV / "profile.h").read_text()
    chords = struct_members(typedef_struct(text, "dev_chords"), "chords.")
    out = []
    for f in struct_members(typedef_struct(text, "device_profile")):
        out += chords if f == "chords" else [f]
    return out


def build_helpers():
    """DEV_HELPER_* in src/device/build.h"""
    return list(HELPERS)


def comment_text(raw):
    """A C comment's words on one line"""
    lines = []
    for line in raw.splitlines():
        line = re.sub(r"^\s*(/\*+|\*+(?!/))?", "", line)
        line = re.sub(r"\*+/\s*$", "", line).strip()
        if line:
            lines.append(line)
    out = ""
    for line in lines:
        if out and not out.endswith(("/", "-")):
            out += " "
        out += line
    return re.sub(r"\s+", " ", out).strip()


def field_macros(text):
    """{name: (parameters or None, body)} of a file's own #defines whose body
    sets fields (.name = ...): a profile, or a part of one, shared by two of
    its boards"""
    out = {}
    for m in re.finditer(r"^#define[ \t]+(\w+)(\([^)]*\))?((?:[^\n]*\\\n)*[^\n]*)$", text, re.M):
        body = re.sub(r"[ \t]*\\\n", "\n", m.group(3))
        if re.search(r"(^|[\s{,])\.\w+\s*=", strip_comments(body)):
            args = [a.strip() for a in m.group(2)[1:-1].split(",")] if m.group(2) else None
            out[m.group(1)] = (args, body)
    return out


def expanded(body, macros, depth=0):
    """An initializer's body with those macros written out"""
    if depth > 4:
        raise SystemExit("feature-matrix: a profile's macros name each other")
    for name, (params, text) in macros.items():
        while True:
            m = re.search(r"(?<![\w.])" + name + (r"\s*\(([^()]*)\)" if params else r"\b"), body)
            if not m:
                break
            out = text
            if params:
                for p, a in zip(params, m.group(1).split(",")):
                    out = re.sub(r"\b" + p + r"\b", lambda _: a.strip(), out)
            body = body[:m.start()] + expanded(out, macros, depth + 1) + body[m.end():]
    return body


def initializer(text, name):
    """The body of `... name = { ... };`, None where there is none"""
    m = re.search(r"\b" + re.escape(name) + r"\s*=\s*\{", text)
    if not m:
        return None
    depth, i = 1, m.end()
    while depth:
        c = text[i]
        if text.startswith("/*", i):
            i = text.index("*/", i) + 2
            continue
        if c == '"':
            i = text.index('"', i + 1) + 1
            continue
        depth += {"{": 1, "}": -1}.get(c, 0)
        i += 1
    return text[m.end():i - 1]


# Words of a field's name that say nothing of what it is about, and the
# whole word a short one stands for
VAGUE = {"name", "job", "chords", "default"}
WHOLE = {"batt": "battery", "mv": "voltage"}


def names(comment, field):
    """Whether a comment speaks of `field`: a word of its name ("link" and
    "cable" of link_cable), or its plural, is a word of the comment, Wi-Fi
    read as wifi"""
    text = comment.lower().replace("-", "")
    words = [WHOLE.get(w, w) for w in re.findall(r"[a-z]+", field.split(".")[-1])]
    words = [w[:-1] if w.endswith("s") else w for w in words if len(w) > 2 and w not in VAGUE]
    return any(re.search(r"\b" + w + r"s?\b", text) for w in words)


def fields_of(body, prefix=""):
    """{field: (value, comment)} of a designated initializer's body. A field's
    comment is the one on its own line after it, else the one over it; a
    field with neither, right after one with a comment over it and no blank
    line between, has that one where it speaks of the field (a comment over
    two or three fields: the G350's Player 2 and Link Cable)."""
    out = {}
    i, n = 0, len(body)
    pending, group, last_line_end = None, None, 0
    while i < n:
        if body.startswith("/*", i):
            j = body.index("*/", i) + 2
            raw = body[i:j]
            line_start = body.rfind("\n", 0, i) + 1
            if body[line_start:i].strip() and out and last_line_end == line_start:
                # On the same line as the last field: that field's own
                key = list(out)[-1]
                out[key] = (out[key][0], comment_text(raw))
            else:
                pending = comment_text(raw)
            i = j
            continue
        if re.match(r"\n[ \t]*\n", body[i:i + 64]):
            group = None
        m = re.match(r"\.(\w+)\s*=\s*", body[i:])
        if not m:
            i += 1
            continue
        name = prefix + m.group(1)
        j = i + m.end()
        depth, k = 0, j
        while k < n:
            c = body[k]
            if body.startswith("/*", k):
                k = body.index("*/", k) + 2
                continue
            if c == '"':
                k = body.index('"', k + 1) + 1
                continue
            if c in "{(":
                depth += 1
            elif c in "})":
                depth -= 1
            if c == "," and depth == 0:
                break
            k += 1
        value = body[j:k].strip()
        if pending is not None:
            comment, group = pending, pending
        else:
            comment = group if group and names(group, name) else None
        pending = None
        out[name] = (value, comment)
        if value.startswith("{") and value.endswith("}"):
            out.update(fields_of(value[1:-1], name + "."))
        last_line_end = body.rfind("\n", 0, k) + 1
        i = k + 1
    return out


# ---- the values, from the C compiler --------------------------------------

READER = r"""
/* What tools/feature-matrix.py compiles: every field of every profile and
 * build, one a line */
#include <stdio.h>
#include <string.h>
#include "device/profile.h"
#include "device/build.h"
#include "pwron.h"

static void head(const char *w, const char *f, char t) { printf("%s\t%s\t%c\t", w, f, t); }
static void pb(const char *w, const char *f, const void *p, size_t n)
{ (void)n; head(w, f, 'b'); printf("%d\n", *(const bool *)p); }
static void pi(const char *w, const char *f, const void *p, size_t n)
{ (void)n; head(w, f, 'i'); printf("%d\n", *(const int *)p); }
static void pu(const char *w, const char *f, const void *p, size_t n)
{ (void)n; head(w, f, 'i'); printf("%u\n", *(const unsigned *)p); }
static void pf(const char *w, const char *f, const void *p, size_t n)
{ (void)n; head(w, f, 'f'); printf("%.9g\n", *(const float *)p); }
static void ps(const char *w, const char *f, const void *p, size_t n)
{ const char *s = *(const char *const *)p; (void)n; head(w, f, s ? 's' : 'n'); printf("%s\n", s ? s : ""); }
/* A pointer or a struct of its own: whether it is given at all */
static void pg(const char *w, const char *f, const void *p, size_t n)
{ const unsigned char *b = p; size_t i; int set = 0;
  if (n == sizeof(int)) { pi(w, f, p, n); return; }   /* an enum */
  for (i = 0; i < n; i++) if (b[i]) set = 1;
  head(w, f, 'g'); printf("%d\n", set); }
#define P(w, f, x) _Generic(&(x), const bool *: pb, const int *: pi, const unsigned *: pu, \
	const float *: pf, const char *const *: ps, default: pg)(w, f, &(x), sizeof (x))
"""


def compiled(fields, ids, images):
    """({id: {field: value}} of the profiles, the same of the builds): a
    bool, an int, a float, a string or None as the field's type is, and
    whether it is given at all (True, False) for a table or a struct"""
    lines = [READER, "int main(void)\n{\n\tconst dev_light_zone *z;\n"]
    for hid in ids:
        p = f"device_profile_{hid}"
        lines += [f'\tP("p.{hid}", "{f}", {p}.{f});\n' for f in fields]
        lines.append(f'\t{{ int n = 0; for (z = {p}.light_zones; z && z->word; z++) n++; '
                     f'P("p.{hid}", "(zones)", *(const int *)&n); }}\n')
        lines.append(f'\tif ({p}.pwron) {{ int a = {p}.pwron->times[0].ms, b = {p}.pwron->times[{p}.pwron->n - 1].ms; '
                     f'P("p.{hid}", "(pwron_min)", *(const int *)&a); P("p.{hid}", "(pwron_max)", *(const int *)&b); }}\n')
        lines += [f'\tif ({p}.panel_twin) P("p.{hid}", "(twin).{f}", {p}.panel_twin->{f});\n'
                  for f in fields if f.startswith("screen.")]
    members = struct_members(typedef_struct((DEV / "build.h").read_text(), "dev_build"))
    for image in images:
        lines += [f'\tP("b.{image}", "{f}", device_build_{image}.{f});\n' for f in members]
    lines.append("\treturn 0;\n}\n")
    sources = [DEV / f"{h}_profile.c" for h in ids] + [DEV / f"{i}_build.c" for i in images] + \
        sorted(DEV.glob("*_model.c")) + sorted(DEV.glob("*_coreopts.c"))
    with tempfile.TemporaryDirectory(prefix="feature-matrix-") as tmp:
        src, exe = Path(tmp) / "read.c", Path(tmp) / "read"
        src.write_text("".join(lines))
        cc = os.environ.get("CC", "cc").split()
        r = subprocess.run(cc + ["-std=gnu11", "-O0", f"-I{ROOT / 'src'}", "-o", str(exe), str(src)] +
                           [str(p) for p in sources] + ["-lm"], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(f"feature-matrix: the profiles do not compile, so no cell can be read:\n{r.stderr}")
        text = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
    make = {"b": lambda v: v == "1", "g": lambda v: v == "1", "i": int, "f": float, "s": str,
            "n": lambda v: None}
    profiles, builds = {h: {} for h in ids}, {i: {} for i in images}
    for line in text.splitlines():
        who, field, kind, value = line.split("\t", 3)
        table = profiles if who[0] == "p" else builds
        table[who[2:]][field] = make[kind](value)
    return profiles, builds


# ---- the enums and macros the values are by ------------------------------

def enum_index(text, name):
    m = re.search(r"\{([^}]*)\}\s*" + name + r"\s*;", strip_comments(text))
    return [w.strip().split("=")[0].strip() for w in m.group(1).split(",") if w.strip()]


def words_of(header, name):
    return enum_index((ROOT / "src" / header).read_text(), name)


LP = words_of("sidelights.h", "side_light_part")
LP_PARTS = [p for p in LP if p != "LP_COUNT"]
FNS = words_of("fnswitch.h", "fns_job")
WIFI = words_of("device/profile.h", "dev_wifi")
BRIGHT = words_of("device/profile.h", "dev_bright")
HELPERS = {m.group(1): 1 << int(m.group(2)) for m in
           re.finditer(r"\b(DEV_HELPER_[A-Z0-9_]+)\s*=\s*1u\s*<<\s*(\d+)", (DEV / "build.h").read_text())}
BOOST = int(re.search(r"^#define\s+BOOST_VOL_CELLS\s+(\d+)", (ROOT / "src" / "boost.h").read_text(), re.M).group(1))


def light_parts(value):
    """How many of MENU > LED Lights' parts a side_lights value shows"""
    return sum(1 for i in range(len(LP_PARTS)) if value & (1 << i))


# ---- Buildroot: an image's config as plastron merges it ------------------

def config_lines(path):
    """[(symbol, value or None for not set, comment over it)] of a defconfig
    or a fragment"""
    out, comment = [], []
    for line in path.read_text().splitlines():
        s = line.strip()
        m = re.match(r"^# (BR2_\w+) is not set$", s)
        if m:
            out.append((m.group(1), None, " ".join(comment)))
            continue
        m = re.match(r"^(BR2_\w+)=(.*)$", s)
        if m:
            out.append((m.group(1), m.group(2).strip('"'), " ".join(comment)))
            comment = []
            continue
        if s.startswith("#"):
            comment.append(s.lstrip("#").strip())
        elif not s:
            comment = []
    return out


class Image:
    """One image: its flavor, its merged config and what it carries"""

    def __init__(self, image, build):
        self.id = image
        found = [(board, facts) for name, flavors in plastron_flavors.flavors().items()
                 for board, facts in flavors if facts.get("DEVICE") == image]
        if len(found) != 1:
            raise SystemExit(f"feature-matrix: {len(found)} flavors say DEVICE={image} "
                             "(plastron/buildroot/board/*/*.flavor)")
        self.board, facts = found[0]
        self.files = [BR / "configs" / facts["DEFCONFIG"]] + \
            [BR / "board" / f for f in facts.get("FRAGMENTS", "").split()]
        self.config, self.where = {}, {}
        for path in self.files:
            for sym, value, comment in config_lines(path):
                self.config[sym] = value
                self.where[sym] = (path, comment)
        self.build = build
        self.parts = {part for sym, part in has_line() if self.on(sym)}
        self.overlays = [Path(p.replace("$(BR2_EXTERNAL_PX2_PATH)", str(BR)))
                         for p in (self.config.get("BR2_ROOTFS_OVERLAY") or "").split()]

    def on(self, sym):
        return self.config.get(sym) not in (None, "", "n")

    def why_off(self, sym, what):
        """Why the image lacks `sym`: the comment over its "is not set" line,
        else that no file of its config sets it"""
        path, comment = self.where.get(sym, (None, ""))
        name = f"`{sym}`"
        if path is not None and comment:
            return f"{comment} (`{rel(path)}`, {name} is not set)"
        files = ", ".join(f"`{rel(p)}`" for p in self.files)
        return f"its image does not carry {what}: no file of its config ({files}) sets {name}"

    def sh(self, name):
        """A HAS_ line of its card's start script, sd/<image>/device.sh: (on,
        the words beside it)"""
        return has_lines(self.id).get(name, (False, ""))

    def usb_host(self):
        """Whether its USB port is ever a host: usbrole's ROLE in the board's
        etc/default/usbrole, the last overlay's word"""
        role = None
        for o in self.overlays:
            path = o / "etc" / "default" / "usbrole"
            if path.exists():
                m = re.search(r"^ROLE=(\w+)", path.read_text(), re.M)
                role = m.group(1) if m else ""
        return role is not None and role != "device"

    def power_hold(self):
        """How long POWER is held, in ms, before its hwdog saves the card and
        turns it off: -p in the inittab, the last overlay's; 0 for none"""
        ms = 0
        for o in self.overlays:
            path = o / "etc" / "inittab"
            if path.exists():
                found = re.findall(r"^[^#\n]*/hwdog\b.*? -p (\d+)", path.read_text(), re.M)
                ms = int(found[-1]) if found else 0
        return ms

    def kernel_patches(self):
        """The patches its kernel is built with: BR2_LINUX_KERNEL_PATCH, or
        where its kernel is built outside Buildroot, its board's
        linux/patches after those of the board whose release-sources.sh its
        own runs"""
        value = self.config.get("BR2_LINUX_KERNEL_PATCH")
        if value:
            places = [Path(p.replace("$(BR2_EXTERNAL_PX2_PATH)", str(BR))) for p in value.split()]
        else:
            board = BR / "board" / self.board
            under = re.findall(r"^\. \S*/board/(\w+)/release-sources\.sh",
                               (board / "release-sources.sh").read_text(), re.M)
            places = [BR / "board" / b / "linux" / "patches" for b in under + [self.board]]
        out = []
        for p in places:
            found = [p] if p.is_file() else sorted(p.glob("*.patch"))
            if not found:
                raise SystemExit(f"feature-matrix: no kernel patches in {rel(p)}, which {self.id}'s image names")
            out += found
        return out

    def kernel_adds(self, words):
        """Whether one of those patches adds a line with `words`"""
        return any(re.search(r"^\+.*" + words, p.read_text(errors="replace"), re.M) for p in self.kernel_patches())

    def kernel_on(self, sym):
        """Whether its kernel's config has CONFIG_<sym>, the last word on it
        winning: the config file and its fragments, or <image>_defconfig as a
        file and as the patches change it, where a line only taken out is an
        option left off"""
        texts, last = [], None
        if self.config.get("BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE"):
            for key in ("CUSTOM_CONFIG_FILE", "CONFIG_FRAGMENT_FILES"):
                for p in (self.config.get("BR2_LINUX_KERNEL_" + key) or "").split():
                    texts.append(Path(p.replace("$(BR2_EXTERNAL_PX2_PATH)", str(BR))).read_text())
        else:
            name = f"{self.id}_defconfig"
            own = BR / "board" / self.board / "linux" / name
            if own.exists():
                texts.append(own.read_text())
            for p in self.kernel_patches():
                for part in re.split(r"^(?=diff --git )", p.read_text(errors="replace"), flags=re.M):
                    if re.match(r"diff --git .*/" + name + r"\n", part):
                        gone, now = (["\n".join(line[1:] for line in part.splitlines() if line[:1] == sign)
                                     for sign in "-+"])
                        texts.append(re.sub(r"^CONFIG_(\w+)=.*$", r"# CONFIG_\1 is not set", gone, flags=re.M) +
                                     "\n" + now)
        if not texts:
            raise SystemExit(f"feature-matrix: no kernel config found for {self.id}'s image")
        for text in texts:
            for m in re.finditer(r"^(?:CONFIG_" + sym + r"=(\w+)|# CONFIG_" + sym + r" is not set)$", text, re.M):
                last = m.group(1)
        return last in ("y", "m")

    def cable_net(self):
        """Its USB cable's own network (usb0), which the board's usbgadget
        script brings up for File Transfer over the cable"""
        return any(list(o.glob("etc/init.d/*usbgadget*")) for o in self.overlays)


def rel(path):
    return str(Path(path).relative_to(ROOT))


def has_line():
    """[(BR2 symbol, part)] of the "has" line of the image's
    /etc/zyperos/system that plastron's package/zyperos writes; a part on
    another condition (usbdrive-hold, on USBDRIVE_FACTS) with its own"""
    text = ZYPEROS_MK.read_text()
    m = re.search(r"printf 'has%s\\n' \"(.*)\"", text)
    if not m:
        raise SystemExit(f"feature-matrix: no has line in {rel(ZYPEROS_MK)}")
    return re.findall(r"\$\(if \$\((\w+)\), ([a-z0-9-]+)", m.group(1))


def has_lines(image):
    """{HAS_X: (on, the comment beside it)} of sd/<image>/device.sh"""
    out = {}
    for m in re.finditer(r"^(HAS_\w+)=(\d)[ \t]*(?:#[ \t]*(.*))?$", (ROOT / "sd" / image / "device.sh").read_text(), re.M):
        out[m.group(1)] = (m.group(2) == "1", m.group(3) or "")
    return out


# ---- a handheld ------------------------------------------------------------

class Handheld:
    def __init__(self, hid, image, images, installer, profiles, values):
        self.id, self.image_id = hid, image
        self.carried = hid != image
        self.img = images[image]
        self.path = DEV / f"{hid}_profile.c"
        text = self.path.read_text()
        body = initializer(text, f"device_profile_{hid}")
        if body is None:
            raise SystemExit(f"feature-matrix: no device_profile_{hid} in {rel(self.path)}")
        self.values = values
        self.said = fields_of(expanded(body, field_macros(text)))
        self.profiles = profiles
        self.name = self.v("name") or hid
        self.short = self.v("short_name") or self.name
        self.installer = installer

    def v(self, field):
        """A field's value, as the compiler has it"""
        return self.values[field]

    def helper(self, h):
        return bool(self.img.build["helpers"] & HELPERS[h])

    def unread(self):
        """The fields the compiler gives a value and the reading of the
        profile's comments did not see: its reasons cannot be trusted"""
        return [f for f, v in self.values.items() if v and not f.startswith("(") and
                not any(".".join(f.split(".")[:n]) in self.said for n in range(1, f.count(".") + 2))]

    def why(self, field, negative=True):
        """The profile's own words for a field: the sentences of the comment
        over it that say what it lacks, or the whole comment. A handheld
        another's image carries, with no comment there and the image's value,
        has the image's handheld's words."""
        comment = self.said.get(field, ("", None))[1]
        source = self
        if not comment and self.carried:
            other = self.profiles.get(self.image_id)
            if other and other.v(field) == self.v(field):
                comment, source = other.said.get(field, ("", None))[1], other
        if not comment:
            return None
        return f"{pick(comment, negative)} (`{rel(source.path)}`, `.{field}`)"


NEGATIVE = re.compile(r"\b(no|not|none|never|nothing|untried|without|cannot|off|lacks?|only|until|unknown)\b",
                      re.I)


def pick(comment, negative):
    sentences = re.split(r"(?<=[.!?])\s+(?=[A-Z(])", comment)
    if negative:
        said = [s for s in sentences if NEGATIVE.search(s)]
        if said:
            return " ".join(said)
    return comment


def installer_rows():
    """{id: its row} of the installers' data, and every string the data has
    (a board that names a handheld)"""
    data = json.loads(INSTALLER_DATA.read_text())
    rows = {h["id"]: h for h in data.get("handhelds", [])}
    words = set()

    def walk(x):
        if isinstance(x, dict):
            for v in x.values():
                walk(v)
        elif isinstance(x, list):
            for v in x:
                walk(v)
        elif isinstance(x, str):
            words.add(x)
    walk({k: v for k, v in data.items() if k != "handhelds"})
    return rows, words


def own_page(h):
    """The head of its page in site/handhelds/, {} where it has none: the one
    with its id as `device:`, or with its name as `name:`"""
    for p in sorted((ROOT / "site" / "handhelds").glob("*.html")):
        head = dict(re.findall(r"^(\w+):[ \t]*(.*)$", p.read_text().split("\n---", 1)[0], re.M))
        if head.get("device") == h.id or head.get("name") == h.name:
            return head
    return {}


def version_key(v):
    return [int(n) for n in v.split(".")]


def released_ids():
    path = ROOT / "config" / "devices"
    return {line.split("#", 1)[0].strip() for line in path.read_text().splitlines()} - {""}


def site_entries():
    data = json.loads((ROOT / "site" / "devices.json").read_text())
    return {e["id"]: e for e in data.get("devices", [])}


# ---- a cell --------------------------------------------------------------

class Cell:
    """why: the reason in one plain sentence, for people who test. how: what
    the tool read, with its file and field, for people who build. gap: its
    word in config/feature-gaps, None where it has no line"""
    def __init__(self, state, text=None, why=None, gap=None, links=(), how=None):
        self.state, self.text, self.why, self.gap, self.links, self.how = state, text or state, why, gap, links, how


def yes(text=None):
    return Cell(YES, text)


def partly(text, how, why=None):
    return Cell(PARTLY, text, why, how=how)


def no(how, text=None, why=None):
    return Cell(NO, text, why, how=how)


def unhelped(h, helper, what):
    return no(f"its image's build (`src/device/{h.image_id}_build.c`) carries no {what} (`{helper}`)")


def lacks(h, field, what):
    """No, with the profile's reason, or the field's own word where it has none"""
    return no(h.why(field) or f"its profile leaves `{field}` off ({what})")


# ---- the rows --------------------------------------------------------------

def wifi(h):
    v = WIFI[h.v("wifi")]
    if v == "DEV_WIFI_BUILTIN":
        return yes("Built in")
    if v == "DEV_WIFI_ADAPTER":
        return partly("USB adapter", h.why("wifi", negative=False) or
                      "no radio of its own: Wi-Fi comes from a USB adapter in its port (its profile's `wifi` is "
                      "`DEV_WIFI_ADAPTER`)")
    return lacks(h, "wifi", "no radio, and no adapter")


def has_wifi(h):
    return WIFI[h.v("wifi")] != "DEV_WIFI_NONE"


def hotspot(h):
    if not h.img.on("BR2_PACKAGE_HOSTAPD"):
        return no(h.img.why_off("BR2_PACKAGE_HOSTAPD", "hostapd"))
    if not has_wifi(h):
        return lacks(h, "wifi", "no radio to make one")
    return yes()


def bluetooth(h):
    return yes() if h.v("bluetooth") else lacks(h, "bluetooth", "no Bluetooth")


def player2(h):
    return yes() if h.v("player2") else lacks(h, "player2", "not built and tried on it")


def link_wifi(h):
    return yes() if h.v("link_wifi") else lacks(h, "link_wifi", "not tried on it")


def link_cable(h):
    return yes() if h.v("link_cable") else lacks(h, "link_cable", "its port is not a host for another")


def sync(h):
    if "syncthing" in h.img.parts:
        return yes()
    return no(h.img.why_off("BR2_PACKAGE_SYNCTHING", "Syncthing"))


def flash_drive(h):
    on, words = h.img.sh("HAS_USBDRIVE")
    if "usbdrive" in h.img.parts and on:
        return yes()
    if "usbdrive" in h.img.parts:
        return no(f"its image carries usbdrive and its start script leaves it off (`sd/{h.image_id}/device.sh`, "
                  f"`HAS_USBDRIVE=0`{': ' + words if words else ''})")
    return no(h.img.why_off("BR2_PACKAGE_USBDRIVE", "usbdrive"))


def phone_net(h):
    if not h.img.usb_host():
        return no("its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)")
    if not h.img.kernel_on("USB_NET_RNDIS_HOST"):
        return no("its kernel leaves out the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`)")
    return yes()


def usb_pads(h):
    if h.img.usb_host() and h.img.kernel_on("USB_HID"):
        return yes()
    if not h.img.usb_host():
        return no("its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)")
    return no("its kernel leaves out USB keyboards and pads (`CONFIG_USB_HID`)")


def ssh(h):
    return yes() if h.img.on("BR2_PACKAGE_DROPBEAR") else no(h.img.why_off("BR2_PACKAGE_DROPBEAR", "dropbear"))


def home(h):
    if h.v("chords.home_key"):
        return yes("HOME key")
    if h.v("chords.home_chord"):
        return yes("MENU+START")
    return lacks(h, "chords.home_chord", "no Home chord")


def brightness(h):
    return yes("F1/F2" if BRIGHT[h.v("chords.bright")] == "DEV_BRIGHT_KEYS" else "MENU+VOL")


def battery_chord(h):
    if h.v("chords.battery_chord"):
        return yes()
    return lacks(h, "chords.battery_chord", "L2+R2 flashes the level on lights of its own")


def sticks(h):
    if h.v("stick_gains"):
        return yes()
    return lacks(h, "stick_gains", "no sticks whose reader takes a gain")


def jack(h):
    """The device files answer it: RK_JACK where they share the Rockchip
    one, else plat_headphones_present"""
    for name in (h.image_id, h.img.build["backend"]):
        f = DEV / f"{name}.c"
        if not f.exists():
            continue
        text = strip_comments(f.read_text())
        m = re.search(r"^\s*#define RK_JACK\s+(\d)", text, re.M)
        if m:
            return yes() if m.group(1) == "1" else no(f"`{rel(f)}` says `RK_JACK 0`")
        if "plat_headphones_present" in text:
            break
    else:
        return no("its device file has no `plat_headphones_present`")
    return yes()


def usb_dac(h):
    if not h.img.usb_host():
        return no("its board's `etc/default/usbrole` says `ROLE=device`")
    if not h.img.kernel_on("SND_USB_AUDIO"):
        return no("its kernel's config leaves out `CONFIG_SND_USB_AUDIO`")
    return yes()


def video_out(h):
    texts = [strip_comments(f.read_text()) for n in {h.image_id, h.img.build["backend"]}
             if (f := DEV / f"{n}.c").exists()]
    return yes() if any("plat_display_changed" in t for t in texts) else \
        no("its device file moves the picture to no other display (`plat_display_changed`)")


def cable_files(h):
    return yes() if h.img.cable_net() else no("its board has no `usbgadget` script, the cable's network")


def port_rumble(h):
    """A port asks the pad it reads, so the motor has to be the pad's"""
    if not h.helper("DEV_HELPER_PORTS"):
        return unhelped(h, "DEV_HELPER_PORTS", "PortMaster")
    if not h.v("rumble"):
        return no("its profile's `rumble` is off")
    return yes() if h.img.kernel_adds("has_rumble") else no("its pad's driver has no force feedback")


# The systems whose games it records, a field that comes with the recorder
REC = [f for f in profile_fields() if f == "rec_systems"]


def recording(h):
    if not REC:
        return no("no recorder in this tree: the profile has no `rec_systems`")
    return yes() if h.v("rec_systems") else no("its profile has no `rec_systems`")


def rumble(h):
    return yes() if h.v("rumble") else lacks(h, "rumble", "no motor ZyperOS runs")


def fn_switch(h):
    """Yes, with its job on a new card by the database's word (fns_job_id)"""
    if not h.v("fn_switch"):
        return lacks(h, "fn_switch", "no FN switch")
    at = h.v("fn_switch_job")
    m = re.search(r"ids\[FNS_JOBS\]\s*=\s*\{([^}]*)\}", (ROOT / "src" / "fnswitch.h").read_text())
    words = re.findall(r'"([^"]*)"', m.group(1)) if m else []
    return yes(words[at].capitalize() if at < len(words) else FNS[at])


def screen(h):
    w, hh = h.v("screen.panel_w"), h.v("screen.panel_h")
    if h.v("screen.turn") in (90, 270):
        w, hh = hh, w
    if not h.v("panel_twin"):
        return yes(f"{w}x{hh}")
    w2, h2 = h.v("(twin).screen.panel_w"), h.v("(twin).screen.panel_h")
    if h.v("(twin).screen.turn") in (90, 270):
        w2, h2 = h2, w2
    return yes(f"{w}x{hh} or {w2}x{h2}")


def screen_colors(h):
    return yes() if h.v("screen_colors") else lacks(h, "screen_colors", "no gamma table on its display")


def gpu_shaders(h):
    return yes() if h.v("gpu_shaders") else lacks(h, "gpu_shaders", "its old screens are not a GPU's pass")


def gpu_frames(h):
    return yes() if h.v("gpu_frames") else lacks(h, "gpu_frames", "no GPU frames for a core")


def speakers(h):
    return yes("Mono" if h.v("speaker_mono") else "Stereo")


def boost(h):
    full = BOOST
    cells = h.v("boost_vol_cells") or full
    if cells < full:
        return partly(f"{cells} of {full} cells", h.why("boost_vol_cells", negative=False) or
                      f"its profile's `boost_vol_cells` is {cells}")
    return yes(f"{full} cells")


def equalizer(h):
    if h.img.on("BR2_PACKAGE_ZYPEROS_EQ"):
        return yes()
    return no(h.img.why_off("BR2_PACKAGE_ZYPEROS_EQ", "zyperos-eq"))


def charge_limit(h):
    if not h.v("no_charge_limit"):
        if h.img.kernel_adds("charge_control_end_threshold|CHARGE_CONTROL_END_THRESHOLD"):
            return yes()
        return no("its charger's driver has no limit to set: no patch of its kernel adds "
                  "`charge_control_end_threshold`")
    return no(h.why("no_charge_limit") or "its profile's `no_charge_limit` is true: a charger the system cannot stop")


def batt_empty(h):
    mv = h.v("batt_empty_mv")
    if mv:
        return yes(f"{mv / 1000:.2f} V")
    return no(h.why("batt_empty_mv", negative=False) or "its profile gives no `batt_empty_mv`: the level's rule alone")


def side_lights(h):
    n = light_parts(h.v("side_lights"))
    if n == 0:
        return lacks(h, "side_lights", "no lights of its own")
    if n < len(LP_PARTS):
        return partly(f"{n} of {len(LP_PARTS)} parts", h.why("side_lights", negative=False) or
                      f"its profile's `side_lights` names {n} of the parts")
    return yes(f"All {n} parts")


def light_color(h):
    if h.v("one_light"):
        return partly("One light, two colors", h.why("one_light", negative=False) or
                      "one LED of two colors (its profile's `one_light`)")
    if not h.v("rgb_lights"):
        return lacks(h, "rgb_lights", "its lights are not RGB")
    n = h.v("(zones)")
    if n:
        return yes(f"Yes, {n} zones")
    return partly("No zones", h.why("rgb_lights") or "its profile names no `light_zones`")


def watchdog(h):
    return yes() if h.img.on("BR2_PACKAGE_HWDOG") else no(h.img.why_off("BR2_PACKAGE_HWDOG", "hwdog"))


def turn_on(h):
    if not h.v("pwron"):
        return no("its profile names no power chip that keeps the time (`pwron`)")
    return yes(f"{h.v('(pwron_min)') / 1000:.1f} to {h.v('(pwron_max)') / 1000:.1f} s")


def power_hold(h):
    ms = h.img.power_hold()
    return yes(f"Held {ms / 1000:g} s") if ms else no("its inittab gives `hwdog` no `-p`")


def temperature(h):
    return lacks(h, "thermal_zones", "no thermal zone read") if not h.v("thermal_zones") else yes()


def slow_down(h):
    if h.v("throttle.tree_c"):
        return yes(f"{h.v('throttle.def_c')} C")
    return no("its profile's `throttle` is left out: its kernel's own trips stay as they are")


def reads_in(words):
    """Whether a source of the launcher, its device files or its helpers has
    `words`"""
    return any(re.search(words, p.read_text(errors="replace"))
               for d in ("src", "src/device", "tools") for p in (ROOT / d).glob("*.c"))


def lid(h):
    texts = [strip_comments((DEV / f"{n}.c").read_text()) for n in {h.image_id, h.img.build["backend"]}
             if (DEV / f"{n}.c").exists()]
    if any("SW_LID" in t for t in texts):
        return yes()
    return no("its device file reads no lid switch (`SW_LID`)")


def sleep(h):
    if reads_in(r"/sys/power/state"):
        return yes()
    return no("nothing in the launcher suspends the system")


def card2(h):
    if h.v("card_slots") == 2:
        return yes(h.v("slot2_name") or "Yes")
    return no("one card slot (its profile's `card_slots`)", "One slot")


def ports(h):
    if not h.helper("DEV_HELPER_PORTS"):
        return no(f"its image's build (`src/device/{h.image_id}_build.c`) carries no PortMaster (`DEV_HELPER_PORTS`)")
    if not h.helper("DEV_HELPER_PORTKEYS"):
        return partly("No portkeys", f"`src/device/{h.image_id}_build.c` carries no portkeys "
                      "(`DEV_HELPER_PORTKEYS`): no MENU, volume or POWER over a port")
    return yes()


def ports32(h):
    if h.img.on("BR2_PACKAGE_LIB32"):
        return yes()
    return no(h.img.why_off("BR2_PACKAGE_LIB32", "the 32-bit libraries"))


def desktop_gl(h):
    if not h.helper("DEV_HELPER_PORTS"):
        return unhelped(h, "DEV_HELPER_PORTS", "PortMaster")
    if h.img.on("BR2_PACKAGE_LIBGLVND"):
        return yes()
    return no(h.img.why_off("BR2_PACKAGE_LIBGLVND", "libglvnd, desktop OpenGL's library"))


def pico8fx(h):
    if h.helper("DEV_HELPER_P8FX"):
        return yes()
    return no(f"its image's build (`src/device/{h.image_id}_build.c`) carries no `DEV_HELPER_P8FX`")


def update(h):
    if h.helper("DEV_HELPER_UPDATE"):
        return yes()
    return no(f"its image's build (`src/device/{h.image_id}_build.c`) carries no `DEV_HELPER_UPDATE`")


def gpio(h):
    return lacks(h, "gpio", "no GPIO table") if not h.v("gpio") else yes()


def usb_5v(h):
    return lacks(h, "usb_5v", "no regulator named for the port's 5 V") if not h.v("usb_5v") else yes(f"`{h.v('usb_5v')}`")


def model(h):
    if not h.v("model"):
        return no("its profile has no `model` yet (step 5)", why="nobody has drawn it yet")
    if h.v("model_borrowed"):
        return partly("Borrowed", "its `model` is another handheld's", "it shows another handheld's drawing")
    return yes()


def installer(h):
    rows, words = h.installer
    if h.id in rows:
        return yes("Yes, In testing" if not rows[h.id].get("released") else "Yes")
    if h.carried:
        board = BR / "board" / h.img.board
        named = h.id in words or any(re.search(r"\bzy_handheld[ =]" + h.id + r"\b", p.read_text())
                                     for p in board.glob("*.cmd"))
        if named:
            return yes(f"On the {h.profiles[h.image_id].short}'s card")
    return no("no row in the installers' data (`installer/src-tauri/src/cards.rs`, "
              "`make installer-data`), and its image's boards do not name it",
              why="the installer does not list it yet")


def release(h):
    if (h.image_id if h.carried else h.id) in released_ids():
        # Its image is in a release: its page says since which
        since = own_page(h).get("since")
        latest = json.loads((ROOT / "site" / "release.json").read_text())["latest"]
        if since and version_key(since) > version_key(latest):
            return no("`site/release.json`'s `latest`, and its page's `since`", "In testing",
                      f"it comes with {since}, and {latest} is the newest release")
        return yes()
    return no("`config/devices` does not list it", "In testing", "it joins at its first release")


def page(h):
    if (ROOT / "docs" / "devices" / f"{h.id}.md").exists():
        return yes()
    other = ROOT / "docs" / "devices" / f"{h.image_id}.md"
    if h.carried and other.exists() and h.name in other.read_text():
        on = h.profiles[h.image_id].short
        return partly(f"On the {on}'s", f"no `docs/devices/{h.id}.md`; `{rel(other)}` names the {h.name}",
                      f"what is known about its hardware is in the {on}'s notes")
    return no(f"no `docs/devices/{h.id}.md`", why="what is known about its hardware is on no page of its own yet")


def site(h):
    entries = site_entries()
    if h.id in entries:
        return yes("Yes, In testing" if entries[h.id].get("test") else "Yes")
    if own_page(h):   # one with no place in the site's picker has a page all the same
        return yes()
    return no("no entry in `site/devices.json`, and no page in `site/handhelds/`", why="the site does not show it yet")


# ---- a port's material: the parts tools/port-complete.py looks for --------

MATERIAL = "Material"
_port = []


def port_parts():
    """tools/port-complete.py, its reading of the tree, the guide's table of a
    complete port and config/port-gaps' reasons: read once"""
    if not _port:
        spec = importlib.util.spec_from_file_location("port_complete", ROOT / "tools" / "port-complete.py")
        pc = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(pc)
        try:
            tree = pc.Tree(ROOT)
            parts = pc.table(tree)
        except pc.Bad as e:
            raise SystemExit(f"feature-matrix: tools/port-complete.py cannot read the tree: {e}")
        why = {}
        for line in tree.read(pc.GAPS).splitlines():
            got = line.split(None, 2)
            if len(got) == 3 and not line.startswith("#"):
                why[(got[0], got[1])] = got[2]
        _port.append((pc, tree, parts, why))
    return _port[0]


def material(part, why, only=None, also=None):
    """A cell from a part of "What a complete port has": Yes where the look
    finds nothing missing. only: the missing files of the part that are this
    row's. also: a second part, where it is for the handheld"""
    def decide(h):
        pc, tree, parts, known = port_parts()
        mine = tree.all[h.id]
        missing = []
        for k in (part, also):
            if k and parts[k][1](mine):
                missing += [m for m in pc.PARTS[k](tree, mine) if only is None or only(m)]
        if not missing:
            return yes()
        return no("`make check-port-complete` misses " + "; ".join(missing), why=known.get((h.id, part), why))
    return decide


def ends(*tails):
    return lambda missing: missing.split(" (")[0].endswith(tails)


# A row: its group and name, its rule in words, the function that makes
# each cell, what it reads, what a port adds and checks for it, and the
# guide's section. `reads` names what the rule reads, for the checks below:
# profile fields ("chords.x" for dev_chords'), build helpers (DEV_HELPER_*),
# Buildroot packages ("pkg:" and the symbol after BR2_PACKAGE_) and the has
# line's parts ("part:"). `needs` is [(said, has, why)]: a handheld whose
# profile says `said` (None: every handheld) and whose image fails `has`
# contradicts itself.
def row(group, name, rule, decide, reads=(), add="", check="", guide=None, needs=None, since=None):
    """since: the first release that has the feature, for one that no release has yet"""
    return {"since": since, "group": group, "name": name, "rule": rule, "decide": decide, "reads": set(reads),
            "add": add, "check": check, "guide": guide, "needs": needs or []}


def needs_pkg(sym):
    return lambda h: h.img.on("BR2_PACKAGE_" + sym)


ROWS = [
    row("Connections", "Wi-Fi",
        "Yes where the profile's `wifi` is `DEV_WIFI_BUILTIN`, Partly (a USB adapter) where it is "
        "`DEV_WIFI_ADAPTER`, No where it is `DEV_WIFI_NONE`",
        wifi, ["wifi", "pkg:WPA_SUPPLICANT", "pkg:LINUX_FIRMWARE", "pkg:WIRELESS_REGDB",
               "pkg:USB_MODESWITCH_DATA", "pkg:AIC8800", "pkg:AIC8800_FIRMWARE", "pkg:RK915", "pkg:XR829_FIRMWARE"],
        add="the profile's `wifi`; in its image, `wpa_supplicant` with nl80211 and the chip's driver and "
            "firmware (or, for adapters, the Pixel 2's `linux-firmware` options, `aic8800` and "
            "`usb_modeswitch_data`)",
        check="`make check-devices`, `make check-modeswitch` (adapters)",
        guide="wi-fi-file-transfer-with-no-network",
        needs=[("wifi", needs_pkg("WPA_SUPPLICANT"), "a Wi-Fi radio, and no `wpa_supplicant` in its image")]),
    row("Connections", "Hotspot (Wi-Fi File Transfer with no network)",
        "Yes where it has Wi-Fi and its image carries hostapd (the \"has\" line's `hostapd`, "
        "`plat_system_has`)",
        hotspot, ["part:hostapd", "pkg:HOSTAPD", "pkg:RTL8188EU"],
        add="`hostapd` with nl80211 in its image (`board/zyperos/zyperos.config` has it for the Rockchip "
            "images; an A133 image's defconfig names it)",
        check="`make check-captive`, `make check-p2page`",
        guide="wi-fi-file-transfer-with-no-network"),
    row("Connections", "Bluetooth",
        "Yes where the profile's `bluetooth` is true",
        bluetooth, ["bluetooth", "DEV_HELPER_BTPLAYER", "DEV_HELPER_BTALSA", "pkg:BLUEZ5_UTILS",
                    "pkg:BLUEZ_ALSA"],
        add="the profile's `bluetooth`; `bluez5_utils` and `bluez-alsa` in its image; `DEV_HELPER_BTPLAYER` "
            "and `DEV_HELPER_BTALSA` in its build",
        check="`make check-devices`, `make check-pcmmix`",
        guide="bluetooth",
        needs=[("bluetooth", needs_pkg("BLUEZ5_UTILS"), "Bluetooth, and no `bluez5_utils` in its image"),
               ("bluetooth", lambda h: h.helper("DEV_HELPER_BTALSA"),
                "Bluetooth, and no `DEV_HELPER_BTALSA` in its image's build")]),
    row("Connections", "NES Player 2",
        "Yes where the profile's `player2` is true (built and tried on it)",
        player2, ["player2", "DEV_HELPER_P2D"],
        add="the profile's `player2` once it is tried; `DEV_HELPER_P2D` in its build",
        check="`make check-p2`, `make check-p2d`, `make check-p2page`",
        guide="player-2",
        needs=[("player2", lambda h: h.helper("DEV_HELPER_P2D"),
                "Player 2, and no `DEV_HELPER_P2D` (its server) in its image's build")]),
    row("Connections", "Link Cable over Wi-Fi",
        "Yes where the profile's `link_wifi` is true",
        link_wifi, ["link_wifi"],
        add="the profile's `link_wifi` once it is tried",
        check="`make check-link`, `make check-link-cut`",
        guide="link-cable",
        needs=[("link_wifi", has_wifi, "the Link Cable over Wi-Fi, and no Wi-Fi (`wifi`)")]),
    row("Connections", "Link Cable over one USB-C cable",
        "Yes where the profile's `link_cable` is true: a port that can be the host for the other one",
        link_cable, ["link_cable", "pkg:USBROLE"],
        add="the profile's `link_cable`; `usbrole` in its image, and its board's `etc/default/usbrole`",
        check="`make check-link`, `make check-usbrole`, `make check-link-cut`",
        guide="link-cable",
        needs=[("link_cable", needs_pkg("USBROLE"), "the Link Cable over a cable, and no `usbrole` in its image")]),
    row("Connections", "Sync",
        "Yes where its image carries Syncthing (the \"has\" line's `syncthing`)",
        sync, ["part:syncthing", "pkg:SYNCTHING"],
        add="`BR2_PACKAGE_SYNCTHING=y` in its image's defconfig",
        check="`make check-sync`",
        guide="sync",
        needs=[(None, lambda h: "syncthing" in h.img.parts or not (has_wifi(h) or h.img.cable_net()),
                "a network (Wi-Fi, or its cable's own) and no Syncthing in its image")]),
    row("Connections", "Flash Drive",
        "Yes where its image carries usbdrive (the \"has\" line's `usbdrive`) and its start script runs it "
        "(`HAS_USBDRIVE` in `sd/<image>/device.sh`)",
        flash_drive, ["part:usbdrive", "part:usbdrive-hold", "pkg:USBDRIVE", "sh:HAS_USBDRIVE"],
        add="`usbdrive` in its image, with its board's facts where its port is a host by default "
            "(`USBDRIVE_FACTS`), and `HAS_USBDRIVE=1` in `sd/<id>/device.sh`",
        check="`make check-usbdrive`, `make check-usbhold`",
        guide="plugging-into-a-computer",
        needs=[(None, lambda h: not h.img.sh("HAS_USBDRIVE")[0] or "usbdrive" in h.img.parts,
                "Flash Drive (`HAS_USBDRIVE=1`), and no `usbdrive` in its image")]),
    row("Connections", "A phone's internet over USB",
        "Yes where its port can be a USB host (usbrole's `ROLE` in its board's `etc/default/usbrole`) and its "
        "kernel has the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`)",
        phone_net, ["pkg:USBROLE"],
        add="`CONFIG_USB_NET_RNDIS_HOST` in its kernel and a port that powers a phone; `plat_phone_link` in its "
            "platform layer (`src/device/usbhost.c`)",
        check="`make check-usbrole`", guide="plugging-something-in"),
    row("Connections", "USB pads and keyboards",
        "Yes where its port can be a USB host and its kernel has `CONFIG_USB_HID`",
        usb_pads, ["pkg:USBROLE"],
        add="`CONFIG_USB_HID` in its kernel and a port that powers one", check=""),
    row("Connections", "Sound on a USB-C DAC",
        "Yes where its port can be a USB host and its kernel has `CONFIG_SND_USB_AUDIO`",
        usb_dac, ["pkg:USBROLE"],
        add="`CONFIG_SND_USB_AUDIO` in its kernel, a port that powers one, and `plat_usb_audio_present` in its "
            "platform layer", check="`make check-audioout`"),
    row("Connections", "File Transfer over the cable",
        "Yes where its board's `usbgadget` script gives the cable a network of its own",
        cable_files, [],
        add="its board's `etc/init.d/S*usbgadget`; `plat_cable_link` in its platform layer",
        check="`make check-cableway`", guide="file-transfer"),
    row("Connections", "SSH over the cable",
        "Yes where its image carries dropbear (its flavor's `IMAGE_NEEDS`)",
        ssh, ["pkg:DROPBEAR"],
        add="`dropbear` in its image, and `IMAGE_NEEDS` in its flavor",
        check="`make check-plastron-flavors`",
        guide="ssh-over-the-cable"),

    row("Controls", "Home",
        "Yes where the profile's chords have `home_key` (a HOME key) or `home_chord` (MENU+START held)",
        home, ["chords.home_chord", "chords.home_key", "DEV_HELPER_ZYHOME", "sh:HAS_ZYHOME"],
        add="`chords.home_chord` (or `home_key`); `DEV_HELPER_ZYHOME` in its build; its row in "
            "`tools/zyhome-check.c`'s `FACTS`",
        check="`make check-zyhome`, `make check-devices`",
        needs=[("chords.home_chord", lambda h: h.helper("DEV_HELPER_ZYHOME"),
                "Home's chord, and no zyhome (`DEV_HELPER_ZYHOME`) in its image's build")]),
    row("Controls", "Brightness",
        "F1/F2 where the profile's `chords.bright` is `DEV_BRIGHT_KEYS`, else MENU with a volume key",
        brightness, ["chords.bright"],
        add="`chords.bright`", check="`make check-inmodel`, `make check-tour-chords`"),
    row("Controls", "Battery on the lights (L2+R2)",
        "Yes where the profile's `chords.battery_chord` is true",
        battery_chord, ["chords.battery_chord"],
        add="`chords.battery_chord` (and `lr2_taps`)", check="`make check-inmodel`"),
    row("Controls", "Stick calibration",
        "Yes where the profile's `stick_gains` is true",
        sticks, ["stick_gains"],
        add="the profile's `stick_gains`; a sticks reader, `src/device/<name>_sticks.c`, named by its "
            "build's `sticks`",
        check="`make check-stickcal`, `make check-platform-hooks`",
        needs=[("stick_gains", lambda h: bool(h.img.build["sticks"]),
                "sticks to calibrate, and no sticks reader in its image's build (`sticks`)")]),
    row("Controls", "Rumble",
        "Yes where the profile's `rumble` is true",
        rumble, ["rumble"],
        add="the profile's `rumble`; `plat_rumble_buzz` in its platform layer and `diatom_port_rumble` in "
            "its Diatom port",
        check="`make check-rumble`, `make check-devices`",
        guide="rumble"),
    row("Controls", "FN Switch",
        "Yes where the profile's `fn_switch` is true; the cell names `fn_switch_job`, its job on a new card",
        fn_switch, ["fn_switch", "fn_switch_job"],
        add="the profile's `fn_switch` and `fn_switch_job`; `plat_fn_switch` in its platform layer",
        check="`make check-fnswitch`, `make check-fnswitch-walk`"),

    row("Display", "Screen",
        "The panel's pixels as the launcher draws them (the profile's `screen`, turned), and its other "
        "board's (`panel_twin`)",
        screen, ["screen.panel_w", "screen.panel_h", "screen.turn", "panel_twin"],
        add="the profile's `screen`", check="`make check-devices`, `make check-canvasfit`, "
        "`make check-shaderdemo`"),
    row("Display", "Screen Colors and Night Mode",
        "Yes where the profile's `screen_colors` is true (a gamma table between the frame and the panel): both rows "
        "follow it (`plat_night_here`)",
        screen_colors, ["screen_colors"],
        add="the profile's `screen_colors`; `plat_screen_colors` in its platform layer",
        check="`make check-panelgamma` (or `check-panelgamma-sunxi`), `make check-ingame-colors`",
        guide="screen-colors-and-night-mode"),
    row("Display", "GPU shaders",
        "Yes where the profile's `gpu_shaders` is true (Diatom's old screens are a GPU's pass)",
        gpu_shaders, ["gpu_shaders"],
        add="the profile's `gpu_shaders`; its row in `tools/gpu-upright-check.py`'s `PORTS`",
        check="`make check-gpu-upright`", guide="shaders"),
    row("Display", "GPU consoles (N64, Dreamcast, PSP, Saturn)",
        "Yes where the profile's `gpu_frames` is true",
        gpu_frames, ["gpu_frames"],
        add="the profile's `gpu_frames`", check="`make check-gpuframes`"),
    row("Display", "Picture on a TV",
        "Yes where its device file moves the picture to a display that is plugged in (`plat_display_changed`)",
        video_out, [],
        add="the kernel's driver of its video output, and `plat_display_changed` in its platform layer",
        check=""),

    row("Sound", "Speakers",
        "Mono where the profile's `speaker_mono` is true, else stereo; a mono case can have two speakers on the "
        "one path",
        speakers, ["speaker_mono"],
        add="the profile's `speaker_mono`", check="`make check-audioout`"),
    row("Sound", "Headphones noticed when they go in",
        "Yes where its device file reads the jack (`RK_JACK`, `plat_headphones_present`): the headphones' mark and "
        "their own volume",
        jack, [],
        add="the jack's line in its tree, and `RK_JACK` or `plat_headphones_present` in its platform layer",
        check="`make check-audioout`"),
    row("Sound", "Volume boost",
        f"The profile's `boost_vol_cells`, or every handheld's {BOOST} where it gives none; "
        "Partly where it gives fewer",
        boost, ["boost_vol_cells"],
        add="`boost_vol_cells` where its speaker takes fewer cells than the rest",
        check="`make check-boost`", guide="past-the-top-the-boost"),
    row("Sound", "Equalizer over ports",
        "Yes where its image carries zyperos-eq",
        equalizer, ["pkg:ZYPEROS_EQ"],
        add="`zyperos-eq` in its image", check="`make check-eqplugin`", guide="equalizer"),

    row("Power and lights", "Charge Limit",
        "Yes where its kernel's charger driver takes a limit (a patch adds `charge_control_end_threshold`), "
        "unless the profile's `no_charge_limit` is true (a charger the system cannot stop)",
        charge_limit, ["no_charge_limit"],
        add="`charge_control_end_threshold` in its charger's kernel driver, or `no_charge_limit` where a charger "
            "of its own feeds the battery",
        check="`make check-gauge`", guide="battery-care"),
    row("Power and lights", "Saves before the battery cuts out",
        "The profile's `batt_empty_mv`: under it, the launcher saves and powers off; No where it gives none",
        batt_empty, ["batt_empty_mv"],
        add="`batt_empty_mv` once a unit's cutoff is measured under load",
        check="`make check-battempty`"),
    row("Power and lights", "LED Lights",
        f"The parts of MENU > LED Lights the profile's `side_lights` shows: Yes for all {len(LP_PARTS)}, "
        "Partly for some, No for none",
        side_lights, ["side_lights", "pkg:GAUGE"],
        add="the profile's `side_lights`; plastron's `gauge` in its image, and its board's gauge file",
        check="`make check-sidelights`, `make check-gauge`",
        needs=[("side_lights", needs_pkg("GAUGE"), "side lights, and no `gauge` in its image")]),
    row("Power and lights", "LED Lights' Color",
        "Yes where the profile's `rgb_lights` is true, with the zones of its `light_zones`; Partly where it "
        "names no zones, or where its one light has two colors (`one_light`)",
        light_color, ["rgb_lights", "light_zones", "one_light"],
        add="`rgb_lights` and `light_zones`, or `one_light`; `FRAME_LEVELS` and `FRAME_ZONES` in its board's gauge file",
        check="`make check-rgb-lights`, `make check-devices`",
        needs=[("rgb_lights", lambda h: light_parts(h.v("side_lights")) > 0,
                "RGB lights, and no `side_lights`"),
               ("light_zones", lambda h: h.v("rgb_lights"), "`light_zones`, and no `rgb_lights`")]),
    row("Power and lights", "Hardware watchdog",
        "Yes where its image carries hwdog",
        watchdog, ["pkg:HWDOG"],
        add="`hwdog` in its image, its inittab lines, the kernel's watchdog driver and the tree's node "
            "(step 4)",
        check="`make check-hwdog-devices`"),
    row("Power and lights", "How long POWER is held to turn it on",
        "The times of the power chip the profile's `pwron` names: MENU > Power Button > Turn On",
        turn_on, ["pwron"],
        add="the profile's `pwron`, its power chip from `src/device/pwron_chips.h`",
        check="`make check-pwron`, `make check-power-walk`", since="1.1.3"),
    row("Power and lights", "Safe power off from a freeze",
        "Yes where its inittab gives hwdog `-p`: POWER held that long saves the card and turns it off, before "
        "the power chip cuts the power itself",
        power_hold, ["pkg:HWDOG"],
        add="`-p` on hwdog's two inittab lines, under the time its power chip cuts the power at",
        check="`make check-hwdog`", since="1.1.3"),
    row("Power and lights", "Temperature",
        "Yes where the profile names its `thermal_zones`",
        temperature, ["thermal_zones"],
        add="the profile's `thermal_zones`, by its device tree's names", check="`make check-devices`"),
    row("Power and lights", "Slow Down At",
        "Yes where the profile's `throttle` names its kernel's trip; the cell is where it stands on a new card",
        slow_down, ["throttle.trip", "throttle.tree_c", "throttle.def_c"],
        add="the profile's `throttle`, by its device tree's cooling maps (an RK3326's is `DEV_THROTTLE_PX30`)",
        check="`make check-devices`"),
    row("Power and lights", "Sleep",
        "Yes where the launcher suspends the system (`/sys/power/state`)",
        sleep, [], check=""),
    row("Power and lights", "Closing the lid",
        "Yes where its device file reads its lid's switch (`SW_LID`)",
        lid, [], add="its lid's switch, where it has a lid, once the shared hook is there (Known gaps)", check=""),

    row("Storage", "Second card slot",
        "The second slot's name where the profile's `card_slots` is 2",
        card2, ["card_slots", "slot2_name", "part:cardslot", "pkg:CARDSLOT", "pkg:DOSFSTOOLS",
                "pkg:E2FSPROGS"],
        add="`card_slots` and `slot2_name`; `cardslot` in its image and its board's "
            "`etc/default/cardslot` (step 2)",
        check="`make check-cardslot-image`, `make check-card2`",
        needs=[("card_slots", lambda h: h.v("card_slots") != 2 or "cardslot" in h.img.parts,
                "a second card slot, and no `cardslot` in its image")]),

    row("Games and ports", "PortMaster ports",
        "Yes where its image's build carries PortMaster (`DEV_HELPER_PORTS`) and portkeys over a port "
        "(`DEV_HELPER_PORTKEYS`)",
        ports, ["DEV_HELPER_PORTS", "DEV_HELPER_PORTKEYS", "sh:HAS_PORTS", "sh:HAS_PORTMASTER",
                "sh:HAS_PORTKEYS"],
        add="`DEV_HELPER_PORTS` and `DEV_HELPER_PORTKEYS` in its build; `tools/pkdev_<backend>.c`; "
            "`HAS_PORTS` and the rest in `sd/<id>/device.sh`",
        check="`make check-portkernel`, `make check-portlibs`, `make check-pkkeys`",
        guide="portmaster",
        needs=[("name", lambda h: h.helper("DEV_HELPER_PORTS") == h.img.sh("HAS_PORTS")[0] ==
                h.img.sh("HAS_PORTMASTER")[0],
                "ports in only some of its build (`DEV_HELPER_PORTS`) and its start script (`HAS_PORTS`, "
                "`HAS_PORTMASTER`)")]),
    row("Games and ports", "Rumble in ports",
        "Yes where it runs ports, the profile's `rumble` is true and its pad's driver has force feedback, which is "
        "what a port asks",
        port_rumble, ["rumble", "DEV_HELPER_PORTS"],
        add="the motor on its pad's driver (`has_rumble`), or a pad for ports that has it",
        check="`make check-rumble`", guide="rumble"),
    row("Games and ports", "32-bit ports",
        "Yes where its image carries the 32-bit libraries (`lib32`)",
        ports32, ["pkg:LIB32"],
        add="`zyperos/ports-lib32.config` in its flavor, where its GPU's driver has a 32-bit build",
        check="`make check-portlibs`", guide="portmaster"),
    row("Games and ports", "Desktop OpenGL for ports",
        "Yes where it runs ports and its image carries libglvnd, which gives a port Mesa's desktop OpenGL",
        desktop_gl, ["pkg:LIBGLVND"],
        add="`BR2_PACKAGE_LIBGLVND=y` in its defconfig, on a Mesa driver",
        check="`make check-portlibs`", guide="portmaster"),
    row("Games and ports", "PICO-8 Shader and Border",
        "Yes where its image's build carries `DEV_HELPER_P8FX`",
        pico8fx, ["DEV_HELPER_P8FX"],
        add="`DEV_HELPER_P8FX` in its build", check="`make check-p8fx`, `make check-gpu-upright`",
        guide="pico-8"),
    row("Games and ports", "Screen recording",
        "Yes where the profile's `rec_systems` lists the systems measured to run as well with a recording as without",
        recording, REC,
        add="`rec_systems`, each system in it measured on one", check=""),
    row("Games and ports", "System Update",
        "Yes where its image's build carries `DEV_HELPER_UPDATE`",
        update, ["DEV_HELPER_UPDATE"],
        add="`DEV_HELPER_UPDATE` in its build; at its first release, `res/update/min-system-<id>`",
        check="`make check-sysupdate`, `make check-update`", guide="system-update"),

    row("Developer Tools", "GPIO page",
        "Yes where the profile has its `gpio` table",
        gpio, ["gpio", "n_gpio"],
        add="`src/device/<id>_gpio.h`, read from its device tree line by line; the profile's `gpio` and "
            "`n_gpio`",
        check="`make check-devtools`, `make check-devtools-shots`"),
    row("Developer Tools", "The USB port's 5 V",
        "The regulator the profile's `usb_5v` names",
        usb_5v, ["usb_5v"],
        add="the profile's `usb_5v`, its tree's `regulator-name`", check="`make check-devtools`"),

    row(MATERIAL, "Its 3D model",
        "Yes where `design/handhelds/models/` has its own `.glb` and the script that makes it (the `model` part "
        "of a complete port)",
        material("model", "nobody has built its 3D model yet", ends(".glb", "-model.py")), [],
        add="`design/handhelds/models/<id>.glb` and `tools/build-<id>-model.py` (step 5)",
        check="`make check-port-complete`"),
    row(MATERIAL, "Its 3D drawing (menu and tutorial)",
        "Yes where the profile has a `model` of its own",
        model, ["model", "model_borrowed"],
        add="`src/device/<id>_model.c`, its art in `src/tourdevice.c`, its rows in `tools/model-check.c` and "
            "`tools/tour-shot-check.py` (step 5)",
        check="`make check-model`, `make check-tour-shots`, `make check-controls-shots`"),
    row(MATERIAL, "Its poster and thumb",
        "Yes where `design/handhelds/models/` has its own `-poster.webp` and `-thumb.png`",
        material("model", "its poster and thumb come with its 3D model", ends("-poster.webp", "-thumb.png")), [],
        add="`design/handhelds/models/<id>-poster.webp` and `<id>-thumb.png`, from its model's script",
        check="`make check-port-complete`"),
    row(MATERIAL, "Its picture in the Music player",
        "Yes where `design/handhelds/models/` has its own `-music.png`",
        material("model", "its picture for the Music player comes with its 3D model", ends("-music.png")), [],
        add="`design/handhelds/models/<id>-music.png`, from its model's script",
        check="`make check-port-complete`"),
    row(MATERIAL, "Its page on the site",
        "Yes where `site/devices.json` has its entry, or `site/handhelds/` a page with its name",
        site, [],
        add="its entry in `site/devices.json` (`\"test\": true` until a release carries it) and its page in "
            "`site/handhelds/`",
        check="`make check-site-devices`"),
    row(MATERIAL, "Its share picture",
        "Yes where `site/og/` has the picture a link to its page shows, in each language (the `card` part)",
        material("card", "nobody has drawn the picture a link to its page shows yet"), [],
        add="`site/og/<language>/<page>.jpg`, which `tools/site-og.py` draws",
        check="`make check-port-complete`"),
    row(MATERIAL, "Its README pictures",
        "Yes where README.md names it under \"The handhelds\", and `res/readme/` has the screenshots of a "
        "handheld with its own image (the `readme` and `row` parts)",
        material("readme", "the README does not show it yet", also="row"), [],
        add="its cell under \"The handhelds\" in `README.md`, and its screenshots in `res/readme/<id>/`",
        check="`make check-port-complete`, `make check-readme`"),
    row(MATERIAL, "Its blog or launch article",
        "Yes where a post of `site/blog/`, or a draft there, names it (the `blog` part)",
        material("blog", "no article names it yet"), [],
        add="its name in a post of `site/blog/`, or in the draft of its release's",
        check="`make check-port-complete`, `make check-blog`"),
    row(MATERIAL, "In the user guide",
        "Yes where `docs/guide.md` names it (the `guide` part)",
        material("guide", "the user guide does not name it yet"), [],
        add="its name in `docs/guide.md`, with what its owner needs to know",
        check="`make check-port-complete`"),
    row(MATERIAL, "ZyperOS Installer",
        "Yes where the installers' data has its row, or its image's boards or boot files name it",
        installer, [],
        add="its row in `installer/src-tauri/src/cards.rs` and `installer/ui/app.js`, then "
            "`make installer-data` (step 8)",
        check="`make check-installer`, `make check-installer-data`"),
    row(MATERIAL, "Its developer page",
        "Yes where `docs/devices/<id>.md` is there",
        page, [],
        add="`docs/devices/<id>.md`, laid out as `docs/devices/r36s.md`", check=""),
    row(MATERIAL, "In a release",
        "Yes where `config/devices` lists it, or the image that carries it",
        release, [],
        add="its line in `config/devices` at its first release (step 10)",
        check="`make check-release-devices`"),
]


# What is not a row, and why: a profile field, a build helper, a plastron
# package or a has-line part that no row reads must be here, so a new one
# is a choice, not a miss.
FACTS = {
    "id": "the handheld's id: its column",
    "name": "its name, as people call it",
    "short_name": "its column's heading",
    "kernel": "About's thanks for its kernel",
    "userdata": "its card's folder",
    "boot_label": "its boot partition's label",
    "screen.active_w_mm": "its glass's size, which the canvas follows (check-canvasfit)",
    "screen.active_h_mm": "its glass's size, which the canvas follows (check-canvasfit)",
    "screen.inset_t": "a panel's dark rows (the Screen row reads the panel)",
    "screen.inset_r": "a panel's dark columns",
    "screen.inset_b": "a panel's dark rows",
    "screen.inset_l": "a panel's dark columns",
    "screen.aspect_w": "its shape, which the canvas follows (check-canvasfit)",
    "screen.aspect_h": "its shape, which the canvas follows (check-canvasfit)",
    "screen.still": "whether a panel still can be saved: how a port's loading screen is held",
    "chords.menu_on_release": "how MENU is read, not something it has",
    "chords.lr2_taps": "how L2 and R2 are read: the Battery on the lights row's half",
    "chords.stick_dpad": "what the pages say beside the d-pad",
    "input": "its key codes and sticks (check-inmodel)",
    "sdl_pad": "its pad as SDL knows it, for PICO-8",
    "buttons": "its controls as printed (check-inmodel, check-devtools)",
    "n_buttons": "its controls as printed",
    "usb_shared_port": "whether one port is for the computer and accessories: what the screens say",
    "usb_port.host_default": "the port's policy (src/usbport.h)",
    "usb_port.host_demand": "the port's policy (src/usbport.h)",
    "usb_port.udc_peer": "the port's policy (src/usbport.h)",
    "usb_port.cable_hint": "a line File Transfer says about which cable",
    "coreopts": "core options measured on it, given under the player's own",
    "HAS_PORT_STILL": "how a port's loading screen is held",
    "HAS_PORT_TURN": "how a port's picture is turned onto its panel",
    "HAS_OFF_PENDING": "how its power-off ends",
    "DEV_HELPER_SPPAD": "the Smart Pro's pad reader, in its system: its controls, not a feature",
}
PLUMBING = {
    "brick-kmods": "the A133 images' kernel modules (the pad, the GPU, the Wi-Fi driver)",
    "brick-rootswitch": "the A133 images' first program, which finds the root",
    "brick-tools": "the A133 images' backlight and boot-time tools",
    "diatom": "Diatom, on every image",
    "jackswitch": "the headphones' switch on the RK817 boards' sound",
    "libpulse": "libraries PortMaster's ports load",
    "libudev-zero": "a library PortMaster's ports load",
    "libxml2-compat": "a library PortMaster's ports load",
    "mali-g57": "the Smart Pro S's GPU libraries",
    "mesa3d-px2": "the Rockchip images' GPU driver",
    "powerkey": "the power key",
    "pvr-ge8300": "the A133 images' GPU libraries",
    "px2sim": "the QEMU image's stand-in hardware",
    "rg35xxsp-rootswitch": "the RG35XX SP's first program, which finds the root",
    "smartpros-kmods": "the Smart Pro S's kernel modules (Wi-Fi and Bluetooth)",
    "splash": "the boot animation, on every image",
    "zoneinfo": "the time zones, on every image",
    "zyperos": "the launcher, on every image",
}
# Contradictions a handheld has today, each with why it stays: (handheld,
# the contradiction's words as the row says them, why). Empty is the goal.
KNOWN = []


# ---- what no source says: config/feature-gaps ----------------------------

# The rows of a port's own steps: their No is work, never the hardware's
OWN_WORDS = {MATERIAL}


# A reason's records: a Board item, a pull request, or the branch the work is on while it has no pull request
LINK = re.compile(r"(board|pull)/\d+$|branch/[\w./-]+$")
# A reason is for people who test: no file, field, option or code in it, one sentence
NOT_PLAIN = re.compile(r"`|_|\b[\w/-]+\.(c|h|sh|md|py|cmd|dts|config)\b|\bCONFIG|\. [A-Z]|\.$")
LINK_AT = {"board": "https://zyperos.com/board/", "pull": "https://github.com/tarikbc/ZyperOS/pull/"}


def link_words(links):
    """A cell's records, as the written table says them"""
    return "".join(f" (branch `{n}`)" if a == "branch" else
                   f" ([{'Board' if a == 'board' else 'pull request'} #{n}]({LINK_AT[a]}{n}))"
                   for a, n in (x.split("/", 1) for x in links))


def gap_lines():
    """({(handheld or "*", row): (state, words, details, links)}, what is wrong with a line)"""
    out, bad = {}, []
    ids = {hid for hid, _ in handhelds.rows()} | {"*"}
    names = {r["name"] for r in ROWS if r["group"] not in OWN_WORDS}
    for n, line in enumerate(GAPS.read_text().splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        parts = [p.strip() for p in line.split("|")]
        where = f"{rel(GAPS)}:{n}"
        if len(parts) not in (3, 4, 5) or parts[0] not in ids or parts[1] not in names or parts[2] not in GAP_STATES:
            bad.append(f"{where} is no `handheld | row | {GAP_WORDS} | words`, with a handheld of "
                       "config/handhelds (or *) and a row of the table")
            continue
        words, _, details = (parts[3] if len(parts) > 3 else "").partition(" // ")
        links = parts[4].split() if len(parts) > 4 else []
        if any(not LINK.match(x) for x in links) or (len(parts) > 4 and not links):
            bad.append(f"{where}: the last part is its Board items and pull requests, as `board/92 pull/978`, or "
                       "the branch it is made on while it has no pull request, as `branch/album-pr3`")
            continue
        if not words or NOT_PLAIN.search(words):
            bad.append(f"{where}: its words are the reason in one plain sentence, for people who test, with no full "
                       "stop; a file, a field or an option goes after ` // `")
            continue
        if parts[2] == "untried" and parts[0] == "*":
            bad.append(f"{where}: an untried line is one handheld's")
            continue
        if (parts[0], parts[1]) in out:
            bad.append(f"{where} says {parts[0]}'s {parts[1]} again")
        out[(parts[0], parts[1])] = (parts[2], words, details, links)
    return out, bad


def cells_of(hs):
    """({(row, handheld): its cell, config/feature-gaps read in}, what the
    check says of it). A handheld another's image carries has the image's
    handheld's line for a No they share; what was tried is each one's own."""
    lines, fails = gap_lines()
    used, out = set(), {}
    first = {(r["name"], h.id): r["decide"](h) for r in ROWS for h in hs}
    for r in ROWS:
        for h in hs:
            name, cell = r["name"], first[(r["name"], h.id)]
            out[(name, h.id)] = cell
            if r["group"] in OWN_WORDS:
                if cell.state == NO:
                    out[(name, h.id)] = Cell(NO, "Not yet", cell.why, how=cell.how)
                continue
            fits = {NO: set(GAP_STATES) - {"untried", "part"}, PARTLY: {"untried", "part"}, YES: {"untried"}}[cell.state]
            at = (h.id, name)
            if at not in lines and cell.state != YES:
                shared = h.carried and first[(name, h.image_id)].state == cell.state
                at = next((k for k in ((h.image_id, name), ("*", name)) if k in lines and
                           lines[k][0] in fits - {"untried"} and (k[0] == "*" or shared)), at)
            if at not in lines:
                if cell.state == NO:
                    fails.append(f"{h.id}'s {name} is No, and {rel(GAPS)} does not say why: add `{h.id} | {name} | "
                                 "none` (no hardware for it), `unbuilt` (it could, and it is not done), `waiting` "
                                 "(off until it is tried on one) or `choice`, and the reason")
                elif cell.state == PARTLY:
                    fails.append(f"{h.id}'s {name} is {cell.text}, and {rel(GAPS)} does not say why: add `{h.id} | "
                                 f"{name} | part` and the reason")
                continue
            used.add(at)
            state, words, details, links = lines[at]
            if state not in fits:
                fails.append(f"{rel(GAPS)} says {state} of {h.id}'s {name}, which is {cell.state} now: "
                             "take the line out, or say what is so")
                continue
            text = cell.text if state == "part" else GAP_STATES[state]
            if state == "untried" and cell.text != YES:
                text += f" ({cell.text})"
            how = "; ".join(x for x in (details, cell.how) if x)
            out[(name, h.id)] = Cell(GAP_STATES[state], text, words, state, links, how)
    for k in lines:
        if k not in used:
            fails.append(f"{rel(GAPS)}'s line for {k[0]}'s {k[1]} fits no cell any more: take it out")
    return out, fails


# ---- what is in work and not in main yet: config/feature-coming ----------

COMING_LINK = re.compile(r"(board|pull)/\d+$|branch/[\w./-]+$")
# A handheld's own line in a block: the hardware cannot, it is left out
# there on purpose, it is not built for it yet, or somebody tried it on one
COMING_STATES = {"none": HARDWARE, "choice": CHOICE, "unbuilt": UNBUILT, "has": YES, "tried": "Tried"}
IN_WORK = "In work"
PLANNED = "it is planned, and nothing of it is written yet"


def coming_group():
    release = json.loads((ROOT / "site" / "release.json").read_text())
    return "Coming in " + (release.get("candidate") or release.get("next") or "the next release")


def coming():
    """([a feature in work: its name, the group it joins, where it is made, the
    file that says it is in main, and {handheld: (state, words, links)}], what
    is wrong with the file)"""
    out, bad = [], []
    if not COMING.exists():
        return out, bad
    ids = [hid for hid, _ in handhelds.rows()]
    groups = {r["group"] for r in ROWS} - OWN_WORDS
    taken = {r["name"] for r in ROWS}
    for n, line in enumerate(COMING.read_text().splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        parts, where = [p.strip() for p in line.split("|")], f"{rel(COMING)}:{n}"
        if line.startswith("+"):
            if len(parts) != 4 or not parts[0][1:].strip():
                bad.append(f"{where}: a feature's line is `+ name | the group it joins | where it is made | the "
                           "file that says it is in main`")
                out.append(None)
                continue
            name, group, links, mark = parts[0][1:].strip(), parts[1], parts[2].split(), parts[3]
            if name in taken:
                bad.append(f"{where}: {name} is a row of the table already, or is here twice")
            taken.add(name)
            if group not in groups:
                bad.append(f"{where}: {group} is no group of the table ({', '.join(sorted(groups))})")
            made = any(x.startswith(("pull/", "branch/")) for x in links)
            if not links or any(not COMING_LINK.match(x) for x in links):
                bad.append(f"{where}: where it is made is its pull request or its branch, as `pull/1162` or "
                           "`branch/mesh-net`, and its Board item after it, as `board/246`; one that is only "
                           "planned has its Board item alone")
            path, _, held = mark.partition(":")
            if mark == "-":
                if made:
                    bad.append(f"{where}: a feature with a pull request or a branch names the file that says it "
                               "is in main; `-` is for one that is only planned")
            elif not made:
                bad.append(f"{where}: a feature with no pull request and no branch is planned: its last part is `-`")
            elif not re.fullmatch(r"[\w./-]+", path) or path.startswith("/"):
                bad.append(f"{where}: its last part is a file that the feature adds, from the tree's root, or "
                           "`file:words` for a file that is there already and gets those words")
            elif (ROOT / path).is_file() and (not held or held in (ROOT / path).read_text(errors="replace")):
                bad.append(f"{where}: {name} is in main now ({mark} is there). Give it its row and its rule in "
                           f"ROWS (tools/feature-matrix.py), with a line in {rel(GAPS)} for each handheld without "
                           f"it, and take its block out of {rel(COMING)}")
            out.append({"name": name, "group": group, "links": links, "mark": mark, "made": made, "own": {}, "at": where})
            continue
        if not out:
            bad.append(f"{where}: a handheld's line comes under its feature's `+` line")
            continue
        if out[-1] is None:
            continue
        who, state = parts[0].split(), parts[1] if len(parts) > 1 else ""
        links = parts[3].split() if len(parts) > 3 else []
        words, _, details = (parts[2] if len(parts) > 2 else "").partition(" // ")
        if len(parts) not in (3, 4) or not who or any(h not in ids for h in who) or state not in COMING_STATES:
            bad.append(f"{where} is no `handheld handheld | {', '.join(list(COMING_STATES)[:-1])} or tried | words`, "
                       "with handhelds of config/handhelds")
            continue
        if not words or NOT_PLAIN.search(words):
            bad.append(f"{where}: its words are the reason in one plain sentence, with no full stop; a file, a "
                       "field or an option goes after ` // `")
            continue
        if any(not LINK.match(x) or x.startswith("branch/") for x in links) or (state == "tried" and not links):
            bad.append(f"{where}: {'a try has its record: ' if state == 'tried' else ''}the last part is the Board "
                       "item or the pull request that says it, as `board/92 pull/978`")
            continue
        for h in who:
            if h in out[-1]["own"]:
                bad.append(f"{where} says {h} again for {out[-1]['name']}")
            out[-1]["own"][h] = (state, words, details, links)
    return [f for f in out if f], bad


def row_id(name):
    return re.sub(r"[^a-z0-9]+", "-", name.split(" (")[0].lower().replace("'", "")).strip("-")


# ---- the matrix ---------------------------------------------------------

def load():
    rows = handhelds.rows()
    inst = installer_rows()
    own = [image for hid, image in rows if hid == image]
    values, builds = compiled(profile_fields(), [hid for hid, _ in rows], own)
    images = {image: Image(image, builds[image]) for image in own}
    profiles = {}
    for hid, image in rows:
        profiles[hid] = Handheld(hid, image, images, inst, profiles, values[hid])
    return [profiles[hid] for hid, _ in rows], images


def esc(text):
    return text.replace("|", "\\|")


def matrix(hs):
    out = [
        "# What each handheld has",
        "",
        "<!-- tools/feature-matrix.py writes this file (make feature-matrix): edit the sources it names, "
        "never here -->",
        "",
        "Every handheld in `config/handhelds`, one column each, and what it has, made by "
        "`tools/feature-matrix.py` from the files that say it: the handheld's profile "
        "(`src/device/<id>_profile.c`), its image's build (`src/device/<image>_build.c`) and Buildroot "
        "config (its flavor's defconfig and fragments), `config/devices`, the installers' data, its page "
        "and the site. `config/feature-gaps` says by hand what none of them does: why a cell is no Yes, "
        "in plain words, whether that is the hardware or work not done yet, and what waits for a try on a real one. `make check-feature-matrix` fails while this "
        "file is not what those files say, while a cell that is no Yes has no reason, while a profile field, a build helper or a plastron package has no row, and while a handheld's profile "
        "says it has what its image lacks the part for. A new handheld gets its column by itself; a new "
        "feature adds its row in `tools/feature-matrix.py` ([what a new handheld needs](porting.md#what-a-"
        "new-handheld-needs)).",
        "",
        "- **Yes**, or how it has it: it is there.",
        "- **Partly**, or how much: it has some of it.",
        f"- **{UNTRIED}**: it is built, and waits for somebody to try or measure it on a real one.",
        f"- **{UNBUILT}**: the handheld could have it, and ZyperOS does not do it there yet.",
        f"- **{HARDWARE}**: the handheld lacks the part it needs.",
        f"- **{CHOICE}**: it is left out on purpose, on every handheld.",
        f"- **{IN_WORK}**, under \"{coming_group()}\": it is being made and is not in main yet (`config/feature-coming`). "
        "**Tried** there: somebody tried it on that handheld, and its record says so.",
        "",
        "The goal is every feature on every handheld, so only the hardware closes a cell: every Not built yet and "
        "Not tried yet is open work, and help with one is welcome. Each says why, and what it waits for, under "
        "the tables.",
        "",
    ]
    carried = [h for h in hs if h.carried]
    if carried:
        out += ["A handheld another's image carries (" + ", ".join(
            f"the {h.name} on the {next(x for x in hs if x.id == h.image_id).short}'s" for h in carried) +
            ") has a column of its own: its profile is its own, its image's build and config the other's.", ""]
    clones = clone_boards()
    if clones:
        out += [f"The R36S's column holds for its clone boards too, which wear its profile: {clones}.", ""]
    groups = []
    for r in ROWS:
        if r["group"] not in groups:
            groups.append(r["group"])
    cells, fails = cells_of(hs)
    last = []     # a port's own material is the table's last group, after what is coming
    for g in groups:
        to = last if g in OWN_WORDS else out
        to += [f"## {g}", "", "| Feature | " + " | ".join(esc(h.short) for h in hs) + " |",
               "|---|" + "---|" * len(hs)]
        for r in (r for r in ROWS if r["group"] == g):
            to.append(f"| {esc(r['name'])} | " + " | ".join(esc(cells[(r['name'], h.id)].text) for h in hs) + " |")
        to.append("")
    soon, wrong = coming()
    fails = fails + wrong
    if soon:
        out += [f"## {coming_group()}", "",
                "In work, and not in main yet. A feature here gets its own row and its rule above when it is in main; "
                "until then every cell says In work, but for a handheld with a line of its own in "
                "`config/feature-coming`.", "",
                "| Feature | " + " | ".join(esc(h.short) for h in hs) + " |", "|---|" + "---|" * len(hs)]
        for f in soon:
            out.append(f"| {esc(f['name'])} | " + " | ".join(
                COMING_STATES[f["own"][h.id][0]] if h.id in f["own"] else IN_WORK if f["made"] else UNBUILT for h in hs) + " |")
        out.append("")
        ref = link_words
        for f in soon:
            out.append(f"- **{f['name']}** joins {f['group']}.{ref(f['links'])}")
            alike = {}
            for h in hs:
                if h.id in f["own"]:
                    state, words, _, links = f["own"][h.id]
                    alike.setdefault((COMING_STATES[state], words, tuple(links)), []).append(h.name)
            out += [f"  - {', '.join(who)} ({text}): {words}.{ref(links)}" for (text, words, links), who in alike.items()]
        out.append("")
    out += last
    out += ["## Why not", "",
            "The reason for each cell that is no Yes, for people who test; what the tool read for it is folded under it.", ""]
    for r in ROWS:
        out += [f"### {r['name']}"]
        said = [(h, cells[(r["name"], h.id)]) for h in hs if cells[(r["name"], h.id)].state != YES]
        out.append("")
        if not said:
            out.append("Every handheld has it.")
        else:
            alike = {}
            for h, c in said:
                alike.setdefault((c.text, c.why, tuple(c.links)), []).append(h.name)
            for (text, why, links), who in alike.items():
                out.append(f"- **{', '.join(who)}** ({text}): {why}." + link_words(links))
        out += [""] + how_lines(r, hs, cells)
    return "\n".join(out).rstrip() + "\n", fails


def hows(r, hs, cells):
    """[(what the tool read, the handhelds it is so on)] of a row"""
    out = {}
    for h in hs:
        if cells[(r["name"], h.id)].how:
            out.setdefault(cells[(r["name"], h.id)].how, []).append(h)
    return list(out.items())


def how_lines(r, hs, cells):
    lines = [f"- {', '.join(h.name for h in who)}: {how}" for how, who in hows(r, hs, cells)]
    return ["<details><summary>How the table knows</summary>", "", r["rule"] + "."] + ([""] + lines if lines else []) + \
        ["", "</details>", ""]


def states(hs):
    """What docs/feature-matrix.json says: the same cells as data, for the
    Board's Control Room, which reads the file on main. Cells of a row that
    say the same are one entry, with the handhelds it holds for. state is
    works, part (it has some of it), a word of config/feature-gaps, or unbuilt
    for a port's own step that is not done."""
    cells, _ = cells_of(hs)
    out = {"form": 2, "handhelds": [], "rows": []}
    for h in hs:
        since = own_page(h).get("since")
        out["handhelds"].append({"id": h.id, "name": h.name, "short": h.short, **({"since": since} if since else {})})
    for r in ROWS:
        alike = {}
        for h in hs:
            c = cells[(r["name"], h.id)]
            state = c.gap or {YES: "works", PARTLY: "part", NO: "unbuilt"}[c.state]
            text = "" if c.gap not in (None, "part") or c.text in (YES, "Not yet") else c.text
            if c.gap == "untried" and c.text != UNTRIED:
                text = c.text[len(UNTRIED) + 2:-1]
            alike.setdefault((state, text, c.why or "", tuple(c.links)), []).append(h.id)
        out["rows"].append({
            "id": row_id(r["name"]),
            "group": r["group"], "name": r["name"], "rule": r["rule"], **({"since": r["since"]} if r["since"] else {}),
            # A port's material is always in sight, with or without open work
            **({"keep": True} if r["group"] in OWN_WORDS else {}),
            "cells": [{"on": on, "state": s, **({"text": t} if t else {}), **({"why": w} if w and s != "works" else {}),
                       **({"links": list(ls)} if ls else {})} for (s, t, w, ls), on in alike.items()],
            "how": [{"on": [h.id for h in who], "text": how} for how, who in hows(r, hs, cells)]})
    # What is coming stands before a port's material, in a group of its own: coming is In work on the
    # handhelds with no line of their own, and tried where a record says so
    soon = []
    for f in coming()[0]:
        alike = {}
        for h in hs:
            state, words, _, links = f["own"].get(h.id, ("coming", "", "", ()) if f["made"] else ("unbuilt", PLANNED, "", ()))
            alike.setdefault(({"has": "works"}.get(state, state), words, tuple(links)), []).append(h.id)
        soon.append({"id": row_id(f["name"]), "group": coming_group(), "name": f["name"],
                     "rule": f"In work, and not in main yet. It joins {f['group']} with a rule of its own when it is "
                             f"in main (`{rel(COMING)}`)",
                     "coming": True,
                     "cells": [{"on": on, "state": s, **({"text" if s == "works" else "why": w} if w else {}),
                                # Where the feature is made is the link of the handhelds it is made for: one
                                # with a line of its own that says otherwise has its own record alone
                                **({"links": list(ls) + [x for x in f["links"] if x not in ls and s in ("coming", "tried")]}
                                   if ls or s in ("coming", "tried") else {})} for (s, w, ls), on in alike.items()],
                     "how": [{"on": [h for h in f["own"] if f["own"][h][2] == d], "text": d}
                             for d in dict.fromkeys(v[2] for v in f["own"].values() if v[2])]})
    first = next((i for i, r in enumerate(out["rows"]) if r.get("keep")), len(out["rows"]))
    out["rows"][first:first] = soon
    ids = [r["id"] for r in out["rows"]]
    if len(set(ids)) != len(ids):
        raise SystemExit("feature-matrix: two rows have one id in docs/feature-matrix.json: name one otherwise")
    # A cell a line, so a change shows as one
    text = json.dumps(out, ensure_ascii=False, indent=1)
    return re.sub(r"\n {4,}", "", text).replace("\n   ]", "]").replace("\n   }", "}") + "\n"


def clone_boards():
    data = json.loads(INSTALLER_DATA.read_text())
    names = [b["name"] for b in data.get("r36s", {}).get("boards", []) if b.get("clone")]
    return ", ".join(names)


def checklist():
    out = [START, "",
           "Each feature a handheld can have, what a port adds for it and what it checks, from "
           "`tools/feature-matrix.py`'s rows. The [feature matrix](feature-matrix.md) says which handheld "
           "has which, and why not. A port aims at every one of them, and only the hardware closes one: a "
           "part the handheld lacks is `none` in `config/feature-gaps`, with how that is known; what it could "
           "have is `unbuilt`, and what waits for a try on a real one is `waiting` (off until then) or "
           "`untried` (on), each with what it needs.",
           "",
           "For every handheld, whatever it has: its column comes by itself once it is in `config/handhelds`; "
           "run `make feature-matrix` and commit `docs/feature-matrix.md`, and `make check-handhelds` with "
           "`make check-feature-matrix`. A new feature adds its row to `ROWS` in `tools/feature-matrix.py`, "
           "with the profile field, build helper or package it reads, and a line in "
           "`config/feature-gaps` for each handheld without it; until it does, `make check-feature-matrix` "
           "fails.",
           ""]
    for r in (r for r in ROWS if r["add"]):
        line = f"- **{r['name']}.** Add {r['add']}."
        if r["check"]:
            line += f" Check: {r['check']}."
        if r["guide"]:
            line += f" Say it in [the guide](guide.md#{r['guide']})."
        out.append(line)
    out += ["", END]
    return "\n".join(out)


def porting_text(text):
    block = checklist()
    if START in text and END in text:
        a, b = text.index(START), text.index(END) + len(END)
        return text[:a] + block + text[b:]
    raise SystemExit(f"feature-matrix: {rel(PORTING)} has no {START!r} ... {END!r} block")


# ---- the check ------------------------------------------------------------

def coverage(hs, images):
    fails = []
    reads = set().union(*(r["reads"] for r in ROWS))
    fields = profile_fields()
    for f in fields:
        if f not in reads and f not in FACTS:
            fails.append(f"src/device/profile.h's `{f}` has no row: add one to ROWS in tools/feature-matrix.py "
                         "(what it reads, what a port adds and checks), or name it in FACTS with why it is none")
    helpers = build_helpers()
    for h in helpers:
        if h not in reads and h not in FACTS:
            fails.append(f"src/device/build.h's {h} has no row in tools/feature-matrix.py, and FACTS does not "
                         "name it")
    packages = sorted(p.name for p in (BR / "package").iterdir() if (p / "Config.in").exists())
    symbols = {p: "pkg:" + p.upper().replace("-", "_") for p in packages}
    for p in packages:
        if symbols[p] not in reads and p not in PLUMBING:
            fails.append(f"plastron's package/{p} has no row in tools/feature-matrix.py, and PLUMBING does not "
                         "name it")
    for p in PLUMBING:
        if p not in packages:
            fails.append(f"PLUMBING names package/{p}, which plastron no longer has")
    parts = [part for _, part in has_line()]
    for part in parts:
        if "part:" + part not in reads:
            fails.append(f"the has line's `{part}` ({rel(ZYPEROS_MK)}) has no row in tools/feature-matrix.py")
    lines = {name for image in images for name in has_lines(image)}
    for name in sorted(lines):
        if "sh:" + name not in reads and name not in FACTS:
            fails.append(f"sd/<image>/device.sh's {name} has no row in tools/feature-matrix.py, and FACTS does "
                         "not name it")
    # And no row reads what is gone
    for word in sorted(reads):
        if word.startswith("pkg:"):
            sym = "BR2_PACKAGE_" + word[4:]
            local = word[4:].lower().replace("_", "-") in packages
            if not local and not any(sym in im.config or sym in im.where for im in images.values()) \
                    and not any(sym in path.read_text() for path in (BR / "configs").glob("*_defconfig")):
                fails.append(f"a row reads {sym}, which no image's config names")
        elif word.startswith("part:"):
            if word[5:] not in parts:
                fails.append(f"a row reads the has line's `{word[5:]}`, which {rel(ZYPEROS_MK)} no longer writes")
        elif word.startswith("sh:"):
            if word[3:] not in lines:
                fails.append(f"a row reads {word[3:]}, which no sd/<image>/device.sh has")
        elif word.startswith("DEV_HELPER_"):
            if word not in helpers:
                fails.append(f"a row reads {word}, which src/device/build.h no longer has")
        elif word not in fields:
            fails.append(f"a row reads the profile's `{word}`, which src/device/profile.h no longer has")
    for f in FACTS:
        if f not in (helpers if f.startswith("DEV_HELPER_") else lines if f.startswith("HAS_") else fields):
            fails.append(f"FACTS names `{f}`, which is gone")
    return fails


def contradictions(hs):
    found = []
    for r in ROWS:
        for said, has, why in r["needs"]:
            for h in hs:
                if said is not None and not said_yes(h, said):
                    continue
                if not has(h):
                    found.append((h.id, why))
    return found


def said_yes(h, field):
    return bool(h.v(field))   # DEV_WIFI_NONE is 0


def check(hs, images):
    fails = coverage(hs, images)
    for h in hs:
        fails += [f"{rel(h.path)} gives `{f}`, and the reading of its comments did not see it "
                  "(fields_of, field_macros in tools/feature-matrix.py): a reason would be missed"
                  for f in h.unread()]
    text, wrong = matrix(hs)
    fails += wrong
    if not OUT.exists() or OUT.read_text() != text:
        fails.append(f"{rel(OUT)} is not what tools/feature-matrix.py writes now: run make feature-matrix "
                     "and commit it")
    if not DATA.exists() or DATA.read_text() != states(hs):
        fails.append(f"{rel(DATA)} is not what tools/feature-matrix.py writes now: run make feature-matrix "
                     "and commit it")
    porting = PORTING.read_text()
    if porting_text(porting) != porting:
        fails.append(f"{rel(PORTING)}'s \"What a new handheld needs\" is not what tools/feature-matrix.py "
                     "writes now: run make feature-matrix and commit it")
    found = contradictions(hs)
    known = {(k[0], k[1]) for k in KNOWN}
    for hid, why in found:
        if (hid, why) not in known:
            fails.append(f"{hid} contradicts itself: its profile says {why}")
    for k in KNOWN:
        if (k[0], k[1]) not in set(found):
            fails.append(f"KNOWN names {k[0]}'s \"{k[1]}\", which is no longer so: take it out")
    for f in fails:
        print("FAIL", f)
    print(f"feature-matrix: {len(hs)} handhelds, {len(ROWS)} rows, {len(coming()[0])} coming, {len(fails)} failed")
    return 1 if fails else 0


def main(argv):
    hs, images = load()
    if argv[1:] == ["--check"]:
        return check(hs, images)
    if argv[1:]:
        print(__doc__)
        return 2
    text, wrong = matrix(hs)
    for f in wrong:
        print("NOTE", f)
    OUT.write_text(text)
    DATA.write_text(states(hs))
    PORTING.write_text(porting_text(PORTING.read_text()))
    print(f"feature-matrix: wrote {rel(OUT)}, {rel(DATA)} and {rel(PORTING)}'s list ({len(hs)} handhelds, {len(ROWS)} rows)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
