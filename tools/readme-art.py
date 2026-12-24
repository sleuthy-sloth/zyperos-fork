#!/usr/bin/env python3
"""The README's drawn pictures, from the design system.

    res/readme/hero-light.png, hero-dark.png       the handhelds' banner: their
                                                   3D renders (design/handhelds/models/),
                                                   the lockup and one line
    res/readme/numbers-light.png, numbers-dark.png 2 s back in your game, and
                                                   the systems, handhelds and
                                                   languages, each with its
                                                   icon from site/pixel/icons/
    res/readme/btn-<name>-light.png, -dark.png     the README's buttons:
                                                   download, board, discord,
                                                   bug, idea

tools/readme-art.html draws each one, and headless Chrome takes it at 1x, as
tools/readme-shots.py takes the File Transfer page. The PNGs are transparent
outside their rounded shapes, so they sit on GitHub's light and dark pages.
The README picks the file for each theme with <picture>.

    python3 tools/readme-art.py [--version 1.1.2] [--chrome PATH]

Run it again at a release (the Download button and the banner name the
version, the latest tag unless --version says), after the handhelds' renders
change, or when a count below changes, and commit what it writes. The two
live pictures, the Board's state and the community's numbers, are drawn by
the Board itself (portal/, /board/readme*.png).
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
OUT = ROOT / "res/readme"

# The counts the README states: systems (config/systems.cfg's shelves, as the
# README's Supported systems lists them), handhelds (each model a card can
# run, the R36S family's included) and languages (res/strings)
COUNTS = {"systems": 45, "handhelds": 13, "languages": 10}

# kind -> (width, height)
PICTURES = {"hero": (1280, 600), "numbers": (1280, 230),
            **{f"btn-{b}": (360, 76) for b in ("download", "board", "discord", "bug", "idea")}}


def glyphs(*names):
    """design/pixel/glyphs' sprites, as rows, for the page to draw"""
    out = {}
    for n in names:
        rows = (ROOT / f"design/pixel/glyphs/{n}.txt").read_text().splitlines()
        out[n] = [r for r in rows if r and not r.startswith("#")]
    return out


def latest_version():
    tag = subprocess.run(["git", "-C", str(ROOT), "describe", "--tags", "--abbrev=0", "--match", "v[0-9]*.[0-9]*.[0-9]*"],
                         capture_output=True, text=True).stdout.strip()
    if not tag:
        sys.exit("readme-art: no release tag; pass --version")
    return tag.lstrip("v").split("-")[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", help="the version the banner and Download name (default: the latest tag)")
    ap.add_argument("--chrome", default=os.environ.get("CHROME", CHROME))
    a = ap.parse_args()
    version = a.version or latest_version()
    page = (ROOT / "tools/readme-art.html").as_uri()
    query = {"v": version, "g": json.dumps(glyphs("bug", "idea"), separators=(",", ":")), **{k: str(v) for k, v in COUNTS.items()}}
    from urllib.parse import urlencode
    with tempfile.TemporaryDirectory() as profile:
        for kind, (w, h) in PICTURES.items():
            for theme in ("light", "dark"):
                out = OUT / f"{kind}-{theme}.png"
                before = out.stat().st_mtime if out.exists() else 0
                # A profile of its own: a shared one can hold a second headless Chrome forever
                subprocess.run([a.chrome, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--no-first-run",
                                f"--user-data-dir={profile}", "--allow-file-access-from-files",
                                "--default-background-color=00000000", "--force-device-scale-factor=1",
                                "--virtual-time-budget=3000", f"--window-size={w},{h}", f"--screenshot={out}",
                                page + "?" + urlencode({**query, "k": kind, "t": theme})],
                               capture_output=True, timeout=120)
                # Chrome can exit non-zero after it wrote the picture: judge by the file
                if not out.exists() or out.stat().st_mtime <= before:
                    sys.exit(f"readme-art: Chrome did not draw {out.relative_to(ROOT)}")
                print(out.relative_to(ROOT))


if __name__ == "__main__":
    main()
