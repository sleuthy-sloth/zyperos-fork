#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every handheld is a complete port: its drawing, its 3D model, its page,
its line in the README and the rest, not its board and panel alone.

    python3 tools/port-complete.py          what is missing (make
                                            check-port-complete)
    python3 tools/port-complete.py --list   every handheld, what it is and
                                            which parts it has

The parts are the rows of docs/porting.md's table "What a complete port has":
this reads each row's key, what the part is and which handhelds it is for,
and PARTS below says how each key is looked for. A row with no look, or a
look with no row, fails, and port-complete-check.py holds each row's Where to
the files the look asks for, so the guide and the check say the same.

The handhelds are:
  - config/handhelds' (tools/handhelds.py): one with an image of its own, or
    one another's image carries, with a profile of its own;
  - config/family-boards' "handheld" lines: one that starts another's image
    with that one's profile (the R36XX), which config/handhelds cannot know.
config/family-boards also says which handheld each row of the installer's
Board list is, and a row it does not name fails: that is how a handheld that
comes as a panel and a board file alone is seen. A "coming" line there is one
whose board is in and whose parts follow in a pull request of their own: what
it lacks is said, and fails nothing, until config/handhelds has it. From then
on it is asked for every part, as any other.

config/port-gaps lists what the handhelds from before this check still lack.
A part found that is listed there fails until its line is out, and a line that
is not one of BEFORE fails, so the list only gets shorter.

tools/port-complete-check.py tries all of it on made-up handhelds.
"""
import importlib.util
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
GUIDE = 'docs/porting.md'
HEADING = 'What a complete port has'
FAMILY = 'config/family-boards'
GAPS = 'config/port-gaps'
MODELS = 'design/handhelds/models'

# The parts main lacked when this check came (2026-12-23): the only ones
# config/port-gaps may name. It is not a second list to keep: nothing is taken
# out of it as the gaps close. A new handheld goes in here, and in
# config/port-gaps, only with the maintainer's word in its pull request.
BEFORE = {
    'pixel2': 'notes',
    'brick': 'notes',
    'rg35xxsp': 'llms',
    'r36splus': 'model',
    'r36h': 'model',
    'r46h': 'model',
    'r36xx': 'model',
    'k36': 'model place readme guide',
    'r36ultra': 'model place readme',
}
# The handhelds a "coming" line of config/family-boards may name, with the
# maintainer's word as well. The R36H Pro Max's board and panel were merged
# first; its profile, model, page and the rest follow together.
COMING = {'r36hpromax'}

FOR = {'every handheld': lambda h: True, 'its own image': lambda h: h.own, "another's image": lambda h: not h.own}
HELP = f"""
A pull request can open as a draft with parts missing: say which in it. We are
glad to help, with the 3D model and the page most of all: ask in the pull
request or on the ZyperOS Discord (https://discord.gg/Ust8sE22Tm).
{GUIDE}, "{HEADING}", says what each part is."""


class Bad(Exception):
    """A list this cannot read, and what to do about it"""


class Handheld:
    def __init__(self, id, image, profile, name):
        self.id, self.image, self.profile, self.name = id, image, profile, name
        self.own = id == image
        self.coming = False # its parts follow in a pull request of their own
        self.short = name
        self.page = None    # its page's name in site/handhelds/
        self.row = None     # its row in site/devices.json
        self.boards = []    # its rows in the installer's Board list

    def slug(self):
        """What its page would be called: "TrimUI Brick Pro" is trimui-brick-pro"""
        return re.sub(r'[^a-z0-9]+', '-', self.name.lower()).strip('-')


def tool(root, name):
    """A tool of this repository, reading root's files"""
    spec = importlib.util.spec_from_file_location(name.replace('-', '_'), ROOT / 'tools' / f'{name}.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    mod.ROOT = root
    return mod


def site_build():
    """The site's build: where it looks for a page's files (mk/blog.py), and
    its languages (mk/site_i18n.py)"""
    if str(ROOT / 'mk') not in sys.path:
        sys.path.insert(0, str(ROOT / 'mk'))
    import blog
    import site_i18n
    return blog, site_i18n


def languages():
    return site_build()[1].LANGS


def cards(page):
    """The picture a link to a page shows, in every language"""
    return ['site' + site_build()[0].og_file(page, lang['dir']) for lang in languages()]


def words(path):
    """(line number, words) of each line of a list, its comments out"""
    for n, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        got = line.split('#', 1)[0].split()
        if got:
            yield n, got


def section(text, heading):
    """A page's text under the "## " heading that ends in these words"""
    m = re.search(r'^## [^\n]*%s[ ]*$(.*?)(?=^## |\Z)' % re.escape(heading), text, re.M | re.S)
    return m.group(1) if m else ''


class Tree:
    """The repository, or a made-up one, and its handhelds"""

    def __init__(self, root):
        self.root = root
        self.problems = []
        self.notes = []     # what is said and fails nothing
        self.seen = {}      # the handhelds each text names, looked for once
        self.models = [(p, p.suffix, p.stat().st_size) for p in sorted((root / MODELS).iterdir())]
        handhelds = tool(root, 'handhelds')
        rows, errors = handhelds.read_carried(root / 'config' / 'handhelds')
        if errors:
            raise Bad('\n'.join(errors))
        self.all = {}
        for id, image in rows:
            self.all[id] = Handheld(id, image, id, self.profile_name(id))
        installer = tool(root, 'installer-data')
        try:
            desktop = installer.one(r'pub static DEVICES: [^=]+= \[(.*?)\n\];', self.read(f'{installer.SRC}/cards.rs'),
                                    "cards.rs's DEVICES")
            self.buttons = (set(re.findall(r'^    Spec \{\s*id: "([a-z0-9]+)"', desktop, re.M))
                            & {d['id'] for d in installer.page('devices')})
            board_rows = installer.r36s()['boards']
        except SystemExit as e:
            raise Bad(str(e)) from None
        self.family(board_rows)
        self.android = json.loads(self.read(installer.OUT))
        self.site()

    def read(self, path):
        return (self.root / path).read_text(encoding='utf-8')

    def has(self, path):
        """A file that is there and holds something"""
        p = self.root / path
        return p.is_file() and p.stat().st_size > 0

    def profile_name(self, id):
        path = f'src/device/{id}_profile.c'
        m = re.search(r'^\s*\.name = "([^"]+)"', self.read(path), re.M) if self.has(path) else None
        return m.group(1) if m else id

    def family(self, board_rows):
        """config/family-boards: the handhelds that wear another's profile,
        and which handheld each row of the Board list is"""
        boards = {b['id']: b for b in board_rows if b['group'] != 'panel'}
        owner = {}
        for n, got in words(self.root / FAMILY):
            where = f'{FAMILY}:{n}'
            if got[0] in ('handheld', 'coming'):
                if len(got) < 4 or not re.fullmatch(r'[a-z][a-z0-9]*', got[1]):
                    raise Bad(f'{where}: a {got[0]} line is "{got[0]} <id> <the profile it wears> <its name>"')
                id, profile = got[1:3]
                coming = got[0] == 'coming'
                if coming and id not in COMING:
                    self.problems.append(f"{where}: {id} is a new \"coming\" line. A handheld joins main complete, so open "
                                         "the pull request as a draft while parts have to wait. A line here needs the "
                                         "maintainer's word.")
                if coming and id in self.all:
                    self.notes.append(f'{id} has come: its "coming" line in {FAMILY} can go')
                    continue
                if id in self.all:
                    raise Bad(f'{where}: {id} is a handheld already')
                if profile not in self.all or self.all[profile].profile != profile:
                    raise Bad(f'{where}: {profile} is not a handheld of config/handhelds, whose profile {id} can wear')
                self.all[id] = Handheld(id, self.all[profile].image, profile, ' '.join(got[3:]))
                self.all[id].coming = coming
                continue
            h = self.all.get(got[0])
            if not h:
                raise Bad(f'{where}: {got[0]} is no handheld of config/handhelds, nor of a line above it')
            for b in got[1:]:
                if b not in boards:
                    raise Bad(f"{where}: {b} is not a row of the installer's Board list (r36s.rs, BOARDS)")
                if b in owner:
                    raise Bad(f'{where}: {b} is on {owner[b]}\'s line already')
                worn = boards[b]['handheld']
                if worn and worn != h.profile:
                    raise Bad(f"{where}: {b}'s card says zy_handheld={worn}, and {h.id} wears {h.profile}'s profile")
                owner[b] = h.id
                h.boards.append(b)
        for b in boards.values():
            if b['id'] not in owner:
                self.problems.append(
                    f"{b['id']} (\"{b['name']}\") is a new row of the installer's Board list, and {FAMILY} does not "
                    "say which handheld it is. A panel, a revision or a clone board of a handheld that is there goes "
                    "on that one's line. A handheld with a case and a name of its own gets its own lines, and its "
                    "own model, page and the rest.")

    def site(self):
        """Each handheld's row on the site and its page, by its id or name"""
        self.rows = json.loads(self.read('site/devices.json'))['devices']
        for r in self.rows:
            if r['id'] in self.all:
                h = self.all[r['id']]
                h.row, h.short = r, r.get('short', h.name)
        by_name = {h.name: h for h in self.all.values()}
        for path in sorted((self.root / 'site' / 'handhelds').glob('*.html')):
            keys = dict(re.findall(r'^(\w+): *(.*?) *$', path.read_text(encoding='utf-8').split('\n---', 1)[0], re.M))
            h = self.all.get(keys['device']) if 'device' in keys else by_name.get(keys.get('name'))
            if h:
                h.page = path.stem
        names = {n: h.id for h in self.all.values() for n in (h.short, h.name)}
        # The longest first, so "R36S Plus" is not the R36S, nor "R36H Pro Max" the R36H
        self.names = names
        self.name_rx = re.compile(r'(?<![\w-])(?:%s)(?![\w-])' % '|'.join(
            re.escape(n).replace(r'\ ', r'\s+') for n in sorted(names, key=len, reverse=True)))

    def named(self, text):
        """The handhelds a text names"""
        if text not in self.seen:
            self.seen[text] = {self.names[' '.join(m.group().split())] for m in self.name_rx.finditer(text)}
        return self.seen[text]


# How each part of the guide's table is looked for: what is missing of it, a
# list of words for the message, empty when the port has it.

def files(t, *paths):
    return [p for p in paths if not t.has(p)]


def part_profile(t, h):
    return files(t, f'src/device/{h.profile}_profile.c')


def part_drawing(t, h):
    return files(t, f'src/device/{h.profile}_model.c')


def part_build(t, h):
    return files(t, f'src/device/{h.id}_build.c', f'sd/{h.id}/device.sh')


def part_model(t, h):
    # Where the site's row says, for a handheld that has one
    named = (h.row or {}).get('model', {})
    own = [f'design/handhelds/{named[k]}' if k in named else f'{MODELS}/{h.id}{end}'
           for k, end in (('glb', '.glb'), ('poster', '-poster.webp'), ('thumb', '-thumb.png'), ('music', '-music.png'))]
    out = files(t, *own)
    # Another handheld's files under this one's name are not its model
    for p in own:
        if p not in out:
            mine = t.root / p
            for q, suffix, size in t.models:
                if suffix == mine.suffix and size == mine.stat().st_size and q != mine and q.read_bytes() == mine.read_bytes():
                    out.append(f'{p} (it is a copy of {q.name})')
                    break
    script = f'build-{h.id}-model.py'
    if not t.has(f'tools/{script}') and not t.has(f'design/tools/{script}'):
        out.append(f'tools/{script}')
    return out


def part_page(t, h):
    return [] if h.page else [f'site/handhelds/{h.slug()}.html, with "device: {h.id}" (a row in site/devices.json) or '
                              f'"name: {h.name}"']


def part_card(t, h):
    return files(t, *cards(h.page or h.slug()))


def part_row(t, h):
    if not h.row:
        return [f'a row with "id": "{h.id}" in site/devices.json']
    shots = 'res/readme/' + h.row.get('captures', h.id)
    return [] if any((t.root / shots).glob('*.png')) else [f'its screenshots in {shots}/']


def part_place(t, h):
    if h.row or any(h.id in t.named(r.get('home', {}).get('line', '')) for r in t.rows):
        return []
    return [f'a row in site/devices.json, or "{h.short}" in the "home" line of the handheld it sits with']


def says(t, h, text, where):
    return [] if h.id in t.named(text) else [f'"{h.short}" {where}']


def part_readme(t, h):
    cells = '\n'.join(line for line in section(t.read('README.md'), 'The handhelds').splitlines() if '<td' in line)
    return says(t, h, cells, 'in README.md\'s table under "The handhelds"')


def part_guide(t, h):
    return says(t, h, t.read('docs/guide.md'), 'in docs/guide.md')


def part_blog(t, h):
    posts = (t.root / 'site' / 'blog').glob('**/*.html')
    return [] if any(h.id in t.named(p.read_text(encoding='utf-8')) for p in posts) else [f'"{h.short}" in a post of site/blog/, or in a draft in site/blog/drafts/']


def part_llms(t, h):
    return says(t, h, section(t.read('site/llms.txt'), 'Hardware notes'), 'under "Hardware notes" in site/llms.txt')


def part_notes(t, h):
    if t.has(f'docs/devices/{h.id}.md'):
        return []
    page = f'docs/devices/{h.image}.md'
    if h.own or not t.has(page):
        return [f'docs/devices/{h.id}.md']
    heads = '\n'.join(re.findall(r'^#+ .*$', t.read(page), re.M))
    return says(t, h, heads, f'in a heading of {page}, or docs/devices/{h.id}.md')


def part_installer(t, h):
    if h.id in t.buttons or (h.boards and not h.own):
        return []
    return [f'a row of DEVICES in installer/src-tauri/src/cards.rs and in installer/ui/app.js'
            + ('' if h.own else f", or its boards in r36s.rs and on a line of {FAMILY}")]


def part_android(t, h):
    buttons = {d['id'] for d in t.android['handhelds']}
    boards = {b['id'] for b in t.android['r36s']['boards']}
    if h.id in buttons or (h.boards and not h.own and boards.issuperset(h.boards)):
        return []
    return ['android/app/src/main/assets/installer-data.json without it: run make installer-data']


PARTS = {k[len('part_'):]: f for k, f in list(globals().items()) if k.startswith('part_')}


def table(t):
    """The guide's table: {key: (what it is, which handhelds it is for)}"""
    rows = {}
    for line in section(t.read(GUIDE), HEADING).splitlines():
        cells = [c.strip() for c in line.strip().strip('|').split('|')]
        m = re.fullmatch(r'`([a-z]+)`', cells[0])
        if not line.startswith('|') or not m:
            continue
        if len(cells) != 4 or cells[3] not in FOR:
            raise Bad(f'{GUIDE}, "{HEADING}": {cells[0]}\'s row has four cells, and the last says which handhelds it '
                      f'is for: {", ".join(FOR)}')
        if m.group(1) in rows:
            raise Bad(f'{GUIDE}, "{HEADING}": {cells[0]} twice')
        rows[m.group(1)] = cells[1], FOR[cells[3]]
    for k in PARTS.keys() - rows.keys():
        raise Bad(f'{GUIDE}, "{HEADING}": no row for `{k}`, which tools/port-complete.py looks for')
    for k in rows.keys() - PARTS.keys():
        raise Bad(f'{GUIDE}, "{HEADING}": `{k}` has a row, and tools/port-complete.py has no part_{k} that looks for it')
    return rows


def gaps(t, parts):
    """config/port-gaps: the (handheld, part) pairs known to be missing"""
    out = set()
    for n, line in enumerate(t.read(GAPS).splitlines(), 1):
        if not line.strip() or line.startswith('#'):
            continue
        got, where = line.split(None, 2), f'{GAPS}:{n}'
        if len(got) < 3:
            raise Bad(f'{where}: a line is a handheld\'s id, the part, and why it is missing')
        id, part = got[:2]
        if id not in t.all or part not in parts or not parts[part][1](t.all[id]):
            raise Bad(f'{where}: {id} {part}: no such handheld, or no such part for it')
        if (id, part) in out:
            raise Bad(f'{where}: {id} {part} twice')
        if part not in BEFORE.get(id, '').split():
            t.problems.append(f"{where}: {id} {part} is a new gap. This list only gets shorter: it holds what was "
                              "missing before the check came. Leave the line out, and open the pull request as a "
                              "draft if the part has to wait. A new line needs the maintainer's word.")
        out.add((id, part))
    return out


def check(root=ROOT, show=False):
    """0 when every handheld is complete but for the known gaps; prints"""
    try:
        t = Tree(root)
        parts = table(t)
        known = gaps(t, parts)
    except Bad as e:
        print(f'FAIL {e}')
        return 1
    lacking, closed = {}, []
    for h in t.all.values():
        have = []
        # Its profile says its name, and most parts are looked for by it
        nameless = bool(PARTS['profile'](t, h))
        for part, (what, fits) in parts.items():
            if not fits(h) or (nameless and part != 'profile'):
                continue
            missing = PARTS[part](t, h)
            if not missing:
                have.append(part)
                if (h.id, part) in known:
                    closed.append((h.id, part))
            elif (h.id, part) not in known:
                lacking.setdefault(h.id, []).append((part, what, missing))
        if show:
            kind = 'its own image' if h.own else f"{h.image}'s image" + ('' if h.profile == h.id else f", {h.profile}'s profile")
            print(f'{h.id} ({h.name}; {kind}{", coming" * h.coming}): {" ".join(have)}')
        if h.coming:
            later = [part for part, _, _ in lacking.pop(h.id, [])]
            t.notes.append(f'{h.name} ({h.id}) is coming, and its own pull request brings: {" ".join(later)}' if later else
                           f'{h.id} lacks nothing now: its line in {FAMILY} can say "handheld"')
    for p in t.problems:
        print(f'FAIL {p}')
    for id, part in closed:
        print(f'FAIL {id} has its {part} now: take its line out of {GAPS}, so it stays')
    for id, lacks in lacking.items():
        print(f'FAIL {t.all[id].name} ({id}) is not a complete port yet: {len(lacks)} part{"s" * (len(lacks) > 1)} missing')
        for part, what, missing in lacks:
            print(f'  - {part}: {what}')
            for m in missing:
                print(f'      missing: {m}')
            if part == 'profile':
                print('      The rest is looked for by the name its profile gives it, so start there.')
    if lacking or t.problems:
        print(HELP)
    if lacking or t.problems or closed:
        return 1
    print(f'ok: {sum(not h.coming for h in t.all.values())} handhelds, each with the {len(parts)} parts of a complete port that are for it, but for '
          f'{len(known)} known gaps ({GAPS})')
    for note in t.notes:
        print(f'note: {note}')
    return 0


def main(argv):
    if argv[1:] not in ([], ['--list']):
        print(__doc__)
        return 2
    return check(show=argv[1:] == ['--list'])


if __name__ == '__main__':
    sys.exit(main(sys.argv))
