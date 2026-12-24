#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-desk: desk mode (src/device/desk.h, tools/desk), in SDL's dummy
window, so no window opens: the host launcher as each handheld tools/desk
runs (every one in config/handhelds) on tools/desk's sample card, driven
over its control socket. The card has the interface sounds (design/sounds, as
mk/payload.sh puts them on a card), and the launcher reads every one. Each
one's panel is its size as its profile says it and tools/desk reads it (a
shot is the panel's pixels: 640x480, 1024x768, 1280x720...), the
zoom and the handheld around the screen change the window and come back in `state`, a
press is held until let go, a tap's frame is timed, a late answer to a client
already gone is dropped with the launcher still answering the next one, and
`quit` ends it.
build-native/zyperos must be built (make native)."""
import importlib.machinery
import importlib.util
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def ask(sock, line, timeout=30):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    out = b''
    while True:
        b = s.recv(4096)
        if not b:
            break
        out += b
    return json.loads(out.decode() or '{}')


def png_size(path):
    with open(path, 'rb') as f:
        head = f.read(24)
    return struct.unpack('>II', head[16:24]) if head[:8] == b'\x89PNG\r\n\x1a\n' else None


def run(desk, tmp, device, size):
    card = tmp / device
    desk.make_card(card, device, False)
    # The interface sounds: without them the menus are silent
    # (src/uisound_out.c's "sounds missing or unreadable")
    wavs = sorted(w.relative_to(ROOT / 'design/sounds') for w in (ROOT / 'design/sounds').glob('*/*.wav'))
    check(wavs and all((card / 'ZyperOS/res/sounds' / w).is_file() for w in wavs),
          f'{device}: the card has the interface sounds ({len(wavs)} in design/sounds)')
    sock = Path(tempfile.gettempdir()) / f'zyperos-deskcheck-{os.getpid()}-{device}.sock'
    flags = tmp / f'{device}-flags'
    flags.mkdir()
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / f'{device}-ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    log = open(tmp / f'{device}.log', 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=log, stderr=subprocess.STDOUT)
    try:
        # Waits below end as soon as what they wait for holds; their
        # ceilings are only how long a loaded machine may take (2026-11-24:
        # 5 s for the first screen was a guess at one, under make check's
        # parallel run)
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        check(sock.exists(), f'{device}: the control socket is up')
        if not sock.exists():
            print((tmp / f'{device}.log').read_text()[-2000:])
            return
        st = ask(sock, 'state')
        check(st.get('device') == device and st.get('panel') == list(size),
              f'{device}: state says the {size[0]}x{size[1]} panel ({st})')
        end = time.time() + 30
        while not st.get('screen') and time.time() < end:
            time.sleep(0.05)
            st = ask(sock, 'state')
        check(st.get('screen') == 'systems' and isinstance(st.get('cursor'), int) and st['cursor'] >= 0
              and st.get('focus'), f'{device}: state names the shelf\'s screen, cursor and focus ({st})')
        shot = tmp / f'{device}.png'
        r = ask(sock, f'shot {shot}')
        check(r.get('ok') and png_size(shot) == size, f'{device}: a shot is the panel, {png_size(shot)}')
        ask(sock, 'press menu')
        held = ask(sock, 'state').get('held')
        ask(sock, 'release menu')
        check(held == ['menu'] and ask(sock, 'state').get('held') == [],
              f'{device}: a press is held until let go ({held})')
        # The tap's time is the launcher's, from the press to the frame it
        # shows in. Both are inside this ask, so it is no more than the
        # ask's own time on this side: a bound a loaded machine stretches
        # with it, where a fixed 1000 ms did not (2026-11-24). A time from a
        # stale press, or from the wrong clock, is still over it.
        t0 = time.monotonic()
        lat = ask(sock, 'latency down')
        took = (time.monotonic() - t0) * 1000
        ms = lat.get('press_to_present_ms')
        check(lat.get('ok') and ms is not None and 0 <= ms <= took + 0.1,
              f'{device}: a tap is timed to its frame ({ms} ms, in an ask of {took:.1f} ms)')
        # An answer that comes late, to a client gone by then (as a line
        # read only when the launcher looks at the socket again after a
        # game): a wait for a frame on the still shelf, its client closed
        # at once; a press draws the frame, the answer goes to nobody, and
        # the launcher still answers the next client. A write to the gone
        # one raised SIGPIPE and ended it.
        gone = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        gone.connect(str(sock))
        gone.sendall(b'wait-frames 1\n')
        gone.close()
        time.sleep(0.3)
        try:
            ask(sock, 'latency up', timeout=10)
            st = ask(sock, 'state', timeout=10)
        except OSError:
            st = {}
        check(p.poll() is None and st.get('device') == device,
              f'{device}: a late answer to a client gone is dropped, and the next client answered '
              f'({"running" if p.poll() is None else f"exit {p.poll()}"})')
        if p.poll() is not None:
            return
        ask(sock, 'zoom 2')
        ask(sock, 'frame 0')
        st = ask(sock, 'state')
        check(st.get('zoom') == 2 and st.get('frame') is False, f'{device}: zoom and the handheld around the screen change ({st.get("zoom")}, {st.get("frame")})')
        bad = ask(sock, 'press nothing')
        check(bad.get('ok') is False and 'buttons' in bad.get('error', ''), f'{device}: an unknown button is refused')
        ask(sock, 'quit')
        try:
            p.wait(timeout=30)
        except subprocess.TimeoutExpired:
            pass
        check(p.poll() == 0, f'{device}: quit ends it (exit {p.poll()})')
        log.flush()
        missing = [line for line in (tmp / f'{device}.log').read_text(errors='replace').splitlines()
                   if line.startswith('uisound:') and 'missing' in line]
        check(not missing, f'{device}: the launcher reads every interface sound ({missing[0] if missing else "none missing"})')
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        log.close()
        if sock.exists():
            sock.unlink()


def main():
    if not BINARY.is_file():
        print('check-desk: build-native/zyperos missing (make native)')
        return 1
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-deskcheck-'))
    try:
        # Every handheld tools/desk runs, at the panel it reads from the
        # profile: the launcher's own `state` says the same, or it fails
        for device in desk.DEVICES:
            if device != 'desktop':
                run(desk, tmp, device, desk.PANEL[device])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'desk: {"all passed" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
