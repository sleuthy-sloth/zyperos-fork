#!/usr/bin/env python3
"""check-restart-key: the keys of the last start's restart (DESIGN.md 11.70).

Zyper's bubble on the home has one key, X, which opens Report a Bug, and he
waits for a press. This walks the real launcher (build-native/zyperos, make
native) in desk mode's dummy window on the README's demonstration card, as
the Pixel 2, with a summary of crashlog's in $ZYPEROS_LASTBOOT_RUN:

  - a freeze is said, and X opens Report a Bug, also after a pass of the
    home that came half a second late; B comes back to the home;
  - the same report is not said by the launcher that starts next;
  - a crash of ZyperOS itself is said in its own words; another press than
    X puts him away and still does its job: Right moves the home; the menu
    music's song is never said while he is up (one Zyper at a time, 11.22):
    before him, or as he goes;
  - a launcher that dies of a signal leaves its record ($ZYPEROS_CRASHREC,
    src/crashrec.h), and the launcher that starts next says it, "HC"; the
    record still there, the one after does not say it again;
  - MENU's About ZyperOS, with the Last Restart row: A opens Report
    a Bug, and B comes back to About ZyperOS, where A opens it again.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py). The one time here is not a wait: how long the launcher
is held still for the late pass.

    python3 tools/restartkey-check.py          (make check-restart-key, after make native)
    python3 tools/restartkey-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

fails = []
SCAN = 'Scan it with your phone.'   # report.scan: drawn only by Report a Bug's screen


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


def leave_report(r):
    """Report a Bug, just opened, left with B. Wi-Fi is off on the desk, so
    it asks first (DESIGN.md 11.84): B there is Not Now, and the logs go on
    the card; the next B leaves the screen. True when each came."""
    w = r.w
    ok = dw.until(lambda: w.state().get('focus') == 'Turn On Wi-Fi' or r.proc.poll() is not None)
    w.press('b')
    ok = ok and r.said('report: no way out') and r.drew(SCAN)
    w.press('b')
    return ok


def song_at(text):
    """Where the log says the menu music's first song, "bgm: FILE: FROM /
    NAME"; -1 for not yet"""
    at = 0
    for line in text.split('\n'):
        if line.startswith('bgm: ') and ' / ' in line:
            return at
        at += len(line) + 1
    return -1


class Run:
    """One launcher as the Pixel 2 with `summary` as this start's (None for
    none)"""

    def __init__(self, binary, env, tmp, name, summary, record=None):
        self.sock = Path(tempfile.gettempdir()) / f'zyrk-{os.getpid()}-{name}.sock'
        self.sock.unlink(missing_ok=True)
        log = tmp / f'{name}.log'
        run = tmp / f'{name}-lastboot.txt'
        if summary is not None:
            run.write_text(summary)
        # Desk mode in SDL's dummy window, as every desk mode check runs it
        e = dict(env, ZYPEROS_DESK_SOCK=str(self.sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1', ZYPEROS_LASTBOOT_RUN=str(run))
        if record is not None:
            e['ZYPEROS_CRASHREC'] = str(record)
        e.pop('ZYPEROS_HEADLESS', None)
        self.proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e,
                                     stdout=open(log, 'w'), stderr=subprocess.STDOUT)
        self.w = dw.Walk(self.sock, self.proc, log)

    def said(self, line):
        return dw.until(lambda: line in self.w.text() or self.proc.poll() is not None) and line in self.w.text()

    def drew(self, text):
        return dw.until(lambda: text in self.w.drawn() or self.proc.poll() is not None) and text in self.w.drawn()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-restart-key: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-restart-key-'))
    card = tmp / 'card'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    froze = 'reason=panic\nstage=home\nkernel_time=1834.2\ntime=2026-12-22 10:00:05\n'
    crash = 'reason=crash\nstage=home\ntime=2026-12-22 10:07:41\n'

    print('a freeze while playing:')
    with Run(binary, env, tmp, 'froze', froze) as r:
        w = r.w
        check(w.up('systems') and r.said('lastboot: said HP') and r.drew('I had to restart!') and
              r.drew('Report a Bug'), 'Zyper says it, with his key row')
        check(SCAN not in w.drawn(), 'Report a Bug is not open yet')
        # The launcher held still for half a second: the home's next pass
        # comes that late, as one can on a handheld that is busy. He waits
        # for a press, so he is still there for X (src/shelf_draw.c's
        # heat_watch puts away only a bubble that goes by itself).
        os.kill(r.proc.pid, signal.SIGSTOP)
        time.sleep(0.5)
        os.kill(r.proc.pid, signal.SIGCONT)
        w.press('x')
        check(r.said('lastboot: X opened Report a Bug'), 'X opens Report a Bug, after a pass that came late')
        check(leave_report(r), 'its question, then its code')
        check(dw.until(lambda: w.at('systems')), 'B: back on the home')

    print('the launcher that starts next, the same summary:')
    with Run(binary, env, tmp, 'again', froze) as r:
        check(r.w.up('systems') and r.said('lastboot: HP said before'), 'the same report is not said again')

    print('a crash of ZyperOS itself:')
    with Run(binary, env, tmp, 'crash', crash) as r:
        w = r.w
        check(w.up('systems') and r.said('lastboot: said HC') and r.drew('I had to start again!'),
              'Zyper says it in its own words, code HC')
        was = w.state().get('cursor')
        w.press('right')
        check(r.said('lastboot: put away by a press'), 'Right puts him away')
        check(dw.until(lambda: w.state().get('cursor') != was), 'and Right still moves the home')
        check('lastboot: X opened Report a Bug' not in w.text() and SCAN not in w.drawn(),
              'Report a Bug did not open')
        # The song's own line in the log comes as it is said (src/shelf_draw.c's
        # song_watch): before his bubble, which waits for the song's pop-up,
        # or once a press has put him away; never between the two
        check(dw.until(lambda: song_at(w.text()) >= 0 or r.proc.poll() is not None), 'the menu music has a song')
        text = w.text()
        song, up, away = song_at(text), text.find('lastboot: said'), text.find('lastboot: put away by a press')
        check(0 <= song < up or song > away >= 0, 'its song is not said while he is up: before him, or as he goes')

    print('a launcher that dies of a signal, and the ones that start next:')
    record = tmp / 'launcher-crash.txt'
    with Run(binary, env, tmp, 'dying', None, record) as r:
        ok = r.w.up('systems')
        if ok:
            os.kill(r.proc.pid, signal.SIGSEGV)
            try:
                r.proc.wait(dw.CEILING)
            except subprocess.TimeoutExpired:
                ok = False
        check(ok and r.proc.poll() is not None and record.is_file() and record.stat().st_size > 0,
              'it dies of the signal and leaves its record')
    with Run(binary, env, tmp, 'next', None, record) as r:
        check(r.w.up('systems') and r.said('lastboot: said HC') and r.drew('I had to start again!'),
              'the launcher that starts next says it, code HC')
    with Run(binary, env, tmp, 'third', None, record) as r:
        check(record.is_file() and r.w.up('systems') and r.said('lastboot: HC said before'),
              'the record still there, the one after does not say it again')

    print("MENU's About ZyperOS, with the Last Restart row:")
    with Run(binary, env, tmp, 'about', None) as r:
        w = r.w
        ok = w.up('systems') and w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') != '')
        # The row by its name, in whichever of MENU's tabs has it: a tab's
        # rows read once round (rows() stops as the cursor is back where it
        # began), then L1 to the tab before. MENU opens on its first tab and
        # the tabs go round, so the last ones, where the row is, come first
        # that way. Every press here is a pass of MENU that paints, so the
        # walk is as many presses as the tabs have rows, and no more: 24
        # down each of five tabs took it past the check's time on a busy Mac.
        # A line a tab, so a run that is slow says where it is.
        found = False
        for _ in range(8):
            if not ok or found:
                break
            tab = w.state().get('screen', '')
            names = w.rows(most=24)
            print(f'  tab {tab}: {len(names)} rows', flush=True)
            found ='About ZyperOS' in names and w.to('down', 'About ZyperOS', None, most=len(names))
            if not found:
                was = w.state().get('screen')
                w.press('l1')
                ok = dw.until(lambda: r.proc.poll() is not None or w.state().get('screen') != was) and \
                    r.proc.poll() is None
        ok = ok and found
        w.press('a')
        check(ok and r.drew('Last Restart'), 'About ZyperOS opens, with the Last Restart row')
        w.press('a')
        check(r.said('about: A opened Report a Bug'), 'A opens Report a Bug')
        check(leave_report(r), 'its question, then its code')
        check(r.said('about: back from Report a Bug'), 'B: back on About ZyperOS')
        w.press('a')
        check(dw.until(lambda: w.text().count('about: A opened Report a Bug') == 2),
              'and A opens it again from there')

    if fails:
        print(f'check-restart-key: {len(fails)} failed (logs in {tmp})')
        return 1
    print("ok: the restart bubble's X, another press, said once, and About's A")
    return 0


if __name__ == '__main__':
    sys.exit(main())
