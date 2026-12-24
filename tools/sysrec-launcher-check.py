#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-sysrec's second half: a recording of the whole system as a player
makes one on the launcher's screens (src/sysrec_screen.h, DESIGN.md 11.61), in
desk mode over its control socket, with the real encoder and the capture over
a source made here (tools/zycap-fake.c).

MENU+L1 let go is a screenshot and no recording; held, no screenshot and a
recording, which runs as the player goes on and ends as it is held again: one
video in Screenshots/ZyperOS, as long as it ran. The capture hears from the
launcher that its screen may be seen, that it is hidden before the keyboard is
up, and that it may be seen again after (src/private.h).
build-native/ must have zyperos, zyrec and zycap-fake."""
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('menukeys_check', ROOT / 'tools/menukeys-check.py')
mk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mk)
ask, check, until = mk.ask, mk.check, mk.until


def main():
    built = ROOT / 'build-native'
    # A socket's name is short: not in the folder macOS gives for these
    tmp = Path(tempfile.mkdtemp(prefix='zysr.', dir='/tmp'))
    base = tmp / 'card'
    for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web'):
        (base / d).mkdir(parents=True)
    (tmp / 'flags').mkdir()
    sfc = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
           if l.startswith('sys|') and l.split('|')[4] == 'SFC']
    (base / 'ZyperOS/systems.cfg').write_text(sfc[0] + '\n')
    (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    shutil.copy(built / 'zyrec', base / 'ZyperOS/zyrec')
    shutil.copy(built / 'zycap-fake', base / 'ZyperOS/zycap')
    folder = base / 'Roms' / sfc[0].split('|')[2]
    folder.mkdir(parents=True)
    for g in mk.GAMES:
        (folder / f'{g}.sfc').touch()
    env = dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
               ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
               ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
               ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'))
    subprocess.run([str(mk.BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    (base / 'ZyperOS/.last').write_text('SFC\nAlpha.sfc\n\n')
    sock = tmp / 'desk.sock'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    logfile = tmp / 'launcher.log'
    p = subprocess.Popen([str(mk.BINARY), '--device', 'brick'], env=env, stdout=open(logfile, 'w'),
                         stderr=subprocess.STDOUT)
    shots = base / 'Screenshots/ZyperOS'

    def files(end):
        return sorted(shots.glob(f'*.{end}')) if shots.is_dir() else []

    def said(what):
        return logfile.read_text(errors='replace').count(what)

    def chord(secs):
        ask(sock, 'press menu')
        time.sleep(0.2)
        ask(sock, 'press l1')
        time.sleep(secs)
        ask(sock, 'release l1')
        time.sleep(0.1)
        ask(sock, 'release menu')

    try:
        until(lambda: sock.exists() or p.poll() is not None, bool, 10.0)
        check(sock.exists(), 'the control socket is up')
        if not sock.exists():
            print(logfile.read_text()[-2000:])
            return 1
        time.sleep(1.0)

        chord(0.05)
        got = until(lambda: files('png'), bool, 8.0)
        time.sleep(0.8)
        check(len(got) == 1 and not files('mp4') and not said('sysrec:'), 'let go: a screenshot, and no recording')

        chord(1.0)
        began = time.time()
        check(until(lambda: said('zyrec: 320x240'), bool, 10.0) == 1, 'held: a recording')
        check(until(lambda: said('the screen may be seen'), bool, 5.0) == 1, 'the capture hears that the screen may be seen')
        ask(sock, 'tap right 40')
        time.sleep(1.0)

        # The keyboard: Search Games, in MENU
        ask(sock, 'tap menu 40')
        time.sleep(1.0)
        if os.environ.get('SYSREC_KEEP'):
            ask(sock, f'shot {os.environ["SYSREC_KEEP"]}/menu.png')
            print(ask(sock, 'state'))
        ask(sock, 'tap a 40')
        hid = until(lambda: said('the screen is hidden'), bool, 5.0)
        time.sleep(0.5)
        if os.environ.get('SYSREC_KEEP'):
            ask(sock, f'shot {os.environ["SYSREC_KEEP"]}/keys.png')
        check(hid == 1, 'the keyboard is up: hidden')
        ask(sock, 'tap start 40')
        time.sleep(0.6)
        ask(sock, 'tap b 40')
        check(until(lambda: said('the screen may be seen'), lambda n: n == 2, 5.0) == 2, 'and gone: seen again')

        ran = time.time() - began
        chord(1.0)
        got = until(lambda: files('mp4'), bool, 10.0)
        check(len(got) == 1 and len(files('png')) == 1, f'held again: one video, and no screenshot ({[f.name for f in got]})')
        if got:
            out = subprocess.run([str(built / 'zyrec-check'), '--read', str(got[0])], capture_output=True, text=True).stdout
            secs = float(out.split(' v=')[1].split()[0]) if ' v=' in out else 0
            check(abs(secs - ran) < 1.5 and out.startswith('codec=h264'), f'as long as it ran ({secs:.1f} s of {ran:.1f}: {out.strip()})')
        check(until(lambda: said(', 0 ms') + said(': saved, '), bool, 5.0) == 1, 'and it is said on the screen')
        check(not said('did not say it is hidden'), 'the launcher never waited for an answer that did not come')
        ask(sock, 'quit')
        try:
            p.wait(10)
        except subprocess.TimeoutExpired:
            pass
    finally:
        if p.poll() is None:
            p.kill()
        if mk.fails:
            print(logfile.read_text(errors='replace')[-3500:])
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print('sysrec, on the launcher: ' + (f'{len(mk.fails)} failed' if mk.fails else 'all passed'))
    return 1 if mk.fails else 0


if __name__ == '__main__':
    sys.exit(main())
