#!/usr/bin/env python3
"""A button is one thing on every screen (DESIGN.md 11.4, "What each button
is, on every screen"): X is Details, Y the screen's one second action, and
Favorite, Forget, Remove, Delete and Sign Out are rows and never a button.

READS lists every function of the launcher that reads X or Y, with what the
button does there; HINT_X every word a hint by X says. A function that is not
in it, or a word that is not, fails: a new screen says here which of the
rule's things its X and Y are. An entry whose code is gone fails too, so the
table stays the launcher's. OWED may only get shorter.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# What X and Y may be. The rule's own, then each exception of DESIGN.md's
# second table with the functions it holds for, by name: a new one is a change
# to the rule, made here and in that table together.
RULE = {
    "X": {"details", "close", "nothing"},
    "Y": {"second", "nothing"},
}
EXCEPT = {
    # The pad types, and a digit pad has no layers to turn
    "types": {"src/keyboard.c:kb_prompt_digits", "src/keyboard.c:kb_prompt_fields"},
    # A lesson takes the button it teaches
    "lesson": {"src/tour.c:tour_key_of", "src/tour.c:tour_part_of", "src/tour_screen.c:sticks_frame"},
    # Quit, from any row and page of the menu over a game, and MP4's MENU
    "quit": {
        "src/ingame_screen.c:gm_key",           # the in-game menu, every tab
        "src/cheats_screen.c:on_key",           # its Cheats
        "src/coreopts_page.c:cop_key",          # its Core Settings
        "src/player2_screen.c:player2_page",    # its Player 2
        "src/link_screen.c:link_page",          # its Link Cable
        "src/link_screen.c:link_held",          # the game held for the other handheld
        "src/link_screen.c:link_lost_ask",      # the link lost
        "src/sysmenu_screen.c:sysmenu_key",     # MP4's MENU
    },
    # A player's transport: the lock over a video, the play mode, the speed
    "player": {"src/nowplaying_screen.c:keys_lock", "src/nowplaying_screen.c:mp4_now_screen_run"},
    # No key of a screen's: the pad's own table, a walk's or a shot's key by name
    "names": {"src/ctltab_screen.c:a table", "src/dl_screen.c:dl_test", "src/main.c:main",
              "src/scraper_screen.c:scp_test", "src/shots_screen.c:shots_hints"},
    # The second answer of a question: both buttons give it
    "both": {"src/ctltab_screen.c:pick_key"},
}

READS = {
    "src/bt_screen.c:bt_screen": {"X": "details", "Y": "second"},             # Search
    "src/cheats_screen.c:on_key": {"X": "quit", "Y": "second"},               # Search
    "src/coreopts_page.c:cop_key": {"X": "quit"},
    "src/ctltab_screen.c:a table": {"X": "names", "Y": "names"},
    "src/ctltab_screen.c:page_key": {"X": "nothing"},
    "src/ctltab_screen.c:pick_key": {"Y": "both"},
    "src/devtools_screen.c:pages_run": {"Y": "second"},                       # Snapshot
    "src/dl_screen.c:dl_page": {"Y": "second"},                               # Stop
    "src/dl_screen.c:dl_test": {"X": "names", "Y": "names"},
    "src/dl_screen.c:hub_keys": {"Y": "second"},                              # Systems
    "src/dl_screen.c:kind_keys": {"Y": "second"},                             # Systems
    "src/dl_screen.c:systems_keys": {"X": "details", "Y": "second"},          # the system's games
    "src/gameinfo_screen.c:info_key": {"X": "close"},
    "src/ingame_screen.c:gm_key": {"X": "quit"},
    "src/ingame_screen.c:synopsis_screen": {"X": "close"},
    "src/keyboard.c:kb_prompt_digits": {"X": "types", "Y": "types"},
    "src/keyboard.c:kb_prompt_fields": {"X": "types", "Y": "types"},
    "src/link_screen.c:link_held": {"X": "quit"},
    "src/link_screen.c:link_lost_ask": {"X": "quit"},
    "src/link_screen.c:link_page": {"X": "quit"},
    "src/main.c:main": {"X": "names", "Y": "names"},
    "src/menu_runner.c:wifi_key": {"X": "details", "Y": "second"},            # Rescan
    "src/morelist.c:more_key": {"X": "close"},
    "src/music_screen.c:more_key": {"X": "details"},                          # closes it
    "src/music_screen.c:page_run": {"X": "details", "Y": "second"},           # the page's own, or deny
    "src/music_screen.c:pl_more_key": {"X": "details"},                       # closes it
    "src/nowplaying_screen.c:keys_lock": {"X": "player"},                     # a video's
    "src/nowplaying_screen.c:keys_more": {"X": "details"},                    # Lock Screen
    "src/nowplaying_screen.c:lockmore_key": {"X": "details"},                 # closes it
    "src/nowplaying_screen.c:mp4_now_screen_run": {"X": "details", "Y": "player"},
    "src/player2_screen.c:player2_page": {"X": "quit", "Y": "second"},        # Switch Wi-Fi
    "src/powerscreens.c:charging_run": {"Y": "second"},                       # Charge to 100%
    "src/radl_screen.c:rdl_page": {"Y": "second"},                            # Account, Stop
    "src/report_screen.c:code_screen": {"X": "details", "Y": "second"},       # What It Sends; Wi-Fi
    "src/report_screen.c:sends_screen": {"X": "close"},
    "src/scraper_screen.c:scp_page": {"X": "owed", "Y": "second"},            # Systems, Stop
    "src/scraper_screen.c:scp_test": {"X": "names", "Y": "names"},
    "src/shelf_draw.c:empty_keys": {"Y": "second"},                           # Wi-Fi File Transfer
    "src/search_page.c:search_page_run": {"X": "details", "Y": "second"},        # From the Start
    "src/shelf_keys.c:shelf_move": {"X": "nothing", "Y": "nothing"},          # the jump's letter goes
    "src/shelf_keys.c:update_games": {"X": "details", "Y": "second"},         # From the Start
    "src/shots_screen.c:shots_hints": {"X": "names", "Y": "names"},
    "src/shots_screen.c:shots_keys": {"X": "owed", "Y": "nothing"},
    "src/stats_screen.c:stats_screen": {"Y": "second"},                       # By Game, By System
    "src/stickcal_screen.c:measure": {"Y": "second"},                         # Reset, then Skip Stick
    "src/stickcal_screen.c:try_it": {"Y": "second"},                          # the gains before
    "src/storage_screen.c:storage_screen": {"X": "details", "Y": "second"},      # the list's order
    "src/sync_screen.c:page_input": {"Y": "second"},                          # Show Code
    "src/sysmenu_screen.c:sysmenu_key": {"X": "quit"},
    "src/tour.c:tour_key_of": {"X": "lesson", "Y": "lesson"},
    "src/tour.c:tour_part_of": {"X": "lesson", "Y": "lesson"},
    "src/tour_screen.c:sticks_frame": {"Y": "lesson"},
    "src/update_screen.c:update_screen_body": {"Y": "second"},                # Roll Back, Cancel
}

# Not the rule yet, each with why. No new ones.
OWED = {
    "src/scraper_screen.c:scp_page X": "Videos For on a page nothing opens",
    "src/shots_screen.c:shots_keys X": "deletes the screenshot, until the Album takes this shelf's place",
}

# Files that name X and Y as the pad's and not as a screen's keys: the input
# itself, what each handheld has, what a game's buttons give, hotkeys, desk mode
PAD = re.compile(r"^src/(inmodel|inengine|inbutton|platform\w*|profile|controls|ctltab|remap\w*|hotkeys\w*|hkstore|"
                 r"menubutton|menukeys\w*|devtools_buttons|lstick|pico8|p8pad|portdoc|p2|device/.*|ds/button)\.c$")

# What a hint by X says
HINT_X = {
    "S_GAMES_DETAILS", "S_REPORT_WHAT",
    "S_GAMEMENU_QUIT",      # over a game
    "S_MP4_HINT_LOCK",      # a player's
    "S_CONTROLS_DETAILS", "S_CONTROLS_LOCK",   # the Controls pages' rows for the two
    "S_CONTROLS_PM_FILTERS",                   # PortMaster's own keys, as its program has them
    "S_GAMEMENU_DELETE_YES",                   # shots_screen's, owed
}
# ...and what no hint but A's does: these are rows
ROWS_ONLY = re.compile(r"S_\w*(FAVORITE|FORGET|UNPAIR|DELETE|REMOVE|SIGN_OUT)\w*")
ROWS_ONLY_BUT = {("src/shots_screen.c", "S_GAMEMENU_DELETE_YES")}

HINT = re.compile(r'(?:\{\s*|legend2\(|,\s*|\.key\s*=\s*)"(X|Y|START|SELECT)"\s*[,;]([^{}]*)')


def bare(text, strings=False):
    """`text` with its comments blank (and its strings), its lines kept."""
    def blank(m):
        s = m.group(0)
        if s[0] == "/" or strings:
            return re.sub(r"[^\n]", " ", s)
        return s
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', blank, text, flags=re.S)


def reads(text):
    """{function: the buttons of X and Y it names}"""
    out, depth, name, inside = {}, 0, None, None
    for line in bare(text, True).split("\n"):
        if line.startswith("#"):
            continue
        if depth == 0:
            m = re.match(r"[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\(", line)
            if m:
                name = m.group(1)
        for t in re.finditer(r"[{}]|\bIN_([XY])\b", line):
            if t.group(0) == "{":
                if depth == 0:
                    inside = name
                depth += 1
            elif t.group(0) == "}":
                depth -= 1
                if depth == 0:
                    name = None
            elif depth:
                out.setdefault(inside or "a table", set()).add(t.group(1))
    return out


def bodies(text):
    """{function: its body}, comments and strings blank"""
    out = {}
    for m in re.finditer(r"^[A-Za-z_][^\n;#]*?\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\n\{\n(.*?)^\}", bare(text, True), re.S | re.M):
        out[m.group(1)] = m.group(2)
    return out


# X is Details, and the question comes after a row of it: a function whose X is
# Details and that asks opens Details too (sends_screen is Report a Bug's: what
# the report holds)
ASKS = re.compile(r"\b(confirm_ask|\w+_asked)\s*\(")
OPENS = re.compile(r"\b(\w*more\w*|sends_screen)\s*\(")


def hold(files, table=READS, owed=OWED):
    """What breaks the rule in `files` ({path: text}), a line each."""
    bad, seen = [], set()
    for path, text in sorted(files.items()):
        if not PAD.match(path):
            body = bodies(text)
            for fn, keys in sorted(reads(text).items()):
                at = "%s:%s" % (path, fn)
                for k in sorted(keys):
                    what = table.get(at, {}).get(k)
                    seen.add((at, k))
                    if what is None:
                        bad.append("%s reads %s and is not in READS: %s" % (at, k, (
                            "X is Details, the details of what is under the cursor" if k == "X" else
                            "Y is the screen's one second action")))
                    elif what == "owed":
                        if "%s %s" % (at, k) not in owed:
                            bad.append("%s: %s is owed with no reason in OWED" % (at, k))
                    elif what in EXCEPT:
                        if at not in EXCEPT[what]:
                            bad.append('%s: %s is "%s", which is only for %s'
                                       % (at, k, what, ", ".join(sorted(EXCEPT[what]))))
                    elif what == "details" and ASKS.search(body.get(fn, "")) and not OPENS.search(body[fn]):
                        bad.append("%s: X asks its question with no Details before it" % at)
                    elif what not in RULE[k]:
                        bad.append('%s: %s cannot be "%s"' % (at, k, what))
        for m in HINT.finditer(bare(text)):
            ids = re.findall(r"\bS_[A-Z0-9_]+\b", m.group(2))
            for i in ids:
                if m.group(1) == "X" and i not in HINT_X:
                    bad.append("%s: X says %s: X is Details (HINT_X)" % (path, i))
                if ROWS_ONLY.fullmatch(i) and (path, i) not in ROWS_ONLY_BUT:
                    bad.append("%s: %s says %s, which is a row of Details" % (path, m.group(1), i))
    for at, keys in sorted(table.items()):
        for k in sorted(keys):
            if (at, k) not in seen:
                bad.append("%s no longer reads %s: take it out of READS" % (at, k))
    for what, places in sorted(EXCEPT.items()):
        for at in sorted(places):
            if what not in table.get(at, {}).values():
                bad.append('%s is not "%s" any more: take it out of EXCEPT' % (at, what))
    for o in sorted(owed):
        at, k = o.rsplit(" ", 1)
        if table.get(at, {}).get(k) != "owed":
            bad.append("%s is not owed any more: take it out of OWED" % o)
    return bad


def self_test(files):
    """The check sees what it is for."""
    def broken(path, old, new):
        assert old in files[path], (path, old)
        return hold(dict(files, **{path: files[path].replace(old, new, 1)}))

    new = dict(files, **{"src/zz_screen.c": "static void zz_keys(app *a)\n{\n\tif (a->in.pressed[IN_X]) fav();\n}\n"})
    second = dict(READS, **{"src/zz_screen.c:zz_keys": {"X": "quit"}})
    said = dict(files, **{"src/zz_screen.c": 'static void f(void)\n{\n\th[0] = (key_hint){ "Y", T(S_CONTROLS_FAVORITE) };\n}\n'})
    return [
        ("a new screen that reads X", any("zz_keys reads X" in b for b in hold(new))),
        ("a second screen where X quits", any('zz_keys: X is "quit"' in b for b in hold(new, second))),
        ("a hint that makes Favorite a button", any("S_CONTROLS_FAVORITE" in b for b in hold(said))),
        ("Y on the details page", any("info_key reads Y" in b for b in broken(
            "src/gameinfo_screen.c", "key == IN_ACCEPT && sel < n", "key == IN_Y && sel < n"))),
        ("X on a page without Details", any("rdl_page reads X" in b for b in broken(
            "src/radl_screen.c", "a->in.pressed[IN_Y]", "a->in.pressed[IN_X]"))),
        ("X that asks at once", any("systems_keys: X asks" in b for b in hold(dict(files, **{
            "src/dl_screen.c": re.sub(r"sys_more_delete\([^)]*\) && ", "", files["src/dl_screen.c"])})))),
        ("X that says Forget", any("S_WIFI_FORGET" in b for b in broken(
            "src/wifi_menu.c", '"X", T(S_GAMES_DETAILS)', '"X", T(S_WIFI_FORGET)'))),
        ("a comment that names X is no key", hold(dict(files, **{
            "src/zz.c": "static void f(void)\n{\n\t/* IN_X */\n}\n"})) == hold(files)),
    ]


def main():
    files = {}
    for p in glob.glob(os.path.join(ROOT, "src", "**", "*.c"), recursive=True):
        with open(p, encoding="utf-8") as f:
            files[os.path.relpath(p, ROOT)] = f.read()
    bad = hold(files)
    for b in bad:
        print("  FAIL %s" % b)
    if bad:
        print("buttonrule: %d places differ (DESIGN.md 11.4, What each button is)" % len(bad))
        return 1
    missed = [n for n, ok in self_test(files) if not ok]
    for n in missed:
        print("  FAIL the check does not see: %s" % n)
    if missed:
        return 1
    print("ok: X and Y are one thing in %d places, %d still owed" % (len(READS), len(OWED)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
