#!/usr/bin/env python3
"""Takes of 1.1.2's own screens: the r/SBCGaming video's Sync (src/r112), on the
Smart Pro and on the Brick, and the R36S 1.1.2 video's (src/r36-112).

These screens need the stand-ins tools/i18n-shots.py already sets up for
them (Sync's devices), so each picture is that tool's own shot of the
screen, by its name. The pictures are held one after another into a take, as
takes.py's shots are: video/public/footage/NAME.mp4 and NAME.json (its
length, and its cuts, where a press is seen).

    make native
    python3 video/footage/r112-shots.py [TAKE ...]

ZYPEROS_SHOT_SYNC_PEER (src/syncd.c) names the other handheld in Sync's
pages, so the Brick's side of a pairing names the Smart Pro.
"""
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'video/public/footage'
FPS = 60

spec = importlib.util.spec_from_file_location('i18nshots', ROOT / 'tools/i18n-shots.py')
M = importlib.util.module_from_spec(spec)
sys.modules['i18nshots'] = M
spec.loader.exec_module(M)


# TAKE: (device, [(shot, ms), ...], env)
TAKES = {
    # Sync on the Smart Pro: its page, Add a Handheld finding the Brick, the
    # six digits both show, paired, then Up to date
    'sp-sync': ('smartpro', [('sync-page', 900), ('sync-handheld-list', 900), ('sync-handheld-code', 2000),
                             ('sync-handheld-paired', 1400), ('sync-page-up-to-date', 2200)], {}),
    # ...and the same pairing on the Brick: its page, the Smart Pro asking,
    # the same six digits, paired, its Devices
    'brick-sync': ('brick', [('sync-page', 1800), ('sync-incoming', 2000), ('sync-handheld-paired', 1400),
                             ('sync-devices-up-to-date', 2200)], {'ZYPEROS_SHOT_SYNC_PEER': 'Smart Pro 7F2A'}),
}


def ours(name, card, tag, flags, settings=None, status=None, tree=None):
    """A shot added to the tool's list under our own name, with the tool's own stand-ins"""
    M.EXTRA[name] = (card, tag, flags)
    if settings:
        M.SHOT_SETTINGS[name] = settings
    if status:
        M.SHOT_STATUS[name] = status
    if tree:
        M.LIGHT_TREES[name] = tree
    return name


# The R36S video's (src/r36-112): an R36S-V21's light, green at rest (its
# board's other colour), so Color offers Green and Red
R36_TREE = {"sys/class/leds/red:status/device/of_node/led-1/led-high-color": "red\0",
            "sys/class/leds/red:status/device/of_node/led-1/led-low-color": "green\0"}
ours('r36x-led-page', 'demo', 'PS1', ['--lights-page', '5'], tree=R36_TREE)
for _k in (0, 1):
    ours(f'r36x-led-pick-{_k}', 'demo', 'PS1', ['--lights-pick', '5', '--pick-at', str(_k)], tree=R36_TREE)
for _k in range(4):
    ours(f'r36x-batt-list-{_k}', 'demo', 'PS1', ['--menu-tab', '1', '--menu', 'Battery Icon', '--press', 'a',
                                                 '--pick-at', str(_k)], status='10:08 24h wifi=off batt=82 eta=95 icon=bars')
for _icon in ('bars', 'both'):
    ours(f'r36x-batt-row-{_icon}', 'demo', 'PS1', ['--menu-tab', '1', '--menu', 'Battery Icon'],
         status=f'10:08 24h wifi=off batt=82 eta=95 icon={_icon}')
for _b in ('menu', 'r3', 'l3', 'select'):
    ours(f'r36x-menubutton-{_b}', 'demo', 'PS1', ['--hotkeys', '110', '--menu-button', _b])
NES_GM = ['--screen', 'games', '--backdrop',
          str(Path.home() / 'Library/Caches/zyperos-readme-art/Nintendo_-_Nintendo_Entertainment_System/Named_Snaps/Super Mario Bros. 3 (USA).png')]
ours('r36x-same-gm', 'demo', 'NES', NES_GM + ['--gamemenu', '4', '--player2', 'none'])
ours('r36x-same-pick', 'demo', 'NES', NES_GM + ['--player2', 'pick-same'])
ours('r36x-same-on', 'demo', 'NES', NES_GM + ['--player2', 'same'])
ours('r36x-same-gm-on', 'demo', 'NES', NES_GM + ['--gamemenu', '4', '--player2', 'same'])
ours('r36x-np', 'demo', 'MP4', ['--nowplaying', '0', '0', '83'])
TAKES.update({
    # Sync on the R36S, with a Pixel 2 (its USB Wi-Fi adapter in): its page, Add a
    # Handheld finding the Pixel 2, the six digits both show, paired, Up to date
    'r36-sync': ('r36s', [('sync-page', 900), ('sync-handheld-list', 900), ('sync-handheld-code', 2000),
                          ('sync-handheld-paired', 1400), ('sync-page-up-to-date', 2200)], {'ZYPEROS_SHOT_SYNC_PEER': 'Pixel 2 7F2A'}),
    # ...and the Pixel 2's side of it, a picture for its screen in the room
    'p2-sync': ('pixel2', [('sync-incoming', 2000), ('sync-handheld-paired', 2000)], {'ZYPEROS_SHOT_SYNC_PEER': 'R36S 1A2B'}),
    # The second card on the R36S: the question, its games joined, Storage's
    # Second Card tab, a game's Card row
    'r36-card2': ('r36s', [('ask-card2-ask-top', 1700), ('card2-pop-joined', 1400), ('storage-card2', 2000),
                           ('card2-info-second', 1600)], {}),
    'r36-twosaves': ('r36s', [('sync-loading-getting', 2200), ('sync-conflict', 3200)], {}),
    'r36-led': ('r36s', [('r36x-led-page', 4000)], {}),
    'r36-battery': ('r36s', [('r36x-batt-row-bars', 1100), ('r36x-batt-list-0', 400), ('r36x-batt-list-1', 600),
                             ('r36x-batt-list-2', 600), ('r36x-batt-list-3', 800), ('r36x-batt-row-both', 2200)], {}),
    'r36-menubutton': ('r36s', [('r36x-menubutton-menu', 1300), ('r36x-menubutton-r3', 1100), ('r36x-menubutton-l3', 1100),
                                ('r36x-menubutton-select', 1800)], {}),
    'r36-report': ('r36s', [('report-off', 2600), ('report-what', 2400)], {}),
    'r36-same': ('r36s', [('r36x-same-gm', 1200), ('r36x-same-pick', 1500), ('r36x-same-on', 1700), ('r36x-same-gm-on', 1700)], {}),
    'r36-lock': ('r36s', [('r36x-np', 1800), ('mp4-locked-music', 3000)], {}),
})

# The TrimUI 1.1.2 video's (src/tu-112), recorded from a build with 1.1.2's
# own pages (the new Player 2 page among them): the Brick Pro and the Smart
# Pro S close up (each one's own drawing in the tutorial, then its LED Lights
# zones), and the room's Brick and Smart Pro
TAKES.update({
    'tu-bp-solo': ('brickpro', [('tour-a', 1800), ('lights-zones-back', 2200)], {}),
    'tu-sps-solo': ('smartpros', [('tour-a', 1800), ('lights-zones', 2200)], {}),
    'tu-sp-sync': ('smartpro', [('sync-page', 900), ('sync-handheld-list', 900), ('sync-handheld-code', 2000),
                                ('sync-handheld-paired', 1400), ('sync-page-up-to-date', 2200)], {}),
    'tu-brick-sync': ('brick', [('sync-page', 1800), ('sync-incoming', 2000), ('sync-handheld-paired', 1400),
                                ('sync-devices-up-to-date', 2200)], {'ZYPEROS_SHOT_SYNC_PEER': 'Smart Pro 7F2A'}),
    # LED Lights on the Smart Pro: its rows, Color's list on Purple, Effect's on Breathe, Brightness's
    'tu-sp-led': ('smartpro', [('lights-rest', 1000), ('lights-color', 1400), ('lights-effect-breathe', 1300),
                               ('lights-glow', 1300)], {}),
    # FN Switch on the Brick: its row, then its list, each job in turn
    'tu-brick-fn': ('brick', [('menu-fnswitch', 1200)] +
                    [(f'menu-fnswitch-list-{j}', 800) for j in ('mute', 'ffwd', 'night', 'lightsoff')] +
                    [('menu-fnswitch-list-wifioff', 1400)], {}),
    'tu-brick-battery': ('brick', [('r36x-batt-row-bars', 1100), ('r36x-batt-list-0', 400), ('r36x-batt-list-1', 600),
                                   ('r36x-batt-list-2', 600), ('r36x-batt-list-3', 800), ('r36x-batt-row-both', 2200)], {}),
    'tu-brick-same': ('brick', [('r36x-same-gm', 1200), ('r36x-same-pick', 1500), ('r36x-same-on', 1700),
                                ('r36x-same-gm-on', 1700)], {}),
    'tu-sp-report': ('smartpro', [('report-off', 2600), ('report-what', 2400)], {}),
    'tu-brick-lock': ('brick', [('r36x-np', 1800), ('mp4-locked-music', 3000)], {}),
})


def shoot(device, names, env, keep):
    old = {k: os.environ.get(k) for k in env}
    os.environ.update(env)
    try:
        shots = M.shot_list(names)
        missing = [n for n in names if n not in shots]
        if missing:
            sys.exit(f'no shot called {", ".join(missing)}')
        res = M.run_language('en', shots, ROOT / 'build-native/zyperos', keep, theme='light', device=device)
    finally:
        for k, v in old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
    return res


def make_take(name, device, seq, env):
    with tempfile.TemporaryDirectory(prefix=f'r112-{name}-') as tmp:
        keep = Path(tmp)
        shoot(device, sorted({s for s, _ in seq}), env, keep)
        listing, total, cuts = [], 0, []
        for i, (shot, ms) in enumerate(seq):
            png = keep / f'{shot}.png'
            if not png.is_file():
                sys.exit(f'{name}: {shot} was not drawn')
            if i:
                cuts.append(round(total))
            listing.append((png, ms))
            total += ms
        lst = keep / 'list.txt'
        lst.write_text(''.join(f"file '{p}'\nduration {ms / 1000:.6f}\n" for p, ms in listing) +
                       f"file '{listing[-1][0]}'\n")
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', str(lst),
                        '-vf', f'fps={FPS},scale=out_color_matrix=bt709:out_range=tv', '-c:v', 'libx264',
                        '-preset', 'fast', '-crf', '10', '-pix_fmt', 'yuv420p', '-color_range', 'tv',
                        '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709',
                        '-movflags', '+faststart', str(OUT / f'{name}.mp4')], check=True)
        (OUT / f'{name}.json').write_text(json.dumps({'fps': FPS, 'ms': round(total), 'cuts': cuts}) + '\n')
        stills = OUT.parent / 'stills' / name
        if stills.exists():
            shutil.rmtree(stills)
        stills.mkdir(parents=True)
        for png, _ in listing:
            shutil.copyfile(png, stills / png.name)


def main():
    only = sys.argv[1:] or list(TAKES)
    unknown = [t for t in only if t not in TAKES]
    if unknown:
        sys.exit(f'no take called {", ".join(unknown)}; there are {", ".join(TAKES)}')
    OUT.mkdir(parents=True, exist_ok=True)
    for name in only:
        make_take(name, *TAKES[name])
        print(name, flush=True)
    index = {p.stem: json.loads(p.read_text()) for p in sorted(OUT.glob('*.json')) if p.stem != 'index'}
    (OUT / 'index.json').write_text(json.dumps(index) + '\n')


if __name__ == '__main__':
    main()
