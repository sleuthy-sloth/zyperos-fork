#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-lockground: what the one lock is over (src/menukeys_screen.h,
DESIGN.md 11.61), on the real launcher in desk mode's dummy window on the
README's media card, as the Pixel 2, against a stand-in MP4 daemon on its own
socket (ZYPEROS_MP4_SOCKET, check-pico8-mp4's, which can say the file playing
has a picture). Hold to Unlock at 0.5 s, so each unlock is short.

- The home: MENU+L2 locks over the home's own picture, blurred, not over the
  theme's plain ground. The lock's shot, in a grid of cells round the panel,
  follows the home's shot in the same cells (their colors correlate, the
  home's smoothed as a blur would), and is not one flat color; then
  SELECT+START opens it.
- Now Playing, a song playing: MENU+L2 is MP4's own lock, over Now Playing
  drawn live. While it is locked and lit the song moves on, its tags read
  another title, and Now Playing draws that title under the panel; then
  SELECT+START opens it, and X there still locks over the same live picture.
- The song with a picture (a video, as the daemon says it): MENU+L2 locks over
  it and the screen stays lit after the panel goes, as MP4's lock keeps a
  video in sight; paused, and locked again, the screen goes dark after the
  panel and the daemon is told to decode no picture (VIDEO show=0).

Found on 1.1.1-rc.11 (the Pixel 2 and the R36S): MENU+L2 on MP4 was another
lock than MP4's, over a blank page with the video going on unseen, and on the
home over the theme's plain ground. Every wait is for an event (the log's
line, a string drawn, the daemon sent a line, the desk's state, a shot that
changed), never a time; each has a ceiling (CEILING) reached only when it
never comes. --binary runs another launcher, such as one built from an older
tree, to show this check fails there.
build-native/zyperos must be built (make native)."""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
from contextlib import closing
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
# The lock's panel on the Pixel 2's 640x480 shot: 720 x 360 units of the
# 1024 x 768 canvas, centered, with its shadow round it
PANEL = (95 - 24, 127 - 24, 545 + 24, 352 + 24)
CELL = 32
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


walk = module('deskwalk', ROOT / 'tools/deskwalk.py')
p8 = module('pico8_mp4_check', ROOT / 'tools/pico8-mp4-check.py')
ls = module('loadstate_check', ROOT / 'tools/loadstate-check.py')
CEILING = walk.CEILING


class Daemon(p8.Daemon):
    """check-pico8-mp4's stand-in mp4d, which also answers STOP, and says the
    file playing has a picture while `video` is set (META's video=)"""
    video = None

    def send(self, line):
        if line.startswith('META\t') and self.video:
            line = line.replace('\tvideo=0x0', f'\tvideo={self.video}')
        super().send(line)

    def command(self, line):
        if line.split('\t')[0] == 'STOP':
            with self.lock:
                self.got.append(line)
                self.state = 'stopped'
                self.send(f'STATE\tstate=stopped\tpath={self.file}')
            return
        super().command(line)

    def retitle(self, title, at):
        """the song moved on by itself, as playing does, and its tags read
        another title, one no screen has drawn yet"""
        with self.lock:
            self.at = at
            self.send(f'META\ttitle={title}\tartist=\talbum=\tlen={self.len:.1f}\tchapters=0\tvideo=0x0')
            self.send(f'POS\tat={self.at:.1f}\tlen={self.len:.1f}')


def cells(path):
    """The shot's mean color in CELL-square cells, by (x, y) of the cell"""
    w, h, px = ls.png_pixels(path)
    out = {}
    for cy in range(h // CELL):
        for cx in range(w // CELL):
            seen = [px[y][x] for y in range(cy * CELL, cy * CELL + CELL, 2) for x in range(cx * CELL, cx * CELL + CELL, 2)]
            out[(cx, cy)] = tuple(sum(p[c] for p in seen) / len(seen) for c in range(3))
    return out


def smooth(g):
    """Each cell the mean of the 3 x 3 round it, twice: the home as a blur
    as wide as the lock's sees it, near enough for a correlation"""
    for _ in range(2):
        g = {k: tuple(sum(v[c] for v in [g[(k[0] + i, k[1] + j)] for i in (-1, 0, 1) for j in (-1, 0, 1)
                                          if (k[0] + i, k[1] + j) in g]) /
                      len([1 for i in (-1, 0, 1) for j in (-1, 0, 1) if (k[0] + i, k[1] + j) in g])
                      for c in range(3))
             for k in g}
    return g


def round_panel(k):
    x0, y0 = k[0] * CELL, k[1] * CELL
    return not (x0 + CELL > PANEL[0] and x0 < PANEL[2] and y0 + CELL > PANEL[1] and y0 < PANEL[3])


def follows(home, locked):
    """How the locked shot follows the home's, in the cells round the panel:
    the correlation of their colors (the home's smoothed as a blur would),
    and how far apart the locked shot's cells are (none for a flat ground)"""
    a, b = smooth(cells(home)), cells(locked)
    keys = [k for k in sorted(b) if round_panel(k)]
    sxy = sxx = syy = 0.0
    for c in range(3):              # each channel about its own mean
        xs, ys = [a[k][c] for k in keys], [b[k][c] for k in keys]
        mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
        sxy += sum((x - mx) * (y - my) for x, y in zip(xs, ys))
        sxx += sum((x - mx) ** 2 for x in xs)
        syy += sum((y - my) ** 2 for y in ys)
    r = sxy / (sxx * syy) ** 0.5 if sxx > 0 and syy > 0 else 0.0
    lum = [sum(b[k]) / 3 for k in keys]
    return r, max(lum) - min(lum)


def apart(a, b, box):
    """The share of a box of two shots (fractions of the width and height)
    whose pixels differ"""
    w, h, pa = ls.png_pixels(a)
    _, _, pb = ls.png_pixels(b)
    x0, y0, x1, y1 = int(box[0] * w), int(box[1] * h), int(box[2] * w), int(box[3] * h)
    seen = [(pa[y][x], pb[y][x]) for y in range(y0, y1, 3) for x in range(x0, x1, 3)]
    return sum(1 for p, q in seen if max(abs(i - j) for i, j in zip(p, q)) > 24) / max(len(seen), 1)


def apart_round(a, b):
    """The share of the cells round the panel, the ones follows() reads, of
    two shots whose pixels differ"""
    w, h, pa = ls.png_pixels(a)
    _, _, pb = ls.png_pixels(b)
    seen = [(pa[y][x], pb[y][x]) for y in range(0, h, 3) for x in range(0, w, 3)
            if round_panel((x // CELL, y // CELL))]
    return sum(1 for p, q in seen if max(abs(i - j) for i, j in zip(p, q)) > 24) / max(len(seen), 1)


class Launcher:
    """One launcher on the media card, as the Pixel 2, with its own daemon"""

    def __init__(self, binary, desk, tmp, name):
        short = Path(tempfile.gettempdir())
        self.name, self.tmp = name, tmp
        self.msock = short / f'zylg-m-{os.getpid()}-{name}.sock'
        self.sock = short / f'zylg-d-{os.getpid()}-{name}.sock'
        self.cdir = short / f'zylg-c-{os.getpid()}-{name}'
        self.cdir.mkdir(mode=0o700, exist_ok=True)
        card = tmp / f'{name}-card'
        rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
        rs.media_card(card)
        desk.card_sounds(card)
        env = desk.card_env(card, None)
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            db.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)',
                       ('menukeys', '1;shot:l1,lock:l2,hold:500'))
        flags = tmp / f'{name}-flags'
        flags.mkdir(exist_ok=True)
        self.daemon = Daemon(str(self.msock), str(card / 'Music/none.mp3'))
        self.daemon.state = 'stopped'
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(self.cdir),
                   ZYPEROS_MP4_SOCKET=str(self.msock), ZYPEROS_EQ_FILE=str(tmp / f'{name}-eq'))
        env.pop('ZYPEROS_HEADLESS', None)
        self.logp = tmp / f'{name}.log'
        self.out = open(self.logp, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, stdout=self.out,
                                     stderr=subprocess.STDOUT)
        self.n = 0

    def log(self):
        return self.logp.read_text(errors='replace')

    def drawn(self, text):
        return text in walk.drawn_lines(self.log())

    def ask(self, line):
        return walk.ask(self.sock, line)

    def state(self):
        return self.ask('state')

    def settled(self):
        """Nothing more to come on the home by itself: the menu music's first
        song said (its "bgm: FILE: HEAD / BODY" line, after which its pop-up
        is up if it comes), that pop-up gone, and the art workers idle (the
        desk's state: songpop false, art true)"""
        if not any(l.startswith('bgm: ') and ' / ' in l for l in self.log().splitlines()):
            return False
        s = self.state()
        return s.get('art') is True and s.get('songpop') is False

    def shot(self, tag):
        self.n += 1
        path = self.tmp / f'{self.name}-{self.n:02d}-{tag}.png'
        self.ask(f'shot {path}')
        return path

    def waited(self, ok, what):
        if walk.until(ok):
            return True
        check(False, f'{self.name}: {what}, within {CEILING} s')
        keep = [l for l in self.log().splitlines() if l.startswith(('lock:', 'mp4', 'menukeys'))]
        print('    ' + '\n    '.join(keep[-30:]))
        return False

    def key(self, k):
        self.ask(f'press {k}')
        self.ask(f'release {k}')

    def held(self, k):
        return k in self.state().get('held', [])

    def count(self, line):
        return self.log().count(line)

    def chord(self):
        """MENU held, L2 pressed and let go, MENU let go: the lock's chord;
        true once the lock says it locked"""
        n = self.count('lock: locked')
        self.ask('press menu')
        ok = self.waited(lambda: self.held('menu'), 'MENU held')
        self.ask('press l2')
        ok = ok and self.waited(lambda: self.held('l2'), 'L2 held with it')
        self.ask('release l2')
        self.ask('release menu')
        return ok and self.waited(lambda: self.count('lock: locked') > n, 'MENU+L2: locked')

    def locks(self):
        """Locked, so far: the one lock's line, or MP4's own lock's from
        before it was the one lock (a launcher from an older tree)"""
        return self.count('lock: locked') + self.count('mp4: locked')

    def unlocks(self):
        """...and opened again, the same way"""
        return self.count('lock: unlocked') + self.count('mp4: unlocked')

    def unlock(self):
        """SELECT+START held until the lock opens (Hold to Unlock 0.5 s)"""
        n = self.unlocks()
        self.ask('press select+start')
        ok = self.waited(lambda: self.unlocks() > n, 'SELECT+START held: unlocked')
        self.ask('release select+start')
        return ok

    def sent(self, line, after=0):
        return lambda: any(l == line for l in self.daemon.got[after:])

    def end(self):
        try:
            self.ask('quit')
            self.proc.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError):
            pass
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        self.daemon.close()
        if self.sock.exists():
            self.sock.unlink()
        shutil.rmtree(self.cdir, ignore_errors=True)


def to_shelf(L):
    """SELECT opens MP4 on its Library; Albums, its third row with nothing
    playing (Playlists, Artists, Albums), is the shelf, whose START word only
    it draws"""
    L.key('select')
    ok = L.waited(lambda: L.drawn('MP4 / Library'), 'SELECT: MP4\'s Library drawn')
    if ok:
        L.key('down')
        L.key('down')
        L.key('a')
        ok = L.waited(lambda: L.drawn('Grid'), 'Albums: MP4\'s shelf drawn')
    return ok


def to_now_playing(L):
    """SELECT, A on the first album, A on its first song: Now Playing,
    playing"""
    ok = to_shelf(L)
    if ok:
        L.key('a')
        ok = L.waited(lambda: L.drawn('Open Road'), 'A: the album\'s tracks drawn')
    if ok:
        L.key('a')
        ok = (L.waited(lambda: any(l.startswith('PLAY\t') for l in L.daemon.got), 'A on a song: PLAY sent') and
              L.waited(lambda: L.drawn('Pause'), 'Now Playing drawn, playing'))
    return ok


def home(binary, desk, tmp):
    print('MENU+L2 on the home:')
    L = Launcher(binary, desk, tmp, 'home')
    try:
        if not (L.waited(L.sock.exists, 'the launcher up') and L.waited(lambda: L.drawn('Open games'), 'the home drawn')):
            return
        # the home done changing by itself first. Its art comes from the art
        # workers (src/texload.h): its first frames have none ("No artwork",
        # dashes) and so nothing moves, two shots of them are the same, and
        # the lock then came over the art that landed in between (correlation
        # -0.07 to 0.00 on CI, shots home-02 and home-03; 2026-12-09/10). And
        # the menu music's first song comes after the home is drawn, with its
        # pop-up round the panel for a few seconds
        if not L.waited(L.settled, 'the home\'s art in and the song\'s pop-up gone'):
            return
        # the home at rest round the panel, two shots the same there: its
        # picture there then is the one the lock is over. Only there: the
        # focused system's sprite loops for as long as the home shows
        # (DESIGN.md's "Only the focused sprite animates", src/home.c's
        # frame_at), under the panel, so two shots of the whole screen are
        # the same only when they land on the same pose. On CI a shot and
        # its compare take about 3 s, and the NES's lid is in another pose
        # at nearly every shot (1.1% of the screen apart, over the 1%): 30 s
        # went by with the home never at rest (#718's CI run, 2026-12-10)
        last = [L.shot('home')]

        def rest():
            now = L.shot('home')
            same = apart_round(last[0], now) < 0.01
            last[0] = now
            return same

        L.waited(rest, 'the home at rest')
        before = last[0]
        if not L.chord():
            return
        L.waited(lambda: L.drawn('Locked') and L.state().get('lit') is True, 'the lock\'s panel drawn, lit')
        locked = L.shot('locked')
        r, spread = follows(before, locked)
        check(r > 0.8 and spread > 6,
              f'over the home\'s own picture, blurred: round the panel the lock follows the home '
              f'(correlation {r:.2f}, wanted over 0.8) and is no flat ground (cells {spread:.1f} apart, '
              f'wanted over 6) (shots: {before.name}, {locked.name})')
        check('lock: over the screen as it was, blurred' in L.log(), 'the log says so')
        check(L.unlock(), 'SELECT+START held for Hold to Unlock opens it')
    finally:
        L.end()


def now_playing(binary, desk, tmp):
    print('MENU+L2 on Now Playing, a song playing:')
    L = Launcher(binary, desk, tmp, 'song')
    try:
        if not (L.waited(L.sock.exists, 'the launcher up') and L.waited(lambda: L.drawn('Open games'), 'the home drawn')
                and to_now_playing(L)):
            return
        if not L.chord():
            return
        L.waited(lambda: L.drawn('Locked'), 'the lock\'s panel drawn')
        L.daemon.retitle('Night Drive', 42.0)
        check(L.waited(lambda: L.drawn('Night Drive'), 'the new title drawn under the lock') and
              L.count('lock: unlocked') == 0,
              'MP4\'s own lock, over Now Playing drawn live: the song moved on, its title now Night Drive, '
              'and Now Playing drew it under the panel, still locked')
        check(L.unlock(), 'SELECT+START held for Hold to Unlock opens it')
        # MP4's own keys: over the same live picture. On a song they are
        # SELECT+START (X is the song's details; it locks on a book or a video)
        n, k = L.unlocks(), L.locks()
        L.ask('press select+start')
        L.ask('release select+start')
        L.waited(lambda: L.locks() > k, 'SELECT+START: locked')
        L.daemon.retitle('Open Water', 84.0)
        check(L.waited(lambda: L.drawn('Open Water'), 'the next title drawn under the lock') and L.unlocks() == n,
              'SELECT+START on Now Playing locks over the same live picture: Open Water drawn under it, still locked')
        check(L.unlock(), 'and SELECT+START opens it')
    finally:
        L.end()


def shelf_more(binary, desk, tmp):
    """X where it was the lock itself: Details, with Lock Screen as its row"""
    print('X on a cover shelf, a song playing:')
    L = Launcher(binary, desk, tmp, 'shelf-more')
    try:
        if not (L.waited(L.sock.exists, 'the launcher up') and L.waited(lambda: L.drawn('Open games'), 'the home drawn')
                and to_now_playing(L)):
            return
        L.key('b')                 # Now Playing: the album's page
        L.key('b')                 # the shelf
        k = L.locks()
        L.key('x')
        ok = L.waited(lambda: L.drawn('Lock Screen'), 'X on the shelf: Details, with Lock Screen')
        check(ok and L.locks() == k, 'X opens Details, with Lock Screen as its row, and locks nothing by itself')
        if not ok:
            return
        L.key('a')
        check(L.waited(lambda: L.locks() > k, 'A on Lock Screen: locked'), 'Lock Screen in Details locks')
        check(L.unlock(), 'and SELECT+START opens it')
    finally:
        L.end()


def video(binary, desk, tmp):
    print('MENU+L2 on a video playing, then paused:')
    L = Launcher(binary, desk, tmp, 'video')
    L.daemon.video = '640x360'
    try:
        if not (L.waited(L.sock.exists, 'the launcher up') and L.waited(lambda: L.drawn('Open games'), 'the home drawn')):
            return
        if not to_shelf(L):
            return
        L.key('a')
        if not L.waited(lambda: L.drawn('Open Road'), 'A: the album\'s tracks drawn'):
            return
        L.key('a')
        if not L.waited(lambda: L.sent('VIDEO\tshow=1')(), 'A on it: the video player up (VIDEO show=1)'):
            return
        if not L.chord():
            return
        L.waited(lambda: L.drawn('Locked') and L.state().get('lit') is True, 'the lock\'s panel drawn, lit')
        p0 = L.shot('locked')
        got = len(L.daemon.got)
        # the panel goes after hold-lock-lit: over a video the screen stays lit
        L.waited(lambda: L.state().get('lit') is False or apart(p0, L.shot('later'), (0.3, 0.4, 0.7, 0.6)) > 0.5,
                 'the panel gone or the screen dark')
        check(L.state().get('lit') is True and L.count('lock: unlocked') == 0,
              'over the video playing the screen stays lit after the panel goes, still locked')
        check(not L.sent('VIDEO\tshow=0', got)(), 'and the daemon still shows its picture (no VIDEO show=0)')
        check(L.unlock(), 'SELECT+START held for Hold to Unlock opens it')
        L.key('a')
        if not L.waited(lambda: L.sent('PAUSE')(), 'A: PAUSE sent'):
            return
        if not L.chord():
            return
        got = len(L.daemon.got)
        check(L.waited(lambda: L.state().get('lit') is False, 'paused: the screen dark after the panel'),
              'over the video paused the screen goes dark after the panel, as over music')
        check(L.waited(L.sent('VIDEO\tshow=0', got), 'VIDEO show=0 while dark'),
              'and the daemon is told nobody sees its picture (VIDEO show=0)')
        check(L.unlock(), 'SELECT+START held for Hold to Unlock opens it')
    finally:
        L.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', default=str(BINARY), help='the launcher to walk (build-native/zyperos)')
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-lockground: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-lockground-'))
    try:
        home(binary, desk, tmp)
        now_playing(binary, desk, tmp)
        shelf_more(binary, desk, tmp)
        video(binary, desk, tmp)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-lockground: {len(fails)} failed (logs and shots in {tmp})')
        return 1
    print('ok: the lock is over the home\'s picture blurred, over MP4 drawn live, a row of Details on a cover shelf, '
          'and lit over a video playing')
    return 0


if __name__ == '__main__':
    sys.exit(main())
