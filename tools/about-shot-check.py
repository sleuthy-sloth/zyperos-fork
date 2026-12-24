#!/usr/bin/env python3
"""About keeps page information inside its panel, in both themes, on all six pages.

No page moves by itself: the name's, the thanks and the first two, taller
than the panel (seven rows on the first, Panel on the second), hold still
until Up and Down walk them.

The page count belongs to the heading. The last two pages read back
(zbarimg, where it is installed) as one QR code each, the Discord's on the
fifth and the tip page's on the sixth, on every handheld's screen. The shelf below the panels must
contain no undimmed page text. Panel shadows may differ there between the
four-row and six-row pages, so compare text roles instead of whole strips.
"""
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import time
from contextlib import closing

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("tour_shots", os.path.join(ROOT, "tools", "tour-shot-check.py"))
t = importlib.util.module_from_spec(spec)
spec.loader.exec_module(t)
t.D = os.path.join(ROOT, "build-native", "about-shot-check")

if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_ttf", "SDL2_image"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL):
    print("skipped: no SDL2 for About shots")
    sys.exit(0)
shutil.rmtree(t.D, ignore_errors=True)
for sub in ("root", "Roms/Game Boy", "userdata", "shared"):
    os.makedirs(os.path.join(t.D, sub))
shutil.copy(os.path.join(ROOT, "config", "systems.cfg"), os.path.join(t.D, "root"))
shutil.copy(os.path.join(ROOT, "design", "brand", "zyper-photo.png"), os.path.join(t.D, "root"))
open(os.path.join(t.D, "Roms/Game Boy/Tetris.gb"), "w").close()
for theme in ("light", "dark"):
    # The six pages: the system, its details, the name, the thanks, the
    # thank-you with the Discord's code and the tip's
    pages = [t.shot("about-%d-%s" % (p, theme), "--theme", theme, "--about", str(p),
                    "--status", "10:08 wifi=off batt=100 chg") for p in range(6)]
    if None in pages:
        continue
    for p, img in enumerate(pages):
        t.ck(t.zc.count(img, t.TEXT_DIM[theme], (0, 720, 1024, 768)) == 0,
             "%s page %d: no page counter floats over the shelf" % (theme, p + 1))
        if p > 1:
            continue
        band = (750, 180, 948, 250) if p == 0 else (750, 80, 948, 170)
        t.ck(t.zc.count(img, t.TEXT_DIM[theme], band) > 25,
             "%s page %d: the count appears inside the heading" % (theme, p + 1))
    # The name's page holds still: the same pixels whatever the clock says, at
    # the top where it opens and scrolled halfway where Up and Down leave it
    story = ("--theme", theme, "--about", "2", "--status", "10:08 wifi=off batt=100 chg")
    top = [t.shot("story-top-%d-%s" % (ph, theme), *story, "--phase", str(ph)) for ph in (0, 4000, 31000)]
    half = [t.shot("story-half-%d-%s" % (ph, theme), *story, "--about-scroll", "0.5", "--phase", str(ph))
            for ph in (0, 4000, 31000)]
    end = t.shot("story-end-%s" % theme, *story, "--about-scroll", "1")
    if None in top + half + [end]:
        continue
    t.ck(top[0] == top[1] == top[2], "%s story: it does not scroll by itself from the top" % theme)
    t.ck(half[0] == half[1] == half[2], "%s story: scrolled halfway it stays where it is" % theme)
    t.ck(half[0] != top[0], "%s story: scrolling moves the text" % theme)
    t.ck(end != half[0] and end != top[0], "%s story: the bottom is not the middle or the top" % theme)
    # The thanks, one page walked by hand as the story is: still at the top
    # and halfway whatever the clock says, and three different pictures
    thanks = ("--theme", theme, "--about", "3", "--status", "10:08 wifi=off batt=100 chg")
    ttop = [t.shot("thanks-top-%d-%s" % (ph, theme), *thanks, "--phase", str(ph)) for ph in (0, 4000, 31000)]
    thalf = [t.shot("thanks-half-%d-%s" % (ph, theme), *thanks, "--about-scroll", "0.5", "--phase", str(ph))
             for ph in (0, 4000, 31000)]
    tend = t.shot("thanks-end-%s" % theme, *thanks, "--about-scroll", "1")
    if None in ttop + thalf + [tend]:
        continue
    t.ck(ttop[0] == ttop[1] == ttop[2], "%s thanks: it does not scroll by itself from the top" % theme)
    t.ck(thalf[0] == thalf[1] == thalf[2], "%s thanks: scrolled halfway it stays where it is" % theme)
    t.ck(thalf[0] != ttop[0] and tend != thalf[0] and tend != ttop[0],
         "%s thanks: the top, the middle and the end are three pictures" % theme)
# The first two pages hold still too, taller than the panel, and Up and Down
# walk them as they walk the name's and the thanks: the details with a
# seventh row, Panel, where the start marked the panel the kernel found (the
# start's marks, src/about.h, in ZYPEROS_FLAG_DIR on a computer), and the
# system with Last Restart, the Test channel and Developer Mode. The same
# pixels whatever the clock says; walked to the end, another picture. With no
# mark the details are the six rows as before, which fit and do not move.
# Compared by their labels, the screen's left half: the details' storage
# values are the computer's own disk, which can change between two shots.


# the rows of a 1024x768 shot that hold the first page's foot, the hint under its rule
FOOT = (628, 680)


def labels(img):
    bpp, rows = img
    return [bytes(r[:512 * bpp]) for r in rows]


for theme in ("light", "dark"):
    args = ("--theme", theme, "--about", "1", "--status", "10:08 wifi=off batt=100 chg")
    six = [t.shot("details-six-%s" % theme, *args), t.shot("details-six-end-%s" % theme, *args, "--about-scroll", "1")]
    if None not in six:
        t.ck(labels(six[0]) == labels(six[1]), "%s details: six rows fit, and there is nothing to walk" % theme)
flags = os.path.join(t.D, "flags")
os.makedirs(flags)
with open(os.path.join(flags, "boot-times"), "w") as f:
    f.write("0.92 init\n1.40 panel: nv3052, with TrimUI's waits\n")
with open(os.path.join(t.D, "userdata", "lastboot.txt"), "w") as f:
    f.write("reason=W\nstage=L1\nkernel_time=118.4\ntime=2026-11-23 22:14:05\nversion=1.1.0\n"
            "device=px2\nlast=-\nseen=%d\n" % (int(time.time()) - 86400))
with open(os.path.join(t.D, "root", "zyperos-update"), "w") as f:
    f.write("#!/bin/sh\nexit 0\n")
os.chmod(os.path.join(t.D, "root", "zyperos-update"), 0o755)
with closing(sqlite3.connect(os.path.join(t.D, "userdata", "zyperos.db"))) as db, db:
    db.execute("CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)")
    db.executemany("INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)",
                   [("devmode", "1"), ("update_channel", "test")])
os.environ["ZYPEROS_FLAG_DIR"] = flags
for theme in ("light", "dark"):
    for page, what in ((0, "the system with seven rows"), (1, "the details with Panel")):
        args = ("--theme", theme, "--about", str(page), "--status", "10:08 wifi=off batt=100 chg")
        top = [t.shot("tall-%d-%d-%s" % (page, ph, theme), *args, "--phase", str(ph)) for ph in (0, 4000, 31000)]
        end = t.shot("tall-%d-end-%s" % (page, theme), *args, "--about-scroll", "1")
        if None in top + [end]:
            continue
        t.ck(labels(top[0]) == labels(top[1]) == labels(top[2]), "%s %s: it does not scroll by itself" % (theme, what))
        t.ck(labels(end) != labels(top[0]), "%s %s: walked to its end it moves" % (theme, what))
        # The system page's hint, A Report a Bug, is its foot when the rows walk:
        # the band under the rule is the same picture at the top and at the end,
        # and it has ink in it
        if page == 0:
            foot = [bytes(r) for r in end[1][FOOT[0]:FOOT[1]]]
            t.ck(foot == [bytes(r) for r in top[0][1][FOOT[0]:FOOT[1]]] and len(set(foot)) > 1,
                 "%s %s: Last Restart's hint stays on the screen while the rows walk" % (theme, what))
del os.environ["ZYPEROS_FLAG_DIR"]
# The last two pages' codes as a phone's camera reads them, exactly one a
# page so a scanner never takes the wrong one, on every handheld's screen
# and in both themes (the code is ink on paper in either)
WANT = {4: ["https://discord.gg/Ust8sE22Tm"], 5: ["https://zyperos.com/tip/"]}
zbar = shutil.which("zbarimg")
if not zbar:
    print("note: no zbarimg here, the last pages' codes are not read back")
sys.path.insert(0, os.path.join(ROOT, "tools"))
from handhelds import ids  # noqa: E402
for device in ids():   # every handheld in config/handhelds
    for theme in ("light", "dark"):
        for page, want in WANT.items():
            name = "support-%d-%s-%s" % (page, device, theme)
            if t.shot(name, "--device", device, "--theme", theme, "--about", str(page),
                      "--status", "10:08 wifi=off batt=100 chg") is None or not zbar:
                continue
            got = subprocess.run([zbar, "-q", "--raw", os.path.join(t.D, name + ".png")],
                                 stdout=subprocess.PIPE, text=True).stdout.split()
            t.ck(got == want, "%s: the page's codes read %s, not %s alone" % (name, got, want[0]))
# My voice on those pages has no colon, in any language
inside = False
for line in open(os.path.join(ROOT, "res", "strings", "about.txt"), encoding="utf-8"):
    if line.startswith("["):
        key = line.strip()[1:-1]
        inside = line.strip().startswith("[about.support")
    elif inside and "=" in line and not line.startswith("note"):
        lang, text = line.split("=", 1)
        t.ck(":" not in text and "\uff1a" not in text and "\\u00a0:" not in text,
             "%s in %s has a colon" % (key, lang.strip()))
if not t.fails:
    print("ok: About page information stays inside its panel in both themes, no page moves by itself, "
          "the last two pages' codes read back, one each")
sys.exit(1 if t.fails else 0)
