#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-cli: what the launcher does with a command line typed over SSH.

    python3 tools/cli-check.py build-native/zyperos

An option that asks one thing (--dump, --set...) answers and exits. It ends no
SSH session: it is typed over one, beside a launcher that runs. An option this
build does not have, or one with its value missing, starts nothing and exits
with 2, where it used to start a second launcher over the one running.

The SSH half needs Linux, where the launcher has an SSH: a stand-in for a
session, a process in a mount namespace of its own with that namespace's name
in the file src/sshlink.c keeps it in, is alive after each option and gone
after a launcher really starts. The file is this check's own
(ZYPEROS_DESK_SSH_NS), so no launcher of another check ends it.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIN = Path(sys.argv[1]).resolve()
OWN_NS = ['unshare', '--user', '--map-root-user', '--mount', '--propagation', 'unchanged']
failed = 0


def check(ok, what):
    global failed
    print(('  ok   ' if ok else '  FAIL ') + what)
    failed += not ok


def card(base):
    root = base / 'root'
    root.mkdir()
    shutil.copy(ROOT / 'config/systems.cfg',
                root / 'systems.cfg')
    for d in ('Roms', 'flags', 'userdata', 'shared'):
        (base / d).mkdir()
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(root), 'ZYPEROS_CARD': str(base),
                        'ZYPEROS_ROMS': str(base / 'Roms'), 'ZYPEROS_USERDATA': str(base / 'userdata'),
                        'ZYPEROS_SHARED': str(base / 'shared'), 'ZYPEROS_WEB': str(base),
                        'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'),
                        'ZYPEROS_FLAG_DIR': str(base / 'flags'), 'ZYPEROS_CTL_DIR': str(base / 'ctl'),
                        'ZYPEROS_DESK_SSH_NS': str(base / 'ssh.ns')}
    for k in ('ZYPEROS_AUTOLAUNCH', 'ZYPEROS_DESK_SOCK', 'ZYPEROS_DESK_FORCE'):
        env.pop(k, None)
    return env


def run(env, *args):
    """The exit code (None: still running after 20 s, so a launcher) and stderr"""
    try:
        r = subprocess.run([str(BIN), *args], env=env, cwd=ROOT, capture_output=True, text=True,
                           stdin=subprocess.DEVNULL, timeout=20)
    except subprocess.TimeoutExpired:
        return None, ''
    return r.returncode, r.stderr


def options(env):
    print('an option this build does not have:')
    for args in (['--no-such-option'], ['--no-such-option', 'PSP'], ['--shot', '/dev/null', '--no-such-option'],
                 ['--jump'], ['--set'], ['--coreopts']):
        rc, err = run(env, *args)
        name = next(a for a in reversed(args) if a.startswith('--'))
        check(rc == 2 and name in err, '%s: says so and exits with 2 (%s)' % (' '.join(args), rc))


def session(at):
    """A stand-in for a session: asleep in a mount namespace of its own, its name left where sshlink.c does"""
    p = subprocess.Popen(OWN_NS + ['sleep', '300'])
    own = os.readlink('/proc/self/ns/mnt')
    for _ in range(100):
        ns = os.readlink('/proc/%d/ns/mnt' % p.pid)
        if ns != own:
            break
        time.sleep(0.05)
    assert ns != own, 'the stand-in has no namespace of its own'
    at.write_text(ns)
    return p


def ssh(base, env):
    print('an option typed over SSH, a session open:')
    meta = base / 'none.tsv'
    meta.write_text('')
    at = base / 'ssh.ns'
    p = session(at)
    for args in (['--dump'], ['--set', 'tour.done=1'], ['--meta', str(meta)], ['--titles', str(meta)],
                 ['--game-rows', 'GB', 'x.gb'], ['--coreopts', 'PSP'], ['--no-such-option']):
        run(env, *args)
        alive = p.poll() is None and at.exists()
        check(alive, '%s: the session goes on' % ' '.join(a.replace(str(base), '') for a in args))
        if not alive:
            p.kill()
            p.wait()
            p = session(at)
    print('a launcher that starts, a session left by one before it:')
    q = subprocess.Popen([str(BIN)], env=env, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL)
    try:
        p.wait(20)
        gone = True
    except subprocess.TimeoutExpired:
        gone = False
    # The file goes a moment after the session does
    for _ in range(100):
        if not at.exists():
            break
        time.sleep(0.05)
    check(gone, 'it ends that session')
    check(not at.exists(), 'and forgets it')
    for x in (q, p):
        if x.poll() is None:
            x.kill()
        x.wait()


def main():
    with tempfile.TemporaryDirectory(prefix='zycli-') as d:
        env = card(Path(d))
        options(env)
        if not sys.platform.startswith('linux'):
            print('skipped: the SSH half (the launcher has an SSH on Linux alone)')
        elif not shutil.which('unshare') or subprocess.run(OWN_NS + ['true'], capture_output=True).returncode:
            print('skipped: the SSH half (no namespaces for an ordinary user here)')
        else:
            ssh(Path(d), env)
    return bool(failed)


if __name__ == '__main__':
    sys.exit(main())
