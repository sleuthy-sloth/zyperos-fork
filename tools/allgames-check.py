#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""All Games (DESIGN.md 11.88) on the real host launcher.

    make check-allgames

A card with games on the SNES, the GBA (one in a folder of games) and the
Neo Geo Pocket Color, and a game of one name on two systems. Then:

- off as it ships: no All Games shelf, and nothing written for it;
- on (home.all): one shelf after the other groups with every game, the
  folder's game too, in places (its log says the bytes: 32 a game), and a
  game of one name on two systems twice;
- with the SNES turned off the home, every game still, and A on a SNES game
  on it starts it on the SNES's own core and folder (a stand-in Diatom says
  what it was given);
- Delete Game on it takes the game off the card, its system and All Games;
- in desk mode, the cursor on a SNES game of All Games, the SNES's own
  shelf sorted another way (MENU > Sort By), and back on All Games: the
  cursor is still on that game, and A starts that game, not the one the
  SNES's order now puts where it was (allgames_follow: its places follow a
  system's games as they move);
- a system turned off in Home Systems builds the shelves again, and the
  cursor stays on the second of two games of one file name, not on the other
  system's;
- Right in its List jumps a letter, and the letter is over the rows as it
  lands and gone after letter-hold and fade-out.

Shots go to build-native/allgames-shots/."""
import atexit
import os
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
from PIL import Image  # noqa: E402

OUT = ROOT / 'build-native/allgames-shots'
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
STATUS = '10:08 24h wifi=3 bt batt=82'

# The SNES's games' file times: Super Metroid the newest, Chrono Trigger the
# oldest, so Recently Added puts Super Metroid first where Name has it second,
# and Tetris Attack where Super Metroid was. The SNES has no folder of games,
# so its shelf's sort moves the very games All Games points at (a shelf with
# folders sorts a copy, src/shelfdir.h)
GAMES = {'SFC': ('SNES', [('Chrono Trigger (USA).sfc', 1000000000), ('Super Metroid (USA).sfc', 1700000000),
                          ('Tetris Attack (USA).zip', 1300000000)]),
         'GBA': ('Game Boy Advance', [('Metroid Fusion (USA).gba', 0), ('Tetris Attack (USA).zip', 0),
                                      ('RPGs/Golden Sun (USA).gba', 0)]),
         'NGPC': ('Neo Geo Pocket Color', [('Metal Slug - 2nd Mission (World) (En,Ja).ngc', 0)])}
ALL = sum(len(g) for _, g in GAMES.values())
DIATOM = '#!/bin/sh\nprintf "%s\\n" "$@" -- >> "$(dirname "$0")/diatom-args.txt"\nexit 0\n'
fails = []


def ck(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails.append(what)


def card(name, settings):
    base = OUT / name
    if base.exists():
        shutil.rmtree(base)
    for d in ('root', 'Roms', 'userdata', 'shared'):
        (base / d).mkdir(parents=True)
    rows = []
    for line in (ROOT / 'config/systems.cfg').read_text().splitlines():
        f = line.split('|')
        if line.startswith('sys|') and f[4] in GAMES:
            rows.append(line)
            folder, files = GAMES[f[4]]
            for g, when in files:
                p = base / 'Roms' / folder / g
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(b'\0' * 4096)
                if when:
                    os.utime(p, (when, when))
    (base / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    (base / 'root/diatom').write_text(DIATOM)
    (base / 'root/diatom').chmod(0o755)
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(base / 'root'),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf')}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    run(env, '--shot', str(base / 'first.png'), '--screen', 'systems', '--status', STATUS)
    with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev, dev:
        dev.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)')
        for k, v in settings.items():
            dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', (k, v))
    # The first start's tutorial is done: the walks begin on the home
    run(env, '--set', 'tour.done=1')
    return base, env


def run(env, *args):
    r = subprocess.run([str(BIN), *args], env=env, cwd=ROOT, capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, (args, r.stderr[-1500:])
    return r.stderr


def all_line(log):
    """'scan: All Games 7 games, 224 bytes in places' -> (7, 224); none -> None"""
    m = re.search(r'^scan: All Games\s+(\d+) games?, (\d+) bytes in places$', log, re.M)
    return (int(m.group(1)), int(m.group(2))) if m else None


def start(base, env, shelf, game):
    """ZYPEROS_AUTOLAUNCH on `shelf`'s `game`: what Diatom was given"""
    args = base / 'root/diatom-args.txt'
    args.unlink(missing_ok=True)
    log = run(env | {'ZYPEROS_AUTOLAUNCH': f'{shelf}\t{game}'})
    return given(base), log


def given(base):
    args = base / 'root/diatom-args.txt'
    if not args.exists():
        return None
    runs, cur = [], []
    for line in args.read_text().splitlines():
        if line == '--':
            runs.append(cur)
            cur = []
        else:
            cur.append(line)
    games = [r for r in runs if '--rom' in r]
    if len(games) != 1:
        return None
    a = games[0]
    return {a[i]: a[i + 1] for i in range(len(a) - 1) if a[i].startswith('--')}


OUT.mkdir(parents=True, exist_ok=True)
# The desk sockets lie in a short folder of their own: a socket's whole path
# has 104 characters at most on a Mac (108 on Linux), and a checkout's own
# path can be longer than that
SOCKS = Path(tempfile.mkdtemp(prefix='zyag-', dir='/tmp'))
atexit.register(shutil.rmtree, SOCKS, ignore_errors=True)
snes_core = next(l.split('|')[3] for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
                 if l.startswith('sys|') and l.split('|')[4] == 'SFC').split(',')[0]

# Off as it ships
base, env = card('off', {})
log = run(env, '--shot', str(OUT / 'off-home.png'), '--screen', 'systems', '--status', STATUS)
ck(all_line(log) is None, 'off as it ships: no All Games shelf')
with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev:
    keys = [k for (k,) in dev.execute("SELECT key FROM settings WHERE key LIKE 'home.%'")]
ck('home.all' not in keys and 'home.hidden' not in keys, 'and nothing written for it')

# On: every game, in places, after the other groups
base, env = card('on', {'home.all': 'on'})
log = run(env, '--set', 'startup_system=All Games')
log = run(env, '--shot', str(OUT / 'on-list.png'), '--screen', 'games', '--status', STATUS)
got = all_line(log)
ck(got is not None and got[0] == ALL, f'on: All Games has every game, {ALL} ({got})')
ck(got is not None and got[1] == got[0] * 32, f'in places, 32 bytes a game ({got})')
ck('drawn: Tetris Attack' in log or 'Tetris Attack' in ''.join(dw.drawn_lines(log)),
   'a game of one name on two systems is on it')

# The SNES off the home: still every game, and a SNES game starts on its core
base, env = card('snes-off', {'home.all': 'on', 'home.hidden': 'SFC'})
g, log = start(base, env, 'ALL', 'Super Metroid (USA).sfc')
got = all_line(log)
ck(got is not None and got[0] == ALL, f'with the SNES off the home, every game still ({got})')
ck(g is not None and g.get('--rom') == str(base / 'Roms/SNES/Super Metroid (USA).sfc'),
   f'A on a SNES game on All Games starts it from the SNES folder ({g and g.get("--rom")})')
ck(g is not None and g.get('--core', '').endswith(f'/cores/{snes_core}_libretro.so'),
   f'...on the SNES\'s own core ({g and g.get("--core")})')
g, log = start(base, env, 'ALL', 'Golden Sun (USA).gba')
ck(g is not None and g.get('--rom') == str(base / 'Roms/Game Boy Advance/RPGs/Golden Sun (USA).gba'),
   f'the game in a folder of games starts from its folder ({g and g.get("--rom")})')

# Delete Game on All Games: off the card, its system and All Games
base, env = card('delete', {'home.all': 'on'})
(base / 'root/.last').write_text('ALL\nMetroid Fusion (USA).gba\n\n')
run(env, '--set', 'startup_system=All Games')
log = run(env, '--shot', str(OUT / 'delete.png'), '--screen', 'games', '--delete-now', '--status', STATUS)
ck('delete: GBA Metroid Fusion (USA).gba off its shelf' in log, 'Delete Game on All Games deletes the GBA game')
ck(not (base / 'Roms/Game Boy Advance/Metroid Fusion (USA).gba').exists(), '...off the card')
got = all_line(run(env, '--shot', str(OUT / 'delete-after.png'), '--screen', 'systems', '--status', STATUS))
ck(got is not None and got[0] == ALL - 1, f'...and off All Games ({got})')


# In desk mode: the places follow the SNES's games as its shelf is sorted
def walk(base, env, name):
    sock = SOCKS / f'{name}.sock'
    sock.unlink(missing_ok=True)
    log = OUT / f'{name}.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(BIN), '--device', 'pixel2'], env=e, cwd=ROOT, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    return dw.Walk(sock, proc, log)


base, env = card('follow', {'home.all': 'on'})
run(env, '--set', 'startup_system=All Games')
(base / 'root/diatom-args.txt').unlink(missing_ok=True)
w = walk(base, env, 'follow')
try:
    ck(w.up('systems'), 'the launcher is up on the home')
    ck(w.at('systems', 'ALL'), f'on All Games ({w.state()})')
    ck(w.step('a', 'games'), 'A opens All Games')
    # Its List, A to Z: Chrono Trigger, Golden Sun, Metal Slug, Metroid
    # Fusion, Super Metroid, Tetris Attack twice
    ck(w.to('down', 'Super Metroid', 'games'), f'Down to Super Metroid ({w.state()})')
    on = w.state().get('cursor')
    ck(w.step('b', 'systems'), 'B to the home')
    ck(w.to('right', 'SFC', 'systems'), 'Right to the SNES')
    ck(w.step('a', 'games'), 'A opens the SNES')
    ck(w.step('menu', 'SNES'), f'MENU, the SNES\'s menu ({w.state()})')
    ck(w.to('down', 'Sort By', 'SNES'), 'Down to Sort By')
    for _ in range(3):              # Name -> Play Time -> Last Played -> Recently Added
        w.press('right')
        dw.until(lambda: False, 0.3)
    w.press('menu')
    ck(dw.until(lambda: w.at('games')), 'MENU closes the menu')
    ck(w.step('b', 'systems'), 'B to the home')
    ck(w.to('left', 'ALL', 'systems'), 'Left to All Games')
    ck(w.step('a', 'games'), 'A opens All Games again')
    ck(w.at('games', 'Super Metroid') and w.state().get('cursor') == on,
       f'the cursor still on Super Metroid, where it was ({w.state()})')
    # A starts it: the game, not the one the SNES's order put where it was
    w.press('a')
    ck(dw.until(lambda: given(base) is not None), 'A starts a game')
    g = given(base) or {}
    ck(g.get('--rom') == str(base / 'Roms/SNES/Super Metroid (USA).sfc'),
       f'...Super Metroid, from its place ({g.get("--rom")})')
finally:
    if w.proc.poll() is None:
        w.proc.kill()
    w.proc.wait()

# Every shelf built again under it: MENU > Display > Home Systems with a system
# turned off. Tetris Attack is one file name on two systems, and the cursor is
# on the second of them
base, env = card('again', {'home.all': 'on'})
run(env, '--set', 'startup_system=All Games')
w = walk(base, env, 'again')
try:
    ck(w.up('systems') and w.step('a', 'games'), 'All Games open')
    ck(w.step('up', 'games', 'Tetris Attack'), f'Up from the first game to the last ({w.state()})')
    ck(w.state().get('cursor') == ALL - 1, '...the second Tetris Attack')
    ck(w.step('b', 'systems') and w.step('menu'), 'MENU on the home')
    ck(w.step('r1', 'Display'), 'its Display tab')
    ck(w.to('down', 'Home Systems', 'Display', 24) and w.step('a', 'Home Systems'), f'Home Systems ({w.state()})')
    ck(w.to('down', 'Neo Geo Pocket Color', 'Home Systems', 24), f'Down to the Neo Geo Pocket Color ({w.state()})')
    w.press('a')
    ck(w.step('b', 'Display') and w.step('b', 'systems'), f'turned off, and back on the home ({w.state()})')
    with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev:
        off = dev.execute("SELECT value FROM settings WHERE key='home.hidden'").fetchone()
    ck(off is not None and 'NGPC' in off[0], f'the Neo Geo Pocket Color is off the home ({off})')
    ck(w.at('systems', 'ALL') and w.step('a', 'games'), f'still on All Games ({w.state()})')
    ck(w.state().get('cursor') == ALL - 1, f'the cursor still on the second Tetris Attack ({w.state()})')
finally:
    if w.proc.poll() is None:
        w.proc.kill()
    w.proc.wait()

# The letter as a jump lands: Right in the List. Its slab is 176 square, over
# the middle of the game's picture, (736, 424) (src/shelf_draw.c's
# jump_pop_list), so the rows stay clear; up at 400 ms, gone at 1400
SLAB = (736 - 60, 424 - 80, 736 + 60, 424 - 60)      # a band of its ground over the letter
ROWS = (64, 200, 464, 648)                           # the List's eight rows


def crop(png, box):
    with Image.open(png) as im:
        return im.convert('RGB').crop(box).tobytes()


base, env = card('letter', {'home.all': 'on'})
run(env, '--set', 'startup_system=All Games')
slab = []
for ms in (400, 1400):
    png = OUT / f'letter-{ms}.png'
    run(env, '--shot', str(png), '--screen', 'games', '--shelf-press', 'right', '--shot-at', str(ms), '--status', STATUS)
    with Image.open(png) as im:
        slab.append(im.convert('RGB').crop(SLAB).getcolors(1 << 16))
ck(len(slab[0]) == 1, f'the letter\'s slab is over the picture as the jump lands ({len(slab[0])} colors)')
ck(slab[0] != slab[1], '...and gone after')
ck(crop(OUT / 'letter-400.png', ROWS) == crop(OUT / 'letter-1400.png', ROWS),
   '...and the rows are the same with it and without: it covers no name')
# A console's shelf has it too: Down on the SNES's covers, the slab in their middle
run(env, '--set', 'startup_system=SNES')
both = []
for ms in (400, 1400):
    png = OUT / f'letter-snes-{ms}.png'
    run(env, '--shot', str(png), '--screen', 'games', '--shelf-press', 'down', '--shot-at', str(ms), '--status', STATUS)
    with Image.open(png) as im:
        w, h = im.size
        both.append(im.convert('RGB').crop((w // 2 - 60, 0, w // 2 + 60, h)))
solid = [y for y in range(both[0].height - 12)
         if len(both[0].crop((0, y, 120, y + 12)).getcolors(1 << 16) or []) == 1 and
         both[0].crop((0, y, 120, y + 12)).tobytes() != both[1].crop((0, y, 120, y + 12)).tobytes()]
ck(bool(solid), 'a console\'s shelf shows the letter of a jump too, over its covers')
run(env, '--set', 'startup_system=All Games')
w = walk(base, env, 'letter')
try:
    ck(w.up('systems') and w.step('a', 'games'), 'All Games open in desk mode')
    w.press('right')
    ck(dw.until(lambda: w.state().get('focus', '').startswith('Golden')), f'Right jumps a letter ({w.state()})')
    # Right held: one slab whose letter changes, at full strength, never one
    # coming in again at each repeat (a repeat is 90 ms, its coming in 120)
    dw.ask(w.sock, 'press right')
    held = []
    for i in range(4):
        dw.until(lambda: False, 0.45 if i == 0 else 0.07)
        png = OUT / f'letter-held-{i}.png'
        dw.ask(w.sock, f'shot {png}')
        with Image.open(png) as im:
            k = im.width / 1024         # the panel's own pixels, the canvas's units scaled
            box = (int(SLAB[0] * k) + 2, int(SLAB[1] * k) + 2, int(SLAB[2] * k) - 2, int(SLAB[3] * k) - 2)
            held.append(len(im.convert('RGB').crop(box).getcolors(1 << 16) or []))
    dw.ask(w.sock, 'release right')
    ck(held == [1, 1, 1, 1], f'held, the slab stays whole as its letter changes ({held} colors a frame)')
finally:
    if w.proc.poll() is None:
        w.proc.kill()
    w.proc.wait()

if fails:
    print(f'\nallgames: {len(fails)} failed')
    sys.exit(1)
print('\nallgames: All Games is every game, in places that follow their systems')
