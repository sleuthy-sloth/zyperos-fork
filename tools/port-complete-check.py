#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""tools/port-complete.py on made-up handhelds (make check-port-complete).

A copy of the files it reads gets three handhelds with every part: one with
an image of its own, one another's image carries with its own profile, and one
that comes as a row of the installer's Board list alone and wears another's
profile, as the R36H Pro Max does. The copy passes. Then each part is taken
away from each of them in turn, and the check must fail, name that handheld
and that part and nothing else, and name a file the guide's Where cell does.
Last, the lists themselves: a board no handheld has, a gap a new handheld
gives itself, a gap that is closed, a handheld that is coming and then comes, a guide row with no look and a look with
no row, a longer name read as a shorter one, another's model under a new name.
"""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import re
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('port_complete', ROOT / 'tools' / 'port-complete.py')
port = importlib.util.module_from_spec(spec)
spec.loader.exec_module(port)

COPY = ['README.md', 'config/handhelds', 'config/devices', 'config/family-boards', 'config/port-gaps', 'docs/porting.md',
        'docs/guide.md', 'docs/devices/*.md', 'site/devices.json', 'site/llms.txt', 'site/handhelds/*.html',
        'site/blog/**/*.html', 'site/og/*/*.jpg', 'src/device/*_profile.c', 'src/device/*_model.c', 'src/device/*_build.c',
        'sd/*/device.sh', 'res/readme/*.png', 'res/readme/*/systems.png', 'design/handhelds/models/*',
        'tools/build-*-model.py', 'design/tools/build-*-model.py', 'installer/ui/app.js', 'installer/src-tauri/src/*.rs',
        'android/app/src/main/assets/installer-data.json', 'plastron/buildroot/package/usbdrive/src/inquiry.h']
PICTURES = ('.glb', '-poster.webp', '-thumb.png', '-music.png')
# id: (its line in config/handhelds, the profile it wears, its name)
MADE_UP = {'testone': ('testone', 'testone', 'Test One'),
           'testtwo': ('testtwo r36s', 'testtwo', 'Test Two'),
           'testtwopro': (None, 'r46h', 'Test Two Pro')}
fails = 0


def edit(root, path, change):
    p = root / path
    text = p.read_text(encoding='utf-8')
    new = change(text)
    assert new != text, f'{path}: the change changed nothing'
    p.write_text(new, encoding='utf-8')


def put(root, path, data):
    (root / path).parent.mkdir(parents=True, exist_ok=True)
    (root / path).write_bytes(data if isinstance(data, bytes) else data.encode())


def after(mark, more):
    """Puts more behind the first mark of a text"""
    def change(text):
        assert mark in text, mark
        return text.replace(mark, mark + more, 1)
    return change


def write_android(root):
    """make installer-data, in the copy"""
    put(root, 'android/app/src/main/assets/installer-data.json', port.tool(root, 'installer-data').text())


def make(root):
    """The copy, with each made-up handheld whole"""
    for pattern in COPY:
        got = list(ROOT.glob(pattern))
        assert got, pattern
        for p in got:
            to = root / p.relative_to(ROOT)
            to.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(p, to)
    for id, (line, profile, name) in MADE_UP.items():
        if line:
            edit(root, 'config/handhelds', lambda s: s + line + '\n')
            put(root, f'src/device/{id}_profile.c', f'\t.name = "{name}",\n\t.boot_label = "TESTBOOT",\n')
            put(root, f'src/device/{id}_model.c', '/* its drawing */\n')
        for end in PICTURES:
            put(root, f'design/handhelds/models/{id}{end}', f'{id}{end}')
        put(root, f'tools/build-{id}-model.py', '# its model\n')
        page = name.lower().replace(' ', '-')
        put(root, f'site/handhelds/{page}.html', f'name: {name}\nshort: {name}\n---\n<p>It.</p>\n')
        for card in port.cards(page):
            put(root, card, 'a picture')
        put(root, f'site/blog/drafts/{id}.html', f'<p>And the {name}.</p>\n')
        edit(root, 'README.md', lambda s: re.sub(r'(The handhelds\n.*?)(</table>)', rf'\1<td><b>{name}</b></td>\n\2', s,
                                                 count=1, flags=re.S))
        edit(root, 'docs/guide.md', lambda s: s + f'\n## The {name}\n')
        edit(root, 'site/llms.txt', after('## Hardware notes\n', f'- {name}: made up.\n'))
    put(root, 'src/device/testone_build.c', '/* its build */\n')
    put(root, 'sd/testone/device.sh', '# its script\n')
    put(root, 'res/readme/testone/systems.png', 'a picture')
    put(root, 'docs/devices/testone.md', '# The Test One\n')
    edit(root, 'docs/devices/r36s.md', lambda s: s + '\n### The Test Two\n\n### The Test Two Pro\n')
    sites(root, lambda rows: rows.append({'id': 'testone', 'name': 'Test One', 'short': 'Test One', 'captures': 'testone',
                                          'model': {'glb': 'models/testone.glb'}}))
    sites(root, lambda rows: r36s(rows)['home'].update(line=r36s(rows)['home']['line'] + ', Test Two, Test Two Pro'))
    # The G350's rows in the desktop installer, again under the new one's id
    edit(root, 'installer/src-tauri/src/cards.rs',
         lambda s: re.sub(r'(    Spec \{\s*id: ")g350(".*?\n    \},\n)', r'\1g350\2\1testone\2', s, count=1, flags=re.S))
    edit(root, 'installer/ui/app.js', lambda s: re.sub(r'(\t\{"id": ")g350(".*?\},\n)', r'\1g350\2\1testone\2', s, count=1))
    edit(root, 'installer/src-tauri/src/r36s.rs', lambda s: re.sub(
        r'(BOARDS: \[Board; \d+\] = \[\n)',
        r'\1    carried("hl-two", "HL-TWO", "4", "testtwo"),\n'
        r'    carried_parts("hl-two-pro", "HL-TWO-PRO (Test Two Pro)", "r46h", "r46h", "r46h"),\n', s))
    edit(root, 'config/family-boards', lambda s: s + 'handheld testtwopro r46h Test Two Pro\n'
                                                     'testtwo hl-two\ntesttwopro hl-two-pro\n')
    write_android(root)


def r36s(rows):
    return next(r for r in rows if r['id'] == 'r36s')


def sites(root, change):
    def do(text):
        data = json.loads(text)
        change(data['devices'])
        return json.dumps(data, ensure_ascii=False)
    edit(root, 'site/devices.json', do)


def drop(*paths):
    return lambda root, id: [(root / p.format(id=id, page=MADE_UP[id][2].lower().replace(' ', '-'))).unlink()
                             for p in paths]


def drop_cards(which):
    """The pictures for links of some of the languages"""
    return lambda root, id: [(root / p).unlink() for p in port.cards(MADE_UP[id][2].lower().replace(' ', '-'))[which]]


def drop_name(path):
    """The handheld's own line out of a text"""
    def do(root, id):
        name = MADE_UP[id][2]
        edit(root, path, lambda s: re.sub(r'(?m)^.*\bTest %s\b(?! Pro).*\n' % re.escape(name[5:]), '', s))
    return do


def drop_place(root, id):
    sites(root, lambda rows: r36s(rows)['home'].update(
        line=re.sub(re.escape(MADE_UP[id][2]) + r'(?! Pro)', 'and', r36s(rows)['home']['line'])))


def drop_row(root, id):
    sites(root, lambda rows: rows.remove(next(r for r in rows if r['id'] == id)))


def drop_notes(root, id):
    if id == 'testone':
        (root / 'docs/devices/testone.md').unlink()
    else:
        drop_name('docs/devices/r36s.md')(root, id)


def drop_button(root, id):
    if id == 'testone':
        edit(root, 'installer/ui/app.js', lambda s: re.sub(r'\t\{"id": "testone".*\n', '', s))
    else:
        drop_boards(root, id)


def drop_card(root, id):
    if id == 'testone':
        edit(root, 'installer/src-tauri/src/cards.rs',
             lambda s: re.sub(r'    Spec \{\s*id: "testone".*?\n    \},\n', '', s, flags=re.S))
    else:
        drop_boards(root, id)


def drop_boards(root, id):
    edit(root, 'installer/src-tauri/src/r36s.rs', lambda s: re.sub(r'    carried\w*\("%s".*\n' % BOARD[id], '', s))
    edit(root, 'config/family-boards', lambda s: s.replace(f'{id} {BOARD[id]}\n', ''))


def drop_android(root, id):
    def do(text):
        data = json.loads(text)
        data['handhelds'] = [h for h in data['handhelds'] if h['id'] != id]
        data['r36s']['boards'] = [b for b in data['r36s']['boards'] if b['id'] != BOARD.get(id)]
        return json.dumps(data)
    edit(root, 'android/app/src/main/assets/installer-data.json', do)


BOARD = {'testtwo': 'hl-two', 'testtwopro': 'hl-two-pro'}
MODEL = [f'design/handhelds/models/{{id}}{end}' for end in PICTURES]
# Each part taken away: every way it can be missing
WITHOUT = {
    'profile': [drop('src/device/{id}_profile.c')],
    'drawing': [drop('src/device/{id}_model.c')],
    'build': [drop('src/device/{id}_build.c'), drop('sd/{id}/device.sh')],
    'model': [drop(p) for p in MODEL + ['tools/build-{id}-model.py']] + [drop(*MODEL)],
    'page': [drop('site/handhelds/{page}.html')],
    'card': [drop_cards(slice(None)), drop_cards(slice(0, 1)), drop_cards(slice(-1, None))],
    'row': [drop_row, drop('res/readme/{id}/systems.png')],
    'place': [drop_place],
    'readme': [drop_name('README.md')],
    'guide': [drop_name('docs/guide.md')],
    'blog': [drop('site/blog/drafts/{id}.html')],
    'llms': [drop_name('site/llms.txt')],
    'notes': [drop_notes],
    'installer': [drop_button, drop_card],
    'android': [drop_android],
}


def run(root):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        rc = port.check(root)
    return rc, out.getvalue()


def fail(what, out=''):
    global fails
    fails += 1
    print(f'FAIL port-complete-check: {what}')
    if out:
        print('    ' + out.replace('\n', '\n    '))


def missing(out):
    """{handheld: its missing parts} as the check said them"""
    got, id = {}, None
    for line in out.splitlines():
        m = re.match(r'FAIL .* \((\w+)\) is not a complete port yet', line)
        id = m.group(1) if m else id
        m = re.match(r'  - (\w+): ', line)
        if m:
            got.setdefault(id, set()).add(m.group(1))
    return got


class Kept:
    """The whole copy, so what a case changes is put back after it"""

    def __init__(self, root):
        self.root = root
        self.data = {p: p.read_bytes() for p in root.rglob('*') if p.is_file()}
        self.stat = {p: self.at(p) for p in self.data}

    @staticmethod
    def at(p):
        s = p.stat()
        return s.st_size, s.st_mtime_ns

    @contextlib.contextmanager
    def case(self):
        yield
        now = {p for p in self.root.rglob('*') if p.is_file()}
        for p in now - self.data.keys():
            p.unlink()
        for p, data in self.data.items():
            if p not in now or self.at(p) != self.stat[p]:
                p.write_bytes(data)
                self.stat[p] = self.at(p)


def wheres():
    """The paths each part's Where cell names in the guide"""
    text = port.section((ROOT / port.GUIDE).read_text(encoding='utf-8'), port.HEADING)
    return {m.group(1): re.findall(r'`([^`]+)`', m.group(2))
            for m in re.finditer(r'(?m)^\| `(\w+)` \| .*? \| (.*?) \| [^|]* \|$', text)}


def parts_cases(root, kept):
    n, where = 0, wheres()
    for part in port.PARTS:
        if part not in WITHOUT:
            fail(f'no case takes {part} away: add it to WITHOUT')
    for id, (line, profile, name) in MADE_UP.items():
        own = line == id
        for part, ways in WITHOUT.items():
            if (part in ('build', 'row') and not own) or (part == 'place' and own) or (
                    part in ('profile', 'drawing') and profile != id):
                continue
            for way in ways:
                with kept.case():
                    way(root, id)
                    rc, out = run(root)
                n += 1
                got = missing(out)
                # With no boards of its own, the Android data has none of its
                want = {part, 'android'} if part == 'installer' and not own else {part}
                if rc != 1 or got != {id: want} or 'draft' not in out:
                    fail(f'{name} with no {part}: wanted that part alone, got {got or "nothing"} (exit {rc})', out)
                    continue
                paths = [w.replace('<id>', id).replace('<profile>', profile).replace('<image>', 'r36s')
                         .replace('<page>', name.lower().replace(' ', '-')) for w in where[part]]
                paths = [p.replace('<language>', lang['dir'] or 'en') for p in paths for lang in port.languages()]
                if not any(p.rstrip('/') in out for p in paths):
                    fail(f'{name} with no {part}: the message names none of the guide\'s {paths}', out)
                if way is WITHOUT['model'][-1] and not all(p in out for p in paths[:4]):
                    fail(f'{name} with no model: not every file of the guide\'s row said', out)
    return n


def list_cases(root, kept):
    """(what, the change, words the message has)"""
    cases = [
        ('a board of no handheld', lambda: edit(root, 'config/family-boards', lambda s: s.replace('testtwopro hl-two-pro\n', '')),
         'hl-two-pro ("HL-TWO-PRO (Test Two Pro)") is a new row'),
        ('a board that is gone', lambda: edit(root, 'config/family-boards', lambda s: s + 'testtwo hl-gone\n'),
         'hl-gone is not a row'),
        ('a board on two lines', lambda: edit(root, 'config/family-boards', lambda s: s + 'r36s hl-two\n'),
         "hl-two is on testtwo's line already"),
        ('a board whose card names another profile', lambda: edit(
            root, 'config/family-boards', lambda s: s.replace('testtwo hl-two\n', 'r36h hl-two\n')),
         'zy_handheld=testtwo, and r36h wears'),
        ('a gap a new handheld gives itself', lambda: (
            (root / 'design/handhelds/models/testtwo.glb').unlink(),
            edit(root, 'config/port-gaps', lambda s: s + 'testtwo model it comes later\n')), "maintainer's word"),
        ('a gap with no reason', lambda: edit(root, 'config/port-gaps', lambda s: s + 'r36h page\n'), 'why it is missing'),
        ('a gap that is closed', lambda: put(root, 'docs/devices/brick.md', '# The Brick\n'),
         'brick has its notes now: take its line out'),
        ('a guide row nothing looks for', lambda: edit(root, port.GUIDE, after(
            '|---|---|---|---|\n', '| `box` | its box | `box/` | every handheld |\n')), 'no part_box'),
        ('a part with no guide row', lambda: edit(root, port.GUIDE, lambda s: re.sub(r'\| `llms` .*\n', '', s)),
         'no row for `llms`'),
        ("another's model under its name", lambda: shutil.copyfile(
            root / 'design/handhelds/models/r36s.glb', root / 'design/handhelds/models/testtwo.glb'), 'a copy of r36s.glb'),
    ]
    for what, change, words in cases:
        with kept.case():
            change()
            rc, out = run(root)
        if rc != 1 or words not in out:
            fail(f'{what}: wanted a failure that says "{words}" (exit {rc})', out)
    # A "coming" handheld: what it lacks is said and fails nothing, a new one
    # needs the maintainer's word, and one that has come is asked for it all
    coming = lambda s: s.replace('handheld testtwopro', 'coming testtwopro')
    with kept.case():
        (root / 'design/handhelds/models/testtwopro.glb').unlink()
        edit(root, 'config/family-boards', coming)
        rc, out = run(root)
        if rc != 1 or 'testtwopro is a new "coming" line' not in out or missing(out):
            fail(f'a "coming" line a new handheld gives itself: wanted that alone (exit {rc})', out)
        port.COMING.add('testtwopro')
        rc, out = run(root)
        if rc or 'Test Two Pro (testtwopro) is coming, and its own pull request brings: model\n' not in out:
            fail(f'a coming handheld with no model should pass and say so (exit {rc})', out)
        edit(root, 'config/handhelds', lambda s: s + 'testtwopro r36s\n')
        put(root, 'src/device/testtwopro_profile.c', '\t.name = "Test Two Pro",\n')
        put(root, 'src/device/testtwopro_model.c', '/* its drawing */\n')
        edit(root, 'installer/src-tauri/src/r36s.rs', lambda s: s.replace(
            '"HL-TWO-PRO (Test Two Pro)", "r46h", "r46h"', '"HL-TWO-PRO (Test Two Pro)", "r46h", "testtwopro"'))
        write_android(root)
        rc, out = run(root)
        if rc != 1 or missing(out) != {'testtwopro': {'model'}}:
            fail(f'one that has come with no model: wanted its model alone (exit {rc})', out)
        put(root, 'design/handhelds/models/testtwopro.glb', 'its model')
        rc, out = run(root)
        if rc or 'testtwopro has come' not in out:
            fail(f'one that has come whole should pass, its line still there (exit {rc})', out)
        port.COMING.discard('testtwopro')
    # A gap an older handheld had, closed with its line out, passes
    with kept.case():
        put(root, 'docs/devices/brick.md', '# The Brick\n')
        edit(root, 'config/port-gaps', lambda s: re.sub(r'(?m)^brick .*\n', '', s))
        rc, out = run(root)
    if rc:
        fail('a closed gap with its line out should pass', out)
    return len(cases) + 5


def main():
    with tempfile.TemporaryDirectory(prefix='zyperos-port-') as tmp:
        root = Path(tmp)
        make(root)
        rc, out = run(root)
        if rc:
            fail('three made-up handhelds with every part should pass', out)
            return 1
        kept = Kept(root)
        n = parts_cases(root, kept) + list_cases(root, kept)
    if fails:
        return 1
    print(f'ok: a made-up handheld of each kind passes whole, and {n} cases with a part taken away or a list wrong each say '
          'what it is')
    return 0


if __name__ == '__main__':
    sys.exit(main())
