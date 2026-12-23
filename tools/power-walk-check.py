#!/usr/bin/env python3
"""check-power-walk: MENU > System > Power Button opens its page, and the
page's two rows do what they say (DESIGN.md 11.47, src/pwron.h).

Power Button was one row that turned Press and Hold over in place. It is a
page now: Turn On, how long POWER is held to start the handheld, with the
times the handheld's power chip has, and Turn Off, Press or Hold. This walks
the real launcher (build-native/zyperos, make native) in desk mode's dummy
window on the README's demonstration card, with ZYPEROS_PWRON_REG standing
for the chip's register:

  - as the Pixel 2 (an RK817 that came with 500 ms): the start sets the
    shortest; the row says no value, and Left and Right leave it; A opens the
    page on Turn On, Press; Right is Hold 0.5 s, kept and said in the log,
    and A is Press again; Turn Off turns over on A; B comes back on the row;
  - as the Brick (an AXP717 that came with 1 s): Turn On goes round its
    four times, and A opens their list;
  - as the R36S with no chip to reach: the page is Turn Off alone.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py).

    python3 tools/power-walk-check.py          (make check-power-walk, after make native)
    python3 tools/power-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


def walk(binary, env, tmp, device, reg, times):
    """`reg`: the chip's register as the handheld came (None: no chip to
    reach). `times`: Turn On's values in order, the first the one a start
    sets, with the ms the log says for each."""
    sock = Path(tempfile.gettempdir()) / f'zypw-{os.getpid()}-{device}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / f'{device}.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    e.pop('ZYPEROS_PWRON_REG', None)
    if reg is not None:
        e['ZYPEROS_PWRON_REG'] = reg
    proc = subprocess.Popen([str(binary), '--device', device], env=e,
                            stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)

    def says(line, key):
        """`key` pressed, and `line` in the log once more than before it"""
        n = w.text().count(line)
        w.press(key)
        return dw.until(lambda: w.text().count(line) > n)

    try:
        print(f'as the {device}, ' + (f'its chip come with {reg}:' if reg else 'with no chip to reach:'))
        ok = w.up('systems') and w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') != '')
        for _ in range(8):
            if not ok or w.at('System'):
                break
            w.step('r1', None)
        check(ok and w.at('System'), 'MENU > System')
        check(w.to('down', 'Power Button', 'System', most=24), 'Power Button is a row of it')
        if times:
            check(dw.until(lambda: f'power: POWER held {times[0][1]} ms turns the handheld on from its next start'
                           in w.text()), f'the start set the chip\'s shortest, {times[0][1]} ms, and said so')
        # No value to step in place: Left and Right leave the row and the page shut
        was = w.text().count('power: POWER ')
        w.press('right')
        w.press('left')
        check(w.step('up', 'System') and w.step('down', 'System', 'Power Button') and
              w.text().count('power: POWER ') == was, 'Left and Right change nothing on the row')
        first = 'Turn On' if times else 'Turn Off'
        check(w.step('a', 'Power Button', first), f'A opens its page, on {first}')
        rows = w.rows(most=6)
        check(rows == (['Turn On', 'Turn Off'] if times else ['Turn Off']), f'its rows: {", ".join(rows)}')
        if times:
            on = 'power: POWER held %d ms turns the handheld on, from its next start'
            for k in list(range(1, len(times))) + [0]:
                label, ms = times[k]
                check(says(on % ms, 'right'), f'Right: {label}, {ms} ms in the chip')
            if len(times) == 2:
                # Two choices: A turns it over, as Left and Right do
                check(says(on % times[1][1], 'a'), f'A steps it too: {times[1][0]}')
                check(says(on % times[0][1], 'left'), f'Left: {times[0][0]} again')
            else:
                # More: A opens their list, and B leaves it as it was
                check(w.step('a', 'Turn On', times[0][0]), 'A opens the list of its times, on the one set')
                check(w.step('b', 'Power Button', 'Turn On'), 'B: back on Turn On')
                check(says(on % times[-1][1], 'left'), f'Left goes round: {times[-1][0]}')
                check(says(on % times[0][1], 'right'), f'Right: {times[0][0]} again')
            check(w.to('down', 'Turn Off', 'Power Button', most=4), 'Turn Off under it')
        check(says('power: POWER held for a second turns the handheld off', 'a'), 'Turn Off: A turns Press to Hold')
        check(says('power: POWER pressed turns the handheld off', 'right'), 'and Right back to Press')
        check(w.step('b', 'System', 'Power Button'), 'B: back on Power Button')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-power-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-power-walk-'))
    for device, reg, times in (
            ('pixel2', '06', [('Press', 100), ('Hold 0.5 s', 500)]),
            ('brick', '1e', [('Press', 128), ('Hold 0.5 s', 512), ('Hold 1 s', 1000), ('Hold 2 s', 2000)]),
            ('r36s', None, [])):
        # A card each: the time chosen is kept on it
        card = tmp / f'card-{device}'
        rs.demo_card(card, None, {'artwork': {}})
        desk.card_sounds(card)
        env = desk.card_env(card, None)
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        walk(binary, env, tmp, device, reg, times)
    if fails:
        print(f'check-power-walk: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: Power Button opens its page, Turn On sets the chip\'s times and Turn Off turns over')
    return 0


if __name__ == '__main__':
    sys.exit(main())
