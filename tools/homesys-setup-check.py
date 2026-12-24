#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""ZyperOS Installer's Systems step reaches the home (src/homesys.h,
homesys_setup).

    make check-homesys-setup

An erase with systems turned off puts their tags in zyperos-home.txt on the
card's boot partition (installer/src-tauri/src/home.rs), and the first start
copies it beside the device database as home-setup.txt (sd/zyperos/launch.sh,
tools/launch-start-check.sh holds that half). The real host launcher, on a
card with games on the SNES and the GBA:

- with the installer's file naming the SNES (and a system the card has no
  games for), and no setting yet: home.hidden is the file's tags, the SNES
  is not on the home (ZYPEROS_AUTOLAUNCH finds no SFC game), the GBA is,
  and the file is gone;
- the next start, with no file, keeps the setting;
- a file on a card that has a setting of its own changes nothing, and goes;
- a file with no hidden= line changes nothing, and goes;
- every system the card has games for turned off, and no group: the home
  shows them all the same at each start, not the empty home, and
  home.hidden stays (src/shelfbuild.c, show_off_systems); with a favorite,
  or a game played on Recents, that group is the home and they stay off it;
- a shot (--shot) never reads the file."""
import os
import shutil
import sqlite3
from contextlib import closing
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build-native/homesys-setup'
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
GAMES = {'SFC': ('SNES', 'Chrono Trigger (USA).sfc'), 'GBA': ('Game Boy Advance', 'Metroid Fusion (USA).gba')}
DIATOM = '#!/bin/sh\nexit 0\n'
FILE = ('# ZyperOS Installer: the systems this card\'s home leaves off, which its\n'
        '# first start puts in MENU > Display > Home Systems. Every system is on\n'
        '# the card; turn one on again there.\n'
        'hidden=SFC,N64\n')
fails = []


def card(name):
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
            folder, game = GAMES[f[4]]
            (base / 'Roms' / folder).mkdir(parents=True, exist_ok=True)
            (base / 'Roms' / folder / game).write_bytes(b'\0' * 4096)
    (base / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    (base / 'root/diatom').write_text(DIATOM)
    (base / 'root/diatom').chmod(0o755)
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(base / 'root'),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf')}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    return base, env


def run(env, *args):
    r = subprocess.run([str(BIN), *args], env=env, cwd=ROOT, capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, (args, r.stderr[-1500:])
    return r.stderr


def hidden(base):
    db = base / 'userdata/zyperos.db'
    if not db.exists():
        return None
    with closing(sqlite3.connect(db)) as dev, dev:
        row = dev.execute("SELECT value FROM settings WHERE key = 'home.hidden'").fetchone()
    return row[0] if row else None


def on_home(env, tag):
    """Whether `tag`'s game is on the home: ZYPEROS_AUTOLAUNCH finds it"""
    folder, game = GAMES[tag]
    log = run(env | {'ZYPEROS_AUTOLAUNCH': f'{tag}\t{game}'})
    return f'autolaunch: no {tag} / {game}' not in log, log


def check(ok, what):
    if not ok:
        fails.append(what)
        print('FAIL ' + what)


def forget_played(base):
    """No game played: the sessions Recents is built from gone"""
    with closing(sqlite3.connect(base / 'shared/.zyperos/library.db')) as lib, lib:
        lib.execute("DELETE FROM settings WHERE key LIKE 'sess.%'")


OUT.mkdir(parents=True, exist_ok=True)

# A first start's card: the installer's file, no setting
base, env = card('first-start')
setup = base / 'userdata/home-setup.txt'
setup.write_text(FILE)
snes, log = on_home(env, 'SFC')
check(hidden(base) == 'SFC,N64', f'home.hidden is {hidden(base)!r}, not the file\'s SFC,N64:\n{log[-600:]}')
check("home: the installer's systems, off: SFC,N64" in log, 'the log does not say the installer\'s systems')
check(not snes, 'the SNES the installer turned off is still on the home')
check(not setup.exists(), 'home-setup.txt is still there after the start that read it')
gba, log = on_home(env, 'GBA')
check(gba, 'the GBA, left on, is not on the home:\n' + log[-600:])
check(hidden(base) == 'SFC,N64' and 'installer' not in log, 'the next start, with no file, changed the setting')

# A file on a card with a setting of its own: the card's stays
base, env = card('own-setting')
db = base / 'userdata/zyperos.db'
run(env, '--shot', str(OUT / 'own-setting-first.png'), '--screen', 'systems')
with closing(sqlite3.connect(db)) as dev, dev:
    dev.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)')
    dev.execute("INSERT OR REPLACE INTO settings(key, value) VALUES ('home.hidden', 'GBA')")
setup = base / 'userdata/home-setup.txt'
setup.write_text(FILE)
snes, log = on_home(env, 'SFC')
check(hidden(base) == 'GBA', f'a card with its own setting got {hidden(base)!r} from the file')
check(snes, 'the SNES left the home on a card whose own setting has it on')
check("the installer's systems not used, the card has its own (off: GBA)" in log, 'the log does not say the file was not used')
check(not setup.exists(), 'home-setup.txt not used is still there')

# A file with no hidden= line: nothing, and it goes
base, env = card('no-line')
setup = base / 'userdata/home-setup.txt'
setup.write_text('# nothing here\n')
snes, log = on_home(env, 'SFC')
check(hidden(base) is None and snes, f'a file with no hidden= line changed the home ({hidden(base)!r})')
check("home: the installer's file names no system" in log and not setup.exists(), 'a file with no line was not said or not taken away')

# Every system the card has games for turned off, and no group: the home
# shows them, not the empty home, and the setting stays
ALL_OFF = FILE.replace('hidden=SFC,N64', 'hidden=SFC,GBA')
base, env = card('all-off')
setup = base / 'userdata/home-setup.txt'
setup.write_text(ALL_OFF)
snes, log = on_home(env, 'SFC')
check(hidden(base) == 'SFC,GBA', f'home.hidden is {hidden(base)!r}, not the file\'s SFC,GBA')
check(snes, 'every system off and no group: the SNES is not on the home (the empty home):\n' + log[-600:])
check('home: every system with games is off the home and no group shows one: '
      'the 2 of them on the home, home.hidden kept' in log, 'the log does not say the systems turned off are shown')

# The game just started is on Recents now: with it gone, the next start is
# the same home again (each build, not once), and the setting stays
forget_played(base)
run(env, '--shot', str(OUT / 'all-off.png'), '--screen', 'systems')
gba, log = on_home(env, 'GBA')
check(gba and hidden(base) == 'SFC,GBA', 'the next start: the GBA is not on the home, or the setting changed')
# And with that game on Recents, Recents is the home: a group with a game,
# so the systems are off it as the setting says
snes, log = on_home(env, 'SFC')
check(not snes and 'every system with games is off the home' not in log and hidden(base) == 'SFC,GBA',
      'with a game on Recents, the systems turned off are still on the home:\n' + log[-600:])

# The same with a favorite: Favorites is the home, the systems stay off it
base, env = card('all-off-favorite')
run(env, '--shot', str(OUT / 'all-off-favorite-first.png'), '--screen', 'systems')
with closing(sqlite3.connect(base / 'shared/.zyperos/library.db')) as lib, lib:
    lib.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)',
                ('fav.SFC\t' + GAMES['SFC'][1], '1'))
setup = base / 'userdata/home-setup.txt'
setup.write_text(ALL_OFF)
snes, log = on_home(env, 'SFC')
check(hidden(base) == 'SFC,GBA', f'with a favorite, home.hidden is {hidden(base)!r}, not SFC,GBA')
check(not snes and 'every system with games is off the home' not in log,
      'with Favorites on the home, the SNES turned off is on it too:\n' + log[-600:])

# A shot never reads it
base, env = card('shot')
setup = base / 'userdata/home-setup.txt'
setup.write_text(FILE)
log = run(env, '--shot', str(OUT / 'shot.png'), '--screen', 'systems')
check(setup.exists() and hidden(base) is None, 'a shot read the installer\'s file')

if fails:
    raise SystemExit(f'homesys-setup: {len(fails)} failed')
print('homesys-setup: the installer\'s systems set home.hidden once at the first start, '
      'a card\'s own setting kept, no line or a shot changes nothing, '
      'every system off and no group shows them rather than the empty home')
