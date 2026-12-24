#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-home-mp4hint: the home's foot offers SELECT for MP4 only when MP4 has
something to play (DESIGN.md 11.1, src/home.h's home.mp4).

With nothing in Music/, Audiobooks/ or Videos/ SELECT only plays deny
(mp4_open), so a foot that still says "SELECT MP4" names a key that does
nothing: a Pixel 2 tester's card had its Music folder misplaced, the home
showed "SELECT MP4" and SELECT did nothing (2026-11-28, 1.1.1-rc.3). The
empty home's foot already followed the rule (eh_state.music).

Spotlight and Grid, light and dark, shot by the launcher itself (`--shot`):
the right of the foot, where SELECT's hint stands, is bare ground on a card
with no music and has the hint on one with a song. Gallery's foot has A there
and no SELECT, either way.
build-native/zyperos must be built (make native)."""
import os
import shutil
import subprocess
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / 'build-native/zyperos'
OUT = ROOT / 'build-native/home-mp4hint'
STATUS = '10:08 24h wifi=3 bt batt=82'
# SELECT's hint: Spotlight's from 784 (HOME_SELECT_X), the Grid's ending at
# 1000 (its margin); both on the foot's line, DS_FOOT_Y 720
FOOT = (760, 700, 1000, 742)


def fixture(name, music):
    base = OUT / name
    if base.exists():
        shutil.rmtree(base)
    for d in ('root', 'Roms', 'userdata', 'shared'):
        (base / d).mkdir(parents=True)
    rows = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
            if l.startswith('sys|') and l.split('|')[4] in ('NES', 'GB', 'SFC')]
    (base / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    for l in rows:
        f = l.split('|')
        folder = base / 'Roms' / f[2]
        folder.mkdir(parents=True, exist_ok=True)
        (folder / ('Example.' + f[7].split(',')[0])).touch()
    if music:
        song = base / 'Music/Radiohead/The Bends/01 Planet Telex.mp3'
        song.parent.mkdir(parents=True)
        song.write_bytes(b'\0' * 32)
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(base / 'root'),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf')}
    (base / 'root/.last').write_text('NES\n')
    return base, env


def shot(base, env, name, layout, theme):
    file = base / f'{name}.png'
    r = subprocess.run([str(BIN), '--shot', str(file), '--screen', 'systems', '--status', STATUS,
                        '--home', layout, '--theme', theme], env=env, cwd=ROOT,
                       capture_output=True, text=True)
    assert r.returncode == 0, (name, r.stderr[-2000:])
    return Image.open(file).convert('RGB'), r.stderr


def spread(img):
    """How far the foot's right strays from its own most common color: 0 for
    bare ground, a hint's glyph and words far more"""
    px = list(img.crop(FOOT).getdata())
    ground = max(set(px), key=px.count)
    return max(max(abs(a - b) for a, b in zip(p, ground)) for p in px)


OUT.mkdir(parents=True, exist_ok=True)
fails = []
none, env_none = fixture('none', False)
song, env_song = fixture('song', True)
for layout in ('spotlight', 'grid'):
    for theme in ('light', 'dark'):
        bare, said = shot(none, env_none, f'{layout}-{theme}', layout, theme)
        if 'no music, books or videos' not in said:
            fails.append(f'{layout} {theme}: the bare card had music after all')
        full, said = shot(song, env_song, f'{layout}-{theme}', layout, theme)
        if '1 tracks' not in said:
            fails.append(f'{layout} {theme}: the card with a song had no MP4')
        b, f = spread(bare), spread(full)
        ok_b, ok_f = b <= 8, f >= 64
        print(f'  {"ok  " if ok_b else "FAIL"} {layout} {theme}, no music: no SELECT in the foot (spread {b})')
        print(f'  {"ok  " if ok_f else "FAIL"} {layout} {theme}, a song: SELECT MP4 in the foot (spread {f})')
        if not ok_b:
            fails.append(f'{layout} {theme}: the foot offers SELECT with no music on the card')
        if not ok_f:
            fails.append(f'{layout} {theme}: the foot lost SELECT with music on the card')
if fails:
    raise SystemExit('check-home-mp4hint: ' + '; '.join(fails) + f' (shots in {OUT})')
print('check-home-mp4hint: ok')
