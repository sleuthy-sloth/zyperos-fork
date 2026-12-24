#!/usr/bin/env python3
"""MENU > Storage's lists in X's orders, and the media folders' pages, in the
real launcher.

    make check-storage

Each list of the page - the card's, a system's, Music's, Videos' and
Audiobooks' - is shot on the stand-in card (src/storage_screen.c, storage_shot) in each
order X steps through (--storage-sort), in both themes, and the launcher says
the whole list it made ("storage: order Size: Unused Art|..."), not only the
five rows the window shows. Held to:

  - the recommendations first on the card, in every order;
  - Size the largest first, A to Z by name with case not counting, Last
    Played the newest first and then the rest by size;
  - a media folder with no Last Played: asked for it, its list is by size,
    and its hint says so;
  - the media pages' rows: albums, films and books, Music's Menu Music, and
    Other Files last where the rows do not come to the folder's whole;
  - no word of the page cut or past its box, in either theme (the
    launcher's "fit:" and "i18n:" lines); a game's name too long for its row
    ends in "..." (DESIGN.md 11.32), which the launcher says as "cut data".

On a handheld with a second card slot (the R36S, DESIGN.md 11.32), the
second card's tab: Use for Games, Eject and Games on Both Cards first in
every order, then its systems and Other by the order (no Last Played: its
games' play time is no shelf's); its tab with no card in the slot has no
rows and says so. And MENU > System's Storage row: with a second card
mounted (cardslot's state file and the mount, src/card2.h's stand-ins) both
cards' room left, "342.6 + 76.8 GB free"; with the slot empty, or on a
handheld with one slot, the system card's alone. And an R36S whose system
has no cardslot (an older system under a newer ZyperOS folder: no "cardslot"
in /etc/zyperos/system's has line, ZYPEROS_SYSTEM_FILE here): no second
card's tab and MENU's row the system card's alone. A damaged second card,
whose folders cannot be read: Cannot Be Read then Repair, last in either
order; one whose check found errors: Repair alone, last; a sound card:
neither.

src/storage.c's own orders and the media rows' bytes are held by
tools/storage-check.c; this is that they reach the page. Needs the host
build (SDL2), and skips cleanly without it.
"""
import argparse
import importlib.util
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("readme_shots", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(R)

# The fixture's three, the largest first: the DS copies 1.8 GB, the art
# 1.2 GB, the states 940 MB
RECS = ["Unpacked DS Games", "Unused Art", "Old Save States"]
GAMES_BY_SIZE = ["Metal Gear Solid", "Castlevania - Symphony of the Night", "Tekken 3", "Crash Bandicoot"]
GAMES_BY_LAST = ["Castlevania - Symphony of the Night", "Crash Bandicoot", "Tekken 3", "Metal Gear Solid"]
MUSIC_BY_SIZE = ["Neon Harbor", "Paper Satellites", "Slow Static", "Coastline Radio", "Afterglow Sessions",
                 "Quiet Machines", "Small Hours", "Singles", "Live at the Pier", "Menu Music", "Other Files"]
VIDEOS_BY_SIZE = ["Sintel", "Nature Walks", "Tears of Steel", "Big Buck Bunny", "Elephants Dream"]
BOOKS_BY_SIZE = ["Pride and Prejudice", "The Time Machine"]
# The second card's stand-in (src/storage_screen.c, store_fixture_second):
# its own rows first, then by size
CARD2_TOP = ["Use for Games", "Use for PortMaster", "Eject", "Games on Both Cards"]
CARD2_BY_SIZE = ["PlayStation", "PSP", "Dreamcast", "Nintendo DS", "Nintendo 64", "SNES", "Other",
                 "Game Boy Advance"]


def az(names):
    return sorted(names, key=str.casefold) == names


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--binary", type=Path, default=ROOT / "build-native" / "zyperos",
                    help="the launcher to hold to it (another tree's build, to show a check fails there)")
    args = ap.parse_args()
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    binary = args.binary
    if not binary.is_file():
        print("FAIL no build-native/zyperos: make native first", file=sys.stderr)
        return 1
    fails = 0

    def fail(what):
        nonlocal fails
        print("  FAIL " + what)
        fails += 1

    print("Storage's lists in X's orders, and the media folders' pages, in the launcher")
    with tempfile.TemporaryDirectory(prefix="zyperos-storage-pages-") as t:
        card = Path(t) / "demo"
        R.demo_card(card, None, {"artwork": {}})
        (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")

        # The system on the card has cardslot, or not ("has" in
        # /etc/zyperos/system, ZYPEROS_SYSTEM_FILE): the second card is
        # offered only with it (card2_offered)
        with_cardslot = Path(t) / "system-cardslot"
        with_cardslot.write_text("has cardslot\n")
        without = Path(t) / "system-without"
        without.write_text("has usbdrive hostapd\n")

        def rows(theme, page, order, *more, system=with_cardslot):
            out = Path(t) / ("%s-%s-%s%s-%s.png" % (page, order, theme, "".join(more), system.name))
            r = subprocess.run([str(binary), "--shot", str(out), "--theme", theme, "--lang", "en",
                                "--screen", "systems", "--status", "10:08 24h wifi=off batt=82",
                                "--storage", page, "--storage-sort", order, *more],
                               cwd=ROOT, env=dict(R.env_for(card), ZYPEROS_SYSTEM_FILE=str(system)), text=True,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            where = "%s/%s/%s" % (theme, page, order)
            if r.returncode or not out.is_file():
                fail("%s: the shot failed: %s" % (where, r.stdout.strip()[-300:]))
                return None, None
            for line in r.stdout.splitlines():
                if line.startswith(("fit: overflow", "i18n: cut:", "i18n: off screen")):
                    fail("%s: %s" % (where, line))
            said = [l for l in r.stdout.splitlines() if l.startswith("storage: order ")]
            if not said:
                fail("%s: the launcher said no order" % where)
                return None, None
            label, _, names = said[-1][len("storage: order "):].partition(":")
            return label, names.strip().split("|") if names.strip() else []

        for theme in ("light", "dark"):
            # The card: the recommendations first, then the order's
            for order, label in (("size", "Size"), ("az", "A to Z"), ("last", "Last Played")):
                said, names = rows(theme, "main", order)
                if names is None:
                    continue
                if said != label:
                    fail("%s/main/%s: the hint says %r, not %r" % (theme, order, said, label))
                if names[:len(RECS)] != RECS:
                    fail("%s/main/%s: the recommendations are not first: %s" % (theme, order, names[:4]))
                rest = names[len(RECS):]
                if order == "size" and rest[:3] != ["PlayStation", "Videos", "Sega CD"]:
                    fail("%s/main/size: %s" % (theme, rest[:3]))
                if order == "az" and not az(rest):
                    fail("%s/main/az: not A to Z: %s" % (theme, rest))
                if order == "last" and rest[:3] != ["PlayStation", "Nintendo DS", "Game Boy Advance"]:
                    fail("%s/main/last: %s" % (theme, rest[:3]))

            # A system's page: Delete Video Snaps first, then its games
            for order, want in (("size", GAMES_BY_SIZE), ("last", GAMES_BY_LAST), ("az", None)):
                said, names = rows(theme, "system", order)
                if names is None:
                    continue
                if names[:1] != ["Delete Video Snaps"]:
                    fail("%s/system/%s: Delete Video Snaps is not first: %s" % (theme, order, names[:2]))
                games = [n for n in names[1:] if n != "Other Files"]
                if want and games[:len(want)] != want:
                    fail("%s/system/%s: %s" % (theme, order, games[:len(want)]))
                if not want and not az(games):
                    fail("%s/system/az: not A to Z: %s" % (theme, games))

            # The media pages, by size and A to Z; no Last Played there
            for page, want in (("music", MUSIC_BY_SIZE), ("videos", VIDEOS_BY_SIZE), ("books", BOOKS_BY_SIZE)):
                said, names = rows(theme, page, "size")
                if names is not None and names != want:
                    fail("%s/%s/size: %s" % (theme, page, names))
                said, names = rows(theme, page, "last")
                if names is not None and (said != "Size" or names != want):
                    fail("%s/%s/last: a media folder has no Last Played, yet: %s %s" % (theme, page, said, names))
                said, names = rows(theme, page, "az")
                if names is not None:
                    kept = [n for n in names if n != "Other Files"]
                    if said != "A to Z" or not az(kept) or sorted(names) != sorted(want):
                        fail("%s/%s/az: %s %s" % (theme, page, said, names))

            # The second card's tab, on a handheld with two slots
            for order, label in (("size", "Size"), ("az", "A to Z"), ("last", "Size")):
                said, names = rows(theme, "card2", order, "--device", "r36s")
                if names is None:
                    continue
                if said != label:
                    fail("%s/card2/%s: the hint says %r, not %r" % (theme, order, said, label))
                if names[:len(CARD2_TOP)] != CARD2_TOP:
                    fail("%s/card2/%s: its own rows are not first: %s" % (theme, order, names[:4]))
                rest = names[len(CARD2_TOP):]
                if order in ("size", "last") and rest != CARD2_BY_SIZE:
                    fail("%s/card2/%s: %s" % (theme, order, rest))
                if order == "az" and (not az(rest) or sorted(rest) != sorted(CARD2_BY_SIZE)):
                    fail("%s/card2/az: not A to Z: %s" % (theme, rest))
            said, names = rows(theme, "card2-out", "size", "--device", "r36s")
            if names is not None and names:
                fail("%s/card2-out: a tab with no card has rows: %s" % (theme, names))
            # An R36S whose system has no cardslot (an older system under a
            # newer ZyperOS folder): no tab, the page as it was
            said, names = rows(theme, "card2", "size", "--device", "r36s", system=without)
            if names is not None and names[:1] == CARD2_TOP[:1]:
                fail("%s/card2, no cardslot in the system: the second card's tab is offered: %s" % (theme, names[:3]))
            said, plain = rows(theme, "main", "size")
            if names is not None and plain is not None and names != plain:
                fail("%s/card2, no cardslot in the system: not the page as it was: %s" % (theme, names[:4]))
            # A damaged card (DESIGN.md 11.32): Cannot Be Read then Repair
            # last in either order, after what the card holds; a card whose
            # check found errors, Repair alone last; a sound card, neither
            for order in ("size", "az"):
                said, names = rows(theme, "card2-unread", order, "--device", "r36s")
                if names is not None and (names[-2:] != ["Cannot Be Read", "Repair"] or
                                          names.count("Cannot Be Read") != 1 or names.count("Repair") != 1):
                    fail("%s/card2-unread %s: not Cannot Be Read then Repair, last, once: %s" % (theme, order, names))
            said, names = rows(theme, "card2-checked", "size", "--device", "r36s")
            if names is not None and (names[-1:] != ["Repair"] or "Cannot Be Read" in names):
                fail("%s/card2-checked: not Repair alone, last: %s" % (theme, names))
            said, names = rows(theme, "card2", "size", "--device", "r36s")
            if names is not None and ("Cannot Be Read" in names or "Repair" in names):
                fail("%s/card2: Cannot Be Read or Repair on a sound card: %s" % (theme, names))

        print("MENU > System's Storage row: both cards' room left with a second card in")

        def menu_value(device, state, system=with_cardslot):
            out = Path(t) / ("menu-%s-%s-%s.png" % (device, "in" if state else "none", system.name))
            env = dict(R.env_for(card), ZYPEROS_SYSTEM_FILE=str(system))
            c2 = Path(t) / ("card2-" + device)
            (c2 / "mount").mkdir(parents=True, exist_ok=True)
            (c2 / "state").write_text(state)
            env["ZYPEROS_CARDSLOT_STATE"] = str(c2 / "state")
            env["ZYPEROS_CARD2"] = str(c2 / "mount")
            r = subprocess.run([str(binary), "--shot", str(out), "--lang", "en", "--screen", "systems",
                                "--status", "10:08 24h wifi=off batt=82", "--device", device,
                                "--menu-tab", "4", "--menu", "Storage"],
                               cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if r.returncode or not out.is_file():
                fail("menu/%s: the shot failed: %s" % (device, r.stdout.strip()[-300:]))
                return None
            free = [l[len("fit: drawn: "):] for l in r.stdout.splitlines()
                    if l.startswith("fit: drawn: ") and l.endswith(" free")]
            return free[-1] if free else ""

        mounted = "seq 3\nstate mounted\nslot TF2\nfs exfat\nkind exFAT\nserial 1A2B-3C4D\nsize 255869321216\n"
        two = menu_value("r36s", mounted)
        if two is not None and not re.fullmatch(r"[0-9.]+ \+ [0-9.]+ GB free", two):
            fail("menu/r36s, a second card in: the Storage row says %r, not both cards' room" % two)
        alone = menu_value("r36s", "seq 4\nstate absent\nslot TF2\n")
        if alone is not None and not re.fullmatch(r"[0-9.]+ GB free", alone):
            fail("menu/r36s, the slot empty: the Storage row says %r, not the system card's alone" % alone)
        one = menu_value("pixel2", mounted)
        if one is not None and not re.fullmatch(r"[0-9.]+ GB free", one):
            fail("menu/pixel2, one slot: the Storage row says %r" % one)
        older = menu_value("r36s", mounted, system=without)
        if older is not None and not re.fullmatch(r"[0-9.]+ GB free", older):
            fail("menu/r36s, no cardslot in the system: the Storage row says %r" % older)
    if fails:
        print("storage-pages: %d FAILED" % fails)
        return 1
    print("ok: every Storage list is in X's order, the media pages list their albums, films and books,\n"
          "the second card's tab its own rows first, MENU's row both cards' room, and nothing is cut,\n"
          "in both themes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
