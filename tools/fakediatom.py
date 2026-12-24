#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A stand-in Diatom, for the checks that ask what a start handed over.

    fakediatom.install(root)      # root/diatom: the launcher starts it itself

It listens on --socket as Diatom does (READY to a connection), writes every
line it is sent, and answers a RUN with RUNNING and, once the lines sent with
the game have come (SETIDLE is the last), EXIT reason=user. Beside itself, in
the root it is installed in:

- diatom-lines.txt: the lines, as they came, "START <pid>" before each
  process's own;
- diatom-args.txt: each RUN's keys as arguments, one a line ("--rom" and its
  value), and a line "--" after them;
- diatom-dies: a number, how many games it dies with as they load, before
  RUNNING; each takes one away;
- diatom-ends: how the games end instead of EXIT reason=user: "crash" (EXIT
  reason=crash, then gone, as a signal in a core), "gone" (no word at all, as
  a kill), or "quit" (played until STOP comes, then as "crash");
- diatom-badpop: while it is there, SETPOP is answered with ERROR code=bad_pop,
  as when the menu sound's file is missing or damaged;
- diatom-leaves: while it is there, a Diatom says READY and is gone;
- diatom-err.txt: what it says itself, a fault of its own among it.

It ends by itself when nothing has asked anything of it for 20 s, so a check
that is stopped leaves none behind."""
import os
import shutil
import socket
import sys
from pathlib import Path


def install(root):
    to = Path(root) / 'diatom'
    shutil.copy(__file__, to)
    to.chmod(0o755)
    return to


def games(root):
    """The starts so far: each RUN's keys, a dict, "--rom" to its value"""
    f, out, cur = Path(root) / 'diatom-args.txt', [], []
    for line in f.read_text().splitlines() if f.exists() else []:
        if line == '--':
            out.append({cur[i]: cur[i + 1] for i in range(0, len(cur) - 1, 2)})
            cur = []
        else:
            cur.append(line)
    return out


def main():
    root = Path(__file__).resolve().parent
    if '--socket' not in sys.argv:
        with open(root / 'diatom-lines.txt', 'a') as f:
            f.write('NO SOCKET\t' + '\t'.join(sys.argv[1:]) + '\n')
        return 0
    # Not the launcher's own output: it stays up after the launcher, and a check
    # that reads that output to its end would wait for this one's end too
    with open(root / 'diatom-err.txt', 'a') as f:
        os.dup2(f.fileno(), 1)
        os.dup2(f.fileno(), 2)
    path = sys.argv[sys.argv.index('--socket') + 1]
    s = socket.socket(socket.AF_UNIX)
    s.bind(path + '.new')
    s.listen(1)
    os.rename(path + '.new', path)
    s.settimeout(20)
    with open(root / 'diatom-lines.txt', 'a') as f:
        f.write(f'START {os.getpid()}\n')
    while True:
        try:
            c, _ = s.accept()
        except socket.timeout:
            return 0
        c.settimeout(20)
        c.sendall(b'READY\tproto=14\tstate=idle\n')
        if (root / 'diatom-leaves').exists():
            return 0
        buf, playing = b'', False
        while True:
            try:
                got = c.recv(65536)
            except (socket.timeout, ConnectionError):
                break
            if not got:
                break
            buf += got
            while b'\n' in buf:
                line, buf = buf.split(b'\n', 1)
                line = line.decode()
                with open(root / 'diatom-lines.txt', 'a') as f:
                    f.write(line + '\n')
                verb = line.split('\t')[0]
                if verb == 'SETPOP' and (root / 'diatom-badpop').exists():
                    c.sendall(b'ERROR\tcode=bad_pop\tmsg=move.wav\n')
                if verb == 'RUN':
                    dies = root / 'diatom-dies'
                    left = int(dies.read_text()) if dies.exists() else 0
                    if left > 0:
                        dies.write_text(str(left - 1))
                        c.sendall(b'ERROR\tcode=crash\tmsg=SIGSEGV\n')
                        os._exit(139)
                    with open(root / 'diatom-args.txt', 'a') as f:
                        for kv in line.split('\t')[1:]:
                            k, _, v = kv.partition('=')
                            f.write(f'--{k}\n{v}\n')
                        f.write('--\n')
                    playing = True
                    c.sendall(b'RUNNING\n')
                elif verb == 'SETIDLE' and playing or verb == 'STOP':
                    how = root / 'diatom-ends'
                    how = how.read_text() if how.exists() else ''
                    if how == 'quit' and verb == 'SETIDLE':
                        continue
                    if how:
                        if how != 'gone':
                            c.sendall(b'EXIT\treason=crash\tsignal=SIGSEGV\n')
                        os._exit(139)
                    playing = False
                    c.sendall(b'EXIT\treason=user\n')
        c.close()


if __name__ == '__main__':
    sys.exit(main())
