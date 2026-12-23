#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A stand-in for an Immich server, for the checks of Album's connection
(tools/immich-check.py, tools/immich-walk-check.py). It answers what the
launcher asks as Immich's own specification says it is answered
(open-api/immich-openapi-specs.json, at v4.0.1, and at v2.0.0 for the oldest
server accepted), and it is stricter than the real one:

  - a field that is not in the request's schema at that version, one that is
    missing, or one of another type is 400 (the real server drops a field it
    does not know);
  - a request whose key has not the right the specification names for it is
    403, and a key nobody made is 401;
  - a file whose SHA-1 is not what x-immich-checksum says is 400;
  - an upload's file is looked at by its name as the real one does: by the
    form's `filename` where one was read before the file, else by the file's
    own; a sidecar that is no .xmp, or no XML, is 400;
  - the old and the new shape of a search in one request is 400.

    python3 tools/immich-fake.py [--port N] [--version 4.0.1]

prints "listening PORT". Two accounts, made up as it starts, and a library of
made-up photos for the first. What it holds, and what goes wrong, are read
and set at /_fake/ (JSON), which the launcher never asks:

    GET  /_fake/state     {"assets": [...], "albums": [...], "keys": [...], "sessions": N, "asked": [...]}
    POST /_fake/set       {"photos": N, "version": "2.0.0", "fail": [{"on": "POST /assets", "how": 413, "times": 2}],
                           "webp": true, "asked": []}     (webp: the larger pictures too)

`how`: a status; "slow" (a second before it answers), "hold" (until the check
clears World.hold), "cut" (the connection
closed in the middle of the answer), "drop" (closed with none), "redirect"
(302 to another address, whose requests are noted as "ELSEWHERE"), "endless"
(a body with no end), "full" (400, Quota has been exceeded!). `times`: -1 for
always. The photos are pictures this makes, of one color each.

Standard library and Pillow only."""
import argparse
import base64
import datetime
import hashlib
import io
import json
import re
import secrets
import struct
import threading
import time
import uuid
import xml.dom.minidom
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

UUID = re.compile(r'^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$', re.I)
ISO = re.compile(r'^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(\.\d+)?(Z|[+-]\d\d:\d\d)$')
RIGHTS = {'asset.read', 'asset.view', 'asset.upload', 'asset.update', 'asset.delete', 'asset.download', 'asset.statistics',
          'album.read', 'album.create', 'album.delete', 'album.update', 'albumAsset.create', 'albumAsset.delete',
          'apiKey.create', 'apiKey.delete', 'apiKey.read', 'apiKey.update', 'user.read', 'all'}
lock = threading.RLock()


class World:
    def __init__(self, version):
        self.version = version
        self.fail = []
        self.asked = []
        self.webp = False
        self.hold = False
        self.users = [{'id': str(uuid.uuid4()), 'email': 'sam@example.com', 'name': 'Sam', 'password': 'correct horse'},
                      {'id': str(uuid.uuid4()), 'email': 'kim@example.com', 'name': 'Kim', 'password': 'battery staple'}]
        self.sessions = {}
        self.keys = {}
        self.assets = {}
        self.order = []
        self.albums = {}

    def v(self):
        return tuple(int(x) for x in self.version.split('.'))

    def photos(self, n):
        """n photos of the first account's, six hours apart, back from 2026-11-20"""
        owner = self.users[0]['id']
        t0 = datetime.datetime(2026, 11, 20, 18, 0, 0)
        ids = []
        for i in range(n):
            a = {'id': str(uuid.UUID(int=(0x4000 << 64) | (0x8000 << 48) | i | (0xf0 << 120))), 'owner': owner, 'type': 'VIDEO' if i % 10 == 3 else 'IMAGE',
                 'at': (t0 - datetime.timedelta(hours=6 * i)).strftime('%Y-%m-%dT%H:%M:%S.000Z'), 'name': f'IMG_{i:05d}.jpg',
                 'fav': i % 7 == 0, 'made': True, 'sha': hashlib.sha1(str(i).encode()).hexdigest(), 'color': ((i * 53) % 200 + 40, (i * 91) % 200 + 40, (i * 17) % 200 + 40),
                 'ms': 83456, 'about': ''}
            self.assets[a['id']] = a
            ids.append(a['id'])
        if n:
            for name, part in (('Lisbon 2026', ids[: n // 2]), ('Family', ids[n // 2:]), ('Empty', [])):
                al = {'id': str(uuid.uuid4()), 'name': name, 'owner': owner, 'assets': list(part)}
                self.albums[al['id']] = al


W = None


def thumbhash(color):
    """The first five bytes of a hash of one color: its mean, and no more"""
    r, g, b = (c / 255 for c in color)
    l, p, q = (r + g + b) / 3, (r + g) / 2 - b, r - g
    h = round(63 * l) | round(31.5 + 31.5 * p) << 6 | round(31.5 + 31.5 * q) << 12
    return base64.b64encode(bytes([h & 255, h >> 8 & 255, h >> 16 & 255, 7, 0])).decode()


def picture(color, w=1440, h=1080, kind='JPEG'):
    from PIL import Image
    im = Image.new('RGB', (w, h), color)
    im.paste((255, 255, 255), (w // 4, h // 4, w // 2, h // 2))
    b = io.BytesIO()
    im.save(b, kind, quality=70)
    return b.getvalue()


class Bad(Exception):
    def __init__(self, status, message):
        self.status, self.message = status, message


def fields(body, need, may):
    """Each field in the schema, of its type, and every one it needs"""
    if not isinstance(body, dict):
        raise Bad(400, 'not an object')
    for k, v in body.items():
        kind = need.get(k) or may.get(k)
        if not kind:
            raise Bad(400, f'unknown field {k}')
        if not kind(v):
            raise Bad(400, f'{k} is not what it must be')
    for k in need:
        if k not in body:
            raise Bad(400, f'no {k}')


def s(v): return isinstance(v, str)
def b_(v): return isinstance(v, bool)
def i(v): return isinstance(v, int) and not isinstance(v, bool)
def u(v): return s(v) and bool(UUID.match(v))
def us(v): return isinstance(v, list) and all(u(x) for x in v)
def one_of(*a): return lambda v: v in a


VIS = one_of('archive', 'timeline', 'hidden', 'locked')


def asset_json(a):
    v = W.v()
    ms = a.get('ms') if a['type'] == 'VIDEO' else None
    dur = (ms if v >= (3, 0, 0) else '%d:%02d:%06.3f00' % ((ms or 0) // 3600000, (ms or 0) // 60000 % 60, (ms or 0) / 1000 % 60))
    out = {'id': a['id'], 'ownerId': a['owner'], 'type': a['type'], 'originalFileName': a['name'], 'originalPath': 'upload/x',
           'fileCreatedAt': a['at'], 'fileModifiedAt': a['at'], 'localDateTime': a['at'], 'updatedAt': a['at'], 'createdAt': a['at'],
           'isFavorite': a['fav'], 'isArchived': False, 'isTrashed': False, 'isOffline': False, 'isEdited': False, 'hasMetadata': True,
           'visibility': 'timeline', 'duration': dur, 'thumbhash': thumbhash(a.get('color', (128, 128, 128))),
           'checksum': base64.b64encode(bytes.fromhex(a['sha'])).decode(), 'width': 1440, 'height': 1080,
           'people': [{'name': 'a "quoted" } name', 'id': str(uuid.uuid4())}]}
    return out


def album_json(al):
    return {'id': al['id'], 'albumName': al['name'], 'albumThumbnailAssetId': al['assets'][0] if al['assets'] else None,
            'albumUsers': [], 'assetCount': len(al['assets']), 'createdAt': '2026-01-01T00:00:00.000Z', 'description': '',
            'hasSharedLink': False, 'isActivityEnabled': True, 'isPinned': False, 'shared': False, 'updatedAt': '2026-01-01T00:00:00.000Z',
            'order': 'desc'}


class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def reply(self, status, body=None, kind='application/json', head=()):
        if body is not None and not isinstance(body, bytes):
            body = json.dumps(body).encode()
        body = body or b''
        self.send_response(status)
        if status != 204:
            self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        for k, v in head:
            self.send_header(k, v)
        self.end_headers()
        if self.cut:
            self.wfile.write(body[: len(body) // 2])
            self.wfile.flush()
            self.close_connection = True
            return
        self.wfile.write(body)

    # ---- who asks ------------------------------------------------------------

    def who(self, right):
        """The account, by a session's token or a key with the right to it"""
        auth, key = self.headers.get('Authorization', ''), self.headers.get('x-api-key')
        if auth.startswith('Bearer '):
            if auth[7:] not in W.sessions:
                raise Bad(401, 'Invalid user token')
            return W.sessions[auth[7:]]
        if key:
            k = W.keys.get(key)
            if not k:
                raise Bad(401, 'Invalid API key')
            if right and right not in k['permissions'] and 'all' not in k['permissions']:
                raise Bad(403, f'Missing required permission: {right}')
            return k['user']
        raise Bad(401, 'Authentication required')

    def json_body(self):
        if self.headers.get('Content-Type') != 'application/json':
            raise Bad(400, 'not JSON')
        try:
            return json.loads(self.raw)
        except ValueError:
            raise Bad(400, 'not JSON')

    # ---- what is asked ----------------------------------------------------------

    def handle_one(self, method):
        self.cut = self.gone = False
        url = urlparse(self.path)
        n = int(self.headers.get('Content-Length', '0') or 0)
        path = url.path
        if path.startswith('/_fake/'):
            self.raw = self.rfile.read(n)
            return self.fake(method, path[7:])
        if path.startswith('/elsewhere'):
            self.raw = self.rfile.read(n)
            with lock:
                W.asked.append({'on': 'ELSEWHERE', 'key': bool(self.headers.get('x-api-key') or self.headers.get('Authorization'))})
            return self.reply(200, {})
        if not path.startswith('/api/'):
            self.raw = self.rfile.read(n)
            return self.reply(200, b'<html></html>', 'text/html')
        path = path[4:]
        shape = re.sub(r'[0-9a-f]{8}-[0-9a-f-]{27}', '{id}', path)
        on = f'{method} {shape}'
        with lock:
            asked = {'on': on, 'key': bool(self.headers.get('x-api-key')), 'bearer': bool(self.headers.get('Authorization')), 'agent': self.headers.get('User-Agent', '')}
            W.asked.append(asked)
            how = reached = None
            for f in W.fail:
                if f['on'] == on and f.get('times', -1) != 0 and f.get('after', 0) <= 0:
                    how = f['how']
                    reached = f.get('reached')
                    f['times'] = f.get('times', -1) - (f.get('times', -1) > 0)
                    break
                if f['on'] == on and f.get('after', 0) > 0:
                    f['after'] -= 1
        if how == 'drop':
            self.close_connection = True
            self.connection.close()
            return None
        # A refusal of a file comes before all of it is read, as a proxy's 413 does
        self.raw = self.rfile.read(n)
        if reached:   # said to the check: this request is here, and has no answer yet
            open(reached, 'w').close()
        if how == 'slow':
            time.sleep(1)
        elif how == 'hold':   # answered once the check lets it be
            while W.hold:
                time.sleep(0.01)
        elif how == 'cut':
            self.cut = True
        elif how == 'cut-after':   # done, and not a word of it
            self.gone = True
        elif how == 'redirect':
            return self.reply(302, b'', head=[('Location', f'http://{self.headers["Host"]}/elsewhere')])
        elif how == 'full':
            return self.reply(400, {'message': 'Quota has been exceeded!'})
        elif how == 'endless':
            self.send_response(200)
            self.end_headers()
            self.close_connection = True
            try:
                while True:
                    self.wfile.write(b'x' * 65536)
            except OSError:
                return None
        elif isinstance(how, int):
            return self.reply(how, {'message': 'as asked'})
        try:
            with lock:
                got = self.answer(method, path, parse_qs(url.query))
        except Bad as e:
            with lock:
                asked['bad'] = e.message
            return self.reply(e.status, {'message': e.message})
        if self.gone:
            self.close_connection = True
            self.connection.close()
            return None
        return self.reply(*got)

    def answer(self, method, path, q):
        v = W.v()
        p = path.strip('/').split('/')
        on = (method, *p)
        if on == ('GET', 'server', 'ping'):
            return 200, {'res': 'pong'}
        if on == ('GET', 'server', 'version'):
            return 200, {'major': v[0], 'minor': v[1], 'patch': v[2], 'prerelease': None, 'featureLevel': 1}
        if on == ('POST', 'auth', 'login'):
            b = self.json_body()
            fields(b, {'email': s, 'password': s}, {})
            if '@' not in b['email']:
                raise Bad(400, 'email must be an email')
            for x in W.users:
                if x['email'] == b['email'].lower() and x['password'] == b['password']:
                    t = secrets.token_urlsafe(32)
                    W.sessions[t] = x['id']
                    return 201, {'accessToken': t, 'userId': x['id'], 'userEmail': x['email'], 'name': x['name'], 'isAdmin': True,
                                 'isOnboarded': True, 'profileImagePath': '', 'shouldChangePassword': False}
            raise Bad(401, 'Incorrect email or password')
        if on == ('POST', 'auth', 'logout'):
            self.who(None)
            W.sessions.pop(self.headers.get('Authorization', '')[7:], None)
            return 200, {'successful': True, 'redirectUri': ''}
        if on == ('POST', 'api-keys'):
            who = self.who('apiKey.create')
            b = self.json_body()
            fields(b, {'permissions': lambda x: isinstance(x, list) and x and all(r in RIGHTS for r in x)}, {'name': s})
            k = {'id': str(uuid.uuid4()), 'name': b.get('name', 'API Key'), 'permissions': b['permissions'], 'user': who}
            secret = secrets.token_urlsafe(32)
            W.keys[secret] = k
            info = {'id': k['id'], 'name': k['name'], 'permissions': k['permissions'], 'createdAt': '2026-01-01T00:00:00.000Z', 'updatedAt': '2026-01-01T00:00:00.000Z'}
            return 201, dict(info if v[0] >= 4 else {}, secret=secret, apiKey=info)
        if on == ('GET', 'api-keys'):
            who = self.who('apiKey.read')
            return 200, [{'id': k['id'], 'name': k['name'], 'permissions': k['permissions'], 'createdAt': '2026-01-01T00:00:00.000Z', 'updatedAt': '2026-01-01T00:00:00.000Z'}
                         for k in W.keys.values() if k['user'] == who]
        if on[:2] == ('DELETE', 'api-keys') and len(p) == 2:
            who = self.who('apiKey.delete')
            for sec, k in list(W.keys.items()):
                if k['id'] == p[1] and k['user'] == who:
                    del W.keys[sec]
                    return 204, None
            raise Bad(400, 'API Key not found')
        if on == ('GET', 'assets', 'statistics'):
            who = self.who('asset.statistics')
            mine = [a for a in W.assets.values() if a['owner'] == who]
            return 200, {'images': sum(a['type'] == 'IMAGE' for a in mine), 'videos': sum(a['type'] == 'VIDEO' for a in mine), 'total': len(mine)}
        if on == ('GET', 'albums'):
            who = self.who('album.read')
            return 200, [album_json(a) for a in W.albums.values() if a['owner'] == who]
        if on == ('POST', 'albums'):
            who = self.who('album.create')
            b = self.json_body()
            fields(b, {'albumName': s}, {'description': s, 'assetIds': us})
            al = {'id': str(uuid.uuid4()), 'name': b['albumName'], 'owner': who, 'assets': list(b.get('assetIds', []))}
            W.albums[al['id']] = al
            return 201, album_json(al)
        if method == 'PUT' and len(p) == 3 and p[0] == 'albums' and p[2] == 'assets':
            who = self.who('albumAsset.create')
            al = W.albums.get(p[1])
            if not al or al['owner'] != who:
                raise Bad(400, 'Album not found')
            b = self.json_body()
            fields(b, {'ids': us}, {})
            out = []
            for x in b['ids']:
                if x not in W.assets or W.assets[x]['owner'] != who:
                    out.append({'id': x, 'success': False, 'error': 'no_permission'})
                elif x in al['assets']:
                    out.append({'id': x, 'success': False, 'error': 'duplicate'})
                else:
                    al['assets'].append(x)
                    out.append({'id': x, 'success': True})
            return 200, out
        if on == ('POST', 'assets', 'bulk-upload-check'):
            who = self.who('asset.upload')
            b = self.json_body()
            fields(b, {'assets': lambda x: isinstance(x, list)}, {})
            out = []
            for x in b['assets']:
                fields(x, {'id': s, 'checksum': lambda c: s(c) and len(c) in (28, 40)}, {})
                has = [a for a in W.assets.values() if a['owner'] == who and a['sha'] == x['checksum']]
                out.append({'id': x['id'], 'action': 'reject', 'reason': 'duplicate', 'assetId': has[0]['id'], 'isTrashed': False} if has
                           else {'id': x['id'], 'action': 'accept'})
            return 200, {'results': out}
        if on == ('POST', 'assets'):
            return self.upload(self.who('asset.upload'))
        if on == ('POST', 'search', 'metadata'):
            return self.search(self.who('asset.read'))
        if method == 'GET' and len(p) == 3 and p[0] == 'assets' and p[2] == 'thumbnail':
            who = self.who('asset.view')
            may = {'size', 'key', 'slug'} | ({'edited'} if v >= (2, 5, 0) else set())
            if set(q) - may:
                raise Bad(400, f'unknown query {set(q) - may}')
            a = W.assets.get(p[1])
            if not a or a['owner'] != who:
                raise Bad(400, 'Not found or no asset.view access')
            size = q.get('size', ['thumbnail'])[0]
            if size not in ('preview', 'thumbnail', 'fullsize'):
                raise Bad(400, 'size')
            color = a.get('color', (90, 90, 200))
            if size == 'thumbnail':
                return 200, picture(color, 250, 188, 'WEBP'), 'image/webp'
            if W.webp:
                return 200, picture(color, kind='WEBP'), 'image/webp'
            return 200, a.get('jpeg') or picture(color), 'image/jpeg'
        raise Bad(404, f'no {method} {path}')

    # ---- an upload -----------------------------------------------------------------

    def upload(self, who):
        v = W.v()
        kind = self.headers.get('Content-Type', '')
        if not kind.startswith('multipart/form-data'):
            raise Bad(400, 'no form')
        edge = b'--' + kind.split('boundary=')[1].strip('"').encode()
        if not self.raw.rstrip().endswith(edge + b'--'):
            raise Bad(400, 'a form cut short')
        body, files = {}, {}
        old = {'deviceAssetId': s, 'deviceId': s} if v < (3, 0, 0) else {}
        may = {'duration', 'filename', 'isFavorite', 'livePhotoVideoId', 'metadata', 'visibility'}
        for part in self.raw.split(edge)[1:-1]:
            head, data = part[2:-2].split(b'\r\n\r\n', 1)
            # a name is UTF-8, as the server reads its bytes
            said = re.search(r'content-disposition: form-data; name="((?:[^"\\]|\\.)*)"(?:; filename="((?:[^"\\]|\\.)*)")?', head.decode('utf-8'), re.I)
            name, fn = said.group(1), said.group(2)
            if fn is None:
                if name not in {'fileCreatedAt', 'fileModifiedAt'} | set(old) | may:
                    raise Bad(400, f'unknown field {name}')
                body[name] = data.decode()
                continue
            # as the server's own: a name the form said before, else the file's
            by = (body.get('filename') or fn).lower()
            if '/' in fn:
                raise Bad(400, 'a path for a name')
            if name == 'assetData' and not by.endswith(('.png', '.jpg', '.jpeg', '.mp4')):
                raise Bad(400, f'Unsupported file type {by}')
            if name == 'sidecarData' and not by.endswith('.xmp'):
                raise Bad(400, f'Unsupported file type {by}')
            if name not in ('assetData', 'sidecarData') or name in files:
                raise Bad(400, f'Unexpected field {name}')
            if not data:
                raise Bad(400, 'File is empty')
            files[name] = (fn, data)
        for k in ['fileCreatedAt', 'fileModifiedAt', *old]:
            if k not in body:
                raise Bad(400, f'no {k}')
        for k in ('fileCreatedAt', 'fileModifiedAt'):
            if not ISO.match(body[k]):
                raise Bad(400, f'{k} is no time')
        if 'assetData' not in files:
            raise Bad(400, 'no file')
        fn, data = files['assetData']
        sha = hashlib.sha1(data).hexdigest()
        said = self.headers.get('x-immich-checksum')
        if said is not None and said != sha:
            raise Bad(400, 'the checksum is not the file\'s')
        about, taken = '', ''
        if 'sidecarData' in files:
            try:
                x = xml.dom.minidom.parseString(files['sidecarData'][1])
                about = x.getElementsByTagName('rdf:li')[0].firstChild.data
                taken = x.getElementsByTagName('rdf:Description')[0].getAttribute('exif:DateTimeOriginal')
            except Exception:
                raise Bad(400, 'no sidecar')
            if not ISO.match(taken):
                raise Bad(400, 'no time in the sidecar')
        for a in W.assets.values():
            if a['owner'] == who and a['sha'] == sha:
                return 200, {'id': a['id'], 'status': 'duplicate'}
        a = {'id': str(uuid.uuid4()), 'owner': who, 'type': 'VIDEO' if fn.lower().endswith('.mp4') else 'IMAGE', 'at': body['fileCreatedAt'],
             'name': fn, 'fav': False, 'sha': sha, 'about': about, 'taken': taken, 'ms': 1000, 'size': len(data)}
        W.assets[a['id']] = a
        W.order.append(a['name'])
        return 201, {'id': a['id'], 'status': 'created'}

    # ---- a search -------------------------------------------------------------------

    def search(self, who):
        v = W.v()
        b = self.json_body()
        size = lambda x: i(x) and 1 <= x <= 1000
        old = {'page': lambda x: i(x) and x >= 1, 'albumIds': us, 'isFavorite': b_, 'visibility': VIS, 'order': one_of('asc', 'desc'), 'type': s}
        new = {'filter': lambda x: isinstance(x, dict), 'orderBy': lambda x: isinstance(x, dict), 'cursor': lambda x: s(x) and x}
        if v < (3, 2, 0):
            new = {}
        fields(b, {}, dict(old, **new, size=size, withExif=b_))
        if set(b) & set(old) and set(b) & set(new):
            raise Bad(400, 'the two shapes are mutually exclusive')
        got = [a for a in W.assets.values() if a['owner'] == who]
        f = b.get('filter', {})
        fields(f, {}, {'albumIds': lambda x: list(x) == ['any'] and us(x['any']) and x['any'], 'isFavorite': lambda x: list(x) == ['eq'] and b_(x['eq']),
                       'visibility': lambda x: list(x) == ['eq'] and VIS(x['eq'])})
        o = b.get('orderBy', {})
        fields(o, {}, {'field': one_of('fileCreatedAt', 'localDateTime', 'fileSizeInBytes', 'rating'), 'direction': one_of('asc', 'desc')})
        albums = b.get('albumIds') or f.get('albumIds', {}).get('any')
        if albums:
            for x in albums:
                if x not in W.albums or W.albums[x]['owner'] != who:
                    raise Bad(400, 'Not found or no album.read access')
            ids = set(sum((W.albums[x]['assets'] for x in albums), []))
            got = [a for a in got if a['id'] in ids]
        if b.get('isFavorite') or f.get('isFavorite', {}).get('eq'):
            got = [a for a in got if a['fav']]
        up = (b.get('order') or o.get('direction', 'desc')) == 'asc'
        got.sort(key=lambda a: (a['at'], a['id']), reverse=not up)
        n = b.get('size', 250)
        at = int(base64.b64decode(b['cursor']).decode()) if 'cursor' in b else (b.get('page', 1) - 1) * n
        more = at + n < len(got)
        page = got[at: at + n]
        res = {'count': len(page), 'items': [asset_json(a) for a in page], 'nextPage': str(at // n + 2) if more and not set(b) & set(new) else None}
        if v >= (3, 2, 0):
            res['nextCursor'] = base64.b64encode(str(at + n).encode()).decode() if more and set(b) & set(new) else None
        else:
            res.update(total=len(page), facets=[])
        out = {'assets': res}
        if v[0] < 4:
            out['albums'] = {'total': 0, 'count': 0, 'items': [], 'facets': []}
        return 200, out

    # ---- for the checks ---------------------------------------------------------------

    def fake(self, method, what):
        global W
        with lock:
            if what == 'state':
                return self.reply(200, {'assets': [{k: v for k, v in a.items() if k != 'jpeg'} for a in W.assets.values() if not a.get('made')],
                                        'photos': sum(bool(a.get('made')) for a in W.assets.values()), 'order': W.order,
                                        'albums': [{'name': a['name'], 'owner': a['owner'], 'assets': a['assets'], 'id': a['id']} for a in W.albums.values()],
                                        'keys': [dict(k, secret=sec) for sec, k in W.keys.items()], 'sessions': len(W.sessions), 'asked': W.asked,
                                        'users': W.users, 'version': W.version})
            b = json.loads(self.raw or b'{}')
            if b.get('reset'):
                W = World(b.get('version', '4.0.1'))
            for k in ('fail', 'version', 'webp', 'asked'):
                if k in b:
                    setattr(W, k, b[k])
            if b.get('photos'):
                W.photos(b['photos'])
            if b.get('drop_album'):
                W.albums = {k: a for k, a in W.albums.items() if a['name'] != b['drop_album']}
            if b.get('drop_keys'):
                W.keys = {}
            return self.reply(200, {})

    def do_GET(self): self.handle_one('GET')
    def do_POST(self): self.handle_one('POST')
    def do_PUT(self): self.handle_one('PUT')
    def do_DELETE(self): self.handle_one('DELETE')


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, client_address):
        pass   # a client that was stopped in the middle: what several checks do


def start(port=0, version='4.0.1'):
    """In a check's own process: the server, on its thread, and its port"""
    global W
    W = World(version)
    srv = Server(('127.0.0.1', port), H)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--port', type=int, default=0)
    ap.add_argument('--version', default='4.0.1')
    args = ap.parse_args()
    server, at = start(args.port, args.version)
    print(f'listening {at}', flush=True)
    while True:
        time.sleep(3600)
