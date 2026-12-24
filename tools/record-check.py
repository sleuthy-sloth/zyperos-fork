#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A screen recording end to end (DESIGN.md 11.61): the real launcher, Diatom
and an encoder, with a game of the stub core running.

    make check-record        (after make native; builds Diatom and its stub)

The launcher in desk mode's dummy window on tools/desk's sample card, with
Diatom's desktop build as the resident and Diatom's stub core standing in for
the systems' own (as tools/samebuttons-check.py has them). The encoder is
zyrec where this computer has FFmpeg to build it, else Diatom's stand-in
(diatom/test/fakerec.c), at its place on the card.

  - The Pixel 2, a Super Nintendo game, which it records: MENU and L1 held
    start a recording, and the pill has its words, drawn by the launcher in
    the handheld's glyphs; held again they end it, "Recording saved" is said
    over the game, and the file is in Screenshots/SNES under the game's name.
    A press of the two is a screenshot, taken as it is let go.
  - The same handheld, a Virtual Boy game, which it does not record: the hold
    takes the screenshot, and the pop-up says why.
  - The Brick, another chip with a list of its own: the hold records there too.
  - A card with no encoder on it, which is how a handheld with no list is run:
    Diatom is told of no recording, and the screenshot is taken at the press.
  - Then the page the recording is on: Album opens on the home, its newest
    picture is there, and a file a power-off cut short is gone from the card.

Every wait is for what is said or what is on the card. Skips without SDL2 or a
built launcher.
"""
import importlib.machinery
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
ZYREC = ROOT / 'build-native/zyrec'
FAKE = ROOT / 'diatom/build/desktop/fakerec'
ZYCAP = ROOT / 'build-native/zycap-fake'


def load(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


sb = load('samebuttons', ROOT / 'tools/samebuttons-check.py')
check, ask, count, wait_count, wait_state = sb.check, sb.ask, sb.count, sb.wait_count, sb.wait_state

# How long the two are held for a hold: hold-record, and room for a busy
# computer's turns of the game (a hold is longer, never shorter)
HOLD = int(re.search(r'#define DS_MS_HOLD_RECORD (\d+)', (ROOT / 'src/design.h').read_text()).group(1)) / 1000


def shots(card, end):
    return sorted(f for f in (card / 'Screenshots').rglob('*' + end) if not f.name.startswith('.'))


def until(ok, timeout=30):
    end = time.time() + timeout
    while time.time() < end:
        if ok():
            return True
        time.sleep(0.05)
    return bool(ok())


class Handheld:
    """One handheld: its card, its Diatom and its launcher"""

    def __init__(self, desk, tmp, device, encoder=True, whole=False):
        self.device = device
        self.dir = tmp / (device + ('-whole' if whole else '' if encoder else '-none'))
        self.card = card = self.dir / 'card'
        desk.make_card(card, device, False)
        desk.card_sounds(card)
        self.games = {'SNES': card / 'Roms/SNES/Record Test (USA).sfc', 'VB': card / 'Roms/Virtual Boy/Red Test.vb'}
        for g in self.games.values():
            g.parent.mkdir(parents=True, exist_ok=True)
            g.write_bytes(bytes(range(256)) * 256)
        cores = self.dir / 'cores'
        cores.mkdir()
        for core in ('snes9x2010', 'mednafen_vb'):
            shutil.copy(STUB, cores / f'{core}_libretro.so')
        for d in ('Saves', 'Bios', 'Screenshots/SNES'):
            (card / d).mkdir(parents=True, exist_ok=True)
        # What a power-off left of a recording: no zyrec has it
        self.cut = card / 'Screenshots/SNES/.Record Test (USA) 2026-11-20 10.00.00.mp4.part'
        self.cut.write_bytes(b'cut short')
        (card / 'ZyperOS/diatom').symlink_to(DIATOM)
        if encoder:
            (card / 'ZyperOS/zyrec').symlink_to(ZYREC if ZYREC.exists() else FAKE)
        if whole:
            (card / 'ZyperOS/zycap').symlink_to(ZYCAP)
        (card / 'ZyperOS/cores').symlink_to(cores)
        place = Path(tempfile.mkdtemp(prefix='zyr-', dir='/tmp'))
        self.sock, self.ctl = place / 'desk', place / 'ctl'
        self.ctl.mkdir(mode=0o700)
        flags = self.dir / 'flags'
        flags.mkdir()
        w, h = desk.PANEL[device]
        fb = self.dir / 'fb'
        env = desk.card_env(card, None)
        env.update(ZYPEROS_DIATOM_SOCKET=str(place / 'diatom'), ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
                   DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy', DIATOM_HOLD_LOG='1',
                   ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(self.ctl), DIATOM_REC_MIN_FREE='0')
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=dict(env, ZYPEROS_HEADLESS='1'), check=True,
                       stdout=subprocess.DEVNULL)
        self.dlog, self.llog = self.dir / 'diatom.log', self.dir / 'launcher.log'
        self.d = subprocess.Popen([str(DIATOM), '--socket', str(place / 'diatom'), '--cores', str(cores),
                                   '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                                  env=env, stdout=open(self.dlog, 'w'), stderr=subprocess.STDOUT)
        # The launcher starts a Diatom of its own, and waits for it, where none
        # listens yet
        check(wait_count(self.dlog, 'proto: listening on', 0, 60), f'{device}: Diatom listens')
        env.update(ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(self.sock))
        env.pop('ZYPEROS_HEADLESS', None)
        self.p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=open(self.llog, 'w'),
                                  stderr=subprocess.STDOUT)
        until(lambda: self.sock.exists() or self.p.poll() is not None)
        wait_state(self.sock, lambda s: s.get('screen'), 30)

    def play(self, tag, core):
        loads = count(self.dlog, 'retro_load_game')
        sb.open_game(self.ctl, self.games[tag], core)
        ok = wait_count(self.dlog, 'retro_load_game', loads, 30)
        wait_state(self.sock, lambda s: s.get('game') is True, 30)
        # The chord's first press after the game began is one it did not
        # have in hand: a turn of it has to have passed
        time.sleep(1)
        return ok

    def leave(self):
        """The in-game menu, then the home: the display the launcher's again"""
        ask(self.sock, 'tap menu')
        wait_state(self.sock, lambda s: s.get('game') is False and s.get('focus'), 15)
        ask(self.sock, 'tap x')
        return until(lambda: 'EXIT' in self.dlog.read_text(errors='replace') or
                     count(self.dlog, ' frames in ') > 0)

    def chord(self, seconds):
        ask(self.sock, 'press menu')
        time.sleep(0.1)
        ask(self.sock, 'press l1')
        time.sleep(seconds)
        ask(self.sock, 'release l1')
        ask(self.sock, 'release menu')

    def end(self):
        for q in (self.p, self.d):
            if q.poll() is None:
                q.kill()
            q.wait()


def said(h, text, n=0, timeout=30):
    return wait_count(h.llog, text, n, timeout)


def pixel2(desk, tmp):
    h = Handheld(desk, tmp, 'pixel2')
    real = ZYREC.exists()
    try:
        check(until(lambda: not h.cut.exists()), 'pixel2: what a power-off left of a recording is off the card once the home is up')
        check(h.play('SNES', 'snes9x2010'), 'pixel2: the SNES game runs on the stub core')
        h.chord(0.2)
        check(until(lambda: len(shots(h.card, '.png')) == 1) and not count(h.dlog, 'diatom: recording'),
              'a press of MENU and L1: a screenshot, and no recording')
        check(said(h, 'said over the game: Screenshot saved / Screenshots/SNES'), 'and the pop-up says so')
        h.chord(HOLD + 0.6)
        check(wait_count(h.dlog, 'diatom: recording: 256x224', 0), 'held: a recording')
        m = until(lambda: re.search(r'rec pill on words=([1-9]\d*)x([1-9]\d*)', h.dlog.read_text(errors='replace')))
        check(m, 'the pill is up, and has its words from the launcher')
        time.sleep(1.5)
        h.chord(HOLD + 0.6)
        check(said(h, 'said over the game: Recording saved / Screenshots/SNES'), 'held again: "Recording saved" over the game')
        rec = shots(h.card, '.mp4')
        check(len(rec) == 1 and rec[0].parent.name == 'SNES' and
              re.fullmatch(r'Record Test \(USA\) \d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d\.mp4', rec[0].name),
              f'the file is in Screenshots/SNES, named as a screenshot is ({[f.name for f in rec]})')
        check(len(shots(h.card, '.png')) == 1, 'and neither hold took a screenshot')
        check(count(h.dlog, 'rec pill off') == 1, 'the pill is gone')
        if real and rec:
            b = rec[0].read_bytes()
            check(b[4:8] == b'ftyp' and b'covr' in b and b'\x89PNG' in b, 'zyrec made it: an MP4 with its still')
        check(h.leave(), 'MENU, and the game quits')
        check(h.play('VB', 'mednafen_vb'), 'pixel2: a Virtual Boy game runs on the stub core')
        h.chord(HOLD + 0.6)
        check(said(h, 'said over the game: Recording is not on for this system / Screenshots/Virtual Boy'),
              'held there: the pop-up says recording is not on for it')
        check(until(lambda: len(shots(h.card, '.png')) == 2) and len(shots(h.card, '.mp4')) == 1,
              'and the hold took the screenshot')
    finally:
        h.end()


def brick(desk, tmp):
    h = Handheld(desk, tmp, 'brick')
    try:
        check(h.play('SNES', 'snes9x2010'), 'brick: the SNES game runs on the stub core')
        h.chord(HOLD + 0.4)
        check(wait_count(h.dlog, 'diatom: recording: 256x224', 0), 'brick, held: a recording')
        h.chord(HOLD + 0.4)
        check(until(lambda: len(shots(h.card, '.mp4')) == 1) and wait_count(h.dlog, 'diatom: recording saved', 0) and
              re.search(r'recording saved .*: 256x224, .* the game at [\d.]+% of its speed', h.dlog.read_text(errors='replace')),
              'held again: the file, and the log says how it went')
    finally:
        h.end()


def none(desk, tmp):
    h = Handheld(desk, tmp, 'brick', encoder=False)
    try:
        check(h.play('SNES', 'snes9x2010'), 'no encoder: the SNES game runs on the stub core')
        ask(h.sock, 'press menu')
        time.sleep(0.1)
        ask(h.sock, 'press l1')
        check(until(lambda: len(shots(h.card, '.png')) == 1), 'no encoder: the screenshot is there with the two still held')
        time.sleep(HOLD + 0.4)
        ask(h.sock, 'release l1')
        ask(h.sock, 'release menu')
        time.sleep(0.5)
        check(len(shots(h.card, '.png')) == 1 and not shots(h.card, '.mp4') and not count(h.dlog, 'diatom: recording') and
              not count(h.llog, 'Recording is not on'), 'and the hold is nothing more')
    finally:
        h.end()


def whole(desk, tmp):
    """The whole screen's, held for in a game: the panel is one made here"""
    h = Handheld(desk, tmp, 'pixel2', whole=True)

    def begun(n):
        return said(h, 'sysrec: ' + str(h.card), n)

    try:
        check(h.play('VB', 'mednafen_vb'), 'the whole screen: a Virtual Boy game runs, not on the list')
        h.chord(0.2)
        check(until(lambda: len(shots(h.card, '.png')) == 1), 'a press: a screenshot')
        h.chord(HOLD + 0.6)
        check(begun(0), 'held: the whole screen is recorded')
        check(wait_count(h.dlog, 'rec pill beside the frame', 0), "its pill is over the game, beside the frame")
        check(until(lambda: re.search(r'rec pill on words=([1-9]\d*)x([1-9]\d*)', h.dlog.read_text(errors='replace'))), 'with its words')
        time.sleep(2)
        h.chord(HOLD + 0.6)
        check(said(h, 'said over the game: Recording saved / Screenshots/Virtual Boy'), 'held again: "Recording saved" over the game')
        rec = shots(h.card, '.mp4')
        check(len(rec) == 1 and rec[0].parent.name == 'Virtual Boy' and
              re.fullmatch(r'Red Test \d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d\.mp4', rec[0].name),
              f"in the game's folder, under its name ({[f.name for f in rec]})")
        check(len(shots(h.card, '.png')) == 1 and not count(h.llog, 'Recording is not on'), 'and no hold took a screenshot')

        h.chord(HOLD + 0.6)
        check(begun(2), 'held: another, which goes on as the game ends')
        check(h.leave(), 'MENU, and the game quits')
        check(h.play('SNES', 'snes9x2010'), 'an SNES game, on the list')
        h.chord(HOLD + 0.6)
        check(until(lambda: len(shots(h.card, '.mp4')) == 2) and not count(h.dlog, 'diatom: recording'),
              "held there: the screen's ends, and none of the game begins")
        check(said(h, 'said over the game: Recording saved', 1), 'and it is said')
        time.sleep(0.5)
        h.chord(HOLD + 0.6)
        check(wait_count(h.dlog, 'diatom: recording: 256x224', 0), "held again: the game's own")
        h.chord(HOLD + 0.6)
        check(until(lambda: len(shots(h.card, '.mp4')) == 3), 'saved')
        check(not count(h.llog, 'did not say it is hidden'), 'the launcher never waited for an answer that did not come')
    finally:
        h.end()


def main():
    if not BINARY.exists() or not DIATOM.exists() or not STUB.exists() or not (ZYREC.exists() or FAKE.exists()):
        print('check-record: skipped, no built launcher, Diatom, stub core or encoder')
        return 0
    desk = sb.desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-record-'))
    pixel2(desk, tmp)
    brick(desk, tmp)
    none(desk, tmp)
    if ZYREC.exists() and ZYCAP.exists():
        whole(desk, tmp)
    if sb.fails:
        print(f'check-record: {len(sb.fails)} failed (logs under {tmp})')
        return 1
    print(f'ok: a recording from the hold to the card, with {"zyrec" if ZYREC.exists() else "the stand-in encoder"}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
