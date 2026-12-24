#!/usr/bin/env python3
"""make check-release-labels: the names GitHub shows for a release's files
(tools/release-labels.py). An asset's label is shown in place of its file
name, which stays, so every ZyperOS Installer, the site and the Board's
count still find the files by name.

On v1.1.2's files: each ZyperOS Installer says it is where to start; each
card image says which handhelds it is for, and that it is written only
through ZyperOS Installer, but the GKD Pixel 2's, which any disk image
writer writes; nothing else gets a label. A made-up handheld with closed
files gets the Installer's line; every label is under 100 characters.
Python's standard library only.
"""
import copy
import importlib.util
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("release_labels", ROOT / "tools/release-labels.py")
rl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rl)
fails = 0


def check(ok, what):
    global fails
    print(("  ok   " if ok else "  FAIL ") + what)
    fails += not ok


DEVS = ["brick", "g350", "pixel2", "r36s", "rg35xxsp", "smartpro", "smartpros"]
NAMES = (["latest.json", "SHA256SUMS"] + [f"ZyperOS-{d}-{k}.txt" for d in DEVS for k in ("system", "update")]
         + ["ZyperOS-Installer-1.1.2-" + x for x in ("amd64.deb", "Android.apk", "macOS-update.tar.gz",
            "macOS-update.tar.gz.sig", "macOS.zip", "Windows.exe", "Windows.exe.sig", "x86_64.rpm")]
         + [f"ZyperOS-v1.1.2-{d}{x}" for d in DEVS for x in ("-sources.tar", "-system.zpk", "-update.zpk", ".img.xz")]
         + ["ZyperOS-v1.1.2-qemu.tar.xz", "ZyperOS-v1.1.2-qemu-sources.tar"])
data = json.loads((ROOT / "android/app/src/main/assets/installer-data.json").read_text(encoding="utf-8"))
got = rl.labels("1.1.2", NAMES, data)
want = {
    "ZyperOS-Installer-1.1.2-Windows.exe": "ZyperOS Installer for Windows (start here)",
    "ZyperOS-Installer-1.1.2-macOS.zip": "ZyperOS Installer for macOS (start here)",
    "ZyperOS-Installer-1.1.2-amd64.deb": "ZyperOS Installer for Debian and Ubuntu (start here)",
    "ZyperOS-Installer-1.1.2-x86_64.rpm": "ZyperOS Installer for Fedora (start here)",
    "ZyperOS-Installer-1.1.2-Android.apk": "ZyperOS Installer for Android phones (start here)",
    "ZyperOS-v1.1.2-brick.img.xz": "TrimUI Brick and TrimUI Brick Pro card image: only through ZyperOS Installer",
    "ZyperOS-v1.1.2-smartpro.img.xz": "TrimUI Smart Pro card image: only through ZyperOS Installer",
    "ZyperOS-v1.1.2-smartpros.img.xz": "TrimUI Smart Pro S card image: only through ZyperOS Installer",
    "ZyperOS-v1.1.2-r36s.img.xz": "R36S and Powkiddy RGB20S card image: only through ZyperOS Installer",
    "ZyperOS-v1.1.2-g350.img.xz": "BatleXP G350 card image: only through ZyperOS Installer",
    "ZyperOS-v1.1.2-rg35xxsp.img.xz": "Anbernic RG35XX SP card image: only through ZyperOS Installer",
    "ZyperOS-v1.1.2-pixel2.img.xz": "GKD Pixel 2 card image (any disk image writer)",
}
for name, label in want.items():
    check(got.get(name) == label, f"{name}: {got.get(name)!r}")
others = [n for n in NAMES if n not in want and n in got]
check(not others, "nothing else labelled" + (": " + ", ".join(others) if others else ""))
fake = copy.deepcopy(data)
fake["handhelds"].append({"id": "newone", "name": "New One", "closed": True, "boards": False, "carried_by": ""})
check(rl.labels("1.2.0", ["ZyperOS-v1.2.0-newone.img.xz"], fake) ==
      {"ZyperOS-v1.2.0-newone.img.xz": "New One card image: only through ZyperOS Installer"},
      "a new handheld with closed files: the Installer's line")
check(all(len(v) < 100 for v in got.values()), "every label under 100 characters")
table = rl.which_file("1.1.2", data)
check(table.startswith("## Which file?\n") and "| A computer | **ZyperOS Installer**: `ZyperOS-Installer-1.1.2-Windows.exe`" in table
      and "| An Android phone and a USB card reader | `ZyperOS-Installer-1.1.2-Android.apk` |" in table
      and "| A GKD Pixel 2 and your own disk image writer | `ZyperOS-v1.1.2-pixel2.img.xz` |" in table,
      "the release's Which file? table: a computer, a phone, the Pixel 2")
anyone = copy.deepcopy(data)
anyone["handhelds"].append({"id": "plain", "name": "Plain One", "closed": False, "boards": False, "carried_by": ""})
check("| A GKD Pixel 2 or a Plain One and your own disk image writer | `ZyperOS-v1.2.0-pixel2.img.xz` or `ZyperOS-v1.2.0-plain.img.xz` |"
      in rl.which_file("1.2.0", anyone), "a new handheld any writer writes joins the Pixel 2's row")
print("check-release-labels: " + ("%d failed" % fails if fails else "all passed"))
sys.exit(1 if fails else 0)
