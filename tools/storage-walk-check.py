#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-storage-walk: MENU > System > Storage with a tab for each card, in
the real launcher (DESIGN.md 11.32), as my picks in the second card lab
have it (2026-12-10).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, whose profile has two card slots, on the README's
demonstration card. cardslot is a state file of the walk's own
(ZYPEROS_CARDSLOT_STATE) and a FIFO the walk reads (ZYPEROS_CARDSLOT_CTL),
the mounted card a folder (ZYPEROS_CARD2) as ROCKNIX leaves one. Then:
  - the card's question at the start answered Add Its Games;
  - MENU > System's Storage row says both cards' room left ("... + ... free");
  - Storage opens on the System Card's tab; L1 there turns nothing; R1 the
    Second Card's, on Use for Games;
  - A on Use for Games: "Its games leave the library", its value Off; A
    again: "Its games join the library";
  - Eject: the FIFO is asked "eject", the page stands under "Ejecting..."
    and stays there until the state file answers; "ejected": "You can take
    the second card out", the tab's page for it;
  - the card read again, Eject, and "refused eject busy": "It is still in
    use, so it stays in.", and the card's page again on Eject; R1 there
    turns nothing;
  - a card whose check found errors: Repair, last; A asks first, on Cancel,
    and Cancel asks cardslot nothing; Repair: the FIFO is asked "repair" and
    the page stands under "Repairing..." through "repairing" until the card
    is mounted again and read; "refused repair busy": "It is still in use,
    so it was not repaired."; something left: "Repaired, but some of it is
    still damaged."; nothing left: "Repaired. Every folder can be read." and
    no Repair row;
  - a card whose mount the kernel refused (cardslot's "failed", its exFAT
    known): "This card cannot be read", what it has, and A Repair at its
    foot; A asks first (Cancel asks nothing), then "repair" on the FIFO and
    "Repairing..." until the card is mounted and read, "Repaired. Every
    folder can be read."; its mount refused again after a repair: "It
    could not be repaired." and its page; a card with no filesystem
    cardslot knows ("unreadable"): no Repair, A refused;
  - the card pulled out: "No card in TF2";
  - pulled out, and put in again, after a repair and before the page has
    read it (its walk held, ZYPEROS_STORAGE_HOLD): "Repairing..." ends and
    the tab says what is so, with no "Repaired";
  - as the Pixel 2, whose profile has one slot, the same card in the same
    state: MENU's row the system card's alone, and Storage's page with no
    tab, L1 and R1 turning nothing;
  - as the R36S again, on a system with no cardslot (an older system under
    a newer ZyperOS folder: no "cardslot" in /etc/zyperos/system's has line,
    ZYPEROS_SYSTEM_FILE here), the same card in: the same, nothing of a
    second card. Until then the system file says "has cardslot".
Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the screen and the row desk's `state` says, a string
drawn, a line on the FIFO, a line of the launcher's log.

    python3 tools/storage-walk-check.py          (make check-storage-walk, after make native)
    python3 tools/storage-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import select
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

ASK = 'A second card is in TF2'
SERIAL = '1A2B-3C4D'
REPAIRED = 'storage: repaired ('         # what the page's own log says of a repair and of a card,
CARD_IN = 'storage: second card in'      # a line each time
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


def mounted(seq, mount, extra=''):
    return (f'seq {seq}\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n'
            f'label GAMES\nserial {SERIAL}\nsize 255870000000\nmount {mount}\n{extra}')


class Fifo:
    """cardslot's FIFO as the walk's own: held open for reading, so a
    request finds a reader, and every line written to it kept"""

    def __init__(self, path):
        self.path = path
        os.mkfifo(path)
        self.fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
        self.lines, self.stop = [], False
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        buf = b''
        while not self.stop:
            r, _, _ = select.select([self.fd], [], [], 0.2)
            if not r:
                continue
            try:
                got = os.read(self.fd, 4096)
            except BlockingIOError:
                continue
            buf += got
            while b'\n' in buf:
                line, buf = buf.split(b'\n', 1)
                self.lines.append(line.decode(errors='replace'))

    def close(self):
        # The reader out of its select first, then the descriptor closed: a
        # number closed under a running select is free for the next walk's
        # FIFO, and this reader would then take that walk's lines as its own
        self.stop = True
        self.reader.join()
        os.close(self.fd)


class Start:
    """One launcher on the card, as `device`, its walk and its log"""

    def __init__(self, binary, env, tmp, device, name):
        self.sock = Path(tempfile.gettempdir()) / f'zyst-{os.getpid()}-{name}.sock'
        self.sock.unlink(missing_ok=True)
        # Desk mode in SDL's dummy window, as every desk mode check runs it:
        # no window or sound on the computer, desk mode on anyway (src/device/desk.c)
        e = dict(env, ZYPEROS_DESK_SOCK=str(self.sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1')
        e.pop('ZYPEROS_HEADLESS', None)
        self.log = tmp / f'{name}.log'
        self.proc = subprocess.Popen([str(binary), '--device', device], env=e, stdout=open(self.log, 'w'),
                                     stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)


def drawn(w, text):
    return dw.until(lambda: any(text in d for d in w.drawn()), 15)


def answered(w, state, was):
    """The launcher's log saying a repair's answer once more than the `was`
    before it, with the statuses of cardslot's `state`: a line each time. A
    string drawn is said once a run (drawn_lines), so the words of a second
    repair that ends as one before it did are in the log before they are
    drawn. True at once for a state that is no repaired card's (refused, or
    its mount refused again): its words are drawn once in this walk."""
    got = re.search(r'^repaired (\d+)\nleft (\d+)$', state, re.M)
    if not got or '\nstate mounted\n' not in state:
        return True
    return dw.until(lambda: w.text().count(REPAIRED) > was) and \
        w.text().split(REPAIRED)[-1].startswith(f'status {got[1]}, left {got[2]})')


def storage_row(w):
    """MENU > System from the home, on its Storage row; True when there"""
    ok = w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') != '')
    for _ in range(8):
        if not ok or w.at('System'):
            break
        w.step('r1', None)
    return ok and w.at('System') and w.to('down', 'Storage', 'System', most=24)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-storage-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-storage-walk-'))
    starts, fifo = [], None

    def start(device, name):
        s = Start(binary, env, tmp, device, name)
        starts.append(s)
        return s

    try:
        card, c2, state = tmp / 'card', tmp / 'card2', tmp / 'cardslot-state'
        hold = tmp / 'hold-the-walk'
        rs.demo_card(card, None, {'artwork': {}})
        desk.card_sounds(card)
        (c2 / 'roms/gba').mkdir(parents=True)
        for g in ('Lumen Drift (USA).gba', 'Moss Garden (World).gba'):
            (c2 / 'roms/gba' / g).write_bytes(b'\0' * 65536)
        dw.write_whole(state, mounted(1, c2))
        fifo = Fifo(tmp / 'cardslot-ctl')
        env = desk.card_env(card, None)
        system = tmp / 'system-cardslot'
        system.write_text('has cardslot\n')
        env.update(ZYPEROS_CARDSLOT_STATE=str(state), ZYPEROS_CARDSLOT_CTL=str(fifo.path), ZYPEROS_CARD2=str(c2),
                   ZYPEROS_SYSTEM_FILE=str(system), ZYPEROS_STORAGE_HOLD=str(hold))
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)

        print('as the r36s, a second card in:')
        s = start('r36s', 'r36s')
        w = s.walk
        check(w.up() and dw.until(lambda: w.at(ASK), 20) and w.step('a', 'systems'),
              'its question at the start, answered Add Its Games')
        check(storage_row(w), 'MENU > System, on Storage')
        free = [d for d in w.drawn() if d.endswith(' free')]
        check(bool(free) and re.fullmatch(r'[0-9.]+ \+ [0-9.]+ GB free', free[-1]) is not None,
              f'its value both cards\' room left ({free[-1:] or "none"})')
        check(w.step('a', 'System Card'), 'A: Storage on the System Card\'s tab')
        w.press('l1')
        check(w.at('System Card'), 'L1 on the first tab: nothing turns')
        check(w.step('r1', 'Second Card', 'Use for Games'), 'R1: the Second Card\'s tab, on Use for Games')
        check(w.step('a', 'Second Card', 'Use for Games', lambda: 'Its games leave the library' in w.drawn()),
              'A: "Its games leave the library"')
        check(w.step('a', 'Second Card', 'Use for Games', lambda: 'Its games join the library' in w.drawn()),
              'A again: "Its games join the library"')

        print('Eject, answered "ejected":')
        check(w.to('down', 'Eject', 'Second Card'), 'down to Eject')
        asked = len(fifo.lines)
        w.press('a')
        check(dw.until(lambda: fifo.lines[asked:] == ['eject'], 10), f'cardslot asked "eject" ({fifo.lines[asked:]})')
        check(dw.until(lambda: w.at('Second Card', 'Ejecting...')) and drawn(w, 'Ejecting...'),
              '"Ejecting..." over the page')
        check(w.at('Second Card', 'Ejecting...'), 'and it waits for cardslot\'s answer, not for a time')
        dw.write_whole(state, 'seq 2\nstate ejected\nslot TF2\ndisk mmcblk1\n')
        check(dw.until(lambda: w.at('Second Card', 'You can take the second card out')) and
              drawn(w, 'To read it again, pull it out and put it back.'),
              '"ejected": "You can take the second card out", the tab\'s page for it')

        print('read again, Eject, answered "refused eject busy":')
        dw.write_whole(state, mounted(3, c2))
        check(dw.until(lambda: w.at('Second Card', 'Use for Games'), 20), 'the card\'s page again')
        check(w.to('down', 'Eject', 'Second Card'), 'down to Eject')
        asked = len(fifo.lines)
        w.press('a')
        check(dw.until(lambda: fifo.lines[asked:] == ['eject'], 10) and
              dw.until(lambda: w.at('Second Card', 'Ejecting...')), 'asked, and "Ejecting..."')
        dw.write_whole(state, mounted(4, c2, 'refused eject busy\n'))
        check(drawn(w, 'It is still in use, so it stays in.'), '"It is still in use, so it stays in."')
        check(dw.until(lambda: w.at('Second Card', 'Eject')), 'and, the message gone, the card\'s page again, on Eject')
        w.press('r1')
        check(w.at('Second Card'), 'R1 on the last tab: nothing turns')

        print('a card whose check found errors: Repair, asked first:')
        dw.write_whole(state, mounted(5, c2, 'checked 1\nstatus 1\n'))
        check(dw.until(lambda: w.to('down', 'Repair', 'Second Card'), 20), 'down to Repair')
        asked = len(fifo.lines)
        check(w.step('a', 'Repair the Second Card', 'Cancel'), 'A: its question, on Cancel')
        check(w.step('a', 'Second Card', 'Repair') and fifo.lines[asked:] == [], 'Cancel: nothing asked of cardslot')

        def repair(seq_after, answer, said):
            asked = len(fifo.lines)
            ok = (w.step('a', 'Repair the Second Card', 'Cancel') and
                  w.step('right', 'Repair the Second Card', 'Repair'))
            w.press('a')
            check(ok and dw.until(lambda: fifo.lines[asked:] == ['repair'], 10),
                  f'A, Repair, A: cardslot asked "repair" ({fifo.lines[asked:]})')
            check(dw.until(lambda: w.at('Second Card', 'Repairing...')), '"Repairing..." over the page')
            dw.write_whole(state, f'seq {seq_after}\nstate repairing\nslot TF2\ndisk mmcblk1\n')
            check(w.at('Second Card', 'Repairing...'), '"repairing": it waits for cardslot, not for a time')
            was = w.text().count(REPAIRED)
            answer = mounted(seq_after + 1, c2, answer)
            dw.write_whole(state, answer)
            check(answered(w, answer, was) and drawn(w, said), f'"{said}"')

        print('refused, a file open on it:')
        repair(6, 'checked 1\nstatus 1\nrefused repair busy\n', 'It is still in use, so it was not repaired.')
        check(dw.until(lambda: w.at('Second Card', 'Repair')), 'the message gone, the page again, on Repair')
        print('repaired, something left:')
        repair(8, 'checked 1\nstatus 1\nrepaired 1\nleft 2\n', 'Repaired, but some of it is still damaged.')
        check(dw.until(lambda: w.at('Second Card', 'Repair')), 'the message gone, Repair still there')
        print('repaired, nothing left:')
        repair(10, 'checked 1\nstatus 1\nrepaired 1\nleft 0\n', 'Repaired. Every folder can be read.')
        check(dw.until(lambda: w.at('Second Card') and w.state().get('focus') not in ('Repair', 'Repairing...')),
              'the message gone')
        check(not w.to('down', 'Repair', 'Second Card', most=12), 'and no Repair row: the card is sound')

        print('a card whose mount the kernel refused, its exFAT known: Repair at its foot:')

        def failed(seq, extra=''):
            return (f'seq {seq}\nstate failed\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n'
                    f'label GAMES\nserial {SERIAL}\nsize 255870000000\nrefused mount Input/output error\n{extra}')
        dw.write_whole(state, failed(12))
        check(dw.until(lambda: w.at('Second Card', 'This card cannot be read')), '"This card cannot be read"')
        check(drawn(w, 'Repair can fix them') and drawn(w, 'Its exFAT has errors'),
              'what it has, and that Repair can fix it')
        # Its foot's words, Repair and Back, are in the log from the pages
        # before it, so what A does says that Repair is there
        asked = len(fifo.lines)
        check(w.step('a', 'Repair the Second Card', 'Cancel'), 'A at its foot: Repair\'s question, on Cancel')
        check(w.step('a', 'Second Card', 'This card cannot be read') and fifo.lines[asked:] == [],
              'Cancel: nothing asked of cardslot, its page again')

        def failed_repair(seq_after, answer, said):
            asked = len(fifo.lines)
            ok = (w.step('a', 'Repair the Second Card', 'Cancel') and
                  w.step('right', 'Repair the Second Card', 'Repair'))
            w.press('a')
            check(ok and dw.until(lambda: fifo.lines[asked:] == ['repair'], 10),
                  f'A, Repair, A: cardslot asked "repair" ({fifo.lines[asked:]})')
            check(dw.until(lambda: w.at('Second Card', 'Repairing...')), '"Repairing..." over its page')
            dw.write_whole(state, f'seq {seq_after}\nstate repairing\nslot TF2\ndisk mmcblk1\nfs exfat\nkind exFAT\n')
            check(w.at('Second Card', 'Repairing...'), '"repairing": it waits for cardslot, not for a time')
            was = w.text().count(REPAIRED)
            dw.write_whole(state, answer)
            check(answered(w, answer, was) and drawn(w, said), f'"{said}"')

        print('repaired, mounted again still refused:')
        failed_repair(14, failed(15, 'repaired 4\nleft 4\n'), 'It could not be repaired.')
        check(dw.until(lambda: w.at('Second Card', 'This card cannot be read')), 'the message gone, its page again')
        print('repaired, mounted and read:')
        failed_repair(16, mounted(17, c2, 'repaired 1\nleft 0\n'), 'Repaired. Every folder can be read.')
        check(dw.until(lambda: w.at('Second Card', 'Use for Games')), 'the message gone, the card\'s page')

        print('a card with no filesystem cardslot knows: no Repair:')
        dw.write_whole(state, 'seq 18\nstate unreadable\nslot TF2\ndisk mmcblk1\ndev \nlabel \nsize 255870000000\n')
        check(dw.until(lambda: w.at('Second Card', 'This card cannot be read')), '"This card cannot be read"')
        check(drawn(w, 'ZyperOS reads cards formatted as exFAT'), 'the formats it reads')
        asked = len(fifo.lines)
        w.press('a')
        check(w.at('Second Card', 'This card cannot be read') and fifo.lines[asked:] == [],
              'A: no question, nothing asked of cardslot')

        print('the card pulled out:')
        dw.write_whole(state, 'seq 20\nstate absent\nslot TF2\ndisk mmcblk1\n')
        check(dw.until(lambda: w.at('Second Card', 'No card in TF2')), '"No card in TF2"')
        check(w.step('l1', 'System Card'), 'L1: the System Card\'s tab')

        def repaired_unread(seq):
            """Repair, the card mounted again after it and its walk held: True
            with "Repairing..." over the page still"""
            dw.write_whole(state, mounted(seq, c2, 'checked 1\nstatus 1\n'))
            ok = dw.until(lambda: w.to('down', 'Repair', 'Second Card'), 20)
            asked = len(fifo.lines)
            ok = (ok and w.step('a', 'Repair the Second Card', 'Cancel') and
                  w.step('right', 'Repair the Second Card', 'Repair'))
            w.press('a')
            ok = (ok and dw.until(lambda: fifo.lines[asked:] == ['repair'], 10) and
                  dw.until(lambda: w.at('Second Card', 'Repairing...')))
            hold.touch()
            was = w.text().count(CARD_IN)
            dw.write_whole(state, mounted(seq + 1, c2, 'repaired 1\nleft 0\n'))
            return ok and dw.until(lambda: w.text().count(CARD_IN) > was) and w.at('Second Card', 'Repairing...')

        print('repaired, and pulled out while the page reads it:')
        check(w.step('r1', 'Second Card'), 'R1: the Second Card\'s tab')
        was = w.text().count(REPAIRED)
        check(repaired_unread(21), 'mounted again, "Repairing..." until it is read')
        dw.write_whole(state, 'seq 23\nstate absent\nslot TF2\ndisk mmcblk1\n')
        check(dw.until(lambda: w.at('Second Card', 'No card in TF2')), '"No card in TF2"')
        check(w.step('l1', 'System Card') and w.step('r1', 'Second Card', 'No card in TF2'), 'L1 and R1 turn the tabs')
        hold.unlink()
        print('repaired, and put in again while the page reads it:')
        check(repaired_unread(24), 'mounted again, "Repairing..." until it is read')
        dw.write_whole(state, mounted(26, c2))
        check(dw.until(lambda: w.state().get('focus') != 'Repairing...'), 'the wait is over')
        hold.unlink()
        check(dw.until(lambda: w.at('Second Card') and
                       w.state().get('focus') not in ('Repair', 'Repairing...')), 'the card\'s page, with no Repair row')
        check(w.text().count(REPAIRED) == was, 'and neither said "Repaired"')
        s.stop()

        print('as the pixel2, one slot, the same card in:')
        dw.write_whole(state, mounted(1, c2))
        s = start('pixel2', 'pixel2')
        w = s.walk
        check(w.up('systems') and storage_row(w), 'MENU > System, on Storage')
        free = [d for d in w.drawn() if d.endswith(' free')]
        check(bool(free) and re.fullmatch(r'[0-9.]+ GB free', free[-1]) is not None,
              f'its value the system card\'s room alone ({free[-1:] or "none"})')
        check(w.step('a', 'Storage'), 'A: Storage, its heading')
        w.press('r1')
        w.press('l1')
        check(w.at('Storage'), 'L1 and R1 turn nothing: no tab')
        check('System Card' not in w.drawn() and 'Second Card' not in w.drawn(), 'and no card\'s name')
        s.stop()

        print('as the r36s on a system with no cardslot, the same card in:')
        older = tmp / 'system-without'
        older.write_text('has usbdrive hostapd\n')
        env['ZYPEROS_SYSTEM_FILE'] = str(older)
        s = start('r36s', 'r36s-older')
        w = s.walk
        check(w.up('systems') and storage_row(w), 'no question at the start; MENU > System, on Storage')
        free = [d for d in w.drawn() if d.endswith(' free')]
        check(bool(free) and re.fullmatch(r'[0-9.]+ GB free', free[-1]) is not None,
              f'its value the system card\'s room alone ({free[-1:] or "none"})')
        check(w.step('a', 'Storage'), 'A: Storage, its heading')
        w.press('r1')
        w.press('l1')
        check(w.at('Storage'), 'L1 and R1 turn nothing: no tab')
        check('System Card' not in w.drawn() and 'Second Card' not in w.drawn() and
              not any('TF2' in d for d in w.drawn()), 'and no card\'s name, no "No card in TF2"')
        s.stop()
    finally:
        for s in starts:
            s.stop()
        if fifo:
            fifo.close()
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-storage-walk: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a tab for each card on the R36S, Use for Games turned both ways, Eject waiting for '
          'cardslot\'s answer (ejected, and refused busy), Repair asked first and waiting for cardslot and the '
          'card read again (refused busy, something left, nothing left), the card out, and no tab on a handheld '
          'with one slot or on a system with no cardslot')
    return 0


if __name__ == '__main__':
    sys.exit(main())
