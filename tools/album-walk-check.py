#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-album-walk: Album in the real launcher, by its keys (DESIGN.md 11.68).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the Pixel 2, on the README's demonstration card with six
screenshots as the hotkey names them and one file of the player's own in
Pictures/. The home starts on Album's group. Then:

  - A opens its page, on the Library, on the newest picture;
  - Right goes to the next picture, and A opens it in the viewer;
  - Right there steps to the picture after; MENU opens its sheet and B
    closes it;
  - X deletes the picture on the screen at once: its file is in
    .album/deleted under its own path, .album/deleted.txt has its line, and
    the viewer is on the picture that took its place;
  - B goes back to the Library, on that picture;
  - R1 turns to Albums, on Favorites; A on Recently Deleted (the last
    album) opens it on the deleted picture; Y there restores it: the file
    is back, and the album is empty;
  - B, then B again, and the home is back;
  - A again: L2 zooms the Library out to months, then years, where it ends,
    and R2 back in, the focus on the same picture all along;
  - A, R2 twice and the d-pad: the picture zoomed and moved, still that one;
    B is the whole of it; START is the slideshow, which goes on to the next
    in its time, and B the viewer on that one; L2 there is the page again;
  - MENU, Shortcuts: Zoom Out put on START, which then zooms, and L2 does not.

Delete reads the card no second time: the page reads it once, as it opens.

Then a second card, with fifteen photos of 12 megapixels in Pictures/, slow
to read: A opens the page, SELECT opens MP4 over it and B closes that, and
MENU opens its menu, before they are in. The pictures in sight are all read
while the menu is up, as they are with none.

And a third, with a recording the newest of its pictures and a stand-in for
MP4's daemon: A on it in the viewer plays it, by its file, A again pauses it
and A goes on; the zoom's keys do nothing to it; at its end A plays it from
the start; Right stops it as it goes to the next picture, and so does B.

And a game's two screenshots, each made its cover by Use as Cover: the cover
there was is Before all along, also once the first was made smaller.

And a PlayStation game with a cover and two screenshots: X on the shelf, Change
Cover, and each of the two made its cover; the one there was is Before all
along, and Put Back gives it again to the byte.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the screen and the focus desk's `state` says.

    python3 tools/album-walk-check.py          (make check-album-walk, after make native)
    python3 tools/album-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def png(w, h):
    """A grey picture, as the hotkey writes a file: the viewer zooms only one that reads"""
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress((b'\0' + b'\x80' * w) * h)) + chunk(b'IEND', b''))


PNG = png(256, 224)

SHOTS = ['SNES/Super Metroid (USA) 2026-11-20 09.12.40.png',
         'SNES/Super Metroid (USA) 2026-11-20 09.10.00.png',
         'PlayStation/Metal Gear Solid (USA) 2026-11-19 12.44.09.png',
         'SNES/Super Metroid (USA) 2026-11-18 21.40.05.png',
         'PlayStation/Metal Gear Solid (USA) 2026-11-17 10.00.00.png',
         'SNES/A Game Since Deleted (USA) 2026-11-16 17.20.48.png']


def under_menu(binary, desk, rs, dw, tmp):
    """Photos slow to read, and the page's menu opened before they are in"""
    from PIL import Image

    card = tmp / 'card-photos'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    (card / 'Pictures').mkdir(exist_ok=True)
    photo = tmp / 'photo.jpg'
    Image.linear_gradient('L').resize((4000, 3000)).convert('RGB').save(photo, quality=85)
    for k in range(15):
        f = card / f'Pictures/Photo {k:02d}.jpg'
        f.write_bytes(photo.read_bytes())
        os.utime(f, (1790000000 + k * 60, 1790000000 + k * 60))
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    sock = Path(tempfile.gettempdir()) / f'zyalbum-menu-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2-photos.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    read = 'album: in sight read'
    try:
        check(w.up('systems'), 'photos: the home is up, on Album')
        check(w.step('a', 'Album Library', 'Pictures/Photo 14.jpg'), 'A opens its page, on the newest photo')
        # MP4 lets go of what the workers have, and the page asks again after
        w.press('select')
        check(dw.until(lambda: not w.at('Album Library')), 'SELECT: MP4, before they are in')
        check(w.step('b', 'Album Library', 'Pictures/Photo 14.jpg'), 'B: the page again')
        if read in w.text():
            print('  note the photos were read before MENU was pressed: nothing to see under the menu')
        check(w.step('menu', 'Album'), 'MENU opens its menu')
        check(dw.until(lambda: proc.poll() is not None or read in w.text()) and read in w.text(),
              'the photos in sight are read with the menu up')
        check(w.step('b', 'Album Library', 'Pictures/Photo 14.jpg'), 'B closes the menu')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    return log


def mp4(ms, still):
    """A recording as the launcher reads one (src/vidstill.h): a length, a shape and a still"""
    def box(name, *parts):
        body = b''.join(parts)
        return struct.pack('>I', 8 + len(body)) + name + body
    cover = box(b'udta', box(b'meta', bytes(4), box(b'ilst', box(b'covr', box(b'data', struct.pack('>II', 14, 0), still)))))
    return (box(b'ftyp', b'isom', bytes(4)) + box(b'moov', box(b'mvhd', bytes(12), struct.pack('>II', 1000, ms), bytes(80)),
            box(b'trak', box(b'tkhd', bytes(76), struct.pack('>II', 299 << 16, 224 << 16))), cover))


class Daemon:
    """A stand-in mp4d (src/mp4d/mp4d.c's protocol): what it is asked, in order"""
    def __init__(self, path):
        self.got, self.file, self.conn = [], '', None
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.bind(str(path))
        self.sock.listen(2)
        threading.Thread(target=self.serve, daemon=True).start()

    def say(self, *lines):
        try:
            self.conn.sendall(''.join(l + '\n' for l in lines).encode())
        except OSError:
            pass

    def state(self, word):
        self.say(f'STATE\tstate={word}\tpath={self.file}', 'POS\tat=0.0\tlen=34.2')

    def end(self):
        self.say(f'END\tpath={self.file}')
        self.state('stopped')

    def serve(self):
        while True:
            try:
                self.conn, _ = self.sock.accept()
            except OSError:
                return
            self.say('READY\tproto=7')
            self.state('stopped')
            self.say('SINK\tdevice=default')
            for line in self.conn.makefile():
                verb, *rest = line.rstrip('\n').split('\t')
                arg = dict(x.split('=', 1) for x in rest if '=' in x)
                if verb == 'PLAY':
                    self.file = arg['path']
                if verb in ('PLAY', 'PAUSE', 'RESUME', 'STOP'):
                    self.state({'PLAY': 'playing', 'PAUSE': 'paused', 'RESUME': 'playing', 'STOP': 'stopped'}[verb])
                    self.got.append(verb if verb != 'PLAY' else 'PLAY ' + arg['path'])


def recording(binary, desk, rs, dw, tmp):
    """A recording in the viewer, played by MP4's daemon"""
    card = tmp / 'card-video'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    names = ['Screenshots/SNES/Super Metroid (USA) 2026-11-21 08.00.00.mp4'] + ['Screenshots/' + f for f in SHOTS[:2]]
    for f in names:
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(mp4(34200, PNG) if f.endswith('.mp4') else PNG)
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zyv-', dir='/tmp'))
    d = Daemon(place / 'mp4')
    log = tmp / 'pixel2-video.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1', ZYPEROS_MP4_SOCKET=str(place / 'mp4'))
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    asked = lambda want: dw.until(lambda: proc.poll() is not None or d.got == want) and d.got == want
    play = 'PLAY ' + str(card / names[0])
    try:
        check(w.up('systems'), 'a recording: the home is up, on Album')
        check(w.step('a', 'Album Library', names[0]), 'A opens its page, on the recording')
        check(w.step('a', 'Album Viewer', names[0]) and not d.got, 'A opens it in the viewer, and it waits')
        w.press('r2')
        w.press('a')
        check(asked([play]) and 'album: picture at' not in w.text(), 'A plays it, and R2 before it did nothing')
        w.press('a')
        check(asked([play, 'PAUSE']), 'A pauses it')
        w.press('a')
        check(asked([play, 'PAUSE', 'RESUME']), 'A goes on')
        d.end()
        check(dw.until(lambda: proc.poll() is not None or 'album: video ended' in w.text()) and len(d.got) == 3, 'it plays to its end, once')
        d.got.clear()
        w.press('a')
        check(asked([play]), 'A: from the start')
        check(w.step('right', 'Album Viewer', names[1]) and asked([play, 'STOP']), 'Right: the next picture, and it stops')
        check(w.step('left', 'Album Viewer', names[0]), 'Left: the recording')
        d.got.clear()
        w.press('a')
        check(asked([play]), 'A plays it')
        check(w.step('b', 'Album Library', names[0]) and asked([play, 'STOP']), 'B: the page, and it stops')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
    return log


def album_cover(binary, desk, rs, dw, tmp):
    """Album's Use as Cover on two of a game's screenshots, one after the
    other: the cover there was is Before all along"""
    card = tmp / 'card-album-cover'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    roms = card / 'Roms/PlayStation'
    game = sorted(p.stem for p in roms.iterdir() if p.is_file() and p.suffix in ('.chd', '.cue', '.pbp', '.m3u'))[0]
    names = [f'Screenshots/PlayStation/{game} {t}.png' for t in ('2026-11-20 09.12.40', '2026-11-19 12.44.09')]
    # As large as a handheld's screen: the cover is made smaller once it is in
    # its place (src/artshrink.h), and has another size from then on
    for f, wh in zip(names, ((1280, 720), (640, 480))):
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(png(*wh))
    cover, before = roms / f'.media/{game}.png', roms / f'.media/.before/{game}.png'
    cover.parent.mkdir(exist_ok=True)
    cover.write_bytes(png(200, 200))
    was = cover.read_bytes()
    size = lambda p: struct.unpack('>II', p.read_bytes()[16:24])
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zya-', dir='/tmp'))
    log = tmp / 'pixel2-album-cover.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    use = lambda: w.step('x', 'Album Sheet') and w.to('down', 'Use as Cover', 'Album Sheet') and (w.press('a') or True)
    now = lambda wh: dw.until(lambda: proc.poll() is not None or size(cover) == wh) and size(cover) == wh
    try:
        check(w.up('systems') and w.step('a', 'Album Library', names[0]) and w.step('a', 'Album Viewer', names[0]),
              'covers: the viewer, on the newest screenshot')
        check(use() and now((512, 288)), 'X, Use as Cover: it is the cover, made smaller')
        check(before.read_bytes() == was, 'and the one there was is Before')
        check(dw.until(lambda: w.at('Album Viewer')) and w.step('right', 'Album Viewer', names[1]) and use() and now((512, 384)),
              'Right, X, Use as Cover: the older one is')
        check(before.read_bytes() == was, 'and Before is the cover from before both')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
    return log


def own_cover(binary, desk, rs, dw, tmp):
    """Change Cover in a game's details: two of its screenshots tried, and the
    cover from before them put back"""
    card = tmp / 'card-cover'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    roms = card / 'Roms/PlayStation'
    game = sorted(p.stem for p in roms.iterdir() if p.is_file() and p.suffix in ('.chd', '.cue', '.pbp', '.m3u'))[0]
    shots, sizes = [(1280, 720), (640, 480)], [(512, 288), (512, 384)]     # the newest first, and each made smaller
    for (w, h), t in zip(shots, ('2026-11-20 09.12.40', '2026-11-19 12.44.09')):
        f = card / f'Screenshots/PlayStation/{game} {t}.png'
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(png(w, h))
    cover = roms / f'.media/{game}.png'
    cover.parent.mkdir(exist_ok=True)
    cover.write_bytes(png(200, 200))
    was = cover.read_bytes()
    size = lambda p: struct.unpack('>II', p.read_bytes()[16:24])
    now = lambda wh: dw.until(lambda: proc.poll() is not None or size(cover) == wh) and size(cover) == wh
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=PlayStation'], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zyc-', dir='/tmp'))
    log = tmp / 'pixel2-cover.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    page = 'Change Cover'
    before = roms / f'.media/.before/{game}.png'
    try:
        check(w.up('systems'), 'a cover: the home is up, on the PlayStation')
        check(w.step('a', 'games'), 'A opens its shelf')
        w.press('x')
        check(dw.until(lambda: proc.poll() is not None or not w.at('games')) and w.to('down', page, most=16), 'X, Details: Change Cover is in it')
        check(w.step('a', page, 'Use as Cover') and w.state().get('cursor') == 0, 'A opens the newest screenshot')
        check(w.step('a', page, 'Put Back') and w.state().get('cursor') == 1 and now(sizes[0]),
              'A: it is the cover, and A there is Put Back now')
        check(before.read_bytes() == was, 'the cover there was is Before')
        check(w.step('right', page, 'Use as Cover') and w.step('a', page, 'Put Back') and now(sizes[1]), 'Right and A: the older one is')
        check(before.read_bytes() == was, 'and Before is the cover from before both')
        check(w.step('a', page, 'Use as Cover') and cover.read_bytes() == was, 'A on the one in use: the cover there was, to the byte')
        w.press('b')
        check(dw.until(lambda: proc.poll() is not None or w.at(None, page)) and not w.at(page), 'B: the details, on the row')
        check(len(list((card / 'Screenshots/PlayStation').iterdir())) == 2, 'both screenshots where they were')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
    return log


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    ap.add_argument('--cover', action='store_true', help='the two of covers alone')
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-album-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-album-walk-'))
    if args.cover:
        print(f'logs {own_cover(binary, desk, rs, dw, tmp)}, {album_cover(binary, desk, rs, dw, tmp)}')
        return 1 if fails else 0
    card = tmp / 'card'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for f in SHOTS:
        (card / 'Screenshots' / f).parent.mkdir(parents=True, exist_ok=True)
        (card / 'Screenshots' / f).write_bytes(PNG)
    (card / 'Pictures').mkdir(exist_ok=True)
    (card / 'Pictures/World Map.png').write_bytes(PNG)
    os.utime(card / 'Pictures/World Map.png', (1700000000, 1700000000))   # 2023: the oldest of all
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)

    sock = Path(tempfile.gettempdir()) / f'zyalbum-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    shot = ['Screenshots/' + f for f in SHOTS]
    gone = card / '.album/deleted' / shot[2]
    try:
        check(w.up('systems'), 'the home is up, on Album')
        check(w.step('a', 'Album Library', shot[0]), 'A opens its page, on the newest picture')
        check(w.step('right', 'Album Library', shot[1]), 'Right: the next picture')
        check(w.step('a', 'Album Viewer', shot[1]), 'A opens it in the viewer')
        check(w.step('right', 'Album Viewer', shot[2]), 'Right there: the picture after')
        w.press('y')
        check(w.step('x', 'Album Sheet', 'Play Game'), 'Y does nothing, and X opens its Details')
        check(w.step('b', 'Album Viewer', shot[2]), 'B closes it')
        check(w.step('x', 'Album Sheet') and w.to('down', 'Delete', 'Album Sheet') and (card / shot[2]).is_file() and w.step('a', 'Album Viewer', shot[3]),
              'Delete in Details: gone at once, and the next takes its place')
        check(w.text().count('album: read the card') == 1, 'and the card is read no second time for it')
        check(gone.is_file() and not (card / shot[2]).exists(), 'its file is in .album/deleted, under its own path')
        lst = card / '.album/deleted.txt'
        check(lst.is_file() and lst.read_text().rstrip('\n').endswith('\t' + shot[2]), 'and the list has its line')
        check(w.step('b', 'Album Library', shot[3]), 'B: the Library, on that picture')
        check(w.step('r1', 'Album Albums', 'Favorites'), 'R1: Albums, on Favorites')
        ok = True
        for _ in range(12):
            if w.at('Album Albums', 'Recently Deleted'):
                break
            was = w.state().get('cursor')
            w.press('right')
            ok = dw.until(lambda: proc.poll() is not None or w.state().get('cursor') != was)
            if not ok:
                break
        check(ok and w.at('Album Albums', 'Recently Deleted'), 'Recently Deleted is the last album')
        check(w.step('a', 'Album Recently Deleted', shot[2]), 'A opens it, on the deleted picture')
        check(w.step('x', 'Album Sheet', 'Restore') and w.step('a', 'Album Recently Deleted', ''), 'X, Restore: back, and the album is empty')
        check((card / shot[2]).is_file() and not gone.exists(), 'its file is back where it was')
        check(w.text().count('album: read the card') == 1, 'and the card is read no second time for that either')
        check(w.step('b', 'Album Albums'), 'B: the albums')
        check(w.step('b', 'systems'), 'B: the home')
        said = lambda what, n: dw.until(lambda: proc.poll() is not None or w.text().count(what) >= n) and w.text().count(what) == n
        check(w.step('a', 'Album Library', shot[0]) and w.step('right', 'Album Library', shot[1]), 'A: the page again, one to the right')
        w.press('y')
        check(w.step('x', 'Album Sheet', 'Play Game') and w.step('b', 'Album Library', shot[1]), 'on the page Y does nothing, X opens Details, and B is the page again')
        check(w.step('x', 'Album Sheet') and w.to('down', 'Add to Favorites', 'Album Sheet') and w.step('a', 'Album Library', shot[1])
              and w.step('x', 'Album Sheet') and w.to('down', 'Remove from Favorites', 'Album Sheet') and w.step('x', 'Album Library', shot[1]),
              'Add to Favorites in it: the page, with the picture a favorite; X closes it too')
        w.press('l2')
        check(said('album: zoom 2', 1) and w.at('Album Library', shot[1]), 'L2: the months, on the same picture')
        w.press('l2')
        check(said('album: zoom 3', 1) and w.at('Album Library', shot[1]), 'L2: the years, on the same picture')
        w.press('l2')
        w.press('r2')
        check(said('album: zoom 2', 2) and w.text().count('album: zoom 3') == 1, 'L2 at the end does nothing, and R2 zooms in')
        w.press('r2')
        check(said('album: zoom 1', 1) and w.at('Album Library', shot[1]), 'R2: as it ships')
        check(w.step('a', 'Album Viewer', shot[1]), 'A: the viewer')
        w.press('r2')
        check(said('album: picture at 2x', 1), 'R2: the picture at twice its size')
        w.press('r2')
        w.press('right')
        check(said('album: picture at 3x', 1) and w.at('Album Viewer', shot[1]), 'R2 and Right: three times, moved, the same picture')
        w.press('b')
        check(said('album: picture at 1x', 1) and w.at('Album Viewer', shot[1]), 'B: the whole of it')
        check(w.step('start', 'Album Slideshow', shot[1]), 'START: the slideshow, from this picture')
        check(dw.until(lambda: w.at('Album Slideshow', shot[2]), 12), 'and in its time the next one is on')
        check(w.step('b', 'Album Viewer', shot[2]), 'B: the viewer, on the picture it was on')
        check(w.step('left', 'Album Viewer', shot[1]), 'Left: the one before')
        check(w.step('l2', 'Album Library', shot[1]), 'L2 there: the page')
        check(w.step('menu', 'Album', 'Play Slideshow') and w.step('a', 'Album Slideshow', shot[1]), 'Play Slideshow in the menu')
        check(w.step('b', 'Album Library', shot[1]), 'B: the page')
        check(w.step('menu', 'Album') and w.to('down', 'Shortcuts', 'Album') and w.step('a', 'Shortcuts', 'Zoom Out'), 'MENU: Shortcuts')
        w.press('a')
        check(dw.until(lambda: 'Press a button' in w.text()) and True, 'A on Zoom Out waits for a button')
        w.press('start')
        check(said('album: shortcuts START R2 L1 R1', 1), 'START is Zoom Out')
        check(w.step('b', 'Album') and w.step('b', 'Album Library', shot[1]), 'B, B: the page')
        w.press('l2')
        w.press('start')
        check(said('album: zoom 2', 3), 'START zooms out, and L2 does nothing')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    log2 = under_menu(binary, desk, rs, dw, tmp)
    log3 = recording(binary, desk, rs, dw, tmp)
    log4 = album_cover(binary, desk, rs, dw, tmp)
    log5 = own_cover(binary, desk, rs, dw, tmp)
    if fails:
        print(f'check-album-walk: {len(fails)} failed (logs {log}, {log2}, {log3}, {log4}, {log5})')
        return 1
    print('ok: Album by its keys: the Library, the viewer and its sheet, Delete into Recently Deleted, and Restore; '
          'photos read under its menu; a recording played, paused and stopped')
    return 0


if __name__ == '__main__':
    sys.exit(main())
