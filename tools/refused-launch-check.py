#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game its core refuses comes back to the shelf with the reason said.

    make check-refused-launch

DSperate refuses every DS game for a firmware.bin that is no dump (0 bytes,
Board #310), and Flycast an Atomiswave game with no awbios.zip in Bios/dc
(Board #323): both went straight back to the shelf with nothing on the screen.
The real host launcher, a card with a game of each, and a stand-in Diatom that
says it was started and exits as Diatom does for a refused game (4) or a
played one (0): each game started by ZYPEROS_AUTOLAUNCH, with no resident
Diatom to connect to.

- a DS game beside a 0-byte firmware.bin starts no Diatom, the file named;
- with a good one, or none, it starts;
- a refused Atomiswave game names Bios/dc/awbios.zip when that is not there,
  and is only said not to have started when it is;
- an MSX2 game starts no Diatom while Bios/ has no Machines folder, which
  blueMSX refuses every game without (Board #316), and starts with one;
- a refused DS game, whose shelf has no set to ask for, the same;
- one of the two, never both: a stand-in resident Diatom that refuses the
  game first, as on a handheld, and a pick of the player's in the core's
  settings: the question about them (Board #315's) and no word beside it; a
  missing awbios.zip is named and nothing asked; with no pick, only said;
- a game that ran says nothing."""
import os
import shutil
import socket
import sqlite3
import subprocess
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build-native/refused-launch'
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
GAMES = {'NDS': ('Nintendo DS', 'Mario Kart DS (USA).nds'),
         'AW': ('Atomiswave', 'mslug6.zip'),
         'MSX2': ('MSX2', 'Aleste (Japan).rom')}
DIATOM = '#!/bin/sh\ncase " $* " in *" --rom "*) echo run >> "$(dirname "$0")/ran.txt"; exit %d;; esac\nexit 0\n'
fails = []


def check(name, ok, got=None):
    print(('  ok   ' if ok else '  FAIL ') + name + ('' if ok else f'\n         got  {got}'))
    if not ok:
        fails.append(name)


def card():
    if OUT.exists():
        shutil.rmtree(OUT)
    for d in ('root', 'Roms', 'Bios/dc', 'userdata', 'shared', 'flags'):
        (OUT / d).mkdir(parents=True)
    rows = []
    for line in (ROOT / 'config/systems.cfg').read_text().splitlines():
        f = line.split('|')
        if line.startswith('sys|') and f[4] in GAMES:
            rows.append(line)
            folder, game = GAMES[f[4]]
            (OUT / 'Roms' / folder).mkdir(parents=True, exist_ok=True)
            (OUT / 'Roms' / folder / game).write_bytes(b'PK\3\4' + b'\0' * 4096)
        elif line.startswith('firmware|') or (not line.startswith('sys|') and len(f) >= 3 and f[1] in GAMES):
            rows.append(line)
    (OUT / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (OUT / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(OUT / 'root'),
                        'ZYPEROS_CARD': str(OUT), 'ZYPEROS_ROMS': str(OUT / 'Roms'),
                        'ZYPEROS_USERDATA': str(OUT / 'userdata'), 'ZYPEROS_SHARED': str(OUT / 'shared'),
                        # Its own flags: another run's power-off flag in /tmp
                        # ends the launcher before anything is said
                        'ZYPEROS_FLAG_DIR': str(OUT / 'flags'),
                        'ZYPEROS_WEB': str(OUT), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'),
                        'ZYPEROS_DIATOM_SOCKET': str(OUT / 'none.sock')}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    return env


def start(env, tag, code):
    """ZYPEROS_AUTOLAUNCH on `tag`'s game, with a Diatom that exits with
    `code`: how many games it was started for, and the launcher's log"""
    ran = OUT / 'root/ran.txt'
    ran.unlink(missing_ok=True)
    (OUT / 'root/diatom').write_text(DIATOM % code)
    (OUT / 'root/diatom').chmod(0o755)
    r = subprocess.run([str(BIN)], env=env | {'ZYPEROS_AUTOLAUNCH': f'{tag}\t{GAMES[tag][1]}'},
                       cwd=ROOT, capture_output=True, text=True, errors='replace', timeout=60)
    return (len(ran.read_text().split()) if ran.exists() else 0), r.stderr


def resident(path, ran):
    """A resident Diatom that refuses every game sent to it, on `path`"""
    srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    srv.bind(str(path))
    srv.listen(4)

    def serve():
        while True:
            try:
                c, _ = srv.accept()
            except OSError:
                return
            try:
                c.sendall(b'READY\tversion=1\tstate=idle\n')
                for line in c.makefile('r', errors='replace'):
                    if line.startswith('RUN\t'):
                        ran.append(line)
                        c.sendall(b'ERROR\tcode=game_rejected\tmsg=the core refused the game\n')
            except OSError:
                pass

    threading.Thread(target=serve, daemon=True).start()
    return srv


def pick(tag, on):
    """A pick of the player's in `tag`'s core settings, or none"""
    lib = OUT / 'shared/.zyperos/library.db'
    lib.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(lib)
    with con:
        con.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
        con.execute("DELETE FROM settings WHERE key LIKE 'coreopt%'")
        if on:
            con.execute('INSERT INTO settings(key, value) VALUES(?, ?)', (f'coreopt.{tag}.check_option', 'on'))
    con.close()


def refused_twice(env, tag):
    """`tag`'s game refused by the resident and by the one started after it:
    what the player got, 'asked', 'said' or both. The question waits for an
    answer nobody gives here, so the launcher is told to stop, which is one"""
    ran, sock = [], Path(tempfile.gettempdir()) / f'zyrefused-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    srv = resident(sock, ran)
    (OUT / 'root/diatom').write_text(DIATOM % 4)
    (OUT / 'root/diatom').chmod(0o755)
    log = OUT / 'twice.log'
    with open(log, 'w') as f:
        p = subprocess.Popen([str(BIN)], cwd=ROOT, stdout=f, stderr=subprocess.STDOUT,
                             env=env | {'ZYPEROS_AUTOLAUNCH': f'{tag}\t{GAMES[tag][1]}',
                                        'ZYPEROS_DIATOM_SOCKET': str(sock)})
        end = time.time() + 40
        while time.time() < end and p.poll() is None and ': asked' not in log.read_text(errors='replace'):
            time.sleep(0.05)
        # B's answer, as a stop gives it: what comes after the question too
        if p.poll() is None:
            p.terminate()
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
    srv.close()
    sock.unlink(missing_ok=True)
    text = log.read_text(errors='replace')
    got = ['asked'] * text.count('before its first frame with') + ['said'] * text.count(': said why, and nothing asked')
    return len(ran), got, text


if not BIN.exists():
    print(f'check-refused-launch: no {BIN} (make native)')
    raise SystemExit(1)
env = card()
bios = OUT / 'Bios'
(bios / 'firmware.bin').write_bytes(b'')
n, log = start(env, 'NDS', 0)
check('a DS game beside a 0-byte firmware.bin starts no Diatom', n == 0, n)
check('and the file is named', 'refused: Bios/firmware.bin is 0 bytes' in log, log[-600:])
(bios / 'firmware.bin').write_bytes(b'\0' * 262144)
n, log = start(env, 'NDS', 0)
check('with a 256 KB one it starts', n == 1 and 'refused the game' not in log and 'refused: ' not in log, (n, log[-600:]))
(bios / 'firmware.bin').unlink()
n, log = start(env, 'NDS', 0)
check('and with none', n == 1 and 'refused the game' not in log and 'refused: ' not in log, (n, log[-600:]))
n, log = start(env, 'NDS', 4)
check('a DS game the core refuses is said not to have started',
      n == 1 and 'dsperate refused the game\n' in log, (n, log[-600:]))
n, log = start(env, 'MSX2', 0)
check('an MSX2 game with no Bios/Machines starts no Diatom, the folder named',
      n == 0 and 'refused: Bios/Machines/ is not on the card\n' in log, (n, log[-600:]))
(bios / 'Machines').mkdir()
n, log = start(env, 'MSX2', 0)
check('and with it, it starts', n == 1 and 'refused: ' not in log, (n, log[-600:]))
n, log = start(env, 'AW', 4)
check('a refused Atomiswave game asks for Bios/dc/awbios.zip',
      n == 1 and 'flycast2021 refused the game, and there is no Bios/dc/awbios.zip\n' in log, (n, log[-600:]))
(bios / 'awbios.zip').write_bytes(b'PK')
n, log = start(env, 'AW', 4)
check('loose in Bios/ is not where the core looks', 'there is no Bios/dc/awbios.zip\n' in log, log[-600:])
(bios / 'dc/awbios.zip').write_bytes(b'PK')
n, log = start(env, 'AW', 4)
check('with it there, it is not asked for', n == 1 and 'flycast2021 refused the game\n' in log, (n, log[-600:]))
n, log = start(env, 'AW', 0)
check('a game that ran says nothing', n == 1 and 'refused the game' not in log and 'refused: ' not in log, (n, log[-600:]))
pick('NDS', True)
n, got, log = refused_twice(env, 'NDS')
check('refused with a pick in its core settings: the question, and no word beside it',
      n == 1 and got == ['asked'], (n, got, log[-900:]))
pick('NDS', False)
n, got, log = refused_twice(env, 'NDS')
check('refused with no pick: said not to have started, once, and nothing asked',
      n == 1 and got == ['said'], (n, got, log[-900:]))
(bios / 'dc/awbios.zip').unlink()
pick('AW', True)
n, got, log = refused_twice(env, 'AW')
check('refused for a missing awbios.zip, with a pick: the file named, and nothing asked',
      n == 1 and got == ['said'] and 'there is no Bios/dc/awbios.zip\n' in log, (n, got, log[-900:]))
if fails:
    print(f'check-refused-launch: {len(fails)} FAILED')
    raise SystemExit(1)
print('check-refused-launch: ok')
