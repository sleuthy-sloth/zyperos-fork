#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pmcard: PortMaster's ports on the second card.

1. launch.sh's run_port (sd/zyperos/launch.sh with the R36S's device.sh, its
   paths moved to a scratch folder and the device's commands stood in for),
   given the launcher's request, starts PortMaster with HM_PORTS_DIR and
   HM_SCRIPTS_DIR, the two PortMaster takes its ports' folder from:
     - the request's sixth field and the second card mounted: both that
       folder, made where the card has none;
     - no card mounted: neither, and nothing made under the empty mount;
     - no sixth field: neither;
     - another port given one: neither, it is PortMaster's alone.
2. The real launcher (build-native/zyperos, make native) in desk mode's dummy
   window as the R36S, PortMaster on the system card and a second card with a
   port on it: Storage's Second Card tab has Use for PortMaster under Use for
   Games, Off; A turns it On; PortMaster's details page then says Install
   Ports On, Second Card, and A there turns the same answer both ways; A on
   PortMaster writes the request with that card's Ports folder, and with the
   system card chosen, or the second card out, without it.
Every wait of the walk is for an event (tools/deskwalk.py).

    python3 tools/pmcard-check.py          (make check-pmcard, after make native)
"""
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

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


# ---- 1. launch.sh ----------------------------------------------------------

def put(path, text, run=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if run:
        path.chmod(0o755)


def launch_sh(tmp):
    d = tmp / 'sh'
    card, card2, bin_ = d / 'card', d / 'second', d / 'bin'
    zy, ports = card / 'ZyperOS', card / 'Roms/Ports'
    said = d / 'said'

    def edit(src):
        text = src.read_text()
        if src.name == 'launch.sh':
            for pat in ('/mnt/SDCARD2', '/proc/mounts', '/tmp/'):
                check(pat in text, f'launch.sh has {pat}')
        return (text.replace('/tmp/', f'{d}/tmp/').replace('/mnt/SDCARD2', str(card2))
                .replace('/mnt/SDCARD', str(card)).replace('/proc/mounts', str(d / 'mounts'))
                .replace('/usr/share/zyperos/card', str(d / 'seed')).replace('/dev/kmsg', str(d / 'kmsg')))

    def run(script, folder, is_mounted):
        """What the script saw of the two, or None when it never ran"""
        shutil.rmtree(d, ignore_errors=True)
        for p in (zy, bin_, d / 'tmp', card2, card / '.userdata/r36s', ports / 'PortMaster'):
            p.mkdir(parents=True)
        put(zy / 'launch.sh', edit(ROOT / 'sd/zyperos/launch.sh'))
        put(zy / 'device.sh', edit(ROOT / 'sd/r36s/device.sh') + '\ndevice_radios() { :; }\n')
        shutil.copytree(ROOT / 'res/portmaster', zy / 'portmaster')
        put(d / 'mounts', f'/dev/mmcblk1p1 {card2} exfat rw 0 0\n' if is_mounted else '')
        for c in ('poweroff', 'reboot', 'sync', 'dmesg', 'killall'):
            put(bin_ / c, '#!/bin/sh\n:\n', True)
        put(bin_ / 'pidof', '#!/bin/sh\nexit 1\n', True)
        put(bin_ / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\n'
                             'os.execvp(sys.argv[1], sys.argv[1:])\n', True)
        put(zy / 'diatom', '#!/bin/sh\nexit 0\n', True)
        put(zy / 'portkeys', '#!/bin/sh\ntrap "exit 0" TERM\nwhile :; do sleep 0.05; done\n', True)
        fields = [str(ports / script), '', 'PRT', 'stretch']
        if folder:
            fields += ['', str(card2 / folder)]
        put(d / 'request', '\t'.join(fields) + '\n')
        put(zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in -*) exit 0 ;; esac
n=$(cat "{d}/runs" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/runs"
if [ $n = 1 ]; then cp "{d}/request" "{d}/tmp/zyperos_port"; else : > "{d}/tmp/zyperos_poweroff"; fi
exit 0
''', True)
        port = f'#!/bin/bash\necho "${{HM_PORTS_DIR-none}}|${{HM_SCRIPTS_DIR-none}}" > "{said}"\n'
        put(ports / script, port)
        put(ports / 'PortMaster/PortMaster.sh', port)
        env = {k: v for k, v in os.environ.items() if not k.startswith('HM_')}
        env['PATH'] = f'{bin_}:{env["PATH"]}'
        try:
            subprocess.run(['sh', str(zy / 'launch.sh')], env=env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
        except subprocess.TimeoutExpired:
            check(False, 'launch.sh ended (it ran 60 s)')
        return said.read_text().strip() if said.exists() else None

    print('launch.sh, PortMaster with the second card\'s folder:')
    want = str(card2 / 'roms/ports')
    got = run('PortMaster.sh', 'roms/ports', True)
    check(got == f'{want}|{want}', f'HM_PORTS_DIR and HM_SCRIPTS_DIR are that folder ({got})')
    check(Path(want).is_dir(), 'and it is made on a card that has none')
    got = run('PortMaster.sh', 'roms/ports', False)
    check(got == 'none|none', f'no card mounted: the system card\'s, as it always was ({got})')
    check(not (card2 / 'roms').exists(), 'and nothing made under the empty mount')
    got = run('PortMaster.sh', None, True)
    check(got == 'none|none', f'no folder in the request: the system card\'s ({got})')
    got = run('Star Farm.sh', 'roms/ports', True)
    check(got == 'none|none', f'another port is given neither ({got})')


# ---- 2. the launcher --------------------------------------------------------

ASK = 'A second card is in TF2'
ROW = 'Use for PortMaster'
ON = 'Install Ports On'


def mounted(mount):
    return ('seq 1\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n'
            f'label GAMES\nserial 1A2B-3C4D\nsize 255870000000\nmount {mount}\n')


def drawn(w, text):
    return dw.until(lambda: any(text in d for d in w.drawn()), 15)


def go_home(w):
    for _ in range(6):
        if w.at('systems'):
            return True
        w.step('b', None)
    return w.at('systems')


def to_portmaster(w):
    """The Ports shelf, on PortMaster's entry"""
    if not go_home(w) or not w.to('right', 'PRT', 'systems', most=40) or not w.step('a', 'games'):
        return False
    return w.at('games', 'PortMaster') or w.to('right', 'PortMaster', 'games', most=40)


def launcher(tmp):
    binary = ROOT / 'build-native/zyperos'
    if not binary.is_file():
        check(False, f'{binary} (make native)')
        return
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    card, c2, state, flags = tmp / 'card', tmp / 'card2', tmp / 'cardslot-state', tmp / 'flags'
    rs.portdocs_card(card)
    desk.card_sounds(card)
    pm = card / 'Roms/Ports/PortMaster'
    pm.mkdir(parents=True, exist_ok=True)
    (pm / 'pugwash').touch()
    ports = c2 / 'roms/ports'
    ports.mkdir(parents=True)
    shutil.copy(ROOT / 'tools/fixtures/ports/Star Farm.sh', ports / 'Second Farm.sh')
    flags.mkdir()
    system = tmp / 'system-cardslot'
    system.write_text('has cardslot\n')
    dw.write_whole(state, mounted(c2))
    env = desk.card_env(card, None)
    env.update(ZYPEROS_CARDSLOT_STATE=str(state), ZYPEROS_CARDSLOT_CTL=str(tmp / 'none'), ZYPEROS_CARD2=str(c2),
               ZYPEROS_SYSTEM_FILE=str(system), ZYPEROS_FLAG_DIR=str(flags), SDL_VIDEODRIVER='dummy',
               SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1')
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    request = flags / 'zyperos_port'
    procs = []

    def start(name):
        sock = Path(tempfile.gettempdir()) / f'zypm-{os.getpid()}-{name}.sock'
        sock.unlink(missing_ok=True)
        log = tmp / f'{name}.log'
        p = subprocess.Popen([str(binary), '--device', 'r36s'], env=dict(env, ZYPEROS_DESK_SOCK=str(sock)),
                             stdout=open(log, 'w'), stderr=subprocess.STDOUT)
        procs.append((p, sock))
        return dw.Walk(sock, p, log)

    def stop():
        p, sock = procs[-1]
        if p.poll() is None:
            p.kill()
        p.wait()
        sock.unlink(missing_ok=True)

    def asked(w):
        """A on PortMaster: the request's fields"""
        request.unlink(missing_ok=True)
        w.press('a')
        ok = dw.until(request.exists, 15)
        got = request.read_text().rstrip('\n').split('\t') if ok else []
        stop()
        for f in flags.iterdir():
            f.unlink()
        (card / 'ZyperOS/.last').unlink(missing_ok=True)
        return got

    try:
        print('the launcher, Storage\'s Second Card tab:')
        w = start('one')
        check(w.up() and dw.until(lambda: w.at(ASK), 20) and w.step('a', 'systems'), 'its games added')
        ok = w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') != '')
        for _ in range(8):
            if not ok or w.at('System'):
                break
            w.step('r1', None)
        check(ok and w.to('down', 'Storage', 'System', most=24) and w.step('a', 'System Card') and
              w.step('r1', 'Second Card', 'Use for Games'), 'on it')
        check(w.step('down', 'Second Card', ROW), f'{ROW}, under Use for Games')
        check(drawn(w, 'PortMaster installs ports on the system card.'), 'Off at first, and it says so')
        w.press('a')
        check(drawn(w, 'PortMaster now uses this card') and
              drawn(w, 'PortMaster installs ports on this card'), 'A: On')

        print('PortMaster\'s details page:')
        check(to_portmaster(w) and w.step('x', 'PortMaster'), 'X on its entry')
        check(w.to('down', ON, most=24) and drawn(w, 'Second Card'), f'{ON}, Second Card: the same answer')
        w.press('a')
        check(drawn(w, 'System Card'), 'A: System Card')
        w.press('right')
        check(drawn(w, 'Second Card'), 'Right: Second Card again')
        check(w.step('b', 'games', 'PortMaster'), 'back on the shelf')
        got = asked(w)
        check(len(got) == 6 and got[0].endswith('/PortMaster.sh') and got[4] == '' and got[5] == str(ports),
              f'A on PortMaster: the request has the second card\'s Ports folder ({got[1:]})')

        print('the system card chosen:')
        w = start('two')
        check(w.up('systems') and to_portmaster(w) and w.step('x', 'PortMaster') and w.to('down', ON, most=24),
              f'{ON} again')
        w.press('a')
        check(drawn(w, 'System Card') and w.step('b', 'games', 'PortMaster'), 'A: System Card')
        got = asked(w)
        check(len(got) == 4, f'the request has no folder ({got[1:]})')

        print('the second card chosen, and out:')
        subprocess.run([str(binary), '--set', 'card2pm.1A2B-3C4D=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        dw.write_whole(state, 'seq 2\nstate absent\nslot TF2\n')
        w = start('three')
        check(w.up('systems') and to_portmaster(w) and w.step('x', 'PortMaster'), 'PortMaster\'s details page')
        check(ON not in w.drawn(), f'no {ON} row with one card in')
        check(w.step('b', 'games', 'PortMaster'), 'back on the shelf')
        got = asked(w)
        check(len(got) == 4, f'the request has no folder ({got[1:]})')
    finally:
        for p, sock in procs:
            if p.poll() is None:
                p.kill()
            p.wait()
            sock.unlink(missing_ok=True)


def main():
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-pmcard-')).resolve()
    try:
        launch_sh(tmp)
        launcher(tmp)
        if fails:
            for log in sorted(tmp.glob('*.log')):
                print(f'--- {log.name}\n' + '\n'.join(log.read_text(errors='replace').splitlines()[-12:]))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-pmcard: {len(fails)} failed')
        return 1
    print('ok pmcard: PortMaster keeps its ports on the card chosen in Storage or on its details page, and on '
          'the system card with no second one in')
    return 0


if __name__ == '__main__':
    sys.exit(main())
