#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-power-letgo: POWER let go after a screen threw its input away, on the
real launcher in desk mode's dummy window (check-powerlock's launcher and
card). A screen that opens or a start flushes what the buttons queued, and the
engine every screen reads forgets what was held (src/inengine.h, ie_forget);
POWER's own state (src/platform.c, g_power) is shared with the watch over a
game and is not forgotten, so its let-go has to reach it all the same.

- A start a charger made, on Press: POWER held on the charging screen starts
  ZyperOS, the hand lets go on the home, and the next press turns the handheld
  off. On an R36S that press did nothing, and the one after it worked.
- Hold: POWER goes down, MENU opens under it, and POWER is let go before its
  second: nothing turns the handheld off (it did, a second after the press),
  and POWER held after that does. The hold's clock stands still from the press
  to the let-go (tools/desk power-clock), so the let-go is before its second
  on a busy computer too, and then goes on: a hold still under way would end.

Every wait is for an event (a log line, a string drawn, the desk's state),
never a time. --binary runs another launcher, to show this check fails on one
from before the fix. build-native/zyperos must be built (make native)."""
import argparse
import importlib.machinery
import importlib.util
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


pl = module('powerlock_check', ROOT / 'tools/powerlock-check.py')
check, OFF, PILL = pl.check, pl.OFF, pl.PILL
SHORT = 'power: let go before the hold was done'


def charger_start(binary, desk, tmp):
    print('Press, a start a charger made:')
    flags = tmp / 'charger-flags'
    flags.mkdir()
    (flags / 'zyperos_charge_boot').touch()
    (flags / 'zyperos_fake_charge').write_text('62 1480 4120 wall 1\n')
    L = pl.Launcher(binary, desk, tmp, 'charger', 'press')
    try:
        if not L.waited(lambda: L.at('charging: the charging screen') >= 0 and L.state(), 'the charging screen'):
            return
        L.ask('press power')
        if not L.waited(lambda: L.at('charging: POWER, starting') >= 0, 'POWER held: the start goes on'):
            return
        # the home is up with the key still down, as a hand is a moment late
        if not pl.home(L):
            return
        L.ask('release power')
        check(L.waited(lambda: not L.held('power'), 'POWER let go') and OFF not in L.log(),
              'POWER held on the charging screen starts ZyperOS, and letting it go turns nothing off')
        L.click()
        check(L.waited(lambda: OFF in L.log(), 'the next press of POWER: the power-off'),
              'the next press of POWER, on the home, turns the handheld off')
    finally:
        L.end()


def let_go_under_menu(binary, desk, tmp):
    print('Hold, POWER let go under a screen that opened:')
    L = pl.Launcher(binary, desk, tmp, 'menu', 'hold')
    try:
        if not pl.home(L):
            return
        L.ask('power-clock 0')
        L.ask('press power')
        L.key('menu')
        if not L.waited(lambda: PILL in L.log() and L.state().get('screen') not in (None, 'systems'),
                        'POWER down, then MENU: its menu open'):
            return
        L.ask('release power')
        if not L.waited(lambda: L.state() and not L.held('power'), 'POWER let go under the menu'):
            return
        L.ask('power-clock 1')
        # The one or the other: let go in time, or taken for held to its end
        short = L.waited(lambda: SHORT in L.log() or OFF in L.log(), 'the hold over') and SHORT in L.log()
        check(short and OFF not in L.log(), 'let go before its second: the pill goes and nothing turns off')
        check(short and L.hold_off(), 'POWER held after it: the pill, then the power-off')
    finally:
        L.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', default=str(pl.BINARY), help='the launcher to walk (build-native/zyperos)')
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-power-letgo: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-powerletgo-'))
    try:
        for walk in (charger_start, let_go_under_menu):
            walk(binary, desk, tmp)
    finally:
        if pl.fails:
            print(f'check-power-letgo: the walks\' logs kept in {tmp}')
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    if pl.fails:
        print(f'check-power-letgo: {len(pl.fails)} failed')
        return 1
    print('check-power-letgo: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
