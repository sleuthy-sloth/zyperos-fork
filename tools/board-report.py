#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""This machine's queues, sent to the ZyperOS Board's Control Room.

The Control Room (zyperos.com/board/control-room, for maintainers) shows the
whole line from a player's report to a release. The Board knows its own items
and asks GitHub for the pull requests. What runs on a maintainer's machine
(build slots, merge trains, a handheld in use) only that machine knows, so
this script reads it and sends it, once a minute.

    python3 tools/board-report.py --print       show the report, send nothing
    python3 tools/board-report.py               send it once
    python3 tools/board-report.py --kick        send it now, for something that
                                                just changed (see below)
    python3 tools/board-report.py --install     run it each minute (launchd)
    python3 tools/board-report.py --uninstall   stop that
    python3 tools/board-report.py --self-test   check the script itself

Standard library only. It reads; it changes nothing on the machine but its
own small cache with the Board's alarms beside it, and with --install its own
launchd agent.

Setup, once:
  1. On the Control Room page: Add a machine. Copy its token into a file only
     you can read (chmod 600), for example ~/.config/zyperos/board-machine.token.
  2. Write ~/.config/zyperos/board-report.json (--config names another):

    {
      "board": "https://zyperos.com",
      "token_file": "~/.config/zyperos/board-machine.token",
      "unnamed": ["~/src/ZyperOS"],
      "slots": {
        "name": "Build slots",
        "locks": ["~/locks/heavy.lock", "~/locks/heavy.lock.2"],
        "queue": "~/locks/heavy.lock.queue",
        "wrapper": "heavy-lock\\\\.sh"
      },
      "trains": {
        "name": "Merge trains",
        "match": "merge-train\\\\.py|train-[\\\\w-]+\\\\.sh",
        "scripts": ["~/trains"],
        "records": "~/Library/Caches/ZyperOS/merge-train"
      },
      "locks": [{"name": "GKD Pixel 2", "path": "~/locks/px2-device.lock"}],
      "gauges": {"disk": "/", "repo": "~/src/ZyperOS"},
      "gates": {"records": "~/Library/Caches/ZyperOS/merge-train",
                "failures": "~/Library/Caches/ZyperOS/merge-train/failures.tsv",
                "days": 7},
      "sessions": {"dir": "~/Library/Caches/ZyperOS/sessions",
                   "apps": [{"match": "/Application Support/Claude/", "name": "Claude"}]},
      "devices": {"key": "~/.ssh/handheld", "names": {"px2": "GKD Pixel 2", "r36s": "R36S"}},
      "coordinator": {"duty": "~/Library/Caches/ZyperOS/coordinator/duty.json", "fresh_s": 300}
    }

Every part is optional: a part left out, or whose folder is not there, is not
reported. What each part reads:

  slots    A slot is a folder that exists while a job holds it, with the files
           "pid" and "what" (the command). A job that waits has a ticket in
           the queue folder, named <time>.<pid>, with a file "n" (the slots it
           wants). A ticket named 2.<time>.<pid> (or 2.<pid>) is in the
           priority lane, ahead of every timed one. A slot or a ticket may
           also hold "host" and "who" (the session that started the job) and
           "cwd" (the folder it runs in); without them the job has no session
           and its folder is asked of the system. What the job declared is
           in "kind" (release, train, preflight, checks, build, kit or
           study), "pr" and "item" (numbers), "class" (1, 2, 3 or 5, its
           place among the kinds) and "kind_refused" (a kind that did not
           fit its command). The class is never read from a ticket's
           name, but for a ticket with no "class" file: one that starts
           with 1. is class 1, with 2. class 2, the lanes of an older
           script. A file that is not there, is empty or holds
           anything else is not reported. Only a live pid counts: a
           slot or a ticket left by a job that ended is not reported.
           "order", when it is there, is the path of the queue's own
           order script. It is asked with --list --queue <folder> and says
           each ticket's place, and until when a hold keeps it, as lines
           of ticket, place, class and that time (ISO, or empty) with a tab
           between. With no answer in 5 seconds, or a wrong one, a place
           is the ticket's by its name, and no hold is said.
  trains   The jobs above whose command matches "match" are merge trains.
           Their pull requests are the numbers that merge-train.py gets: in
           the job's command, else, for a train that runs, in the process
           that the job started, else in the train's script where it writes
           them out. Else the train's own list, beside its script or in a
           "scripts" folder: train-<name>.prs (every number in it) or
           train-<name>.list (the number each line starts with). Else the
           numbers in the train's name (train-1009-1005.sh). The agent of
           --install may read less than a shell: macOS keeps launchd's
           programs out of ~/Documents, ~/Desktop and ~/Downloads, so a
           train that waits needs its list in a "scripts" folder elsewhere
           (~/Library/Caches/...), and --print from a shell does not show
           the difference. A file that may not be read, of a train whose
           numbers are not known, is said in the reporter's log. A train
           that waits also says what holds it: the ticket at the head of
           the queue.
           Each train also gets the time it should end. The usual length
           of a stage (the preflight, make check, the Linux half) is the
           middle one of the last 3 green trains in "records" (the gates'
           folder when it is not there). The stage of the train that runs,
           and since when, is read from merge-train.py's own folder in
           "temp" (this user's temporary folder when it is not there), by
           the logs it began. Its end is the rest of the stage's usual
           length, then the stages after it. When its stages so far took
           longer than usual, half of that share (up to 1.5 times) is
           added to the rest. A stage past its usual length is "late": the
           end is then the stages after it, counted from now, and there is
           no end when none comes after. A train whose gate failed looks for
           the cause, for nobody knows how long: it is late with no end,
           and so is every train behind it. A train that waits starts as
           the one before it ends (or its hold does) and takes the usual
           length of all stages, once for each part of a train that --small
           cuts. Only trains are counted, not other jobs before them. With no
           green train on record nothing is said. On 13 green trains of
           2026-12-14 to 23, each asked of the ones before it, the end said at
           the start was 12 minutes off on average (50 at worst, of about two
           hours), 6 as make check began and 4 as the Linux half began.
  locks    A folder that exists while something is in use (a handheld). It
           may hold "pid", "what" and "who" (the holder's own words), and
           "session": the id of the coding session that holds it, one line
           (CLAUDE_CODE_SESSION_ID), so that the Board knows which of the
           handheld's users has the lock.
  gauges   Free disk space, and the repository's work folders (git worktree
           list) with how many hold changes not committed. A folder's
           changes are read at most each half hour, a few folders a run, so
           the count shows once every folder was read.
  gates    The merge train's records (<name>.json with "verdict" and
           "heads") and its failure register (check, time, train, ...). A
           check that one gate failed on macOS and on Linux counts once. A
           failure from before its check's last fix reached main is not
           counted: a fix is a commit on "main" (origin/main when it is not
           there) of "repo" (the gauges' one when it is not there) whose
           first line starts with the check's name and a colon, or that
           says in one sentence that the check failed. With no repository,
           or when git does not answer, every failure counts.
  sessions The state files that tools/session-state.py writes, one for each
           Claude Code session that works on ZyperOS, in "dir" (the folder
           above when it is not there). Sent of each: its ids, its folder's
           name, branch, title, model and state, its last status text, its
           open question with the answers, how many steps auto mode refused
           in its turn with the last one, and which app runs it: the first
           of "apps" whose "match" fits the path of its program. In its
           texts the home folder is ~ and what may be a secret is left out.
           Its transcript's place, its whole path and its process are not
           sent. A session whose process is gone without its end is said to
           be gone. One that ended or is gone is sent for a day; its file is
           deleted after a week. At most 60 are sent, those that wait first.
  devices  The handhelds on this machine's USB cables. Each gives the machine
           an address in "match" (10.42. when it is not there) with a /30
           mask, and is the first address of it. Its hostname is read once
           with ssh and "key", and "names" says what to call it; it is asked
           again only after its address went away, one handheld a minute at
           most. Who uses it comes from "use", the lines that
           tools/device-use writes for each ssh or scp
           (~/Library/Caches/ZyperOS/devices/use.tsv when it is not there):
           the sessions of the last 10 minutes, how often each with its first
           and its last call in them (so that two that took turns are told from
           two at once), and the last use of the last day. A name with no handheld is said to be not
           connected. No address is sent. A handheld that has a lock too is
           one lane, by its name.
  coordinator  The session that runs this maintainer's other sessions, when
           there is one. "duty" is a JSON file that the session's own watch
           writes again every few minutes while it has that duty: "session"
           (its Claude Code id), "holder" (the app's id of it) and "beat" (the
           time of that write, in seconds since 1970). Sent of it: both ids and
           the beat, while the beat is at most "fresh_s" seconds old (300 when
           it is not there). The Board remembers the last one it was told, and
           while that is at most 90 minutes old the routine rows of the
           maintainer's For you wait with the coordinator first.

Who uses the processor is always sent: the 6 largest, each a session of the
state files with all that it started, or, for what no session started, a
program by its name alone, with its memory. The load and the number of cores
are sent with the gauges.

--kick is for what changes between two minutes: the build queue's script calls
it when a job starts or ends, and tools/session-state.py when a session begins
to wait for a person, and when that wait ends. It does nothing when a report was sent in the last 10
seconds, so a burst of changes is one report. No two reports are sent at once,
of either kind: the one that comes second does nothing. When and by whom is in
the lock file beside the cache.

A job's name is the work folder it runs in (a folder listed in "unnamed", the
main checkout, gives none). Of its command only the safe words are sent: the
program, a script's name, make's targets and the settings named in
"make_vars" under "slots" (VERSION, DEVICE and PREFLIGHT_BASE when it is not
there), the pull request numbers after --merge, a known program's verb. A
command line can carry a secret, so every other word (options and their
values, addresses, a script's other arguments) stays on the machine. Nothing
else about the machine is sent.

The Board answers a report with its alarms and with the work that goes first,
5 minutes old at most. The alarms are kept in
alarms.json beside the cache (~/Library/Caches/ZyperOS/alarms.json), so a
watcher on this machine reads a file and asks the Board nothing:

    [{"key": "held", "level": "bad", "on": true, "since": 1797960000000,
      "taken_client": null}, ...]

Every alarm is in it, on or off; "since" (milliseconds) and "taken_client"
(the tool that handles it) are null when there is none. The file is replaced
whole each time a report is accepted; its own time says when that was.

The answers that wait for a session are kept beside it, in decisions.json: a
maintainer answered in the Control Room what a session asked with the Board's
ask, and no session took the answer yet. A watcher tells that session, which
reads the answer with its own tool. The file never has the answer itself:

    [{"id": 12, "session": "local_1", "client": "a tool",
      "answered": "2026-12-23T04:10:00.000Z"}, ...]

The work that goes first is kept beside it, in queue-first.tsv, for the build
queue: one line for each pull request or item, with no header, its fields
apart by a tab: the pull request, the item, why (contributor, urgent or
release). A field with nothing in it is empty:

    1101<tab>412<tab>release
    <tab>398<tab>urgent

It is replaced whole in the same way, and is empty when nothing goes first.
--print leaves all of them alone.
"""
import argparse
import ast
import contextlib
import datetime
import fcntl
import io
import json
import os
import plistlib
import re
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

CONFIG = "~/.config/zyperos/board-report.json"
CACHE = "~/Library/Caches/ZyperOS/board-report.json"
LABEL = "com.zyperos.board-report"
HOME_COPY = "~/Library/Application Support/ZyperOS/board-report.py"
# The Board's limits for a report (portal/src/machines.js)
MAX_ROWS, MAX_PRS, MAX_TEXT, MAX_GATES, MAX_FLAKY = 100, 30, 200, 20, 5
SESSION = re.compile(r"[A-Za-z0-9_-]{1,80}$")
KINDS = ("release", "train", "preflight", "checks", "build", "kit", "study")
CLASSES = ("1", "2", "3", "5")
# A pull request's or an item's number, inside the Board's limit
NUMBER = re.compile(r"[1-9]\d{0,4}$")
WHY = ("contributor", "urgent", "release")
# A work folder's changes are read again after this long. Its status is a
# read of its whole tree and there can be two hundred folders, so a run reads
# only a few, the oldest first, for this many seconds: the report never waits
# for them
FOLDERS_EVERY = 1800
FOLDERS_BUDGET = 5
ORDER_TIMEOUT = 5
# The state files of the sessions on this machine (tools/session-state.py)
SESSIONS = "~/Library/Caches/ZyperOS/sessions"
MAX_SESSIONS, SESSION_SENT, SESSION_KEPT = 60, 86400, 7 * 86400
SESSION_FILE = re.compile(r"[A-Za-z0-9_-]{8,80}\.json$")
# The handhelds on the USB cables, and who uses them (tools/device-use)
DEVICE_USE = "~/Library/Caches/ZyperOS/devices/use.tsv"
USE_NOW, USE_SAID, USE_LINES, USE_KEPT, MAX_USES = 600, 86400, 5000, 4000, 8
HOST_EVERY, HOST_AGAIN = 60, 300
KICK_EVERY = 10
# A coordinator's duty is told while its last beat is this young, in seconds
DUTY_FRESH = 300
MAX_LANES, MAX_USAGE, USAGE_FROM = 8, 6, 5
LIVE_STATES = ("working", "waits", "idle")
LIVE_WHY = ("turn", "question", "permission", "form", "answer", "turn_end", "start", "error")
END_WHY = ("clear", "resume", "logout", "prompt_input_exit", "bypass_permissions_disabled", "other", "end")
PASSED = ("pass", "passed", "ok", "green", "true")
# A commit that says so names a check it mends. Commits this many days older
# than the failures counted are read too: a fix can wait long for its merge
FAILED = re.compile(r"\b(fail\w*|flak\w*|tim(?:e|es|ed)\s+out)\b", re.I)
FIX_AGE = 30

path = lambda p: os.path.abspath(os.path.expanduser(p))


def sh(args, timeout=20):
    try:
        return subprocess.run(args, capture_output=True, text=True, timeout=timeout).stdout
    except (OSError, subprocess.SubprocessError):
        return ""


def alive(pid):
    try:
        os.kill(int(pid), 0)
        return True
    except PermissionError:
        return True
    except (OSError, ValueError):
        return False


def read(p, refused=None):
    """A file's text, empty when there is none. A file that may not be read goes in refused"""
    try:
        with open(p, encoding="utf-8", errors="replace") as f:
            return f.read().strip()
    except PermissionError:
        if refused is not None:
            refused.append(p)
    except OSError:
        pass
    return ""


def commands(pids):
    """Each live pid's whole command line"""
    out = {}
    if pids:
        for line in sh(["ps", "-ww", "-o", "pid=,command=", "-p", ",".join(pids)]).splitlines():
            m = re.match(r"\s*(\d+)\s+(.*)$", line)
            if m:
                out[m.group(1)] = m.group(2)
    return out


def folders(pids):
    """Each pid's working folder"""
    out = {}
    if not pids:
        return out
    if sys.platform.startswith("linux"):
        for p in pids:
            try:
                out[p] = os.readlink("/proc/%s/cwd" % p)
            except OSError:
                pass
        return out
    if sys.platform == "darwin":
        for p in pids:
            d = cwd_of(p)
            if d:
                out[p] = d
        pids = [p for p in pids if p not in out]
        if not pids:
            return out
    pid = None
    for line in sh(["lsof", "-a", "-d", "cwd", "-Fpn", "-p", ",".join(pids)]).splitlines():
        if line.startswith("p"):
            pid = line[1:]
        elif line.startswith("n") and pid:
            out[pid] = line[1:]
    return out


def cwd_of(pid):
    """A process's working folder from the system (macOS: proc_pidinfo), or
    None. One call a process and no other program to wait for: on a busy
    machine lsof can take longer than a run may."""
    try:
        import ctypes
        import ctypes.util
        lib = ctypes.CDLL(ctypes.util.find_library("proc") or "/usr/lib/libproc.dylib", use_errno=True)
        # PROC_PIDVNODEPATHINFO: two entries (the working folder, then the root),
        # each a 152-byte vnode record and a path of MAXPATHLEN (1024) bytes
        size, head = 2 * (152 + 1024), 152
        buf = ctypes.create_string_buffer(size)
        if lib.proc_pidinfo(int(pid), 9, ctypes.c_uint64(0), buf, size) != size:
            return None
        d = buf.raw[head:head + 1024].split(b"\0", 1)[0].decode("utf-8", "replace")
        return d if d.startswith("/") else None
    except (OSError, ValueError, AttributeError):
        return None


def job_name(cwd, unnamed):
    """The work folder a job runs in: the checkout that holds its folder"""
    if not cwd:
        return ""
    d = cwd.rstrip("/")
    while d and d != "/":
        if os.path.exists(os.path.join(d, ".git")):
            break
        d = os.path.dirname(d)
    else:
        d = cwd.rstrip("/")
    if d in unnamed or d == "/":
        return ""
    return os.path.basename(d)[:MAX_TEXT]


# Words a shell runs before the job itself, and programs that only run another
SETUP = {"echo", "date", "cd", "set", "export", "[", "test", "true", ":", "git", "sleep", "wait", "trap", "umask", "mkdir"}
RUNNERS = {"sh", "bash", "zsh", "dash", "python", "python3", "node", "exec", "env", "nice", "nohup", "taskpolicy", "time", "caffeinate", "command", "arch"}
SHELLS = {"sh", "bash", "zsh", "dash"}
# A runner's own options: those that take a value (the value is not the job)
# and those that take none. An option in neither list is not guessed at: the
# word after it may be its value, so the job then has no name
VALUED = {"nice": ("-n",), "env": ("-u",), "python": ("-W", "-X"), "taskpolicy": ("-c", "-d", "-g", "-t", "-l", "-s"), "arch": ("-arch",),
          "caffeinate": ("-t", "-w"), "exec": ("-a",)}
PLAIN_FLAGS = {"python": re.compile(r"-[uBIEsSOqbdv]+$"), "taskpolicy": re.compile(r"-b$"), "nice": re.compile(r"-\d+$"), "env": re.compile(r"-i$"),
               "caffeinate": re.compile(r"-[dimsu]+$"), "time": re.compile(r"-[lp]+$"), "command": re.compile(r"-p$"), "exec": re.compile(r"-[cl]+$"),
               "arch": re.compile(r"-(arm64|arm64e|x86_64)$"),
               "sh": re.compile(r"-[euxlis]+$"), "bash": re.compile(r"-[euxlis]+$"), "zsh": re.compile(r"-[euxlis]+$"), "dash": re.compile(r"-[euxlis]+$")}
MODULE = re.compile(r"[A-Za-z_][\w.]{0,39}$")
# Programs whose first word after them says what they do
WITH_VERB = {"docker", "git", "npm", "npx", "cargo", "go", "gh", "wrangler", "swift", "xcodebuild", "gradle", "gradlew"}
# make's settings whose values may be said (the config's "make_vars" names others)
MAKE_VARS = ("VERSION", "DEVICE", "PREFLIGHT_BASE")
MAKE_FLAGS = {"-k", "-s", "-B", "-i", "-n", "-j", "-l", "--no-print-directory", "--keep-going", "--silent"}
SCRIPT = re.compile(r"[\w.+-]+\.(sh|py|mjs|js|ts|rb|pl)$")
PLAIN = re.compile(r"[A-Za-z0-9][\w.+-]{0,39}$")
BREAKS = {";", "&&", "||", "|", "&", "(", ")", "{", "}", ";;"}
WRAPPER_FLAGS = re.compile(r"--say$|--all$|--slots=\d+$")
WRAPPER_VALUED = ("--slots", "--give-up")


def keylike(v):
    """A value that may be a key: a long run of letters and digits together"""
    return any(len(run) >= 16 and re.search(r"\d", run) and re.search(r"[A-Za-z]", run) for run in re.findall(r"[A-Za-z0-9_]+", v))


def argv_of(pid):
    """A process's arguments as the system holds them, each whole, or None.
    A command line printed as one text has lost where each argument ends (a
    value with a space in it reads as two words), so the words are taken
    from here where the system gives them."""
    try:
        if sys.platform.startswith("linux"):
            with open("/proc/%s/cmdline" % int(pid), "rb") as h:
                raw = h.read()
            return [a.decode("utf-8", "replace") for a in raw.split(b"\0")[:-1]] or None
        if sys.platform == "darwin":
            import ctypes
            import ctypes.util
            libc = ctypes.CDLL(ctypes.util.find_library("c"), use_errno=True)
            mib = (ctypes.c_int * 3)(1, 49, int(pid))  # CTL_KERN, KERN_PROCARGS2
            size = ctypes.c_size_t(0)
            if libc.sysctl(mib, 3, None, ctypes.byref(size), None, ctypes.c_size_t(0)) != 0:
                return None
            buf = ctypes.create_string_buffer(size.value)
            if libc.sysctl(mib, 3, buf, ctypes.byref(size), None, ctypes.c_size_t(0)) != 0:
                return None
            raw = buf.raw[:size.value]
            argc = int.from_bytes(raw[:4], sys.byteorder)
            # the program's path, zeros up to the first argument, then argc arguments
            rest = raw[4:]
            rest = rest[rest.index(b"\0"):].lstrip(b"\0")
            args = rest.split(b"\0")[:argc]
            return [a.decode("utf-8", "replace") for a in args] if len(args) == argc and argc > 0 else None
    except (OSError, ValueError, AttributeError):
        pass
    return None


def statements(text):
    """A shell line as its commands, each a list of words"""
    try:
        lex = shlex.shlex(text, posix=True, punctuation_chars=True)
        lex.whitespace_split = True
        toks = list(lex)
    except ValueError:
        toks = text.split()
    out, cur = [], []
    for t in toks:
        if t in BREAKS or set(t) <= set(";&|(){}"):
            if cur:
                out.append(cur)
            cur = []
        else:
            cur.append(t)
    if cur:
        out.append(cur)
    return out


def words(st, make_vars=MAKE_VARS, depth=0):
    """What may be said of one command: its program, and only the words
    that are safe by their kind. A command line can carry a secret (a token
    in a variable, an option, a header or an address) and this text leaves
    the machine, so nothing is kept for looking harmless. Kept: make's
    targets, and its settings whose names are listed; a script's name; the
    pull request numbers after --merge; a known program's verb. Every other
    word is left out, and make's words end at the first one that is not of
    these kinds."""
    i, ran = 0, False
    while i < len(st):
        t = st[i]
        b = os.path.basename(t)
        if re.match(r"[A-Za-z_]\w*=", t):
            i += 1
        elif b in RUNNERS or re.match(r"python[\d.]+$", b):
            ran = True
            kind = "python" if b.startswith("python") else b
            takes = VALUED.get(kind, ())
            i += 1
            while i < len(st) and st[i].startswith("-"):
                o = st[i]
                # A shell given its script as text (-c, -lc, -ec): the job is in that text
                if kind in SHELLS and re.match(r"-[A-Za-z]*c[A-Za-z]*$", o):
                    return name_of(statements(st[i + 1]), make_vars, depth + 1) if i + 1 < len(st) and depth < 3 else ""
                # python -m: the module is the job, and what follows is the module's own
                if kind == "python" and o == "-m":
                    mod = st[i + 1] if i + 1 < len(st) else ""
                    return "python -m " + mod if MODULE.match(mod) and not keylike(mod) else ""
                if o in takes:
                    i += 2
                elif kind in PLAIN_FLAGS and PLAIN_FLAGS[kind].match(o):
                    i += 1
                else:
                    # Code given in an option (python -c, node -e), or an option not known here
                    return ""
        else:
            break
    if i >= len(st):
        return ""
    # A program is one plain word: text with a space or a shell's marks in it is no program's name
    if re.search(r"[\s;&|<>()$`'\"\\*?]", st[i]):
        return ""
    prog, rest = os.path.basename(st[i]), st[i + 1:]
    if not PLAIN.match(prog) or keylike(prog):
        return ""
    keep = [prog]
    if prog in ("make", "gmake"):
        j = 0
        while j < len(rest):
            t = rest[j]
            m = re.match(r"([A-Za-z_]\w*)=([\w.+/-]{1,40})$", t)
            if t == "-C" and j + 1 < len(rest) and PLAIN.match(os.path.basename(rest[j + 1].rstrip("/"))):
                keep += ["-C", os.path.basename(rest[j + 1].rstrip("/"))]
                j += 1
            elif t in MAKE_FLAGS or re.match(r"-[jl]\d+$", t):
                # -j 8: its number is not a target
                if t in ("-j", "-l") and j + 1 < len(rest) and rest[j + 1].isdigit():
                    j += 1
            elif m and m.group(1) in make_vars and not keylike(m.group(2)):
                keep.append(t)
            elif PLAIN.match(t) and not keylike(t):
                keep.append(t)
            else:
                break
            j += 1
    elif ran or SCRIPT.match(prog):
        if "--merge" in rest:
            for t in rest[rest.index("--merge") + 1:][:MAX_PRS]:
                if not re.match(r"\d{1,6}$", t):
                    break
                keep.append(t)
    elif prog in WITH_VERB and rest and re.match(r"[a-z][a-z-]{1,19}$", rest[0]):
        keep.append(rest[0])
    return " ".join(keep)


def name_of(commands, make_vars=MAKE_VARS, depth=0):
    """A job's short name from its commands: the first that is not a setup step"""
    named = [w for w in (words(st, make_vars, depth) for st in commands) if w]
    job = [w for w in named if w.split()[0] not in SETUP]
    return ((job or named or ["job"])[0])[:90]


def short_args(args, wrapper=None, make_vars=MAKE_VARS):
    """A job's short name from its process's own arguments, past the wrapper
    and its options"""
    if wrapper:
        at = next((i for i, a in enumerate(args) if re.search(wrapper, os.path.basename(a))), None)
        if at is None:
            return None
        args = args[at + 1:]
        while args and (WRAPPER_FLAGS.match(args[0]) or args[0] in WRAPPER_VALUED):
            args = args[2:] if args[0] in WRAPPER_VALUED else args[1:]
    return name_of([args], make_vars)


def short_command(cmd, wrapper=None, make_vars=MAKE_VARS):
    """The same from a command kept as one text (a slot's "what" file), for
    a process whose arguments the system does not give"""
    c = cmd.strip()
    if wrapper:
        c = re.sub(r"^(\S+\s+)?\S*(?:%s)\s+((--say|--all|--slots[= ]\d+|--give-up \d+)\s+)*" % wrapper, "", c)
    m = re.match(r"(\S+)\s+-c\s+(.*)$", c, re.S)
    if m and os.path.basename(m.group(1)) in SHELLS:
        c = m.group(2).strip()
        if len(c) > 1 and c[0] == c[-1] and c[0] in "'\"":
            c = c[1:-1]
    return name_of(statements(c), make_vars)


def plain_name(v):
    """A name from a file on this machine, as a few plain words"""
    return re.sub(r"[^\w .+-]", "", v)[:60].strip()


# merge-train.py's options that take a value: the word after one is no pull request
TRAIN_VALUED = ("--name", "--base", "--small", "--slot-wait")


def train_args(tokens):
    """The pull requests that merge-train.py gets in a command's words. None
    of them when one is not written out ($PRS): a part of a train is not it"""
    at = next((i for i, t in enumerate(tokens) if os.path.basename(t) == "merge-train.py"), None)
    prs, skip = [], False
    for t in tokens[at + 1:] if at is not None else []:
        if skip:
            skip = False
        elif t.startswith("-"):
            skip = t in TRAIN_VALUED
        elif re.match(r"\d{1,6}$", t):
            prs.append(int(t))
        else:
            return [] if t[0] in "$`" else prs
    return prs


def trains_below(pid):
    """The words of each merge-train.py that a job started, the nearest one
    among the processes below it first"""
    below = {}
    for line in sh(["ps", "-axww", "-o", "pid=,ppid=,command="]).splitlines():
        m = re.match(r"\s*(\d+)\s+(\d+)\s+(.*)$", line)
        if m:
            below.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    level, seen, out = [str(pid)], set(), []
    while level:
        seen.update(level)
        found = [(p, c) for up in level for p, c in below.get(up, []) if p not in seen]
        out += [c.split() for _, c in found if train_args(c.split())]
        level = [p for p, _ in found]
    return out


def train_below(pid):
    """The pull requests of the merge-train.py that a job started: the nearest one"""
    return next((train_args(t) for t in trains_below(pid)), [])


# A train's stages in their order: (its name in the report, the log that it
# begins, how its parts begin in the train's record)
STAGES = (("preflight", "preflight.log", ("make preflight",)), ("check", "make-check.log", ("make check",)),
          ("linux", "linux.log", ("check-linux", "devices")))
SMALL = 4  # merge-train.py's own: pull requests a train at most, with --merge


def born(p):
    """When a file was made, or None (no such file, or a system that does not say)"""
    try:
        return getattr(os.stat(p), "st_birthtime", None)
    except OSError:
        return None


def own_temp():
    """This user's temporary folder. An agent of launchd may have no TMPDIR,
    and Python then says /tmp: macOS itself is asked (_CS_DARWIN_USER_TEMP_DIR)"""
    if sys.platform == "darwin" and not os.environ.get("TMPDIR"):
        try:
            return os.confstr(65537) or tempfile.gettempdir()
        except (OSError, ValueError):
            pass
    return tempfile.gettempdir()


def records_of(d):
    """The train records of a folder, the oldest first: (when written, record)"""
    out = []
    for f in os.listdir(d) if d and os.path.isdir(d) else []:
        if f.endswith(".json"):
            try:
                with open(os.path.join(d, f), encoding="utf-8") as h:
                    r = json.load(h)
                if isinstance(r, dict):
                    out.append((os.path.getmtime(os.path.join(d, f)), r))
            except (OSError, ValueError):
                pass
    return sorted(out, key=lambda x: (str(x[1].get("when")), x[0]))


def usual_stages(records):
    """Each stage's usual length in seconds, from the last 3 green trains that
    ran it; None when a stage has none. A part kept from an earlier gate did
    not run, and is no length"""
    out = []
    for _, _, begins in STAGES:
        took = []
        for _, r in records:
            parts = [p for p in r.get("parts") or [] if isinstance(p, dict) and str(p.get("what", "")).startswith(begins) and "(kept from " not in str(p.get("what"))]
            if r.get("verdict") == "pass" and parts and all(isinstance(p.get("s"), (int, float)) for p in parts):
                took.append(sum(p["s"] for p in parts))
        if not took:
            return None
        out.append(sorted(took[-3:])[(len(took[-3:]) - 1) // 2])
    return out


def stage_of(temp, records, since):
    """Where the train is that a job runs since then: (stage, when each stage
    began). From the newest train folder made since the job started; a record
    written after that folder was made is this train's, so its gate is over"""
    made = []
    for f in os.listdir(temp) if os.path.isdir(temp) else []:
        if f.startswith("zyperos-train-"):
            at = born(os.path.join(temp, f))
            if at and at >= since - 5:
                made.append((at, os.path.join(temp, f)))
    if not made:
        return "", []
    at, d = max(made)
    began = []
    for _, log, _ in STAGES:
        b = born(os.path.join(d, log))
        if b is None:
            break
        began.append(b)
    over = [r for t, r in records if t >= at and r.get("parts")]
    if over:
        return ("merge" if over[-1].get("verdict") == "pass" else "cause"), began
    return (STAGES[len(began) - 1][0] if began else ""), began


def end_of(usual, began, now):
    """(when a train that runs should end, or None; is it late)"""
    if not began:
        return now + sum(usual), False
    at = len(began) - 1
    slow = max(1, min(1.5, (began[at] - began[0]) / sum(usual[:at]))) ** .5 if at and sum(usual[:at]) else 1
    left, after = usual[at] * slow - (now - began[at]), sum(usual[at + 1:]) * slow
    if left > 0:
        return now + left + after, False
    return (now + after if after else None), True


def gates_in(tokens, n):
    """How many trains merge-train.py makes of n pull requests, one after
    another. One when --small is not written out ($N)"""
    small = next((tokens[i + 1] for i, t in enumerate(tokens[:-1]) if t == "--small"), str(SMALL))
    return -(-n // int(small)) if "--merge" in tokens and small.isdigit() and int(small) and n else 1


def with_ends(running, waiting, conf, now):
    """Each train's stage and end in its row. running: (row, its merge-train.py's
    words, the nearest first); waiting: (row, its script's words), in the queue's order"""
    folder = path(conf["records"]) if conf.get("records") else ""
    records = records_of(folder)
    usual = usual_stages(records)
    if not usual:
        return
    free, known = now, True
    for row, below in running:
        stage, began = stage_of(path(conf["temp"]) if conf.get("temp") else own_temp(), records, row["since"] / 1000)
        if stage:
            row["stage"] = stage
        if stage == "cause":
            row["late"], known = True, False
            continue
        end, late = (now, False) if stage == "merge" else end_of(usual, began, now)
        # The last one started is the one at work: it has the pull requests still to do
        more = gates_in(below[-1], len(train_args(below[-1]))) - 1 if below else 0
        if more:
            end = (end or now) + more * sum(usual)
        if late:
            row["late"] = True
        if end and end > now:
            row["eta"] = int(end * 1000)
        free = max(free, end or now)
    for row, words in waiting:
        if not known:
            row["late"] = True
            continue
        if row.get("held_until"):
            free = max(free, datetime.datetime.strptime(row["held_until"], "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=datetime.timezone.utc).timestamp())
        free += sum(usual) * gates_in(words, len(row["prs"]))
        row["eta"] = int(free * 1000)


def train_of(cmd, conf, pid=None):
    """A merge train's name and pull requests from a job's command, or None.
    Its pull requests are only what is certain: the numbers merge-train.py
    gets (in the command, in the process below pid when the job runs, or
    written out in the train's script), else the train's list, else the
    numbers in the train's own name (train-1009-1005.sh). A script's other
    numbers are not guessed at."""
    if not conf or not conf.get("match") or not re.search(conf["match"], cmd):
        return None
    m = re.search(r"train-([\w-]+?)(?:-run)?\.(?:sh|prs)\b", cmd)
    name = m.group(1) if m else ""
    script = re.search(r"[^\s'\"]*train-[\w-]+\.sh\b", cmd)
    script, refused = path(script.group(0)) if script else "", []
    prs = train_args(cmd.split()) or (train_below(pid) if pid else [])
    if not prs and os.path.isabs(script):
        for line in read(script, refused).replace("\\\n", " ").splitlines():
            if "merge-train.py" in line and not line.lstrip().startswith("#"):
                prs += [n for st in statements(line) for n in train_args(st)]
    if not prs and name:
        for d in ([os.path.dirname(script)] if os.path.isabs(script) else []) + [path(d) for d in conf.get("scripts", [])]:
            prs = [int(x) for x in re.findall(r"\d+", read(os.path.join(d, "train-%s.prs" % name), refused)) or
                   re.findall(r"^\s*(\d{1,6})\b", read(os.path.join(d, "train-%s.list" % name), refused), re.M)]
            if prs:
                break
    if not prs and name:
        prs = [int(x) for x in name.split("-") if re.match(r"\d{2,6}$", x)]
    if not prs and refused:
        print("board-report: the pull requests of train %s are not known: %s may not be read" % (name, refused[0]), file=sys.stderr)
    seen = []
    for n in prs:
        if n not in seen:
            seen.append(n)
    return {"name": name, "prs": seen[:MAX_PRS]}


def train_words(cmd):
    """merge-train.py's words as a train that waits will start it: in its
    command, or written out in its script; [] when neither says"""
    if train_args(cmd.split()):
        return cmd.split()
    script = re.search(r"[^\s'\"]*train-[\w-]+\.sh\b", cmd)
    script = path(script.group(0)) if script else ""
    for line in read(script).replace("\\\n", " ").splitlines() if os.path.isabs(script) else []:
        if "merge-train.py" in line and not line.lstrip().startswith("#"):
            return next((st for st in statements(line) if any(os.path.basename(t) == "merge-train.py" for t in st)), [])
    return []


def owner_of(d):
    """What a slot or a ticket says of its job: the session that started it
    and the folder it runs in. Both empty in one made without those files."""
    session = next((v for v in (read(os.path.join(d, f)) for f in ("host", "who")) if SESSION.match(v)), "")
    return {"session": session, "cwd": read(os.path.join(d, "cwd")), "said": said_of(d)}


def said_of(d):
    """What a slot or a ticket says its job is and serves. Only values the
    Board knows: anything else in a file is as if the file was not there."""
    said = {}
    for f in ("kind", "kind_refused"):
        v = read(os.path.join(d, f))
        if v in KINDS:
            said[f] = v
    for f in ("pr", "item"):
        v = read(os.path.join(d, f))
        if NUMBER.match(v):
            said[f] = int(v)
    v = read(os.path.join(d, "class"))
    if v in CLASSES:
        said["class"] = int(v)
    return said


def class_of(d, said):
    """A ticket's class where its file is not there: the lane an older script
    put at the head of its name"""
    lane = re.match(r"([12])\.", os.path.basename(d))
    if lane and not os.path.exists(os.path.join(d, "class")):
        return dict(said, **{"class": int(lane.group(1))})
    return said


def places(helper, queue):
    """The queue's own order, from its script: {ticket: (place, held until)}.
    None when it gave no answer or one that is not whole: a part of an order
    is no order."""
    try:
        r = subprocess.run([sys.executable or "python3", path(helper), "--list", "--queue", queue], capture_output=True, text=True, timeout=ORDER_TIMEOUT)
    except (OSError, ValueError, subprocess.SubprocessError):
        return None
    out = {}
    for line in r.stdout.splitlines():
        f = line.split("\t")
        if len(f) != 4 or not NUMBER.match(f[1]):
            return None
        held = ""
        if f[3]:
            try:
                # A time with no zone is this machine's own; Python 3.9 does not read the Z
                held = datetime.datetime.fromisoformat(re.sub(r"Z$", "+00:00", f[3])).astimezone(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
            except (ValueError, OverflowError, OSError):
                return None
        out[f[0]] = (int(f[1]), held)
    return out if r.returncode == 0 and out else None


def collect_slots(conf, trains_conf, unnamed, now):
    """The build slots' lane and, from the same jobs, the trains' lane"""
    wrapper, make_vars = conf.get("wrapper"), tuple(conf.get("make_vars", MAKE_VARS))
    held = {}
    locks = [path(p) for p in conf.get("locks", [])]
    for d in locks:
        pid = read(os.path.join(d, "pid"))
        if not pid.isdigit() or not alive(pid):
            continue
        j = held.setdefault(pid, {"what": read(os.path.join(d, "what")), "slots": 0, "since": now, **owner_of(d)})
        j["slots"] += 1
        try:
            j["since"] = min(j["since"], os.path.getmtime(os.path.join(d, "pid")))
        except OSError:
            pass
    tickets = []
    q = path(conf["queue"]) if conf.get("queue") else ""
    if q and os.path.isdir(q):
        for t in os.listdir(q):
            m = re.match(r"(\d+)\.(?:(\d+)\.)?(\d+)$", t)
            pid = m.group(3) if m else ""
            if not m or not alive(pid) or pid in held:
                continue
            n = read(os.path.join(q, t, "n"))
            try:
                since = os.path.getmtime(os.path.join(q, t))
            except OSError:
                since = now
            # The queue's own order: the first number, then the second
            tickets.append({"pid": pid, "ticket": t, "order": (int(m.group(1)), int(m.group(2) or pid), t), "lane": "first" if m.group(1) == "2" else "", "what": read(os.path.join(q, t, "what")),
                            "slots": int(n) if n.isdigit() and int(n) > 0 else 1, "since": since, **owner_of(os.path.join(q, t))})
            tickets[-1]["said"] = class_of(os.path.join(q, t), tickets[-1]["said"])
    tickets.sort(key=lambda t: t["order"])
    listed = places(conf["order"], q) if conf.get("order") and tickets else None
    if listed:
        # A ticket that came after the script looked goes behind the ones it knows
        last = max(p for p, _ in listed.values())
        for t in tickets:
            t["place"], hold = listed.get(t["ticket"], (None, ""))
            if t["place"] is None:
                last += 1
                t["place"] = last
            if hold:
                t["said"] = dict(t["said"], held_until=hold)
        tickets.sort(key=lambda t: t["place"])
    pids = list(held) + [t["pid"] for t in tickets]
    args = {p: argv_of(p) for p in pids}
    cmds = commands([p for p in pids if not args[p]])
    cmds.update({p: " ".join(a) for p, a in args.items() if a})
    if wrapper:
        # A slot or a ticket is its wrapper's own process. A pid that is some
        # other program now (the number was given again after the job ended)
        # is not that job, and its command is nobody's to report
        mine = {p for p in pids if re.search(wrapper, cmds.get(p, ""))}
        held = {p: j for p, j in held.items() if p in mine}
        tickets = [t for t in tickets if t["pid"] in mine]
        pids = [p for p in pids if p in mine]
    jobs = {**held, **{t["pid"]: t for t in tickets}}
    cwds = folders([p for p in pids if not jobs[p]["cwd"]])
    running, waiting, rails_run, rails_wait, below, words_of = [], [], [], [], [], []

    def row(pid, what, slots, since, into, rails, more):
        full = cmds.get(pid, what)
        who = job_name(jobs[pid]["cwd"] or cwds.get(pid, ""), unnamed)
        runs = pid if into is running else None
        tr = train_of(full, trains_conf, runs) or train_of(what, trains_conf, runs)
        name = short_args(args[pid], wrapper, make_vars) if args.get(pid) else None
        r = {"what": name or short_command(what, wrapper, make_vars), "who": who, "since": int(since * 1000), "slots": min(64, slots), "session": jobs[pid]["session"], "folder": who, **more}
        if tr:
            r["what"] = ("merge train " + tr["name"]).strip()
            rails.append({"what": ("Train " + tr["name"]).strip(), "who": who, "since": r["since"], "prs": tr["prs"], "slots": r["slots"], "session": r["session"], "folder": who, **more})
            # What holds a train that waits is the head of the queue, when that is another job:
            # the first that may start. A train on hold itself waits for that
            head = next((w for w in waiting if "held_until" not in w), None)
            if into is waiting and head and "held_until" not in more:
                rails[-1]["held_by"] = {k: head[k] for k in ("what", "folder", "session", "since", "slots")}
            if runs:
                below.append(trains_below(pid))
            else:
                words_of.append(train_words(full) or train_words(what))
        into.append(r)

    for pid, j in held.items():
        row(pid, j["what"] or cmds.get(pid, ""), j["slots"], j["since"], running, rails_run, {"lane": "", **j["said"]})
    for i, t in enumerate(tickets):
        row(t["pid"], cmds.get(t["pid"], "") or t["what"], t["slots"], t["since"], waiting, rails_wait, {"lane": t["lane"], "place": t.get("place", i + 1), **t["said"]})
    if trains_conf:
        with_ends(list(zip(rails_run, below)), list(zip(rails_wait, words_of)), trains_conf, now)
    busy = sum(r["slots"] for r in running)
    lane = {"name": conf.get("name", "Build slots"), "kind": "build", "slots": len(locks), "free": max(0, len(locks) - busy), "running": running, "waiting": waiting}
    lanes = [cut(lane)]
    if trains_conf:
        lanes.append(cut({"name": trains_conf.get("name", "Merge trains"), "kind": "train", "running": rails_run, "waiting": rails_wait}))
    return lanes


def cut(lane):
    """A lane inside the Board's limit: the oldest waiting rows, with the count of all"""
    room = max(0, MAX_ROWS - len(lane["running"]))
    lane["running"] = lane["running"][:MAX_ROWS]
    if len(lane["waiting"]) > room:
        lane["waiting_total"] = len(lane["waiting"])
        lane["waiting"] = lane["waiting"][:room]
    return lane


def collect_locks(conf, now):
    lanes = []
    for l in conf:
        d = path(l.get("path", ""))
        if not os.path.isdir(os.path.dirname(d)):
            continue
        pid = read(os.path.join(d, "pid"))
        used = os.path.isdir(d) and (not pid.isdigit() or alive(pid))
        lane = {"name": str(l.get("name", os.path.basename(d)))[:MAX_TEXT], "kind": "device", "free": 0 if used else 1, "running": [], "waiting": []}
        if used:
            # "session", when the holder wrote it: its coding session's id, so
            # the Board knows which of the handheld's users has the lock
            session = read(os.path.join(d, "session"))
            lane["running"].append({"what": short_command(read(os.path.join(d, "what")) or "in use"), "who": plain_name(read(os.path.join(d, "who"))), "since": int(os.path.getmtime(d) * 1000),
                                    **({"session": session} if SESSION.match(session) else {})})
        lanes.append(lane)
    return lanes


def work_folders(repo):
    """The repository's work folders, or None when git gave no list"""
    try:
        r = subprocess.run(["git", "-C", repo, "worktree", "list", "--porcelain"], capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.SubprocessError):
        return None
    listed = [l[9:] for l in r.stdout.splitlines() if l.startswith("worktree ")]
    # The repository's own folder is always in the list: a list without it is no answer
    if r.returncode != 0 or not listed:
        return None
    # git names a folder by its real path: the repository's own, a link resolved, is not a work folder
    return [t for t in listed if os.path.realpath(t) != os.path.realpath(repo) and os.path.isdir(t)]


def collect_gauges(conf, cache, now):
    g = {}
    if conf.get("disk"):
        try:
            g["disk_free_gb"] = round(shutil.disk_usage(path(conf["disk"])).free / 1e9)
        except OSError:
            pass
    repo = path(conf["repo"]) if conf.get("repo") else ""
    if repo and os.path.isdir(repo):
        trees = work_folders(repo)
        # git did not answer (a busy machine, a lock): nothing is said of the folders
        # this time, and what is known of them is kept. No answer is not "none"
        if trees is None:
            return g
        g["folders"] = len(trees)
        known = {t: v for t, v in (cache.get("trees") or {}).items() if t in trees}
        due = sorted((t for t in trees if t not in known or now - known[t]["at"] >= FOLDERS_EVERY), key=lambda t: known.get(t, {}).get("at", 0))
        budget, start = conf.get("folders_budget", FOLDERS_BUDGET), time.monotonic()
        for t in due:
            if time.monotonic() - start >= budget:
                break
            try:
                r = subprocess.run(["git", "-C", t, "status", "--porcelain", "-uno"], capture_output=True, text=True, timeout=10)
            except (OSError, subprocess.SubprocessError):
                continue
            # A status that did not answer says nothing: the folder is asked again next time
            if r.returncode == 0:
                known[t] = {"changed": bool(r.stdout.strip()), "at": now}
        cache["trees"] = known
        cache.pop("folders", None)
        # The count is said only when every folder was read: a part of it is no count
        if all(t in known for t in trees):
            g["folders_changed"] = sum(1 for t in trees if known[t]["changed"])
    return g


def mends(message, check):
    """Whether a commit's message says that it mends this check. A message that only names it does not"""
    first, _, rest = message.strip().partition("\n")
    if first.startswith(check + ":"):
        return True
    name = re.compile(r"(?<![\w-])" + re.escape(check) + r"(?![\w-])")
    return any(name.search(x) and FAILED.search(x) for x in [first] + re.split(r"(?<=[.;:])\s+|\n\s*\n", rest))


def fixed_at(repo, main, checks, since, cache):
    """{check: when its last fix reached main}, None when git gave no answer: a
    busy Mac says nothing about the fixes. A fix counts from its merge, not from
    the day it was written"""
    def git(*a):
        try:
            r = subprocess.run(["git", "-C", repo, *a], capture_output=True, text=True, errors="replace", timeout=10)
        except (OSError, subprocess.SubprocessError):
            return None
        return r.stdout if r.returncode == 0 else None
    log = git("log", "--no-merges", "--since-as-filter=%d" % (since - 86400 * FIX_AGE), "--format=%H%n%B%x00", main, "--")
    if log is None:
        return None
    known, landed, fixed, line = cache.get("landed") or {}, {}, {}, None
    for entry in log.split("\0"):
        commit, _, message = entry.strip().partition("\n")
        named = [c for c in checks if c in message and mends(message, c)]
        if not named:
            continue
        at = known.get(commit)
        if at is None:
            if line is None:
                line = git("log", "--first-parent", "--format=%H %ct", main, "--")
                if line is None:
                    return None
                line = [x.split() for x in line.splitlines()]
            # It reached main with the oldest commit of main's own line that is it or comes after it
            after = git("rev-list", "--ancestry-path", commit + ".." + main, "--")
            if after is None:
                return None
            after = set(after.split()) | {commit}
            at = min((int(t) for h, t in line if h in after), default=None)
            if at is None:
                continue
        landed[commit] = at
        for c in named:
            fixed[c] = max(fixed.get(c, 0), at)
    cache["landed"] = landed
    return fixed


def fixes_known(repo, main, checks, since, cache):
    """The fixes, and the checks they are known for. With no answer from git,
    those of the last time it answered; a check that failed since is not among
    them, and whether it was fixed is not known"""
    fixed = fixed_at(repo, main, checks, since, cache) if checks and os.path.isdir(repo) else {}
    if fixed is not None:
        cache["fixes"] = {"at": fixed, "checks": sorted(checks)}
        return fixed, set(checks)
    last = cache.get("fixes") or {}
    return last.get("at") or {}, set(last.get("checks") or [])


def collect_gates(conf, now, cache):
    """The gates, and the checks that fail often: None for these when nobody
    knows which of them were fixed since"""
    gates, flaky = [], []
    d = path(conf["records"]) if conf.get("records") else ""
    if d and os.path.isdir(d):
        recs = sorted((os.path.join(d, f) for f in os.listdir(d) if f.endswith(".json")), key=os.path.getmtime)[-MAX_GATES:]
        for f in recs:
            try:
                with open(f, encoding="utf-8") as h:
                    r = json.load(h)
            except (OSError, ValueError):
                continue
            if isinstance(r, dict) and "verdict" in r:
                gates.append({"at": int(os.path.getmtime(f) * 1000), "ok": str(r["verdict"]).lower() in PASSED, "prs": len(r.get("heads") or {})})
    reg = path(conf["failures"]) if conf.get("failures") else ""
    if reg and os.path.isfile(reg):
        start = now - 86400 * int(conf.get("days", 7))
        since = time.strftime("%Y-%m-%d", time.gmtime(start))
        failed, count, gate = [], {}, set()
        with open(reg, encoding="utf-8", errors="replace") as h:
            for line in h:
                p = line.rstrip("\n").split("\t")
                if len(p) > 2 and p[1][:10] >= since and re.match(r"[\w.-]{1,80}$", p[0]):
                    # One row for each system: a gate that failed on both is one failure
                    if (p[0], p[1], p[2]) not in gate:
                        gate.add((p[0], p[1], p[2]))
                        failed.append((p[0], p[1]))
        repo = path(conf["repo"]) if conf.get("repo") else ""
        fixed, known = fixes_known(repo, conf.get("main", "origin/main"), {c for c, _ in failed}, start, cache)
        if failed and not known:
            return gates, None
        for c, when in failed:
            if c not in known:
                continue
            # The register's times are UTC, to the minute, as text: a fix's time is read the same way
            if c not in fixed or when > time.strftime("%Y-%m-%dT%H:%MZ", time.gmtime(fixed[c])):
                count[c] = count.get(c, 0) + 1
        flaky = [{"check": c, "n": n} for c, n in sorted(count.items(), key=lambda x: -x[1])[:MAX_FLAKY]]
    return gates, flaky


# ---- what is left out of a session's words. The same lines are in
# tools/session-state.py and tools/board-report.py: each runs alone, from a
# copy of its own, and the second does not trust what the first wrote
GAP = "\u2026"
# More of a text than this is cut away, at a space: far more than is ever kept
REDACT_MAX = 4000
PRIVATE_KEY = re.compile(r"-----BEGIN [A-Z0-9 ]*PRIVATE KEY[A-Z ]*-----.*?(?:-----END [A-Z0-9 ]*PRIVATE KEY[A-Z ]*-----|\Z)", re.S)
USERINFO = re.compile(r"\b([A-Za-z][A-Za-z0-9+.-]{0,20}://)(?:[^\s/?#]*@|[^\s/:@]+:(?!\d+(?:[/?#]|\s|$))[^\s@]*@)")
SCHEME = re.compile(r"\b((?i:bearer)|Basic|BASIC)\s+(?:\u2026(?!\w)|[\"'`]*[^\s\"'`]+)")
# A value after its label: between its marks, whole, however many lines, the
# marks of three before those of one; else its first word, and for a header
# the scheme before it or the other cookies after it. What was left out before
# is matched as it is, so a second pass takes no more. No two parts beside each
# other take the same character, so a long hostile text costs no more than its
# length
SECRET_LABEL = re.compile(r"""((?:(?i:password|passwd|passphrase|pwd|secret|token|api[ _-]?key|authorization|cookie)|(?<![A-Za-z0-9])(?i:key)|(?<=[a-z])Key)s?(?:[_-][\w-]{0,60})?(?:[\\"'`*\])][\\"'`*_\])]*)?\s*(?::=|=>|[:=\uff1a])\s*(?:[*_]+\s*)?)"""
                          r"""(\u2026(?!\w)|```(?s:.*?)(?:```|\Z)|``(?s:.*?)(?:``|\Z)|\"{3}(?s:.*?)(?:\"{3}|\Z)|'{3}(?s:.*?)(?:'{3}|\Z)|\\"(?s:.*?)(?:\\"|\Z)"""
                          r"""|"(?:[^"\\]|\\(?s:.))+(?:"|\Z)|'(?:[^'\\]|\\(?s:.))+(?:'|\Z)|`[^`]+(?:`|\Z)|[^\s;]+(?:;\s*[^\s;=]+=[^\s;]+)*)""")
AUTH = re.compile(r"((?i:authorization)_*(?:[\"'`*][\"'`*_]*)?\s*[:=]\s*(?:[*_]+\s*)?[\"'`]*)[A-Za-z][\w-]*\s+(?:\u2026(?!\w)|[^\s\"'`]+)")
UUID = re.compile(r"(?<![0-9A-Fa-f])[0-9A-Fa-f]{8}(?:-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}(?![0-9A-Fa-f])")
KNOWN_KEY = re.compile(r"(?<![A-Za-z0-9])(?:(?:sk-|[spr]k_(?:live|test)|gh[opsur]_|github_pat_|glpat-|xox[abpsr]-|ya29\.|zbm_)\S+|(?:AKIA|ASIA|AIza)[\w-]{8,}|eyJ[\w-]*\.[\w-]*\.[\w-]*)")


# Short words of a path that have no vowel, or hardly one
SHORT = set("c h md py js mjs ts css html htm json sh txt png svg jpg gif mp4 wav src res mk cfg ini yml yaml toml sql img xz gz tar zip dtb dts so git gh ci pr rc ui sd usb hw tv bt gb gbc gba nes ps1 psp px2 www com org".split())


def reads(word):
    """Whether a run of letters could be a word: some vowels, not too many consonants in a row"""
    w = word.lower()
    vowels = sum(c in "aeiouy" for c in w)
    return 3 <= len(w) <= 18 and vowels * 7 >= len(w) and not re.search(r"[^aeiouy]{6}", w)


def random_like(token):
    """Whether a token is more noise than words: too little of it can be read
    as words and numbers, or one unbroken run in it is noise. Names, paths,
    dates and a short commit hash are not"""
    def noise(v):
        size = clear = pieces = hashes = 0
        for run in re.findall(r"[A-Za-z0-9]+", v):
            size += len(run)
            if run.isdigit() and len(run) <= 8:
                clear += len(run)
                continue
            # One short commit hash, as a branch's name can end with
            if not hashes and re.fullmatch(r"[0-9a-f]{6,12}", run):
                clear, pieces, hashes = clear + len(run), pieces + 1, 1
                continue
            if run.lower() in SHORT:
                clear, pieces = clear + len(run), pieces + 1
                continue
            parts = re.findall(r"[A-Z]?[a-z]+|[A-Z]+|\d+", run)
            clear += sum(len(p) for p in parts if (2 <= len(p) <= 8 if p.isdigit() else reads(p)))
            # A run cut into many small pieces by its digits and capitals is no word, whatever they spell
            pieces += len(parts) + (len(parts) if len(run) >= 10 and len(run) < 3.2 * len(parts) else 0)
        return size > 0 and (clear * 2 < size or size < 2.4 * pieces)
    if re.fullmatch(r"\W*\d{4}-\d\d-\d\dT[\d:.]+Z?\W*", token):
        return False
    if len(token) >= 20 and noise(token):
        return True
    for run in re.findall(r"[A-Za-z0-9]+", token):
        # Unbroken and long: letters with digits among them, or capitals in every few letters
        if len(run) >= 16 and ((re.search(r"\d", run) and re.search(r"[A-Za-z]", run)) or len(run) < 4 * len(re.findall(r"[A-Z]?[a-z]+|[A-Z]+", run))):
            return True
        if len(run) >= 13 and noise(run):
            return True
    return False


def redact(text):
    """A text with what may be a secret left out: known keys, what follows
    Bearer or a label such as "password:", a URL's user, a UUID, a private key,
    and any long token that reads as noise. Doing it twice changes nothing."""
    if len(text) > REDACT_MAX:
        # The last word can be a part of a secret, too short to be known as one
        text = text[:REDACT_MAX]
        text = text[:max(text.rfind(c) for c in " \n\t") + 1]
    text = PRIVATE_KEY.sub(GAP, text)
    text = USERINFO.sub(lambda m: m.group(1) + GAP + "@", text)
    text = AUTH.sub(lambda m: m.group(1) + GAP, text)
    text = SCHEME.sub(lambda m: m.group(1) + " " + GAP, text)
    text = SECRET_LABEL.sub(lambda m: m.group(1) + GAP, text)
    text = UUID.sub(GAP, text)

    def token(m):
        t = m.group(0)
        if KNOWN_KEY.search(t):
            return GAP
        # A path or an address keeps the parts that can be read
        if re.match(r"~?/|[A-Za-z][A-Za-z0-9+.-]*://", t.lstrip("\"'`([<*")):
            return "/".join(GAP if random_like(p) else p for p in t.split("/"))
        return GAP if random_like(t) else t
    return re.sub(r"\S+", token, text)
# ---- end of what is left out


def utc(v):
    """A time of a state file (ISO, UTC) in seconds, or None"""
    try:
        return datetime.datetime.strptime(v, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=datetime.timezone.utc).timestamp()
    except (TypeError, ValueError):
        return None


def said_text(v, most):
    """A session's own words as one line, cut, with nothing of this machine:
    its home folder is ~, and what may be a secret is left out (redact)"""
    v = redact(v.replace(os.path.expanduser("~"), "~")) if isinstance(v, str) else ""
    v = " ".join(v.split())
    return v if len(v) <= most else v[:most - 1].rstrip() + "\u2026"


def programs(pids):
    """Each live pid's age in seconds and its program's path"""
    out = {}
    if pids:
        for line in sh(["ps", "-o", "pid=,etime=,comm=", "-p", ",".join(pids)]).splitlines():
            m = re.match(r"\s*(\d+)\s+(?:(?:(\d+)-)?(\d+):)?(\d+):(\d+)\s+(.*)$", line)
            if m:
                d, h, mins, s = (int(x or 0) for x in m.groups()[1:5])
                out[m.group(1)] = (((d * 24 + h) * 60 + mins) * 60 + s, m.group(6))
    return out


def session_files(d):
    """Every whole state file of the folder: (its path, what it holds)"""
    out = []
    for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if not SESSION_FILE.match(f):
            continue
        try:
            with open(os.path.join(d, f), encoding="utf-8") as h:
                s = json.load(h)
        except (OSError, ValueError):
            continue
        if isinstance(s, dict) and s.get("session") == f[:-5] and isinstance(s.get("pid"), int) and all(utc(s.get(k)) for k in ("since", "seen", "started")) \
                and (s.get("state") == "ended" or (s.get("state") in LIVE_STATES and s.get("why") in LIVE_WHY)):
            out.append((os.path.join(d, f), s))
    return out


def running(files):
    """{session: its program's path} of the sessions whose process still runs.
    A process that began after its session's last word is another one, that
    was given the same number"""
    now, up, out = time.time(), programs(sorted({str(s["pid"]) for _, s in files})), {}
    for _, s in files:
        p = str(s["pid"])
        if p in up:
            if now - up[p][0] <= utc(s["seen"]) + 5:
                out[s["session"]] = up[p][1]
        elif not up and alive(p):
            # The system did not answer: what is known is that the number is in use
            out[s["session"]] = ""
    return out


def collect_sessions(conf, unnamed, now):
    """The sessions of this machine, or None with no folder of state files"""
    d = path(conf.get("dir") or SESSIONS)
    if not os.path.isdir(d):
        return None
    files = session_files(d)
    up, out = running(files), []
    text = lambda v: v if isinstance(v, str) else ""
    whole = lambda v: v if isinstance(v, int) and not isinstance(v, bool) and 0 <= v <= 100000 else 0
    for _, s in files:
        state, why, program = s["state"], s.get("why"), up.get(s["session"])
        if state == "ended":
            why = why if why in END_WHY else "other"
        elif program is None:
            state, why = "gone", state
        if state in ("ended", "gone") and now - utc(s["seen"]) > SESSION_SENT:
            continue
        app = next((a["name"] for a in conf.get("apps", []) if program and re.search(a["match"], program)), "")
        answers = s.get("answers") if isinstance(s.get("answers"), list) else []
        out.append({"session": s["session"], "host": text(s.get("host")) if SESSION.match(text(s.get("host"))) else "", "folder": job_name(text(s.get("cwd")), unnamed),
                    "branch": text(s.get("branch"))[:120], "title": said_text(s.get("title"), 120), "model": said_text(s.get("model"), 60), "app": app[:40],
                    "state": state, "why": why, "since": s["since"], "seen": s["seen"], "started": s["started"], "turns": whole(s.get("turns")), "recap": said_text(s.get("recap"), 400),
                    "ask": said_text(s.get("ask"), 200), "answers": [a for a in (said_text(a, 40) for a in answers) if a][:4],
                    "blocked": s.get("blocked") is True, "background": whole(s.get("background")),
                    "refused": whole(s.get("refused")), "refused_what": said_text(s.get("refused_what"), 120) if whole(s.get("refused")) else ""})
    out.sort(key=lambda s: s["seen"], reverse=True)
    out.sort(key=lambda s: s["state"] != "waits")
    return out[:MAX_SESSIONS]


def collect_coordinator(conf, now):
    """The session that has the coordinator's duty now, or None: no file, one
    that is not whole, or a beat that is old or not yet"""
    try:
        with open(path(conf["duty"]), encoding="utf-8") as h:
            duty = json.load(h)
        session, host, beat = duty["session"], duty.get("holder"), int(duty["beat"])
    except (OSError, ValueError, TypeError, KeyError, AttributeError, OverflowError):
        return None
    if not isinstance(session, str) or not SESSION.match(session) or not -60 <= now - beat <= conf.get("fresh_s", DUTY_FRESH):
        return None
    return {"session": session, "host": host if isinstance(host, str) and SESSION.match(host) else "", "beat": iso_utc(beat)}


def drop_old_sessions(conf, now):
    """Delete the state files of the sessions that ended, or are gone, a week ago"""
    files = [(f, s) for f, s in session_files(path(conf.get("dir") or SESSIONS)) if now - utc(s["seen"]) > SESSION_KEPT]
    up = running(files)
    for f, s in files:
        if s["state"] == "ended" or s["session"] not in up:
            try:
                os.unlink(f)
            except OSError:
                pass


def cables(match):
    """The addresses of the handhelds on this machine's USB cables, or None
    when the system does not say its interfaces. A handheld is the first of a
    /30, this machine the second (tools/cable-host reads them the same way)"""
    said = sh(["ip", "-4", "-o", "addr", "show"] if sys.platform.startswith("linux") else ["ifconfig"])
    if not said:
        return None
    out = []
    for m in re.finditer(r"\binet (\d+\.\d+\.\d+)\.(\d+)(?:/30\b| netmask (?:0xfffffffc|255\.255\.255\.252)\b)", said):
        if (m.group(1) + ".").startswith(match) and int(m.group(2)) % 4 == 2:
            out.append("%s.%d" % (m.group(1), int(m.group(2)) - 1))
    return out


def hostname_of(address, key):
    """A handheld's own name. It is on this machine's cable and only its name
    is read, so its host key, new after each install, is not asked about"""
    try:
        r = subprocess.run(["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=3", "-o", "IdentitiesOnly=yes", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null", "-o", "LogLevel=ERROR",
                            "-i", path(key), "root@" + address, "cat /etc/hostname"], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=10, env=dict(os.environ, ZYPEROS_ROLE="reporter"))
    except (OSError, ValueError, subprocess.SubprocessError):
        return ""
    return plain_name(r.stdout.strip()) if r.returncode == 0 else ""


def device_uses(tsv, now):
    """{address: its uses of the last day, the oldest first}, from the lines of tools/device-use"""
    out = {}
    for line in read(tsv).splitlines():
        f = line.split("\t")
        if len(f) != 5 or not re.match(r"\d{9,11}$", f[0]) or not 0 <= now - int(f[0]) + 60 <= USE_SAID + 60:
            continue
        ids = [v if SESSION.match(v) else "" for v in f[2:4]]
        out.setdefault(f[1], []).append({"at": min(int(f[0]), int(now)), "session": ids[0], "host": ids[1], "folder": plain_name(f[4])})
    return out


def collect_devices(conf, now):
    """A lane for each handheld: connected or not, who used it in the last 10 minutes, and its last use"""
    tsv = path(conf.get("use") or DEVICE_USE)
    here, names, kept = cables(conf.get("match", "10.42.")), conf.get("names") or {}, os.path.join(os.path.dirname(tsv), "hosts.json")
    if here is None:
        return []
    try:
        with open(kept, encoding="utf-8") as h:
            known = json.load(h)
        hosts, asked = {a: dict(v) for a, v in known["hosts"].items()}, float(known["asked"])
    except (OSError, ValueError, TypeError, KeyError, AttributeError):
        hosts, asked = {}, 0
    for a, v in list(hosts.items()):
        if a in here and v.get("up"):
            v["seen"] = now
        elif a in here:
            # It went away and came back: another handheld can have the address now
            del hosts[a]
        elif now - v.get("seen", 0) > USE_SAID:
            del hosts[a]
        else:
            # Gone, with its name kept for a day: its uses under this address are still its own
            v["up"] = False
    for a in here:
        hosts.setdefault(a, {"name": "", "up": True, "seen": now, "tried": 0})
    due = [a for a in here if not hosts[a]["name"] and now - hosts[a].get("tried", 0) >= HOST_AGAIN]
    if due and conf.get("key") and now - asked >= HOST_EVERY:
        a = min(due, key=lambda a: hosts[a].get("tried", 0))
        asked = hosts[a]["tried"] = now
        hosts[a]["name"] = hostname_of(a, conf["key"])
    try:
        os.makedirs(os.path.dirname(kept), mode=0o700, exist_ok=True)
        put_whole(kept, json.dumps({"asked": asked, "hosts": hosts}))
    except OSError:
        pass
    uses, found = device_uses(tsv, now), {}
    for a, v in hosts.items():
        if v["name"] or v["up"]:
            f = found.setdefault(names.get(v["name"], v["name"]) or "Handheld", {"up": False, "uses": []})
            f["up"] = f["up"] or v["up"]
            f["uses"] += uses.get(a, [])
    lanes = []
    for name in list(dict.fromkeys(list(names.values()) + list(found))):
        f, by = found.get(name, {"up": False, "uses": []}), {}
        said = sorted(f["uses"], key=lambda u: u["at"])
        for u in said:
            if now - u["at"] <= USE_NOW:
                one = by.setdefault(u["host"] or u["session"], {"n": 0, "first": iso_utc(u["at"])})
                one.update(session=u["session"], host=u["host"], folder=u["folder"], n=one["n"] + 1, last=iso_utc(u["at"]))
        now_by = sorted(by.values(), key=lambda u: u["last"], reverse=True)[:MAX_USES] if f["up"] else []
        last = {k: said[-1][k] for k in ("session", "host", "folder")} if said else None
        lanes.append({"name": str(name)[:MAX_TEXT], "kind": "device", "free": 0 if now_by or not f["up"] else 1, "running": [], "waiting": [], "connected": f["up"], "uses": now_by,
                      "last_use": dict(last, at=iso_utc(said[-1]["at"])) if last else None})
    return lanes


def iso_utc(at):
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(at))


def with_locks(devices, locks):
    """One lane for a handheld that is on a cable and has a lock, by its name"""
    held = {l["name"]: l for l in locks}
    out = []
    for d in devices:
        l = held.pop(d["name"], None)
        if l and l["running"]:
            d["running"], d["free"] = l["running"], 0
        out.append(d)
    return out + [l for l in locks if l["name"] in held]


def trim_uses(conf):
    """Keep the lines of tools/device-use under their limit: the newest stay"""
    tsv = path(conf.get("use") or DEVICE_USE)
    try:
        with open(tsv, encoding="utf-8", errors="replace") as h:
            lines = h.readlines()
            if len(lines) > USE_LINES:
                # The second read takes what was written since the first
                put_whole(tsv, "".join(lines[-USE_KEPT:]), lambda: h.read())
    except OSError:
        pass


def processes():
    """Every process: {pid: (its parent, its part of a core in percent, its memory in KB, its program's name)}"""
    out = {}
    for line in sh(["ps", "-axo", "pid=,ppid=,%cpu=,rss=,comm="]).splitlines():
        m = re.match(r"\s*(\d+)\s+(\d+)\s+(\d+(?:[.,]\d+)?)\s+(\d+)\s+(.+)$", line)
        if m:
            out[int(m.group(1))] = (int(m.group(2)), float(m.group(3).replace(",", ".")), int(m.group(4)), m.group(5).strip())
    return out


def collect_usage(procs, owners):
    """Who uses the processor now: each session of owners ({pid: its ids}) with
    all that it started, and each other program by its name, the largest first"""
    total = {}
    for pid, (parent, cpu, rss, program) in procs.items():
        at, seen = pid, set()
        while at in procs and at not in owners and at not in seen:
            seen.add(at)
            at = procs[at][0]
        # One that ended and is not collected yet has its name in parentheses
        who = owners.get(at) or {"name": plain_name(program.strip("()").rstrip("/").rsplit("/", 1)[-1])[:40].strip() or "?"}
        t = total.setdefault(json.dumps(who, sort_keys=True), {"who": who, "cpu": 0, "rss": 0})
        t["cpu"] += cpu
        t["rss"] += rss
    out = sorted((t for t in total.values() if t["cpu"] >= USAGE_FROM), key=lambda t: -t["cpu"])[:MAX_USAGE]
    return [dict(t["who"], cpu=round(t["cpu"]), mem_mb=round(t["rss"] / 1024)) for t in out]


def report(conf, now=None):
    now = now or time.time()
    unnamed = {path(p) for p in conf.get("unnamed", [])}
    cache_file = path(conf.get("cache", CACHE))
    try:
        with open(cache_file, encoding="utf-8") as h:
            cache = json.load(h)
    except (OSError, ValueError):
        cache = {}
    before = json.dumps(cache, sort_keys=True)
    out = {"lanes": []}
    if conf.get("slots"):
        trains = conf.get("trains")
        out["lanes"] += collect_slots(conf["slots"], trains and dict({"records": (conf.get("gates") or {}).get("records")}, **trains), unnamed, now)
    out["lanes"] += with_locks(collect_devices(conf["devices"], now) if conf.get("devices") else [], collect_locks(conf.get("locks", []), now))
    out["lanes"] = out["lanes"][:MAX_LANES]
    if conf.get("gauges"):
        out["gauges"] = collect_gauges(conf["gauges"], cache, now)
    if conf.get("gates"):
        out["gates"], flaky = collect_gates(dict({"repo": (conf.get("gauges") or {}).get("repo")}, **conf["gates"]), now, cache)
        # Not known is left out: an empty list would say that none fails
        if flaky is not None:
            out["flaky"] = flaky
    sessions = collect_sessions(conf.get("sessions") or {}, unnamed, now)
    if sessions is not None:
        out["sessions"] = sessions
    coordinator = collect_coordinator(conf["coordinator"], now) if (conf.get("coordinator") or {}).get("duty") else None
    if coordinator:
        out["coordinator"] = coordinator
    procs = processes()
    if procs:
        files = session_files(path((conf.get("sessions") or {}).get("dir") or SESSIONS))
        up = running(files)
        out["usage"] = collect_usage(procs, {s["pid"]: {"session": s["session"], "host": s["host"] if isinstance(s.get("host"), str) and SESSION.match(s["host"]) else ""} for _, s in files if s["session"] in up})
        out["gauges"] = dict(out.get("gauges") or {}, load1=round(os.getloadavg()[0], 1), cores=os.cpu_count() or 1)
    if json.dumps(cache, sort_keys=True) != before:
        try:
            os.makedirs(os.path.dirname(cache_file), exist_ok=True)
            with open(cache_file, "w", encoding="utf-8") as h:
                json.dump(cache, h)
        except OSError:
            pass
    return out


def send(conf, body):
    token = read(path(conf.get("token_file", "")))
    if not token:
        sys.exit("board-report: no token in %s (make one on the Control Room page: Add a machine)" % conf.get("token_file", "token_file"))
    url = conf.get("board", "https://zyperos.com").rstrip("/") + "/board/machine"
    req = urllib.request.Request(url, data=json.dumps(body, ensure_ascii=False).encode("utf-8", "replace"), method="POST",
                                 headers={"Authorization": "Bearer " + token, "Content-Type": "application/json", "User-Agent": "zyperos-board-report"})
    try:
        # The Board reads its line again before it answers, GitHub too when its kept read is old
        with urllib.request.urlopen(req, timeout=20) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        try:
            why = json.load(e).get("error", "")
        except ValueError:
            why = ""
        sys.exit("board-report: the Board answered %d%s" % (e.code, ": " + why if why else ""))
    except (urllib.error.URLError, OSError, ValueError) as e:
        sys.exit("board-report: not sent: %s" % e)


def keep(conf, name, text):
    """A file beside the cache, whole: a reader never finds a part of it"""
    d = os.path.dirname(path(conf.get("cache", CACHE)))
    os.makedirs(d, exist_ok=True)
    put_whole(os.path.join(d, name), text)


def put_whole(file, text, more=lambda: ""):
    """Write a file aside and rename it into its place. more() is asked last,
    for what came while the text was written"""
    fd, aside = tempfile.mkstemp(dir=os.path.dirname(file), prefix=".aside-", suffix="-" + os.path.basename(file))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as h:
            h.write(text)
            h.write(more())
        os.replace(aside, file)
    except OSError:
        os.unlink(aside)
        raise


def keep_answer(conf, answer):
    """What the Board's answer to an accepted report says: its alarms, the
    decisions whose answer waits for its session, and the work that goes first
    in the build queue. A part the answer does not have
    leaves its file as it was."""
    if isinstance(answer.get("alarms"), list):
        keep(conf, "alarms.json", json.dumps(answer["alarms"], indent=1))
    if isinstance(answer.get("decisions"), list):
        keep(conf, "decisions.json", json.dumps(answer["decisions"], indent=1))
    first = answer["queue"].get("first") if isinstance(answer.get("queue"), dict) else None
    if isinstance(first, list):
        keep(conf, "queue-first.tsv", "".join(line for line in map(first_line, first) if line))


def first_line(e):
    """One entry as the line that the build queue's script reads, or None: a
    line is only numbers and a word from the list, whatever came"""
    if not isinstance(e, dict) or e.get("why") not in WHY:
        return None
    n = ["" if e.get(k) is None else str(e[k]) for k in ("pr", "item")]
    if not any(n) or any(v and not re.match(r"[1-9]\d{0,8}$", v) for v in n):
        return None
    return "\t".join(n + [e["why"]]) + "\n"


def turn(conf, kick, now=None):
    """The lock file, held, when a report may be sent now, else None. It holds
    when the last one began, so one that fails is not tried at each change"""
    file = os.path.splitext(path(conf.get("cache", CACHE)))[0] + ".lock"
    os.makedirs(os.path.dirname(file), exist_ok=True)
    h = open(file, "a+", encoding="utf-8")
    try:
        fcntl.flock(h, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        h.close()
        return None
    now = now or time.time()
    h.seek(0)
    last = h.read().strip()
    # A time ahead of the clock (it was set back) holds nothing up
    if kick and re.match(r"\d{1,12}$", last) and 0 <= now - int(last) < KICK_EVERY:
        h.close()
        return None
    h.seek(0)
    h.truncate()
    h.write("%d\n" % now)
    h.flush()
    return h


def agent(config_file):
    copy = path(HOME_COPY)
    return os.path.expanduser("~/Library/LaunchAgents/%s.plist" % LABEL), copy, {
        # The system's Python where there is one: a path that an upgrade does not move
        "Label": LABEL, "ProgramArguments": ["/usr/bin/python3" if os.path.exists("/usr/bin/python3") else sys.executable, "-I", copy, "--config", config_file],
        # A little below the work it reports on, and no more: in the system's background band
        # (ProcessType Background, LowPriorityIO) a run on a busy machine took minutes where it
        # takes seconds, and the machine went silent on the page just when it had most to say
        "StartInterval": 60, "RunAtLoad": True, "Nice": 5,
        "StandardErrorPath": os.path.expanduser("~/Library/Logs/zyperos-board-report.log")}


def install(config_file, show):
    if sys.platform != "darwin":
        sys.exit("board-report: --install is for macOS (launchd). Elsewhere, run it each minute with cron or a systemd timer.")
    plist, copy, body = agent(config_file)
    if show:
        sys.stdout.write(plistlib.dumps(body).decode())
        print("It would be written to %s, and this script copied to %s." % (plist, copy))
        return
    # A copy of its own, so a checkout that moves or changes branch does not stop it
    os.makedirs(os.path.dirname(copy), exist_ok=True)
    shutil.copyfile(os.path.abspath(__file__), copy)
    os.makedirs(os.path.dirname(plist), exist_ok=True)
    with open(plist, "wb") as h:
        plistlib.dump(body, h)
    dom = "gui/%d" % os.getuid()
    subprocess.run(["launchctl", "bootout", dom + "/" + LABEL], capture_output=True)
    r = subprocess.run(["launchctl", "bootstrap", dom, plist], capture_output=True, text=True)
    if r.returncode:
        sys.exit("board-report: launchctl: %s" % r.stderr.strip())
    print("Installed: it sends each minute. Its log: ~/Library/Logs/zyperos-board-report.log. Stop it with --uninstall.")


def stopped(code, err):
    """Whether launchd runs the agent no more, from bootout's answer, and what it said when it does"""
    # 3: no such process, 113: no such service. It was not running
    return (True, "") if code in (0, 3, 113) else (False, err.strip() or "launchctl ended with %d" % code)


def uninstall():
    plist, copy, _ = agent("")
    r = subprocess.run(["launchctl", "bootout", "gui/%d/%s" % (os.getuid(), LABEL)], capture_output=True, text=True)
    gone, why = stopped(r.returncode, r.stderr)
    for f in (plist, copy):
        try:
            os.remove(f)
        except OSError:
            pass
    if not gone:
        sys.exit("board-report: its files are removed, but launchd did not stop the agent: %s. It ends when you log out." % why)
    print("Removed. The machine sends nothing now; the Control Room shows it as silent until you remove it there.")


# For the self-test: a text, and what is left of it. The two AWS words are in
# parts, so that a scan of this file for keys does not take them for real ones
REDACTED = (
    ("the key sk-abc1, sk_live_x1 or pk_live_x1", "the key \u2026 \u2026 or \u2026"),
    ("ghp_a1 gho_a1 ghs_a1 ghu_a1 github_pat_a1 glpat-a1 xoxb-a1 ya29.a1 zbm_a1", " ".join(["\u2026"] * 9)),
    ("AKIA" "ABCDEFGHIJKLMNOP and ASIA" "ABCDEFGHIJKLMNOP and AIzaSyA-1234567", "\u2026 and \u2026 and \u2026"),
    ("a eyJhbGci.eyJzdWIi.abc-_1 b", "a \u2026 b"),
    ("send Bearer abc.def now, or Basic dXNlcg== now", "send Bearer \u2026 now, or Basic \u2026 now"),
    ("Password: hunter2 and pwd=x and passwd = 'a b' end", "Password: \u2026 and pwd=\u2026 and passwd = \u2026 end"),
    ("DB_PASSWORD=x9 API key: q1 apiKey=q2 secret: q3 KEY=q4 z", "DB_PASSWORD=\u2026 API key: \u2026 apiKey=\u2026 secret: \u2026 KEY=\u2026 z"),
    ('{"token": "abc d"} **Token:** `a b` z', '{"token": \u2026} **Token:** \u2026 z'),
    ("password: ```hunter2``` z", "password: \u2026 z"),
    ("password:\n```sh\nhunter2 b\n``` z", "password:\n\u2026 z"),
    ('token = """abc\n def""" z', "token = \u2026 z"),
    ("token = \'\'\'abc def\'\'\' and pwd: ``a b`` z", "token = \u2026 and pwd: \u2026 z"),
    ('secret: "" and key: "a\\" b" z', "secret: \u2026 and key: \u2026 z"),
    ('{\\"token\\": \\"abc d\\"} z', '{\\"token\\": \u2026} z'),
    ("Bearer 'abc' z", "Bearer \u2026' z"),
    ("_**Password**_: hunter2 z", "_**Password**_: \u2026 z"),
    ("_`token`_: x1 z", "_`token`_: \u2026 z"),
    ("_**Authorization**_: Digest abc z, **Authorization:** Digest abc z", "_**Authorization**_: \u2026 z, **Authorization:** \u2026 z"),
    ("Authorization: Basic abc x", "Authorization: \u2026 x"),
    ("Cookie: a=b; c=d x", "Cookie: \u2026 x"),
    ("https://me:p4ss@h.example/x and postgres://u:p/w@db:5432/x", "https://\u2026@h.example/x and postgres://\u2026@db:5432/x"),
    ("the session 0a1b2c3d-1111-4222-8333-444455556666 ran", "the session \u2026 ran"),
    ("-----BEGIN RSA PRIVATE KEY-----\nMIIE a\n-----END RSA PRIVATE KEY----- z", "\u2026 z"),
    ("-----BEGIN PRIVATE KEY----- MIIE a", "\u2026"),
    ("aB3.dE-5f/Gh+7jK=9LmN0pQ or 9f8a7b6c5d4e3f2a1b0c9d8e or kJhGfDsAqWeRtYuIoPlK", "\u2026 or \u2026 or \u2026"),
) + tuple((v, v) for v in (
    "PR #1134 and item #412 at 5f07115e and c435792eab12", "me/app-reader-17a8c8 and fix/lamp-colors-r36s and codex/board-91-r45hv22",
    "~/src/ZyperOS/tools/board-report.py and portal/test/queue-first.test.js", "https://github.com/tarikbc/ZyperOS/pull/1134 at 2026-12-22T20:00:00Z",
    "ZyperOS-v1.1.3-rc.1-gkd-pixel2.img.xz", "The key is ready, and the token too. A secret place.", "monkey: yes, keyboard: no"))


def self_test():
    dead = subprocess.Popen([sys.executable, "-c", "pass"])
    dead.wait()
    gone = str(dead.pid)
    with tempfile.TemporaryDirectory() as d:
        work = os.path.join(d, "work", "my-fix")
        os.makedirs(os.path.join(work, ".git"))
        os.makedirs(os.path.join(work, "sub"))
        # A stand-in for the wrapper: a live process with a job's arguments, in a work folder
        fake = os.path.join(d, "heavy-lock.sh")
        open(fake, "w").write("#!/bin/sh\nsleep 60\n")
        holder = subprocess.Popen(["/bin/sh", fake, "--all", "sh", "-c", "echo \"started $(date +%T)\"; make preflight PREFLIGHT_BASE=origin/main API_KEY=abc123"], cwd=os.path.join(work, "sub"))
        me = str(holder.pid)
        time.sleep(0.3)
        locks = [os.path.join(d, "lock" + s) for s in ("", ".2", ".3", ".4")]
        for l, pid in zip(locks, (me, me, me, gone)):
            os.makedirs(l)
            open(os.path.join(l, "pid"), "w").write(pid)
            open(os.path.join(l, "what"), "w").write("sh -c echo \"started $(date +%T)\"; make preflight PREFLIGHT_BASE=origin/main")
        q = os.path.join(d, "lock.queue")
        for name, n in (("1797900000." + gone, "1"), ("2." + gone, "3"), ("junk", "1")):
            os.makedirs(os.path.join(q, name))
            open(os.path.join(q, name, "n"), "w").write(n)
        # Three jobs that wait: an older priority ticket, a new one with its owner, and a timed train
        more = []
        for args in (["make", "old"], ["make", "new"], ["sh", "/x/train-g.sh"]):
            more.append(subprocess.Popen(["/bin/sh", fake] + args, cwd=os.path.join(work, "sub")))
        time.sleep(0.3)
        pids = [str(p.pid) for p in more]
        q2 = os.path.join(d, "live.queue")
        host, own = "local_6d69abcd-0000-4000-8000-000000000001", "11111111-2222-4333-8444-555555555555"
        for name, files in (("1797900000." + pids[2], {"n": "3", "host": "", "who": own, "cwd": work, "what": "sh /x/train-g.sh"}),
                            ("2.1797900100." + pids[1], {"n": "2", "host": host, "who": own, "cwd": os.path.join(d, "main"), "what": "make new"}),
                            ("2." + pids[0], {"n": "1"})):
            os.makedirs(os.path.join(q2, name))
            for f, v in files.items():
                open(os.path.join(q2, name, f), "w").write(v)
        os.makedirs(os.path.join(d, "trains"))
        open(os.path.join(d, "trains", "train-g.prs"), "w").write("1101 1102\n")
        os.makedirs(os.path.join(d, "dev.lock"))
        rec = os.path.join(d, "records")
        os.makedirs(rec)
        json.dump({"verdict": "FAIL", "heads": {"1": "a", "2": "b"}}, open(os.path.join(rec, "a.json"), "w"))
        json.dump({"verdict": "pass", "heads": {"3": "c"}}, open(os.path.join(rec, "b.json"), "w"))
        os.utime(os.path.join(rec, "a.json"), (time.time() - 100, time.time() - 100))
        today = time.strftime("%Y-%m-%dT%H:%MZ", time.gmtime())
        open(os.path.join(rec, "failures.tsv"), "w").write("check-a\t%s\tt\tmacOS\tx\ncheck-a\t%s\tt\tLinux\tx\ncheck-a\t%s\tu\tLinux\tx\ncheck-b\t%s\tt\tLinux\tx\ncheck-old\t2020-01-01T00:00Z\tt\tLinux\tx\n" % (today, today, today, today))
        conf = {"cache": os.path.join(d, "cache.json"), "sessions": {"dir": os.path.join(d, "no-sessions")}, "unnamed": [os.path.join(d, "main")],
                "slots": {"locks": locks, "queue": q, "wrapper": r"heavy-lock\.sh"}, "trains": {"match": r"merge-train\.py|train-[\w-]+\.sh", "scripts": [os.path.join(d, "trains")]},
                "locks": [{"name": "Handheld", "path": os.path.join(d, "dev.lock")}, {"name": "Free one", "path": os.path.join(d, "none.lock")}],
                "gauges": {"disk": d}, "gates": {"records": rec, "failures": os.path.join(rec, "failures.tsv")}}
        out = report(conf)
        other = dict(conf, slots=dict(conf["slots"], wrapper=r"no-such-wrapper"))
        strangers = report(other)["lanes"][0]["running"]
        line = report(dict(conf, slots=dict(conf["slots"], queue=q2)))["lanes"]
        # The same queue with the older ticket gone, and a session that is not one
        shutil.rmtree(os.path.join(q2, "2." + pids[0]))
        open(os.path.join(q2, "2.1797900100." + pids[1], "host"), "w").write("not a session; $(x)")
        for f, v in (("host", ""), ("who", own), ("cwd", work)):
            open(os.path.join(locks[0], f), "w").write(v)
        later = report(dict(conf, slots=dict(conf["slots"], queue=q2)))["lanes"]
        shutil.rmtree(os.path.join(q2, "2.1797900100." + pids[1]))
        alone = report(dict(conf, slots=dict(conf["slots"], queue=q2)))["lanes"]
        # Tickets of the queue that knows classes: a release build, work that goes first, and one whose kind was refused
        q3 = os.path.join(d, "class.queue")
        for name, files in (("1797900000." + pids[2], {"what": "sh /x/train-g.sh", "kind": "", "pr": "", "item": "", "class": "", "kind_refused": "train"}),
                            ("1797900200." + pids[1], {"what": "make new", "kind": "preflight", "pr": "1101", "item": "412", "class": "3"}),
                            ("1.1797900300." + pids[0], {"what": "make old", "kind": "release", "pr": "", "item": "", "class": "1"})):
            os.makedirs(os.path.join(q3, name))
            for f, v in dict(files, n="1", who=own, cwd=work).items():
                open(os.path.join(q3, name, f), "w").write(v + "\n")
        for f, v in (("kind", "checks"), ("item", "7"), ("class", "5")):
            open(os.path.join(locks[0], f), "w").write(v + "\n")
        told = report(dict(conf, slots=dict(conf["slots"], queue=q3)))["lanes"]
        for name, files in (("1797900200." + pids[1], {"kind": "rocket", "pr": "-4", "item": "12 $(x)", "class": "4", "kind_refused": "a\nb"}),
                            ("1.1797900300." + pids[0], {"kind": "", "pr": "0", "item": "1234567", "class": "first", "kind_refused": ""})):
            for f, v in files.items():
                open(os.path.join(q3, name, f), "w").write(v)
        wrong = report(dict(conf, slots=dict(conf["slots"], queue=q3)))["lanes"]
        # The queue's own order: a stand-in for its script, that says what a file tells it to
        helper, says = os.path.join(d, "order.py"), os.path.join(d, "order.txt")
        open(helper, "w").write("import sys, time\nassert sys.argv[1:] == ['--list', '--queue', %r]\nt = open(%r).read()\nif t == 'slow': time.sleep(30)\nif t == 'fail': print('x\\t1\\t\\t'); sys.exit(1)\nsys.stdout.write(t)\n" % (q3, says))
        a, b, c = "1.1797900300." + pids[0], "1797900200." + pids[1], "1797900000." + pids[2]
        asked = dict(conf, slots=dict(conf["slots"], queue=q3, order=helper))

        def ordered(text, conf=asked):
            open(says, "w").write(text)
            return report(conf)["lanes"]
        given = ordered("%s\t1\t3\t\n%s\t2\t\t\n%s\t3\t1\t2026-12-22T23:00:00-03:00\n" % (b, c, a))
        behind = ordered("%s\t1\t3\t2026-12-23T02:00:00Z\n%s\t2\t1\t\n" % (b, a))
        held = ordered("%s\t1\t\t2026-12-23T02:00:00Z\n%s\t2\t1\t\n%s\t3\t3\t\n" % (c, a, b))
        plain = report(dict(conf, slots=dict(conf["slots"], queue=q3)))["lanes"]
        global ORDER_TIMEOUT
        ORDER_TIMEOUT, limit = 1, ORDER_TIMEOUT
        broken = [ordered(t) for t in ("slow", "fail", "", b + "\t1\t3\n", b + "\tfirst\t3\t\n", b + "\t1\t3\tsoon\n")]
        ORDER_TIMEOUT = limit
        broken.append(ordered("", dict(conf, slots=dict(conf["slots"], queue=q3, order=os.path.join(d, "none.py")))))
        # Trains whose command is a script: one that writes its numbers out, one with a list, and that one running
        own_dir = os.path.join(d, "own")
        os.makedirs(own_dir)
        for name, text in (("train-s1.sh", "# python3 tools/merge-train.py --merge 7\npython3 tools/merge-train.py --merge \\\n  --small 18 --name train-113-s1 1134 1094\nrc=$?; exit 5\n"),
                           ("train-s2.sh", "sh %s/merge-train.py --merge --small \"$N\" $PRS 9\n" % own_dir), ("train-s2.list", "# 12 of 13\n1304 2c04898a holds 1241\n1293 5ecbced2\n"),
                           ("merge-train.py", "sleep 60\n"), ("train-s2-now.sh", "sh %s/merge-train.py --merge --small 2 1201 1202\nexit 0\n" % own_dir), ("train-s2-now.list", "1304\n")):
            open(os.path.join(own_dir, name), "w").write(text)
        locked = os.path.join(own_dir, "train-s3.sh")
        logs = []
        for mode in (None, 0):
            if mode is not None:
                open(locked, "w").close()
                os.chmod(locked, mode)
            with contextlib.redirect_stderr(io.StringIO()) as err:
                train_of("sh " + locked, conf["trains"])
            logs.append(err.getvalue().count("train s3 are not known"))
        # Root reads a file of any mode, so the case is only for others
        silent, said_once = logs if os.geteuid() else (0, 1)
        wrap = os.path.join(own_dir, "heavy-lock.sh")
        open(wrap, "w").write("#!/bin/sh\n\"$@\"\nexit 0\n")
        train = subprocess.Popen(["/bin/sh", wrap, "sh", os.path.join(own_dir, "train-s2-now.sh")], start_new_session=True)
        time.sleep(0.5)
        slot = os.path.join(d, "train.lock")
        os.makedirs(slot)
        open(os.path.join(slot, "pid"), "w").write(str(train.pid))
        runs = report(dict(conf, slots=dict(conf["slots"], locks=[slot])))["lanes"]
        os.killpg(train.pid, signal.SIGKILL)
        train.wait()
        tool = read(os.path.join(os.path.dirname(os.path.abspath(__file__)), "merge-train.py"))
        valued = {m.group(1) for m in re.finditer(r'add_argument\("(--[\w-]+)"((?:[^()]|\([^()]*\))*)\)', tool) if "store_true" not in m.group(2)} if tool else None
        for p in [holder] + more:
            p.kill()
            p.wait()
        build, rails, dev, free = out["lanes"]
        ok = [
            ("only the live pid's slots are reported, as one job", len(build["running"]) == 1 and build["running"][0]["slots"] == 3),
            ("the lane counts every slot folder", build["slots"] == 4 and build["free"] == 1),
            ("a job is named from its process's arguments, with only the safe words", build["running"][0]["what"] == "make preflight PREFLIGHT_BASE=origin/main"),
            ("and after the checkout it runs in", build["running"][0]["who"] == "my-fix"),
            ("a ticket of a job that ended is left out", build["waiting"] == []),
            ("the trains lane is there, empty", rails["kind"] == "train" and rails["running"] == [] and rails["waiting"] == []),
            ("a lock folder that exists is in use, one that does not is free", dev["free"] == 0 and len(dev["running"]) == 1 and free["free"] == 1 and free["running"] == []),
            ("the gates are oldest first, with their verdicts", [g["ok"] for g in out["gates"]] == [False, True] and [g["prs"] for g in out["gates"]] == [2, 1]),
            ("the failure register counts the last days only, and a check that failed on both systems of one gate once", out["flaky"] == [{"check": "check-a", "n": 2}, {"check": "check-b", "n": 1}]),
            ("free disk is a number", isinstance(out["gauges"]["disk_free_gb"], int)),
            ("a job is named after its checkout, from any folder in it", job_name(os.path.join(work, "sub"), set()) == "my-fix"),
            ("a job in an unnamed folder has no name", job_name(os.path.join(d, "main"), {os.path.join(d, "main")}) == ""),
            ("the wrapper and its options are cut", short_command("/bin/sh /x/y/heavy-lock.sh --all --say sh -c 'echo \"started 10:00\"; make check-board'", r"heavy-lock\.sh") == "make check-board"),
            ("a train's pull requests come from its command", train_of("python3 tools/merge-train.py --merge 1009 1005", conf["trains"]) == {"name": "", "prs": [1009, 1005]}),
            ("not from an option's number", train_of("python3 -u tools/merge-train.py --merge --small 8 $(cat \"$1/train-g.prs\") sh /x/release-112/y", conf["trains"]) == {"name": "g", "prs": [1101, 1102]}),
            ("or from its own list", train_of("sh /x/train-g.sh", conf["trains"]) == {"name": "g", "prs": [1101, 1102]}),
            ("or from its name", train_of("bash /x/train-1009-1005-run.sh", conf["trains"]) == {"name": "1009-1005", "prs": [1009, 1005]}),
            ("and none when nothing says", train_of("sh /x/train-e.sh", conf["trains"]) == {"name": "e", "prs": []}),
            ("a train's numbers come after its options too", train_of("python3 tools/merge-train.py --merge --no-bisect --small 14 --name train-113-x 1220 995", conf["trains"])["prs"] == [1220, 995]),
            ("or from its script, where it writes them out", train_of("bash %s/own/train-s1.sh" % d, conf["trains"]) == {"name": "s1", "prs": [1134, 1094]}),
            ("or, where it does not, from the list beside it: the number at the head of each line", train_of("bash %s/own/train-s2.sh" % d, conf["trains"]) == {"name": "s2", "prs": [1304, 1293]}),
            ("a train that runs says what its merge-train.py got, not what its list says now", runs[1]["running"][0]["prs"] == [1201, 1202]),
            ("every option of merge-train.py that takes a value is known here", valued is None or valued == set(TRAIN_VALUED)),
            ("a train's file that may not be read is said in the log, once, and one that is not there is not", (silent, said_once) == (0, 1)),
            ("a train that waits is one, or the parts --small cuts", [gates_in(t.split(), 13) for t in ("merge-train.py --merge 1", "merge-train.py --merge --small 14 1", "merge-train.py --merge --small $N 1", "merge-train.py 1", "")] == [4, 1, 1, 1, 1]),
            ("a job that is no train is none", train_of("make preflight", conf["trains"]) is None),
        ]
        wait = line[0]["waiting"]
        ok += [
            ("the queue is in its own order: the priority lane, then by time, each with its place", [(w["what"], w["lane"], w["place"]) for w in wait] == [("make old", "first", 1), ("make new", "first", 2), ("merge train g", "", 3)]),
            ("a job's session is its host's, else its own", [w["session"] for w in wait] == ["", host, own]),
            ("its folder comes from its ticket, with no name for an unnamed one, else from the system", [w["folder"] for w in wait] == ["my-fix", "", "my-fix"]),
            ("a train that waits says what holds it: the head of the queue", line[1]["waiting"][0]["held_by"] == {"what": "make old", "folder": "my-fix", "session": "", "since": wait[0]["since"], "slots": 1}),
            ("and carries its own session, lane and place", [line[1]["waiting"][0][k] for k in ("session", "folder", "lane", "place", "slots")] == [own, "my-fix", "", 3, 3]),
            ("a text that is no session is not sent, and the next file is read", later[0]["waiting"][0]["session"] == own),
            ("a job that runs has its slot's session and folder, and no place", later[0]["running"][0]["session"] == own and later[0]["running"][0]["folder"] == "my-fix" and "place" not in later[0]["running"][0]),
            ("a slot with no such files has no session", build["running"][0]["session"] == "" and build["running"][0]["folder"] == "my-fix"),
            ("a train at the head of the queue is held by no ticket", "held_by" not in alone[1]["waiting"][0] and alone[1]["waiting"][0]["place"] == 1),
            ("no path is in a job's new fields", "/Users/" not in json.dumps(line) and d not in json.dumps(line)),
        ]
        said = lambda r: {k: r[k] for k in ("kind", "pr", "item", "class", "kind_refused") if k in r}
        ok += [
            ("a job says what it declared: its kind, pull request, item and class, from its ticket", [(w["what"], said(w)) for w in told[0]["waiting"]] == [("make old", {"kind": "release", "class": 1}), ("merge train g", {"kind_refused": "train"}), ("make new", {"kind": "preflight", "pr": 1101, "item": 412, "class": 3})]),
            ("only a ticket of the lane 2. is in the priority lane", [w["lane"] for w in told[0]["waiting"]] == ["", "", ""]),
            ("a train's own row says it too", said(told[1]["waiting"][0]) == {"kind_refused": "train"}),
            ("a job that runs says it from its slot", said(told[0]["running"][0]) == {"kind": "checks", "item": 7, "class": 5}),
            ("a value the Board does not know is dropped, and so is an empty one", said(wrong[0]["waiting"][0]) == {} and said(wrong[0]["waiting"][2]) == {}),
            ("a ticket with none of the files says none of it but the class of its old lane", [said(w) for w in line[0]["waiting"] + build["running"]] == [{"class": 2}, {"class": 2}, {}, {}]),
            ("the lane 1. of an old ticket is class 1, and a ticket's time is no class", class_of("/q/1.1797900300.7", {}) == {"class": 1} and class_of("/q/1.7", {}) == {"class": 1} and class_of("/q/1797900300.7", {}) == {} and class_of("/q/3.1797900300.7", {}) == {}),
            ("with the queue's own order, a job has the place it gives", [(w["what"], w["place"]) for w in given[0]["waiting"]] == [("make new", 1), ("merge train g", 2), ("make old", 3)]),
            ("and the end of its hold, in UTC", [w.get("held_until") for w in given[0]["waiting"]] == [None, None, "2026-12-23T02:00:00Z"]),
            ("a ticket that the order does not know yet is behind the ones it knows", [(w["what"], w["place"]) for w in behind[0]["waiting"]] == [("make new", 1), ("make old", 2), ("merge train g", 3)]),
            ("what holds a train is the first job that may start, not one on hold", behind[1]["waiting"][0]["held_by"]["what"] == "make old"),
            ("a train on hold says its hold, and nothing else holds it", held[1]["waiting"][0].get("held_until") == "2026-12-23T02:00:00Z" and "held_by" not in held[1]["waiting"][0]),
            ("an order that is late, failed, empty, not whole or not there leaves the places of the names", all(o == plain for o in broken) and [w["place"] for w in plain[0]["waiting"]] == [1, 2, 3]),
        ]
        # One report at a time, and a kick only 10 seconds after the last one
        first = turn(conf, False, 1000)
        ok.append(("while a report is sent, no other is, of either kind", first is not None and turn(conf, False, 1100) is None and turn(conf, True, 1100) is None))
        first.close()
        soon, later = turn(conf, True, 1000 + KICK_EVERY - 1), turn(conf, True, 1000 + KICK_EVERY)
        ok.append(("a kick does nothing for 10 seconds after a report began, then sends", soon is None and later is not None))
        later.close()
        minute, back = turn(conf, False, 1012), None
        if minute:
            minute.close()
            back = turn(conf, True, 500)
        ok.append(("each minute's own report does not wait for a kick, and a clock set back holds nothing up", minute is not None and back is not None))
        if back:
            back.close()
        ok.append(("the lock file is beside the cache", os.path.exists(os.path.join(d, "cache.lock"))))
        kept, alarms = os.path.join(d, "alarms.json"), [{"key": "held", "level": "bad", "on": True, "since": 1, "taken_client": None}]
        tsv = os.path.join(d, "queue-first.tsv")
        ok.append(("reading the queues writes no alarms and no work that goes first", not os.path.exists(kept) and not os.path.exists(tsv)))
        keep_answer(conf, {"ok": True})
        ok.append(("nor does an answer with none", not os.path.exists(kept) and not os.path.exists(tsv)))
        keep_answer(conf, {"ok": True, "alarms": []})
        keep_answer(conf, {"ok": True, "alarms": alarms})
        ok.append(("an answer with alarms only writes no work that goes first", not os.path.exists(tsv)))
        keep_answer(conf, {"ok": True, "queue": {"first": [{"pr": 1089, "item": None, "why": "contributor"}, {"pr": None, "item": 398, "why": "urgent"}, {"pr": 1101, "item": 412, "why": "release"},
                                                            {"pr": None, "item": None, "why": "urgent"}, {"pr": "1\t2", "item": 3, "why": "urgent"}, {"pr": True, "item": 3, "why": "urgent"}, {"pr": 5, "item": 6, "why": "x\ny"}, "no"]}})
        ok.append(("the work that goes first is a line each, a tab between, empty for none, and only what is well formed", open(tsv).read() == "1089\t\tcontributor\n\t398\turgent\n1101\t412\trelease\n"))
        keep_answer(conf, {"ok": True, "queue": {"first": "no"}})
        ok.append(("a list that is none leaves the file", open(tsv).read().count("\n") == 3))
        keep_answer(conf, {"ok": True, "queue": {"first": []}})
        ok.append(("and an empty list empties it", open(tsv).read() == ""))
        ok.append(("the answer's alarms are kept beside the cache, whole, with nothing left aside", json.load(open(kept)) == alarms and not [f for f in os.listdir(d) if f.startswith(".aside-")]))
        waiting, answered = os.path.join(d, "decisions.json"), [{"id": 12, "session": "local_1", "client": "a tool", "answered": "2026-12-23T04:10:00.000Z"}]
        ok.append(("an answer with no decisions writes none", not os.path.exists(waiting)))
        keep_answer(conf, {"ok": True, "decisions": answered})
        ok.append(("the answers that wait for a session are kept, and leave the alarms as they were", json.load(open(waiting)) == answered and json.load(open(kept)) == alarms))
        keep_answer(conf, {"ok": True, "decisions": []})
        ok.append(("and none empties the list", json.load(open(waiting)) == []))
        if sys.platform == "darwin":
            ok.append(("this process's folder is read from the system", os.path.realpath(cwd_of(os.getpid()) or "") == os.path.realpath(os.getcwd())))
            ok.append(("a process that is gone has no folder", cwd_of(gone) is None))
        plist, _, body = agent("x")
        ok.append(("the agent has its own name, and its file can be written", body["Label"] == "com.zyperos.board-report" and plist.endswith("/com.zyperos.board-report.plist") and plistlib.loads(plistlib.dumps(body)) == body))
        ok.append(("a stop that failed is said, one that was not needed is not a failure", stopped(0, "") == (True, "") and stopped(3, "Boot-out failed: 3: No such process")[0] and stopped(5, "Input/output error") == (False, "Input/output error")))
        ok.append(("the agent is not put in the background band", not {"ProcessType", "LowPriorityIO"} & set(agent("x")[2])))
        mine = argv_of(os.getpid())
        ok.append(("this process's arguments are read whole from the system", mine is not None and mine[-1] == "--self-test" and os.path.basename(mine[-2]) == "board-report.py"))
        ok.append(("a job is named from its arguments, past the wrapper", short_args(["/bin/sh", "/x/heavy-lock.sh", "--slots", "2", "--say", "sh", "-c", "echo \"started $(date +%T)\"; make preflight X='a b' check"], r"heavy-lock\.sh") == "make preflight"))
        ok.append(("an argument with a space is one word, so it is no target", short_args(["make", "release", "NOTE=my secret", "check"]) == "make release"))
        ok.append(("a process that is not the wrapper's has no name", short_args(["python3", "x.py"], r"heavy-lock\.sh") is None))
        for said, args, want in (
                ("a script given to a shell behind a runner is read as a script", ["nice", "sh", "-c", "curl https://h.example/secret-path"], "curl"),
                ("with the shell's other options too", ["bash", "-lc", "cd /x && TOKEN=abc make check-board"], "make check-board"),
                ("code given in an option has no name", ["python3", "-c", "import os; print('s3cret')"], "job"),
                ("nor has node's", ["node", "-e", "fetch('https://h.example/?key=abc')"], "job"),
                ("a module is the job, and its words are left out", ["python3", "-m", "tool", "--password", "hunter2"], "python -m tool"),
                ("an option not known here is not guessed at", ["node", "--opt", "value", "x.js"], "job"),
                ("nor is a runner's unknown option before a program", ["env", "--chdir", "hunter2", "make", "release"], "job"),
                ("a runner's known options are passed", ["taskpolicy", "-b", "nice", "-n", "19", "python3", "-u", "-B", "x.py"], "x.py"),
                ("text with a space in it is no program", ["env", "curl https://h.example/secret-path"], "job"),
                ("nor is a long key", ["Ab3dEf6hIj9kLmNoPq2sTuVw"], "job")):
            ok.append((said, short_args(args) == want))
        ok.append(("a live pid that is not the wrapper's is no job", strangers == []))
        for said, cmd, want in (
                ("a variable before the program is left out", "GITHUB_TOKEN=ghp_abc123 make release", "make release"),
                ("make keeps its targets and a listed setting", "make -j8 -k preflight PREFLIGHT_BASE=origin/main VERSION=1.1.2-rc.3", "make preflight PREFLIGHT_BASE=origin/main VERSION=1.1.2-rc.3"),
                ("but no other setting, and nothing after it", "make release API_KEY=abc123 check-board", "make release"),
                ("nor a listed one that looks like a key", "make release VERSION=Ab3dEf6hIj9kLmNoPq2sTuVw", "make release"),
                ("a value with a space in it ends make's words", "make X=my secret check", "make"),
                ("make's folder is its name only", "make -C /Users/me/work/plastron -j 8 release-r36s", "make -C plastron release-r36s"),
                ("an option and its value are left out", "tool --password hunter2 run", "tool"),
                ("so is a header, quoted or not", "curl -H Authorization: Bearer abcdef123456 https://example.com/x?token=abc123", "curl"),
                ("and an address with a password in it", "git fetch https://me:s3cret@example.com/r.git", "git fetch"),
                ("and an option with its value joined", "mysql -psecret -u root db", "mysql"),
                ("and what a container is given", "docker run --rm -e TOKEN=abc -v a:/b image", "docker run"),
                ("a script keeps its name, not its words or an option's number", "sh /Users/me/x/deploy.sh hunter2 --pin 1234 1009", "deploy.sh"),
                ("but the pull requests after --merge", "taskpolicy -b nice -n 19 python3 -u tools/merge-train.py --merge 12 13 --small 8", "merge-train.py 12 13"),
                ("a setup step is not the job", "cd /x && git fetch -q origin && make check-board", "make check-board"),
                ("a line that cannot be read gives no word of it", "weird 'unclosed \"quote", "weird")):
            ok.append((said, short_command(cmd) == want))
        # Sessions: a stand-in folder of state files, with another process as the one that runs them
        states, T = os.path.join(d, "states"), int(time.time())
        os.makedirs(states)
        iso = lambda ago: time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(T - ago))
        runs = subprocess.Popen(["/bin/sleep", "60"])
        time.sleep(0.2)
        base = {"v": 1, "host": host, "pid": runs.pid, "cwd": os.path.join(work, "sub"), "root": work, "branch": "my-fix", "title": "Mend the lamp", "model": "a-model", "state": "idle", "why": "turn_end",
                "since": iso(0), "seen": iso(0), "started": iso(7200), "turns": 3, "recap": "Done.", "ask": "", "answers": [], "blocked": False, "background": 1, "transcript": "/secret/place.jsonl", "_seen_s": T}

        def put(sid, **more):
            with open(os.path.join(states, sid + ".json"), "w") as h:
                json.dump(dict(base, session=sid, **more), h)
        put("idle-one-1")
        put("waits-one", state="waits", why="answer", ask="Push " + os.path.expanduser("~") + "/x?", answers=["Yes", "", 7, "No " * 30, "a", "b", "c"], blocked=True, since=iso(900), recap="The key is Ab3dEf6hIj9kLmNoPq2s. " + "word " * 200)
        put("works-one", state="working", why="turn", turns=True, host="not one; $(x)", cwd=os.path.join(d, "main"))
        put("gone-one1", state="working", why="turn", pid=int(gone), seen=iso(60))
        put("reused-one", state="waits", why="question", seen=iso(3600))
        put("ended-one", state="ended", why="something new", pid=int(gone), seen=iso(120))
        put("ended-old", state="ended", why="clear", pid=int(gone), seen=iso(86400 + 60))
        put("gone-old1", pid=int(gone), seen=iso(8 * 86400))
        put("ended-wk1", state="ended", why="clear", pid=int(gone), seen=iso(8 * 86400))
        put("odd-state", state="dreams")
        put("odd-time1", seen="yesterday")
        for f, v in (("broken-one.json", "{"), ("x.json", "{}"), (".idle-one-1.lock", "")):
            with open(os.path.join(states, f), "w") as h:
                h.write(v)
        where = {"dir": states, "apps": [{"match": "/no/such/", "name": "Other"}, {"match": "sleep$", "name": "Desk"}]}
        put("tells-key", refused=2, refused_what="Bash: password: hunter2 " + "word " * 50, title="Use sk-abc1 here", ask="Is password: hunter2 right?", answers=["Bearer abc.d", "No"], recap="It used aB3.dE-5f/Gh+7jK=9LmN0pQ on fix/lamp, 5f07115e.", state="idle")
        told = {s["session"]: s for s in report(dict(conf, sessions=where))["sessions"]}["tells-key"]
        ok.append(("a secret that a state file holds is left out of each of its texts", (told["title"], told["ask"], told["answers"], told["recap"]) == ("Use \u2026 here", "Is password: \u2026 right?", ["Bearer \u2026", "No"], "It used \u2026 on fix/lamp, 5f07115e.")))
        ok.append(("the steps that were refused are sent, with the last one cleaned and cut", told["refused"] == 2 and told["refused_what"].startswith("Bash: password: \u2026 word") and len(told["refused_what"]) <= 120))
        os.unlink(os.path.join(states, "tells-key.json"))
        ok += [("left out of a text: " + repr(v), redact(v) == want and redact(want) == want) for v, want in REDACTED]
        beside = os.path.join(os.path.dirname(os.path.abspath(__file__)), "session-state.py")
        part = lambda f: re.search(r"(?ms)^# ---- what is left out.*?^# ---- end of what is left out$", open(f, encoding="utf-8").read()).group(0)
        slow = 0
        # Past the limit, where the text is cut, and just under it, where all of it is read
        for v in ("Password" + "_" * 5000, "Password" + "_" * 3900, "password-" * 430, "key_" * 990, "Password" + "*_" * 1900, "authorization_*" * 260, "key: \"" + "\\" * 3900, "https://a:" * 390, "eyJ-" * 990, "a: " * 1300, "key:" + " " * 3900):
            at = time.monotonic()
            redact(v)
            slow = max(slow, time.monotonic() - at)
        print("the slowest hostile text took %.3f s" % slow)
        ok += [("a hostile text takes no time", slow < 0.5),
               ("a text past its limit is cut, never passed on", "hunter" not in redact("a " * 3000 + "hunter") and redact("x" * 5000) == "")]
        # The shared lines came from another script: none of their names may be one of this script's own
        names = lambda code: {n.id for x in ast.parse(code).body if isinstance(x, ast.Assign) for t in x.targets for n in ast.walk(t) if isinstance(n, ast.Name)} | {x.name for x in ast.parse(code).body if isinstance(x, (ast.FunctionDef, ast.ClassDef))}
        shared, whole_file = part(__file__), open(__file__, encoding="utf-8").read()
        ok.append(("what is left out has no name that the rest of the script uses", "redact" in names(shared) and "LABEL" in names(whole_file.replace(shared, "")) and not names(shared) & names(whole_file.replace(shared, ""))))
        if os.path.exists(beside):
            ok.append(("the hook leaves out the same", part(beside) == part(__file__)))
        sent = report(dict(conf, sessions=where))["sessions"]
        got = {s["session"]: s for s in sent}
        ok += [("with no folder of state files a report has no sessions", "sessions" not in out),
               ("those that wait are first, then the newest, and old, broken and unknown ones are left out", sent[0]["session"] == "waits-one" and [s["session"] for s in sent[3:]] == ["gone-one1", "ended-one", "reused-one"] and set(got) == {"waits-one", "idle-one-1", "works-one", "gone-one1", "ended-one", "reused-one"}),
               ("a session is sent with only what the Board shows", got["idle-one-1"] == {"session": "idle-one-1", "host": host, "folder": "my-fix", "branch": "my-fix", "title": "Mend the lamp", "model": "a-model", "app": "Desk", "state": "idle", "why": "turn_end",
                "since": iso(0), "seen": iso(0), "started": iso(7200), "turns": 3, "recap": "Done.", "ask": "", "answers": [], "blocked": False, "background": 1, "refused": 0, "refused_what": ""}),
               ("nothing of the machine is in it: no path, no process, no key", not any(x in json.dumps(sent) for x in (d, "/secret", "transcript", "_seen_s", '"pid"', os.path.expanduser("~"), "Ab3dEf6hIj9kLmNoPq2s"))),
               ("its question says ~, its answers are 4 of 40 at most, its last text 400", got["waits-one"]["ask"] == "Push ~/x?" and got["waits-one"]["answers"] == ["Yes", "No " * 12 + "No\u2026", "a", "b"] and 390 < len(got["waits-one"]["recap"]) <= 400 and got["waits-one"]["recap"].endswith("\u2026")),
               ("a value of the wrong kind is as if it was not there, and an unnamed folder has no name", (got["works-one"]["turns"], got["works-one"]["host"], got["works-one"]["folder"]) == (0, "", "")),
               ("one whose process is gone, or is another now, says so and what it did", [(got[k]["state"], got[k]["why"], got[k]["app"]) for k in ("gone-one1", "reused-one")] == [("gone", "working", ""), ("gone", "waits", "")]),
               ("an end the Board does not know is another end", (got["ended-one"]["state"], got["ended-one"]["why"]) == ("ended", "other"))]
        # The coordinator's duty: told while its beat is young, else not at all
        duty = os.path.join(d, "duty.json")
        def told(text, **more):
            with open(duty, "w") as h:
                h.write(text if isinstance(text, str) else json.dumps(text))
            return report(dict(conf, coordinator=dict({"duty": duty}, **more)), T).get("coordinator")
        has = {"holder": host, "session": own, "beat": str(int(T) - 200)}
        ok += [("a coordinator with a young beat is told, with its two ids and the time", told(has) == {"session": own, "host": host, "beat": iso(200)}),
               ("a beat that is a number is the same", told(dict(has, beat=int(T) - 200)) == told(has)),
               ("one that is older than fresh_s, or not yet, is not", [told(dict(has, beat=str(int(T) - 301))), told(has, fresh_s=100), told(dict(has, beat=str(int(T) + 90)))] == [None] * 3 and told(dict(has, beat=str(int(T) - 301)), fresh_s=400) is not None),
               ("a broken file, or one with no session, is not", [told(x) for x in ("", "{", "[]", "7", {"holder": host, "beat": has["beat"]}, dict(has, session="a b"), dict(has, session=None), dict(has, beat="soon"), dict(has, beat=None))] == [None] * 9),
               ("an app's id that is not one is left out", told(dict(has, holder="$(x)"))["host"] == ""),
               ("with no file, or no such part in the config, the report has no such field", "coordinator" not in report(dict(conf, coordinator={"duty": os.path.join(d, "none.json")}), T) and "coordinator" not in report(dict(conf, coordinator={}), T) and "coordinator" not in out)]
        for i in range(70):
            put("many-%05d" % i)
        most = report(dict(conf, sessions=where))["sessions"]
        ok.append(("60 are sent at most, one that waits first", len(most) == 60 and most[0]["session"] == "waits-one"))
        drop_old_sessions(where, T)
        left = set(os.listdir(states))
        ok.append(("a week after its end a session's file is deleted, and no other file", not {"gone-old1.json", "ended-wk1.json"} & left and {"ended-old.json", "gone-one1.json", "broken-one.json", "x.json", ".idle-one-1.lock", "odd-state.json", "idle-one-1.json"} <= left))
        runs.kill()
        runs.wait()
        # Handhelds: stand-ins for ifconfig and ssh, and the lines of tools/device-use
        stand, uses = os.path.join(d, "stand-ins"), os.path.join(d, "devices")
        os.makedirs(stand)
        os.makedirs(uses)
        cable = lambda *a: "".join("en%d: flags\n\tinet %s netmask 0xfffffffc broadcast x\n" % (i, x) if not sys.platform.startswith("linux") else "%d: en%d    inet %s/30 scope global\n" % (i, i, x) for i, x in enumerate(a))
        for prog in ("ifconfig", "ip"):
            with open(os.path.join(stand, prog), "w") as h:
                h.write("#!/bin/sh\ncat %s\n" % shlex.quote(os.path.join(stand, "said")))
        with open(os.path.join(stand, "ssh"), "w") as h:
            h.write("#!/bin/sh\necho \"$ZYPEROS_ROLE $*\" >> %s\ncase \"$*\" in *10.42.8.5*) echo px2 ;; *10.42.9.1*) echo r36s ;; *) exit 255 ;; esac\n" % shlex.quote(os.path.join(stand, "calls")))
        for prog in ("ifconfig", "ip", "ssh"):
            os.chmod(os.path.join(stand, prog), 0o755)
        said = lambda t: open(os.path.join(stand, "said"), "w").write(t)
        calls = lambda: read(os.path.join(stand, "calls")).splitlines()
        tsv = os.path.join(uses, "use.tsv")
        dev = {"use": tsv, "key": "/keys/one", "names": {"px2": "GKD Pixel 2", "r36s": "R36S", "brick": "TrimUI Brick"}}
        where, os.environ["PATH"] = os.environ["PATH"], stand + os.pathsep + os.environ["PATH"]
        try:
            def used(*rows):
                with open(tsv, "w") as h:
                    h.write("".join("%d\t%s\t%s\t%s\t%s\n" % (T - ago, a, s, o, f) for ago, a, s, o, f in rows))
            used((90000, "10.42.8.5", "old-session", "", "x"), (7200, "10.42.8.5", "one-session", "local_1", "my-fix"), (500, "10.42.8.5", "one-session", "local_1", "my-fix"), (60, "10.42.8.5", "one-again", "local_1", "my-fix"),
                 (30, "10.42.8.5", "two-session", "", "a/b; $(x)"), (7200, "10.42.9.1", "", "", "home"), (5, "10.42.77.1", "s", "h", "no cable"))
            with open(tsv, "a") as h:
                h.write("junk\nnot a time\ta\tb\tc\td\n%d\t10.42.8.5\tfuture\t\tx\n" % (T + 9000))
            said(cable("10.42.8.6", "10.42.9.2", "10.42.9.9", "192.168.1.2") + "\tinet 10.42.3.2 netmask 0xffffff00\n")
            first = collect_devices(dev, T)
            second = collect_devices(dev, T + 30)
            third = collect_devices(dev, T + 60)
            again = collect_devices(dev, T + 120)
            n = len(calls())
            by = {l["name"]: l for l in third}
            px = by["GKD Pixel 2"]
            ok += [("a handheld whose name is not read yet is one on a cable", [(l["name"], l["connected"]) for l in first] == [("GKD Pixel 2", True), ("R36S", False), ("TrimUI Brick", False), ("Handheld", True)]),
                   ("one name is asked a minute, once for each handheld, and never again while it is there", len(calls()) == 2 and n == 2 and [l["connected"] for l in second] == [True, False, False, True] and [l["connected"] for l in third] == [True, True, False] == [l["connected"] for l in again]),
                   ("the call says it is the reporter's own", all(c.startswith("reporter ") and "BatchMode=yes" in c and "/keys/one" in c for c in calls())),
                   ("who used it in the last 10 minutes: each session with how often and when, the last first", px["uses"] == [{"n": 1, "session": "two-session", "host": "", "folder": "ab x", "first": iso(30), "last": iso(30)}, {"n": 2, "session": "one-again", "host": "local_1", "folder": "my-fix", "first": iso(500), "last": iso(60)}] and px["free"] == 0),
                   ("its last use is of the last day, with no use now it is free", px["last_use"] == {"session": "two-session", "host": "", "folder": "ab x", "at": iso(30)} and by["R36S"]["uses"] == [] and by["R36S"]["free"] == 1 and by["R36S"]["last_use"] == {"session": "", "host": "", "folder": "home", "at": iso(7200)}),
                   ("a name with no handheld is not connected, and not free", by["TrimUI Brick"]["connected"] is False and by["TrimUI Brick"]["free"] == 0 and by["TrimUI Brick"]["last_use"] is None),
                   ("no address leaves the machine", "10.42" not in json.dumps(first + third))]
            # A session's first call is its first in the 10 minutes, not one from before; others between its calls change nothing of it
            used((900, "10.42.8.5", "one-session", "", "a"), (400, "10.42.8.5", "one-session", "", "a"), (300, "10.42.8.5", "two-session", "", "b"), (200, "10.42.8.5", "one-session", "", "a"), (100, "10.42.8.5", "two-session", "", "b"))
            both = {u["session"]: (u["first"], u["last"], u["n"]) for u in collect_devices(dev, T + 120)[0]["uses"]}
            ok.append(("each session's first and last call in the 10 minutes are its own", both == {"one-session": (iso(400), iso(200), 2), "two-session": (iso(300), iso(100), 2)}))
            used((30, "10.42.8.5", "two-session", "", "a/b; $(x)"))
            # The first handheld starts again with another address, that does not answer at first
            said(cable("10.42.50.2", "10.42.9.2"))
            moved = collect_devices(dev, T + 180)
            early = collect_devices(dev, T + 300)
            n2 = len(calls())
            late = collect_devices(dev, T + 180 + HOST_AGAIN)
            said(cable("10.42.8.6", "10.42.9.2"))
            back = collect_devices(dev, T + 600)
            ok += [("a handheld that went away keeps its last use, and the new address is asked", moved[0]["connected"] is False and moved[0]["last_use"]["at"] == iso(30) and moved[-1]["name"] == "Handheld" and n2 == 3),
                   ("a call that failed is made again after 5 minutes, not before", early[-1]["name"] == "Handheld" and len(calls()) == 5 and late[-1]["name"] == "Handheld"),
                   ("an address that came back is asked again", back[0]["connected"] is True and calls()[-1].count("10.42.8.5") == 1)]
            said("")
            ok.append(("with no answer about the cables nothing is said of the handhelds", collect_devices(dev, T + 700) == []))
            said(cable("10.42.8.6"))
            one = report(dict(conf, devices=dev, locks=[{"name": "GKD Pixel 2", "path": os.path.join(d, "dev.lock")}, {"name": "Other", "path": os.path.join(d, "none.lock")}]), T + 760)["lanes"]
            ok.append(("a handheld with a lock is one lane, with its holder", [l["name"] for l in one if l["kind"] == "device"] == ["GKD Pixel 2", "R36S", "TrimUI Brick", "Other"] and [len(l["running"]) for l in one if l["name"] == "GKD Pixel 2"] == [1]))
            holder = lambda: [l["running"][0].get("session") for l in report(dict(conf, devices=dev, locks=[{"name": "GKD Pixel 2", "path": os.path.join(d, "dev.lock")}]), T + 770)["lanes"] if l["name"] == "GKD Pixel 2"]
            none = holder()
            open(os.path.join(d, "dev.lock", "session"), "w").write("two-session\n")
            said = holder()
            open(os.path.join(d, "dev.lock", "session"), "w").write("not a session; $(x)")
            ok.append(("a lock says its holder's session when it wrote it in \"session\", and nothing for words that are not an id", (none, said, holder()) == ([None], ["two-session"], [None])))
            os.remove(os.path.join(d, "dev.lock", "session"))
            # Its lines are kept under their limit, and a line that comes meanwhile stays
            with open(tsv, "w") as h:
                h.writelines("%d\n" % i for i in range(USE_LINES + 1))
            trim_uses(dev)
            kept = read(tsv).splitlines()
            ok.append(("the lines are cut to the newest", len(kept) == USE_KEPT and kept[-1] == str(USE_LINES)))
            trim_uses(dev)
            ok.append(("and not again under the limit", len(read(tsv).splitlines()) == USE_KEPT))
            mark = os.path.join(os.path.dirname(os.path.abspath(__file__)), "device-use")
            if os.path.exists(mark):
                into = os.path.join(d, "marks", "deep")
                env = dict({k: v for k, v in os.environ.items() if not k.startswith("CLAUDE_CODE")}, ZYPEROS_DEVICES_DIR=into, CLAUDE_CODE_SESSION_ID="s\t1", CLAUDE_CODE_HOST_SESSION_ID="local_\n2")
                go = lambda **e: subprocess.run(["/bin/sh", mark, "10.42.8.5"], cwd=work, env=dict(env, **e), capture_output=True)
                ran = [go(), go(), go(ZYPEROS_ROLE="reporter"), go(ZYPEROS_DEVICES_DIR="/dev/null/no"), go(HOME="", ZYPEROS_DEVICES_DIR=""), go(HOME=os.path.join(d, "a-home"), ZYPEROS_DEVICES_DIR="")]
                lines = [l.split("\t") for l in read(os.path.join(into, "use.tsv")).splitlines()]
                ok += [("device-use writes one line a call, its values on one line, and none for the reporter's own", len(lines) == 2 and lines[0][1:] == ["10.42.8.5", "s1", "local_2", "my-fix"] and abs(int(lines[0][0]) - time.time()) < 60),
                       ("it says nothing and ends well, whatever happens", all(r.returncode == 0 and not r.stdout and not r.stderr for r in ran)),
                       ("with no folder named it writes beside the reporter's cache", len(read(os.path.join(d, "a-home", "Library", "Caches", "ZyperOS", "devices", "use.tsv")).splitlines()) == 1)]
        finally:
            os.environ["PATH"] = where
        owners = {10: {"session": "one", "host": "h"}, 30: {"session": "two", "host": ""}}
        table = {1: (0, 0.0, 10, "/sbin/launchd"), 10: (1, 4.0, 1024, "/x/claude"), 11: (10, 90.6, 2048, "/bin/sh"), 12: (11, 200.0, 1024, "/usr/bin/cc"), 30: (11, 6.0, 512, "/x/claude"), 31: (30, 1.0, 512, "/bin/sh"),
                 40: (1, 50.0, 4096, "/Apps/My Editor.app/Contents/My Editor"), 41: (40, 10.0, 1024, "(My Editor)"), 50: (1, 4.9, 1, "small"), 60: (61, 7.0, 1, "loop"), 61: (60, 7.0, 1, "loop"), **{70 + i: (1, 5.0 + i / 10, 1, "p%d" % i) for i in range(9)}}
        use = collect_usage(table, owners)
        ok += [("the processor's use is by the nearest session above a process, else by program, 6 at most", use[:4] == [{"session": "one", "host": "h", "cpu": 295, "mem_mb": 4}, {"name": "My Editor", "cpu": 60, "mem_mb": 5}, {"name": "loop", "cpu": 14, "mem_mb": 0}, {"session": "two", "host": "", "cpu": 7, "mem_mb": 1}] and len(use) == 6 and "small" not in json.dumps(use)),
               ("a report says it, with the load and the cores", isinstance(out["usage"], list) and out["gauges"]["cores"] >= 1 and out["gauges"]["load1"] >= 0 and all("/" not in u.get("name", "") for u in out["usage"]))]
        # Work folders: a few are read each run, and the count waits until all were read
        repo = os.path.join(d, "repo")
        git = lambda *a, cwd=repo: subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *a], cwd=cwd, capture_output=True, text=True)
        os.makedirs(repo)
        if git("init", "-q").returncode == 0:
            open(os.path.join(repo, "f"), "w").write("1\n")
            git("add", "f")
            git("commit", "-q", "-m", "one")
            for n in ("a", "b", "c"):
                git("worktree", "add", "-q", "--detach", os.path.join(d, "wt-" + n))
            open(os.path.join(d, "wt-b", "f"), "w").write("2\n")
            cache, t0 = {}, time.time()
            none = collect_gauges({"repo": repo, "folders_budget": 0}, cache, t0)
            some = collect_gauges({"repo": repo, "folders_budget": 60}, cache, t0)
            open(os.path.join(d, "wt-c", "f"), "w").write("3\n")
            kept = collect_gauges({"repo": repo, "folders_budget": 60}, cache, t0 + 60)
            later = collect_gauges({"repo": repo, "folders_budget": 60}, cache, t0 + FOLDERS_EVERY + 1)
            git("worktree", "remove", "--force", os.path.join(d, "wt-a"))
            fewer = collect_gauges({"repo": repo, "folders_budget": 0}, cache, t0 + FOLDERS_EVERY + 2)
            before = json.dumps(cache, sort_keys=True)
            silent = collect_gauges({"repo": os.path.join(d, "trains"), "folders_budget": 60}, cache, t0 + FOLDERS_EVERY + 3)
            ok += [("when git gives no list, nothing is said of the folders, and what is known is kept", silent == {} and json.dumps(cache, sort_keys=True) == before),
                   ("with no time for them, the folders are counted but their changes are not said", none == {"folders": 3}),
                   ("once every folder was read, the changed ones are counted", some == {"folders": 3, "folders_changed": 1}),
                   ("a folder is not read again before its time", kept == {"folders": 3, "folders_changed": 1}),
                   ("and is read again after it", later == {"folders": 3, "folders_changed": 2}),
                   ("a folder that went away needs no new read of the others", fewer == {"folders": 2, "folders_changed": 2})]
            # The failure register with a history: main gets a fix by a merge, days after it was written
            hist, T = os.path.join(d, "hist"), int(time.time())
            os.makedirs(hist)
            def step(days, *a):
                when = "%d +0000" % (T - int(days * 86400))
                return subprocess.run(["git", "-C", hist, "-c", "user.name=t", "-c", "user.email=t@example.com", *a], capture_output=True, text=True,
                                      env=dict(os.environ, GIT_AUTHOR_DATE=when, GIT_COMMITTER_DATE=when))
            step(9, "init", "-q", "-b", "main")
            step(9, "commit", "-q", "--allow-empty", "-m", "one")
            for days, merged, text in ((6, 3, "check-a: its world written whole"),
                                       (6, 2, "Site: the pages again\n\nThe list was not copied over, so check-b failed\non main. The check-c row is new too."),
                                       (6, 2, "docs: the check-c row as the check says")):
                step(days, "checkout", "-q", "-b", "fix")
                step(days, "commit", "-q", "--allow-empty", "-m", text)
                step(days, "commit", "-q", "--allow-empty", "-m", "and another thing")
                step(merged, "checkout", "-q", "main")
                step(merged, "merge", "-q", "--no-ff", "-m", "Merge a fix", "fix")
                step(merged, "branch", "-q", "-D", "fix")
            reg = os.path.join(d, "fixed.tsv")
            with open(reg, "w") as h:
                for check, days in (("check-a", 5), ("check-a", 4), ("check-a", 1), ("check-b", 4), ("check-c", 4), ("check-c", 3.5), ("check-a-b", 4)):
                    h.write("%s\t%s\tt\tLinux\tx\n" % (check, time.strftime("%Y-%m-%dT%H:%MZ", time.gmtime(T - days * 86400))))
            count = lambda repo, cache: {f["check"]: f["n"] for f in collect_gates({"failures": reg, "repo": repo, "main": "main"}, T, cache)[1] or []}
            every, notes = {"check-a": 3, "check-b": 1, "check-c": 2, "check-a-b": 1}, {}
            ok += [("a failure from before its check's fix reached main is not counted, one after it is", count(hist, notes) == {"check-a": 1, "check-c": 2, "check-a-b": 1}),
                   ("when a fix reached main is kept, so it is asked of git once", len(notes.get("landed", {})) == 2 and count(hist, notes) == {"check-a": 1, "check-c": 2, "check-a-b": 1}),
                   ("with no repository every failure counts", count("", {}) == every),
                   ("when git does not answer, and never did, nothing is said of them, not every failure",
                    collect_gates({"failures": reg, "repo": os.path.join(d, "trains"), "main": "main"}, T, {})[1] is None)]
            # git too slow for one of its three questions, as on a busy Mac: the fixes as last known
            real, quiet = subprocess.run, []
            def slow(cmd, *a, **k):
                if quiet and quiet[0] in cmd:
                    raise subprocess.TimeoutExpired(cmd, 10)
                return real(cmd, *a, **k)
            with open(reg, "a") as h:
                h.write("check-new\t%s\tt\tLinux\tx\n" % time.strftime("%Y-%m-%dT%H:%MZ", time.gmtime(T - 3600)))
            subprocess.run, said = slow, []
            try:
                for q in ("--no-merges", "--first-parent", "rev-list"):
                    quiet[:] = [q]
                    fresh = collect_gates({"failures": reg, "repo": hist, "main": "main"}, T, {})[1]
                    said.append((fresh, count(hist, dict(notes, landed={}))))
            finally:
                subprocess.run = real
            ok += [("any of git's questions not answered: the fixes last known, a check that failed since left out, and nothing with none known",
                    said == [(None, {"check-a": 1, "check-c": 2, "check-a-b": 1})] * 3),
                   ("and all of them again as git answers", count(hist, notes) == {"check-a": 1, "check-c": 2, "check-a-b": 1, "check-new": 1})]
        # The trains' ends: three green trains on record, 10, 60 and 50 minutes a stage
        rec, tmp = os.path.join(d, "kept"), os.path.join(d, "tmp")
        os.makedirs(rec)
        os.makedirs(tmp)

        now = time.time()

        def gate(name, when, verdict, *took):
            whats = ("make preflight (macOS)", "make check (macOS): 472 checks", "check-linux in Ubuntu 24.04: make check", "devices in Ubuntu 24.04")
            with open(os.path.join(rec, name + ".json"), "w", encoding="utf-8") as h:
                json.dump({"name": name, "when": when, "verdict": verdict, "parts": [{"what": w, "ok": True, "s": t * 60} for w, t in zip(whats, took)]}, h)
        ends = lambda run, wait, at=now: with_ends(run, wait, {"records": rec, "temp": tmp}, at) or [r for r, _ in run + wait]
        rail = lambda **more: dict({"since": int(now * 1000), "prs": [1, 2]}, **more)
        ok.append(("with no green train on record no end is said", ends([(rail(), [])], [(rail(), [])]) == [rail(), rail()]))
        gate("old", "2026-12-01 10:00", "pass", 90, 90, 90, 9)
        gate("a", "2026-12-02 10:00", "pass", 9, 60, 46, 4)
        gate("b", "2026-12-03 10:00", "pass", 10, 70, 47, 3)
        gate("c", "2026-12-04 10:00", "pass", 11, 50, 48, 5)
        gate("red", "2026-12-05 10:00", "FAIL", 1, 1, 1, 1)
        usual = usual_stages(records_of(rec))
        minutes = lambda r: round(r["eta"] / 60000 - now / 60) if "eta" in r else None
        at = lambda began: (lambda e: (e[0] and round((e[0] - now) / 60), e[1]))(end_of(usual, [now - m * 60 for m in began], now))
        ok += [("a stage's usual length is the middle one of the last 3 green trains", usual == [600, 3600, 3000]),
               ("a train that begins ends after all of them", at([]) == (120, False) and at([0]) == (120, False)),
               ("and one at work after the rest of its stage and those after it", at([4]) == (116, False) and at([40, 30]) == (round((60 * 1 + 50) * 1 - 30), False)),
               ("a train that was slow so far stays half as slow", at([14.4, 0]) == (132, False)),
               ("a stage past its usual length is late, and the end is never in the past", at([15]) == (110, True) and at([71, 61]) == (50, True) and at([200, 190, 130])[0] is None),
               ("trains that wait start one after another", [minutes(r) for r in ends([], [(rail(), []), (rail(), "merge-train.py --merge --small 1".split())])] == [120, 360]),
               ("a hold moves the start", [minutes(r) for r in ends([], [(rail(held_until=datetime.datetime.fromtimestamp(now + 3600, datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")), [])])] == [180])]
        if born(tmp) is not None:
            # The folder of a train of now, on a system that says when a file was made
            run = os.path.join(tmp, "zyperos-train-x")
            os.makedirs(run)
            begun = time.time()
            for f in ("preflight.log", "make-check.log"):
                open(os.path.join(run, f), "w").close()
            ok += [("the running train's stage is the last log it began", stage_of(tmp, [], begun)[0] == "check" and len(stage_of(tmp, [], begun)[1]) == 2),
                   ("a folder from before the job started is another train's", stage_of(tmp, [], begun + 60) == ("", []))]
            gate("now", "2026-12-06 10:00", "FAIL", 1, 1)
            late = ends([({"since": int(begun * 1000), "prs": [1]}, [])], [(rail(), [])], time.time())
            ok += [("a train that looks for its cause is late with no end, and so is the one behind it", late[0].get("stage") == "cause" and [r.get("late") for r in late] == [True, True] and not any("eta" in r for r in late))]
            gate("now", "2026-12-06 10:00", "pass", 10, 60, 50, 0)
            merges = ends([({"since": int(begun * 1000), "prs": [1]}, [])], [(rail(), [])], time.time())
            ok += [("after a green gate it merges, and the next one starts", merges[0].get("stage") == "merge" and "eta" not in merges[0] and minutes(merges[1]) in range(118, 123))]
        big = cut({"running": [{"what": "r"}], "waiting": [{"what": str(i)} for i in range(150)]})
        ok.append(("a long queue is cut to the oldest rows, with the count of all", len(big["waiting"]) == 99 and big["waiting_total"] == 150 and big["waiting"][0]["what"] == "0"))
        ok.append(("no path of this machine is in the report", "/Users/" not in json.dumps(out) and d not in json.dumps(out)))
    bad = [name for name, passed in ok if not passed]
    for name in bad:
        print("FAIL " + name)
    print("ok" if not bad else "%d of %d failed" % (len(bad), len(ok)))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description="This machine's queues, for the ZyperOS Board's Control Room.")
    ap.add_argument("--config", default=CONFIG, help="the config file (default %s)" % CONFIG)
    ap.add_argument("--print", action="store_true", dest="show", help="show the report and send nothing")
    ap.add_argument("--kick", action="store_true", help="send it now, unless one was sent in the last %d seconds or is being sent" % KICK_EVERY)
    ap.add_argument("--install", action="store_true", help="run it each minute with launchd (with --print: show the agent, change nothing)")
    ap.add_argument("--uninstall", action="store_true", help="remove the launchd agent")
    ap.add_argument("--self-test", action="store_true", help="check the script itself, on folders of its own")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.uninstall:
        return uninstall()
    config_file = path(a.config)
    if a.install:
        return install(config_file, a.show)
    try:
        with open(config_file, encoding="utf-8") as h:
            conf = json.load(h)
    except OSError:
        sys.exit("board-report: no config at %s. This file's first lines say what goes in it." % config_file)
    except ValueError as e:
        sys.exit("board-report: %s is not JSON: %s" % (config_file, e))
    if a.show:
        print(json.dumps(report(conf), indent=1))
        return 0
    held = turn(conf, a.kick)
    if not held:
        return 0
    # Held until this ends: the system lets go of the lock with the process
    body = report(conf)
    answer = send(conf, body)
    if not isinstance(answer, dict) or answer.get("ok") is not True:
        return 1
    try:
        keep_answer(conf, answer)
    except OSError as e:
        sys.exit("board-report: sent, but its answer is not kept: %s" % e)
    drop_old_sessions(conf.get("sessions") or {}, time.time())
    if conf.get("devices"):
        trim_uses(conf["devices"])
    return 0


if __name__ == "__main__":
    sys.exit(main())
