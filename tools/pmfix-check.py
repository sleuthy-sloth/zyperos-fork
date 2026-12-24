#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pmfix: an incomplete port.json no longer keeps PortMaster shut
(res/portmaster/pm-fix.py, launch.sh's pm_fix).

tools/fixtures/portmaster-info has harbourmaster/info.py as PortMaster
2026.06.23-0015 ships it (MIT). It is loaded for real, with stand-ins for the
few names it takes from its neighbours, and reads port.json files that ports
have: before the fix the incomplete ones raise, which is what closed
PortMaster; after it every one loads. The fix is put in by launch.sh's own
function, run in sh, over a PortMaster folder as its first start leaves it
and over one with pylibs.zip still packed.
"""
import copy
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import types
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
RES = ROOT / "res/portmaster"
OLD = ROOT / "tools/fixtures/portmaster-info/info-2026.06.23-0015.py"
FIXED = RES / "harbourmaster-info.py"
MEMBER = "pylibs/harbourmaster/info.py"
STABLE = "2026.06.23-0015"
fails = 0


def check(what, good, note=""):
    global fails
    print("  %s %s%s" % ("ok  " if good else "FAIL", what, "" if good or not note else ": %s" % note))
    fails += not good


class Quiet:
    def __getattr__(self, name):
        return lambda *a, **k: None


def loader(source):
    """port_info_load of an info.py, in a package of stand-ins"""
    def loads(text):
        try:
            return json.loads(text)
        except ValueError:
            return None

    for name in [n for n in sys.modules if n == "hm" or n.startswith("hm.")]:
        del sys.modules[name]
    hm = types.ModuleType("hm")
    hm.__path__ = []
    config, util = types.ModuleType("hm.config"), types.ModuleType("hm.util")
    config.HM_GENRES = []
    util.json_safe_load = lambda fh: loads(fh.read())
    util.json_safe_loads = loads
    util.timeit = lambda f: f
    loguru = types.ModuleType("loguru")
    loguru.logger = Quiet()
    sys.modules.update({"hm": hm, "hm.config": config, "hm.util": util, "loguru": loguru,
                        "utility": types.ModuleType("utility")})
    mod = types.ModuleType("hm.info")
    mod.__package__ = "hm"
    exec(compile(source, "info.py", "exec"), mod.__dict__)
    return mod.port_info_load


WHOLE = {"version": 3, "name": "a.zip", "items": ["A.sh", "a"], "items_opt": None,
         "attr": {"title": "A", "desc": "", "inst": "", "genres": [], "porter": ["x"], "image": {},
                  "rtr": True, "runtime": None, "reqs": [], "arch": ["aarch64"]}}


def port(**over):
    d = copy.deepcopy(WHOLE)
    d.update(over)
    return d


def without(version, key):
    d = port(version=version)
    del d["attr"][key]
    return d


def no_attr():
    d = port()
    del d["attr"]
    return d


# port.json, and whether the stable release's info.py raises on it
CASES = [
    ("whole, version 3", port(), None),
    ("whole, a runtime's name", port(attr=dict(WHOLE["attr"], runtime="mono.squashfs")), None),
    ("version 4 without runtime", without(4, "runtime"), None),
    ("version 3 without runtime", without(3, "runtime"), KeyError),
    ("version 2 without runtime", without(2, "runtime"), KeyError),
    ("version 1 without runtime", without(1, "runtime"), KeyError),
    ("version 3 without attr", no_attr(), KeyError),
    ("a version that is no number", port(version="x"), ValueError),
    ("attr null", port(attr=None), AttributeError),
    ("attr a list", port(attr=[]), AttributeError),
]


def raised(load, path):
    try:
        load(path, do_default=True)
    except Exception as e:                                  # what it is, is the check
        return type(e)
    return None


def pm_fix(card, runs=1):
    """launch.sh's pm_fix, as it is there, over a scratch card"""
    text = (ROOT / "sd/zyperos/launch.sh").read_text()
    fn = re.search(r"^pm_fix\(\) \{\n.*?^\}\n", text, re.M | re.S).group(0)
    env = dict(os.environ, PORTMASTER=str(card / "PortMaster"), ZYPEROS_DIR=str(card / "ZyperOS"),
               LOG=str(card / "log"), PATH="%s:%s" % (card / "bin", os.environ["PATH"]))
    subprocess.run(["sh", "-c", fn + "pm_fix\n" * runs], env=env, check=True)
    calls = card / "python-calls"
    return calls.read_text().count("x") if calls.exists() else 0


def card(tmp, name, version=STABLE, folder=None, packed=None):
    c = tmp / name
    pm = c / "PortMaster"
    pm.mkdir(parents=True)
    (c / "bin").mkdir()
    # python3 on PATH counts its starts: none once the fix is in
    stub = c / "bin/python3"
    stub.write_text('#!/bin/sh\nprintf x >> "%s"\nexec "%s" "$@"\n' % (c / "python-calls", sys.executable))
    stub.chmod(0o755)
    (c / "ZyperOS").mkdir()
    (c / "ZyperOS/portmaster").symlink_to(RES)
    if version:
        (pm / "version").write_text(version + "\n")
    if folder is not None:
        (pm / MEMBER).parent.mkdir(parents=True)
        (pm / MEMBER).write_bytes(folder)
    if packed is not None:
        with zipfile.ZipFile(pm / "pylibs.zip", "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("pylibs/harbourmaster/__init__.py", "")
            z.writestr(MEMBER, packed)
            z.writestr("exlibs/png.py", "png")
    return c


def unpacked(c, tmp):
    out = tmp / (c.name + "-out")
    with zipfile.ZipFile(c / "PortMaster/pylibs.zip") as z:
        z.extractall(out)                                   # as PortMaster's pugwash does
    return out


def main():
    print("check-pmfix:")
    old, fixed = OLD.read_bytes(), FIXED.read_bytes()
    text = (RES / "pm-fix.py").read_text()
    check("pm-fix.py names the stable release's info.py by its SHA-256",
          hashlib.sha256(old).hexdigest() in text)
    payload = (ROOT / "mk/payload.sh").read_text()
    for f in ("res/portmaster/pm-fix.py", "res/portmaster/harbourmaster-info.py", "LICENSES/MIT-PortMaster.txt"):
        check("the card has %s" % f, "$ROOT/%s" % f in payload)
    run_port = (ROOT / "sd/zyperos/launch.sh").read_text().split("\nrun_port() {", 1)[1]
    check("launch.sh runs it before PortMaster's start is timed",
          0 < run_port.find("\t\tpm_fix\n") < run_port.find("pm_start=$(date"))

    with tempfile.TemporaryDirectory() as t:
        tmp = pathlib.Path(t)
        before, after = loader(old), loader(fixed)
        for i, (what, data, err) in enumerate(CASES):
            p = tmp / ("%d.json" % i)
            p.write_text(json.dumps(data))
            got = raised(before, p)
            check("%s: the stable release %s" % (what, "ends with " + err.__name__ if err else "reads it"),
                  got is err, got)
            got = raised(after, p)
            check("%s: read once fixed" % what, got is None, got)
        p = tmp / "3.json"
        check("a port without runtime needs none", after(p, do_default=True)["attr"]["runtime"] == [])
        check("a port's runtime is kept", after(tmp / "1.json", do_default=True)["attr"]["runtime"] == ["mono.squashfs"])

        c = card(tmp, "started", folder=old)
        n = pm_fix(c, 3)
        check("a PortMaster that has started: fixed", (c / "PortMaster" / MEMBER).read_bytes() == fixed)
        check("Python started once in three starts", n == 1, n)

        c = card(tmp, "new", packed=old)
        pm_fix(c, 2)
        out = unpacked(c, tmp)
        check("one still packed: fixed once unpacked", (out / MEMBER).read_bytes() == fixed)
        check("the rest of pylibs.zip as it was", (out / "exlibs/png.py").read_text() == "png")
        with zipfile.ZipFile(c / "PortMaster/pylibs.zip") as z:
            check("added once in two starts", z.namelist().count(MEMBER) == 2 and z.testzip() is None)

        c = card(tmp, "reinstalled", folder=fixed, packed=old)
        pm_fix(c)
        check("a new pylibs.zip over a fixed folder: fixed", (unpacked(c, tmp) / MEMBER).read_bytes() == fixed)

        for name, kw in (("another release", {"version": "2026.12.16-1557"}), ("no version file", {"version": None})):
            c = card(tmp, name.replace(" ", "-"), folder=old, **kw)
            n = pm_fix(c)
            check("%s: left alone" % name, n == 0 and (c / "PortMaster" / MEMBER).read_bytes() == old)
        mine = old + b"# mine\n"
        c = card(tmp, "changed", folder=mine, packed=mine)
        pm_fix(c)
        check("an info.py somebody changed: left alone", (c / "PortMaster" / MEMBER).read_bytes() == mine
              and (unpacked(c, tmp) / MEMBER).read_bytes() == mine)
        left = [p for p in tmp.rglob("*.zyperos")]
        check("no half-made file left", not left, left)

    if fails:
        print("check-pmfix: %d failure(s)" % fails)
        return 1
    print("check-pmfix: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
