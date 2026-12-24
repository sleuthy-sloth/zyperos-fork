#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-stickcal-skip: one stick skipped in the stick calibration, for a
stick that is broken (DESIGN.md 11.74). Y, from a stick's spin on, gives up
the stick being measured: it keeps what it had (its calibration, or Default
where it had none) and the other stick is measured as usual and saved by
itself. Both skipped change nothing, as B does.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, as tools/stickcal-try-check.py runs it:
  - MENU > System > Sticks on a fresh card, the left stick skipped, the right
    one spun: the card keeps the right's four reaches and none of the left's,
    Try It opens, and the foot said Skip Stick;
  - a card with both sticks calibrated, the left skipped and the right spun
    a shorter way: the left's four reaches are the same, the right's are new;
  - a fresh card, both skipped: no reach kept, the reader's gains what they
    were, and the panel the measure came from is back;
  - the tutorial's sticks step on a fresh card, the left skipped and the
    right spun: the right kept alone and the tutorial goes on to Theme; then
    both skipped: nothing kept, and it goes on to Theme too.
Every wait is for an event (tools/deskwalk.py).

    python3 tools/stickcal-skip-check.py       (make check-stickcal-skip, after make native)
"""
import argparse
import importlib.machinery
import importlib.util
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


tc = module('stickcal_try_check', ROOT / 'tools/stickcal-try-check.py')
dw = tc.dw
check = tc.check
LEFT = 'Spin the left stick all the way round.'
RIGHT = 'Spin the right stick all the way round.'


def spin(s, side, scale=1.0):
    """Stick `side` round its eight ways three times at its reach, let go"""
    for _ in range(3):
        for (dx, dy), r in zip(tc.WAYS, tc.REACH[side]):
            k = r * scale / (2 ** 0.5) if dx and dy else r * scale
            s.stick(side, dx * k, dy * k)
    s.stick(side, 0, 0)


def to_sticks(s, name):
    """MENU > System, the cursor on Sticks"""
    w = s.walk
    ok = w.up() and w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') != '')
    for _ in range(8):
        if w.at('System'):
            break
        w.step('r1', None)
    ok = ok and w.at('System') and w.to('down', 'Sticks', 'System', most=24)
    check(ok, f'{name}: MENU > System > Sticks')
    return ok


def seen(w, line):
    return w.drawn().count(line)


def drew_again(w, line, was):
    """`line` drawn once more than `was` times (a second measure draws the
    lines of the first again)"""
    return dw.until(lambda: seen(w, line) > was or w.proc.poll() is not None) and seen(w, line) > was


def skip_at(s, line, name, was=0):
    """The measure at `line`: Y skips the stick"""
    w = s.walk
    ok = drew_again(w, line, was)
    check(ok, f'{name}: "{line}"')
    if ok:
        w.press('y')
    return ok


def card_walk(binary, desk, tmp, base, label, body):
    card = tmp / label
    shutil.copytree(base, card, symlinks=True)
    s = tc.Start(binary, desk, tmp, card, label)
    try:
        body(s, card)
    except OSError as e:
        check(False, f'{label}: the launcher answered its socket ({e})')
    finally:
        s.stop()
    return card


def left_skipped(s, card):
    name = 'left skipped'
    if not to_sticks(s, name):
        return
    w = s.walk
    w.press('a')
    if not skip_at(s, LEFT, name):
        return
    check(tc.drew(w, 'Skip Stick'), f'{name}: the foot says Skip Stick')
    check(tc.drew(w, RIGHT), f'{name}: the right stick is next')
    spin(s, 'r')
    check(dw.until(lambda: w.at('Try It') or w.proc.poll() is not None) and w.at('Try It'),
          f'{name}: the right stick measured and kept, Try It up')
    check(w.step('a', 'System') and w.at('System'), f'{name}: A leaves Try It')
    k = tc.reaches(card / 'userdata/zyperos.db')
    check(sorted(k) == ['stick.rx.neg', 'stick.rx.pos', 'stick.ry.neg', 'stick.ry.pos'],
          f'{name}: only the right stick kept ({sorted(k)})')


def left_skipped_kept(s, card):
    name = 'left skipped, both calibrated before'
    if not to_sticks(s, name):
        return
    w = s.walk
    w.press('a')
    for side, line in (('l', LEFT), ('r', RIGHT)):
        if not tc.drew(w, line):
            check(False, f'{name}: "{line}"')
            return
        spin(s, side)
    check(dw.until(lambda: w.at('Try It') or w.proc.poll() is not None) and w.at('Try It'),
          f'{name}: both measured first, Try It up')
    w.step('a', 'System')
    before = tc.reaches(card / 'userdata/zyperos.db')
    check(len(before) == 8, f'{name}: eight reaches kept ({len(before)})')
    # The lines a second measure draws are not said again, so Y is pressed
    # until the launcher says the stick was skipped (at the rest it is a
    # wrong press, and does nothing)
    said = w.text().count('stickcal: the left stick skipped')
    w.press('a')
    ok = dw.until(lambda: (w.press('y') and False) or
                  w.text().count('stickcal: the left stick skipped') > said or w.proc.poll() is not None, 20)
    check(ok, f'{name}: the left stick skipped')
    if not ok:
        return
    spin(s, 'r', 0.85)
    check(dw.until(lambda: w.at('Try It') or w.proc.poll() is not None) and w.at('Try It'),
          f'{name}: Try It up')
    w.step('a', 'System')
    after = tc.reaches(card / 'userdata/zyperos.db')
    left = {k: v for k, v in before.items() if k.startswith(('stick.x', 'stick.y'))}
    check(all(after.get(k) == v for k, v in left.items()), f'{name}: the left\'s reaches the same')
    check(any(after.get(k) != v for k, v in before.items() if k not in left),
          f'{name}: the right\'s reaches new')


def both_skipped(s, card):
    name = 'both skipped'
    if not to_sticks(s, name):
        return
    w = s.walk
    was = w.state().get('stick_gains')
    w.press('a')
    if not skip_at(s, LEFT, name) or not tc.drew(w, RIGHT):
        return
    w.press('y')
    check(dw.until(lambda: w.at('System') or w.proc.poll() is not None) and w.at('System'),
          f'{name}: back on the panel the measure came from, no Try It')
    check(tc.reaches(card / 'userdata/zyperos.db') == {}, f'{name}: nothing kept')
    check(w.state().get('stick_gains') == was, f'{name}: the gains as they were ({was} / {w.state().get("stick_gains")})')


def tutorial(binary, desk, tmp, base, both):
    name = 'tutorial, ' + ('both skipped' if both else 'left skipped')
    card = tmp / ('tour-both' if both else 'tour-left')
    shutil.copytree(base, card, symlinks=True)
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=0'], env=env, check=True, stdout=subprocess.DEVNULL)
    s = tc.Start(binary, desk, tmp, card, card.name)
    w = s.walk

    def step():
        said = [l for l in w.text().splitlines() if l.startswith('tour: the ') and l.endswith(' step')]
        return said[-1][len('tour: the '):-len(' step')] if said else None

    def to(n, secs=8.0):
        return dw.until(lambda: step() == n or w.proc.poll() is not None, secs) and step() == n

    try:
        if not dw.until(lambda: s.sock.exists() or s.proc.poll() is not None):
            check(False, f'{name}: the control socket')
            return
        time.sleep(1.0)
        for key, then in (('a', 'welcome'), ('a', 'move'), ('right', None), ('left', 'a'), ('a', 'b'),
                          ('b', 'x'), ('x', 'y'), ('y', 'menu'), ('menu', 'quit')):
            dw.ask(s.sock, f'tap {key} 40')
            if then:
                to(then)
            time.sleep(0.35)
        dw.ask(s.sock, 'tap menu 40')
        time.sleep(0.4)
        dw.ask(s.sock, 'tap x 40')
        to('shot')
        # Take a Screenshot, then Lock the Screen: MENU held, and its button
        for key, then in (('l1', 'lock'), ('l2', 'unlock')):
            time.sleep(0.4)
            dw.ask(s.sock, 'press menu')
            time.sleep(0.2)
            dw.ask(s.sock, f'tap {key} 40')
            time.sleep(0.2)
            dw.ask(s.sock, 'release menu')
            to(then)
        time.sleep(0.5)
        dw.ask(s.sock, 'press select+start')
        to('select', 6.4)
        dw.ask(s.sock, 'release select+start')
        time.sleep(0.5)
        for key, then in (('select', 'vol'), ('volup', 'bright'), ('brightup', 'power'), ('power', 'sticks')):
            dw.ask(s.sock, f'tap {key} 40')
            to(then)
            time.sleep(0.4)
        check(step() == 'sticks', f'{name}: pressed through to the sticks step ({step()})')
        if step() != 'sticks':
            return
        # Y at the rest is a wrong press: the step stays and the foot has no
        # Skip Stick yet; the spin's line comes once the sticks are at rest
        check(tc.drew(w, LEFT), f'{name}: the left stick\'s spin')
        check(tc.drew(w, 'Skip Stick'), f'{name}: the foot says Skip Stick')
        dw.ask(s.sock, 'tap y 40')
        if both:
            check(tc.drew(w, RIGHT), f'{name}: the left skipped, the right is next')
            time.sleep(0.4)
            dw.ask(s.sock, 'tap y 40')
        else:
            check(tc.drew(w, RIGHT), f'{name}: the left skipped, the right is next')
            spin(s, 'r')
        check(to('theme'), f'{name}: Theme comes on ({step()})')
        k = tc.reaches(card / 'userdata/zyperos.db')
        want = [] if both else ['stick.rx.neg', 'stick.rx.pos', 'stick.ry.neg', 'stick.ry.pos']
        check(sorted(k) == want, f'{name}: kept {sorted(k)}, not {want}')
    finally:
        s.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-stickcal-skip: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-scskip-'))
    try:
        base = tmp / 'base'
        rs.demo_card(base, None, {'artwork': {}})
        desk.card_sounds(base)
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=desk.card_env(base, None), check=True,
                       stdout=subprocess.DEVNULL)
        print('the left stick skipped, the right measured:')
        card_walk(binary, desk, tmp, base, 'left', left_skipped)
        print('the left skipped with both calibrated before:')
        card_walk(binary, desk, tmp, base, 'kept', left_skipped_kept)
        print('both skipped:')
        card_walk(binary, desk, tmp, base, 'both', both_skipped)
        print('the tutorial\'s sticks step:')
        tutorial(binary, desk, tmp, base, False)
        tutorial(binary, desk, tmp, base, True)
    finally:
        if not tc.fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if tc.fails:
        print(f'check-stickcal-skip: {len(tc.fails)} failed (logs in {tmp})')
        return 1
    print('ok: a stick skipped keeps what it had, the other is measured and saved by itself, both skipped '
          'change nothing, and the tutorial\'s step does the same')
    return 0


if __name__ == '__main__':
    sys.exit(main())
