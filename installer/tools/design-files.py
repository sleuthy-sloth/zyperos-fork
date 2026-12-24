#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Puts into ui/ the files the installer's page takes from the rest of the
repository, before every build. None of them is kept in git (.gitignore):
each one has a single home elsewhere, and this copies it from there.

    ui/fonts/menu.ttf, title.ttf, OFL.txt   Lexend, from design/fonts
    ui/zyper.svg, zyper-wrong.svg, zyper-land.svg, mark.svg, mark-light.svg
                                            Zyper and the lettering, from res/web
                                            (design/tools/genzyper.py writes them there)
    ui/3d/                                  the site's 3D handhelds: site/pixel2.js (the
                                            renderer), site/devices.json (each handheld's
                                            model, poster, frame and light), each model's
                                            .glb and poster from design/handhelds/models,
                                            and the ZyperOS screen the site puts on each
                                            model first (res/readme/<captures>/systems.png,
                                            as mk/site_devices.py copies it to the site's
                                            img/), in the site's own layout

Only the handhelds the installer knows (app.js's DEVICES) go into ui/3d.

    python3 tools/design-files.py            copies them, and removes from ui/fonts and
                                             ui/3d what the list no longer has
    python3 tools/design-files.py --check    says which source is missing, and fails;
                                             copies nothing
    python3 tools/design-files.py --three DIR
                                             copies three.js from DIR (an npm package's
                                             node_modules/three) into ui/vendor/three: the
                                             files site/pixel2.js imports (that one is kept
                                             in git)

Tauri runs it before `tauri dev` and `tauri build` (src-tauri/tauri.conf.json),
tools/release.sh before its builds (its Docker ones see only this folder), and
CI before the tests. A file that is already the same is left alone, so a
build that has them all changes nothing.

Python's standard library only.
"""
from pathlib import Path
import argparse
import filecmp
import json
import re
import shutil
import sys

INSTALLER = Path(__file__).resolve().parent.parent
REPO = INSTALLER.parent
UI = INSTALLER / 'ui'
SITE = REPO / 'site'
MODELS = REPO / 'design' / 'handhelds'
READMES = REPO / 'res' / 'readme'
THREE = UI / 'vendor' / 'three'
# The files the page takes as they are: its place in ui/, and its home
PLAIN = {
    'fonts/menu.ttf': REPO / 'design' / 'fonts' / 'menu.ttf',
    'fonts/title.ttf': REPO / 'design' / 'fonts' / 'title.ttf',
    'fonts/OFL.txt': REPO / 'design' / 'fonts' / 'OFL.txt',
    'zyper.svg': REPO / 'res' / 'web' / 'zyper.svg',
    'zyper-wrong.svg': REPO / 'res' / 'web' / 'zyper-wrong.svg',
    'zyper-land.svg': REPO / 'res' / 'web' / 'zyper-land.svg',
    'mark.svg': REPO / 'res' / 'web' / 'mark.svg',
    'mark-light.svg': REPO / 'res' / 'web' / 'mark-light.svg',
}
# The folders this fills alone: anything else in them goes
OWNED = ('fonts', '3d')
# The files site/pixel2.js needs from three.js, by their place in its package
# (r186 on ships no .min.js: the module and its core as they are)
THREE_FILES = ['LICENSE', 'package.json', 'build/three.module.js', 'build/three.core.js',
               'examples/jsm/loaders/GLTFLoader.js', 'examples/jsm/utils/BufferGeometryUtils.js',
               'examples/jsm/utils/SkeletonUtils.js', 'examples/jsm/environments/RoomEnvironment.js']


def fail(msg):
    print(f'design-files: {msg}', file=sys.stderr)
    sys.exit(1)


def installer_devices():
    """app.js's DEVICES ids: the handhelds the installer knows"""
    js = (UI / 'app.js').read_text()
    m = re.search(r'/\* devices \*/(.*?)/\* /devices \*/', js, re.S)
    if not m:
        fail("ui/app.js has no /* devices */ list")
    return [d['id'] for d in json.loads(m.group(1))]


def files():
    """Each file this puts in ui/: its place there, and where it comes from"""
    want = dict(PLAIN)
    want['3d/pixel2.js'] = SITE / 'pixel2.js'
    want['3d/devices.json'] = SITE / 'devices.json'
    known = installer_devices()
    for d in json.loads((SITE / 'devices.json').read_text())['devices']:
        if d['id'] not in known:
            continue
        # models/<id>.glb on the site, as in design/handhelds
        for key in ('glb', 'poster'):
            want['3d/' + d['model'][key]] = MODELS / d['model'][key]
        # The site's first screen on it (site/landing.js, shot()): its own
        # capture, or its swap for that screen, or the page's own
        name = d.get('swap', {}).get('systems', 'systems')
        sub = f"{d['captures']}/" if d.get('captures') else ''
        want[f'3d/img/{sub}{name}.png'] = READMES / f'{sub}{name}.png'
    return want


def missing(want):
    return [f'{src.relative_to(REPO)} is missing (for ui/{k})' for k, src in sorted(want.items()) if not src.is_file()]


def check():
    want = files()
    bad = missing(want)
    for line in bad:
        print(f'design-files: {line}', file=sys.stderr)
    if bad:
        sys.exit(1)
    print(f'design-files: the {len(want)} files the page takes are all there')


def copy():
    want = files()
    bad = missing(want)
    if bad:
        for line in bad:
            print(f'design-files: {line}', file=sys.stderr)
        sys.exit(1)
    n = 0
    for k, src in want.items():
        dest = UI / k
        if dest.is_file() and filecmp.cmp(src, dest, shallow=False):
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
        n += 1
    for top in OWNED:
        root = UI / top
        if not root.is_dir():
            continue
        for p in list(root.rglob('*')):
            if p.is_file() and p.relative_to(UI).as_posix() not in want:
                p.unlink()
        for d in sorted((p for p in root.rglob('*') if p.is_dir()), reverse=True):
            if not any(d.iterdir()):
                d.rmdir()
    print(f'design-files: {len(want)} files in ui/, {n} copied')


def three(src):
    src = Path(src)
    pkg = json.loads((src / 'package.json').read_text())
    if pkg.get('name') != 'three':
        fail(f'{src} is not three.js')
    # Every file there before the old copy goes, so a version that lacks
    # one leaves ui/vendor/three as it was
    for f in THREE_FILES:
        if not (src / f).is_file():
            fail(f'{src / f} is missing')
    if THREE.is_dir():
        shutil.rmtree(THREE)
    for f in THREE_FILES:
        (THREE / f).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src / f, THREE / f)
    print(f"design-files: three.js {pkg['version']} copied to ui/vendor/three")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true', help='say which source is missing, copy nothing')
    ap.add_argument('--three', metavar='DIR', help='copy three.js from DIR into ui/vendor/three')
    a = ap.parse_args()
    if a.three:
        three(a.three)
    elif a.check:
        check()
    else:
        copy()


if __name__ == '__main__':
    main()
