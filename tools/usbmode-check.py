#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-usbmode: USB File Transfer asks Web Portal or Flash Drive only
when Flash Drive can take the card (DESIGN.md 11.18): MENU's row first on a
port that tells a computer by itself, File Transfer over the cable once the
computer has the link on a port that is a host by default (the R36S's), and
otherwise File Transfer opens, as it always did.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window, as the Pixel 2, on tools/desk's sample card, with desk mode's
stand-in cable (src/device/deskcable.h) and a stand-in for the image's
/etc/zyperos/system (ZYPEROS_SYSTEM_FILE: whether the image has usbdrive).
Each walk answers Computer Connected with B (Charge Only), opens MENU, goes
to Connections and its USB File Transfer row, and presses A:

  - a computer on the cable, usbdrive in the image: the menu closes and the
    question is up over the shelf, its heading the row's name, the cursor on
    Web Portal; Down goes to Flash Drive and round again; B closes it to the
    shelf and opens nothing; asked again, A on Web Portal opens File
    Transfer over the cable;
  - the same computer, an image with no usbdrive: no question, File Transfer
    opens at once, as before;
  - a charger on the cable (no computer), usbdrive in the image: the row is
    Wi-Fi File Transfer's; A asks nothing.

And as the R36S (--device r36s), and as the R36S Plus and the R36H, which
its image carries with its board and port, whose port is a host until File
Transfer holds it, so no plug and no row can see a computer first: the stand-in cable
with usbport's folders in it (src/device/deskcable.h) and a stand-in usbrole
and computer beside the launcher (Beside). No question at the plug or on the
row: A opens File Transfer, which holds the port (usbrole's request, the role
switch "device") and binds the link, and asks nothing until the computer
configures it. Then the question is up in the way in's place, the same panel
as MENU's: Down to Flash Drive and round; A on Web Portal brings the way in
back, and it is not asked again when the computer's network comes up; B
closes File Transfer and lets the port go. Opened again, it is asked again;
the computer's link going before an answer takes it down and its return
asks again; B on it closes File Transfer, nothing chosen. Opened a third
time, A on Flash Drive goes the way Computer Connected's tile goes (usb_drive,
which desk mode stops at the pictures it cannot save: the hold handed on to
usbdrive is check-usbhold's, with usbrole's own rule).

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the panel a key lands on, as desk's `state` says it, or a
line of the launcher's log. Flash Drive never leaves ZyperOS here: it would
through files in /tmp (usb_drive, as from Computer Connected's tile, whose
path check-usblink and check-usbhold hold), and desk mode saves none.

    python3 tools/usbmode-check.py          (make check-usbmode, after make native)
    python3 tools/usbmode-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADING = 'USB File Transfer'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
desk = module('desk', ROOT / 'tools/desk')


def put(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


def cable(root, peer):
    """The stand-in cable: `peer` on the port's PHY, the link not bound"""
    put(root / 'peer', peer + '\n')
    put(root / 'gadget/UDC', '\n')
    put(root / 'udc/fake.udc/state', 'not attached\n')
    put(root / 'udc/fake.udc/soft_connect', '')
    put(root / 'net/usb0/carrier', '0\n')
    put(root / 'address', '0\n')
    put(root / 'answers', '0\n')


class Beside(threading.Thread):
    """What stands beside the launcher on an R36S, over the stand-in cable's
    folder: usbrole, which makes the role switch "device" while the
    launcher's request is there and "host" once it is gone; and the
    computer, which configures the link the launcher binds (the gadget
    controller's state) while `computer` is set, and leaves it "not
    attached" otherwise or unbound. Its network comes up with `network`.
    It answers the files each 20 ms, as the kernel and usbrole answer them
    at once; the walk waits for what the launcher does with it."""

    def __init__(self, root):
        super().__init__(daemon=True)
        self.root = root
        self.computer = False
        self.network = False
        self.done = False

    def run(self):
        role = self.root / 'usb_role/sw/role'
        state = self.root / 'udc/fake.udc/state'
        while not self.done:
            try:
                held = (self.root / 'usbrole/device').exists()
                want = 'device' if held else 'host'
                if role.read_text().strip() != want:
                    role.write_text(want + '\n')
                bound = (self.root / 'gadget/UDC').read_text().strip() == 'fake.udc'
                st = 'configured' if bound and held and self.computer else 'not attached'
                if state.read_text().strip() != st:
                    state.write_text(st + '\n')
                up = '1' if st == 'configured' and self.network else '0'
                for f in ('net/usb0/carrier', 'address'):
                    if (self.root / f).read_text().strip() != up:
                        (self.root / f).write_text(up + '\n')
            except OSError:
                pass
            time.sleep(0.02)


def r36s_cable(root):
    """The stand-in cable as an R36S's: nothing on its port's bus, the role
    switch a host, no request from the launcher yet"""
    cable(root, 'none')
    put(root / 'usb_role/sw/role', 'host\n')
    (root / 'usbrole').mkdir(parents=True, exist_ok=True)
    (root / 'bus').mkdir(parents=True, exist_ok=True)


class Start:
    """One launcher as the Pixel 2 (or `device`) on a copy of the sample card"""

    def __init__(self, binary, tmp, base, name, peer, has, device='pixel2', prep=cable):
        self.name = name
        card = tmp / f'card-{name}'
        shutil.copytree(base, card, symlinks=True)
        root = self.root = tmp / f'cable-{name}'
        if peer:
            prep(root, peer) if prep is cable else prep(root)
        system = tmp / f'system-{name}'
        put(system, f'has {has}\n')
        self.sock = Path(tempfile.gettempdir()) / f'zyperos-usbmode-{os.getpid()}-{name}.sock'
        self.log = tmp / f'{name}.log'
        flags = tmp / f'flags-{name}'
        flags.mkdir()
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(tmp / f'ctl-{name}'), ZYPEROS_SYSTEM_FILE=str(system))
        if peer:
            env['ZYPEROS_DESK_CABLE'] = str(root)
        env.pop('ZYPEROS_HEADLESS', None)
        self.out = open(self.log, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', device], env=env,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def mark(self):
        return len(self.walk.text())

    def said(self, pattern, after=0):
        return re.search(pattern, self.walk.text()[after:]) is not None

    def stop(self):
        try:
            if self.proc.poll() is None:
                dw.ask(self.sock, 'quit')
                self.proc.wait(timeout=10)
        except (OSError, ValueError, subprocess.TimeoutExpired):
            pass
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        if self.sock.exists():
            self.sock.unlink()
        if fails:
            print(f'    the log: {self.log}')


def shelf(w):
    return w.at('systems') or w.at('games')


def to_row(w, row):
    """MENU from the shelf, R1 to Connections, Down to `row`: True there"""
    if not w.step('menu', None, then=lambda: w.state().get('screen', '') not in ('', 'systems', 'games')):
        return False
    for _ in range(8):
        if w.at('Connections'):
            break
        w.step('r1', None, then=lambda: True)
    return w.at('Connections') and w.to('down', row, 'Connections', most=16)


def asked(s, after):
    return s.said(r'usb: USB File Transfer asks Web Portal or Flash Drive', after)


def computer_walk(binary, tmp, base):
    s = Start(binary, tmp, base, 'computer', 'computer', 'usbdrive usbdrive-hold')
    name = 'a computer on the cable, usbdrive in the image'
    print(f'{name}:')
    try:
        w = s.walk
        check(w.up('Computer Connected'), f'{name}: Computer Connected asks at the plug')
        check(w.step('b', None, then=lambda: shelf(w)), f'{name}: B, Charge Only, back to the shelf')
        check(to_row(w, HEADING), f'{name}: MENU > Connections, the cursor on {HEADING}')
        m = s.mark()
        ok = w.step('a', HEADING, 'Web Portal')
        check(ok and asked(s, m), f'{name}: A: the question up, its heading {HEADING}, the cursor on Web Portal '
                                  f'({w.state().get("screen")!r}, {w.state().get("focus")!r})')
        check(not s.said(r'xfer: opened', m), f'{name}: nothing opened before an answer')
        if ok:
            check(w.step('down', HEADING, 'Flash Drive'), f'{name}: Down: Flash Drive')
            check(w.step('down', HEADING, 'Web Portal'), f'{name}: Down again: round to Web Portal')
            check(w.step('b', None, then=lambda: shelf(w)) and
                  dw.until(lambda: s.said(r'usb: USB File Transfer: closed, nothing chosen', m), 5),
                  f'{name}: B: back to the shelf, nothing chosen')
            check(not s.said(r'xfer: opened', m), f'{name}: and nothing opened')
            check(to_row(w, HEADING), f'{name}: MENU again, the same row')
            m = s.mark()
            check(w.step('a', HEADING, 'Web Portal'), f'{name}: A asks again (asked every time)')
            w.press('a')
            check(dw.until(lambda: s.said(r'xfer: opened in \d+ ms', m)) and
                  s.said(r'usb: USB File Transfer: Web Portal', m),
                  f'{name}: A on Web Portal: File Transfer opens over the cable')
            w.press('b')
            check(dw.until(lambda: s.said(r'xfer: closed', m)), f'{name}: B closes it')
    finally:
        s.stop()


def plain_walk(binary, tmp, base, key, name, peer, has, plug):
    """A on the row asks nothing: File Transfer opens, as before"""
    s = Start(binary, tmp, base, key, peer, has)
    print(f'{name}:')
    try:
        w = s.walk
        if plug:
            check(w.up('Computer Connected'), f'{name}: Computer Connected asks at the plug')
            check(w.step('b', None, then=lambda: shelf(w)), f'{name}: B, Charge Only, back to the shelf')
        else:
            check(w.up() and dw.until(lambda: shelf(w)), f'{name}: the shelf, nothing asked at the plug')
        check(to_row(w, HEADING), f'{name}: MENU > Connections, the cursor on {HEADING} (the cable\'s row)')
        m = s.mark()
        w.press('a')
        # Whichever A does comes in the log: File Transfer's open, or the
        # question
        dw.until(lambda: s.said(r'xfer: opened in \d+ ms', m) or asked(s, m))
        check(s.said(r'xfer: opened in \d+ ms', m) and not asked(s, m),
              f'{name}: A opens File Transfer at once and asks nothing '
              f'({w.state().get("screen")!r}, {w.state().get("focus")!r})')
        w.press('b')
        check(dw.until(lambda: s.said(r'xfer: closed', m)), f'{name}: B closes it')
    finally:
        s.stop()


XFER_VIEWS = ('the loading bar', 'the way in', 'the steps')


def r36s_walk(binary, tmp, base, device='r36s', label='the R36S'):
    """As the R36S, or a handheld its image carries (the R36S Plus, the
    R36H: its board and its port, src/device/handhelds.h): File Transfer
    asks once the computer has the link"""
    name = f'{label}, a computer on the cable, usbdrive in the image'
    print(f'{name}:')
    s = Start(binary, tmp, base, device, 'none', 'usbdrive usbdrive-hold', device=device, prep=r36s_cable)
    by = Beside(s.root)
    by.start()
    request = s.root / 'usbrole/device'

    def in_xfer():
        st = w.state()
        return st.get('screen') == HEADING and st.get('focus') in XFER_VIEWS

    def back():
        """File Transfer closed: back where its row was, MENU's Connections"""
        return w.at('Connections', HEADING)

    def opened(m):
        """The row (MENU > Connections from the shelf), A: File Transfer
        open, nothing asked before it opened. On the second and third opens
        the computer stays on the cable, so the question rightly comes as
        soon as the link is up, right after the open: what is held is the
        order of the two lines in the log, not whether "asks" is there yet
        when this reads it (a late read saw it and failed, on CI)"""
        if not (back() or to_row(w, HEADING)):
            return False
        w.press('a')
        if not dw.until(lambda: s.said(r'xfer: opened in \d+ ms', m)):
            return False
        t = s.walk.text()[m:]
        o = re.search(r'xfer: opened in \d+ ms', t)
        a = re.search(r'usb: USB File Transfer asks Web Portal or Flash Drive', t)
        return a is None or a.start() > o.start()

    def bound():
        return (s.root / 'gadget/UDC').read_text().strip() == 'fake.udc'

    try:
        w = s.walk
        check(w.up() and dw.until(lambda: shelf(w)) and not w.at('Computer Connected'),
              f'{name}: the shelf, nothing asked at the plug (the port a host, no computer seen)')
        m = s.mark()
        check(opened(m), f'{name}: MENU > Connections > {HEADING}, A: File Transfer opens, MENU\'s row asks nothing')
        check(dw.until(lambda: s.said(r'usb: the port held for a computer: a device in \d+ ms', m)) and
              request.read_text().strip() == str(s.proc.pid),
              f'{name}: File Transfer holds the port: usbrole\'s request with the launcher\'s id, the role "device"')
        check(dw.until(bound) and dw.until(in_xfer) and not asked(s, m),
              f'{name}: the link bound, the way in up, nothing asked before the computer has the link '
              f'({w.state().get("focus")!r})')
        by.computer = True
        check(dw.until(lambda: asked(s, m) and w.at(HEADING, 'Web Portal')),
              f'{name}: the computer configures the link: the question up in the way in\'s place, on Web Portal')
        check(w.step('down', HEADING, 'Flash Drive'), f'{name}: Down: Flash Drive')
        check(w.step('down', HEADING, 'Web Portal'), f'{name}: Down again: round to Web Portal')
        w.press('a')
        check(dw.until(lambda: s.said(r'usb: USB File Transfer: Web Portal', m) and in_xfer()),
              f'{name}: A on Web Portal: File Transfer\'s way in back ({w.state().get("focus")!r})')
        by.network = True
        check(dw.until(lambda: w.at(HEADING, 'the way in')) and len(re.findall(
              r'usb: USB File Transfer asks', s.walk.text()[m:])) == 1,
              f'{name}: the computer\'s network up: the way in, and not asked again')
        w.press('b')
        check(dw.until(lambda: s.said(r'xfer: closed', m)) and dw.until(lambda: not request.exists()) and
              s.said(r'usb: the port let go', m),
              f'{name}: B closes File Transfer and lets the port go (usbrole\'s request gone)')
        check(dw.until(back), f'{name}: back to MENU > Connections, the cursor on its row')

        # Again: asked again; the link gone takes it down, back asks again
        by.network = False
        m = s.mark()
        check(opened(m) and dw.until(lambda: asked(s, m) and w.at(HEADING, 'Web Portal')),
              f'{name}: opened again: asked again (every time File Transfer opens)')
        by.computer = False
        check(dw.until(lambda: s.said(r'usb: USB File Transfer: the question down', m) and in_xfer()),
              f'{name}: the computer\'s link gone before an answer: the question down, the way in back')
        m2 = s.mark()
        by.computer = True
        check(dw.until(lambda: asked(s, m2) and w.at(HEADING, 'Web Portal')),
              f'{name}: the link back: asked again')
        w.press('b')
        check(dw.until(lambda: s.said(r'usb: USB File Transfer: closed, nothing chosen', m2) and
                       s.said(r'xfer: closed', m2)) and dw.until(lambda: not request.exists()),
              f'{name}: B on the question: File Transfer closed, nothing chosen, the port let go')
        check(dw.until(back), f'{name}: back to MENU > Connections, the cursor on its row')

        # A third time: Flash Drive, the way Computer Connected's tile goes
        m = s.mark()
        check(opened(m) and dw.until(lambda: asked(s, m) and w.at(HEADING, 'Web Portal')),
              f'{name}: opened a third time: asked')
        check(w.step('down', HEADING, 'Flash Drive'), f'{name}: Down: Flash Drive')
        w.press('a')
        check(dw.until(lambda: s.said(r'usb: USB File Transfer: Flash Drive', m) and
                       s.said(r'usb: USB Drive: ', m)),
              f'{name}: A on Flash Drive: usb_drive, as from Computer Connected\'s tile '
              f'(desk mode stops at the pictures it cannot save)')
        w.press('b')
        check(dw.until(lambda: s.said(r'xfer: closed', m)), f'{name}: B closes File Transfer')
    finally:
        by.done = True
        s.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print('check-usbmode: no build-native/zyperos (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-usbmode-'))
    try:
        base = tmp / 'base'
        desk.make_card(base, 'pixel2', False)
        computer_walk(binary, tmp, base)
        plain_walk(binary, tmp, base, 'nodrive', 'a computer on the cable, no usbdrive in the image',
                   'computer', 'hostapd', True)
        # The Pixel 2's row is the cable's whenever its port is not a host
        # (plat_cable_link): with a charger on it, or nothing
        plain_walk(binary, tmp, base, 'charger', 'a charger on the cable, usbdrive in the image',
                   'charger', 'usbdrive usbdrive-hold', False)
        plain_walk(binary, tmp, base, 'nothing', 'nothing on the port, usbdrive in the image',
                   'none', 'usbdrive usbdrive-hold', False)
        # The R36S, and the handhelds its image carries: the same board and
        # port, so the same walk (their profiles once said nothing of the
        # port, and File Transfer never held it for a computer)
        for device, label in (('r36s', 'the R36S'), ('r36splus', 'the R36S Plus'), ('r36h', 'the R36H'),
                              ('rgb20s', 'the Powkiddy RGB20S'), ('r46h', 'the R46H'), ('r36hpromax', 'the R36H Pro Max')):
            base_dev = tmp / f'base-{device}'
            desk.make_card(base_dev, device, False)
            r36s_walk(binary, tmp, base_dev, device, label)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-usbmode: {len(fails)} FAILED (the cards and logs kept in {tmp})')
        return 1
    print('check-usbmode: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
