#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""X is Quit on the in-game menu's own pages, as on its rows (DESIGN.md
11.28's "X is Quit"): Core Settings (11.65), Player 2 (11.43) and the Link
Cable (11.72). Cheats keeps X as its On First (11.66) and is not here.

    make check-coreopts-x         (after make native; builds Diatom and its stub)

The real launcher in desk mode's dummy window on tools/desk's sample card,
with Diatom's desktop build as the resident and Diatom's stub core standing
in for the NES's (FCEUmm), whose options fill Core Settings, and for the
Game Boy's Gambatte, the Link Cable's core. As every handheld in
config/handhelds, for each page: a game runs, MENU opens the in-game menu, Down to the page's
row and A opens the page; B there goes back to the menu, the game still
paused; A opens it again and X closes it and ends the game as Quit does,
back on the shelf. The NES is a Same Buttons system, whose Player 2 row every
handheld has whatever its profile's .player2 says (src/p2.c). The Link Cable as the Pixel 2 alone: desk mode is the
USB-C cable's joiner there (ZYPEROS_DESK_LINK_CABLE=1), and the Brick's
row is quiet with no Wi-Fi adapter, so it never opens. Each step reads the
screen and focus (desk state) and the launcher's and Diatom's logs. Skips
without SDL2 or a built launcher.

Then a system's own pick over an every-system default, and Reset Core
Settings (11.65), on the same game. The pick: with the stub declaring mGBA's
Super Game Boy options too (STUBCORE_MGBA), the NES's row of
mgba_sgb_borders (ON) goes to the core after every system's default (OFF),
so the core runs ON, and the page shows ON's words ("enabled"), not the
default's ("disabled"); Left back to OFF forgets the row. Reset: the page's last row is
quiet while no option has a pick of the player's, so the cursor never lands
on it; Right on the stub's Probe keeps a row in the library and makes it
live; A on it asks first (Cancel keeps the pick), and Reset forgets the
NES's row, sends the Probe back to its default to the running core at once,
and leaves the row quiet again.

Then the same Reset with no game running: the NES shelf's own menu (MENU on
the shelf) passes its Reset Core Settings by while nothing is picked, lands
on it after a pick made in the game, asks first (B keeps the pick), and Reset
forgets it. Last, a start that ends before its first frame: the stub's test
setting start-crash (STUBCORE_MGBA's stubcore_start) dies as the game loads;
the shelf asks, on Cancel; B keeps the pick and a second start that dies the
same way asks nothing; a pick more and it asks again, Reset forgets both, and
the game starts.

And before all of it, once, as the Pixel 2 (the page is one on every
handheld), rows the core hides (STUBCORE_DISPLAY): an option with no row now
is left out; the cursor stays on the option that was changed as the rows
over it come and go, from its list too; a hidden option keeps its pick, the
next start has it, and Reset forgets it. `--display` runs that part alone.
"""
import importlib.machinery
import importlib.util
import json
import os
import re
import shutil
import signal
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from handhelds import ids  # noqa: E402
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def ask(sock, line, timeout=30):
    if line.startswith('tap '):
        # A press of a button the last tap still holds is no new press: on a
        # busy computer the release comes later than its 80 ms
        button = line.split()[1]
        wait_state(sock, lambda st: button not in st.get('held', []))
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    out = b''
    while True:
        b = s.recv(65536)
        if not b:
            break
        out += b
    return json.loads(out.decode() or '{}')


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def wait_log(path, text, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        if path.exists() and text in path.read_text(errors='replace'):
            return True
        time.sleep(0.05)
    return False


def wait_state(sock, ok, timeout=10):
    end = time.time() + timeout
    st = ask(sock, 'state')
    while not ok(st) and time.time() < end:
        time.sleep(0.05)
        st = ask(sock, 'state')
    return st


def gb_rom():
    spec = importlib.util.spec_from_file_location('gblink_rom', ROOT / 'tools/gblink-rom.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.rom()


def open_game(ctl, path, core):
    """px2-open's open (src/ctl.h) on the launcher's channel: the game runs"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(20)
    s.connect(str(ctl / 'ctl.sock'))
    s.sendall(f'open\tpath={path}\tcore={core}\n'.encode())
    line = s.makefile().readline().strip()
    s.close()
    return line


def page_x(sock, ctl, llog_path, dlog_path, device, game, core, row, quit_line):
    """One page: the game runs, MENU, Down to `row`, A opens the page; B goes
    back to the menu with the game paused; A again, then X ends the game"""
    loads = dlog_path.read_text(errors='replace').count('retro_load_game')
    open_game(ctl, game, core)
    end = time.time() + 15
    while time.time() < end and dlog_path.read_text(errors='replace').count('retro_load_game') <= loads:
        time.sleep(0.05)
    check(dlog_path.read_text(errors='replace').count('retro_load_game') > loads,
          f'{device}, {row}: the game runs on the stub core')
    time.sleep(1.5)

    ask(sock, 'tap menu')
    time.sleep(1.2)
    on = ''
    for _ in range(16):
        on = ask(sock, 'state').get('focus', '')
        if on == row:
            break
        ask(sock, 'tap down')
        time.sleep(0.25)
    check(on == row, f'{device}: the in-game menu has {row} (on "{on}")')

    # A opens the page; B goes back to the menu, the game still paused
    ask(sock, 'tap a')
    st = wait_state(sock, lambda s: s.get('screen') == row)
    check(st.get('screen') == row, f'{device}: A opens the {row} page (screen "{st.get("screen")}")')
    if row == 'Core Settings':
        check(st.get('focus') not in ('', 'No options.'),
              f'{device}: the page has the stub\'s options (on "{st.get("focus")}")')
    ask(sock, 'tap b')
    st = wait_state(sock, lambda s: s.get('screen') != row and s.get('focus') == row)
    check(st.get('screen') != row and st.get('focus') == row and
          quit_line not in llog_path.read_text(errors='replace'),
          f'{device}: B on the {row} page goes back to the menu, the game still paused')

    # A again, then X: the page closes and the game ends as Quit ends it
    ask(sock, 'tap a')
    wait_state(sock, lambda s: s.get('screen') == row)
    ask(sock, 'tap x')
    quit = wait_log(llog_path, quit_line, 5)
    check(quit, f'{device}: X on the {row} page is Quit')
    if not quit:
        # The page still open: B to the menu, and X on its rows quits, so
        # the next page starts from the shelf as it would have
        ask(sock, 'tap b')
        wait_state(sock, lambda s: s.get('screen') != row)
        ask(sock, 'tap x')
        wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)
        return
    st = wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)
    check(st.get('screen') in ('games', 'systems'),
          f'{device}: after X on {row} the game ends and the shelf is back (screen "{st.get("screen")}")')


def nes_rows(card):
    """The library's rows of the player's for the NES's core options"""
    lib = card / 'shared/.zyperos/library.db'
    if not lib.exists():
        return {}
    con = sqlite3.connect(f'file:{lib}?mode=ro', uri=True)
    try:
        return dict(con.execute("SELECT key, value FROM settings WHERE key LIKE 'coreopt.NES.%'"))
    finally:
        con.close()


def focus_after(sock, key, want=None, timeout=3):
    ask(sock, f'tap {key}')
    if want is None:
        time.sleep(0.4)
        return ask(sock, 'state')
    return wait_state(sock, lambda s: s.get('focus') == want, timeout)


def reset_walk(sock, ctl, card, llog_path, dlog_path, device, game, core):
    """Reset Core Settings on the stub's NES game (DESIGN.md 11.65)"""
    page, row = 'Core Settings', 'Reset Core Settings'
    loads = dlog_path.read_text(errors='replace').count('retro_load_game')
    open_game(ctl, game, core)
    end = time.time() + 15
    while time.time() < end and dlog_path.read_text(errors='replace').count('retro_load_game') <= loads:
        time.sleep(0.05)
    time.sleep(1.5)
    ask(sock, 'tap menu')
    time.sleep(1.2)
    for _ in range(16):
        if ask(sock, 'state').get('focus', '') == page:
            break
        ask(sock, 'tap down')
        time.sleep(0.25)
    ask(sock, 'tap a')
    st = wait_state(sock, lambda s: s.get('screen') == page)
    probe = st.get('focus', '')
    check(st.get('screen') == page and probe not in ('', row, 'No options.'),
          f'{device}: {page} opens on the stub\'s option (on "{probe}")')
    check(not nes_rows(card), f'{device}: no pick of the player\'s yet')
    st = focus_after(sock, 'up')
    last = st.get('focus', '')
    check(last not in ('', row), f'{device}: {row} is quiet with nothing picked: Up goes round to the last '
          f'option, not to it (on "{last}")')
    focus_after(sock, 'down', probe)

    # A pick: kept for the NES, and the row is live
    focus_after(sock, 'right')
    rows = nes_rows(card)
    check(rows.get('coreopt.NES.stubcore_probe') == 'probe-other',
          f'{device}: Right on the Probe keeps the pick for the NES ({rows})')
    st = focus_after(sock, 'up', row)
    check(st.get('focus') == row, f'{device}: with a pick, Up goes round to {row} (on "{st.get("focus")}")')

    # A asks first, the cursor on Cancel; B keeps the pick
    st = focus_after(sock, 'a', 'Cancel')
    check(st.get('screen') == row and st.get('focus') == 'Cancel',
          f'{device}: A on {row} asks first, on Cancel (screen "{st.get("screen")}", on "{st.get("focus")}")')
    st = focus_after(sock, 'b', row)
    check(st.get('screen') == page and nes_rows(card).get('coreopt.NES.stubcore_probe') == 'probe-other',
          f'{device}: B is Cancel: back on the page, the pick kept')

    # Reset: the row forgotten, the Probe sent back at once, the row quiet
    focus_after(sock, 'a', 'Cancel')
    st = focus_after(sock, 'right', 'Reset')
    check(st.get('focus') == 'Reset', f'{device}: Right goes to Reset (on "{st.get("focus")}")')
    ask(sock, 'tap a')
    said = wait_log(llog_path, 'coreopts: Reset Core Settings, 1 rows of NES forgotten', 5)
    check(said, f'{device}: Reset forgets the NES\'s one row')
    check(not nes_rows(card), f'{device}: the library has no pick of the NES\'s options left')
    check(wait_log(llog_path, 'coreopts: stubcore_probe back to probe-default', 2),
          f'{device}: the running core is sent the Probe\'s default at once')
    st = wait_state(sock, lambda s: s.get('screen') == page and s.get('focus') == last)
    check(st.get('screen') == page and st.get('focus') == last,
          f'{device}: back on the page, {row} quiet again, the cursor on the last option '
          f'(screen "{st.get("screen")}", on "{st.get("focus")}")')
    ask(sock, 'tap x')
    wait_log(llog_path, 'coreopts: X on the page, Quit', 5)
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)


def set_nes_row(card, key, value):
    """A row of the NES's in the card's library, as the launcher would keep
    it (the launcher reads its library again for what it asks)"""
    con = sqlite3.connect(card / 'shared/.zyperos/library.db')
    with con:
        con.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', (key, value))
    con.close()


def game_page_pick(sock, ctl, dlog_path, game, core, option, rights):
    """In the game, Core Settings' `option` stepped Right `rights` times, then
    X: a pick of the player's kept, the game ended"""
    page = 'Core Settings'
    loads = dlog_path.read_text(errors='replace').count('retro_load_game')
    open_game(ctl, game, core)
    end = time.time() + 15
    while time.time() < end and dlog_path.read_text(errors='replace').count('retro_load_game') <= loads:
        time.sleep(0.05)
    time.sleep(1.5)
    ask(sock, 'tap menu')
    time.sleep(1.2)
    for _ in range(16):
        if ask(sock, 'state').get('focus', '') == page:
            break
        ask(sock, 'tap down')
        time.sleep(0.25)
    ask(sock, 'tap a')
    wait_state(sock, lambda s: s.get('screen') == page)
    for _ in range(8):
        if ask(sock, 'state').get('focus', '') == option:
            break
        ask(sock, 'tap down')
        time.sleep(0.25)
    for _ in range(rights):
        focus_after(sock, 'right')
    ask(sock, 'tap x')
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)


def menu_rows_seen(sock, steps=24):
    """MENU on the shelf, then Down through the system's menu: the rows the
    cursor lands on, in order (the menu still open)"""
    ask(sock, 'tap menu')
    time.sleep(1.0)
    seen = [ask(sock, 'state').get('focus', '')]
    for _ in range(steps):
        ask(sock, 'tap down')
        time.sleep(0.2)
        f = ask(sock, 'state').get('focus', '')
        if f in seen:
            break
        seen.append(f)
    return seen


def shelf_reset_walk(sock, ctl, card, llog_path, dlog_path, device, game, core):
    """A system's menu's Reset Core Settings, no game running (DESIGN.md 11.65)"""
    row = 'Reset Core Settings'
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)
    check(not nes_rows(card), f'{device}: no pick of the player\'s for the NES yet')
    seen = menu_rows_seen(sock)
    check('Core' in seen or 'Sort By' in seen, f'{device}: MENU on the NES shelf is its menu ({seen})')
    check(row not in seen, f'{device}: the system menu\'s {row} is quiet with no pick: the cursor passes it')
    ask(sock, 'tap b')
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'))

    game_page_pick(sock, ctl, dlog_path, game, core, 'Probe', 1)
    check(nes_rows(card).get('coreopt.NES.stubcore_probe') == 'probe-other',
          f'{device}: a pick made in the game ({nes_rows(card)})')
    seen = menu_rows_seen(sock)
    check(row in seen, f'{device}: with a pick, the cursor lands on the system menu\'s {row} ({seen})')
    while ask(sock, 'state').get('focus', '') != row and seen:
        ask(sock, 'tap up')
        time.sleep(0.2)
        seen.pop()
    st = focus_after(sock, 'a', 'Cancel')
    check(st.get('screen') == row and st.get('focus') == 'Cancel',
          f'{device}: A on it asks first, on Cancel (screen "{st.get("screen")}", on "{st.get("focus")}")')
    focus_after(sock, 'b', row)
    check(nes_rows(card).get('coreopt.NES.stubcore_probe') == 'probe-other',
          f'{device}: B is Cancel, the pick kept')
    focus_after(sock, 'a', 'Cancel')
    focus_after(sock, 'right', 'Reset')
    ask(sock, 'tap a')
    check(wait_log(llog_path, 'coreopts: Reset Core Settings with no game, 1 rows of NES (fceumm) forgotten', 5),
          f'{device}: Reset from the menu forgets the NES\'s one pick, with no game running')
    check(not nes_rows(card), f'{device}: no pick of the NES\'s left')
    time.sleep(0.4)
    check(ask(sock, 'state').get('focus', '') != row, f'{device}: the row quiet again, the cursor off it')
    ask(sock, 'tap b')
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'))


def said(text, *logs):
    """How many times the logs say `text`: the first Diatom's own, and the
    launcher's, where the Diatom it starts again after a death writes"""
    return sum(p.read_text(errors='replace').count(text) for p in logs if p.exists())


def start_fail(sock, ctl, logs, game, core):
    """The game opened, and its start ended before its first frame (the stub
    dies as it loads, the resident Diatom and then the standalone one):
    back on the shelf, or under the question"""
    died = said('dying as the game loads', *logs)
    open_game(ctl, game, core)
    end = time.time() + 20
    while time.time() < end and said('dying as the game loads', *logs) <= died:
        time.sleep(0.05)
    return said('dying as the game loads', *logs) > died


def start_fail_walk(sock, ctl, card, llog_path, dlog_path, device, game, core):
    """The shelf's question after a start that ended before its first frame
    (DESIGN.md 11.65): asked with a pick, once for the same picks, again
    when they change; Reset forgets them and the game starts"""
    head, asked = 'Reset Core Settings', 'ended before its first frame'
    game_page_pick(sock, ctl, dlog_path, game, core, 'Start (Test)', 1)
    check(nes_rows(card).get('coreopt.NES.stubcore_start') == 'start-crash',
          f'{device}: the test setting that stops a start, picked ({nes_rows(card)})')
    logs = (dlog_path, llog_path)
    n0 = llog_path.read_text(errors='replace').count(asked)
    check(start_fail(sock, ctl, logs, game, core), f'{device}: the stub dies as the game loads')
    st = wait_state(sock, lambda s: s.get('screen') == head, 15)
    check(st.get('screen') == head and st.get('focus') == 'Cancel',
          f'{device}: the shelf asks, on Cancel (screen "{st.get("screen")}", on "{st.get("focus")}")')
    check(llog_path.read_text(errors='replace').count(asked) == n0 + 1, f'{device}: asked once')
    ask(sock, 'tap b')
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'))
    check(nes_rows(card).get('coreopt.NES.stubcore_start') == 'start-crash', f'{device}: B is Cancel: kept')

    check(start_fail(sock, ctl, logs, game, core), f'{device}: a second start dies the same way')
    time.sleep(3)
    st = ask(sock, 'state')
    check(st.get('screen') != head and llog_path.read_text(errors='replace').count(asked) == n0 + 1,
          f'{device}: the same picks kept: not asked again (screen "{st.get("screen")}")')

    set_nes_row(card, 'coreopt.NES.mgba_gb_model', 'Game Boy')
    check(start_fail(sock, ctl, logs, game, core), f'{device}: a third start, a pick more, dies')
    st = wait_state(sock, lambda s: s.get('screen') == head, 15)
    check(st.get('screen') == head, f'{device}: the picks changed: asked again (screen "{st.get("screen")}")')
    focus_after(sock, 'right', 'Reset')
    ask(sock, 'tap a')
    check(wait_log(llog_path, 'coreopts: Reset Core Settings with no game, 2 rows of NES (fceumm) forgotten', 5),
          f'{device}: Reset forgets both picks')
    check(not nes_rows(card), f'{device}: no pick of the NES\'s left')
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'))
    loads = said('stubcore: path=', *logs)
    died = said('dying as the game loads', *logs)
    open_game(ctl, game, core)
    end = time.time() + 15
    while time.time() < end and said('stubcore: path=', *logs) <= loads:
        time.sleep(0.05)
    time.sleep(2)
    check(said('stubcore: path=', *logs) > loads and said('dying as the game loads', *logs) == died and
          ask(sock, 'state').get('screen') not in (head,),
          f'{device}: with the defaults back, the game starts')
    ask(sock, 'tap menu')
    time.sleep(1.2)
    ask(sock, 'tap x')
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)


BORDERS = 'Use Super Game Boy Borders (Restart)'


def seed_pick(card):
    """The NES's own pick of the borders, ON, in the card's library before
    the launcher starts, as a pick made in an earlier session is"""
    lib = card / 'shared/.zyperos/library.db'
    lib.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(lib)
    with con:
        con.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
        con.execute("INSERT OR REPLACE INTO settings(key, value) VALUES('coreopt.NES.mgba_sgb_borders', 'ON')")
    con.close()


def pick_walk(sock, ctl, card, llog_path, dlog_path, device, game, core):
    """A system's own pick shows on the page over an every-system default
    (seed_pick's row): the page's words for it are said once in the log,
    whichever opening of the page drew them first"""
    page = 'Core Settings'
    ran = dlog_path.read_text(errors='replace').count('borders=ON')
    loads = dlog_path.read_text(errors='replace').count('retro_load_game')
    open_game(ctl, game, core)
    end = time.time() + 15
    while time.time() < end and dlog_path.read_text(errors='replace').count('retro_load_game') <= loads:
        time.sleep(0.05)
    time.sleep(1.5)
    check(dlog_path.read_text(errors='replace').count('borders=ON') > ran,
          f'{device}: the core runs the NES\'s own pick, the borders ON, over every system\'s OFF')
    ask(sock, 'tap menu')
    time.sleep(1.2)
    for _ in range(16):
        if ask(sock, 'state').get('focus', '') == page:
            break
        ask(sock, 'tap down')
        time.sleep(0.25)
    ask(sock, 'tap a')
    st = wait_state(sock, lambda s: s.get('screen') == page)
    check(st.get('screen') == page, f'{device}: {page} opens')
    check(wait_log(llog_path, 'fit: value: enabled', 3),
          f'{device}: the page shows the borders as the core runs them (enabled), not every system\'s '
          f'default (disabled)')
    # Back to every system's OFF on the page: the NES's row is forgotten
    for _ in range(8):
        if ask(sock, 'state').get('focus', '') == BORDERS:
            break
        ask(sock, 'tap down')
        time.sleep(0.25)
    focus_after(sock, 'left')
    check(not nes_rows(card), f'{device}: Left to every system\'s OFF forgets the NES\'s pick ({nes_rows(card)})')
    ask(sock, 'tap x')
    wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)


def display_walk(sock, ctl, card, llog_path, dlog_path, device, game, core):
    """Rows a core hides (STUBCORE_DISPLAY): Under has a row while the Probe
    is at its default, Above while it is not, and Above is over the Probe, so
    the Probe's own row moves as its value does"""
    page, reset = 'Core Settings', 'Reset Core Settings'

    def open_page():
        loads = said('stubcore: under=', dlog_path)
        open_game(ctl, game, core)
        end = time.time() + 15
        while time.time() < end and said('stubcore: under=', dlog_path) <= loads:
            time.sleep(0.05)
        time.sleep(1.5)
        ask(sock, 'tap menu')
        time.sleep(1.2)
        for _ in range(16):
            if ask(sock, 'state').get('focus', '') == page:
                break
            ask(sock, 'tap down')
            time.sleep(0.25)
        ask(sock, 'tap a')
        wait_state(sock, lambda s: s.get('screen') == page)

    def rows():
        """Down once round the page: the rows it lands on, from the cursor's"""
        seen = [ask(sock, 'state').get('focus', '')]
        for _ in range(8):
            f = focus_after(sock, 'down').get('focus', '')
            if f == seen[0]:
                break
            seen.append(f)
        return seen

    def leave():
        ask(sock, 'tap x')
        wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)

    open_page()
    got = rows()
    check(got == ['Probe', 'Under'], f'{device}: the page leaves out the option the core hides ({got})')
    focus_after(sock, 'down', 'Under')
    focus_after(sock, 'right')
    check(nes_rows(card).get('coreopt.NES.stubcore_under') == 'on', f'{device}: a pick of Under is kept')
    focus_after(sock, 'up', 'Probe')

    # From its list, two steps away: the first step already moves the rows
    ask(sock, 'tap a')
    time.sleep(0.6)
    for _ in range(2):
        ask(sock, 'tap down')
        time.sleep(0.3)
    st = focus_after(sock, 'a', 'Probe')
    picks = nes_rows(card)
    check(st.get('screen') == page and st.get('focus') == 'Probe',
          f'{device}: a pick from the Probe\'s list leaves the cursor on it, its row one lower '
          f'(on "{st.get("focus")}")')
    check(picks == {'coreopt.NES.stubcore_probe': 'probe-third', 'coreopt.NES.stubcore_under': 'on'},
          f'{device}: both steps went to the Probe, and the hidden Under keeps its pick ({picks})')
    got = rows()
    check(got == ['Probe', reset, 'Above'], f'{device}: Above has come and Under gone ({got})')

    # Above, which has just come, given a value and hidden again below
    focus_after(sock, 'up', 'Above')
    focus_after(sock, 'right')
    check(nes_rows(card).get('coreopt.NES.stubcore_above') == 'on', f'{device}: a pick of Above, just come, is kept')
    focus_after(sock, 'down', 'Probe')

    # Left and Right, there and back
    for _ in range(2):
        st = focus_after(sock, 'left')
    check(st.get('focus') == 'Probe', f'{device}: Left to the default, the cursor still on the Probe '
          f'(on "{st.get("focus")}")')
    got = rows()
    check(got == ['Probe', 'Under', reset], f'{device}: Under is back and Above gone ({got})')
    leave()
    on = said('stubcore: above=on', dlog_path)
    open_page()
    got = rows()
    check(said('stubcore: above=on', dlog_path) > on and got == ['Probe', 'Under', reset],
          f'{device}: the next start has the pick of Above, which stays hidden ({got})')
    st = focus_after(sock, 'right')
    check(st.get('focus') == 'Probe', f'{device}: Right, the same (on "{st.get("focus")}")')

    # A hidden option's pick goes to the core at the next start
    leave()
    on = said('stubcore: under=on', dlog_path)
    open_page()
    check(said('stubcore: under=on', dlog_path) > on, f'{device}: the next start has the hidden Under\'s pick')
    got = sorted(rows())
    check(got == sorted(['Above', 'Probe', reset]), f'{device}: and the page opens with Above and no Under ({got})')

    # Reset takes the hidden pick too
    for _ in range(4):
        if ask(sock, 'state').get('focus', '') == reset:
            break
        focus_after(sock, 'down')
    focus_after(sock, 'a', 'Cancel')
    focus_after(sock, 'right', 'Reset')
    ask(sock, 'tap a')
    check(wait_log(llog_path, 'coreopts: Reset Core Settings, 3 rows of NES forgotten', 5) and not nes_rows(card),
          f'{device}: {reset} forgets all three, the hidden one\'s too ({nes_rows(card)})')
    check(wait_log(llog_path, 'coreopts: stubcore_under back to off', 2),
          f'{device}: and the running core has the hidden one\'s default')
    st = wait_state(sock, lambda s: s.get('screen') == page and s.get('focus') == 'Under')
    check(st.get('focus') == 'Under', f'{device}: {reset} quiet again, the cursor on the last option, Under, '
          f'which is back (on "{st.get("focus")}")')
    leave()


def run(desk, tmp, device, display=False):
    tmp = tmp / ('display' if display else 'rows')
    card = tmp / device / 'card'
    desk.make_card(card, device, False)
    desk.card_sounds(card)
    # The demonstration card's games are names alone: bytes for the stub
    for f in (card / 'Roms/NES').glob('*.nes'):
        if f.stat().st_size == 0:
            f.write_bytes(b'NES\x1a' + bytes(range(256)) * 64)
    nes = sorted((card / 'Roms/NES').glob('*.nes'))[0]
    gb = card / 'Roms/Game Boy/ZyperOS Link Test.gb'
    gb.parent.mkdir(parents=True, exist_ok=True)
    gb.write_bytes(gb_rom())
    cores = tmp / device / 'cores'
    cores.mkdir()
    shutil.copy(STUB, cores / 'fceumm_libretro.so')
    shutil.copy(STUB, cores / 'gambatte_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL[device]
    fb, dsock = tmp / device / 'fb', Path(tempfile.gettempdir()) / f'zcx-{os.getpid()}-{device}.sock'
    sock = Path(tempfile.gettempdir()) / f'zyperos-coreoptsx-{os.getpid()}-{device}.sock'
    ctl = Path(tempfile.gettempdir()) / f'zcx-{os.getpid()}-{device}-ctl'
    ctl.mkdir(mode=0o700)
    env = desk.card_env(card, None)
    env.update(ZYPEROS_DIATOM_SOCKET=str(dsock), ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
               DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy')
    # The Pixel 2 as the USB-C cable's joiner: its Link Cable row is live
    if device == 'pixel2':
        env.update(ZYPEROS_DESK_LINK_CABLE='1')
    stub = {'STUBCORE_DISPLAY': '1'} if display else {'STUBCORE_MGBA': '1'}
    dlog_path, llog_path = tmp / device / 'diatom.log', tmp / device / 'launcher.log'
    dlog = open(dlog_path, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy', **stub), stdout=dlog,
                          stderr=subprocess.STDOUT)
    flags = tmp / device / 'flags'
    flags.mkdir()
    # The Diatom the launcher starts again after a crash declares the same
    env.update(stub)
    env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(ctl))
    env.pop('ZYPEROS_HEADLESS', None)
    if not display:
        seed_pick(card)
    llog = open(llog_path, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    try:
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        wait_state(sock, lambda s: s.get('screen'), 30)
        if display:
            display_walk(sock, ctl, card, llog_path, dlog_path, device, nes, 'fceumm')
            return
        page_x(sock, ctl, llog_path, dlog_path, device, nes, 'fceumm', 'Core Settings',
               'coreopts: X on the page, Quit')
        page_x(sock, ctl, llog_path, dlog_path, device, nes, 'fceumm', 'Player 2',
               'player 2: X on the page, Quit')
        pick_walk(sock, ctl, card, llog_path, dlog_path, device, nes, 'fceumm')
        reset_walk(sock, ctl, card, llog_path, dlog_path, device, nes, 'fceumm')
        shelf_reset_walk(sock, ctl, card, llog_path, dlog_path, device, nes, 'fceumm')
        if device == 'pixel2':
            page_x(sock, ctl, llog_path, dlog_path, device, gb, 'gambatte', 'Link Cable',
                   'link: X on the page, Quit')
        # Last: the stub dies in it, and the launcher starts Diatom again
        start_fail_walk(sock, ctl, card, llog_path, dlog_path, device, nes, 'fceumm')
    finally:
        if p.poll() is None:
            ask(sock, 'quit')
            try:
                p.wait(timeout=30)
            except subprocess.TimeoutExpired:
                p.kill()
        if dp.poll() is None:
            dp.terminate()
            try:
                dp.wait(timeout=10)
            except subprocess.TimeoutExpired:
                dp.kill()
        # The Diatoms the launcher started again after a death outlive it
        for pid in re.findall(r'resident emulator: restarted \(pid (\d+)', llog_path.read_text(errors='replace')):
            cmd = subprocess.run(['ps', '-o', 'command=', '-p', pid], capture_output=True, text=True).stdout
            if str(dsock) in cmd:
                os.kill(int(pid), signal.SIGTERM)
        llog.close()
        dlog.close()
        # Each program removes its own socket as it ends, and the Diatom just
        # told to end may do it at any moment here
        for f in (sock, dsock):
            f.unlink(missing_ok=True)
        shutil.rmtree(ctl, ignore_errors=True)


def main():
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-coreopts-x: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-coreoptsx-'))
    try:
        print('pixel2, rows the core hides:')
        run(desk, tmp, 'pixel2', display=True)
        for device in [] if '--display' in sys.argv[1:] else ids():   # every handheld in config/handhelds
            print(f'{device}:')
            run(desk, tmp, device)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'  logs kept in {tmp}')
    print('check-coreopts-x:', f'FAIL {len(fails)}' if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
