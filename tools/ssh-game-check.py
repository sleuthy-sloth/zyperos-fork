#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-ssh-game: SSH over USB on a start that goes straight into a game
(src/usblink.h's usblink_first_look).

The R36S's port is a USB host until SSH over USB keeps it for a computer
(src/usbport.h), and only the gadget's link, once bound, can tell a computer
is there. The home's loop bound it, so a handheld that came back into the
game its power-off left had no link and no SSH until that game ended.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window, with tools/usbmode-check.py's stand-in cable, usbrole and computer,
and tools/mp4resume-start.py's stand-in Diatom for the game:

  - as the R36S, Developer Mode and SSH over USB on, back into a game: the
    link is bound with the game up, a computer takes it, SSH is started for
    it, and nothing is asked over the game; the game left, the home asks
    Computer Connected once;
  - the same with the start on the home, as it always was;
  - SSH over USB off, or Developer Mode off: the port is a host all along
    and nothing is bound;
  - as the Pixel 2, whose link the start itself asks for: bound in the game.

Every wait is for an event (tools/deskwalk.py), but the second in which
nothing may be bound.

    python3 tools/ssh-game-check.py          (make check-ssh-game, after make native)
    python3 tools/ssh-game-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASKED = 'Computer Connected'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


um = module('usbmode', ROOT / 'tools/usbmode-check.py')
mr = module('mp4resume', ROOT / 'tools/mp4resume-start.py')
dw, desk = um.dw, um.desk


class Game(mr.Diatom):
    """The stand-in Diatom, whose game can end by itself"""

    def talk(self, c):
        self.conn = c
        super().talk(c)

    def end(self):
        self.conn.sendall(b'EXIT\treason=user\n')


class Run:
    """One start: `keys` the device database's settings, `game` back into the
    game a power-off left"""

    def __init__(self, binary, tmp, base, name, device, keys, game):
        self.dsock = Path(tempfile.gettempdir()) / f'zyperos-sshgame-{os.getpid()}.sock'
        if self.dsock.exists():
            self.dsock.unlink()
        card = tmp / f'base-{name}'
        shutil.copytree(base, card, symlinks=True)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            db.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)')
            for k in keys:
                db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)', (k, '1'))
        if game:
            mr.game_left_running(card)
        os.environ.update(ZYPEROS_DIATOM_SOCKET=str(self.dsock),
                          ZYPEROS_DIATOM_PIDFILE=str(tmp / f'{name}-diatom.pid'))
        self.diatom = Game(self.dsock) if game else None
        r36s = device == 'r36s'
        self.beside = None
        root = tmp / f'cable-{name}'
        if r36s:
            um.r36s_cable(root)
            self.beside = um.Beside(root)
            self.beside.start()
        self.s = um.Start(binary, tmp, card, name, 'none', 'usbdrive usbdrive-hold', device=device,
                          prep=(lambda _root: None) if r36s else um.cable)
        self.w = self.s.walk
        self.root = root

    def bound(self):
        return (self.root / 'gadget/UDC').read_text().strip() == 'fake.udc'

    def role(self):
        return (self.root / 'usb_role/sw/role').read_text().strip()

    def in_game(self):
        """The game's menu, which it comes back with, up"""
        return dw.until(lambda: self.w.at('Continue') or self.w.state().get('focus') == 'Continue')

    def stop(self):
        self.s.stop()
        if self.beside:
            self.beside.done = True
            self.beside.join()
        if self.diatom:
            self.diatom.close()
        if self.dsock.exists():
            self.dsock.unlink()


def walk(binary, tmp, base, name, label, device, keys, game, linked):
    print(f'{label}:')
    r = Run(binary, tmp, base, name, device, keys, game)
    try:
        up = r.in_game() if game else dw.until(lambda: um.shelf(r.w))
        check(up, f'the {"game" if game else "home"} is up ({r.w.state().get("screen")!r}, '
                  f'{r.w.state().get("focus")!r})')
        if not linked:
            # The launcher's looks are five a second: a second is five of them
            time.sleep(1)
            check(not r.bound() and r.role() == 'host', 'the port a host still, nothing bound')
            return
        check(dw.until(r.bound, 5), 'the link is bound')
        if device != 'r36s':
            return
        check(r.role() == 'device', 'the port kept for a computer')
        r.beside.computer = r.beside.network = True
        check(dw.until(lambda: r.s.said(r'devmode: SSH (on|did not start)'), 5),
              'a computer takes the link: SSH is started for it')
        if not game:
            check(dw.until(lambda: r.w.at(ASKED), 5), f'{ASKED} asks, as at every plug')
            return
        check(not r.w.at(ASKED) and r.w.state().get('focus') == 'Continue', 'nothing asked over the game')
        r.w.press('a')
        check(dw.until(lambda: any(l.startswith('RESUME') for l in r.diatom.lines), 5), 'Continue: the game goes on')
        r.diatom.end()
        check(dw.until(lambda: r.w.at(ASKED), 10), f'the game left, {ASKED} asks')
        check(r.bound(), 'and the link is bound still')
    finally:
        r.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', type=Path, default=ROOT / 'build-native/zyperos')
    binary = ap.parse_args().binary.resolve()
    if not binary.is_file():
        print('check-ssh-game: build-native/zyperos missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-sshgame-'))
    on = ('devmode', 'devmode.usb')
    try:
        cards = {}
        for device in ('r36s', 'pixel2'):
            cards[device] = tmp / f'card-of-{device}'
            desk.make_card(cards[device], device, False)
            mr.game_on(cards[device])
        for a in (('game', 'the R36S, SSH over USB on, back into a game', 'r36s', on, True, True),
                  ('home', 'the R36S, SSH over USB on, on the home', 'r36s', on, False, True),
                  ('usb-off', 'the R36S, Developer Mode on, SSH over USB off, back into a game', 'r36s',
                   ('devmode',), True, False),
                  ('dev-off', 'the R36S, Developer Mode off, back into a game', 'r36s', (), True, False),
                  ('pixel2', 'the Pixel 2, Developer Mode on, back into a game', 'pixel2', on, True, True)):
            walk(binary, tmp, cards[a[2]], *a)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-ssh-game: {len(fails)} FAILED (the cards and logs kept in {tmp})')
        return 1
    print('check-ssh-game: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
