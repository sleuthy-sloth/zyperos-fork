#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""ash-wait-check.py SHELL...: the shell's wait ends with SIGCHLD blocked.

SHELL... is the shell's command line ("bash", "busybox sh", or a built
system's own: "TARGET/lib/ld-linux-aarch64.so.1 --library-path ... sh").
It is started as a port's thread starts a script: with the signals blocked
that SDL blocks in every thread it makes (SDL2's SDL_systhread.c, sig_list),
which fork and exec hand on. BusyBox's ash never woke there
(board/zyperos/patches/busybox). The system's build runs this on the ash it
made (board/zyperos/ports-post-build.sh), `make check-ashwait` on the
computer's bash. An old dash (0.5.10, macOS's) has the fault as well.
"""
import os
import signal
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

SDL = [getattr(signal, "SIG" + n) for n in
       ("HUP", "INT", "QUIT", "PIPE", "ALRM", "TERM", "CHLD", "WINCH", "VTALRM", "PROF")]
LIMIT = 5

# name, script, what it prints. The child outlives the shell's first look at
# it in the first two, so wait has to sleep; it is gone already in the third.
CASES = [
    ("wait ends with its child", "sleep 1 & wait $!; echo end=$?", "end=0"),
    ("and has the child's status", "(sleep 1; exit 7) & wait $!; echo end=$?", "end=7"),
    ("a child gone before the wait", "(exit 3) & sleep 1; wait $!; echo end=$?", "end=3"),
    ("a wait for them all", "sleep 1 & sleep 1 & wait; echo end=$?", "end=0"),
    ("a trap still ends it", "trap 'echo trap; exit 0' USR1; (sleep 1; kill -USR1 $$) & "
                             "sleep 4 > /dev/null 2>&1 & wait $!; echo end", "trap"),
]


def run(shell, script, blocked):
    def mask():
        signal.pthread_sigmask(signal.SIG_BLOCK if blocked else signal.SIG_UNBLOCK, SDL)
    p = subprocess.Popen(shell + ["-c", script], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         text=True, preexec_fn=mask, start_new_session=True)
    try:
        return p.communicate(timeout=LIMIT)[0].strip()
    except subprocess.TimeoutExpired:
        return "still waiting after %d s" % LIMIT
    finally:
        try:
            os.killpg(p.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        p.wait()


def main():
    shell = sys.argv[1:]
    if not shell:
        sys.exit(__doc__.split("\n")[0])
    fails = 0
    jobs = [(blocked,) + case for blocked in (False, True) for case in CASES]
    with ThreadPoolExecutor(len(jobs)) as pool:
        said = pool.map(lambda j: run(shell, j[2], j[0]), jobs)
        for (blocked, name, _, want), got in zip(jobs, said):
            good = got == want
            fails += not good
            print("  %s %s, %s%s" % ("ok  " if good else "FAIL", name,
                                     "SIGCHLD blocked" if blocked else "no signal blocked",
                                     "" if good else ": " + repr(got)))
    print("ash-wait-check: %s" % ("%d failed" % fails if fails else "all passed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
