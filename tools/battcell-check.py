#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The battery in the top bar with its charge in it, and the time left
beside it (DESIGN.md 11.12, 2026-12-11), from the launcher as every handheld.

    make check-battcell

MENU > Battery Icon has four values: Bars, the mark alone; Percentage, the
charge written inside the mark (the default on a new card); Time Left, the
time written left of the mark; Both, the two at once. This shoots the real
launcher (--shot, --status) as each handheld in tools/handhelds.py, in both
themes, and holds what the top bar draws:

  - the charge is inside the mark and nowhere else: against Bars, only the
    mark's own 55 units change, so no percentage is written beside it, on
    the home, over MENU and over a paused game;
  - its digits are cut out of the fill: the ground shows through them over
    the filled part, and past the fill's end they are in the mark's ink;
  - the mark grows for 100 (GROW units, the marks before it with it), not for 99;
  - on the cable the bolt stands beside the mark, in accent-ink, and nothing
    is cut out of the mark's outline;
  - at 10% and under off the cable all of it is in warning: no text-soft;
  - the time is short ("2h 15m", "45m", "3h"), the time to full on the
    cable, "On hold" and "Charged" there, and nothing before a time comes or
    where none can: then the corner is Bars' (or Percentage's), pixel for
    pixel;
  - Both is Percentage's mark and Time Left's words together;
  - a new card starts on Percentage, a saved Bars stays Bars, and Left and
    Right go round Bars, Percentage, Time Left and Both, saved;
  - what stands left of the battery glides to its new place in move on the
    out curve when the time comes or changes width, the battery grows for
    100 or the cable comes: frame by frame (--status-from, --glide-at) the
    fan is where the curve puts it, never turning back, 15 clear of the
    next ink on every frame (the words show only as far as their room has
    opened), the bolt fading in with its room, and from move on the corner
    at rest, pixel for pixel.

The words drawn are read from the launcher's own "fit: drawn:" lines
(src/ui.c), so a format is held as written, not as a picture.

    battcell-check.py [--binary PATH]   another launcher (main's, to see it fail)
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'design' / 'tools'))
from handhelds import ids  # noqa: E402
import designdef  # noqa: E402

OUT = ROOT / 'build-native/battcell-check'
# What the cell grows by for 100: the digits' advance and 12 more, over its 50
GROW = 2
BIN = ROOT / 'build-native/zyperos'
# Everything a shot shows that the host would give is fixed: the time and
# the day (--status's 10:08 and date=), the radio, the battery
BASE = '10:08 24h wifi=3 date=2026-11-28'
COLORS = {t: {role: tuple(int(v[i][k:k + 2], 16) for k in (0, 2, 4))
              for role, *v in designdef.COLORS for i in [0 if t == 'light' else 1]}
          for t in designdef.THEMES}

fails = []
_said = threading.local()


def check(cond, what):
    """`what` is said as a failure where cond is false: at once, or into the
    list of the handheld being shot (one thread each)"""
    if not cond:
        out = getattr(_said, 'lines', None)
        if out is None:
            fails.append(what)
            print('  FAIL ' + what)
        else:
            out.append(what)
    return cond


def card(name='card'):
    base = OUT / name
    if base.exists():
        shutil.rmtree(base)
    for d in ('root', 'Roms/NES', 'userdata', 'shared'):
        (base / d).mkdir(parents=True)
    rows = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
            if l.startswith('sys|') and l.split('|')[4] == 'NES']
    (base / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    for g in ('Contra.nes', 'Metroid.nes'):
        (base / 'Roms/NES' / g).write_bytes(b'x')
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(base / 'root'),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf')}
    return base, env


_log = threading.Lock()


def run(env, *args):
    r = subprocess.run([str(BIN), *args], env=env, cwd=ROOT, capture_output=True, text=True)
    with _log, (OUT / 'run.log').open('a') as log:
        log.write(' '.join(args) + '\n' + r.stdout + r.stderr)
    return r


SCREENS = {
    'home': ('--screen', 'systems'),
    # MENU over the home, on Sound's page: its rows are the card's own
    # settings. Not Display's, where Battery Icon's row says the value being
    # compared, nor System's, where Storage reads the host's free space
    # (statvfs of the card's folder), which another program's writes change
    # between two shots; the pixel gate calls such a frame unsteady, and
    # check-flip compares a page with none either
    'menu': ('--screen', 'systems', '--menu', 'UI Sounds'),
    'game': ('--screen', 'games', '--gamemenu', '0'),
}


class Shots:
    """Shots of one handheld in one theme, each once"""

    def __init__(self, env, device, theme):
        self.env, self.device, self.theme, self.seen = env, device, theme, {}

    def take(self, screen, status, *extra):
        key = (screen, status, extra)
        if key not in self.seen:
            name = f'{self.device}-{self.theme}-{screen}-' + re.sub(r'[^a-z0-9]+', '-', ' '.join((status,) + extra))
            path = OUT / (name + '.png')
            r = run(self.env, '--shot', str(path), *SCREENS[screen], '--theme', self.theme,
                    '--device', self.device, '--status', status, *extra)
            if r.returncode != 0 or not path.exists():
                check(False, f'{self.device} {self.theme} {screen} "{status}" {" ".join(extra)}: the shot failed, '
                      f'exit {r.returncode}: {r.stderr.strip().splitlines()[-1:] or ""}')
                self.seen[key] = (None, '')
            else:
                self.seen[key] = (Image.open(path).convert('RGB'), r.stderr)
        return self.seen[key]


def drawn(stderr):
    return set(re.findall(r'^fit: drawn: (.*)$', stderr, re.M))


def box_of(a, b):
    """Where two shots differ: (x0, y0, x1, y1), or None"""
    return ImageChops.difference(a, b).getbbox()


def near(p, c, tol=24):
    return all(abs(p[i] - c[i]) <= tol for i in range(3))


def count(im, rect, pred):
    x0, y0, x1, y1 = rect
    return sum(1 for y in range(y0, y1) for x in range(x0, x1) if pred(im.getpixel((x, y))))


def handheld(env, device, theme):
    sh = Shots(env, device, theme)
    plain, _ = sh.take('home', BASE + ' batt=82 icon=bars')
    if plain is None:
        return
    W = plain.width
    check(plain.height >= 768 and plain.width >= 1024,
          f'{device}: a shot of the canvas, at least 1024 x 768 units ({plain.size})')
    R = W - 64
    C = COLORS[theme]
    soft, warn, lime = C['text-soft'], C['warning'], C['accent-ink']
    tag = f'{device} {theme}'

    # The charge inside the mark, on every screen with the top bar: against
    # Bars only the mark's 44 units change
    for screen in SCREENS:
        bars, _ = sh.take(screen, BASE + ' batt=82 icon=bars')
        pct, _ = sh.take(screen, BASE + ' batt=82 icon=percentage')
        if bars is None or pct is None:
            continue
        b = box_of(bars, pct)
        check(b is not None, f'{tag} {screen}: Percentage draws nothing Bars does not')
        if b:
            check(b[0] >= R - 55 and b[2] <= R and b[1] >= 49 and b[3] <= 79,
                  f'{tag} {screen}: Percentage changes {b}, not only the mark at x {R - 55}..{R}, '
                  f'y 49..79: a percentage beside it, or the marks moved')

    bars, _ = sh.take('home', BASE + ' batt=82 icon=bars')
    pct, _ = sh.take('home', BASE + ' batt=82 icon=percentage')
    if bars is None or pct is None:
        return
    left = R - 55
    # The ground behind the mark: the air between Bars' outline and its fill
    ground = bars.getpixel((left + 5, 64))
    # 82%: the fill from 5 to 38 of the 50-unit body, 5 to 25 tall; the
    # digits cut out of it, the ground through them
    fill = (left + 6, 56, left + 38, 72)
    holes = count(pct, fill, lambda p: near(p, ground, 40))
    inked = count(pct, fill, lambda p: near(p, soft, 40))
    check(holes >= 40, f'{tag}: 82% cuts its digits out of the fill ({holes} pixels of ground in it)')
    check(inked >= 150, f'{tag}: and the fill is there round them ({inked} pixels of text-soft)')
    # 30%: the fill to 17; the digits past it in the mark's ink, where Bars
    # at 30% has the ground
    p30, _ = sh.take('home', BASE + ' batt=30 icon=percentage')
    b30, _ = sh.take('home', BASE + ' batt=30 icon=bars')
    if p30 and b30:
        empty = (left + 19, 56, left + 40, 72)
        ink = count(p30, empty, lambda p: near(p, soft, 40))
        was = count(b30, empty, lambda p: near(p, soft, 40))
        check(ink >= 15 and was == 0, f'{tag}: 30%\'s digits past the fill\'s end in text-soft '
              f'({ink} pixels there, {was} under Bars)')
    # 100% grows the mark by GROW; 99% does not
    p100, _ = sh.take('home', BASE + ' batt=100 icon=percentage')
    p99, _ = sh.take('home', BASE + ' batt=99 icon=percentage')
    b100, _ = sh.take('home', BASE + ' batt=100 icon=bars')
    if p100 and p99 and b100:
        b = box_of(b100, p99)
        check(b is not None and b[0] >= R - 55, f'{tag}: 99% stays in the 55-unit mark ({b})')
        check(near(p100.getpixel((R - 55 - GROW + 1, 64)), soft, 40)
              and near(p99.getpixel((R - 55 - GROW + 1, 64)), ground, 12),
              f'{tag}: 100% grows the mark {GROW} to the left: its outline at x {R - 55 - GROW + 1} '
              f'({p100.getpixel((R - 55 - GROW + 1, 64))}, at 99%: {p99.getpixel((R - 55 - GROW + 1, 64))})')
        b = box_of(b100, p100)
        check(b is not None and b[0] < R - 55 - GROW - 15, f'{tag}: and the marks before it move left with it ({b})')
    # On the cable: the bolt beside the mark in accent-ink, the outline whole
    chg, _ = sh.take('home', BASE + ' batt=62 chg icon=percentage')
    bchg, _ = sh.take('home', BASE + ' batt=62 chg icon=bars')
    if chg and bchg:
        bolt = count(chg, (R - 17, 52, R, 77), lambda p: near(p, lime, 40))
        check(bolt >= 40, f'{tag}: on the cable a bolt beside the mark in accent-ink ({bolt} pixels)')
        cl = R - 21 - 55
        top = [chg.getpixel((x, 50)) for x in range(cl + 10, cl + 42)]
        check(all(near(p, soft, 40) for p in top),
              f'{tag}: the outline\'s top whole on the cable, nothing cut out of it')
        cut = [bchg.getpixel((x, 50)) for x in range(left + 10, left + 42)]
        check(not all(near(p, soft, 40) for p in cut), f'{tag}: (where Bars cuts its bolt out of it)')
        fillc = count(chg, (cl + 6, 56, cl + 38, 72), lambda p: near(p, lime, 40))
        check(fillc >= 60, f'{tag}: the fill in accent-ink ({fillc} pixels)')
    held, _ = sh.take('home', BASE + ' batt=85 held icon=percentage')
    if held:
        plug = count(held, (R - 17, 52, R, 77), lambda p: near(p, C['text'], 40))
        check(plug >= 40, f'{tag}: held at the Charge Limit, the plug beside it in text ({plug} pixels)')
    # Low: all of it in warning, no text-soft anywhere in the mark
    low, _ = sh.take('home', BASE + ' batt=9 icon=percentage')
    if low:
        mark = (left, 49, R, 79)
        red = count(low, mark, lambda p: near(p, warn, 40))
        grey = count(low, mark, lambda p: near(p, soft, 40))
        check(red >= 190 and grey == 0, f'{tag}: 9% all in warning ({red} pixels), none in text-soft ({grey})')
        digits = count(low, (left + 14, 56, left + 34, 72), lambda p: near(p, warn, 40))
        check(digits >= 30, f'{tag}: the digits in warning too ({digits} pixels)')

    # Time Left: short, beside the mark; Both: the two at once
    for eta, want in ((135, '2h 15m'), (45, '45m'), (180, '3h')):
        im, err = sh.take('home', BASE + f' batt=82 eta={eta} icon=time')
        check(want in drawn(err), f'{tag}: Time Left at {eta} minutes writes "{want}" '
              f'(drew {sorted(w for w in drawn(err) if any(c.isdigit() for c in w))})')
    t135, err = sh.take('home', BASE + ' batt=82 eta=135 icon=time')
    both, berr = sh.take('home', BASE + ' batt=82 eta=135 icon=both')
    if t135 and both:
        check('2h 15m' in drawn(berr), f'{tag}: Both writes the time too')
        check(box_of(both.crop((left, 40, R, 88)), pct.crop((left, 40, R, 88))) is None,
              f'{tag}: Both\'s mark is Percentage\'s, the charge in it')
        check(box_of(both.crop((0, 40, left, 88)), t135.crop((0, 40, left, 88))) is None,
              f'{tag}: and left of it, Time Left\'s words and marks')
        b = box_of(t135, bars)
        check(b is not None and b[0] < left - 8, f'{tag}: the time stands left of the mark ({b})')
    cab, err = sh.take('home', BASE + ' batt=62 chg eta=45 icon=time')
    check('45m' in drawn(err), f'{tag}: on the cable, the time to full')
    for state, word in (('held', 'On hold'), ('full', 'Charged')):
        _, err = sh.take('home', BASE + f' batt=85 {state} eta=45 icon=time')
        check(word in drawn(err) and '45m' not in drawn(err), f'{tag}: {state}, "{word}" and no time')
    for what, extra, same_as in (('no time yet', ' calc', 'bars'), ('none to come', '', 'bars')):
        im, err = sh.take('home', BASE + f' batt=82{extra} icon=time')
        ref, _ = sh.take('home', BASE + f' batt=82 icon={same_as}')
        check(im is not None and box_of(im, ref) is None,
              f'{tag}: Time Left with {what} draws nothing beside the mark: Bars, pixel for pixel')
        im, err = sh.take('home', BASE + f' batt=82{extra} icon=both')
        check(im is not None and box_of(im, pct) is None,
              f'{tag}: Both with {what} is Percentage, pixel for pixel')
    im, _ = sh.take('home', BASE + ' batt=62 chg calc icon=both')
    ref, _ = sh.take('home', BASE + ' batt=62 chg icon=percentage')
    check(im is not None and ref is not None and box_of(im, ref) is None,
          f'{tag}: on the cable with no time yet, Both is the mark and its bolt alone')
    if theme == 'light':
        glides(sh, tag)
    pill(sh, tag)


# A recording of the screen (DESIGN.md 11.61): its pill is in the bar's row at
# the battery's right end. The frame itself, which is what the video has, has
# no battery, no bolt, no time left and no mark under it, nor nearer than the
# marks' gap; and with its words open nothing in the corner at all.
def pill(sh, tag):
    for status in (' batt=82 icon=percentage', ' batt=100 chg eta=135 icon=both', ' batt=4 icon=bars bt phones=on'):
        # Not over a paused game, whose picture is under the row; it is one bar
        for screen in ('home', 'menu'):
            for ms, popup in ((1200, 'rec_bar'), (83400, 'rec_bar_closed')):
                what = f'{tag} {screen}, recording for {ms} ms,{status}'
                frame, _ = sh.take(screen, BASE + status, '--recording', str(ms))
                signed, _ = sh.take(screen, BASE + status, '--recording', str(ms), '--popup', popup)
                if frame is None or signed is None:
                    continue
                R, ground = frame.width - 64, frame.getpixel((frame.width // 2, 64))
                b = box_of(frame, signed)
                if not check(b is not None, f'{what}: no pill drawn'):
                    continue
                check(abs(b[2] - R) <= 1 and abs(b[1] + b[3] - 128) <= 2,
                      f'{what}: the pill is at {b}, not ending at x {R} with its middle on y 64')
                ink = ink_cols(frame, frame.width // 2, frame.width, ground)
                if ms < 3000:
                    check(not ink, f'{what}: the corner has ink from x {ink[:1]} with the words open')
                else:
                    check(ink and ink[-1] < b[0] - 10,
                          f'{what}: the marks end at x {ink[-1:]}, the pill starts at {b[0]}')


# The corner's glide (DESIGN.md 11.12): what stands left of the battery goes
# to its new place in move (160 ms) on the out curve (quintic), from where it
# was, when the time left comes, goes or changes width, the battery grows for
# 100 or the cable comes (its bolt's room). --status-from and --glide-at pose
# one moment of it: the frames below, then at rest.
MOVE = next(ms for name, ms, *_ in designdef.MOTION if name == 'move')
FRAMES = (0, 16, 40, 80, 120, 159, 160, 240)
GLIDES = (('the time comes', ' batt=82 calc icon=both', ' batt=82 eta=135 icon=both'),
          ('the time narrows', ' batt=82 eta=135 icon=both', ' batt=82 eta=45 icon=both'),
          ('the time widens', ' batt=82 eta=45 icon=both', ' batt=82 eta=135 icon=both'),
          ('100%', ' batt=99 icon=percentage', ' batt=100 icon=percentage'),
          ('the cable', ' batt=62 icon=percentage', ' batt=62 chg icon=percentage'))


def out5(t):
    t = min(1.0, max(0.0, t))
    return 1 - (1 - t) ** 5


def ink_cols(im, x0, x1, ground):
    """The columns from x0 to x1 with any pixel of the row y 49..79 off the
    ground"""
    return [x for x in range(x0, x1) if any(not near(im.getpixel((x, y)), ground, 10) for y in range(47, 82))]


def glides(sh, tag):
    for what, a, b in GLIDES:
        start, _ = sh.take('home', BASE + a)
        end, _ = sh.take('home', BASE + b)
        if start is None or end is None:
            continue
        W = end.width
        R = W - 64
        ground = end.getpixel((W // 2, 64))
        mid = W // 2
        # The fan, 45 wide, is the corner's first mark: its left edge
        x0 = ink_cols(start, mid, R, ground)[0]
        x1 = ink_cols(end, mid, R, ground)[0]
        check(x0 != x1, f'{tag} glide, {what}: the marks have somewhere to go ({x0} to {x1})')
        prev = None
        for t in FRAMES:
            im, _ = sh.take('home', BASE + b, '--status-from', BASE + a, '--glide-at', str(t))
            if im is None:
                break
            cols = ink_cols(im, mid, R + 24, ground)
            x = cols[0] if cols else None
            want = x1 + round((x0 - x1) * (1 - out5(t / MOVE)))
            check(x is not None and abs(x - want) <= 1,
                  f'{tag} glide, {what}: the marks at x {x} {t} ms in, not {want} (out, {MOVE} ms from {x0} to {x1})')
            if prev is not None and x is not None:
                check((x - prev) * (x1 - x0) >= 0, f'{tag} glide, {what}: the marks turned back at {t} ms ({prev} to {x})')
            prev = x
            # Nothing meets: the fan's right edge, 15 clear of whatever
            # comes next (the time's words or the battery) on every frame
            if x is not None:
                rest = [c for c in cols if c >= x + 45]
                nxt = rest[0] if rest else None
                check(nxt is not None and nxt - (x + 45) >= 14,
                      f'{tag} glide, {what}: at {t} ms the fan ends at {x + 45} and the next ink starts at {nxt}: '
                      f'less than the 15 between them')
            if t >= MOVE:
                check(box_of(im, end) is None, f'{tag} glide, {what}: at {t} ms it is the corner at rest, pixel for pixel')
        if what == 'the cable':
            # The bolt comes in with its room: none at the start, all of it
            # at the end
            lime = COLORS[sh.theme]['accent-ink']
            first, _ = sh.take('home', BASE + b, '--status-from', BASE + a, '--glide-at', '0')
            if first is not None:
                n0 = count(first, (R - 21, 49, R + 8, 79), lambda p: near(p, lime, 40))
                n1 = count(end, (R - 21, 49, R + 8, 79), lambda p: near(p, lime, 40))
                check(n0 == 0 and n1 >= 40, f'{tag} glide, the cable: the bolt fades in ({n0} lime pixels at the start, {n1} at rest)')


def menu_row(env, base):
    print('MENU > Battery Icon: a new card on Percentage, the four round, a saved Bars kept')
    for f in (base / 'userdata').glob('*.db*'):
        f.unlink()

    def saved():
        r = run(env, '--dump')
        m = re.search(r'^\s+battery_icon\s+(\S+)$', r.stdout + r.stderr, re.M)
        return m.group(1) if m else None
    check(saved() == 'percentage', f'a new card is on Percentage, not {saved()}')
    r = run(env, '--shot', str(OUT / 'row.png'), '--menu', 'Battery Icon', '--status', BASE + ' batt=82')
    check('Percentage' in drawn(r.stderr) or re.search(r'^fit: value: Percentage$', r.stderr, re.M),
          'the row says Percentage')
    r = run(env, '--shot', str(OUT / 'list.png'), '--menu', 'Battery Icon', '--press', 'a',
            '--expect-en', 'Bars|Percentage|Time Left|Both', '--status', BASE + ' batt=82')
    said = [l for l in r.stderr.splitlines() if l.startswith('--expect-en')]
    check(r.returncode == 0 and not said,
          'its list is Bars, Percentage, Time Left and Both, in that order' + (': ' + said[0] if said else ''))
    for key, want in (('right', 'time'), ('right', 'both'), ('right', 'bars'), ('right', 'percentage'),
                      ('left', 'bars'), ('left', 'both'), ('left', 'time'), ('left', 'percentage')):
        run(env, '--shot', str(OUT / f'step-{want}.png'), '--menu', 'Battery Icon', '--press', key,
            '--status', BASE + ' batt=82')
        got = saved()
        check(got == want, f'{key} saves {want}, not {got}')
    # A card that has Bars keeps it: the default seeds only what is absent
    run(env, '--set', 'battery_icon=bars')
    check(saved() == 'bars', f'a saved Bars stays Bars on the next start, not {saved()}')
    run(env, '--set', 'battery_icon=percentage')


def main():
    global BIN
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', type=Path)
    a = ap.parse_args()
    if a.binary:
        BIN = a.binary.resolve()
    if not BIN.exists():
        print(f'FAIL no {BIN}: make native first')
        return 1
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'run.log').write_text('')
    base, env = card()
    menu_row(env, base)

    # Each handheld and theme on a card of its own, four at a time
    def one(pair):
        device, theme = pair
        _said.lines = []
        _, env = card(f'card-{device}-{theme}')
        handheld(env, device, theme)
        return _said.lines
    pairs = [(d, t) for d in ids() for t in ('light', 'dark')]
    with ThreadPoolExecutor(4) as pool:
        for (device, theme), said in zip(pairs, pool.map(one, pairs)):
            print(f'{device}, {theme}: {len(said)} failed' if said else f'{device}, {theme}: ok')
            for what in said:
                fails.append(what)
                print('  FAIL ' + what)
    if fails:
        print(f'\n{len(fails)} FAILED (shots and log in {OUT.relative_to(ROOT)})')
        return 1
    print('\nok: the charge in the battery, cut out of its fill, grown for 100, the bolt beside it '
          'and all red when low, the short time beside it, and the four values of Battery Icon, '
          'on every handheld in both themes')
    return 0


if __name__ == '__main__':
    sys.exit(main())
