#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every option row keeps one rule (DESIGN.md 9, src/menu.h's menu_choice).

    make check-menu-rows

A row with more than two choices opens its list on A; one with two turns
over; Left and Right step every row, and a row that opens a page and says
one of its choices steps that choice in place (2026-12-13). The menu runner does the A part for any
row whose build gives it a table of choices (menu_choose), so the rule holds
when every option row has one, and every table says what its row says.

The real launcher, on the demonstration card's shelves (a console's and MP4's)
in English, prints each option page's rows (--rows-report): MENU, the shelf's
menu, Theme, Night Mode's page, Screen Colors' page, Hotkeys (MENU's and a
game's), the in-game menu's Game and Display tabs, Video Snaps, Menu Music and
On-Screen Stats. This fails on:

  - a row that steps (its sound class rings or says A does nothing) with no
    table, unless it is one of two choices (On and Off, or a pair named below)
  - a table whose choice that is on is not what its row says, word for word
    (its list shows the row's words as they are, src/menu_pick.c)
  - a table of one choice, or a list of its own on a row not named below
  - a table whose row Left and Right do not step (its sound class), but
    Language's
  - a row that says a value Left and Right do not change, unless it is a
    switch, a pair, a key chord or a status row named below (STATUS)

so a new option row of more than two choices cannot ship without its list.

A graded bar (src/ds/scale.h: Screen Colors' Temperature, Tint, Contrast,
Saturation and Gamma) is one value from -10 to +10, no choice of several:
Left and Right move its knob, stopping at its ends, and A does nothing, so
it has no list. A Hotkeys action (Fast Forward, Quit...) says its key chord,
or None until one is set: A takes a new chord, and Left and Right leave it.

And in every language, a row's value or a choice of its table that is one of
res/strings' and begins with a small letter: every value beside a row's name
begins with a capital (GLOSSARY.md), "Never" and "Not connected" as "Off"
does. A name keeps its own case (a core's "pcsx_rearmed", a song's), and a
number or a unit begins as it begins. tools/i18n-shots.py holds the same of
every value it draws, on every screen."""
import importlib.util
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("readme_shots", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(R)
# Its strings by language: which words a value is the table's (small_first)
_spec = importlib.util.spec_from_file_location("i18n_shots", ROOT / "tools" / "i18n-shots.py")
S = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(S)

SND_RING, SND_NO_A = 1, 2
# Steppers of two choices that are not On and Off: they turn over on A as
# their screens have them, and need no list
PAIRS = {"Home Screen", "System Order", "Clock", "Audio Output", "USB Accessories", "View",
         "Corners", "Swap Screens", "Stylus", "Pak", "power: Turn Off"}
# Rows that open a list or a page of their own on A: Language's list, and
# the pages whose row says one of their choices, which Left and Right step
# in place (Night Mode's mode, Theme's accent, Screen Colors' look); Videos
# For's list, each choice with how many and how much; and
# Screen Colors' own Look row, whose list the page opens with the whole
# screen in the look under the cursor, keeping the one picked at once (a
# choice sent as steps would put every look between on the panel).
# A row's name, or its page's and its name ("screen: Look")
OWN = {"Language", "Night Mode", "Theme", "Screen Colors", "Videos For", "screen: Look"}
# Of those, the one Left and Right leave alone: a language put on restarts
# the game's resident and every face, a press each
OWN_NO_STEP = {"Language"}
# Rows whose value says a state or what their page holds, no choice of
# several to step: each new row with a value is one of these or an option
# row, so no row can show a choice that Left and Right do not change
STATUS = {"Home Systems", "Menu Music", "Wi-Fi", "Wi-Fi File Transfer", "ScreenScraper",
          "RetroAchievements", "Date & Time", "Sticks", "LED Lights", "Storage", "Games", "Cheats",
          "Achievements", "Delete All", "SteamGridDB", "On the Card", "Playing", "Shows", "Bluetooth",
          "Sync", "System Update", "Core Settings", "Play Time", "Downloads"}
# What every row with a table must have from its sound class: it steps on
# Left and Right (rings round, stops at its ends, or plays its own)
SND_STEPS = 1 | 2 | 4
# A graded bar's value (src/ds/scale.c's mark): a scale, not choices
SCALE = "\x1bscale "
# The pages whose rows say a key chord, or the words for none (hotkeys.none)
CHORD_PAGES = {"hotkeys", "hotkeys-game"}
# The languages besides English whose values are held to a capital
LANGS = [code for code in S.i18n.CODES if code != "en"]


def words(sid, lang="en"):
    """A string of res/strings in a language, by its id ("hotkeys.none")"""
    for _name, s, form in S.i18n.flat(S.i18n.parse([])):
        if s.id == sid:
            return S.i18n.get(s, lang, form)
    raise SystemExit("menu-rows-check: no string %s" % sid)


def report(binary, card, tag, focus, tmp, lang="en", device=None):
    (card / "ZyperOS/.last").write_text(tag + "\n" + focus + "\n")
    shot = Path(tmp) / ("rows-%s-%s-%s.png" % (tag, lang, device or "host"))
    cmd = [str(binary), "--shot", str(shot), "--lang", lang, "--screen", "systems",
           "--status", "10:08 24h wifi=off batt=82", "--fn-volume", "--rows-report"]
    if device:
        cmd += ["--device", device]
    # The report on stdout alone: the launcher's stderr is line-buffered and
    # its stdout is not when a pipe, so in one pipe a "wrote" line lands in
    # the middle of a row once the rows pass stdout's buffer (4096 bytes on
    # Linux), and that row is cut
    r = subprocess.run(cmd, cwd=ROOT, env=R.env_for(card), text=True, errors="replace",
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    rows = [l[6:].split("\t") for l in r.stdout.splitlines() if l.startswith("rows: ")]
    assert rows, "%s: no rows reported (exit %d): %s" % (tag, r.returncode, (r.stdout + r.stderr)[-600:])
    return rows


def no_row(binary, card, tmp, fails):
    """A shot of a MENU row this handheld has not, with A pressed on it
    (check-i18n-shots' "not on" shots: Rumble on the R36S, FN Switch on the
    Pixel 2): it fails, says so, and ends. A went to the row the cursor fell
    back to, Search Games, whose keyboard waited for keys, so the shot and a
    whole check-i18n-shots never ended"""
    (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")
    for device in ("pixel2", "r36s"):
        cmd = [str(binary), "--shot", str(Path(tmp) / ("no-row-%s.png" % device)), "--screen", "systems",
               "--status", "10:08 24h wifi=off batt=82", "--device", device,
               "--menu", "No Such Row", "--press", "a"]
        try:
            r = subprocess.run(cmd, cwd=ROOT, env=R.env_for(card), text=True, errors="replace",
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
        except subprocess.TimeoutExpired:
            fails.append("%s: --menu with a row it has not and --press a: the shot did not end in 60 s "
                         "(A went to the row the cursor fell back to)" % device)
            continue
        if r.returncode == 0 or "--menu: no row called No Such Row" not in r.stdout:
            fails.append("%s: --menu with a row it has not: exit %d, not said as failed: %s"
                         % (device, r.returncode, r.stdout[-300:]))


def capitals(lang, reports, fails):
    """A value or a choice of the table's own words that begins with a small
    letter, once each"""
    said = set()
    for page, label, value, *_, choices in reports:
        for text in [value] + (choices.split("\x1f") if choices else []):
            small = S.strings_of(lang).small_first(text)
            if small and (lang, text) not in said:
                said.add((lang, text))
                fails.append("%s: %s: %s: %r begins with a small letter (%s)"
                             % (lang, page, label, text, "/".join(list(dict.fromkeys(small))[:3])))


def main():
    binary = ROOT / "build-native/zyperos"
    fails, seen = [], 0
    with tempfile.TemporaryDirectory(prefix="zyperos-rows-") as tmp:
        demo, media = Path(tmp) / "demo", Path(tmp) / "media"
        R.demo_card(demo, None, {"artwork": {}})
        R.media_card(media)
        # And MENU > LED Lights' page as the Smart Pro has it, its lights RGB
        # and in zones: the page's every row (the host has no lights)
        lights = [r for r in report(binary, demo, "PS1", R.FOCUS + ".chd", tmp, device="smartpro")
                  if r[0] == "lights"]
        if not any(r[1] == "Color" for r in lights):
            fails.append("lights: the Smart Pro's LED Lights page has no Color row")
        # And MENU > System > Slow Down At as the Pixel 2 has it (the host's
        # chip has no slow-down trip): its three degrees, the one on what the
        # row says
        throttle = [r for r in report(binary, demo, "PS1", R.FOCUS + ".chd", tmp, device="pixel2")
                    if r[1] == "Slow Down At"]
        if not throttle:
            fails.append("menu: the Pixel 2's MENU has no Slow Down At row")
        reports = (report(binary, demo, "PS1", R.FOCUS + ".chd", tmp) + report(binary, media, "MP4", "", tmp)
                   + lights + throttle)
        capitals("en", reports, fails)
        for lang in LANGS:
            capitals(lang, report(binary, demo, "PS1", R.FOCUS + ".chd", tmp, lang)
                     + report(binary, media, "MP4", "", tmp, lang)
                     + [r for r in report(binary, demo, "PS1", R.FOCUS + ".chd", tmp, lang, "smartpro")
                        if r[0] == "lights"], fails)
        no_row(binary, demo, tmp, fails)
    none_word = words("hotkeys.none")
    for page, label, value, live, snd, n, cur, none, own, word, _choices in reports:
        snd, n, cur, none, own = int(snd), int(n), int(cur), int(none), int(own)
        where = "%s: %s" % (page, label)
        if n:
            seen += 1
            # Every option row steps in place (DESIGN.md 11.3, 2026-12-13:
            # Screen Colors opened its list and Left and Right did nothing)
            if not snd & SND_STEPS and label not in OWN_NO_STEP and live == "1":
                fails.append("%s has choices but Left and Right do not step them (its sound class %d): "
                             "a row with several choices changes on Left and Right" % (where, snd))
            if own:
                if label not in OWN and where not in OWN:
                    fails.append("%s opens a list of its own; only %s may" % (where, ", ".join(sorted(OWN))))
                continue
            if n < 2:
                fails.append("%s: a table of %d choice" % (where, n))
            # The row says the choice that is on, as the list shows it; with
            # none on as a whole it says something else
            if not none and value and word != value:
                fails.append("%s says %r and its table has %r on" % (where, value, word))
            continue
        if live != "1" or not value or value == "(tick)":
            continue
        # A key chord (Hotkeys' actions: A takes a new one) is no choice, nor
        # is such a row before one is set: it says None (hotkeys.none)
        if not snd and (value.startswith("\x1bK") or (page in CHORD_PAGES and value == none_word)):
            continue
        # A graded bar: Left and Right move its knob and stop at its ends,
        # heard after (SND_NO_A), and A does nothing; no list
        if value.startswith(SCALE) and snd == SND_NO_A:
            continue
        switch0 = value.split(" · ")[0] in ("On", "Off")
        if not snd & SND_STEPS and not switch0 and label not in PAIRS and label not in STATUS:
            fails.append("%s says %r and Left and Right do not change it: give it its choices and its steps, "
                         "or name it a status row (STATUS)" % (where, value))
        # On or Off, alone or before a size ("On · 1.2 GB", a system's Video
        # Snaps): a switch, two choices
        switch = value.split(" · ")[0] in ("On", "Off")
        if snd & (SND_RING | SND_NO_A) and not switch and label not in PAIRS:
            fails.append("%s steps (%r) with no table of choices: give it one (menu.h's menu_choice)"
                         % (where, value))
    for f in fails:
        print("  FAIL " + f)
    if fails:
        sys.exit(1)
    print("ok: %d option rows open their list on A or turn over; every table says what its row says; "
          "every value and choice in %d languages begins with a capital; a shot of a row a handheld has "
          "not fails and ends" % (seen, len(LANGS) + 1))


main()
