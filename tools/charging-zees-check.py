#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-charging-zees: the charging screen's z's are Zyper's own pixel z's
(DESIGN.md 10.1 and 11.25), the same art as Try It's sleeper's, not letters.

The real launcher's shot of the charging screen (--charging MS) as the Brick,
whose panel is the screen's 1024 x 768, so a shot's pixels are the panel's,
in Beard and in Salt & Pepper, at a moment the first z shows whole
(zyper-z's half, past the 900 ms they come in over: src/zyperbody.c's
zy_zee_at). Right of his head and over his middle:
  - the first z, a z of 4 x 4 cells of the beard's white (#E4E2D8), each
    cell his head's (4 of the Pixel 2's pixels: 6 of the Brick's) and all
    one color, every cell beside its white his outline (#2B2D2C), the cell
    round him, and the box's corners neither (the ground there): its
    outline's box 6 x 6 of those cells exactly;
  - no z, z or Z drawn as text (the launcher says each string it draws).

    python3 tools/charging-zees-check.py          (make check-charging-zees, after make native)
    python3 tools/charging-zees-check.py --binary PATH
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BEARD = (0xE4, 0xE2, 0xD8)
OUT = (0x2B, 0x2D, 0x2C)
CELL = 6               # his head's cell at 211 units on the Brick: round(4 / 0.625)
Z = ['1111', '0010', '0100', '1111']
# A moment the first z is whole: half of zyper-z (3000 ms), past its 900 ms in
AT = 4500
# His head: 211 units tall about (512, 198), 236.9 of 250.6 as wide as tall
HEAD_RIGHT = 512 + 211 * 236.9 / 250.6 / 2
MIDDLE = 198
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def png_pixels(path):
    """An 8-bit RGB or RGBA PNG's size and rows of bytes, no Pillow"""
    data = Path(path).read_bytes()
    w, h, depth, ctype = struct.unpack('>IIBB', data[16:26])
    at, idat = 8, b''
    while at < len(data):
        n = struct.unpack('>I', data[at:at + 4])[0]
        if data[at + 4:at + 8] == b'IDAT':
            idat += data[at + 8:at + 8 + n]
        at += 12 + n
    raw = zlib.decompress(idat)
    bpp = 4 if ctype == 6 else 3
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return w, h, bpp, rows


def shot(binary, tmp, theme):
    card = tmp / 'card'
    for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web'):
        (card / d).mkdir(parents=True, exist_ok=True)
    (card / 'ZyperOS/systems.cfg').write_text((ROOT / 'config/systems.cfg').read_text())
    out = tmp / f'charging-{theme}.png'
    env = dict(os.environ, ZYPEROS_HEADLESS='1', SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software',
               SDL_AUDIODRIVER='dummy', ZYPEROS_ROOT=str(card / 'ZyperOS'), ZYPEROS_CARD=str(card),
               ZYPEROS_ROMS=str(card / 'Roms'), ZYPEROS_USERDATA=str(card / 'userdata'),
               ZYPEROS_SHARED=str(card / 'shared'), ZYPEROS_WEB=str(card / 'web'),
               ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'))
    r = subprocess.run([str(binary), '--shot', str(out), '--theme', theme, '--device', 'brick',
                        '--charging', str(AT)], env=env, capture_output=True, text=True, timeout=60)
    return out if out.exists() else None, r.stdout + r.stderr


def first_z(path):
    """The first z, the one whole now: the box of its outline, the only
    pixels right of his head and over his middle in his outline's color
    (the others are fading, the ground and his shadow on Beard are lighter),
    and its cells: 1 all the beard's white, o all his outline, . neither"""
    w, h, bpp, rows = png_pixels(path)

    def px(x, y):
        return tuple(rows[y][x * bpp:x * bpp + 3])

    x0 = int(HEAD_RIGHT) + CELL
    edge = [(x, y) for y in range(0, MIDDLE - CELL) for x in range(x0, w) if px(x, y) == OUT]
    if not edge:
        return None, 'no pixel of his outline right of his head'
    left, top = min(x for x, _ in edge), min(y for _, y in edge)
    right, bottom = max(x for x, _ in edge), max(y for _, y in edge)
    if (right - left + 1, bottom - top + 1) != (6 * CELL, 6 * CELL):
        return None, f'its outline is {right - left + 1} x {bottom - top + 1} pixels at ({left}, {top}), ' \
                     f'not 6 x 6 cells of {CELL}'
    got = []
    for j in range(6):
        row = ''
        for i in range(6):
            cols = {px(left + i * CELL + a, top + j * CELL + b) for a in range(CELL) for b in range(CELL)}
            row += '1' if cols == {BEARD} else 'o' if cols == {OUT} else '.'
        got.append(row)
    return (left, top, right, bottom, got), None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-charging-zees: {binary} missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-chgz-'))
    # the first z with the cell round it, as zy_zee makes it: a cell of his
    # outline on each side of every white one (none at the box's corners,
    # which touch no white side to side: the ground, or his shadow on it)
    grid = [[Z[j - 1][i - 1] == '1' if 0 < j < 5 and 0 < i < 5 else False for i in range(6)] for j in range(6)]
    want = [''.join('1' if grid[j][i] else
                    'o' if any(0 <= j + b < 6 and 0 <= i + a < 6 and grid[j + b][i + a]
                               for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))) else '.'
                    for i in range(6)) for j in range(6)]
    for theme in ('light', 'dark'):
        print(f'the charging screen as the brick, {theme}:')
        out, log = shot(binary, tmp, theme)
        check(out is not None, f'{theme}: the shot ({log.strip().splitlines()[-1:] if log.strip() else ""})')
        if out is None:
            continue
        z, why = first_z(out)
        check(z is not None, f'{theme}: the first z, whole: {why or "found"}')
        if z is None:
            continue
        left, top, right, bottom, got = z
        check(got == want, f'{theme}: a z of whole cells, the cell round it his outline at ({left}, {top}):\n      '
              + '\n      '.join(got))
        drawn = [line.split('fit: drawn: ', 1)[1] for line in log.splitlines() if 'fit: drawn: ' in line]
        check(not any(t in ('z', 'Z') for t in drawn), f'{theme}: no z drawn as text')
    if fails:
        print(f'check-charging-zees: {len(fails)} failed (shots in {tmp})')
        return 1
    print('ok: the charging screen\'s z\'s are Zyper\'s pixel z\'s, the beard\'s white on his head\'s whole cells '
          'with his outline round them, in both themes; no letter z')
    return 0


if __name__ == '__main__':
    sys.exit(main())
