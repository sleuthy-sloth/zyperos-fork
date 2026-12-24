#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The runtimes a port needs and does not have, downloaded before it asks for
them (res/portmaster/port-runtimes.sh and .py, port-env.sh, port-patch.sh).

The files are copied into a scratch folder with the card's paths moved there,
and a server of this check's own has made-up runtimes. Then, with the bash
here (5, as the handheld's: an older one tells its BASH_ENV file its own name
in $0, not the script's, and this check says "skipped"):

  - port-env.sh changes nothing for any other script a port starts: what bash
    knows as the script begins (variables, options, $?, $_) is the same with
    it and without. Its debugger's BASH_ARGC and BASH_ARGV are left out:
    bash empties them after any BASH_ENV file, and no port reads them;
  - a patch script, run as PortMaster's patch window runs it (sh -c, its
    lines read one at a time, the window's own rule for "complete" and
    "failed"), with two runtimes missing, one, half of one, no network, a cut
    download, a wrong MD5, no room, a list that is old or not there, a quit;
  - a patch script that fails, in each of the ways the ports' do, and those
    that end with a code that means nothing;
  - a start script that mounts one.
"""
import contextlib
import hashlib
import http.server
import json
import os
import pathlib
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
RES = ROOT / "res/portmaster"
fails = 0


def check(what, good, why=""):
    global fails
    if good:
        print("  ok   " + what)
    else:
        fails += 1
        print("  FAIL %s%s" % (what, ": " + str(why)[:600] if why != "" else ""))


def find_bash():
    for b in dict.fromkeys([shutil.which("bash"), "/opt/homebrew/bin/bash", "/usr/local/bin/bash", "/bin/bash"]):
        if b and os.path.exists(b):
            v = subprocess.run([b, "-c", "echo ${BASH_VERSINFO[0]}"], capture_output=True, text=True).stdout
            if v.strip().isdigit() and int(v) >= 5:
                return b
    return None


def squash(seed, size):
    """bytes with a squashfs file's magic and its own length in them"""
    body = (hashlib.sha256(seed.encode()).digest() * (size // 32 + 1))[:size]
    return b"hsqs" + body[4:40] + struct.pack("<Q", size) + body[48:]


FILES = {
    "dotnet-8.0.12.squashfs": ("DotNet 8.0.12", squash("dotnet", 3 << 20)),
    "gmtoolkit.squashfs": ("GMToolkit", squash("gmtoolkit", 2 << 20)),
    "mono-6.12.0.122-aarch64.squashfs": ("Mono 6.12.0.122", squash("mono", 1 << 20)),
}


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, *_):
        pass


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        s, name = self.server, self.path.rsplit("/", 1)[-1]
        s.asked.append(self.path)
        if name == "ports.json":
            data = json.dumps({"utils": s.utils}).encode()
        elif name in FILES and not self.path.startswith("/gone/"):
            data = FILES[name][1]
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        if name in s.cut:
            self.wfile.write(data[:len(data) // 2])
            return
        if name in s.slow:
            self.wfile.write(data[:len(data) // 2])
            self.wfile.flush()
            time.sleep(20)
            return
        self.wfile.write(data)


class Card:
    """A card with PortMaster on it, one port, and the server's list"""

    def __init__(self, bash, listed=True, folder="/ok/", there=(), half=(), net=True, room=True):
        self.bash = bash
        self.t = pathlib.Path(tempfile.mkdtemp(prefix="portruntimes-")).resolve()
        self.srv = Server(("127.0.0.1", 0), Handler)
        self.srv.asked, self.srv.cut, self.srv.slow = [], set(), set()
        base = "http://127.0.0.1:%d" % self.srv.server_port
        self.srv.utils = {n: self.entry(n, base + "/ok/") for n in FILES}
        threading.Thread(target=self.srv.serve_forever, args=(0.02,), daemon=True).start()
        self.pm = self.t / "roms/ports/PortMaster"
        self.libs = self.pm / "libs"
        self.game = self.t / "roms/ports/oddkeys"
        self.zy = self.t / "card/ZyperOS/portmaster"
        for d in (self.libs, self.pm / "config", self.game / "tools", self.zy, self.t / "bin"):
            d.mkdir(parents=True)
        for f in ("port-runtimes.sh", "port-runtimes.py", "port-env.sh", "port-patch.sh", "pm-install.py"):
            text = (RES / f).read_text()
            if f.endswith(".sh"):
                text = text.replace("/mnt/SDCARD", str(self.t / "card")).replace("/roms/ports/PortMaster", str(self.pm))
                text = text.replace("python3 -I", sys.executable + " -I")
            if f == "pm-install.py" and not room:
                text = text.replace("return shutil.disk_usage(path).free", "return 40 << 20")
                assert "40 << 20" in text
            (self.zy / f).write_text(text)
        if listed:
            (self.pm / "config/runtimes.json").write_text(json.dumps(
                {n: {"name": FILES[n][0], "local": {"arch": None, "md5": None, "status": "Not Installed"},
                     "remote": {"aarch64": self.entry(n, base + folder)}} for n in FILES if listed is True or n in listed}))
        for n in there:
            (self.libs / n).write_bytes(FILES[n][1])
        for n in half:
            (self.libs / n).write_bytes(FILES[n][1][:900000])
        self.data = self.game / "data.win"
        self.data.write_text("the game's own file")
        self.env = {"PATH": "%s:%s" % (self.t / "bin", os.environ["PATH"]), "HOME": str(self.t), "LC_ALL": "C",
                    "ZYPEROS_PM_LIST": base + "/ports.json", "GAMEDIR": str(self.game)}
        if not net:
            self.srv.shutdown()
            self.srv.server_close()

    @staticmethod
    def entry(n, base):
        return {"name": FILES[n][0], "size": len(FILES[n][1]), "url": base + n, "runtime_name": n,
                "runtime_arch": "aarch64", "md5": hashlib.md5(FILES[n][1]).hexdigest()}

    def end(self):
        if self.srv.socket.fileno() != -1:
            self.srv.shutdown()
            self.srv.server_close()
        shutil.rmtree(self.t, ignore_errors=True)

    def whole(self, *names):
        """these are in libs/, whole, and nothing else is"""
        have = {f.name: f.read_bytes() for f in self.libs.iterdir()}
        return have == {n: FILES[n][1] for n in names}

    def script(self, text, name="tools/patchscript"):
        p = self.game / name
        p.write_text("#!%s\n%s" % (self.bash, text))
        p.chmod(0o755)
        return p

    def popen(self, script, prefix="", hook=True, **kw):
        env = dict(self.env, PATCHER_FILE=str(script))
        if hook:
            env["BASH_ENV"] = str(self.zy / "port-env.sh")
        return subprocess.Popen(["sh", "-c", prefix + str(script)], env=env, cwd=self.game, start_new_session=True,
                                stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **kw)

    def window(self, script, **kw):
        """What PortMaster's patch window ends with (utils/patcher: main.lua
        and patch_thread.lua): complete or failed, its text, its lines"""
        p = self.popen(script, **kw)
        out, err = p.communicate(timeout=60)
        text, lines, end = None, [], None
        for l in out.decode("utf-8", "replace").split("\n") + ["Patching completed successfully!"]:
            if l.startswith("PATCH_FAIL_MSG:"):
                text = l[len("PATCH_FAIL_MSG:"):]
                continue
            lines.append(l)
            if "Patching completed successfully!" in l:
                end = "complete"
                break
            if "Patching process failed!" in l:
                end = "failed"
                break
        self.err = err.decode("utf-8", "replace")
        self.rc = p.returncode
        return end, text, lines


PATCH = '''# an old note: rlvm.squashfs
dotnet_file="$controlfolder/libs/dotnet-8.0.12.squashfs"
gmtoolkit_file="$controlfolder/libs/gmtoolkit.squashfs"
echo "it ran" >> "$GAMEDIR/ran"
rm "$GAMEDIR/data.win"
echo "Patching process complete!"
'''


def patches(bash):
    D, G, M = FILES
    print("a patch script, and its runtimes:")

    c = Card(bash)
    end, text, lines = c.window(c.script(PATCH))
    check("two missing: both come, whole, before the script runs", end == "complete" and c.whole(D, G) and
          (c.game / "ran").exists(), (end, text, lines, c.err))
    said = [l for l in lines if l.startswith("Downloading")]
    check("the window says each: " + " | ".join(said), said == ["Downloading DotNet 8.0.12, 3 MB (1 of 2)",
                                                               "Downloading GMToolkit, 2 MB (2 of 2)"], lines)
    note = json.loads((c.pm / "config/runtimes.json").read_text())
    check("PortMaster's own list has them as verified, and the third as it was",
          [note[n]["local"]["status"] for n in FILES] == ["Verified", "Verified", "Not Installed"], note)
    n = len(c.srv.asked)
    c.window(c.script(PATCH))
    check("at the next run nothing is asked", len(c.srv.asked) == n == 2, c.srv.asked)
    c.end()

    c = Card(bash, there=[D])
    end, text, lines = c.window(c.script(PATCH))
    check("one there, one missing: only the missing one is asked for",
          end == "complete" and c.srv.asked == ["/ok/" + G] and c.whole(D, G), (end, c.srv.asked, c.err))
    c.end()

    c = Card(bash, half=[D], there=[G])
    end, text, lines = c.window(c.script(PATCH))
    check("half of one, from a download that was cut: it comes again, whole", end == "complete" and c.whole(D, G),
          (end, text, c.err))
    c.end()

    c = Card(bash)
    c.srv.cut.add(G)
    end, text, lines = c.window(c.script(PATCH))
    check("the second download cut: the window says so: " + str(text), end == "failed" and text ==
          "The download of GMToolkit did not finish. Start the port again to try once more.", (end, text, c.err))
    check("the first is there, no half of the second, and the game's files are as they were",
          c.whole(D) and c.data.exists() and not (c.game / "ran").exists(), list(c.libs.iterdir()))
    check("a cut one asks for no newer list", "/ports.json" not in c.srv.asked, c.srv.asked)
    c.srv.cut.clear()
    end, text, lines = c.window(c.script(PATCH))
    check("and the next start gets the rest", end == "complete" and c.whole(D, G), (end, text, c.err))
    c.end()

    c = Card(bash, net=False)
    end, text, lines = c.window(c.script(PATCH))
    check("no network: every missing one is named: " + str(text), end == "failed" and text ==
          "This port needs DotNet 8.0.12 and GMToolkit (5 MB). Connect to Wi-Fi and start it again." and
          c.whole() and c.data.exists(), (end, text, c.err))
    c.end()

    c = Card(bash, room=False)
    c.srv.utils = {}
    j = c.pm / "config/runtimes.json"
    data = json.loads(j.read_text())
    data[G]["remote"]["aarch64"]["size"] = 121000000
    j.write_text(json.dumps(data))
    end, text, lines = c.window(c.script(PATCH))
    check("no room: " + str(text), end == "failed" and text == "This port needs DotNet 8.0.12 and GMToolkit (124 MB). "
          "The card has 42 MB free. Make some room and start it again." and not c.srv.asked and c.whole(), (end, text, c.err))
    c.end()

    c = Card(bash)
    data = json.loads((c.pm / "config/runtimes.json").read_text())
    data[D]["remote"]["aarch64"]["md5"] = "0" * 32
    (c.pm / "config/runtimes.json").write_text(json.dumps(data))
    c.srv.utils[D]["md5"] = "0" * 32
    end, text, lines = c.window(c.script(PATCH))
    check("a file with another MD5 is not kept", end == "failed" and c.whole() and "DotNet 8.0.12 and GMToolkit" in text,
          (end, text, c.err))
    c.end()

    c = Card(bash, folder="/gone/")
    end, text, lines = c.window(c.script(PATCH))
    check("an address that is gone: the newest list has the new one", end == "complete" and c.whole(D, G),
          (end, text, c.err, c.srv.asked))
    c.end()

    c = Card(bash, listed=False)
    end, text, lines = c.window(c.script(PATCH))
    check("no list on the card: PortMaster's newest", end == "complete" and c.whole(D, G) and
          "Looking for dotnet-8.0.12 and gmtoolkit" in lines, (end, text, lines, c.err))
    c.end()
    c = Card(bash, listed=False, net=False)
    end, text, lines = c.window(c.script(PATCH))
    check("nor a network: " + str(text), end == "failed" and "dotnet-8.0.12 and gmtoolkit" in text and c.data.exists(),
          (end, text, c.err))
    c.end()

    own = 'ls "$GAMEDIR/own.squashfs"\necho ran >> "$GAMEDIR/ran"\n'
    for net in (True, False):
        c = Card(bash, net=net)
        end, text, lines = c.window(c.script(own))
        check("a file of the port's own that PortMaster has no download for, %s: the script runs" %
              ("Wi-Fi on" if net else "no Wi-Fi"), end == "complete" and (c.game / "ran").exists(), (end, text, c.err))
        c.end()

    c = Card(bash)
    c.srv.slow.add(D)
    # The window runs it from a thread SDL made, and SDL blocks TERM in those
    p = c.popen(c.script(PATCH), preexec_fn=lambda: signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGTERM}))
    for _ in range(100):
        if list(c.libs.glob(".*.part")):
            break
        time.sleep(0.1)
    seen = [f.name for f in c.libs.iterdir()]
    os.killpg(p.pid, signal.SIGTERM)
    time.sleep(0.8)         # launch.sh kills what is left after 1 s
    left = [f.name for f in c.libs.iterdir()]
    with contextlib.suppress(ProcessLookupError, PermissionError):     # macOS: only a zombie is left
        os.killpg(p.pid, signal.SIGKILL)
    p.communicate(timeout=20)
    check("a port quit in the middle of a download leaves no half runtime",
          seen == ["." + D + ".part"] and not left and c.data.exists(), (seen, left))
    (c.libs / ("." + G + ".part")).write_bytes(b"half")
    c.srv.slow.clear()
    end, text, lines = c.window(c.script(PATCH))
    check("and what a power cut leaves goes at the next start", end == "complete" and c.whole(D, G),
          list(c.libs.iterdir()))
    c.end()


def words(bash):
    print("a patch script that fails, and one that does not:")
    c = Card(bash)
    ours = "The setup did not finish. Check that all of the game's files are there, then start the port again."
    cases = (
        ("Patching process failed. and exit 1 (63 ports)", 'echo "Patching process failed."\nexit 1\n', "failed", ours),
        ("Patching process failed! and exit 1", 'echo "Patching process failed!"\nexit 1\n', "failed", ours),
        ("no words, exit 1", 'echo "data.win not found"\nexit 1\n', "failed", ours),
        ("no words, exit with a command's code", 'false; rc=$?\n[ $rc -eq 0 ] || exit $rc\n', "failed", ours),
        ("its own text for the window", 'echo "PATCH_FAIL_MSG:There is no disc image."\necho "Patching process failed!"\nexit 1\n',
         "failed", "There is no disc image."),
        ("a log of its own by tee, which speaks last", 'exec > >(sleep 0.3; tee "$GAMEDIR/patchlog.txt") 2>&1\n'
         'echo "PATCH_FAIL_MSG:No room."\necho "Patching process failed."\nexit 1\n', "failed", "No room."),
        ("killed (no memory left)", 'echo "at it"\nkill -9 $$\n', "failed", ours),
        ("no exit of its own, its last rm found nothing", 'echo "Done"\nrm "$GAMEDIR/nothere" 2> /dev/null\n', "complete", None),
        ("an exit 1 that is only a comment", '# exit 1\nrm "$GAMEDIR/nothere" 2> /dev/null\n', "complete", None),
        ("all well", 'if false; then exit 1; fi\necho "Patching process complete!"\n', "complete", None),
        ("all well, by exit 0", '[ -d "$GAMEDIR" ] || exit 1\necho "Patching process complete!"\nexit 0\n', "complete", None),
    )
    for name, text, want, says in cases:
        end, msg, lines = c.window(c.script(text))
        check("%s: %s" % (name, want), (end, msg) == (want, says), (end, msg, lines, c.err))
    end, msg, lines = c.window(c.script(cases[0][1]), hook=False)
    check("(without this, the first of them is \"complete\")", end == "complete", end)

    s = c.script('echo "one"\necho "to the log" >&2\nread -r x || echo "no input"\necho "$ANSWER,$#,$0"\nprintf "the last, no newline"\n')
    end, msg, lines = c.window(s, prefix="ANSWER=yes ")
    check("its lines, its answers to the window's questions, its input and its errors are as they were",
          lines[:-1] == ["one", "no input", "yes,0," + str(s), "the last, no newline", ""] and c.err == "to the log\n",
          (lines, c.err))
    s = c.script('%s -c \'echo "in:${BASH_ENV-none}"\'\n"$GAMEDIR/tools/second"\n' % bash)
    c.script('echo "second"\nexit 3\n', "tools/second")
    end, msg, lines = c.window(s)
    check("what it starts is not looked at", lines[:2] == ["in:none", "second"] and end == "complete", (end, lines, c.err))
    p = c.popen(c.script('echo "first"\nsleep 3\necho "second"\n'))
    t = time.monotonic()
    first = p.stdout.readline()
    took = time.monotonic() - t
    p.communicate(timeout=20)
    check("a line is in the window as it is said, not at the end", first == b"first\n" and took < 2, (first, took))
    c.end()


STATE = '''st=$? last=$_
echo "st=$st last=$last 0=$0 args=$*"
set -o
shopt
declare -F
( set -o posix; set ) | grep -vE '^(BASH_ENV|BASH_ARG[CV]|BASHPID|SRANDOM|RANDOM|EPOCH|SECONDS|PPID|_)'
trap -p
ls /dev/fd 2> /dev/null | wc -l
'''


def harmless(bash):
    print("every other script a port starts:")
    c = Card(bash)
    hook = str(c.zy / "port-env.sh")
    other = c.script(STATE, "tools/other")
    empty = c.script("", "tools/empty")
    patch = str(c.game / "tools/patchscript")
    c.script('echo "PATCHED"\nexit 1\n')
    (c.game / "tools/deep").mkdir()
    same = c.script(STATE, "tools/deep/patchscript")

    def out(argv, **env):
        r = subprocess.run(argv, env=dict(c.env, **env), capture_output=True, text=True, cwd=c.game / "tools", timeout=30)
        return r.stdout, r.stderr, r.returncode

    ways = {
        "by its path": [str(other), "a", "b c"], "by bash": [bash, str(other), "a"], "from sh": ["sh", "-c", str(other)],
        "a bash -c": [bash, "-c", STATE], "a bash -c with a name": [bash, "-c", STATE, patch],
        "with -eu": [bash, "-eu", str(other)], "an empty one": [str(empty)],
        "one with the patch script's name, elsewhere": [str(same)],
        "from its own folder": [bash, "other"],
    }
    for name, argv in ways.items():
        for pf in ({}, {"PATCHER_FILE": patch}):
            a, b = out(argv, **pf), out(argv, BASH_ENV=hook, **pf)
            a = (a[0].replace(hook, ""), a[1], a[2])
            check("%s%s: nothing is different" % (name, ", after a patch" if pf else ""), a == b,
                  "\n".join(sorted(set(a[0].splitlines()) ^ set(b[0].splitlines()))) + str((a[1:], b[1:])))
    r = subprocess.run([str(other)], env=dict(c.env, BASH_ENV="/nothere/port-env.sh"), capture_output=True, text=True)
    check("with the card gone bash says nothing", r.returncode == 0 and r.stderr == "", r.stderr)
    lines = [l for l in (RES / "port-env.sh").read_text().splitlines() if not l.startswith("#")]
    check("it is one line, and starts no program for them", len(lines) == 1 and not re.search(r"\$\(|`|(?<!\|)\|(?!\|)", lines[0]), lines)
    c.end()


START = '''controlfolder="%s"
GAMEDIR="%s"
ESUDO=""
pm_message() { echo "MESSAGE $1"; }
pm_show_error() { echo "BOX $1"; }
pm_platform_helper() { echo "CLOSED"; }
source "%s"
%s
echo "END"
'''


def starts(bash):
    D, G, M = FILES
    print("a start script that mounts a runtime:")

    def run(c, text, listed=(M,), hold=True):
        (c.game / "port.json").write_text(json.dumps({"attr": {"runtime": [n[:-9] for n in listed]}}))
        m = c.t / "bin/mount"
        m.write_text('#!/bin/sh\necho "MOUNT $*"\n[ "$1" != "--bad" ]\n')
        m.chmod(0o755)
        s = c.script(START % (c.pm, c.game, c.zy / "port-runtimes.sh", text), "Odd Keys.sh")
        r = subprocess.run([bash, str(s)], env=c.env, capture_output=True, text=True, cwd=c.game, timeout=60)
        c.err = r.stderr
        return r.stdout.replace(str(c.t), "").splitlines(), r.returncode

    mono = '$ESUDO mount "$controlfolder/libs/%s" "$GAMEDIR/mono"' % M
    mounted = "MOUNT /roms/ports/PortMaster/libs/%s /roms/ports/oddkeys/mono" % M
    c = Card(bash, there=[M])
    out, rc = run(c, mono)
    check("it is there: mounted, and nothing said or asked", (out, rc, c.srv.asked, c.err) == ([mounted, "END"], 0, [], ""),
          (out, rc, c.err))
    out, rc = run(c, 'mount --bind a b; echo $?; mount --bad; echo $?; type -t mount > /dev/null && bash -c "mount c"')
    check("any other mount is the system's, its code too",
          out == ["MOUNT --bind a b", "0", "MOUNT --bad", "1", "MOUNT c", "END"], (out, c.err))
    c.end()

    c = Card(bash, there=[M])
    (c.libs / ("." + G + ".part")).write_bytes(b"half")
    out, rc = run(c, "")
    check("what a power cut left goes as any port starts", c.whole(M) and out == ["END"], (out, sorted(c.libs.iterdir())))
    c.end()

    c = Card(bash)
    out, rc = run(c, mono)
    check("it is missing: said, downloaded, the message closed, mounted: " + (out[0] if out else ""),
          out == ["MESSAGE Downloading Mono 6.12.0.122, 1 MB. The port starts when it is done.",
                  "CLOSED", mounted, "END"] and c.whole(M), (out, rc, c.err))
    c.end()

    c = Card(bash, half=[M])
    out, rc = run(c, mono)
    check("half of it is there: it comes again", c.whole(M) and out[-2:] == [mounted, "END"], (out, rc, c.err))
    c.end()

    c = Card(bash)
    out, rc = run(c, mono, listed=(M, G))
    check("the others port.json lists come with it", c.whole(M, G) and sum(l.startswith("MESSAGE Downl") for l in out) == 2,
          (out, rc, c.err))
    c.end()

    c = Card(bash, net=False)
    out, rc = run(c, mono + " || true", listed=(M, G))
    box = [l for l in out if l.startswith("BOX")]
    check("no network: a box that names them all, and the port ends: " + "".join(box), rc == 1 and box == [
          "BOX This port needs Mono 6.12.0.122 and GMToolkit (3 MB). Connect to Wi-Fi and start it again."] and
          "END" not in out and not any(l.startswith("MOUNT") for l in out), (out, rc, c.err))
    c.end()

    # Hotline Sanzu's way: DotNet mounted for the patch script that comes next
    step = """check_patch() {
    if [ ! -f "$GAMEDIR/patchlog.txt" ]; then
        DOTNETFILE="$controlfolder/libs/dotnet-8.0.12.squashfs"
        $ESUDO mount "$DOTNETFILE" "$HOME/mono"
        export PATH="$HOME/mono":"$PATH"
        export PATCHER_FILE="$GAMEDIR/tools/patchscript"
    fi
}
check_patch"""
    c = Card(bash, net=False)
    c.script(PATCH)
    out, rc = run(c, step, listed=())
    check("one mounted for the patch script that comes next: that one's are named with it: " + out[-1], rc == 1 and
          out[-1] == "BOX This port needs DotNet 8.0.12 and GMToolkit (5 MB). Connect to Wi-Fi and start it again.",
          (out, rc, c.err))
    c.end()
    for name, text in (("above it", mono + "\n" + step), ("above the test for it", mono + "\n" + step.split("{\n", 1)[1]
                                                                                    .rsplit("}", 1)[0])):
        c = Card(bash)
        c.script(PATCH)
        (c.game / "patchlog.txt").write_text("done")
        out, rc = run(c, text, listed=())
        check("a patched port that mounts another at every start, %s: only that one" % name,
              c.whole(M) and out[-1] == "END", (out, rc, c.err, sorted(c.libs.iterdir())))
        c.end()

    for net in (True, False):
        c = Card(bash, net=net)
        out, rc = run(c, '$ESUDO mount "$controlfolder/libs/godot_4.3.0.squashfs" x', listed=("godot_4.3.0.squashfs",))
        check("one PortMaster has no download for, %s: mount says what it always said" % ("Wi-Fi on" if net else "no Wi-Fi"),
              out[-2:] == ["MOUNT /roms/ports/PortMaster/libs/godot_4.3.0.squashfs x", "END"] and rc == 0, (out, rc, c.err))
        c.end()


def main():
    bash = find_bash()
    if not bash:
        print("skipped: no bash 5 on this computer (the handhelds have 5.2)")
        return 0
    text = (RES / "control.txt").read_text()
    check("control.txt brings it in, once, after PortMaster's funcs.txt",
          text.count("\nsource /mnt/SDCARD/ZyperOS/portmaster/port-runtimes.sh\n") == 1 and
          text.index("funcs.txt\n") < text.index("port-runtimes.sh\n"))
    payload = (ROOT / "mk/payload.sh").read_text()
    check("the card has all four files", all('"$ROOT/res/portmaster/%s"' % f in payload for f in
          ("port-runtimes.sh", "port-runtimes.py", "port-env.sh", "port-patch.sh")))
    harmless(bash)
    patches(bash)
    words(bash)
    starts(bash)
    if fails:
        print("check-portruntimes: %d failed" % fails)
        return 1
    print("ok portruntimes: a port's missing runtimes come before it asks for them, whole or not at all, named together "
          "when they cannot, and a patch that failed is said to have failed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
