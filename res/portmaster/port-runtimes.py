#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Download the runtimes a port needs and does not have.

    port-runtimes.py patch PORTMASTER SCRIPT
    port-runtimes.py start PORTMASTER FILE GAMEDIR SCRIPT LINE

patch: the ones the port's patch script names, before it runs
(port-patch.sh). What this prints is the patch window's text.
start: the one the port's start SCRIPT mounts now, at LINE, and the port's
others (port-runtimes.sh): those its port.json lists, and those its patch
script names when that is the next thing it runs. What this prints is "say
TEXT" for a message on the screen, and "stop TEXT" when the port cannot
start.

All the missing ones are found first and named together: a port may need two
(DotNet 8.0.12 and GMToolkit), and a player with no Wi-Fi should learn of
both at once.

PortMaster keeps a list of every runtime, with its address, its size and its
MD5 (config/runtimes.json), and has a command to fetch one (harbourmaster
runtime_check). That command writes the file under its own name as it comes.
A port quit from the in-game menu, or a handheld turned off, then leaves half
a runtime, which every start script takes for a whole one ([ -f FILE ]). Here
it comes under another name (.NAME.part), its size and MD5 are compared, and
only then it takes its own. The list is PortMaster's; when it does not have
the name yet, or has an address that is gone, the newest list is fetched from
where PortMaster fetches it.

Exit status: 0 everything is there, 10 something is missing and the text says
so, 2 PortMaster has no such runtime (left to the port, as before).
"""
import contextlib
import hashlib
import importlib.machinery
import importlib.util
import json
import os
import re
import signal
import ssl
import struct
import sys
import time
import urllib.error

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.realpath(__file__))
LIST = "https://github.com/PortsMaster/PortMaster-New/releases/latest/download/ports.json"
ARCH = "aarch64"
MARGIN = 16 << 20       # room left on the card beside the runtimes
# Written through to the card this often: 121 MB left for one fsync at the end
# held a port quit then for longer than launch.sh's 4 s, and it was killed with
# the file half there (a GKD Pixel 2)
FLUSH = 4 << 20
STOP, UNKNOWN = 10, 2


def installer():
    """pm-install.py's HTTPS opener: the system's root certificates, no
    redirect to plain http"""
    loader = importlib.machinery.SourceFileLoader("pm_install", os.path.join(HERE, "pm-install.py"))
    spec = importlib.util.spec_from_loader(loader.name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def log(text):
    print("port: runtimes: " + text, file=sys.stderr, flush=True)


class Offline(Exception):
    """no server was reached"""


class Broken(Exception):
    """a server was reached, and the file did not come whole. `other`: what
    the list says of it is not what is there (an address that is gone,
    another file), which a newer list may put right; a download that was cut
    is not that"""

    def __init__(self, text, other=False):
        super().__init__(text)
        self.other = other


def unreached(what, e):
    """No answer at all is no network. An answer that says no (404), or a
    server whose certificate does not hold (a clock that is years off), is
    not: telling the player to connect to Wi-Fi would be wrong."""
    if isinstance(e, urllib.error.HTTPError) or isinstance(getattr(e, "reason", e), ssl.SSLError):
        return Broken("%s: %s" % (what, e), isinstance(e, urllib.error.HTTPError))
    return Offline("%s: %s" % (what, e))


def whole(path):
    """Is it there, and all of it? A squashfs file says its own length (8
    bytes at 40); one shorter than that is a download that was cut."""
    try:
        size = os.path.getsize(path)
        with open(path, "rb") as f:
            head = f.read(48)
    except OSError:
        return False
    if len(head) < 48:
        return False
    return head[:4] != b"hsqs" or size >= struct.unpack("<Q", head[40:48])[0]


def named_in(script):
    """The runtimes a patch script names, outside its comments, in order"""
    with open(script, "rb") as f:
        text = f.read().decode("utf-8", "replace")
    names = []
    for line in text.splitlines():
        if not line.lstrip().startswith("#"):
            names += re.findall(r"[A-Za-z0-9_.-]*[A-Za-z0-9]\.squashfs\b", line)
    return list(dict.fromkeys(names))


def listed_in(port_json):
    """The runtimes a port.json lists: a name, or a list of them, with or
    without .squashfs, as PortMaster's info.py takes them"""
    try:
        with open(port_json) as f:
            runtime = json.load(f)["attr"]["runtime"]
    except (OSError, ValueError, KeyError, TypeError):
        return []
    if isinstance(runtime, str):
        runtime = [runtime]
    if not isinstance(runtime, list):
        return []
    return [r if r.endswith(".squashfs") else r + ".squashfs"
            for r in runtime if isinstance(r, str) and r and "/" not in r]


def patch_after(script, line, gamedir):
    """The patch script a start script runs next: PATCHER_FILE set after the
    mount at `line` in the same block, nothing opened or closed between.
    Hotline Sanzu, Leap Year March and Neon City Riders mount DotNet for
    their patch script, which mounts GMToolkit itself."""
    try:
        with open(script, "rb") as f:
            lines = f.read().decode("utf-8", "replace").splitlines()
    except OSError:
        return None
    for l in lines[line:]:
        if re.match(r"\s*(if|fi|elif|else|case|esac|for|while|done|function)\b|\s*\}|\s*\w+\s*\(\)", l):
            break
        m = re.match(r"""\s*(?:export\s+)?PATCHER_FILE=["']?\$\{?GAMEDIR\}?/([^"'$ ]+)["']?\s*$""", l)
        if m:
            path = os.path.join(gamedir, m.group(1))
            return path if os.path.isfile(path) else None
    return None


class Runtimes:
    def __init__(self, portmaster, opener):
        self.libs = os.path.join(portmaster, "libs")
        self.file = os.path.join(portmaster, "config", "runtimes.json")
        self.op = opener
        self.newest = False
        try:
            with open(self.file) as f:
                self.known = json.load(f)
        except (OSError, ValueError):
            self.known = {}
        if not isinstance(self.known, dict):
            self.known = {}

    def info(self, name):
        """name, size, md5 and url, or None when the list has none for this
        handheld's kind of program"""
        entry = self.known.get(name)
        try:
            r = entry["remote"][ARCH]
            if r["url"].startswith("https://") or self.op.testing:
                return {"name": str(r.get("name") or entry.get("name") or short(name)),
                        "size": int(r["size"]), "md5": str(r["md5"]).lower(), "url": r["url"]}
        except (KeyError, TypeError, ValueError, AttributeError):
            pass
        return None

    def refresh(self):
        """The newest list, once: PortMaster's ports.json, whose "utils" has
        the runtimes"""
        if self.newest:
            return
        self.newest = True
        log("asking for PortMaster's newest list")
        try:
            with self.op.open(os.environ.get("ZYPEROS_PM_LIST") if self.op.testing else LIST) as r:
                utils = json.loads(r.read(64 << 20).decode("utf-8"))["utils"]
        except (urllib.error.URLError, OSError) as e:
            raise unreached("the list", e)
        except (ValueError, KeyError, TypeError) as e:
            raise Broken("the list: %s" % e)
        for key, u in utils.items():
            if key.endswith(".squashfs") and u.get("runtime_arch", ARCH) == ARCH:
                name = u.get("runtime_name", key)
                self.known.setdefault(name, {}).setdefault("remote", {})[ARCH] = u

    def note(self, name, info):
        """PortMaster's own note that this runtime is there and whole, for
        its Runtime Manager, as its harbourmaster writes it"""
        try:
            with open(self.file) as f:
                data = json.load(f)
            data[name]["local"] = {"arch": ARCH, "md5": info["md5"], "status": "Verified"}
            tmp = self.file + ".part"
            with open(tmp, "w") as f:
                json.dump(data, f, indent=4, sort_keys=True)
                f.flush()
                os.fsync(f.fileno())
            os.replace(tmp, self.file)
        except (OSError, ValueError, KeyError, TypeError) as e:
            log("PortMaster's note for %s was not written: %s" % (name, e))

    def fetch(self, name, info, progress):
        """The file, into libs/ under its own name only when it is whole"""
        part = os.path.join(self.libs, "." + name + ".part")
        md5, got, flushed = hashlib.md5(), 0, 0
        try:
            try:
                r = self.op.open(info["url"])
            except (urllib.error.URLError, OSError) as e:
                raise unreached(info["url"], e)
            with r, open(part, "wb") as f:
                while True:
                    try:
                        chunk = r.read(64 << 10)
                    except Exception as e:      # http.client has its own kinds
                        raise Broken("%s after %d bytes: %s" % (name, got, e))
                    if not chunk:
                        break
                    f.write(chunk)
                    md5.update(chunk)
                    got += len(chunk)
                    if got > info["size"]:
                        break
                    if got - flushed >= FLUSH:
                        f.flush()
                        os.fsync(f.fileno())
                        flushed = got
                    progress(got)
                f.flush()
                os.fsync(f.fileno())
            if got != info["size"]:
                raise Broken("%s: %d bytes, not %d" % (name, got, info["size"]), got > info["size"])
            if md5.hexdigest() != info["md5"]:
                raise Broken("%s: md5 %s, not %s" % (name, md5.hexdigest(), info["md5"]), True)
            os.replace(part, os.path.join(self.libs, name))
        except OSError as e:
            raise Broken("%s: %s" % (name, e))
        finally:
            with contextlib.suppress(OSError):
                os.unlink(part)
        log("%s downloaded, %d bytes" % (name, got))


def short(name):
    """A runtime's file name without its ending, where the list has no name
    for it"""
    return name[:-len(".squashfs")]


def mb(n):
    return "%d MB" % max(1, round(n / 1e6))


def join(names):
    return names[0] if len(names) == 1 else ", ".join(names[:-1]) + " and " + names[-1]


def need_text(infos):
    return "This port needs %s (%s)." % (join([i["name"] for i in infos]), mb(sum(i["size"] for i in infos)))


class Window:
    """The patch window: a line at a time, the last twelve on the screen"""

    def look(self, names):
        print("Looking for %s" % join(names), flush=True)

    def begin(self, info, n, of):
        print("Downloading %s, %s%s" % (info["name"], mb(info["size"]),
                                        " (%d of %d)" % (n, of) if of > 1 else ""), flush=True)

    def progress(self, info, got):
        print("%s: %d of %s" % (info["name"], got / 1e6, mb(info["size"])), flush=True)

    def stop(self, text):
        print("PATCH_FAIL_MSG:" + text)
        print("Patching process failed!", flush=True)


class Message:
    """PortMaster's message card, one text at a time (pm_message)"""

    def look(self, names):
        print("say Looking for %s" % join(names), flush=True)

    def begin(self, info, n, of):
        print("say Downloading %s, %s%s. The port starts when it is done." %
              (info["name"], mb(info["size"]), " (%d of %d)" % (n, of) if of > 1 else ""), flush=True)

    def progress(self, info, got):
        print("say Downloading %s: %d of %s" % (info["name"], got / 1e6, mb(info["size"])), flush=True)

    def stop(self, text):
        print("stop " + text, flush=True)


def stepper(screen, info, every):
    """A word on the way at each quarter or tenth, never two within 2 s"""
    seen = {"step": 0, "at": time.monotonic()}

    def progress(got):
        step = int(got * every / info["size"])
        now = time.monotonic()
        if seen["step"] < step < every and now - seen["at"] >= 2:
            seen["step"], seen["at"] = step, now
            screen.progress(info, got)
    return progress


def run(mode, portmaster, what, gamedir="", script="", line="0"):
    if mode == "patch":
        screen, every, names = Window(), 10, named_in(what)
    else:
        screen, every, names = Message(), 4, [os.path.basename(what)]
        if gamedir:
            names += listed_in(os.path.join(gamedir, "port.json"))
            patch = patch_after(script, int(line), gamedir)
            names += named_in(patch) if patch else []
        names = list(dict.fromkeys(names))
    libs = os.path.join(portmaster, "libs")
    names = [n for n in names if not whole(os.path.join(libs, n))]
    if not names or not os.path.isdir(portmaster):
        return 0
    log("missing: " + " ".join(names))
    os.makedirs(libs, exist_ok=True)
    # What a run that was killed left
    for n in os.listdir(libs):
        if n.startswith(".") and n.endswith(".squashfs.part"):
            os.unlink(os.path.join(libs, n))

    pm = installer()
    rt = Runtimes(portmaster, pm.Opener(pm.CACERT, bool(os.environ.get("ZYPEROS_PM_LIST"))))
    # Names the card's list does not have: PortMaster's newest may, for a port
    # newer than the list. With no network they are left to the port, which
    # may bring a file of that name itself; only a card with no list at all
    # (PortMaster never opened) says what is missing
    new = [short(n) for n in names if rt.info(n) is None]
    if new:
        listless = not rt.known
        screen.look(new)
        try:
            rt.refresh()
        except (Offline, Broken) as e:
            log(str(e))
            if listless:
                screen.stop("This port needs %s. Connect to Wi-Fi and start it again." % join(new))
                return STOP
    unknown = [n for n in names if rt.info(n) is None]
    if unknown:
        log("PortMaster has no " + " ".join(unknown))
    left = [n for n in names if n not in unknown]
    if mode == "start" and names[0] in unknown:
        return UNKNOWN
    of = len(left)
    if of:
        infos = [rt.info(n) for n in left]
        free = pm.free_bytes(libs)
        if free < sum(i["size"] for i in infos) + MARGIN:
            log("%d bytes free" % free)
            screen.stop("%s The card has %s free. Make some room and start it again." %
                        (need_text(infos), mb(free)))
            return STOP
    for n, name in enumerate(list(left), 1):
        for last in (False, True):
            info = rt.info(name)
            screen.begin(info, n, of)
            try:
                rt.fetch(name, info, stepper(screen, info, every))
                rt.note(name, info)
                left.remove(name)
                break
            except Offline as e:
                log(str(e))
                screen.stop(need_text([rt.info(x) for x in left]) + " Connect to Wi-Fi and start it again.")
                return STOP
            except Broken as e:
                log(str(e))
                # Again with the newest list's, when that says another
                if e.other and not last:
                    screen.look([info["name"]])
                    with contextlib.suppress(Offline, Broken):
                        rt.refresh()
                    if rt.info(name) not in (None, info):
                        continue
                screen.stop("The download of %s did not finish. Start the port again to try once more." %
                            join([rt.info(x)["name"] for x in left]))
                return STOP
    return UNKNOWN if unknown else 0


if __name__ == "__main__":
    # A port quit from the in-game menu ends this too: the half file goes. The
    # patch window starts the script from a thread of SDL's, and SDL blocks
    # TERM in those, which every program below it inherits: taken back here
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(STOP))
    signal.pthread_sigmask(signal.SIG_UNBLOCK, {signal.SIGTERM})
    sys.exit(run(*sys.argv[1:]))
