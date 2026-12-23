#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Search page (src/search_page.c, DESIGN.md 11.89) on the host launcher.

    make check-searchpage

In desk mode's dummy window, over its control socket, with freed memory
scribbled over (MallocScribble on a Mac, MALLOC_PERTURB_ on Linux), since a
rename and a delete in a game's details move the games the page is drawn
from. Every wait is for the screen it leads to (tools/deskwalk.py)."""
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
GAMES = {'SFC': ('SNES', ['Zebra Racer.sfc', 'Alpha Zone.sfc']),
         'GBA': ('Game Boy Advance', ['Zoo Story.gba', 'Metal.gba']),
         'NES': ('NES', ['Zap.nes'])}
DIATOM = '#!/bin/sh\nprintf "%s\\n" "$@" -- >> "$(dirname "$0")/diatom-args.txt"\nexit 0\n'


def card(base, settings, more=()):
    for d in ('root', 'Roms', 'userdata', 'shared', 'flags'):
        (base / d).mkdir(parents=True)
    rows = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
            if l.startswith('sys|') and l.split('|')[4] in GAMES]
    for folder, files in GAMES.values():
        (base / 'Roms' / folder).mkdir()
        for g in files:
            (base / 'Roms' / folder / g).write_bytes(b'\0' * 4096)
    for g in more:
        (base / 'Roms' / g).write_bytes(b'\0' * 4096)
    (base / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    (base / 'root/diatom').write_text(DIATOM)
    (base / 'root/diatom').chmod(0o755)
    # Zebra Racer has a resume point
    state = base / 'shared/.zyperos/SNES'
    state.mkdir(parents=True)
    (state / 'Zebra Racer.auto.state').write_bytes(b'x' * 64)
    (state / 'Zebra Racer.sfc.auto.state').write_bytes(b'x' * 64)
    env = os.environ | {'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software',
                        'ZYPEROS_HEADLESS': '1', 'ZYPEROS_ROOT': str(base / 'root'), 'ZYPEROS_CARD': str(base),
                        'ZYPEROS_ROMS': str(base / 'Roms'), 'ZYPEROS_USERDATA': str(base / 'userdata'),
                        'ZYPEROS_SHARED': str(base / 'shared'), 'ZYPEROS_WEB': str(base),
                        'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'), 'MallocScribble': '1',
                        'MallocPreScribble': '1', 'MALLOC_PERTURB_': '85'}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    subprocess.run([str(BIN), '--set', 'tour.done=1'], env=env, cwd=ROOT, check=True, capture_output=True, timeout=60)
    with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev, dev:
        for k, v in settings.items():
            dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', (k, v))
    return env


def given(base):
    """The game Diatom was started on, and whether from its resume point"""
    args = base / 'root/diatom-args.txt'
    if not args.exists():
        return None
    for run in args.read_text().split('--\n'):
        a = run.splitlines()
        if '--rom' in a:
            return Path(a[a.index('--rom') + 1]).name, a
    return None


def walk(name, settings, steps, more=()):
    """`steps(w, base, ck)` on a launcher of its own; its results"""
    res = []

    def ck(ok, what):
        res.append((bool(ok), f'{name}: {what}'))

    with tempfile.TemporaryDirectory(prefix='zy-search-') as tmp:
        base = Path(tmp) / 'card'
        env = card(base, settings, more)
        sock = Path(tmp) / 'desk.sock'
        env |= {'ZYPEROS_DESK_FORCE': '1', 'ZYPEROS_DESK_SOCK': str(sock), 'ZYPEROS_FLAG_DIR': str(base / 'flags'),
                'ZYPEROS_CTL_DIR': str(base / 'ctl')}
        env.pop('ZYPEROS_HEADLESS')
        log = Path(tmp) / 'log'
        with open(log, 'w') as f:
            proc = subprocess.Popen([str(BIN), '--device', 'pixel2'], env=env, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT)
        w = dw.Walk(sock, proc, log)
        try:
            ck(w.up('systems'), 'the launcher is up on the home')
            steps(w, base, ck)
            ck(proc.poll() is None, 'the launcher still runs')
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
        if not all(ok for ok, _ in res):
            print(w.text()[-2000:])
    return res


def brief(w):
    s = w.state()
    return [s.get(k) for k in ('screen', 'cursor', 'focus')]


def key(w):
    """The keyboard's key under the focus, ten a row: q 10, z 30"""
    return w.state().get('cursor')


def search(w, ck):
    """MENU > Search Games, z typed: from q, two rows down"""
    ck(w.step('a', 'Search Games', '', lambda: key(w) == 10), f'A on Search Games opens the keyboard ({brief(w)})')
    w.step('down', 'Search Games', '', lambda: key(w) == 20)
    w.step('down', 'Search Games', '', lambda: key(w) == 30)
    ck(w.step('a', 'Search Games', 'z'), 'z typed')
    ck(w.step('start', 'search'), f'START shows the page ({brief(w)})')


def details(w, base, ck):
    ck(w.step('menu', None, 'Search Games'), 'MENU opens on Search Games')
    search(w, ck)
    # Titles that start with z, A to Z, then the one with a word that does
    ck(w.rows() == ['Zap', 'Zebra Racer', 'Zoo Story', 'Alpha Zone'], 'the best first, A to Z')
    ck(w.to('down', 'Zebra Racer', 'search'), 'Down to Zebra Racer')
    ck(w.step('x', 'Zebra Racer'), f'X opens its details ({brief(w)})')
    ck(given(base) is None, 'and starts nothing')
    ck(w.step('b', 'search', 'Zebra Racer'), 'B comes back to the same game')
    # Rename: a q at the name's end
    w.step('x', 'Zebra Racer')
    ck(w.to('up', 'Rename', 'Zebra Racer'), 'Up to Rename')
    ck(w.step('a', None, 'Zebra Racer', lambda: key(w) == 10), 'A opens the keyboard on its name')
    w.step('a', None, 'Zebra Racerq')
    ck(w.step('start', 'Zebra Racerq'), f'the game renamed ({brief(w)})')
    ck(w.step('b', 'search', 'Zebra Racerq'), f'the page on it by its new name ({brief(w)})')
    # Delete Game: the cursor on the one that took its place
    w.step('x', 'Zebra Racerq')
    ck(w.to('up', 'Delete Game', 'Zebra Racerq'), 'Up to Delete Game')
    w.step('a', 'Delete Game', 'Cancel')
    w.step('right', 'Delete Game', 'Delete')
    ck(w.step('a', 'search', 'Zoo Story'), f'deleted, the page on the next game ({brief(w)})')
    ck(w.state().get('cursor') == 1, 'in the place it had')
    ck(w.step('b', 'Search Games', 'z'), 'B goes back to the keyboard, the query in it')
    # Nothing found: a q after the z
    w.step('a', 'Search Games', 'zq')
    ck(w.step('start', 'search', '') and w.state().get('cursor') == -1,
       f'no game found said on the page ({brief(w)})')
    ck('Try fewer letters, or one word of the name.' in w.drawn(), 'with what to try')
    ck(w.step('b', 'Search Games'), 'B, the keyboard again')


def starts(key):
    def steps(w, base, ck):
        w.step('menu', None, 'Search Games')
        search(w, ck)
        w.to('down', 'Zebra Racer', 'search')
        w.press(key)
        ck(dw.until(lambda: given(base) is not None), f'{key.upper()} starts a game')
        rom, args = given(base) or ('', [])
        ck(rom == 'Zebra Racer.sfc', f'...Zebra Racer ({rom})')
        ck(dw.until(lambda: w.at('games', 'Zebra Racer')), f'and its shelf is under it ({brief(w)})')
        steps.args = args
    return steps


def lands(w, base, ck):
    w.to('left', 'ALL', 'systems')
    w.step('a', 'games')
    w.step('menu', 'All Games')
    w.to('down', 'Search Games', 'All Games')
    search(w, ck)
    ck(w.to('down', 'Zebra Racer', 'search'), 'Down to Zebra Racer')
    ck(w.step('a', 'games', 'Zebra Racer'), f'A lands on it on All Games ({brief(w)})')
    ck(given(base) is None, 'and starts nothing')


def hidden(w, base, ck):
    """A game of a system turned off the home, from All Games' search: renamed
    past its neighbor, then deleted, and the neighbor's file still there"""
    roms = base / 'Roms/SNES'
    w.to('left', 'ALL', 'systems')
    w.step('a', 'games')
    w.step('menu', 'All Games')
    w.to('down', 'Search Games', 'All Games')
    search(w, ck)
    ck(w.to('down', 'Zebra Racer', 'search'), 'Down to Zebra Racer')
    ck(w.step('x', 'Zebra Racer'), f'X opens its details ({brief(w)})')
    w.to('up', 'Rename', 'Zebra Racer')
    w.step('a', None, 'Zebra Racer', lambda: key(w) == 10)
    w.step('a', None, 'Zebra Racerq')
    ck(w.step('start', 'Zebra Racerq'), f'renamed, its page still on it ({brief(w)})')
    ck((roms / 'Zebra Racerq.sfc').exists(), 'its file renamed')
    ck(w.to('up', 'Delete Game', 'Zebra Racerq'), 'Up to Delete Game')
    w.step('a', 'Delete Game', 'Cancel')
    w.step('right', 'Delete Game', 'Delete')
    ck(w.step('a', 'search'), f'deleted, the page again ({brief(w)})')
    left = sorted(f.name for f in roms.glob('*.sfc'))
    ck(left == ['Alpha Zone.sfc', 'Zebra Racerb.sfc'], f'its file gone and no other ({left})')


A, Y = starts('a'), starts('y')
runs = [('details', {}, details), ('A', {}, A), ('Y', {}, Y), ('All Games', {'home.all': 'on'}, lands),
        ('A hidden system', {'home.all': 'on', 'home.hidden': 'SFC'}, hidden, ['SNES/Zebra Racerb.sfc'])]
with ThreadPoolExecutor(5) as pool:
    res = [r for rs in pool.map(lambda r: walk(*r), runs) for r in rs]
# From its resume point with A, from its beginning with Y
same = getattr(A, 'args', None) == getattr(Y, 'args', None)
res.append((not same, 'A resumes the game and Y starts it from its beginning'))
bad = [what for ok, what in res if not ok]
for ok, what in res:
    print(('ok   ' if ok else 'FAIL ') + what)
print(f'{len(bad)} failed' if bad else 'the Search page: ok')
sys.exit(bool(bad))
