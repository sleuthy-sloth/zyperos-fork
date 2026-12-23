#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-immich-walk: Immich in the real launcher, by its keys (DESIGN.md
11.68).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the Pixel 2, with six screenshots on its card, and
tools/immich-fake.py for the player's server, on 127.0.0.1. Desk mode has no
network of its own: a file says there is one (ZYPEROS_DESK_IMMICH_NET), and
the search looks on this computer's loopback, at the stand-in's port. Then:

  - before anything is connected Album has two tabs, and the server is asked
    nothing;
  - MENU > Connections > Immich, Connect: the server is found by its greeting
    alone; the email and a wrong password: what went wrong, and nothing is
    changed; the right one: What to Show Here;
  - Not Now at Back Up Screenshots: connected, and nothing is sent;
  - Some Albums, one ticked, and Back Up: connected, and every screenshot goes
    up;
  - Album: the third tab has that album and no other, no All Photos and no
    Favorites; it opens, its pictures come; X and Y do nothing there; Save to
    Handheld puts a copy into Pictures/;
  - Album's menu, Immich, Photos Here, All Photos: the tab has them all;
  - a screenshot deleted on the card stays on the server;
  - with no network the pictures that were seen show, and the server is asked
    nothing;
  - Disconnect: the key is off the server, and the tab is gone;
  - on a second card, a list that changes under the viewer, its menu and the
    slideshow: shorter, then empty. No place is ever outside it.

Every wait is for an event (tools/deskwalk.py), never a time.

    python3 tools/immich-walk-check.py     (make check-immich-walk, after make native)
"""
import argparse
import importlib.machinery
import importlib.util
import os
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.dont_write_bytecode = True
fails = []
KEYS = ['1234567890', 'qwertyuiop', 'asdfghjkl-', 'zxcvbnm_.@']


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def type_words(w, dw, words):
    """Words typed on the keyboard by the d-pad and A: each move waited for"""
    def go(row, col):
        for _ in range(24):
            at = w.state().get('cursor', 0)
            r, c = divmod(at, 10)
            if (r, c) == (row, col):
                return True
            key = 'down' if r < row else 'up' if r > row else 'right' if c < col else 'left'
            w.press(key)
            if not dw.until(lambda: w.state().get('cursor') != at):
                return False
        return False
    for ch in words:
        if ch == ' ':
            ok = go(3, 4) and go(4, 2)
        else:
            row = next(i for i, k in enumerate(KEYS) if ch in k)
            ok = go(row, KEYS[row].index(ch))
        if not ok:
            return False
        w.press('a')
    return True


def under_viewer(binary, desk, rs, dw, fake, tmp):
    """The server's list changed while a photo of it is on the whole screen:
    a next page shorter than the last, then a list shorter than the place of
    the photo, then an empty one, in the viewer, under its menu and in the
    slideshow. A place outside the list stops the launcher (album_at)."""
    fake.W.photos(40)
    W = fake.W
    sam = W.users[0]['id']
    key = {'id': '11111111-1111-4111-8111-111111111111', 'name': 'x', 'user': sam,
           'permissions': ['asset.read', 'asset.view', 'asset.upload', 'album.read', 'album.create', 'albumAsset.create', 'apiKey.delete']}
    W.keys['made-for-the-check'] = key
    al = next(a for a in W.albums.values() if a['name'] == 'Lisbon 2026')
    whole = list(al['assets'])
    card, net = tmp / 'card-viewer', tmp / 'net-viewer'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    for s in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', s], env=env, check=True, stdout=subprocess.DEVNULL)
    # Connected already, on the network the desk is on: the account as the
    # launcher keeps it
    with sqlite3.connect(card / 'userdata/zyperos.db') as db:
        for k, v in (('url', f'http://127.0.0.1:{fake.PORT}'), ('key', 'made-for-the-check'), ('keyid', key['id']), ('user', sam), ('name', 'Sam'),
                     ('version', '4.0.1'), ('show', 'some'), ('albums', al['id']), ('backup', '0'), ('wifi', 'Desk')):
            db.execute('insert or replace into settings (key, value) values (?, ?)', (f'immich.{k}', v))
    sock = Path(tempfile.gettempdir()) / f'zyimmich-v-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2-viewer.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
             ZYPEROS_DESK_IMMICH_NET=str(net), ZYPEROS_DESK_IMMICH_PAGE='8')
    e.pop('ZYPEROS_HEADLESS', None)
    net.write_text('')
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    waits = lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and proc.poll() is None
    photo = lambda k: f'immich/{whole[k]}'
    seen = lambda: w.text().count('album: in sight read')

    def to_last(k, first):
        return all(w.step('right', 'Album Lisbon 2026', photo(i)) for i in range(first + 1, k + 1))
    try:
        W.hold = True
        W.fail = [{'on': 'POST /search/metadata', 'how': 'hold', 'after': 1, 'times': 1}]
        check(w.up('systems') and w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026') and w.step('a', 'Album Lisbon 2026', photo(0)), 'viewer: the album, its first page of eight')
        check(to_last(7, 0) and w.step('a', 'Album Viewer', photo(7)), 'its last photo in the viewer, the next page on its way')
        al['assets'] = whole[:11]
        W.hold = False
        check(waits(lambda: (w.press('right'), w.at('Album Viewer', photo(8)))[1]), 'the next page is shorter, and goes on from there')
        check(waits(lambda: (w.press('right'), w.at('Album Viewer', photo(10)))[1]), 'to its last')
        check(w.step('b', 'Album Lisbon 2026', photo(10)) and waits(lambda: seen() > 0), 'B: the album, its pictures seen')
        check(w.step('b', 'Album Immich') and w.step('b', 'systems'), 'the home')
        for left, how in ((3, 'viewer'), (0, 'viewer'), (3, 'menu'), (0, 'menu'), (3, 'slideshow'), (0, 'slideshow')):
            net.unlink()
            al['assets'] = whole[:11]
            ok = w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026') and w.step('a', 'Album Lisbon 2026', photo(0)) and to_last(9, 0) \
                and w.step('a', 'Album Viewer', photo(9))
            if how == 'menu':
                ok = ok and w.step('menu', 'Album Sheet')
            if how == 'slideshow':
                ok = ok and w.step('start', 'Album Slideshow')
            check(ok, f'{how}: with no network, on the tenth of those seen before')
            al['assets'] = whole[:left]
            n = len(W.asked)
            net.write_text('')
            if how == 'slideshow':
                # It looks at the list it was given; after it, the page's news
                check(waits(lambda: w.at('Album Slideshow')) and w.step('b', 'Album'), 'slideshow: it goes on, and ends on a press')
            waits(lambda: any(a['on'] == 'POST /search/metadata' for a in W.asked[n:]))
            if left:
                check(waits(lambda: w.state().get('focus') in [photo(i) for i in range(left)]) and w.at('Album Viewer'), f'{how}: the list is {left} now, and the viewer is on one of them')
                check(w.step('left', 'Album Viewer') and w.step('b', 'Album Lisbon 2026'), f'{how}: Left, B: the album')
            else:
                check(waits(lambda: w.at('Album Lisbon 2026', '')), f'{how}: the list is empty now, and so is the page')
            check(w.step('b', 'Album Immich') and w.step('b', 'systems'), f'{how}: the home')
            # What was seen is kept again for the next round
            al['assets'] = whole[:11]
            check(w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026') and w.step('a', 'Album Lisbon 2026', photo(0)) and to_last(10, 0)
                  and w.step('b', 'Album Immich') and w.step('b', 'systems'), f'{how}: all eleven again')
        check(proc.poll() is None, 'the launcher is up to the end')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    said = log.read_text(errors='replace')
    check('album: place' not in said, f'no place outside its list: {said[said.find("album: place"):][:60]}')
    return log


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--viewer', action='store_true', help='the list that changes under the viewer alone')
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-immich-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    aw = module('album_walk', ROOT / 'tools/album-walk-check.py')
    fake = module('immich_fake', ROOT / 'tools/immich-fake.py')
    srv, port = fake.start()
    fake.PORT = port
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-immich-walk-'))
    if args.viewer:
        log = under_viewer(binary, desk, rs, dw, fake, tmp)
        print(f'check-immich-walk: {len(fails)} failed (log {log})')
        return bool(fails)
    # An account of few letters, each a walk of the d-pad
    fake.W.users[0].update(email='s@x.io', password='dfgh')
    fake.W.photos(400)
    lisbon = next(a for a in fake.W.albums.values() if a['name'] == 'Lisbon 2026')

    card, net = tmp / 'card', tmp / 'net'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for k, f in enumerate(aw.SHOTS):
        (card / 'Screenshots' / f).parent.mkdir(parents=True, exist_ok=True)
        (card / 'Screenshots' / f).write_bytes(aw.png(256, 224 - k))
    env = desk.card_env(card, None)
    for s in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', s], env=env, check=True, stdout=subprocess.DEVNULL)
    sock = Path(tempfile.gettempdir()) / f'zyimmich-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
             ZYPEROS_DESK_IMMICH_NET=str(net), ZYPEROS_DESK_IMMICH_PORT=str(port))
    e.pop('ZYPEROS_HEADLESS', None)
    net.write_text('')
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    shot = ['Screenshots/' + f for f in aw.SHOTS]
    asked = lambda: [a['on'] for a in fake.W.asked]
    mine = lambda: [a for a in fake.W.assets.values() if not a.get('made')]
    ended = lambda: proc.poll() is not None
    waits = lambda ok: dw.until(lambda: ended() or ok()) and not ended()
    try:
        check(w.up('systems'), 'the home is up, on Album')
        check(w.step('a', 'Album Library', shot[0]) and w.step('r1', 'Album Albums') and w.step('r1', 'Album Library'),
              'before a connection Album has two tabs')
        check(w.step('b', 'systems') and not asked(), 'and the server was asked nothing')

        check(w.step('menu', 'Games'), 'MENU')
        for _ in range(6):
            if w.at('Connections'):
                break
            was = w.state().get('screen')
            w.press('r1')
            waits(lambda: w.state().get('screen') != was)
        check(w.at('Connections') and w.to('down', 'Immich', 'Connections'), 'Connections has Immich')
        check(w.step('a', 'Immich') and w.state().get('cursor') == 0 and not asked(), 'A opens its page, and nothing was asked yet')
        w.press('a')
        check(waits(lambda: w.at('Immich Find')) and w.at('Immich Find', f'127.0.0.1:{port}'), 'Connect finds the server')
        check(asked() == ['GET /server/ping'] and not fake.W.asked[0]['key'], f'by one greeting: {asked()}')
        check(w.step('a', 'Email') and type_words(w, dw, 's@x.io') and w.step('start', 'Password'), 'A: its keyboard, the email, then the password')
        check(type_words(w, dw, 'gg') and w.step('start', 'Immich Failed'), 'a wrong password: said on a page')
        check(not fake.W.keys and 'immich: sign-in: the email or the password' in w.text(), 'no key was made')
        check(w.step('a', 'Email') and w.step('start', 'Password'), 'A: again, the email kept')
        check(type_words(w, dw, 'dfgh') and w.step('start', 'Immich Show', 'all'), 'the right one: What to Show Here')
        check(len(fake.W.keys) == 1 and not fake.W.sessions, 'one key is made, and the session is closed')
        check(not any('/assets' in a and 'statistics' not in a for a in asked()), 'nothing is sent before the choice')
        # Left half way, by MENU, which closes every screen: the key goes
        def to_page(first=True):
            """MENU to What to Show Here, signed in"""
            ok = w.step('menu', 'Connections', 'Immich') and w.step('a', 'Immich') if first else True
            w.press('a')
            ok = ok and waits(lambda: w.at('Immich Find', f'127.0.0.1:{port}')) and w.step('a', 'Email')
            return ok and type_words(w, dw, 's@x.io') and w.step('start', 'Password') and \
                type_words(w, dw, 'dfgh') and w.step('start', 'Immich Show')
        check(w.step('menu', 'systems') and waits(lambda: not fake.W.keys), f'MENU at What to Show Here: its key is off the server: {len(fake.W.keys)}')
        check(to_page() and w.step('right', 'Immich Show', 'some') and w.step('a', 'Immich Pick', 'Lisbon 2026') and w.step('menu', 'systems')
              and waits(lambda: not fake.W.keys), f'MENU at Albums to Show: its key is off the server: {len(fake.W.keys)}')
        check(to_page() and w.step('b', 'Immich') and waits(lambda: not fake.W.keys), 'B at What to Show Here: its key is off the server')
        W = fake.W
        W.hold = True
        W.fail = [{'on': 'POST /api-keys', 'how': 'hold'}]
        w.press('a')
        # The email is there still: the page was not left
        check(waits(lambda: w.at('Immich Find', f'127.0.0.1:{port}')) and w.step('a', 'Email') and w.step('start', 'Password') and type_words(w, dw, 'dfgh')
              and w.step('start', 'Immich Signing In') and waits(lambda: asked()[-1] == 'POST /api-keys') and w.step('menu', 'systems'), 'MENU as the key is asked for')
        W.hold = False
        check(waits(lambda: asked()[-1] == 'POST /auth/logout') and not W.keys and not W.sessions, f'the one the server made is off it again: {len(W.keys)}')
        fake.W.fail = []
        # Not Now, then Disconnect: connected, with nothing of the card sent
        check(to_page() and w.step('a', 'Immich Back Up', 'back up') and w.step('menu', 'systems') and waits(lambda: not fake.W.keys),
              f'MENU at Back Up Screenshots: its key is off the server: {len(fake.W.keys)}')
        check(to_page() and w.step('a', 'Immich Back Up', 'back up') and w.step('right', 'Immich Back Up', 'not now') and w.step('a', 'Immich Connected'), 'Not Now: connected')
        check(w.step('a', 'Immich', 'Account') and w.to('down', 'Back Up Screenshots', 'Immich'), 'its settings')
        check(not mine() and not (card / '.album/backup.txt').exists() and not any(a.startswith('POST /assets') for a in asked()), 'and nothing was sent')
        check(w.to('down', 'Disconnect', 'Immich'), 'Disconnect')
        w.press('a')
        check(waits(lambda: w.at('Disconnect')) and w.press('right') and w.press('a') and waits(lambda: not fake.W.keys), 'off again')
        check(waits(lambda: w.at('Connections')) and w.step('b', 'systems'), 'B: the home')
        check(to_page(), 'signed in once more')
        check(w.step('right', 'Immich Show', 'some') and w.step('a', 'Immich Pick', 'Lisbon 2026'), 'Some Albums: the albums')
        w.press('a')
        check(w.step('start', 'Immich Back Up', 'back up') and not mine(), 'one ticked: Back Up Screenshots is asked, and nothing went yet')
        check(w.step('b', 'Immich Pick', 'Done') and w.step('a', 'Immich Back Up', 'back up'), 'B: the albums, as they were ticked')
        check(w.step('right', 'Immich Back Up', 'not now') and w.step('left', 'Immich Back Up', 'back up') and not mine(), 'Not Now beside it')
        check(w.step('a', 'Immich Connected'), 'Back Up: connected')
        check(waits(lambda: len(mine()) == 6), f'every screenshot goes up: {len(mine())}')
        zy = lambda: next((a for a in fake.W.albums.values() if a['name'] == 'ZyperOS'), {'assets': []})
        check(waits(lambda: len(zy()['assets']) == 6) and all(' \u00b7 ' in a['about'] for a in mine()), 'into the album ZyperOS, each with its game and system')
        lines = lambda: (card / '.album/backup.txt').read_text().splitlines()
        check(waits(lambda: len(lines()) == 7), 'and the card\'s list has them')
        check(w.step('a', 'Immich', 'Account'), 'A: its settings')
        check(w.step('b', 'Connections', 'Immich') and w.step('b', 'systems'), 'B, B: the home')

        check(w.step('a', 'Album Library', shot[0]) and w.step('r1', 'Album Albums') and w.step('r1', 'Album Immich', 'Lisbon 2026'), 'Album has the third tab, on the album chosen')
        w.press('right')
        w.state()
        w.state()
        check(w.at('Album Immich', 'Lisbon 2026') and w.state().get('cursor') == 0, 'there is no other: no All Photos, no Favorites')
        read = w.text().count('album: in sight read')
        first = f'immich/{lisbon["assets"][0]}'
        check(w.step('a', 'Album Lisbon 2026', first), 'A opens it, on its newest photo')
        check(waits(lambda: w.text().count('album: in sight read') > read), 'its pictures come')
        n = len(fake.W.assets)
        w.press('y')
        check(w.step('x', 'Album Sheet', 'Save to Handheld') and w.step('b', 'Album Lisbon 2026', first), 'X opens its More, with no Delete first, and B is the album again')
        check(w.step('right', 'Album Lisbon 2026', f'immich/{lisbon["assets"][1]}') and len(fake.W.assets) == n and not (card / '.album/deleted.txt').exists(), 'and nothing there has changed')
        check(w.step('a', 'Album Viewer', f'immich/{lisbon["assets"][1]}') and w.step('x', 'Album Sheet', 'Save to Handheld'), 'the viewer, and its More')
        w.press('a')
        saved = lambda: sorted(p.name for p in (card / 'Pictures').glob('Immich *.jpg'))
        check(waits(lambda: len(saved()) == 1) and saved() == ['Immich 2026-11-20 12.00.00.jpg'], f'Save to Handheld: {saved()}')
        check(waits(lambda: w.at('Album Viewer')) and w.step('menu', 'Album Sheet'), 'again')
        w.press('a')
        check(waits(lambda: len(saved()) == 2) and saved()[0].endswith('(2).jpg'), f'over nothing: {saved()}')
        check(w.step('b', 'Album Lisbon 2026') and w.step('b', 'Album Immich', 'Lisbon 2026'), 'B, B: the tab')

        check(w.step('menu', 'Album') and w.to('down', 'Immich', 'Album') and w.step('a', 'Immich', 'Account'), 'Album\'s menu has Immich')
        check(w.to('down', 'Photos Here', 'Immich') and w.step('a', 'Immich Show', 'some'), 'Photos Here: What to Show Here, on what is on')
        kept = list(fake.W.keys)
        check(w.step('a', 'Immich Pick') and w.step('b', 'Immich Show', 'some'), 'its albums, and B')
        check(w.step('left', 'Immich Show', 'all') and w.step('a', 'Immich', 'Photos Here'), 'All Photos')
        check(list(fake.W.keys) == kept, 'and the account\'s own key is as it was')
        check(w.step('b', 'Album') and w.step('b', 'Album Immich', 'All Photos'), 'the tab has All Photos')
        newest = max((a for a in fake.W.assets.values()), key=lambda a: a['at'])
        check(w.step('a', 'Album All Photos') and waits(lambda: w.state().get('focus', '').startswith('immich/')), f'A opens it: {newest["name"]}')
        top = w.state().get('focus')
        read = w.text().count('album: in sight read')
        check(waits(lambda: w.text().count('album: in sight read') > read or read > 1), 'its pictures come')
        check(w.step('b', 'Album Immich') and w.step('r1', 'Album Library'), 'B, R1: the Library')
        first = w.state().get('focus')
        check(w.step('x', 'Album Sheet') and w.to('down', 'Delete', 'Album Sheet'), 'More has Delete there')
        w.press('a')
        check(waits(lambda: (card / '.album/deleted').exists() and w.state().get('focus') != first), 'and it deletes on the card')
        check(len(mine()) == 6 and not any('DELETE /assets' in a for a in asked()), 'and never on the server')
        check(w.step('b', 'systems'), 'B: the home')

        net.unlink()
        n = len(asked())
        check(w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'All Photos') and w.step('a', 'Album All Photos', top),
              'with no network the photos that were seen show')
        check(len(asked()) == n, 'and the server is asked nothing')
        check(w.step('b', 'Album Immich'), 'B: the tab')
        net.write_text('')

        check(w.step('menu', 'Album') and w.to('down', 'Immich', 'Album') and w.step('a', 'Immich', 'Account') and w.to('up', 'Disconnect', 'Immich'), 'its settings again, Disconnect')
        w.press('a')
        check(waits(lambda: w.at('Disconnect')) and w.press('right') and w.press('a'), 'asked first')
        check(waits(lambda: not fake.W.keys), 'the key is off the server')
        check(waits(lambda: w.at('Album')) and w.step('b', 'Album Library'), 'and Album is on its Library, its two tabs')
        check(w.step('l1', 'Album Albums') and w.step('l1', 'Album Library'), 'L1: Albums, and round again')
        check(not (card / 'userdata/album/immich').exists() and len(mine()) == 6, 'its pictures are off the handheld, and every one stays in Immich')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    said = log.read_text(errors='replace')
    check('dfgh' not in said and not any(k in said for k in [*fake.W.keys]), 'the log has no password')
    bad = [(a['on'], a['bad']) for a in fake.W.asked if a.get('bad') and 'login' not in a['on']
           # held for longer than the launcher waits, on a busy computer: its session is over by then
           and (a['on'], a['bad']) != ('POST /api-keys', 'Invalid user token')]
    check(not bad, f'no request the server\'s schema does not have, nor one with a key it does not know: {bad[:5]}')
    fake.W = fake.World('4.0.1')
    log2 = under_viewer(binary, desk, rs, dw, fake, tmp)
    if fails:
        print(f'check-immich-walk: {len(fails)} failed (logs {log}, {log2})')
        return 1
    print('ok: Immich by its keys: found, signed in, backed up, looked at, and disconnected')
    return 0


if __name__ == '__main__':
    sys.exit(main())
