#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check-pmdevice: PortMaster is told the handheld that runs.

    python3 -I tools/pmdevice-check.py FACTS [--root DIR]

FACTS is build-native/pmdevice-facts (tools/pmdevice-facts.c): each
handheld's id, image, name, screen as a port draws on it and sticks, from its
profile. For each one, ZyperOS's control.txt (res/portmaster/control.txt) is
sourced with bash as PortMaster.sh and every port source it, with its image's
file (sd/<image>/portmaster.txt) as the card's ZyperOS/portmaster/device.txt
and a kernel line as the boot writes it (zyperos.handheld=ID last, for a
handheld its image carries). Paths are moved into a folder of its own; a
stand-in device_info.txt makes guesses that are all wrong, as PortMaster's
own does on a system it does not know. Then:

- DEVICE_NAME, DISPLAY_WIDTH and DISPLAY_HEIGHT, the aspect, ANALOG_STICKS
  (and get_controls' ANALOGSTICKS) and DEVICE_CAPABILITIES' screen and stick
  words are the handheld's own, not its image's;
- $HOME/.config/.DEVICE, where PortMaster's GUI reads a system's device
  name, holds PortMaster's own name for the handheld where PortMaster's
  device list has it (PM_LIST, PM_IS below), whose row there has the
  handheld's screen and sticks; it is there before device_info.txt runs; it
  is absent for a handheld PortMaster's list lacks; and a file another
  handheld left is put right either way;
- a kernel line with no zyperos.handheld=, an empty one, one inside another
  word, or another image's handheld gives the image's own handheld, as the
  launcher wears its profile (src/profile.c);
- plastron's ports post-build (board/zyperos/ports-post-build.sh), run on
  Buildroot's os-release, leaves one OS_NAME line that os-release(5),
  PortMaster's stable GUI and its stable device_info.txt all read as
  ZyperOS.

A handheld whose image runs no ports (no HAS_PORTS=1 in its image's
sd/<image>/device.sh, the RG35XX SP's today) has no portmaster.txt and is not
held to any of this, as check-portlibs does not hold its image to the list.

Nothing runs on a device and nothing is downloaded.
"""
import argparse
import os
import pathlib
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

# PortMaster's device list as its stable release has it, which its
# installers and res/portmaster/pm-install.py install: PortMaster-GUI
# 2026.06.23-0015, PortMaster/pylibs/harbourmaster/hardware.py, HW_INFO (the
# id, its resolution and its analogsticks; MIT). Its GUI takes a handheld's
# screen and sticks from the row its id names, and from no other place.
PM_LIST = {
    'trimui-brick':     (1024, 768, 0),
    'trimui-smart-pro': (1280, 720, 2),
    'gkd-pixel2':       (640, 480, 0),
    'r36s':             (640, 480, 2),
    'rgb20s':           (640, 480, 2),
}
# Which handheld each of them is (the same file's DEVICES: "TrimUI Brick",
# "TrimUI Smart Pro", "GKD Pixel 2", "R36S Retro Handheld", "Powkiddy
# RGB20S"). A handheld not here has no row in PortMaster's list.
PM_IS = {
    'brick':    'trimui-brick',
    'smartpro': 'trimui-smart-pro',
    'pixel2':   'gkd-pixel2',
    'r36s':     'r36s',
    'rgb20s':   'rgb20s',
}

# A kernel line as the boot writes it, before zyperos.handheld=
LINE = 'console=ttyS0,115200 root=/dev/mmcblk0p5 ro rootwait zyperos.slot=a zyperos.trial=0'

# PortMaster's device_info.txt, standing in: what it found in the board file
# when it ran, and every fact it gives wrong
DEVICE_INFO = '''\
if [ -f "$HOME/.config/.DEVICE" ]; then cat "$HOME/.config/.DEVICE" > "$PMCHECK_SAW"; else echo - > "$PMCHECK_SAW"; fi
DEVICE_INFO_VERSION="0.0.0"
DEVICE_NAME="sun50iw10"
DEVICE_CPU="Cortex-A53"
DEVICE_RAM=9
DISPLAY_WIDTH=1
DISPLAY_HEIGHT=1
ASPECT_X=1
ASPECT_Y=1
ANALOG_STICKS=9
DEVICE_CAPABILITIES="aarch64 1x1 1:1 analog_0 analog_1 analog_9 lowres power"
'''

REPORT = '''source "$1"; get_controls
printf 'name=%s\\n' "$DEVICE_NAME"
printf 'width=%s\\n' "$DISPLAY_WIDTH"
printf 'height=%s\\n' "$DISPLAY_HEIGHT"
printf 'aspect=%s:%s\\n' "$ASPECT_X" "$ASPECT_Y"
printf 'sticks=%s\\n' "$ANALOG_STICKS"
printf 'analogsticks=%s\\n' "$ANALOGSTICKS"
printf 'caps=%s\\n' "$DEVICE_CAPABILITIES"
'''

fails = 0
oks = 0


def ok(msg):
    global oks
    oks += 1
    print('  ok   ' + msg)


def bad(msg):
    global fails
    fails += 1
    print('  FAIL ' + msg)


def control_copy(root, sandbox):
    """control.txt with its card paths moved into the sandbox, or None"""
    text = (root / 'res/portmaster/control.txt').read_text()
    moves = (
        ('source /mnt/SDCARD/ZyperOS/portmaster/device.txt',
         f'source {sandbox}/device.txt', True),
        ('source /mnt/SDCARD/ZyperOS/portmaster/port-runtimes.sh',
         f'source "{root}/res/portmaster/port-runtimes.sh"', True),
        ('controlfolder="/roms/ports/PortMaster"',
         f'controlfolder="{sandbox}/pm"', True),
        ('/proc/cmdline', f'{sandbox}/cmdline', False),
        ('/tmp/gamecontrollerdb.txt', f'{sandbox}/gamecontrollerdb.txt', False),
    )
    for old, new, once in moves:
        if once and text.count(old) != 1:
            bad(f'res/portmaster/control.txt has {text.count(old)} of "{old}", not one: this check must follow it')
            return None
        text = text.replace(old, new)
    return text


def run(root, bash, image, line, stale=None):
    """control.txt sourced for `image`'s file and kernel line `line`: its
    facts, the board file after it, and what device_info.txt saw"""
    with tempfile.TemporaryDirectory(prefix='pmdevice-') as t:
        sb = pathlib.Path(t)
        (sb / 'pm').mkdir()
        (sb / 'home').mkdir()
        (sb / 'pm/device_info.txt').write_text(DEVICE_INFO)
        (sb / 'pm/funcs.txt').write_text('')
        shutil.copyfile(root / 'sd' / image / 'portmaster.txt', sb / 'device.txt')
        (sb / 'cmdline').write_text(line + '\n')
        if stale is not None:
            (sb / 'home/.config').mkdir()
            (sb / 'home/.config/.DEVICE').write_text(stale + '\n')
        text = control_copy(root, sb)
        if text is None:
            return None
        (sb / 'control.txt').write_text(text)
        env = {'PATH': os.environ.get('PATH', '/usr/bin:/bin'), 'HOME': str(sb / 'home'),
               'PMCHECK_SAW': str(sb / 'saw'), 'LC_ALL': 'C'}
        r = subprocess.run([bash, '--noprofile', '--norc', '-c', REPORT, '_', str(sb / 'control.txt')],
                           env=env, capture_output=True, text=True, timeout=30)
        if r.returncode != 0:
            bad(f'{image} ({line}): bash stopped, {r.returncode}: {r.stderr.strip()[:300]}')
            return None
        got = dict(l.split('=', 1) for l in r.stdout.splitlines() if '=' in l)
        board = sb / 'home/.config/.DEVICE'
        got['board'] = board.read_text().strip() if board.exists() else '-'
        got['saw'] = (sb / 'saw').read_text().strip() if (sb / 'saw').exists() else '(device_info.txt did not run)'
        got['stderr'] = r.stderr.strip()
        return got


def facts_ok(hid, want, got, how):
    """the handheld's own facts in what control.txt left; True when all are"""
    name, w, h, sticks = want['name'], want['w'], want['h'], want['sticks']
    errs = []
    if got['name'] != name:
        errs.append(f'DEVICE_NAME "{got["name"]}", not "{name}"')
    if (got['width'], got['height']) != (str(w), str(h)):
        errs.append(f'the screen {got["width"]}x{got["height"]}, not {w}x{h}')
    try:
        ax, ay = (int(x) for x in got['aspect'].split(':'))
        if w * ay != h * ax:
            errs.append(f'the aspect {got["aspect"]}, not {w}x{h}\'s')
    except ValueError:
        errs.append(f'the aspect "{got["aspect"]}" is not two numbers')
    if got['sticks'] != str(sticks) or got['analogsticks'] != str(sticks):
        errs.append(f'ANALOG_STICKS {got["sticks"]} (get_controls\' {got["analogsticks"]}), not {sticks}')
    caps = got['caps'].split()
    want_caps = [f'{w}x{h}'] + [f'analog_{i}' for i in range(sticks + 1)]
    missing = [c for c in want_caps if c not in caps]
    extra = [c for c in caps if (c.startswith('analog_') and c not in want_caps)
             or (c[:1].isdigit() and 'x' in c and c != f'{w}x{h}')]
    if missing or extra:
        errs.append(f'DEVICE_CAPABILITIES "{got["caps"]}" (lacks {missing}, has {extra})')
    if errs:
        bad(f'{hid} {how}: ' + '; '.join(errs))
        return False
    return True


def board_ok(hid, got, how, stale):
    """PortMaster's GUI is told the handheld by PortMaster's own name, or
    nothing where its list has none; True when it is"""
    want = PM_IS.get(hid)
    left = f' (a file left with "{stale}" before)' if stale else ''
    if want:
        if got['board'] != want:
            told = 'nothing' if got['board'] == '-' else f'"{got["board"]}"'
            bad(f'{hid} {how}: $HOME/.config/.DEVICE says {told}{left}, not PortMaster\'s "{want}": its GUI '
                'then guesses the handheld from the device tree (the Brick\'s, sun50iw10, it takes for the Smart Pro)')
            return False
        if got['saw'] != want:
            bad(f'{hid} {how}: device_info.txt found "{got["saw"]}" in $HOME/.config/.DEVICE, not "{want}": '
                'the file is written after it runs')
            return False
    elif got['board'] != '-':
        bad(f'{hid} {how}: $HOME/.config/.DEVICE says "{got["board"]}"{left}, but PortMaster\'s list has no '
            'such handheld')
        return False
    return True


# Buildroot's os-release as its target-finalize writes it (NAME with no
# quotes), with an OS_NAME line from an older build, for the post-build
# script to replace
BUILDROOT_OS_RELEASE = """\
NAME=Buildroot
VERSION=2026.02.3
ID=buildroot
VERSION_ID=2026.02.3
PRETTY_NAME="Buildroot 2026.02.3"
OS_NAME=ZyperOS
"""


def os_release_ok(root, sh):
    """plastron's ports post-build gives the system's name as os-release(5)
    and PortMaster's stable release both read it"""
    with tempfile.TemporaryDirectory(prefix='pmdevice-osr-') as t:
        target = pathlib.Path(t)
        (target / 'bin').mkdir()
        (target / 'bin/bash').write_text('')
        (target / 'usr/lib').mkdir(parents=True)
        (target / 'usr/lib/os-release').write_text(BUILDROOT_OS_RELEASE)
        r = subprocess.run([sh, str(root / 'plastron/buildroot/board/zyperos/ports-post-build.sh'), t],
                           capture_output=True, text=True, timeout=30)
        if r.returncode != 0:
            bad(f'ports-post-build.sh stopped, {r.returncode}: {r.stderr.strip()[:300]}')
            return
        text = (target / 'usr/lib/os-release').read_text()
    lines = [l for l in text.splitlines() if l.startswith('OS_NAME=')]
    errs = []
    if len(lines) != 1:
        errs.append(f'{len(lines)} OS_NAME lines, not one')
    # os-release(5): a shell-like assignment, quotes taken off
    spec = {}
    for l in text.splitlines():
        if '=' in l and not l.startswith('#'):
            k, v = l.split('=', 1)
            spec[k] = ''.join(shlex.split(v)) if v else ''
    if spec.get('OS_NAME') != 'ZyperOS':
        errs.append(f'os-release(5) reads OS_NAME as "{spec.get("OS_NAME")}"')
    # PortMaster 2026.06.23-0015's GUI (harbourmaster/hardware.py,
    # new_device_info): ^KEY="VALUE"$ lines only, NAME/OS_NAME as its name,
    # the first one found; 'Unknown' with none
    gui = {}
    for k, v in re.findall(r'^([a-z0-9_]+)="([^"]+)"$', text, re.I | re.M):
        if k in ('NAME', 'VERSION', 'OS_NAME', 'OS_VERSION', 'HW_DEVICE', 'COREELEC_DEVICE'):
            gui.setdefault(k.rsplit('_', 1)[-1].lower(), v.strip())
    if gui.get('name', 'Unknown') != 'ZyperOS':
        errs.append(f'PortMaster\'s stable GUI names the system "{gui.get("name", "Unknown")}"')
    # Its device_info.txt: grep '^NAME=".*"', then grep '^OS_NAME=".*"',
    # each | cut -d'"' -f 2
    def grep_cut(key):
        for l in text.splitlines():
            if re.match(rf'^{key}=".*"', l):
                return l.split('"')[1]
        return ''
    cfw = grep_cut('NAME') or grep_cut('OS_NAME')
    if cfw != 'ZyperOS':
        errs.append(f'PortMaster\'s stable device_info.txt gives CFW_NAME "{cfw}"')
    if errs:
        bad('os-release after plastron\'s ports post-build: ' + '; '.join(errs))
    else:
        ok('os-release after plastron\'s ports post-build: OS_NAME="ZyperOS", one line, which os-release(5), '
           'PortMaster\'s stable GUI and its device_info.txt all read as ZyperOS')


def runs_ports(root, image):
    """Whether `image`'s card script runs ports: HAS_PORTS=1 on a line of
    its own in sd/<image>/device.sh, as check-portlibs and check-portkernel
    read it"""
    try:
        text = (root / 'sd' / image / 'device.sh').read_text()
    except OSError:
        return False
    return re.search(r'^HAS_PORTS=1(\s|$)', text, re.M) is not None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('facts')
    ap.add_argument('--root', default=str(pathlib.Path(__file__).resolve().parent.parent))
    a = ap.parse_args()
    root = pathlib.Path(a.root)
    bash = shutil.which('bash')
    if not bash:
        print('check-pmdevice: no bash on this computer')
        return 1

    r = subprocess.run([a.facts], capture_output=True, text=True)
    if r.returncode != 0 or not r.stdout.strip():
        print(f'check-pmdevice: {a.facts} gave no facts: {r.stderr.strip()}')
        return 1
    hh = {}
    for line in r.stdout.splitlines():
        hid, image, name, w, h, sticks = line.split('|')
        if not runs_ports(root, image):
            ok(f'{hid} runs no ports (sd/{image}/device.sh), so PortMaster is never told it')
            continue
        hh[hid] = {'image': image, 'name': name, 'w': int(w), 'h': int(h), 'sticks': int(sticks)}

    # The table above against the profiles: PortMaster's row for each
    # handheld it names has that handheld's screen and sticks
    for hid, pm in sorted(PM_IS.items()):
        if hid not in hh:
            bad(f'PM_IS names {hid}, which is no handheld (config/handhelds)')
        elif PM_LIST[pm] != (hh[hid]['w'], hh[hid]['h'], hh[hid]['sticks']):
            bad(f'{hid}: PortMaster\'s {pm} is {PM_LIST[pm]}, the profile {hh[hid]["w"]}, {hh[hid]["h"]}, '
                f'{hh[hid]["sticks"]} sticks')

    for hid, want in hh.items():
        image = want['image']
        line = LINE if hid == image else f'{LINE} zyperos.handheld={hid}'
        how = 'on its own card' if hid == image else f'on the {image}\'s card naming it'
        good = True
        for stale in (None, 'stale-board'):
            got = run(root, bash, image, line, stale)
            if got is None:
                good = False
                break
            good = facts_ok(hid, want, got, how) and good
            good = board_ok(hid, got, how, stale) and good
            if got['stderr']:
                bad(f'{hid} {how}: control.txt printed "{got["stderr"][:200]}"')
                good = False
        if good:
            told = PM_IS.get(hid)
            ok(f'{hid} {how}: "{want["name"]}", {want["w"]}x{want["h"]}, {want["sticks"]} sticks; '
               + (f'PortMaster\'s GUI is told {told}' if told else 'no name of PortMaster\'s list, none given'))

    # The kernel line read as the launcher reads it (src/profile.c): a
    # carried handheld only by a word of its own, its value up to a space
    for image in sorted({v['image'] for v in hh.values()}):
        carried = sorted(k for k, v in hh.items() if v['image'] == image and k != image)
        if not carried:
            continue
        other = next(k for k, v in sorted(hh.items()) if v['image'] != image and k == v['image'])
        cases = (
            (f'{LINE} zyperos.handheld=', 'an empty zyperos.handheld=', image),
            (f'{LINE} xzyperos.handheld={carried[0]}', f'xzyperos.handheld={carried[0]}', image),
            (f'{LINE} zyperos.handheld={other}', f'another image\'s handheld ({other})', image),
            (f'{LINE} zyperos.handheld={carried[0]}x', f'zyperos.handheld={carried[0]}x', image),
            (f'zyperos.handheld={carried[0]} {LINE}', f'zyperos.handheld={carried[0]} first on the line',
             carried[0]),
        )
        for line, what, worn in cases:
            got = run(root, bash, image, line)
            if got is None:
                continue
            if facts_ok(worn, hh[worn], got, f'on the {image}\'s card, {what}') and \
               board_ok(worn, got, f'on the {image}\'s card, {what}', None):
                ok(f'the {image}\'s card, {what}: {hh[worn]["name"]}' +
                   (' (its own)' if worn == image else ''))

    sh = shutil.which('sh')
    if sh:
        os_release_ok(root, sh)
    else:
        bad('no sh on this computer for plastron\'s ports post-build')

    print(f'check-pmdevice: {oks} ok, {fails} failed')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
