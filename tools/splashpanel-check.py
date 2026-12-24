#!/usr/bin/env python3
"""make check-splash-panel, the files half: each image's card carries the
boot pictures of every panel it runs.

An image runs its own handheld and the ones config/handhelds says it carries
(the R36S's card runs the R36S Plus). plastron's splash takes the pictures in
/usr/share/splash/<w>x<h>/ when the panel comes up at that mode
(package/splash/src/paneldir.h, tools/splashpanel-check.c), so a carried
handheld whose panel is another size than its image's own needs:

- its size in the image's board config, BR2_PACKAGE_SPLASH_PANELS, which
  splash.mk installs (and no size there that no handheld of the image has);
- that folder in package/splash, beside the image's own pictures, with
  Salt & Pepper's and Beard's frames at exactly that size ("TSPY", the
  header splash.c reads: frames of another size do not animate), and the
  first start's line in every language the image's own has, each one's
  rect and bar inside the panel as splash.c's copy_start wants them;
- splash.c choosing the folder from the mode before it opens the frames.
"""
import os
import re
import struct
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from handhelds import images, rows  # noqa: E402

PLASTRON = os.path.join(ROOT, "plastron", "buildroot")
PACKAGE = os.path.join(PLASTRON, "package", "splash")
bad = []
said = []


def panel_of(dev):
    """A handheld's panel as the splash's mode reads it: its profile's,
    turned (the Pixel 2's panel scans 480x640 and its frames are turned
    ahead of time; the size here is the one its folder would be named)"""
    with open(os.path.join(ROOT, "src", "device", "%s_profile.c" % dev), encoding="utf-8") as f:
        m = re.search(r"\.panel_w\s*=\s*(\d+),\s*\.panel_h\s*=\s*(\d+),\s*\.turn\s*=\s*(\d+)", f.read())
    if not m:
        bad.append("src/device/%s_profile.c: no .panel_w, .panel_h and .turn to read its panel from" % dev)
        return None
    w, h, turn = (int(g) for g in m.groups())
    return "%dx%d" % ((h, w) if turn % 180 else (w, h))


def board_config(image):
    """BR2_PACKAGE_SPLASH_* of the image's board fragment, or None"""
    path = os.path.join(PLASTRON, "board", image, "%s.config" % image)
    if not os.path.isfile(path):
        return None
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r'^BR2_PACKAGE_SPLASH_(\w+)="(.*)"$', line.strip())
            if m:
                out[m.group(1)] = m.group(2)
    return out


def slow_default():
    """BR2_PACKAGE_SPLASH_SLOW's default in package/splash/Config.in, for a
    board that does not set it"""
    with open(os.path.join(PACKAGE, "Config.in"), encoding="utf-8") as f:
        m = re.search(r'config BR2_PACKAGE_SPLASH_SLOW\n(?:\t[^\n]*\n)*?\tdefault "([^"]*)"', f.read())
    return m.group(1) if m else ""


def frames(path, size):
    w, h = (int(v) for v in size.split("x"))
    rel = os.path.relpath(path, ROOT)
    try:
        data = open(path, "rb").read()
    except OSError:
        bad.append("%s: missing" % rel)
        return
    if len(data) < 16 or data[:4] != b"TSPY":
        bad.append("%s: not splash.c's frames (TSPY)" % rel)
        return
    fw, fh, count, fps, loop = struct.unpack("<HHHHH", data[4:14])
    if (fw, fh) != (w, h):
        bad.append("%s: %dx%d frames in the %s folder: splash.c shows the plain ground for frames that are"
                   " not the mode's size" % (rel, fw, fh, size))
    if not count or not fps or loop > count or 16 + 4 * (count + 1) > len(data):
        bad.append("%s: %d frames at %d a second, the loop from %d: not a whole animation" % (rel, count, fps, loop))


def first_start(path, size):
    w, h = (int(v) for v in size.split("x"))
    rel = os.path.relpath(path, ROOT)
    data = open(path, "rb").read()
    if len(data) < 24 or data[:4] != b"TSPC":
        bad.append("%s: not splash.c's first start (TSPC)" % rel)
        return
    x, y, rw, rh, bx0, bx1, by0, by1, pics, _ = struct.unpack("<10H", data[4:24])
    if pics < 3 or x + rw > w or y + rh > h or bx1 > rw or by1 > rh or bx0 >= bx1 or by0 >= by1:
        bad.append("%s: rect %d,%d %dx%d, bar %d-%d x %d-%d, %d pictures: splash.c's copy_start refuses it on a"
                   " %s panel" % (rel, x, y, rw, rh, bx0, bx1, by0, by1, pics, size))


def main():
    for image in images():
        own = panel_of(image)
        need = []
        for dev, img in rows():
            if img == image and dev != image:
                p = panel_of(dev)
                if p and p != own and p not in need:
                    need.append(p)
        cfg = board_config(image)
        if cfg is None:
            if need:
                bad.append("%s carries %s, but plastron has no board/%s/%s.config to list them in"
                           " (BR2_PACKAGE_SPLASH_PANELS)" % (image, " ".join(need), image, image))
            continue
        have = cfg.get("PANELS", "").split()
        if have != need:
            bad.append("plastron/buildroot/board/%s/%s.config: BR2_PACKAGE_SPLASH_PANELS=\"%s\"; the panels its card"
                       " runs other than its own %s are \"%s\"" % (image, image, " ".join(have), own, " ".join(need)))
        art = os.path.join(PACKAGE, cfg.get("PICTURES", ""))
        own_first = sorted(n for n in os.listdir(art) if n.startswith("first-start") and n.endswith(".bin"))
        for size in need:
            folder = os.path.join(art, size)
            if not os.path.isdir(folder):
                bad.append("%s: missing; plastron/scripts/make-splash-frames.py makes it"
                           % os.path.relpath(folder, ROOT))
                continue
            frames(os.path.join(folder, "frames.bin"), size)
            frames(os.path.join(folder, "frames-light.bin"), size)
            firsts = sorted(n for n in os.listdir(folder) if n.startswith("first-start") and n.endswith(".bin"))
            if firsts != own_first:
                bad.append("%s: first start pictures %s; the image's own has %s"
                           % (os.path.relpath(folder, ROOT), " ".join(firsts) or "none", " ".join(own_first)))
            for name in firsts:
                first_start(os.path.join(folder, name), size)
            # its slow start's lines at its scale, in every language the
            # image's own has (design/tools/genbootslow.py), which splash.mk puts in
            # the folder's slow/
            slow = os.path.join(PACKAGE, "slow", size)
            own_slow = os.path.join(PACKAGE, "slow", cfg.get("SLOW", slow_default()))
            got = sorted(os.listdir(slow)) if os.path.isdir(slow) else []
            want = sorted(os.listdir(own_slow)) if os.path.isdir(own_slow) else []
            if not got or got != want:
                bad.append("%s: %s; the image's own lines (%s) have %s: design/tools/genbootslow.py makes them"
                           % (os.path.relpath(slow, ROOT), " ".join(got) or "missing",
                              os.path.relpath(own_slow, ROOT), " ".join(want)))
            said.append("%s runs %s too: %s (%d first start pictures) and %s (%d files)"
                        % (image, size, os.path.relpath(folder, ROOT), len(firsts), os.path.relpath(slow, ROOT),
                           len(got)))

    # splash.c takes the folder from the mode, before it opens the frames
    with open(os.path.join(PACKAGE, "src", "splash.c"), encoding="utf-8") as f:
        src = f.read()
    at_main = src.find("int main(")
    at_mode = src.find("conn->modes[0]", at_main)
    at_dir = src.find("splash_panel_dir(", at_main)
    at_open = src.find("frames_open()", at_main)
    if not (0 <= at_main < at_mode < at_dir < at_open):
        bad.append("plastron/buildroot/package/splash/src/splash.c: main must read the mode, then take its folder"
                   " (splash_panel_dir), then open the frames")
    if re.search(r'"/usr/share/splash/(frames|first-start)', src):
        bad.append("plastron/buildroot/package/splash/src/splash.c: a frames or first start path written whole;"
                   " they come from the panel's folder (paneldir.h)")
    if "slowio_load(&slow, slow_dir," not in src or 'snprintf(slow_dir, sizeof slow_dir, "%s/slow", dir);' not in src:
        bad.append("plastron/buildroot/package/splash/src/splash.c: the slow start's lines must come from the"
                   " panel's folder's slow/ (slowio_load with slow_dir)")
    with open(os.path.join(PACKAGE, "splash.mk"), encoding="utf-8") as f:
        mk = f.read()
    if "$(SPLASH_PKGDIR)/slow/$(p)/*.bin $(TARGET_DIR)/usr/share/splash/$(p)/slow/" not in mk:
        bad.append("plastron/buildroot/package/splash/splash.mk: each panel's slow/<size> lines into its folder's"
                   " slow/ (SPLASH_PANELS)")

    for line in bad:
        print("FAIL " + line)
    if bad:
        sys.exit("check-splash-panel: %d problem%s" % (len(bad), "" if len(bad) == 1 else "s"))
    for line in said:
        print("check-splash-panel: " + line)
    print("check-splash-panel: every image's card carries the boot pictures of each panel it runs")


if __name__ == "__main__":
    main()
