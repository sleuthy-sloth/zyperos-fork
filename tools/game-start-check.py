#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game gets the same from the launcher whichever way it starts.

    make check-game-start

A game normally starts in the resident Diatom. When there was none - it had
crashed, or died as the game loaded - the launcher ran the game in a Diatom
of its own, from a second list of what a start hands over, and that list had
fallen behind the first: the player's button map, the d-pad as the stick, the
left stick, the hotkeys, the screenshots' folder, Rumble, the cheats and the
achievements were not on it, and nothing read what the game said back. Super
Mario 64 started that way and Mario stood still (GKD Pixel 2, 2026-12-23, and
the same in 1.1.2). Now a resident is started and the game goes to it as to
any other, so there is one list; this holds that.

The real host launcher, a card with a PSP, a DS, an N64 and a Game Boy game,
buttons, hotkeys and a display mode of the player's own, and a stand-in Diatom
(tools/fakediatom.py). Each game started by ZYPEROS_AUTOLAUNCH three ways:

- to a resident that is up;
- with none, and none coming up by itself;
- to one that dies as it loads the game, as a core's crash at its start does;

and every line the game is given, RUN's keys and the lines before and after
it, is the same each way. Then: a game that dies at every start is tried
twice and not again, and the shelf says it stopped; one that Diatom had a
word against another line for (a menu sound that is missing) starts; one that dies as it is
played ends at the shelf, which says so, and its next start goes on from the
state it had, while one asked to stop that dies on its way out is not spoken
of; a launcher with no Diatom to start comes back to the
shelf; and what the games' own lines were checked for before:

- the PSP game gets frameskip=late, and not screens=;
- the DS game screens=2 and frameskip=late;
- the Game Boy game no frameskip= at all;
- and every one its shelf's kinds of file (kinds=), which say what a zip's
  .bin is."""
import os
import re
import shutil
import signal
import sqlite3
import subprocess
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from pathlib import Path

import fakediatom

ROOT = Path(__file__).resolve().parents[1]
ALL = ROOT / 'build-native/game-start'
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
GAMES = {'PSP': ('PSP', 'Tekken 6 (USA).iso'),
         'NDS': ('Nintendo DS', 'Mario Kart DS (USA).nds'),
         'N64': ('Nintendo 64', 'Super Mario 64 (USA).z64'),
         'GB': ('Game Boy', 'Tetris (World).gb')}
# The player's own, none of them what ZyperOS ships
PLAYER = {'map.PSP': '1;a:b,b:a,x:y,y:x', 'map.N64': '1;a:b,b:y', 'map.NDS': '1;a:b,b:a', 'map.GB': '1;a:b,b:a,x:a~3'}
ITSELF, BEFORE = 'The game stopped by itself.', 'The game stopped before it started.'
fails = []


def check(name, ok, got=None):
    print(('  ok   ' if ok else '  FAIL ') + name + ('' if ok else f'\n         got  {got}'))
    if not ok:
        fails.append(name)


def card(tag, sock):
    """A card for `tag`'s starts alone: the four systems run at once"""
    out = ALL / tag
    if out.exists():
        shutil.rmtree(out)
    for d in ('root', 'Roms', 'userdata', 'shared/.zyperos', 'flags'):
        (out / d).mkdir(parents=True)
    rows = []
    for line in (ROOT / 'config/systems.cfg').read_text().splitlines():
        f = line.split('|')
        if line.startswith('sys|') and f[4] in GAMES:
            rows.append(line)
            folder, game = f[1], GAMES[f[4]][1]
            (out / 'Roms' / folder).mkdir(parents=True, exist_ok=True)
            (out / 'Roms' / folder / game).write_bytes(b'\0' * 4096)
        elif not line.startswith('sys|') and len(f) >= 3 and f[1] in GAMES:
            rows.append(line)        # the PSP's needs and frameskip lines, the DS's pace...
    (out / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (out / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    fakediatom.install(out / 'root')
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(out / 'root'),
                        'ZYPEROS_CARD': str(out), 'ZYPEROS_ROMS': str(out / 'Roms'),
                        'ZYPEROS_USERDATA': str(out / 'userdata'), 'ZYPEROS_SHARED': str(out / 'shared'),
                        'ZYPEROS_WEB': str(out), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'),
                        'ZYPEROS_FLAG_DIR': str(out / 'flags'), 'ZYPEROS_DIATOM_SOCKET': str(sock),
                        'ZYPEROS_DIATOM_PIDFILE': f'{sock}.pid'}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    for db in ('userdata/zyperos.db', 'shared/.zyperos/library.db'):
        with closing(sqlite3.connect(out / db)) as d, d:
            d.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
            for k, v in PLAYER.items():
                d.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', (k, v))
    return env


def ended(root):
    """No stand-in left over from the start before"""
    f = root / 'diatom-lines.txt'
    for pid in re.findall(r'^START (\d+)$', f.read_text(), re.M) if f.exists() else []:
        try:
            os.kill(int(pid), signal.SIGKILL)
        except ProcessLookupError:
            pass


def start(env, tag, up=False, dies=0, ends='', more=None):
    """ZYPEROS_AUTOLAUNCH on `tag`'s game: the lines the last Diatom was given
    for it, how many Diatoms were sent one, and the launcher's log"""
    root, sock = Path(env['ZYPEROS_ROOT']), Path(env['ZYPEROS_DIATOM_SOCKET'])
    ended(root)
    for f in (root / 'diatom-lines.txt', root / 'diatom-args.txt', root / 'diatom-dies', root / 'diatom-ends', sock):
        f.unlink(missing_ok=True)
    if dies:
        (root / 'diatom-dies').write_text(str(dies))
    if ends:
        (root / 'diatom-ends').write_text(ends)
    p = None
    if up:
        p = subprocess.Popen([str(root / 'diatom'), '--socket', str(sock)])
        while not sock.exists():
            time.sleep(0.02)
    r = subprocess.run([str(BIN)], env=env | {'ZYPEROS_AUTOLAUNCH': f'{tag}\t{GAMES[tag][1]}'} | (more or {}),
                       cwd=ROOT, capture_output=True, text=True, timeout=60)
    ended(root)
    if p:
        p.wait()
    f = root / 'diatom-lines.txt'
    lines = f.read_text().splitlines() if f.exists() else []
    runs = [i for i, ln in enumerate(lines) if ln.startswith('RUN\t')]
    if not runs:
        return [], 0, r.stderr
    # From the options before RUN to SETIDLE, the last line sent with a game
    first = max((i for i in range(runs[-1]) if lines[i].startswith(('START', 'RUN\t'))), default=-1) + 1
    last = next((i for i in range(runs[-1], len(lines)) if lines[i].startswith('SETIDLE')), len(lines) - 1)
    # One that is up is told quiet and the low battery as they are read too,
    # and again with the game's own lines, as a new one is: the last counts
    given = [ln for i, ln in enumerate(lines[first:last + 1], first)
             if ln.split('\t')[0] != 'PREMAP' and ln not in lines[i + 1:runs[-1]]]
    # The loading picture's file has the launcher's own pid in its name
    return [re.sub(r'(zyperos-loading-)\d+', r'\1PID', ln) for ln in given], len(runs), r.stderr


def run_keys(lines):
    line = next((ln for ln in lines if ln.startswith('RUN\t')), '')
    return dict(kv.partition('=')[::2] for kv in line.split('\t')[1:])


def usual_state(lines):
    """The game's auto state, where Diatom is told to write it"""
    return run_keys(lines)['exit_state']


def differs(a, b):
    """The first keys or lines that are not the same, for the report"""
    ka, kb = run_keys(a), run_keys(b)
    keys = [f'{k}: {ka.get(k)!r}, {kb.get(k)!r}' for k in sorted(ka.keys() | kb.keys()) if ka.get(k) != kb.get(k)]
    other = [f'{w}: {ln!r}' for w, x, y in (('not given', a, b), ('given too', b, a))
             for ln in x if ln not in y and not ln.startswith('RUN\t')]
    return (keys + other)[:12] or f'the same lines in another order or number: {a}, {b}'


if not BIN.exists():
    print(f'check-game-start: no {BIN} (make native)')
    raise SystemExit(1)
tmp = tempfile.mkdtemp(prefix='zgs', dir='/tmp')     # a socket's path is 104 characters at most
usual = {}


def each_way(tag):
    """`tag`'s game started each way"""
    env = card(tag, Path(tmp) / f'{tag}.sock')
    usual[tag], n, log = start(env, tag, up=True)
    check(f'{tag}: the game went to the resident, once', n == 1, log[-600:])
    check(f"{tag}: with the player's buttons",
          any(ln.startswith('SETMAP\t') and 'a:b' in ln for ln in usual[tag]), usual[tag])
    got, n, log = start(env, tag)
    check(f'{tag}: with no resident, the same lines', got and got == usual[tag],
          differs(usual[tag], got) if got else log[-600:])
    got, n, log = start(env, tag, up=True, dies=1)
    check(f'{tag}: after one that died as it loaded the game, the same lines',
          n == 2 and got == usual[tag], (n, differs(usual[tag], got)) if got else log[-600:])
    if tag != 'PSP':
        return
    # A menu sound that is not there: Diatom says so before the game's RUNNING
    bad = ALL / tag / 'root/diatom-badpop'
    bad.touch()
    got, n, log = start(env, tag, up=True)
    check('a menu sound that is missing: said in the log, and the game starts, once',
          n == 1 and 'code=bad_pop' in log and got == usual[tag] and 'launch: said' not in log, (n, log[-600:]))
    bad.unlink()
    got, n, log = start(env, tag, up=True, dies=9)
    check('a game that dies at every start: tried twice, then the shelf, which says so',
          n == 2 and 'exit: back' in log and BEFORE in log and ITSELF not in log,
          (n, log[-600:]))
    # A game that dies as it is played: the shelf, once, with a word, and the
    # state it had last still there and given to the next start
    state = Path(usual_state(usual[tag]))
    state.parent.mkdir(parents=True, exist_ok=True)
    state.write_bytes(b'the last auto state')
    for ends in ('crash', 'gone'):
        got, n, log = start(env, tag, up=True, ends=ends)
        check(f'a game that dies as it is played ({ends}): the shelf, which says so',
              n == 1 and 'exit: back' in log and ITSELF in log, (n, log[-600:]))
        check('  its state is untouched', state.read_bytes() == b'the last auto state')
        got, n, log = start(env, tag)
        check('  and the next start is given it, and says nothing',
              n == 1 and run_keys(got).get('resume') == str(state) and 'launch: said' not in log,
              (n, run_keys(got).get('resume'), log[-600:]))
    got, n, log = start(env, tag, up=True, ends='quit', more={'ZYPEROS_AUTOSTOP_S': '1'})
    check('one asked to stop that dies on its way out: nothing said',
          n == 1 and 'exit: back' in log and 'reason=crash' in log and 'launch: said' not in log, (n, log[-600:]))
    (ALL / tag / 'root/diatom-leaves').touch()
    got, n, log = start(env, tag, up=True)
    check('a Diatom that is gone before it takes the game, twice: the shelf, which says so',
          n == 0 and 'exit: back' in log and "couldn't start it" in log, (n, log[-600:]))
    (ALL / tag / 'root/diatom-leaves').unlink()
    (ALL / tag / 'root/diatom').unlink()
    got, n, log = start(env, tag)
    check('no Diatom to start: the shelf, which says so',
          n == 0 and 'exit: back' in log and "couldn't start it" in log, (n, log[-600:]))


def stopped(sig, _):
    """Stopped from outside: its launchers and stand-ins end with it, at
    once, rather than after every game still to start"""
    subprocess.run(['pkill', '-KILL', '-P', str(os.getpid())])
    for tag in GAMES:
        ended(ALL / tag / 'root')
    shutil.rmtree(tmp, ignore_errors=True)
    os._exit(128 + sig)


signal.signal(signal.SIGTERM, stopped)

try:
    with ThreadPoolExecutor(len(GAMES)) as pool:
        for done in [pool.submit(each_way, tag) for tag in GAMES]:
            done.result()
    psp, nds, gb = (run_keys(usual[t]) for t in ('PSP', 'NDS', 'GB'))
    check('the PSP game: frameskip=late', psp.get('frameskip') == 'late', psp)
    check('and one screen (no screens=)', psp and 'screens' not in psp, psp)
    check('the DS game: screens=2 and frameskip=late',
          nds.get('screens') == '2' and nds.get('frameskip') == 'late', nds)
    check('the Game Boy game: no frameskip=', gb and 'frameskip' not in gb, gb)
    check('and its shelf\'s kinds of file', gb.get('kinds') == 'gb,dmg,zip', gb)
finally:
    for tag in GAMES:
        ended(ALL / tag / 'root')
    shutil.rmtree(tmp)
if fails:
    print(f'check-game-start: {len(fails)} FAILED')
    raise SystemExit(1)
print('check-game-start: ok')
