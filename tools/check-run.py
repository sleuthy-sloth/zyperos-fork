#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check's runner: every check at once, a few at a time, each into a log.

    tools/check-run.py [-j N] [--shard I/N] [--preflight [S]] [--declared WHAT] CHECK...
    tools/check-run.py --times-from LOG...

The Makefile's `check` builds what more than one check needs first (the host
launcher, the ScreenScraper header: check-prep), then hands the list here.
Each check runs as `make --no-print-directory CHECK`, its output in
build-native/check-logs/CHECK.log; a line is printed as each one ends, the
whole log of each that failed at the end, and the slowest few. Exit status 1
when any failed.

N is the number of cores unless -j or CHECK_JOBS says otherwise; -j 1 is the
old one-after-another run. The longest checks start first (their usual
times, below), so the wall time is the longest single check rather than the
last one to be reached; one no run has timed starts before them (a new one
may be slow).

--shard I/N (make check CHECK_SHARD=I/N) runs the I-th of N parts of the list,
as CI's Linux job does on ten runners at once: the checks dealt out by their
times in tools/check-times.tsv, the longest first, each to the part with the
least so far, so every part's own copy of this script deals the same hand
whatever its runner's last run took. A check in SPLIT runs in every part and
does its own I-th of N (CHECK_SHARD is in its environment): check-i18n-shots,
one launcher a screen, a language and a handheld, was 1546 of a 1941 s run on
CI's three cores (2026-11-21), longer than every other check together.
--times-from reads the "ok  check-x  12.3 s" lines of CI's job logs (gh run
view RUN --log, one log a part or all in one) into tools/check-times.tsv.

What a check says of itself is in its own file, mk/checks/NAME.mk, on lines
that start "#@", beside its CHECKS line and its row of docs/building.md:

    #@ slots: 1          it is heavy: it holds one of the heavy slots
    #@ slots: all        it holds every heavy slot (a pool of its own, a
                         process a core: nothing else heavy beside it)
    #@ slots: 1 if FLAG  heavy only when make's FLAG is set (Docker's)
    #@ limit: 900        its time limit, in seconds, over the one its
                         times give it
    #@ handhelds         it reads config/handhelds or goes over the
                         handhelds: make check-handhelds runs it
                         (tools/handheld-checks.py finds one that does and
                         says nothing)
    #@ headless: no      it needs a video driver of its own (below)
    #@ quiet             it measures real time: it runs in the quiet lane
                         (below), alone

A word it does not know, or a value it cannot read, stops the run before
anything runs (exit 2): a slot asked as "#@ slot: 1" would otherwise be a
heavy check run as a light one, and nothing would say so.

A heavy check takes its slots first, the same slots for every make check of
this user on this computer, in any worktree, CHECK_HEAVY_SLOTS (2) of them:
five sessions' runs at once once put the load past 30 and desk mode's
presses were lost (2026-11-20). A slot is a lock on a file in the user's own
cache (~/Library/Caches/ZyperOS/heavy-slots on a Mac,
~/.cache/zyperos/heavy-slots elsewhere; CHECK_HEAVY_DIR), so a run that dies
lets go of it; the file says who holds it. The folder must be the user's
own and written by nobody else, and a slot is never a link: anything else is
refused. While the heavy ones wait, the rest go on. Not on CI (CI is set): a
runner is one run. CHECK_HEAVY_SLOTS=0 takes none. A check that holds more
than one takes them all in one go or none and waits, never one and then the
rest, so two runs that each want more than is free cannot hold a part each
and wait for the other. check-i18n-shots, a pool of processes one a core
(tools/i18n-shots.py), is as much load as every heavy check at once: it
says "slots: all", so none runs beside it; the light ones still do.

The quiet lane: a check that measures real time (a hold of half a second,
a frame counted after a cut, a caller that waited under 100 ms, the passes
of a game) says "#@ quiet". It runs after every other check of the run has
ended, one at a time, holding every heavy slot (so no heavy check of another
run starts beside it either), with nothing else of the run going on. On a
loaded Mac those checks failed one night in four ways that each passed alone
(check-sync, check-gblink, check-libpop, check-usbhang, 2026-12-13); their
causes are fixed in each check, and the lane keeps the rest of the suite's
load from being one more.

Every check has a time limit. It runs in a process group of its own (its
make leads it), and one that hangs is stopped with everything it started:
TERM to its group and every process under it, KILL GRACE s later to whatever
is left. It fails, "timed out ..." on its line and at the end of its log,
which keeps what it wrote until then, and the run goes on to the rest. A
hang is a check past its limit, LIMIT_TIMES times the longest of its times on
record (LIMIT_FLOOR s at least, NEW_LIMIT for a check no run has timed, "#@
limit" over these), that has written nothing to its log for QUIET s; or one
past HARD_TIMES its limit (HARD_FLOOR s at least) whatever it writes
(PYTHONUNBUFFERED is set for each check, so a Python check's lines reach its
log as it says them, not in one block at its end). A
check that is only slow goes on: one that calls the computer's sync, which
flushes every disk the Mac has mounted, the network ones too, took 56 s
alone where it takes 3 s, its steps still said one after another
(2026-12-13). A shot that waited forever for keys held check-i18n-shots for
95 minutes (2026-12-13); now a hang costs its limit and QUIET, and the run
still says every other check's verdict.

Its times on record: this worktree's last run (build-native/check-logs/
times.tsv), and this user's record of the last RECORD passing runs of each
check on this computer, in any worktree (check-times.tsv in the same cache
folder as the slots; CHECK_TIMES_FILE moves it); on CI, CI's table. A check's
usual time is the middle of its record, else its last run's, else CI's.
tools/merge-train.py gives its Docker half a record of its own, as a check
in Ubuntu on this Mac's Docker takes longer than here.

--preflight [S] (make preflight) runs only the checks whose usual time is
under S seconds (PREFLIGHT_UNDER, 60), every check no run has timed yet,
and with --touched BASE every check the changes since BASE touch however
long it takes (tools/checkdeps.py: what each reads, from make's database),
which make preflight then runs in Ubuntu too (tools/linux-run.py): 395 of the 412 of 2026-12-13, 33 minutes of one core's work, which is
a few minutes on every core, where the whole suite takes over half an hour.
Five of seven failures in one night's trains were checks that fail in under
three seconds, each found at the end of a 75-minute train; the train runs
this first (tools/merge-train.py) and stops at its failures, all of them said
at once. A pull request is ready for a train once make preflight passes on
main with it merged. The rest of the checks still run in the train's make
check: the preflight finds the quick failures early, it replaces nothing.

--declared WHAT runs only the checks that say "#@ WHAT": make check-handhelds
is --declared handhelds, for a pull request that adds a handheld or a row of
one.

Every check is headless: SDL_VIDEODRIVER=dummy is in its environment
(HEADLESS), so no launcher, Diatom or other SDL program a check starts opens
a window on the desktop of whoever is using the computer. That is all it
changes. ZYPEROS_HEADLESS, which also turns the launcher's desk mode and its
sounds off, stays each check's own to set, as each did before; so does
SDL_RENDER_DRIVER: named, SDL builds the renderer another way than desk
mode's own fall back to software in a window with no GPU, and
check-mp4quit's first shot of the home came out black (2026-12-13). Desk
mode's checks set ZYPEROS_DESK_FORCE (desk mode in the dummy window,
src/device/desk.c); a check that started the launcher with no driver at all
put desk mode's window on the Mac's desktop. One that says "#@ headless: no"
runs without it. The Makefile exports the same to a check run alone (make
check-NAME).

A check that passed but said it skipped (a line with "skipped" in its log, as
"check-gblink: skipped, no Gambatte built for this computer" or "skipped: no
SDL2"; an "ok" line's own words aside) is named at the end, a "skip" line
each with what it said: a skip is a pass that checked nothing, never a
silent one.

Two checks never share a file: each writes its own build-native/ folder or a
temp path with its process id in it (Makefile, check-* rules), and Hare's
listen on ports the kernel picks. A check that needs the network or a device
is not in the list.
"""
import argparse
import fcntl
import os
from pathlib import Path
import re
import signal
import stat
import statistics
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parent.parent
LOGS = ROOT / 'build-native' / 'check-logs'
TIMES = LOGS / 'times.tsv'
# CI's own times, for the parts: a runner has no last run
CI_TIMES = ROOT / 'tools' / 'check-times.tsv'
# A check the table has not met yet: as long as a middling one
NEW_CHECK = 15.0

# In every part, each doing its own share (CHECK_SHARD=I/N)
SPLIT = {'check-i18n-shots'}

# What each check says of itself: mk/checks/NAME.mk's "#@ word: value" lines
DECL_DIR = ROOT / 'mk' / 'checks'
DECL = re.compile(r'^#@\s*([a-z-]+)\s*(?::\s*(.*?))?\s*$')
SLOTS_RE = re.compile(r'(all|[1-9]\d*)(?:\s+if\s+([A-Z][A-Z0-9_]*))?')

CACHE = (Path.home() / 'Library/Caches/ZyperOS' if sys.platform == 'darwin' else
         Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache') / 'zyperos')
SLOTS_DIR = Path(os.environ.get('CHECK_HEAVY_DIR') or CACHE / 'heavy-slots')

# The time limits: LIMIT_TIMES its longest time on record, LIMIT_FLOOR s at
# least, NEW_LIMIT with none; past it, QUIET s with nothing written is a
# hang, and HARD_TIMES the limit (HARD_FLOOR s at least) is one whatever is
# written; GRACE s between TERM and KILL
LIMIT_TIMES = 3.0
LIMIT_FLOOR = 120.0
NEW_LIMIT = 3600.0
QUIET = 120.0
HARD_TIMES = 3.0
HARD_FLOOR = 3600.0
GRACE = 5.0
# This user's record: the last RECORD passing times of each check
RECORD_FILE = Path(os.environ.get('CHECK_TIMES_FILE') or CACHE / 'check-times.tsv')
RECORD = 5
PREFLIGHT_UNDER = 60.0

# No window on anyone's desktop: every check's environment, unless it says
# "#@ headless: no"
HEADLESS = {'SDL_VIDEODRIVER': 'dummy'}
# A Python check's lines in its log as it says them, not in one block at its
# end: a check still writing is not a hang (watch); and a Python process's
# stacks written out when it is aborted, as a hang is before it is stopped
# (snapshot)
SAID = {'PYTHONUNBUFFERED': '1', 'PYTHONFAULTHANDLER': '1'}
# The processes of a hang sampled for their stacks (a Mac's sample), at most
SAMPLES = 4

# A line saying a check (or a part of it) skipped: not a test's own "ok ..."
# line, nor a recipe echoed into the log
SKIPPED = re.compile(r'^(?!\s*(?:ok|PASS|FAIL|pass|fail)\b)(?!.*\becho\b).*\bskipped\b.*$', re.M)
# How a check is run (tools/check-run-check.py runs a stand-in)
MAKE = ['make', '--no-print-directory']


def read_times(path):
    try:
        rows = (line.split('\t') for line in path.read_text().splitlines())
        return {r[0]: float(r[1]) for r in rows if len(r) == 2}
    except (OSError, ValueError):
        return {}


def read_record(path):
    """This user's record: each check's last passing times, the newest first"""
    got = {}
    try:
        for line in path.read_text().splitlines():
            name, _, said = line.partition('\t')
            try:
                got[name] = [float(t) for t in said.split()][:RECORD]
            except ValueError:
                continue
    except OSError:
        pass
    return {c: t for c, t in got.items() if t}


def add_to_record(path, took):
    """took's times put first in the record, under a lock: other runs, in
    other worktrees, write it too"""
    if not took:
        return
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        with open(path.with_name(path.name + '.lock'), 'a') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            rec = read_record(path)
            for c, t in took.items():
                rec[c] = ([round(t, 2)] + rec.get(c, []))[:RECORD]
            fd, tmp = tempfile.mkstemp(prefix='.check-times-', dir=path.parent)
            with os.fdopen(fd, 'w') as f:
                f.write(''.join(f'{c}\t{" ".join("%g" % t for t in rec[c])}\n' for c in sorted(rec)))
            os.replace(tmp, path)
    except OSError as e:
        print(f'check-run: could not keep the times in {path}: {e}', file=sys.stderr)


class Times:
    """A check's times on record: this user's record of passing runs, this
    worktree's last run, CI's table"""

    def __init__(self, record, last, ci, on_ci):
        self.record, self.last, self.ci, self.on_ci = record, last, ci, on_ci

    def usual(self, check):
        if self.record.get(check):
            return statistics.median(self.record[check])
        if check in self.last:
            return self.last[check]
        return self.ci.get(check)

    def limit(self, check, decl):
        if 'limit' in decl:
            return float(decl['limit'])
        seen = list(self.record.get(check, []))
        if check in self.last:
            seen.append(self.last[check])
        if self.on_ci and check in self.ci:
            seen.append(self.ci[check])
        return max(LIMIT_FLOOR, LIMIT_TIMES * max(seen)) if seen else NEW_LIMIT


def flag_set(name):
    """A make variable given on the command line or in the environment"""
    if os.environ.get(name):
        return True
    return bool(re.search(r'(^|\s)%s=\S' % name, os.environ.get('MAKEFLAGS', '')))


def declared(check):
    """What mk/checks/CHECK.mk says of CHECK: {word: value}, a word with no
    value True"""
    try:
        text = (DECL_DIR / f'{check}.mk').read_text()
    except OSError:
        return {}
    got = {}
    for line in text.splitlines():
        m = DECL.match(line)
        if m:
            got[m.group(1)] = True if m.group(2) is None else m.group(2)
    return got


def declaration_problems(check, decl):
    """What is wrong with what CHECK says of itself, a line each"""
    bad = []
    where = f'mk/checks/{check}.mk'
    for word, value in decl.items():
        if word == 'slots':
            if value is True or not SLOTS_RE.fullmatch(value):
                bad.append(f'{where}: "#@ slots: {value}" is not a number of slots or "all" '
                           f'(and "if FLAG")')
        elif word == 'limit':
            try:
                if value is True or float(value) <= 0:
                    raise ValueError
            except ValueError:
                bad.append(f'{where}: "#@ limit: {value}" is not a number of seconds')
        elif word == 'handhelds':
            if value is not True:
                bad.append(f'{where}: "#@ handhelds" takes no value')
        elif word == 'headless':
            if value != 'no':
                bad.append(f'{where}: "#@ headless" is only ever "#@ headless: no"')
        elif word == 'quiet':
            if value is not True:
                bad.append(f'{where}: "#@ quiet" takes no value')
        else:
            bad.append(f'{where}: "#@ {word}" is not something a check says of itself '
                       f'(slots, limit, handhelds, headless, quiet)')
    return bad


def slots_wanted(decl, count):
    """How many of count slots a check holds: 0, one, or more, by its
    "#@ slots" (its FLAG set, for one with "if FLAG")"""
    m = SLOTS_RE.fullmatch(decl.get('slots') or '') if decl.get('slots') is not True else None
    if not m or count <= 0:
        return 0
    n, flag = m.groups()
    if flag and not flag_set(flag):
        return 0
    return count if n == 'all' else min(int(n), count)


def check_env(base, decl):
    """A check's environment: headless, unless it says it is not, and its
    Python's lines unbuffered"""
    env = dict(base, **SAID)
    if decl.get('headless') == 'no':
        for k in HEADLESS:
            env.pop(k, None)
    else:
        env.update(HEADLESS)
    return env


def parse_shard(s):
    m = re.fullmatch(r'(\d+)/(\d+)', s or '')
    if not m or not 1 <= int(m.group(1)) <= int(m.group(2)):
        raise argparse.ArgumentTypeError(f'a shard is I/N with 1 <= I <= N, not {s!r}')
    return int(m.group(1)), int(m.group(2))


def shard(checks, i, n, times):
    """The I-th of N parts of checks, in their own order: the SPLIT ones and
    those dealt to it, longest first, each to the part with the least time so
    far (the lowest part on a tie). Depends on nothing but the list and the
    table, so every part deals the same."""
    rest = sorted((c for c in checks if c not in SPLIT), key=lambda c: (-times.get(c, NEW_CHECK), c))
    loads = [0.0] * n
    mine = {c for c in checks if c in SPLIT}
    for c in rest:
        k = min(range(n), key=lambda k: (loads[k], k))
        loads[k] += times.get(c, NEW_CHECK)
        if k == i - 1:
            mine.add(c)
    return [c for c in checks if c in mine]


class Refused(Exception):
    pass


class Slots:
    """CHECK_HEAVY_SLOTS locks in SLOTS_DIR, one heavy check each, shared by
    every run of this user on the computer. flock: let go when the holder
    ends, however. The folder is made 0700 and must be the user's own and
    written by nobody else, a slot a plain file of the user's opened with
    O_NOFOLLOW: a folder or link another user planted is refused (Refused),
    never written through."""

    def __init__(self, count, where=None):
        self.count, self.where = count, Path(where or SLOTS_DIR)

    def folder(self):
        self.where.mkdir(mode=0o700, parents=True, exist_ok=True)
        st = os.lstat(self.where)
        if not stat.S_ISDIR(st.st_mode) or st.st_uid != os.getuid() or st.st_mode & 0o022:
            raise Refused(f'{self.where} is not a folder of this user\'s that only it writes '
                          f'(owner {st.st_uid}, mode {stat.filemode(st.st_mode)}): remove it, or set '
                          f'CHECK_HEAVY_DIR')
        return self.where

    def open_slot(self, k):
        path = self.folder() / f'slot-{k}'
        try:
            fd = os.open(path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
        except OSError as e:
            raise Refused(f'{path}: {e.strerror} (a link, or not this user\'s)') from e
        st = os.fstat(fd)
        if not stat.S_ISREG(st.st_mode) or st.st_uid != os.getuid():
            os.close(fd)
            raise Refused(f'{path} is not a plain file of this user\'s')
        return os.fdopen(fd, 'r+')

    def take(self, check, n=1):
        """n slots held, all at once: an open file for one, a list of them
        for more; or None while fewer than n are free, and then none held"""
        if self.count <= 0:
            return True
        n = max(1, min(n, self.count))
        held = []
        try:
            for k in range(1, self.count + 1):
                if len(held) == n:
                    break
                f = self.open_slot(k)
                try:
                    fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except OSError:
                    f.close()
                    continue
                held.append(f)
        except BaseException:
            self.let_go(held)
            raise
        if len(held) < n:
            self.let_go(held)
            return None
        for f in held:
            f.seek(0)
            f.truncate()
            f.write(f'{check} pid {os.getpid()} in {ROOT} since {time.strftime("%H:%M:%S")}\n')
            f.flush()
        return held if n > 1 else held[0]

    def let_go(self, held):
        """Slots locked a moment ago and never written: as they were"""
        for f in held:
            fcntl.flock(f, fcntl.LOCK_UN)
            f.close()

    def give(self, f):
        if f is True or f is None:
            return
        for one in f if isinstance(f, list) else [f]:
            one.seek(0)
            one.truncate()
            one.write('free\n')
            one.flush()
            fcntl.flock(one, fcntl.LOCK_UN)
            one.close()

    def holders(self):
        said = []
        for k in range(1, self.count + 1):
            try:
                with self.open_slot(k) as f:
                    said.append(f.read().strip())
            except (OSError, Refused):
                pass
        return [s for s in said if s and s != 'free']


def under(pid):
    """pid and every process under it, its children's children too, from
    their parents' ids (/proc on Linux, ps elsewhere)"""
    kids = {}
    if os.path.isdir('/proc/self'):
        for d in os.listdir('/proc'):
            if d.isdigit():
                try:
                    with open(f'/proc/{d}/stat') as f:
                        ppid = int(f.read().rsplit(')', 1)[1].split()[1])
                except (OSError, IndexError, ValueError):
                    continue
                kids.setdefault(ppid, []).append(int(d))
    else:
        r = subprocess.run(['ps', '-A', '-o', 'pid=', '-o', 'ppid='], capture_output=True, text=True)
        for line in r.stdout.splitlines():
            p = line.split()
            if len(p) == 2 and p[0].isdigit() and p[1].isdigit():
                kids.setdefault(int(p[1]), []).append(int(p[0]))
    got, todo = [], [pid]
    while todo:
        p = todo.pop()
        got.append(p)
        todo += kids.get(p, [])
    return got


def snapshot(p, log):
    """What a hung check was doing, written to its log before it is
    stopped: each process under its make (its parent, state, what it waits
    in, how long it has run, its command); a Mac's sample of the stacks of
    the ones at the ends of the tree (SAMPLES at most; one of Apple's or a
    hardened program says why it cannot); on Linux each one's wchan and
    syscall. Then each Python process is aborted, and with
    PYTHONFAULTHANDLER (check_env) it writes every thread's stack to its
    stderr, this log for the most of them. A hang of check-flacdec, which
    writes nothing until its end, said nothing of where it waited
    (2026-12-13)"""
    pids = under(p.pid)
    say = ['', 'check-run: what it was doing as it was stopped:']
    try:
        r = subprocess.run(['ps', '-o', 'pid=,ppid=,stat=,wchan=,etime=,command=', '-p', ','.join(map(str, pids))],
                           capture_output=True, text=True, timeout=15)
        rows = [l for l in r.stdout.splitlines() if l.strip()]
    except (OSError, subprocess.TimeoutExpired) as e:
        rows = []
        say.append(f'  (ps: {e})')
    say += ['  pid ppid stat wchan elapsed command'] + ['  ' + l.strip() for l in rows]
    cmd = {int(l.split()[0]): l.split(None, 5)[5] if len(l.split(None, 5)) > 5 else '' for l in rows}
    parents = {int(l.split()[1]) for l in rows}
    python = [q for q in pids if 'python' in os.path.basename(cmd.get(q, '').split(' ')[0]).lower()]
    ends = [q for q in pids if q not in parents and q not in python and q in cmd]
    if sys.platform == 'darwin':
        for q in ends[:SAMPLES]:
            with tempfile.NamedTemporaryFile(prefix='check-run-sample-', suffix='.txt') as f:
                try:
                    r = subprocess.run(['sample', str(q), '1', '-mayDie', '-file', f.name],
                                       capture_output=True, text=True, timeout=30)
                    text = Path(f.name).read_text(errors='replace')
                except (OSError, subprocess.TimeoutExpired) as e:
                    r, text = None, str(e)
            graph = text.split('Call graph:', 1)
            say.append(f'  -- {q} ({cmd.get(q, "")[:80]}): its stacks for a second (sample)')
            if len(graph) == 2:
                say += ['  ' + l for l in graph[1].split('Binary Images:', 1)[0].splitlines()[:80]]
            else:
                say.append('  ' + ((r.stdout + r.stderr).strip().splitlines() or ['no sample'])[0] if r else '  ' + text)
    elif os.path.isdir('/proc/self'):
        for q in ends[:SAMPLES * 4]:
            got = []
            for f in ('wchan', 'syscall', 'stack'):
                try:
                    got.append(f'{f}: ' + Path(f'/proc/{q}/{f}').read_text(errors='replace').strip().replace('\n', ' | '))
                except OSError:
                    pass
            say.append(f'  -- {q} ({cmd.get(q, "")[:80]}): ' + '; '.join(got))
    if python:
        say.append(f'  -- the Python ones aborted for their stacks (below, from their own stderr): '
                   + ' '.join(map(str, python)))
    log.write(('\n'.join(say) + '\n').encode(errors='replace'))
    log.flush()
    for q in python:
        try:
            os.kill(q, signal.SIGABRT)
        except OSError:
            pass
    end = time.monotonic() + 3
    while python and time.monotonic() < end and any(alive(q) for q in python):
        time.sleep(0.05)


def alive(q):
    try:
        os.kill(q, 0)
        return True
    except OSError:
        return False


def stop_tree(p):
    """A check's make, its process group and every process under it ended:
    TERM, then KILL to what is left GRACE s later. A process that left the
    group (a session of its own) is still under make, so found by its
    parents' ids before anything is signalled"""
    pids = under(p.pid)

    def send(sig):
        try:
            os.killpg(p.pid, sig)
        except OSError:
            pass
        for q in pids:
            try:
                os.kill(q, sig)
            except OSError:
                pass
    send(signal.SIGTERM)
    try:
        p.wait(timeout=GRACE)
    except subprocess.TimeoutExpired:
        pass
    pids = list(dict.fromkeys(pids + (under(p.pid) if p.poll() is None else [])))
    send(signal.SIGKILL)
    p.wait()


def watch(p, log, t0, limit):
    """p's exit status, None and None; or, for a hang, p stopped (stop_tree),
    what made it one (past its limit with nothing written to its log for
    QUIET s, or past HARD_TIMES its limit) and how long it had run by then:
    its snapshot and its stop come after, and call ps, which took 4.5 s a
    call on a Mac at a load of 97 (0.1 s at 20)"""
    hard = max(HARD_FLOOR, HARD_TIMES * limit)
    size, wrote = -1, time.monotonic()
    while True:
        try:
            return p.wait(timeout=1.0), None, None
        except subprocess.TimeoutExpired:
            pass
        now = time.monotonic()
        grown = os.fstat(log.fileno()).st_size
        if grown != size:
            size, wrote = grown, now
        if now - t0 >= hard:
            why = f'past its hard limit, {hard:.0f} s'
        elif now - t0 >= limit and now - wrote >= QUIET:
            why = f'nothing written for {now - wrote:.0f} s past its limit'
        else:
            continue
        snapshot(p, log)
        stop_tree(p)
        return p.returncode, why, now - t0


def skipped(checks, failed):
    """Each check that passed and said it skipped, with the first line that
    said so"""
    got = []
    for c in checks:
        if c in failed:
            continue
        try:
            m = SKIPPED.search((LOGS / f'{c}.log').read_text(errors='replace'))
        except OSError:
            continue
        if m:
            got.append((c, m.group(0).strip()))
    return got


def times_from(logs):
    """CI's per-check times from its job logs into tools/check-times.tsv; a
    check in more than one log (a SPLIT one) at its longest"""
    got = {}
    for name in logs:
        text = sys.stdin.read() if name == '-' else Path(name).read_text(errors='replace')
        for m in re.finditer(r'(?:ok  |FAIL) (\S+)\s+([\d.]+) s(?:  \(waited .*\))?\s*$', text, re.M):
            got[m.group(1)] = max(got.get(m.group(1), 0.0), float(m.group(2)))
    if not got:
        print('check-run: no "ok  check-x  12.3 s" lines in ' + ', '.join(logs), file=sys.stderr)
        return 1
    CI_TIMES.write_text(''.join(f'{c}\t{got[c]:.1f}\n' for c in sorted(got)))
    print(f'check-run: wrote {CI_TIMES.relative_to(ROOT)}: {len(got)} checks, '
          f'{sum(got.values()):.0f} s in all')
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('-j', type=int, default=int(os.environ.get('CHECK_JOBS') or 0) or os.cpu_count() or 4)
    ap.add_argument('--shard', type=parse_shard, help='I/N: the I-th of N parts (CI)')
    ap.add_argument('--preflight', type=float, nargs='?', const=PREFLIGHT_UNDER, metavar='S',
                    help='only the checks whose usual time is under S seconds (60), and the new ones')
    ap.add_argument('--say-touched', metavar='FILE', help=argparse.SUPPRESS)
    ap.add_argument('--touched', metavar='BASE',
                    help='with --preflight: and every check the changes since BASE touch, however long')
    ap.add_argument('--declared', metavar='WHAT', help='only the checks that say "#@ WHAT"')
    ap.add_argument('--times-from', nargs='+', metavar='LOG', help="write tools/check-times.tsv from CI's logs")
    ap.add_argument('checks', nargs='*')
    a = ap.parse_args(argv)
    if a.times_from:
        return times_from(a.times_from)
    if not a.checks:
        ap.error('no checks')

    decl = {c: declared(c) for c in a.checks}
    bad = [b for c in a.checks for b in declaration_problems(c, decl[c])]
    if bad:
        for b in bad:
            print(f'check-run: {b}', file=sys.stderr)
        return 2
    on_ci = bool(os.environ.get('CI'))
    known = Times(read_record(RECORD_FILE), read_times(TIMES), read_times(CI_TIMES), on_ci)

    checks = a.checks
    env = dict(os.environ)
    if a.declared:
        checks = [c for c in checks if decl[c].get(a.declared) is True]
        print(f'check-run: the {len(checks)} checks that say "#@ {a.declared}"', flush=True)
        if not checks:
            return 0
    if a.preflight is not None:
        # And the checks the change touches, whatever they take (the
        # Linux half gets the Mac half's list: PREFLIGHT_CHECKS)
        extra = set(os.environ.get('PREFLIGHT_CHECKS', '').split()) & set(checks)
        if a.touched:
            sys.path.insert(0, str(ROOT / 'tools'))
            import checkdeps
            files = checkdeps.changed(a.touched)
            if files is None:
                print(f'check-run: preflight: no common commit with {a.touched}: the quick checks alone',
                      flush=True)
            else:
                extra |= set(checkdeps.touched(checks, files, targets_changed=checkdeps.makefile_targets(a.touched)))
        if a.say_touched:
            Path(a.say_touched).parent.mkdir(parents=True, exist_ok=True)
            Path(a.say_touched).write_text(' '.join(sorted(extra)) + '\n')
        left = [c for c in checks if (known.usual(c) or 0.0) >= a.preflight and c not in extra]
        if extra:
            print(f'check-run: preflight: {len(extra)} checks the change touches, however long: '
                  + ' '.join(sorted(extra)), flush=True)
        checks = [c for c in checks if c not in left]
        new = [c for c in checks if known.usual(c) is None]
        print(f'check-run: preflight: the {len(checks)} checks under {a.preflight:g} s'
              + (f' (with {len(new)} no run has timed: {" ".join(new)})' if new else '')
              + f'; {len(left)} left to make check: {" ".join(left)}', flush=True)
    if a.shard:
        i, n = a.shard
        whole = checks
        checks = shard(whole, i, n, read_times(CI_TIMES))
        split = [c for c in checks if c in SPLIT]
        env['CHECK_SHARD'] = f'{i}/{n}'
        print(f'check-run: part {i} of {n}: {len(checks)} of {len(whole)} checks'
              + (f' ({", ".join(split)} its own part {i}/{n})' if split else ''), flush=True)

    LOGS.mkdir(parents=True, exist_ok=True)
    for old in LOGS.glob('*.log'):
        old.unlink()
    before = read_times(TIMES)
    # Unknown checks first (a new one may be slow), then the slowest usually
    pending = sorted(checks, key=lambda c: -(known.usual(c) if known.usual(c) is not None else float('inf')))
    slots = Slots(0 if on_ci else int(os.environ.get('CHECK_HEAVY_SLOTS') or 2))
    want = {c: slots_wanted(decl[c], slots.count) for c in checks}
    if any(want.values()):
        try:
            slots.folder()
        except (OSError, Refused) as e:
            print(f'check-run: the heavy checks\' slots: {e}', file=sys.stderr)
            return 2
    quiet = {c for c in checks if decl[c].get('quiet') is True}
    if quiet:
        if slots.count > 0:
            for c in quiet:
                want[c] = slots.count
        print(f'check-run: the quiet lane, one at a time once the rest have ended: {" ".join(sorted(quiet))}',
              flush=True)
    limits = {c: known.limit(c, decl[c]) for c in checks}
    lock = threading.Condition()
    took, failed, waited, said, timed_out = {}, [], {}, [-60.0], {}
    running, stopping, active = {}, [False], [0]
    width = max(len(c) for c in checks)
    start = time.monotonic()

    def next_check():
        """The first pending check that can start: any but a heavy one, which
        needs its slots; None when none are left"""
        with lock:
            while pending and not stopping[0]:
                refused = blocked = False
                # The quiet lane's turn: nothing else of the run left or going
                lane = active[0] == 0 and all(p in quiet for p in pending)
                for c in pending:
                    if c in quiet and not lane:
                        continue
                    if not want[c]:
                        pending.remove(c)
                        active[0] += 1
                        return c, None
                    try:
                        held = slots.take(c, want[c])
                    except (OSError, Refused) as e:
                        # Never run past a planted slot: the check fails, said why
                        pending.remove(c)
                        (LOGS / f'{c}.log').write_text(f'check-run: its heavy slot: {e}\n')
                        took[c] = 0.0
                        failed.append(c)
                        print(f'FAIL {c:<{width}}    0.0 s  (its heavy slot: {e})', flush=True)
                        refused = True
                        break
                    if held:
                        pending.remove(c)
                        active[0] += 1
                        return c, held
                    blocked = True
                if refused:
                    continue
                # Only heavy ones (or the quiet lane's) left, their slots
                # taken, or the lane waiting for the rest to end
                t = time.monotonic()
                if blocked and t - said[0] >= 60:
                    said[0] = t
                    print(f'check-run: {", ".join(pending)} waiting for a heavy slot ({slots.where}: '
                          + ('; '.join(slots.holders()) or 'taken') + ')', flush=True)
                for c in pending:
                    if blocked and (c not in quiet or lane):
                        waited.setdefault(c, t)
                lock.wait(2)
            return None, None

    def run(check, held):
        t0 = time.monotonic()
        late = False
        try:
            with open(LOGS / f'{check}.log', 'wb') as log:
                p = subprocess.Popen(MAKE + [check], cwd=ROOT, env=check_env(env, decl[check]),
                                     stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                     start_new_session=True)
                with lock:
                    running[check] = p
                rc, late, ran = watch(p, log, t0, limits[check])
                with lock:
                    running.pop(check, None)
            dt = time.monotonic() - t0
            if late:
                usual = known.usual(check)
                timed_out[check] = (f'timed out after {ran:.0f} s, {late} (usual '
                                    + (f'{usual:.0f} s)' if usual is not None else 'none yet: no run has timed it)'))
                with open(LOGS / f'{check}.log', 'a') as log:
                    log.write(f'\ncheck-run: {check} {timed_out[check]}: its limit is {limits[check]:.0f} s; '
                              f'stopped with every process it started (its process group and those under it)\n')
        finally:
            slots.give(held)
        with lock:
            active[0] -= 1
            if not late:
                took[check] = dt
            if rc or late:
                failed.append(check)
            wait = t0 - waited.get(check, t0)
            wait = f'  (waited {wait:.0f} s for a slot)' if wait >= 1 else ''
            why = f'  ({timed_out[check]})' if late else ''
            if not stopping[0]:
                print(f'{"ok  " if rc == 0 and not late else "FAIL"} {check:<{width}} {dt:6.1f} s{wait}{why}',
                      flush=True)
            lock.notify_all()

    def worker():
        while True:
            check, held = next_check()
            if check is None:
                return
            run(check, held)

    def interrupted(signum, frame):
        raise KeyboardInterrupt
    old = {s: signal.getsignal(s) for s in (signal.SIGTERM, signal.SIGHUP)} \
        if threading.current_thread() is threading.main_thread() else {}
    for s in old:
        signal.signal(s, interrupted)
    threads = [threading.Thread(target=worker, daemon=True) for _ in range(max(1, min(a.j, len(checks))))]
    try:
        for t in threads:
            t.start()
        for t in threads:
            while t.is_alive():
                t.join(0.5)
    except KeyboardInterrupt:
        # Stopped (^C, or TERM from a train being stopped): no check is
        # left running, each being in a group of its own
        with lock:
            stopping[0] = True
            pending.clear()
            now = dict(running)
        for p in now.values():
            stop_tree(p)
        print(f'check-run: stopped; {len(now)} running checks stopped with them: {" ".join(now)}',
              file=sys.stderr, flush=True)
        return 130
    finally:
        for s, h in old.items():
            signal.signal(s, h)
    wall = time.monotonic() - start

    # This run's times over the last ones: a run of a few checks keeps the
    # rest's. A timed-out check's last time stays: its limit is no time of
    # its own. The record keeps only passing runs
    before.update(took)
    TIMES.write_text(''.join(f'{c}\t{before[c]:.2f}\n' for c in sorted(before)))
    add_to_record(RECORD_FILE, {c: t for c, t in took.items() if c not in failed})
    for check in sorted(failed, key=checks.index):
        print(f'\n=== {check} ({LOGS / (check + ".log")}) ===')
        sys.stdout.write((LOGS / f'{check}.log').read_text(errors='replace'))
    slow = sorted(took, key=took.get, reverse=True)[:5]
    print(f'\n{len(checks)} checks in {wall:.1f} s with {a.j} at a time; '
          f'slowest: ' + ', '.join(f'{c} {took[c]:.1f} s' for c in slow))
    skips = skipped(checks, failed)
    if skips:
        print(f'{len(skips)} passed but said they skipped (all or a part), so checked less here:')
        for c, said_it in skips:
            print(f'skip {c:<{width}}  {said_it}')
    if failed:
        what = 'preflight' if a.preflight is not None else 'check'
        print(f'{len(failed)} {what} failures, each with its log:')
        for c in sorted(failed, key=checks.index):
            print(f'  {c:<{width}}  {LOGS / (c + ".log")}' + (f'  ({timed_out[c]})' if c in timed_out else ''))
        print(f'some checks FAILED: {" ".join(sorted(failed, key=checks.index))}', file=sys.stderr)
        return 1
    print('ok: every check passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
