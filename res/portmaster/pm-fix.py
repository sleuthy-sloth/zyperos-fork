#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""pm-fix: PortMaster's own fix for a port.json that stops it starting, put
into the stable release that does not have it yet.

    python3 -I pm-fix.py /mnt/SDCARD/Roms/Ports/PortMaster

PortMaster 2026.06.23-0015, the stable release, reads the port.json of every
port on the card as it starts. One of version 3 or older that leaves out
"attr.runtime" ends it there (KeyError: 'runtime', harbourmaster/info.py
line 156), and so does one whose "attr" is no object or whose "version" is no
number. A reinstall keeps the ports, so it ends there again.

PortMaster's team fixed it on 2026-10-22 (PortMaster-GUI 3de7e302c), which is
in its beta releases. harbourmaster-info.py, beside this file, is that file
as release 2026.12.16-1557 has it, unchanged. It takes the place of the
stable release's info.py, and of nothing else: a file whose SHA-256 is not
that release's (a later PortMaster's, one somebody changed) stays as it is.

PortMaster ships its modules in pylibs.zip, which its first start unpacks
into pylibs/ and removes, so the zip is looked into too: the fixed file is
added to a copy of it under the same name, where Python's zipfile, which
PortMaster unpacks it with, takes the last one, and the copy is moved over it.

launch.sh runs this before PortMaster starts, while PortMaster/version says
that release. No port and no port.json is touched.
"""
import hashlib
import os
import shutil
import sys
import warnings
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
FIXED = os.path.join(HERE, "harbourmaster-info.py")
MEMBER = "pylibs/harbourmaster/info.py"
# harbourmaster/info.py of 2026.06.23-0015
BROKEN = "0ef2b86c908fedf8ec79b8ef012fd95b1da2870d5322b17a9998570a14f91603"


def broken(data):
    return hashlib.sha256(data).hexdigest() == BROKEN


def replace(path, write):
    """`write` fills a file beside `path`, which then takes its place whole."""
    tmp = path + ".zyperos"
    try:
        write(tmp)
        with open(tmp, "rb") as f:
            os.fsync(f.fileno())
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def fix_folder(pm):
    path = os.path.join(pm, MEMBER)
    if not os.path.isfile(path):
        return False
    with open(path, "rb") as f:
        if not broken(f.read()):
            return False
    replace(path, lambda tmp: shutil.copyfile(FIXED, tmp))
    return True


def fix_zip(pm):
    path = os.path.join(pm, "pylibs.zip")
    if not os.path.isfile(path):
        return False
    with zipfile.ZipFile(path) as z:
        if MEMBER not in z.namelist() or not broken(z.read(MEMBER)):
            return False

    def write(tmp):
        shutil.copyfile(path, tmp)
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)    # the name twice, as meant
            with zipfile.ZipFile(tmp, "a", zipfile.ZIP_DEFLATED) as z:
                z.write(FIXED, MEMBER)

    replace(path, write)
    return True


def main():
    pm = sys.argv[1]
    done = [name for name, fix in (("pylibs", fix_folder), ("pylibs.zip", fix_zip)) if fix(pm)]
    if done:
        print("PortMaster: its own fix for an incomplete port.json put into " + " and ".join(done))


if __name__ == "__main__":
    main()
