#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The cores Diatom maps ahead are the home's: the launcher and Diatom
together (src/premap.h, src/premap_home.c, diatom/src/core.c).

    make check-premap-home        (after make native; builds Diatom and its stub)

My decision, 2026-12-03 (option B): as lean as it can be, with no core
mapped for a system with no games. The real launcher in desk
mode's dummy window, with Diatom's desktop build as the resident, on cards
whose cores folder holds Diatom's stub core under seven cores' names, so a
mapped core is a "diatom: dlopen" line in Diatom's log:

  - a card with only NES games: Diatom maps fceumm, and nothing else;
  - NES, Game Boy and Genesis games, the Game Boy turned off the home
    (home.hidden): fceumm and genesis_plus_gx, no Game Boy core;
  - the same card with the Game Boy on, on Gambatte (MENU > Core,
    core.GB): gambatte, not mgba;
  - the NES card, then a Game Boy and a Genesis game copied on while it
    runs, the Game Boy game opened (px2-open's open, which reads the
    shelves again for a game not on one): it starts, on a core nobody
    mapped (its RUN opens it), and back on the shelf the launcher's next
    PREMAP has Diatom map genesis_plus_gx, in the same Diatom.

Skips without SDL2, a built launcher or Diatom's desktop build and stub.
"""
import importlib.machinery
import importlib.util
import os
import re
import shutil
import socket
import sqlite3
from contextlib import closing
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
CORES = ['fceumm', 'mgba', 'gambatte', 'genesis_plus_gx', 'snes9x2010', 'picodrive', 'mednafen_pce_fast']
GAME = b'NES\x1a' + bytes(range(256)) * 64
fails = []


def check(ok, what, got=None):
    print(f'  {"ok  " if ok else "FAIL"} {what}' + ('' if ok or got is None else f'\n       got {got}'))
    if not ok:
        fails.append(what)


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def ask(sock, line, timeout=30):
    """One line to a socket that answers and closes: desk's, or the ctl's
    first line"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    out = b''
    try:
        while not out.endswith(b'\n'):
            b = s.recv(65536)
            if not b:
                break
            out += b
    finally:
        s.close()
    return out.decode(errors='replace').strip()


def wait_for(fn, timeout=30):
    end = time.time() + timeout
    while time.time() < end:
        if fn():
            return True
        time.sleep(0.05)
    return False


class Run:
    """A card, its Diatom and its launcher, started; stop() ends both"""

    def __init__(self, desk, tmp, name, games, settings=(), library=()):
        self.dir = tmp / name
        card = self.card = self.dir / 'card'
        for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'Saves', 'Bios'):
            (card / d).mkdir(parents=True)
        shutil.copyfile(ROOT / 'config/systems.cfg', card / 'ZyperOS/systems.cfg')
        (card / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
        desk.card_sounds(card)
        self.cores = card / 'ZyperOS/cores'
        self.cores.mkdir()
        for c in CORES:
            shutil.copy(STUB, self.cores / f'{c}_libretro.so')
        (card / 'ZyperOS/diatom').symlink_to(DIATOM)
        self.add(games)
        env = desk.card_env(card, None)
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        # The handheld's own database, as the launcher's db_dev keeps it:
        # MENU's settings with no --set of their own (home.hidden, core.GB)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            for kv in settings:
                db.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', tuple(kv.split('=', 1)))
        # The card's own library, as db_lib keeps it: Favorites ("fav.<TAG>\t<file>")
        if library:
            with closing(sqlite3.connect(card / 'shared/.zyperos/library.db')) as db, db:
                for k, v in library:
                    db.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', (k, v))
        pid = os.getpid()
        self.dsock = Path(tempfile.gettempdir()) / f'zpm-{pid}-{name}.sock'
        self.sock = Path(tempfile.gettempdir()) / f'zpm-desk-{pid}-{name}.sock'
        ctl = Path(tempfile.gettempdir()) / f'zpm-ctl-{pid}-{name}'
        self.ctl = ctl / 'ctl.sock'
        ctl.mkdir(parents=True, exist_ok=True)
        # Diatom's frames into desk mode's file, as tools/loadstate-check.py
        # starts it: drawn by SDL's software renderer, which a runner with no
        # GPU (CI's Ubuntu) has where an accelerated one fails to open
        w, h = desk.PANEL['pixel2']
        fb = self.dir / 'fb'
        env.update(ZYPEROS_DIATOM_SOCKET=str(self.dsock), SDL_AUDIODRIVER='dummy',
                   ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb), DIATOM_SURFACE=f'{w}x{h}')
        self.env = env
        self.llog_path = self.dir / 'launcher.log'
        self.dlog = None
        self.start_diatom('diatom.log')
        flags = self.dir / 'flags'
        flags.mkdir()
        env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(self.sock),
                   ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(ctl))
        env.pop('ZYPEROS_HEADLESS', None)
        self.llog = open(self.llog_path, 'w')
        self.p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env,
                                  stdout=self.llog, stderr=subprocess.STDOUT)

    def start_diatom(self, log):
        """A Diatom on the card's socket, as launch.sh starts it: a new one
        after the last, as the launcher's restart for a language or after a
        crash is"""
        if self.dlog:
            self.dp.terminate()
            self.dp.wait(timeout=10)
            self.dlog.close()
        if self.dsock.exists():
            self.dsock.unlink()
        self.dlog_path = self.dir / log
        self.dlog = open(self.dlog_path, 'w')
        self.dp = subprocess.Popen([str(DIATOM), '--socket', str(self.dsock), '--cores', str(self.cores),
                                    '--save', str(self.card / 'Saves'), '--system', str(self.card / 'Bios')],
                                   env=dict(self.env, SDL_VIDEODRIVER='dummy'),
                                   stdout=self.dlog, stderr=subprocess.STDOUT)
        wait_for(self.dsock.exists)

    def add(self, games):
        for folder, files in games.items():
            (self.card / 'Roms' / folder).mkdir(parents=True, exist_ok=True)
            for f in files:
                (self.card / 'Roms' / folder / f).write_bytes(GAME)

    def premaps(self):
        return [l for l in self.dlog_text().splitlines() if l.startswith('diatom: premapped')]

    def dlog_text(self):
        return self.dlog_path.read_text(errors='replace')

    def llog_text(self):
        return self.llog_path.read_text(errors='replace')

    def opened(self):
        """The cores Diatom opened, in order, by name"""
        return [m.group(1) for m in re.finditer(r'^diatom: dlopen +(\S+)_libretro\.so +[0-9.]+ ms$',
                                                self.dlog_text(), re.M)]

    def wait_premaps(self, n, timeout=30):
        return wait_for(lambda: len(self.premaps()) >= n, timeout)

    def stop(self):
        if self.p.poll() is None:
            try:
                ask(self.sock, 'quit', 10)
            except OSError:
                pass
            try:
                self.p.wait(timeout=30)
            except subprocess.TimeoutExpired:
                self.p.kill()
        if self.dp.poll() is None:
            self.dp.terminate()
            try:
                self.dp.wait(timeout=10)
            except subprocess.TimeoutExpired:
                self.dp.kill()
        self.llog.close()
        self.dlog.close()
        for f in (self.sock, self.dsock, self.ctl):
            if f.exists():
                f.unlink()


def main():
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-premap-home: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-premap-'))
    three = {'NES': ['Ice Climber (USA).nes'], 'Game Boy': ['Tetris (World).gb'],
             'Genesis': ['Sonic the Hedgehog (USA).md']}
    try:
        r = Run(desk, tmp, 'nes', {'NES': ['Ice Climber (USA).nes', 'Excitebike (USA).nes']})
        try:
            check(r.wait_premaps(1), 'NES only: the launcher\'s first frame sends PREMAP',
                  r.llog_text()[-600:])
            check(r.opened() == ['fceumm'], 'NES only: Diatom maps fceumm, and none of the other six',
                  r.opened())
            check('premap: fceumm (1 core for the 1 system on the home)' in r.llog_text(),
                  'NES only: the launcher says its list', [l for l in r.llog_text().splitlines()
                                                          if l.startswith('premap:')])

            # Games of two more systems copied on while it runs; the Game Boy
            # game opened as px2-open opens it: the shelves read again, and
            # the game started on a core the premap never had
            r.add({'Game Boy': ['Tetris (World).gb'], 'Genesis': ['Sonic the Hedgehog (USA).md']})
            dpid = r.dp.pid
            wait_for(r.ctl.exists)
            said = ask(r.ctl, f'open\tpath={r.card / "Roms/Game Boy/Tetris (World).gb"}')
            check(said.startswith('ok'), 'a Game Boy game copied on opens', said)
            check(wait_for(lambda: 'retro_load_game mgba_libretro.so' in r.dlog_text()),
                  'it starts on mgba, a core nobody premapped: its RUN opens it',
                  r.dlog_text()[-600:])
            check(r.opened()[:2] == ['fceumm', 'mgba'], '...opened then, after fceumm', r.opened())
            time.sleep(0.5)
            said = ask(r.ctl, 'quit')
            check(said.startswith('ok'), 'and quits to the shelf', said)
            check(r.wait_premaps(2), 'back on the shelf, the launcher says the home\'s new list',
                  r.llog_text()[-800:])
            check(wait_for(lambda: 'genesis_plus_gx' in r.opened()),
                  'and Diatom maps the new system\'s core, genesis_plus_gx', r.opened())
            check(r.dp.poll() is None and r.dp.pid == dpid,
                  '...in the same Diatom, with no restart', r.dp.poll())
            last = r.premaps()[-1] if r.premaps() else ''
            check('premapped 1 of 3 core(s) named' in last and '(2 open already' in last,
                  '...mgba and fceumm left as they were', last)
            lists = [l for l in r.llog_text().splitlines() if l.startswith('premap: ')]
            check(lists and lists[-1].startswith('premap: mgba,'),
                  'the game just played first: its core heads the list (Recents)', lists)
            check(sorted(r.opened()) == sorted(set(r.opened())) and 'gambatte' not in r.opened(),
                  'no core opened twice, none of a system with no games', r.opened())

            # A new Diatom (the launcher's restart for a language, or after a
            # crash) has mapped nothing: the launcher tells it the list again
            # once it next talks to it, here a NES game's start
            r.start_diatom('diatom-2.log')
            said = ask(r.ctl, f'open\tpath={r.card / "Roms/NES/Ice Climber (USA).nes"}')
            check(said.startswith('ok') and
                  wait_for(lambda: 'retro_load_game fceumm_libretro.so' in r.dlog_text()),
                  'a new Diatom: a NES game starts on it', (said, r.dlog_text()[-400:]))
            time.sleep(0.5)
            ask(r.ctl, 'quit')
            check(r.wait_premaps(1), 'back on the shelf, the new Diatom is told the list',
                  r.llog_text()[-800:])
            last = r.premaps()[-1] if r.premaps() else ''
            check('premapped 2 of 3 core(s) named' in last and '(1 open already' in last and
                  sorted(r.opened()) == ['fceumm', 'genesis_plus_gx', 'mgba'],
                  '...and maps the two the game did not open', (last, r.opened()))
        finally:
            r.stop()

        r = Run(desk, tmp, 'gb-off', three, ['home.hidden=GB'])
        try:
            check(r.wait_premaps(1), 'NES, Game Boy, Genesis, the Game Boy off: PREMAP sent',
                  r.llog_text()[-600:])
            check(sorted(r.opened()) == ['fceumm', 'genesis_plus_gx'],
                  'the Game Boy turned off the home: no Game Boy core mapped', r.opened())
        finally:
            r.stop()

        # #621: a system turned off keeps its games on Favorites and
        # Recents, and their cores stay mapped
        r = Run(desk, tmp, 'gb-off-fav', three, ['home.hidden=GB'],
                [('fav.GB\tTetris (World).gb', '1')])
        try:
            check(r.wait_premaps(1), 'the Game Boy off, its Tetris a favorite: PREMAP sent',
                  r.llog_text()[-600:])
            said = [l for l in r.llog_text().splitlines() if l.startswith('premap: ')]
            check(sorted(r.opened()) == ['fceumm', 'genesis_plus_gx', 'mgba'] and
                  said and said[-1].startswith('premap: mgba,'),
                  'the favorite\'s core is mapped, first, though its system is off the home',
                  (r.opened(), said[-1:]))
        finally:
            r.stop()

        # ...on the core of its own (MENU > Core on the game), not its system's
        r = Run(desk, tmp, 'gb-off-fav-own', three,
                ['home.hidden=GB', 'core.GB.Tetris (World).gb=gambatte'],
                [('fav.GB\tTetris (World).gb', '1')])
        try:
            check(r.wait_premaps(1), 'the Game Boy off, its favorite on Gambatte: PREMAP sent',
                  r.llog_text()[-600:])
            check(sorted(r.opened()) == ['fceumm', 'gambatte', 'genesis_plus_gx'],
                  'the favorite\'s own core is mapped, gambatte, not mgba', r.opened())
        finally:
            r.stop()

        r = Run(desk, tmp, 'gb-gambatte', three, ['core.GB=gambatte'])
        try:
            check(r.wait_premaps(1), 'the Game Boy on Gambatte (MENU > Core): PREMAP sent',
                  r.llog_text()[-600:])
            check(sorted(r.opened()) == ['fceumm', 'gambatte', 'genesis_plus_gx'],
                  'the Game Boy\'s chosen core is mapped, gambatte, not mgba', r.opened())
        finally:
            r.stop()
    finally:
        if fails:
            print(f'  (logs kept in {tmp})')
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f'premap-home: {"all passed" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
