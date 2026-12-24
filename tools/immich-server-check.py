#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-immich-server: the launcher's side of Immich against a stand-in for
its server (DESIGN.md 11.68, "Immich").

build-native/immichd-check is the real code (src/immichd.c, src/immichpics.c)
with the real curl; tools/immich-fake.py is the server, stricter than
Immich's own, on 127.0.0.1, its accounts made up. What is held:

  - the sign-in: the key has the seven rights and no others, the session is
    out again, and what a server says no with is told apart; one that failed
    leaves nothing on the handheld;
  - the backup: 200 files, each there once, the oldest first, in the album
    ZyperOS, with their words and their time; a second run sends none; the
    power gone at every step of it loses nothing and doubles nothing; another
    account's card is not sent until the player says so; a key taken away
    stops it and a new sign-in goes on; a file refused is left, and three in a
    row end the run; an answer cut short, a server that is slow, an album
    deleted meanwhile; and nothing at all is asked while a game runs, on a
    battery under 10%, or by a handheld that never connected;
  - the key: on no command line, in no log, in no dump, in no file but the
    settings, in none of Sync's groups, and never sent on after a redirect;
  - the photos: a page at a time, the newest first, their pictures kept, and
    only the kept ones with no network; a server that makes its larger
    ones WebP, kept as JPEG; and one whose picture has no end.

    python3 tools/immich-server-check.py [NAME...]    (make check-immich-server)
"""
import hashlib
import importlib.machinery
import importlib.util
import json
import os
import re
import sqlite3
import stat
import subprocess
import sys
import tempfile
import threading
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIN = ROOT / 'build-native/immichd-check'
SAM = ('sam@example.com', 'correct horse')
KIM = ('kim@example.com', 'battery staple')

oks, fails = 0, []


def check(ok, what):
    global oks
    if ok:
        oks += 1
    else:
        fails.append(what)
        print('  FAIL ' + what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    sys.dont_write_bytecode = True
    loader.exec_module(mod)
    return mod


class Bench:
    """One server, and handhelds of its own"""

    def __init__(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='zyperos-immich-server-'))
        self.fake = module('immich_fake', ROOT / 'tools/immich-fake.py')
        self.srv, self.port = self.fake.start()
        self.url = f'http://127.0.0.1:{self.port}'
        self.n = 0
        self.argv = self.tmp / 'argv.log'
        self.argv.write_text('')
        # curl, its command line and its config's mode noted first
        self.curl = self.tmp / 'curl'
        self.curl.write_text('#!/bin/sh\n'
                             f'echo "$# $*" >> {self.argv}\n'
                             f'ls -l "$2" >> {self.tmp}/mode.log\n'
                             'exec /usr/bin/curl "$@"\n')
        self.curl.chmod(0o755)
        self.said = ''        # everything every run printed or logged
        self.reached = self.tmp / 'reached'   # made as a request answered slowly is here

    def set(self, **k):
        urllib.request.urlopen(urllib.request.Request(f'{self.url}/_fake/set', json.dumps(k).encode(), method='POST')).read()

    def state(self):
        return json.loads(urllib.request.urlopen(f'{self.url}/_fake/state').read())

    def handheld(self, files=(), card=None):
        """A card with these files, and a handheld's own folder"""
        self.n += 1
        h = Handheld(self, self.tmp / f'h{self.n}', card)
        for path, data in files:
            p = h.card / path
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)
        return h


class Handheld:
    def __init__(self, bench, root, card):
        self.b, self.card, self.user = bench, card or root / 'card', root / 'user'
        self.cut = False
        self.card.mkdir(parents=True, exist_ok=True)
        self.user.mkdir(parents=True)

    def run(self, *words, cut=0, ok=True):
        env = dict(os.environ, IMMICH_CURL=str(self.b.curl), TZ='America/Sao_Paulo')
        env.pop('http_proxy', None)
        env['IMMICH_REACHED'] = str(self.b.reached)
        self.b.reached.unlink(missing_ok=True)
        if cut:
            env['IMMICH_CUT'] = str(cut)
        r = subprocess.run([str(BIN), str(self.card), str(self.user), *map(str, words)], env=env, capture_output=True, text=True, timeout=240)
        self.log = r.stderr
        self.b.said += r.stdout + r.stderr
        self.code = r.returncode
        if ok and r.returncode != 0:
            check(False, f'{words[:3]} ended with {r.returncode}: {r.stdout[-300:]} {r.stderr[-300:]}')
        # A run the power ended leaves what it had in memory's own folder
        for x in self.user.glob('*.xmp'):
            if ok and not self.cut:
                check(False, f'{words[:3]} left {x.name}')
        self.cut = self.cut or bool(cut)
        return r.stdout

    def join(self, who=SAM, show='all'):
        return self.run('signin', self.b.url, *who, 'connect', show, 'wait')

    def lines(self):
        p = self.card / '.album/backup.txt'
        return p.read_text().split('\n') if p.exists() else []

    def settings(self):
        with sqlite3.connect(self.user / 'zyperos.db') as d:
            return dict(d.execute("select key, value from settings where key like 'immich.%'"))


def shots(n, system='SNES', game='Super Metroid (USA)', day=1, ext='png'):
    return [(f'Screenshots/{system}/{game} 2026-{1 + day // 28:02d}-{1 + day % 28:02d} {k // 3600:02d}.{k // 60 % 60:02d}.{k % 60:02d}.{ext}',
             b'\x89PNG' + f'{system}{game}{day}{k}'.encode() * 9) for k in range(n)]


def sent(st):
    return [a for a in st['asked'] if a['on'] == 'POST /assets']


def once(b, h, n, what):
    """Every file of the card there once, in the album once, and with its line"""
    st = b.state()
    want = {hashlib.sha1(p.read_bytes()).hexdigest(): p.name for p in h.card.glob('Screenshots/*/*') if p.suffix in ('.png', '.mp4') and p.name[0] != '.'}
    got = [a['sha'] for a in st['assets']]
    album = [a for a in st['albums'] if a['name'] == 'ZyperOS']
    check(sorted(got) == sorted(want) and len(want) == n, f'{what}: {len(set(got))} of {n} files there, {len(got) - len(set(got))} twice')
    check(len(album) == 1 and sorted(album[0]['assets']) == sorted(a['id'] for a in st['assets']), f'{what}: every one in the one album, once')
    lines = [x for x in h.lines()[1:] if x]
    check(len(lines) == n and len(set(lines)) == n, f'{what}: {len(lines)} lines for {n} files')


# ---- the parts -------------------------------------------------------------


def never(b):
    """A handheld that never connected"""
    b.set(reset=True, photos=3)
    h = b.handheld(shots(3))
    out = h.run('net', 1, 'look', 'now', 'game', 0, 'wait', 'threads')
    check('threads: 0 0 0' in out and 'status: off' in out, 'never connected: no thread')
    check(b.state()['asked'] == [] and not b.argv.read_text(), 'never connected: no request, no curl')
    check(not (h.card / '.album').exists() and not (h.user / 'album').exists() and not h.settings(), 'never connected: no file, no setting')


def sign_in(b):
    b.set(reset=True, photos=30)
    h = b.handheld()
    out = h.run('signin', b.url, *SAM, 'connect', 'all')
    st = b.state()
    check('signin: done' in out and 'account: Sam, 30 photos, 3 albums' in out and 'connect: kept' in out and 'password: wiped' in out, f'signed in: {out}')
    key = st['keys'][0]
    check(sorted(key['permissions']) == sorted(['asset.read', 'asset.view', 'asset.upload', 'album.read', 'album.create', 'albumAsset.create', 'apiKey.delete']),
          f'the key\'s rights: {key["permissions"]}')
    check(key['name'] == 'ZyperOS, Pixel 2 7F2A' and st['sessions'] == 0, 'its name is the handheld\'s, and the session is out again')
    db = h.settings()
    check(db['immich.key'] == key['secret'] and db['immich.show'] == 'all', 'the key is in the handheld\'s settings')
    raw = (h.user / 'zyperos.db').read_bytes()
    check(SAM[1].encode() not in raw and SAM[0].encode() not in raw, 'the password is not, nor the email')
    check(stat.S_IMODE((h.user / 'zyperos.db').stat().st_mode) == 0o600, 'only the launcher reads them')
    check(not any(a.get('bad') for a in st['asked']), f'no request the server\'s schema does not have: {[a for a in st["asked"] if a.get("bad")]}')
    out = h.run('dump')
    check(key['secret'] not in out and 'immich.key       [hidden, 43 characters]' in out, 'a dump counts the key and never says it')
    check(out.count(': never') == 5 and 'IN A GROUP' not in out, 'in none of Sync\'s groups, its accounts\' too')
    # Not Now: the account is kept and nothing of the card goes, not at
    # once, not at a later start, and Back Up Now is not on either, till
    # Back Up Screenshots is
    b.set(reset=True)
    n = b.handheld(shots(3))
    out = n.run('net', 1, 'signin', b.url, *SAM, 'to-send', 'answer', 0, 'connect', 'all', 'wait')
    check('to-send: 3\n' in out, f'a new account: three to send, said before anything is: {out}')
    out += n.run('net', 1, 'wait')
    st = b.state()
    check('connect: kept' in out and 'status: off' in out and st['assets'] == [] and int(n.settings()['immich.backup']) == 0
          and not (n.card / '.album/backup.txt').exists(), f'Not Now: connected, and nothing sent: {out} {st["assets"]}')
    check(not any(a['on'].startswith(('POST /assets', 'POST /albums', 'PUT /albums')) for a in st['asked']), f'nor asked about: {[a["on"] for a in st["asked"]]}')
    # Signed in again with it off: it stays off, whatever is said
    out = n.run('net', 1, 'signin', b.url, *SAM, 'to-send', 'answer', 1, 'connect', 'all', 'wait')
    check('to-send: -1\n' in out, f'the account that is on: not asked again: {out}')
    check(b.state()['assets'] == [] and int(n.settings()['immich.backup']) == 0, f'signed in again: off as it was: {out}')
    out = n.run('net', 1, 'backup', 1, 'wait')
    check(len(b.state()['assets']) == 3 and 'status: done 0' in out, f'turned on: all three go: {out}')
    b.set(reset=True)
    h = b.handheld(shots(3))
    h.run('signin', b.url, *SAM, 'connect', 'all')
    # Signed in again: the key it had goes
    h.run('signin', b.url, *SAM, 'connect', 'all', 'job')
    keys = b.state()['keys']
    check(len(keys) == 1 and keys[0]['secret'] != key['secret'], f'a new sign-in takes the old key away: {len(keys)} keys')
    h.run('signin', b.url, *SAM, 'drop')
    check(len(b.state()['keys']) == 1, 'B after the sign-in takes the new key back, and leaves the old')


def left(b):
    """The player leaves, or the launcher ends, at each step of a sign-in: no key stays on the server that no handheld has"""
    for how in ('leave-at', 'quit-at'):
        for slow in ([], [{'on': 'POST /api-keys', 'how': 'slow'}]):
            k = 1
            while True:
                b.set(reset=True, fail=[dict(f) for f in slow])
                h = b.handheld()
                out = h.run(how, k, 'signin', b.url, *SAM)
                st = b.state()
                check(st['keys'] == [] and not h.settings(), f'{how} {k}{" (slow)" if slow else ""}: {len(st["keys"])} keys are left: {out.splitlines()[0]}')
                check(st['sessions'] == 0 or k < 7, f'{how} {k}: the session is out again')
                if 'no such step' in out:
                    break
                k += 1
            check(k > 12, f'{how}: a sign-in has {k - 1} steps')
    # The key was made, and its answer never came
    for how in ('cut', 'cut-after'):
        b.set(reset=True, fail=[{'on': 'POST /api-keys', 'how': how}])
        out = b.handheld().run('signin', b.url, *SAM)
        check('signin: no-answer' in out and b.state()['keys'] == [], f'an answer that never came ({how}): the key it was about is off the server')
    # Nobody there to take it back: said, and not which
    b.set(reset=True, fail=[{'on': 'DELETE /api-keys/{id}', 'how': 'drop'}])
    h = b.handheld()
    h.run('signin', b.url, *SAM, 'drop')
    key = b.state()['keys'][0]
    check('"ZyperOS, Pixel 2 7F2A" is still on the server' in h.log and key['secret'] not in h.log, f'a key that could not be taken back is said in the log, by its name: {h.log[-200:]}')
    # Signed in again and left: the account's own key stays
    b.set(reset=True)
    h = b.handheld()
    h.run('signin', b.url, *SAM, 'connect', 'all')
    own = b.state()['keys']
    h.run('leave-at', 6, 'signin', b.url, *SAM)
    h.run('signin', b.url, *SAM, 'drop')
    check(b.state()['keys'] == own and h.settings()['immich.key'] == own[0]['secret'], 'a second sign-in left: the account\'s own key is as it was')


def refusals(b):
    b.set(reset=True)
    old, now = b.handheld(), {}
    page = ThreadingHTTPServer(('127.0.0.1', 0), type('Page', (BaseHTTPRequestHandler,), {
        'do_GET': lambda s: (s.send_response(200), s.end_headers(), s.wfile.write(b'<html>A printer</html>')), 'log_message': lambda *a: None}))
    threading.Thread(target=page.serve_forever, daemon=True).start()
    closed = 'http://127.0.0.1:9'
    for what, url, who, fail, want in [
            ('a wrong password', b.url, ('sam@example.com', 'wrong'), [], 'wrong'),
            ('an email that is none', b.url, ('sam', 'correct horse'), [], 'wrong'),
            ('nobody there', closed, SAM, [], 'no-answer'),
            ('a printer', f'http://127.0.0.1:{page.server_address[1]}', SAM, [], 'not-immich'),
            ('no lock where one was typed', b.url.replace('http:', 'https:'), SAM, [], 'bad-lock'),
            ('a server that breaks at the sign-in', b.url, SAM, [{'on': 'POST /auth/login', 'how': 500}], 'refused'),
            ('one that will make no key', b.url, SAM, [{'on': 'POST /api-keys', 'how': 403}], 'refused'),
            ('an answer cut in the middle of the token', b.url, SAM, [{'on': 'POST /auth/login', 'how': 'cut'}], 'no-answer'),
            ('an answer cut in the middle of the key', b.url, SAM, [{'on': 'POST /api-keys', 'how': 'cut'}], 'no-answer'),
            ('a sign-in sent elsewhere', b.url, SAM, [{'on': 'POST /auth/login', 'how': 'redirect'}], 'refused')]:
        b.set(fail=fail)
        out = old.run('signin', url, *who, 'connect', 'all', 'threads')
        check(f'signin: {want}\n' in out and 'NOT KEPT' in out and 'password: wiped' in out, f'{what}: {want}, not [{out.splitlines()[0]}]')
        check(not old.settings(), f'{what}: nothing was changed')
    b.set(fail=[], version='1.144.1', asked=[])
    check('signin: old' in old.run('signin', b.url, *SAM), 'a server older than 2.0.0 is said to be')
    check(not any(a['on'] == 'POST /auth/login' for a in b.state()['asked']), 'and is sent no password')
    st = b.state()
    check(not any(a['on'] == 'ELSEWHERE' for a in st['asked']), 'no redirect was followed with a password')
    check(st['sessions'] == 0 or st['sessions'] == 1, 'the sessions are out again')


def backup(b, version='4.0.1', most=150):
    b.set(reset=True, version=version)
    files = shots(most) + shots(30, 'PlayStation', 'Pok\u00e9mon "Snap" & <Friends>; a, b (USA)'.replace('"', '').replace('<', '').replace('>', ''), 40) + \
        shots(19, 'SNES', 'Super Metroid (USA)', 60, 'mp4') + shots(1, 'ZyperOS', 'ZyperOS', 80)
    h = b.handheld(files + [('Pictures/Mine.png', b'x'), ('.album/deleted/Screenshots/SNES/Gone 2026-11-20 09.12.40.png', b'x'), ('Screenshots/SNES/._a.png', b'x')])
    out = h.join()
    check('status: done 0' in out, f'{version}: {len(files)} files backed up: {out.splitlines()[-1]}')
    n = len(files)
    once(b, h, n, version)
    st = b.state()
    check(not any(a.get('bad') for a in st['asked']), f'{version}: no request outside its schema: {[a for a in st["asked"] if a.get("bad")][:2]}')
    check(st['order'] == [p.rsplit('/', 1)[1] for p, _ in sorted(files, key=lambda f: f[0][-23:-4])], f'{version}: the oldest first')
    a = next(x for x in st['assets'] if x['name'].startswith('Super') and x['name'].endswith('.png'))
    check(a['about'] == 'Super Metroid \u00b7 Super Nintendo', f'{version}: its words: [{a["about"]}]')
    t = a['name'][-23:-4]
    check(a['taken'] == t.replace(' ', 'T').replace('.', ':') + '-03:00', f'{version}: the time in its name, in the handheld\'s zone: {a["taken"]}')
    check(a['at'][11:13] == f'{(int(t[11:13]) + 3) % 24:02d}', f'{version}: and in UTC: {a["at"]}')
    p = next(x for x in st['assets'] if x['name'].startswith('Pok'))
    check(p['about'] == 'Pok\u00e9mon Snap & Friends; a, b \u00b7 PlayStation' and p['name'].startswith('Pok\u00e9mon Snap & Friends; a, b (USA) '), f'{version}: a name with every mark in it: {p["name"]} {p["about"]}')
    check(sum(x['type'] == 'VIDEO' for x in st['assets']) == 19, f'{version}: recordings are videos')
    check(h.lines()[0].split()[:2] == ['immich', st['users'][0]['id']], f'{version}: the list says whose it is')
    b.set(asked=[])
    out = h.run('net', 1, 'wait', 'look', 'wait', 'now', 'wait')
    st = b.state()
    check('status: done 0' in out and not sent(st) and not any('bulk' in a['on'] for a in st['asked']), f'{version}: a second run sends none, and asks for none: {st["asked"][:3]}')
    # A second handheld, the same pictures and no list
    h2 = b.handheld(files[:5])
    out = h2.join()
    check('status: done 0' in out and not sent(b.state()) and len(h2.lines()) == 7, f'{version}: a file the server has is not sent again by another handheld')
    check(len(b.state()['assets']) == n, f'{version}: still {n}')


def oldest(b):
    backup(b, '2.0.0', 10)


def cuts(b):
    """The power gone at each step of a run of six files, then a run to the end"""
    b.set(reset=True)
    k, worst = 1, 0
    while True:
        b.set(reset=True)
        h = b.handheld(shots(5) + shots(1, 'GB', 'Tetris (World)', 3, 'mp4'))
        h.run('signin', b.url, *SAM, 'connect', 'none', 'net', 0, 'wait')
        h.run('net', 1, 'wait', cut=k, ok=False)
        if h.code == 0:
            break
        there = len(b.state()['assets'])
        out = h.run('net', 1, 'wait')
        check('status: done 0' in out, f'cut at step {k}: the next run ends well: {out}')
        st = b.state()
        lines = [x for x in h.lines()[1:] if x]
        if len(st['assets']) != 6 or len(set(a['sha'] for a in st['assets'])) != 6 or len(lines) != 6 or len(set(lines)) != 6:
            check(False, f'cut at step {k}: {len(st["assets"])} files there and {len(lines)} lines, for 6')
        album = [a for a in st['albums'] if a['name'] == 'ZyperOS']
        check(len(album) == 1 and len(album[0]['assets']) == 6, f'cut at step {k}: one album, with all six')
        worst = max(worst, there)
        k += 1
        if k > 80:
            check(False, 'a run of six files has more than 80 steps')
            break
    check(k > 15 and worst == 6, f'the power went at {k - 1} places, some with every file there and no line')
    print(f'  the power went at each of {k - 1} steps')


def other_card(b):
    b.set(reset=True)
    h = b.handheld(shots(4))
    h.join()
    was = h.lines()
    k = b.handheld(card=h.card)
    b.set(asked=[])
    out = k.run('signin', b.url, *KIM, 'connect', 'all', 'wait', 'where', shots(1)[0][0])
    check('status: other-card' in out and not sent(b.state()), 'a card of another account: nothing is sent')
    check('where: unknown' in out, f'and no picture of it is said to be in Immich: {out}')
    out = h.run('where', shots(1)[0][0], 'look', 'wait', 'where', shots(1)[0][0])
    check(re.findall('where: (.*)', out) == ['unknown', 'there'], f'nor of one\'s own before the card was looked at: {out}')
    check(h.lines() == was, 'and its list is as it was')
    out = k.run('net', 1, 'wait', 'take', 'wait')
    st = b.state()
    check('status: other-card' in out and out.rstrip().endswith('status: done 0'), f'until the player says so: {out}')
    kim = st['users'][1]['id']
    check(sum(a['owner'] == kim for a in st['assets']) == 4 and k.lines()[0].split()[1] == kim and len(k.lines()) == 6, 'then a list of its own, and every file')


def same_name(b):
    """A name that comes again with another picture in it, and a list that cannot be read"""
    b.set(reset=True)
    bor = 'Saves/openbor/ScreenShots/Beats of Rage - 0000.png'
    h = b.handheld([(bor, b'\x89PNG first')])
    h.join()
    (h.card / bor).unlink()
    (h.card / bor).write_bytes(b'\x89PNG another, longer')
    out = h.run('net', 1, 'look', 'wait', 'where', bor)
    check('status: done 0' in out and 'where: there' in out and len(b.state()['assets']) == 2, f'both pictures of one name are there: {out}')
    b.set(asked=[])
    out = h.run('net', 1, 'look', 'wait')
    check('status: done 0' in out and not b.state()['asked'], 'and neither is asked about again')
    # Another time zone's card: the times moved by hours, and nothing is sent
    at = (h.card / bor).stat().st_mtime
    os.utime(h.card / bor, (at + 5400, at + 5400))
    out = h.run('net', 1, 'look', 'wait')
    check('status: done 0' in out and not b.state()['asked'], 'nor after the clock moved by a time zone')
    lst, was = h.card / '.album/backup.txt', h.lines()
    lst.chmod(0)
    out = h.run('net', 1, 'look', 'wait')
    lst.chmod(0o644)
    check('status: card' in out and h.lines() == was, f'a list the card would not give is not written over: {out}')
    new = shots(2)
    for path, data in new:
        (h.card / path).parent.mkdir(parents=True, exist_ok=True)
        (h.card / path).write_bytes(data)
    (h.card / new[0][0]).chmod(0)
    out = h.run('net', 1, 'look', 'wait')
    (h.card / new[0][0]).chmod(0o644)
    check('status: not-taken 1' in out, f'a picture that cannot be read is not said to be backed up: {out}')


def signed_out(b):
    b.set(reset=True)
    h = b.handheld(shots(40))
    h.run('signin', b.url, *SAM, 'connect', 'all', 'net', 0, 'wait')
    b.set(fail=[{'on': 'POST /assets', 'how': 401, 'after': 20}])
    out = h.run('net', 1, 'wait')
    check('status: sign-in' in out, f'a key taken away in the middle: {out}')
    n = len(b.state()['assets'])
    check(n == 20, f'the files before it are there: {n}')
    b.set(drop_keys=True, fail=[], asked=[])
    out = h.run('net', 1, 'look', 'wait', 'photos', 'all', 5)
    check('status: sign-in' in out and not any(a['key'] for a in b.state()['asked']), 'the key is not sent again after')
    out = h.run('backup', 0, 'wait')
    check('status: sign-in' in out, f'and it is said with the backup off too: {out}')
    h.run('backup', 1)
    out = h.join()
    check('status: done 0' in out, 'signed in again, it goes on')
    once(b, h, 40, 'signed in again')


def home_only(b):
    """A server with no lock: its key goes out on the network it was signed in on, and on no other"""
    b.set(reset=True, photos=12)
    h = b.handheld(shots(3))
    out = h.join()
    check('status: done 0' in out and h.settings()['immich.wifi'] == 'Home', 'signed in at home, and its name is kept')
    for path, data in shots(2, day=9):
        (h.card / path).write_bytes(data)
    b.set(asked=[])
    out = h.run('wifi', 'Airport', 'net', 1, 'look', 'wait', 'now', 'wait', 'photos', 'all', 5)
    check(out.count('status: away 2') == 2 and 'photos: nothing' in out, f'elsewhere: it waits for home, Back Up Now too, and no photo is asked for: {out}')
    check(b.state()['asked'] == [], f'and the server hears nothing, with a key or without: {b.state()["asked"][:2]}')
    out = h.run('wifi', '', 'net', 1, 'wait')
    check('status: away 2' in out and b.state()['asked'] == [], 'nor over a way out that is no Wi-Fi')
    out = h.run('wifi', 'Airport', 'net', 1, 'wait', 'wifi', 'Home', 'wait')
    check('status: away 2' in out and out.rstrip().endswith('status: done 0') and len(b.state()['assets']) == 5, f'home again: they go by themselves: {out}')
    # The network changes under a run
    for path, data in shots(30, day=12):
        (h.card / path).write_bytes(data)
    out = h.run('net', 1, 'moved', 'Airport', 'wait')
    n = len(b.state()['assets'])
    check('status: away' in out and 5 < n < 35, f'the network changed under a run: it ends there: {n} of 35, {out}')
    b.set(asked=[])
    out = h.run('wifi', 'Airport', 'net', 1, 'disconnect')
    check('disconnect: no-answer' in out and 'on: 0' in out and b.state()['asked'] == [] and len(b.state()['keys']) == 1, f'Disconnect elsewhere: off the handheld, and the key is not sent: {out}')
    # Signed in again elsewhere: that is its home
    b.set(reset=True)
    h = b.handheld(shots(2))
    h.join()
    out = h.run('wifi', 'Cabin', 'net', 1, 'signin', b.url, *SAM, 'connect', 'all', 'wait')
    check('status: done 0' in out and h.settings()['immich.wifi'] == 'Cabin', 'signed in again elsewhere, that is its home')


def home_moved(b):
    """The network changes under what is not a backup: nothing more goes out"""
    slow = lambda on: b.set(asked=[], fail=[{'on': on, 'how': 'slow', 'times': 1, 'reached': str(b.reached)}])
    said = lambda: [a['on'] for a in b.state()['asked'] if a['key'] or a['bearer']]
    b.set(reset=True)
    h = b.handheld(shots(3))
    h.join()
    slow('GET /server/version')
    out = h.run('net', 1, 'wait', 'during', 'Airport', 'albums')
    check('albums: no-answer' in out and 'GET /albums' not in said(), f'under the albums: they are not asked for: {out} {said()}')
    (path, data), = list(shots(1, day=9))
    (h.card / 'taken').write_bytes(data)
    b.set(asked=[], fail=[])
    out = h.run('net', 1, 'wait', 'game-moved', 'Airport', h.card / 'taken', h.card / path, 'wait')
    check(out.count('status: away 1') == 2 and b.state()['asked'] == [], f'while a game was played: nothing goes before the Wi-Fi is looked at: {out} {b.state()["asked"][:2]}')
    h.run('net', 1, 'wait')
    slow('GET /server/version')
    out = h.run('net', 1, 'wait', 'during', 'Airport', 'disconnect')
    check('disconnect: no-answer' in out and 'on: 0' in out and 'DELETE /api-keys/{id}' not in said() and len(b.state()['keys']) == 1, f'under Disconnect: the key is not sent: {out} {said()}')
    # Under a sign-in, before its password and after it
    for on, never in (('GET /server/version', 'POST /auth/login'), ('POST /auth/login', 'POST /api-keys'), ('POST /api-keys', 'GET /albums')):
        b.set(reset=True)
        h = b.handheld(shots(1))
        slow(on)
        out = h.run('net', 1, 'during', 'Airport', 'signin', b.url, *SAM)
        asked = [a['on'] for a in b.state()['asked']]
        check('signin: no-answer' in out and never not in asked and asked[-1] == on, f'under a sign-in at {on}: nothing after it: {asked} {out}')
    # Between the sign-in and its last page
    b.set(reset=True)
    h = b.handheld(shots(2))
    out = h.run('net', 1, 'signin', b.url, *SAM, 'wifi', 'Airport', 'connect', 'all', 'wait')
    check('connect: away' in out and 'status: away' in out and not b.state()['assets'], f'moved before it was kept: it waits for its home: {out}')

    # Signed in where the network has no name: no network is that one again
    b.set(reset=True)
    h = b.handheld(shots(2))
    out = h.run('wifi', '', 'signin', b.url, *SAM, 'connect', 'all', 'wait')
    check('signin: done' in out and 'status: away 2' in out and h.settings()['immich.wifi'] == '', f'on a network with no name: signed in, and nothing goes by itself: {out}')
    b.set(asked=[])
    out = h.run('wifi', '', 'net', 1, 'wait', 'albums', 'disconnect')
    check('albums: no-answer' in out and 'disconnect: no-answer' in out and 'on: 0' in out and b.state()['asked'] == [], f'nor the albums, nor its key at Disconnect: {out} {[a["on"] for a in b.state()["asked"]]}')


def silent(b):
    """A server that takes a request and never answers: the launcher's end is not held by it"""
    for on, words in (('GET /server/version', ('disconnect-only',)), ('DELETE /api-keys/{id}', ('disconnect-only',)),
                      ('POST /auth/logout', ('signin-only', b.url, *SAM))):
        b.set(reset=True)
        h = b.handheld()
        if words[0] == 'disconnect-only':
            h.run('signin', b.url, *SAM, 'connect', 'all', 'job')
        b.set(fail=[{'on': on, 'how': 'hold'}])
        b.fake.W.hold = True
        out = h.run(*words, 'pause', 700, 'quit')
        b.fake.W.hold = False
        took = int(re.search(r'quit: (\d+) ms', out).group(1))
        check(took < 4500, f'{on} never answered: the launcher ends in {took} ms')


def not_taken(b):
    files = shots(6)
    b.set(reset=True, fail=[{'on': 'POST /assets', 'how': 413, 'after': 2, 'times': 1}])
    h = b.handheld(files)
    out = h.run('signin', b.url, *SAM, 'connect', 'none', 'wait', 'look', 'wait')
    check(out.count('status: not-taken 1') == 2 and len(b.state()['assets']) == 5, f'one refused, the rest are there: {out}')
    check(len(sent(b.state())) == 6, 'and it is not sent again by itself')
    out = h.run('net', 1, 'wait')
    check('status: done 0' in out, 'the next start asks again, and it is taken')
    once(b, h, 6, 'one refused')
    for how in ('full', 500):
        b.set(reset=True, fail=[{'on': 'POST /assets', 'how': how}])
        h = b.handheld(files)
        out = h.join()
        check('status: not-taken 6' in out and len(sent(b.state())) == 3, f'{how}: three refused in a row end the run: {len(sent(b.state()))} sent, {out.splitlines()[-1]}')
        b.set(fail=[])
        out = h.run('net', 0, 'now', 'net', 1, 'now', 'wait')
        check('status: done 0' in out, f'{how}: Back Up Now sends them')
        once(b, h, 6, f'{how}, then room')


def broken(b):
    files = shots(20)
    for on, how in [('POST /assets', 'cut'), ('POST /assets', 'drop'), ('POST /assets', 503), ('POST /assets', 'redirect'), ('PUT /albums/{id}/assets', 'drop'), ('PUT /albums/{id}/assets', 500),
                    ('POST /albums', 500), ('GET /albums', 'cut'), ('POST /assets/bulk-upload-check', 'cut'), ('GET /server/version', 'drop')]:
        b.set(reset=True)
        h = b.handheld(files)
        h.run('signin', b.url, *SAM, 'connect', 'none', 'net', 0, 'wait')
        b.set(fail=[{'on': on, 'how': how, 'times': 1, 'after': 3 if on == 'POST /assets' else 0}], asked=[])
        out = h.run('net', 1, 'wait')
        check('status: no-server' in out, f'{on} {how}: it waits: {out}')
        asked = b.state()['asked']
        check(sum(a['on'] == on for a in asked) <= (4 if on == 'POST /assets' else 1), f'{on} {how}: and is not asked again and again')
        check(not any(a['on'] == 'ELSEWHERE' for a in asked), f'{on} {how}: nothing followed')
        out = h.run('net', 1, 'wait')
        check('status: done 0' in out, f'{on} {how}: the next run ends well')
        once(b, h, 20, f'{on} {how}')
    b.set(reset=True, fail=[{'on': 'POST /assets', 'how': 'slow', 'times': 2}])
    h = b.handheld(files[:3])
    check('status: done 0' in h.join(), 'a slow server is waited for')
    b.set(drop_album='ZyperOS')
    for path, data in shots(2, 'GB', 'Tetris (World)', 5):
        (h.card / path).parent.mkdir(parents=True, exist_ok=True)
        (h.card / path).write_bytes(data)
    out = h.run('net', 1, 'wait')
    al = [a for a in b.state()['albums'] if a['name'] == 'ZyperOS']
    check('status: done 0' in out and len(al) == 1 and len(al[0]['assets']) == 2, 'the album deleted in Immich is made again')


def when_not(b):
    b.set(reset=True)
    h = b.handheld(shots(30))
    h.run('signin', b.url, *SAM, 'connect', 'none', 'net', 0, 'wait')
    b.set(asked=[])
    out = h.run('battery', 9, 'wait')
    check('status: battery 30' in out and not b.state()['asked'], f'under 10%: it waits, and asks nothing: {out}')
    out = h.run('net', 0, 'look', 'wait')
    check('status: no-network 30' in out and not b.state()['asked'], 'no network: it waits')
    out = h.run('backup', 0, 'net', 1, 'look', 'wait')
    check('status: off' in out and not b.state()['asked'], 'Back Up Screenshots off: nothing')
    out = h.run('net', 1, 'backup', 1, 'off-at', 3)
    check('ring: on\nring: off\nstatus: off' in out and out.rstrip().endswith('ring: off'), f'turned off in the middle: the ring goes at once, and the run stops: {out}')
    out = h.run('battery', 9, 'charging', 1, 'backup', 1, 'game', 5, 'wait')
    st = b.state()
    check('game: nothing ran' in out and 'status: done 0' in out, f'a game stops it, and it goes on after: {out}')
    once(b, h, 30, 'a game in the middle')
    # A renamed game's picture is the same bytes: a line, and no request for it
    p = sorted(h.card.glob('Screenshots/SNES/*'))[0]
    p.rename(p.with_name(p.name.replace('Super Metroid (USA)', 'Metroid 3')))
    b.set(asked=[])
    out = h.run('net', 1, 'wait')
    check('status: done 0' in out and not sent(b.state()) and len(b.state()['assets']) == 30, 'a renamed file is not sent again')
    del st


def disconnect(b):
    b.set(reset=True, photos=12)
    h = b.handheld(shots(2))
    h.run('signin', b.url, *SAM, 'connect', 'all', 'wait', 'photos', 'all', 5, 'pictures', 5, 'leave')
    check(len(list((h.user / 'album/immich').glob('*.jpg'))) == 10, 'five pictures are kept, small and larger')
    out = h.run('net', 1, 'disconnect')
    check('disconnect: done' in out and 'on: 0' in out and b.state()['keys'] == [], f'Disconnect takes the key off the server: {out}')
    check(not h.settings() and not (h.user / 'album/immich').exists(), 'and everything of it off the handheld')
    check(len(b.state()['assets']) == 2 and len(list(h.card.rglob('Screenshots/*/*.png'))) == 2, 'every picture stays, on the card and in Immich')
    h.join()
    b.set(fail=[{'on': 'GET /server/version', 'how': 'drop'}])
    out = h.run('net', 1, 'disconnect')
    check('disconnect: no-answer' in out and 'on: 0' in out and not h.settings(), 'with no answer it is off the handheld all the same, and says so')


def disconnect_open(b):
    b.set(reset=True, photos=12)
    h = b.handheld()
    out = h.run('signin', b.url, *SAM, 'connect', 'all', 'photos', 'all', 5, 'pictures', 5, 'disconnect', 'leave', 'pause', 300)
    check('disconnect: done' in out and not (h.user / 'album/immich').exists(), 'Disconnect with the tab open: nothing of it comes back')


def no_room(b):
    """A card with no more free than what is the player's: Album keeps no picture"""
    b.set(reset=True, photos=100)
    h = b.handheld()
    kept = lambda: len(list((h.user / 'album/immich').glob('*.jpg')))
    h.run('signin', b.url, *SAM, 'connect', 'all', 'photos', 'all', 20, 'pictures', 20, 'leave')
    check(kept() == 40, f'with room, twenty are kept, small and larger: {kept()}')
    b.set(asked=[])
    out = h.run('card', 150_000_000, 'net', 1, 'photos', 'all', 20, 'pictures', 20)
    check('photos: here' in out and 'pictures: 0 here, 0 none, 0 bytes, no room' in out, f'a card almost full: the list comes, and no picture: {out}')
    check(not any(a['on'].endswith('/thumbnail') for a in b.state()['asked']) and kept() == 0, 'none is asked for, and those that were there make room')
    out = h.run('net', 1, 'photos', 'all', 20, 'pictures', 20)
    check('pictures: 20 here' in out, f'with room again they come: {out}')


def tab_cut(b):
    """The network gone as the albums come: the page does not read for ever"""
    b.set(reset=True, photos=20)
    h = b.handheld()
    h.run('signin', b.url, *SAM, 'connect', 'all')
    b.set(fail=[{'on': 'GET /albums', 'how': 'slow'}])
    out = h.run('net', 1, 'tab-cut')
    check('tab: nothing' in out, f'with no albums kept it says so: {out}')


def photos(b, version='4.0.1'):
    b.set(reset=True, photos=1000, version=version)
    h = b.handheld()
    h.run('signin', b.url, *SAM, 'connect', 'all')
    b.set(asked=[])
    out = h.run('net', 1, 'photos', 'all', 1, 'pictures', 20, 'large', 2, 'leave')
    st = b.state()
    check('photos: here 250 more' in out, f'{version}: a page of 250, and there are more: {out}')
    check(sum(a['on'] == 'POST /search/metadata' for a in st['asked']) == 1, f'{version}: one page asked for')
    check('pictures: 20 here, 0 none' in out and 'large: here' in out, f'{version}: twenty pictures, and one larger')
    check(sum(a['on'].endswith('/thumbnail') for a in st['asked']) == 20, f'{version}: each asked for once, the larger one with it')
    check(not any(a.get('bad') for a in st['asked']), f'{version}: no request outside its schema: {[a for a in st["asked"] if a.get("bad")][:2]}')
    size = [p.stat().st_size for p in (h.user / 'album/immich').glob('*.jpg') if not p.name.endswith('-l.jpg')]
    check(len(size) == 20 and max(size) < 30000, f'{version}: the small ones are small: {size}')
    out = h.run('net', 1, 'photos', 'all', 1000)
    check('photos: here 1000\n' in out, f'{version}: every page, to the end: {out}')
    out = h.run('net', 1, 'photos', 'favorites', 1000)
    check(f'photos: here {len(range(0, 1000, 7))}\n' in out, f'{version}: the favorites: {out}')
    al = next(a for a in st['albums'] if a['name'] == 'Lisbon 2026')
    out = h.run('net', 1, 'photos', al['id'], 1000)
    check('photos: here 500\n' in out, f'{version}: an album: {out}')
    b.set(asked=[])
    out = h.run('net', 0, 'photos', 'all', 1000)
    check('photos: saved 20\n' in out and not b.state()['asked'], f'{version}: with no network, the twenty that were seen, and nothing asked: {out}')
    out = h.run('net', 0, 'photos', 'favorites', 1000)
    check('photos: saved 3\n' in out, f'{version}: of the favorites, those three: {out}')


def photos_oldest(b):
    photos(b, '2.0.0')


def bad_pictures(b):
    b.set(reset=True, photos=12, webp=True)
    h = b.handheld()
    h.run('signin', b.url, *SAM, 'connect', 'all')
    out = h.run('net', 1, 'photos', 'all', 5, 'pictures', 12, 'large', 2)
    check('pictures: 12 here, 0 none' in out and 'large: here' in out, f'a server that makes WebP: every one is here: {out}')
    n = sum(a['on'].endswith('/thumbnail') for a in b.state()['asked'])
    check(n == 12, f'and each is asked for once: {n}')
    kept = [p for p in (h.user / 'album/immich').iterdir() if p.is_file() and p.suffix != '.json']
    bad = [p.name for p in kept if p.name.endswith('.jpg') and p.read_bytes()[:3] != b'\xff\xd8\xff']
    check(len([p for p in kept if p.name.endswith('.jpg')]) == 24 and not bad, f'and kept as JPEG, the larger with the small: {bad or [p.name for p in kept]}')
    check(not [p for p in kept if p.name.endswith('.part')], 'and nothing half made is left')
    h = b.handheld()
    h.run('signin', b.url, *SAM, 'connect', 'all')
    b.set(webp=False, fail=[{'on': 'GET /assets/{id}/thumbnail', 'how': 'endless', 'times': 1}])
    out = h.run('net', 1, 'photos', 'all', 5, 'pictures', 12)
    check('pictures: 11 here, 1 none' in out, f'a picture with no end is let go, and the rest come: {out}')
    check(not list((h.user / 'album/immich').glob('*.part')), 'and nothing of it is left')
    b.set(fail=[{'on': 'GET /assets/{id}/thumbnail', 'how': 404, 'times': 2}])
    h2 = b.handheld()
    h2.run('signin', b.url, *SAM, 'connect', 'all')
    out = h2.run('net', 1, 'photos', 'all', 5, 'pictures', 12)
    check('pictures: 10 here, 2 none' in out, f'two the server has not made yet: {out}')
    b.set(fail=[{'on': 'GET /assets/{id}/thumbnail', 'how': 'redirect', 'times': 1}])
    h2.run('net', 1, 'photos', 'all', 5, 'pictures', 12)
    check(not any(a['on'] == 'ELSEWHERE' for a in b.state()['asked']), 'a picture sent elsewhere is not followed there with the key')
    b.set(fail=[{'on': 'POST /search/metadata', 'how': 'endless', 'times': 1}])
    out = h2.run('net', 1, 'photos', 'all', 5)
    check('photos: saved 12' in out or 'photos: nothing' in out or 'photos: saved' in out, f'a page with no end is no page: {out}')
    b.set(fail=[{'on': 'POST /search/metadata', 'how': 500}])
    n = len(b.state()['asked'])
    h2.run('net', 1, 'photos', 'all', 5)
    check(len(b.state()['asked']) - n < 6, 'a server that breaks is not asked again and again')


def secrets_kept(b):
    """After every other part: what was said, and what was run"""
    keys = b.secret | {k['secret'] for k in b.state()['keys']}
    check(len(keys) > 5, f'{len(keys)} keys were made')
    said = b.said
    check(not any(k in said for k in keys), 'no key is in anything printed or logged')
    check(not any(p in said for p in (SAM[1], KIM[1])), 'nor a password')
    argv = b.argv.read_text().splitlines()
    check(len(argv) > 500 and all(re.fullmatch(r'2 -K /tmp/zyperos-ra-\d+-\d+\.curl', a) for a in argv), f'{len(argv)} curls, each with its config\'s name and nothing else')
    modes = (b.tmp / 'mode.log').read_text().splitlines()
    check(modes and all(m.startswith('-rw-------') for m in modes), 'each config read by its owner alone')
    left = [p for p in Path('/tmp').glob('zyperos-ra-*') if any(k.encode() in p.read_bytes() for k in keys)]
    check(not left, f'none is left in /tmp: {left}')
    held = [p for p in b.tmp.rglob('*') if p.is_file() and p.name != 'zyperos.db' and not p.name.startswith('zyperos.db-') and any(k.encode() in p.read_bytes() for k in keys)]
    check(not held, f'no key is in any file but the settings: {held}')


PARTS = [never, sign_in, left, refusals, backup, oldest, cuts, other_card, same_name, signed_out, home_only, home_moved, silent, not_taken, broken, when_not, disconnect, disconnect_open, no_room, tab_cut, photos, photos_oldest, bad_pictures]


def main():
    if not BIN.is_file():
        print(f'check-immich-server: {BIN} missing (make check-immich-server)')
        return 1
    b = Bench()
    b.secret = set()
    only = sys.argv[1:]
    # Each key ever made, noted as the server makes it
    make = b.fake.secrets.token_urlsafe
    b.fake.secrets.token_urlsafe = lambda n=32: (lambda t: (b.secret.add(t), t)[1])(make(n))
    for part in PARTS:
        if only and part.__name__ not in only:
            continue
        print(f'- {part.__name__}')
        part(b)
    if not only:
        secrets_kept(b)
    if fails:
        print(f'check-immich-server: {len(fails)} failed, {oks} ok ({b.tmp})')
        return 1
    print(f'ok: {oks} checks: the sign-in, the backup and the photos against a strict stand-in for Immich')
    return 0


if __name__ == '__main__':
    sys.exit(main())
