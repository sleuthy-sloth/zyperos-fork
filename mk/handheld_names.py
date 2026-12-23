#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""config/handheld-names, read for the site's Devices page and checked.

    python3 mk/handheld_names.py --check     make check-handheld-names"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILE = ROOT / "config" / "handheld-names"
PAGES = ROOT / "site" / "handhelds"
INSTALLER = ROOT / "android" / "app" / "src" / "main" / "assets" / "installer-data.json"
KINDS = ("runs", "work", "ask", "no", "same")
SHAPES = {"runs": (3, 5), "work": (3, 3), "ask": (3, 3), "no": (4, 4), "same": (4, 4)}


class Bad(Exception):
    pass


def key(name):
    """A name as the search compares it: its letters and digits"""
    return re.sub(r"[^a-z0-9]", "", name.lower())


def read(path=FILE):
    """[{kind, of, names, ...}] in the file's order"""
    out = []
    for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        parts = [p.strip() for p in line.split("|")]
        lo, hi = SHAPES.get(parts[0], (0, 0))
        if not lo <= len(parts) <= hi or not parts[2]:
            raise Bad("%s:%d is no line the file's head describes" % (path.name, n))
        if parts[0] in ("work", "ask") and not parts[1].isdigit():
            raise Bad("%s:%d: %s takes its item's number on the Board" % (path.name, n, parts[0]))
        e = {"kind": parts[0], "of": parts[1], "names": [x.strip() for x in parts[2].split(",")], "line": n}
        if e["kind"] == "runs":
            e["boards"] = parts[3].split() if len(parts) > 3 else []
            e["differs"] = dict(x.strip().split("=", 1) for x in parts[4].split(";")) if len(parts) > 4 else {}
        elif len(parts) > 3:
            e["why"] = parts[3]
        out.append(e)
    return out


def problems():
    try:
        lines = read()
    except Bad as e:
        return [str(e)]
    bad = []
    pages = {p.stem for p in PAGES.glob("*.html") if not p.name.startswith("_")}
    runs = [e for e in lines if e["kind"] == "runs"]
    named = [e["of"] for e in runs]
    bad += ["site/handhelds/%s.html is in no runs line of config/handheld-names: add one, with the names people "
            "know it by" % p for p in sorted(pages - set(named))]
    bad += ["config/handheld-names names %s, which is no page of site/handhelds" % p for p in named if p not in pages]
    boards = {b["id"] for b in json.loads(INSTALLER.read_text())["r36s"]["boards"] if b["group"] != "panel"} - {"not-sure"}
    said = [b for e in runs for b in e["boards"]]
    bad += ["the installer's board %s is in no runs line of config/handheld-names: add it to its page's" % b
            for b in sorted(boards - set(said))]
    bad += ["config/handheld-names names the board %s, which the installer does not have" % b for b in said if b not in boards]
    bad += ["config/handheld-names has the board %s twice" % b for b in sorted({b for b in said if said.count(b) > 1})]
    same = {key(n) for e in lines if e["kind"] == "same" for n in e["names"]}
    seen = {}
    for e in lines:
        if e["kind"] == "same":
            continue
        for n in e["names"]:
            other = seen.setdefault((e["kind"] == "runs", key(n)), e)
            if other is not e and not any(key(n).startswith(s) for s in same):
                bad.append("config/handheld-names:%d and :%d both have %s, and no same line tells the two apart"
                           % (other["line"], e["line"], n))
    return bad


if __name__ == "__main__":
    if sys.argv[1:] != ["--check"]:
        sys.exit(__doc__)
    found = problems()
    for f in found:
        print("FAIL", f)
    if not found:
        print("ok: every handheld page and every board of the installer has its names in config/handheld-names")
    sys.exit(1 if found else 0)
