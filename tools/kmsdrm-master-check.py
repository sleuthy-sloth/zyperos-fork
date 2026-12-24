#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game made while its splash still holds the display gets it afterwards.

    python3 tools/kmsdrm-master-check.py

SDL's KMSDRM driver asked to be DRM master once, as it made its window. Most
of PortMaster's GameMaker ports show a picture first (tools/splash, an SDL
program, in the background), so the game's window was often made while that
picture held the display: refused, never asked again, every swap ended at
"Could not set videomode on CRTC." and the game played unseen (Devolver
Bootleg, Shovel Knight Pocket Dungeon, the Pixel 2's 1.1.2).

plastron's board/zyperos/patches/sdl2/0005 asks for it where the first
frame's mode is set. From the patch alone, no SDL source and no build of it:
  - each hunk holds as many lines as its header says;
  - both swaps, the plain one and the turned one (SDL_kmsdrmrotate.c), set
    their first frame's mode through KMSDRM_SetFirstFrame, and the plain one
    gives a refused frame's buffer back, so the next swap is a first one;
  - KMSDRM_SetFirstFrame, cut out and run over a stand-in for the kernel's
    rule (one master at a time, and only it sets a mode), fails while the
    splash holds the display and works at the first frame after it; without
    its drmSetMaster, as SDL had it, it never does;
  - every handheld's image with SDL2's KMSDRM (its flavor's defconfig and
    fragments), and the 32-bit libraries' build, takes board/zyperos/patches.
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BR = os.path.join(ROOT, "plastron", "buildroot")
PATCH = os.path.join(BR, "board", "zyperos", "patches", "sdl2",
                     "0005-kmsdrm-ask-for-the-display-as-the-first-frame-goes-up.patch")
KMS = "src/video/kmsdrm/"

HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#define _THIS SDL_VideoDevice *_this
typedef struct { void *driverdata; } SDL_VideoDevice;
typedef struct { int drm_fd; } SDL_VideoData;
typedef struct { uint32_t crtc_id; } Crtc;
typedef struct { uint32_t connector_id; } Connector;
typedef struct { Crtc *crtc; Connector *connector; int mode; } SDL_DisplayData;
/* The kernel's rule: one master at a time, and only it sets a mode */
static int master;              /* the file that holds the display, 0 for none */
static uint32_t shown;
static int KMSDRM_drmSetMaster(int fd)
{
    if (master && master != fd) return -1;
    master = fd;
    return 0;
}
static int KMSDRM_drmModeSetCrtc(int fd, uint32_t crtc, uint32_t fb, uint32_t x, uint32_t y,
                                 uint32_t *conn, int n, int *mode)
{
    (void)crtc; (void)x; (void)y; (void)conn; (void)n; (void)mode;
    if (master != fd) return -13;
    shown = fb;
    return 0;
}
%s
int main(void)
{
    enum { SPLASH = 3, GAME = 4 };
    Crtc crtc = { 1 };
    Connector conn = { 2 };
    SDL_VideoData vid = { GAME };
    SDL_VideoDevice dev = { &vid };
    SDL_DisplayData disp = { &crtc, &conn, 0 };
    uint32_t frame;

    (void)KMSDRM_drmSetMaster;
    master = SPLASH;            /* the window was made now, and was refused */
    for (frame = 1; frame <= 3; frame++)
        if (KMSDRM_SetFirstFrame(&dev, &disp, frame) == 0 || shown) {
            puts("the display was taken from the splash");
            return 1;
        }
    master = 0;                 /* the splash ends */
    if (KMSDRM_SetFirstFrame(&dev, &disp, frame) != 0 || shown != frame) {
        puts("the splash gone, the game is still refused the display");
        return 2;
    }
    return 0;
}
"""

failures = []


def fail(msg):
    failures.append(msg)
    print("  FAIL: " + msg)


def files(patch):
    """{path: (added lines, removed lines)}, each hunk's counts held to its header"""
    out, path, lines, i = {}, None, patch.split("\n"), 0
    while i < len(lines):
        if lines[i].startswith("+++ b/"):
            path = lines[i][6:].split("\t")[0]
            out[path] = ([], [])
        m = re.match(r"@@ -\d+(?:,(\d+))? \+\d+(?:,(\d+))? @@", lines[i])
        i += 1
        if not m:
            continue
        old, new = (int(n) if n else 1 for n in m.groups())
        while old > 0 or new > 0:
            line = lines[i] if i < len(lines) else "?"
            if line[:1] not in (" ", "+", "-"):
                fail("%s: a hunk shorter than its header says; the patch would not apply" % path)
                break
            old -= line[0] != "+"
            new -= line[0] != "-"
            if line[0] != " ":
                out[path][line[0] == "-"].append(line[1:])
            i += 1
        else:
            if old or new:
                fail("%s: a hunk that does not end where its header says" % path)
    return out


def images():
    """Each handheld's flavor and the 32-bit libraries' build: (name, its config files in order)"""
    out = [("lib32_defconfig", ["configs/lib32_defconfig"])]
    for path in sorted(glob.glob(os.path.join(BR, "board", "*", "*.flavor"))):
        with open(path) as f:
            facts = dict(line.rstrip("\n").split("=", 1) for line in f if re.match(r"[A-Z_0-9]+=", line))
        if facts.get("DEVICE") and facts.get("DEFCONFIG"):
            out.append((os.path.basename(path), ["configs/" + facts["DEFCONFIG"]]
                        + ["board/" + x for x in facts.get("FRAGMENTS", "").split()]))
    return out


def run(code):
    with tempfile.TemporaryDirectory() as d:
        src, exe = os.path.join(d, "t.c"), os.path.join(d, "t")
        with open(src, "w") as f:
            f.write(HARNESS % code)
        cc = subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-o", exe, src],
                            capture_output=True, text=True)
        if cc.returncode:
            return -1, cc.stderr
        r = subprocess.run([exe], capture_output=True, text=True)
        return r.returncode, r.stdout.strip()


def main():
    with open(PATCH) as f:
        changed = files(f.read())
    for name in ("SDL_kmsdrmopengles.c", "SDL_kmsdrmrotate.c"):
        added, removed = ("\n".join(x) for x in changed.get(KMS + name, ([], [])))
        if "KMSDRM_SetFirstFrame(" not in added or "KMSDRM_drmModeSetCrtc(" not in removed:
            fail("%s does not set its first frame's mode through KMSDRM_SetFirstFrame" % name)
        if "KMSDRM_drmModeSetCrtc(" in added:
            fail("%s sets a mode without asking for the display" % name)
        if name == "SDL_kmsdrmopengles.c" and not (
                "KMSDRM_gbm_surface_release_buffer(windata->gs, windata->next_bo);" in added
                and "windata->next_bo = NULL;" in added):
            fail("%s keeps a refused frame's buffer: the next swap is then a page flip on a "
                 "display whose mode was never set" % name)
    added = "\n".join(changed.get(KMS + "SDL_kmsdrmvideo.c", ([], []))[0]) + "\n"
    m = re.search(r"^int KMSDRM_SetFirstFrame\(.*?\)\n\{\n.*?(?:^\}\n|\Z)", added, re.M | re.S)
    if not m:
        fail("no KMSDRM_SetFirstFrame in SDL_kmsdrmvideo.c")
    else:
        # diff may give the closing brace to the function before it
        code = m.group(0) if m.group(0).endswith("\n}\n") else m.group(0) + "}\n"
        status, said = run(code)
        if status:
            fail("KMSDRM_SetFirstFrame: " + (said or "exit %d" % status))
        else:
            print("  ok: refused while the splash holds the display, given at the first frame after")
        before = code.replace("    KMSDRM_drmSetMaster(viddata->drm_fd);\n", "")
        if before == code or run(before)[0] != 2:
            fail("without its drmSetMaster, as SDL had it, the stand-in does not show the fault")
        else:
            print("  ok: as SDL had it, refused for good (1.1.2)")
    n = 0
    for name, parts in images():
        conf = ""
        for part in parts:
            with open(os.path.join(BR, part)) as f:
                conf += f.read()
        if "BR2_PACKAGE_SDL2_KMSDRM=y" not in conf:
            continue
        n += 1
        dirs = re.findall(r'^BR2_GLOBAL_PATCH_DIR="([^"]*)"', conf, re.M)
        if not dirs or "/board/zyperos/patches" not in dirs[-1]:
            fail("%s has SDL2's KMSDRM and does not take board/zyperos/patches" % name)
    if not n:
        fail("no image has SDL2's KMSDRM")
    if failures:
        print("check-kmsdrm-master: %d failed" % len(failures))
        return 1
    print("check-kmsdrm-master: ok (%d images' SDL2)" % n)
    return 0


if __name__ == "__main__":
    sys.exit(main())
