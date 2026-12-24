#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An R36S panel's overlay, from the device tree its own firmware boots.

    python3 plastron/scripts/r36s-panel.py STOCK.dtb [OUT.dtbo]
    python3 plastron/scripts/r36s-panel.py --clone STOCK.dtb OUT.dtbo [NAME] [--sticks TREE]
    python3 plastron/scripts/r36s-panel.py --y3506 STOCK.dtb OUT.dtbo [NAME]

R36S units ship with several panels (ZyperOS's docs/devices/r36s.md,
"Panels"), and the one ZyperOS's device tree drives is only the first. The
firmware a unit came with knows its own: its device tree's panel node holds
the panel's init sequence, its timings, its delays and its DSI settings.
This reads them out of that file (STOCK.dtb, from the unit's own card, or a
.dts) and writes a device tree overlay that puts them on ZyperOS's panel for
ROCKNIX's generic-dsi driver, which plastron's R36S kernel has built in:
OUT.dtbo, overlays/mipi-panel.dtbo by default. Copy it to the R36S card's
boot partition (R36SBOOT) as overlays/mipi-panel.dtbo, where its boot script
lays it over the device tree (board/r36s/boot-prelude.cmd).

With --clone, a clone board's whole overlay for ZyperOS's clone tree
(board/r36s/dts/rk3326-gameconsole-r36s-clone-zyperos.dts): the panel as
above, with its reset and power, the sticks' enable line, the speaker's
amplifier and the battery, from the board's stock tree (a .dtb), as
board/r36s/overlays/clone-*.dtbo are made (their README). NAME names a board
the overlay serves with others, or one whose tree names another (a vendor's
reference board). A vendor's own stock tree names no channels or
orientation for the sticks: TREE, another tree for the same board, gives
them. A tree that differs from the clone tree's lines is refused, with what
differs.

With --y3506, a Y3506 board's overlay for ZyperOS's Y3506 tree
(board/r36s/dts/rk3326-gameconsole-r36s-y3506-zyperos.dts): its panel and
its battery, from the board's stock tree. A tree whose lines differ from the
Y3506 tree's is refused, with what differs.

Needs dtc (Device Tree Compiler: `brew install dtc`, `apt install
device-tree-compiler`). Written from the formats alone: the Rockchip BSP's
panel-init-sequence (each command its data type, its delay in ms and its
length, then its bytes) and generic-dsi's panel_description lines (G for
the panel's globals, M for a mode, I for an init command), as plastron's
kernel patch 4-rocknix-panel-generic-dsi.patch reads them.
"""
import hashlib
import os
import re
import struct
import subprocess
import sys

# Panels with no enable wait, known by their init sequence (the sha256 of
# their I lines, joined by newlines). Panel 4v22, an NV3051D (stock tree
# rk3326-r36s-panel4-type2-linux.dtb): its table already ends with SLPOUT
# and 200 ms, then DISPON and 20 ms, as mainline's
# panel-newvision-nv3051d.c powers this controller up, with nothing after;
# generic-dsi's own DISPON and SLPOUT after the table do nothing in Display
# On and Sleep Out mode (New Vision's NV3052C datasheet, V01, p.46 and
# p.39; the NV3051D's own is not public). On my R36S (board V21) its boot
# logo shows 0.12 s sooner without the 120 ms. The other panels keep it:
# none of them was tested.
NO_ENABLE_WAIT = {
    '751b6b95703be8be3c7c28f2863391937cd420063a40762441206a23cd35a996': 'panel 4v22',
}

# Y3506 boards whose speaker is on an amplifier fed from the headphone
# output, though their stock tree reads as the class D with the amplifier
# line (spk-ctl-gpios, no use-ext-amplifier): the stock system plays SPK_HP,
# both outputs at once, so its tree does not say which one the amplifier
# hears. Y3506_V04_20250529 2548: on its overlay with the class D card the
# speaker stayed silent with the mux on SPK and played once headphones put
# it on HP (a tester's logs on 1.1.2, 2026-12-18), and a unit on clone-ssp2,
# an amplifier fed from HP, played its speaker.
SPEAKER_FROM_HP = {
    'Y3506_V04_20250529 2548': 'the speaker silent on SPKO, playing on HP (1.1.2 logs)',
}

# Boards whose jack a log shows reading "out" with nothing in it, each with
# its proof. jackswitch turns a speaker on the headphone output off while the
# jack says "in" on these alone (their overlays' zyperos,jack-proven at the
# root): a jack read the wrong way round would silence the handheld. A board
# goes in here with a log, never by its stock tree.
JACK_PROVEN = {
    'Y3506_V04_20250529 2548': 'nothing in it reads "headphones out" and the speaker plays, a plug "in" '
                               '(a tester\'s logs, 2026-12-23)',
    'Y3506_V05_20251215 2601': 'its line low and the speaker silent with nothing in it, high and playing with '
                               'a plug, on a card whose jack was still active low (a tester\'s logs, 2026-12-23)',
    'R36 Ultra X': 'its line low at eight starts with nothing in it and the speakers playing, high with a plug, '
                   'low again after (a tester\'s log on 1.1.2, 2026-12-24)',
}

# Boards whose stock tree writes the jack active low, though its line reads
# low with nothing in it, as on every board of this family measured so far
# (the clone tree's dts says which): nothing in the stock firmware reads the
# flag. Y3506_V05_20251215 2601: "headphones in" at each of ten starts, never a
# change, its speaker playing (a tester's logs on 1.1.2, 2026-12-21).
JACK_ACTIVE_HIGH = {
    'Y3506_V05_20251215 2601': 'its line low at ten starts of ten (1.1.2 logs)',
}


def jack_proven(model):
    """The overlay's root line for a board in JACK_PROVEN"""
    return ['\tzyperos,jack-proven;'] if model in JACK_PROVEN else []


# And the clone boards the other way round: the speaker on the RK817's class D
# (SPKO), though the stock tree names use-ext-amplifier, for the same reason.
# R36S-V12 2023-08-18 Variant 1 Panel 8 A: on the card fed from the headphone
# output a unit's speaker stayed silent with the amplifier line up and the mux
# on HP, and played on the class D card with the line up and the mux on SPK;
# another unit was silent on that card too and played on clone-v2p1, the class
# D alone (both on 1.1.2).
SPEAKER_FROM_SPKO = {
    'R36S-V12 2023-08-18 Variant 1 Panel 8 A': 'the speaker silent on HP, playing on SPKO (two units on 1.1.2)',
}

# The lights of the clone boards whose stock trees name them, for LED Lights'
# Color; a board not here keeps the clone tree's red light, with no Color
# row. Two lights: a blue LED beside the red one, each on a line of its own
# (the BSP battery's charge_blue_gpio and charge_red_gpio), blue at rest. The
# R36 Ultra's owners see a blue and a red light on their stock cards; the
# K36's and both EE clones' trees name the same two lines. The
# V12's Variant 1 Panel 3 A and Variant 3 Panel 3 and the G80C-MB Panel 8 are
# not here: their trees' two properties point at a UART's pins, not a GPIO
# bank, so their kernel lights nothing by them.
# One: the red one alone (bat_low_gpio), dark at rest.
TWO_LIGHTS = 'charge_red_gpio', 'charge_blue_gpio'
ONE_LIGHT = 'bat_low_gpio',
CLONE_LIGHTS = {
    'R36 Ultra V1': TWO_LIGHTS,
    'R36 Ultra V2': TWO_LIGHTS,
    'K36 Panel 1': TWO_LIGHTS,
    'K36 Panel 4': TWO_LIGHTS,
    'R36S-V12 EE clone Panel 1': TWO_LIGHTS,
    'R36S EE clone Panel 4': TWO_LIGHTS,
    'R36S-V12 2023-08-18 Variant 2 Panel 1': ONE_LIGHT,
    'R36S-V12 2023-08-18 Variant 2 Panel 1 A': ONE_LIGHT,
}
CLONE_RED_LED = (0, 17, 0)     # the clone tree's red:status

# Panels whose stock trees give another panel's size, known by their init
# sequence as above: (width, height) in mm, what the overlay's G line says
# instead. The R36S Plus's ST7703, 720x720 (board R36S Plus-V20 2025-03-18):
# all three of its stock trees (dArkOSen-R36S's, dArkOSRE-R36's and
# arkos4clone's) say 153 x 85, a 16:9 panel's, for a 4.0 in square, 71.8 mm
# a side by its diagonal (no unit measured yet). The R46H's two panels
# (boards HL-R46H-V20 2025-09-09, 1024x768, and HL-R46H-V22 2026-03-12,
# 640x480): their stock trees say the R36S's 52 x 70, for a 4.0 in 4:3
# glass, 81.3 x 61.0 by its diagonal (no unit measured yet). The R36 Ultra
# X's 1024x768: its stock tree says 153 x 85, a 16:9 panel's, for a 4.5 in
# 4:3 glass, 91.4 x 68.6 by its diagonal (no unit measured yet).
PANEL_SIZE = {
    '2819d4e2bab93b8616025875d5ce965db86a65af7154ceea8cc6fae179a7624b': (72, 72, 'the R36S Plus\'s 4.0 in square'),
    '7d3c3e91cd836c9e457053fcfd65d347723fd205705d569052e1994413d53b2d': (81, 61, 'the R46H\'s 4.0 in at 4:3 (V20)'),
    '118338bb43f6d5b64fbc2b67417091491ebe9a90764314019ba85462fa673bab': (81, 61, 'the R46H\'s 4.0 in at 4:3 (V22)'),
    '088c75b09269105fed383c0a1eb42786aabbde472c530e7904f4a6cc15e9017f': (91, 69, 'the R36 Ultra X\'s 4.5 in at 4:3'),
}

# Panels that light only as the vendor's kernel drives them, known by their
# init sequence as above: (mode, what the panel is). Their overlay keeps the
# stock tree's DSI flags (a continuous clock), asks the DSI host to leave the
# clock lane in LP-11 while the sequence goes out (zyperos,init-lp-clock,
# plastron's kernel patch 9-dw-mipi-dsi-panel-init-lp-clock.patch), and takes
# this mode. The 1024x768 panel of the R46H and R45H boards: its stock trees
# say 60 MHz with a back porch of 86 (60.0 Hz) or 60 (61.3 Hz), and mainline
# gives that clock a 450 Mbit/s lane where the vendor's kernel gives 400. A
# unit with an HL-R45H-V22, the same sequence, lit with this mode and that
# order: 60.0 Hz, 392 Mbit/s a lane. With this mode alone it showed stripes;
# the order with the stock mode was not tried. The R36 Ultra X's 1024x768,
# on a controller whose pages are selected the same way (EE 01 to EE 0F),
# needs none of this: it lit on 1.1.2 with its stock tree's own numbers, 62
# MHz and the clock lane running (Board 272, 2026-12-24).
VENDOR_LINK = {
    '7d3c3e91cd836c9e457053fcfd65d347723fd205705d569052e1994413d53b2d': (
        {'clock': 52272, 'h': (1024, 24, 8, 33), 'v': (768, 16, 8, 8)}, 'the R46H\'s 1024x768 panel'),
}

# Clone boards whose panel wants the link its stock tree sets up, known by the
# board, as other boards light the same panel (the same init sequence) with the
# flag above: (the stock tree's mode, by its name, why). They keep the stock
# DSI flags, a clock that never stops between lines, and take that mode.
# R36S-V12 2023-08-18 Variant 1 Panel 8 A: with the clock stopping and the
# 60.0 Hz mode a unit showed every other line darker, smeared colours and the
# picture off centre; with the tree's other mode (58.5 Hz) it was centred and
# still smeared; with the stock flags too, sharp and right (Board 212, 1.1.2).
STOCK_LINK = {
    'R36S-V12 2023-08-18 Variant 1 Panel 8 A': ('origin', 'smeared with the clock stopping between lines'),
}


def dts_of(path):
    """The device tree as text: a .dts as it is, a .dtb through dtc"""
    with open(path, 'rb') as f:
        head = f.read(4)
    if head == b'\xd0\x0d\xfe\xed':
        return subprocess.run(['dtc', '-q', '-I', 'dtb', '-O', 'dts', path], check=True,
                              capture_output=True, text=True).stdout
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()


def node_around(text, at):
    """The node that holds position `at`: its body, from its { to its }"""
    depth, i = 0, at
    while i > 0:
        i -= 1
        if text[i] == '}':
            depth += 1
        elif text[i] == '{':
            if depth == 0:
                break
            depth -= 1
    start, depth, j = i, 0, i
    while j < len(text):
        if text[j] == '{':
            depth += 1
        elif text[j] == '}':
            depth -= 1
            if depth == 0:
                return text[start:j + 1]
        j += 1
    sys.exit('r36s-panel: the panel node does not end')


def cells(body, name, default=None):
    """A property's <cells> as integers, from the node's own lines only"""
    m = re.search(r'^\s*' + re.escape(name) + r'\s*=\s*<([^>]*)>;', body, re.M)
    if not m:
        return default
    return [int(v, 0) for v in m.group(1).split()]


def one(body, name, default=None):
    v = cells(body, name)
    return v[0] if v else default


def own_lines(body):
    """The node's own properties, without its children's"""
    out, depth = [], 0
    for line in body.splitlines()[1:]:
        if '{' in line:
            depth += 1
        if depth == 0:
            out.append(line)
        if '}' in line:
            depth -= 1
    return '\n'.join(out)


def timings(body):
    """Each mode under display-timings: (name, phandle, its numbers)"""
    m = re.search(r'display-timings\s*\{', body)
    if not m:
        sys.exit('r36s-panel: the panel node has no display-timings')
    dt = node_around(body, m.end())
    native = one(own_lines(dt), 'native-mode')
    modes = []
    # A mode node, with its label when dtc -@ kept one ("timing0: original {")
    for mm in re.finditer(r'\n\s*(?:[\w-]+:\s*)?([\w@,.-]+)\s*\{', dt[1:]):
        sub = node_around(dt, mm.end() + 1)
        get = lambda n: one(sub, n, 0)
        modes.append((mm.group(1), get('phandle'), {
            'clock': get('clock-frequency') // 1000,
            'h': (get('hactive'), get('hfront-porch'), get('hsync-len'), get('hback-porch')),
            'v': (get('vactive'), get('vfront-porch'), get('vsync-len'), get('vback-porch')),
        }))
    if not modes:
        sys.exit('r36s-panel: display-timings has no mode')
    return modes, native


def init_lines(seq):
    """The BSP's panel-init-sequence as generic-dsi's I lines: each command
    the bytes it sends (seq=), and the wait after it (wait=, in hex, as the
    driver reads it)"""
    out, i = [], 0
    while i + 3 <= len(seq):
        kind, delay, n = seq[i], seq[i + 1], seq[i + 2]
        data = seq[i + 3:i + 3 + n]
        if len(data) < n:
            sys.exit('r36s-panel: panel-init-sequence ends inside a command')
        if kind not in (0x05, 0x15, 0x39, 0x03, 0x13, 0x23, 0x29):
            sys.exit('r36s-panel: unknown command type 0x%02x in panel-init-sequence' % kind)
        line = 'I seq=' + ''.join('%02x' % b for b in data)
        if delay:
            line += ' wait=%x' % delay
        out.append(line)
        i += 3 + n
    return out


def panel_description(text, src, use_native=False, stock_mode=None):
    """The panel's generic-dsi lines out of a stock tree's text: its G line,
    one M line and its I lines; and the mode, the format and the number of
    init commands, for the report. stock_mode: the name of the tree's mode a
    STOCK_LINK board takes, with the tree's own DSI flags"""
    # dtc writes a property back as bytes, [..], or, when its length is a
    # multiple of 4 and no string fits it, as 32-bit cells, <0x.. ..>: the
    # RGB20S's sequence (928 bytes) comes back as cells. The same bytes
    # either way, each cell big-endian.
    m = re.search(r'panel-init-sequence\s*=\s*(?:\[([0-9a-fA-F\s]*)\]|<((?:\s*0x[0-9a-fA-F]+)+\s*)>)', text)
    if not m:
        sys.exit('r36s-panel: no panel-init-sequence in %s: not an R36S firmware\'s device tree?' % src)
    body = node_around(text, m.start())
    props = own_lines(body)
    if m.group(1) is not None:
        seq = [int(b, 16) for b in m.group(1).split()]
    else:
        seq = [b for c in m.group(2).split() for b in int(c, 16).to_bytes(4, 'big')]
    modes, native = timings(body)
    width, height = one(props, 'width-mm', 52), one(props, 'height-mm', 70)
    # The panel's power-up waits and DSI flags as the overlay that lit
    # board R36S-V12's panel 4 has them (ZyperOS #478): prepare 20 ms, reset
    # 150, init 20, enable 120, ready 20, and the DSI clock off between
    # transfers (MIPI_DSI_CLOCK_NON_CONTINUOUS, 0x400) over the stock tree's
    # flags. The stock trees' own delay properties are the BSP driver's, which
    # counts its waits differently, and generic-dsi's would reset for 1 ms.
    delays = (20, 150, 20, 120, 20)
    init = init_lines(seq)
    known = hashlib.sha256('\n'.join(init).encode()).hexdigest()
    no_enable = NO_ENABLE_WAIT.get(known)
    if known in PANEL_SIZE:
        width, height = PANEL_SIZE[known][:2]
    if no_enable:
        delays = (20, 150, 20, 0, 20)
    fmt = {0: 'rgb888', 1: 'rgb666', 2: 'rgb666_packed', 3: 'rgb565'}.get(one(props, 'dsi,format', 0), 'rgb888')
    link = VENDOR_LINK.get(known)
    lines = ['G size=%d,%d delays=%s format=%s lanes=%d flags=0x%x' % (
        width, height, ','.join(str(d) for d in delays), fmt, one(props, 'dsi,lanes', 4),
        one(props, 'dsi,flags', 0x3) | (0 if link or stock_mode else 0x400))]
    # One mode, the one nearest 60 Hz: several stock trees make the native
    # one 68 to 78 Hz ("original") and keep a 60 Hz one beside it
    # ("adjust"), which games want; the others' extra modes keep the clock
    # with porches that do not give their rates
    rate = lambda t: t['clock'] * 1000.0 / (sum(t['h']) * sum(t['v']))
    t = min((t for _, _, t in modes), key=lambda t: abs(rate(t) - 60))
    # use_native: the tree's native mode instead (--y3506 says why)
    if use_native:
        t = next((t for _, ph, t in modes if ph == native), None) if native else None
        if t is None:
            sys.exit('r36s-panel: %s: display-timings names no native mode' % src)
    if stock_mode:
        t = next((t for name, _, t in modes if name == stock_mode), None)
        if t is None:
            sys.exit('r36s-panel: %s: display-timings has no mode %s' % (src, stock_mode))
    if link:
        t = link[0]
    lines.append('M clock=%d horizontal=%s vertical=%s default=1' % (
        t['clock'], ','.join(map(str, t['h'])), ','.join(map(str, t['v']))))
    lines += init
    return lines, t, fmt, no_enable, len(init)


def panel_facts(lines):
    """What PANEL_SIZE and VENDOR_LINK say of the panel with these I lines"""
    known = hashlib.sha256('\n'.join(l for l in lines if l.startswith('I ')).encode()).hexdigest()
    return PANEL_SIZE.get(known), VENDOR_LINK.get(known)


SIZE_SAID = '/* %s: %d x %d mm, not the stock tree\'s size (PANEL_SIZE in r36s-panel.py says why) */'
LINK_SAID = '/* %s: its mode, flags and clock lane as VENDOR_LINK in r36s-panel.py says */'


def described(lines, indent='\t'):
    """panel_description = the lines, one string a line"""
    out = [indent + 'panel_description =']
    out += [indent + '\t"%s"%s' % (l, ',' if k < len(lines) - 1 else ';') for k, l in enumerate(lines)]
    return out


def backlight_period(text):
    """The PWM period in ns the stock tree runs the backlight at. ZyperOS's
    tree has ROCKNIX's 25 us for every panel, and a Panel 4 started black with
    it at the lowest levels, most likely as the pulses were too short for the
    light's driver to start on"""
    m = re.search(r'^\t(?:\w+: )*backlight \{', text, re.M)
    pwms = m and cells(node_around(text, m.end()), 'pwms')
    return pwms[2] if pwms and len(pwms) == 4 else None


def dtc_overlay(dts, dst):
    """The overlay's text beside it (NAME.dts) and dtc's build of it (dst)"""
    os.makedirs(os.path.dirname(dst) or '.', exist_ok=True)
    out = dst[:-5] + '.dts' if dst.endswith('.dtbo') else dst + '.dts'
    with open(out, 'w') as f:
        f.write('\n'.join(dts))
    subprocess.run(['dtc', '-q', '-@', '-I', 'dts', '-O', 'dtb', '-o', dst, out], check=True)


# Clone boards whose stock tree charges the battery past what the cell takes:
# (the voltage in mV, why). The R36 Ultra X's tree says 4.35 V, but its cell's
# label says 3.7 V, 3500 mAh and 12.95 Wh, a 4.2 V cell, and the tree's own
# table has it full at 4.179 V.
CHARGE_VOLTAGE = {
    'R36 Ultra X': (4200, 'its cell is a 3.7 V one, full at 4.2 V, where its stock tree says 4.35 V'),
}

# Clone boards whose RAM's type is known: the one rate its memory runs at, in
# MHz, a step of its stock tree that is on. The clone tree leaves the DMC off,
# so the memory of any other board stays at the 333 MHz the DDR init blob
# leaves it at (docs/devices/r36s.md, "The DDR's rate"). One step, as the
# genuine R36S's, so it switches once a start and never after. The R36 Ultra
# X's is LPDDR3 (the chip's print, SK hynix H9CCNNN8GTAL), and its stock tree
# asks for 528 MHz in use; its 666 MHz step is left out.
MEMORY_MHZ = {
    'R36 Ultra X': 528,
}

# ---- --clone: a clone board's overlay ---------------------------------------
#
# The R36S clone boards wire the panel's reset and power, the sticks' enable
# and the speaker's amplifier each its own way, and their batteries differ;
# the rest (the buttons, the rails, the DC port, the OTG port's 5 V, the
# second slot) is the same on all of them and is ZyperOS's clone tree's,
# rk3326-gameconsole-r36s-clone-zyperos.dts. This reads a clone's stock tree
# as rocknix_dtbo.py does, which ROCKNIX runs at a clone's first start
# (stolen/overlay_server at 04e5e55b82d30c5c03d060f44cb6d7cd8840f531, MIT,
# (c) 2025 Danil Zagoskin: the panel, its reset, its power switch or enable
# line, the joypad's lines, the headphone jack and the amplifier), and
# writes them as
# an overlay on that tree's labels, which are ROCKNIX's EE clone's
# (rk3326-gameconsole-eeclone.dts). What the clone tree takes as given is
# checked against the stock tree here, and a board that differs is refused
# rather than written wrong.
#
# Two kinds of stock tree. dArkOSen-R36S's, for ArkOS's kernel, name the
# joypad as odroidgo3-joypad: its buttons one by one, its sticks' lines,
# channels and orientation. The vendors' own (the K36's play_joystick, the
# R36 Ultra's micro,gamepad) name the sticks' lines (rocker0 the enable,
# rocker1 A, rocker B, as ROCKNIX's EE clone reads them) and the buttons'
# lines as one list, but not the sticks' channels or which way each turns:
# their driver holds those. So a vendor tree needs a second tree for the
# same board that names them (--sticks TREE), whose sticks' lines must be the
# stock tree's. A button the clone tree reads on a pin the stock tree has no
# key on takes the line that second tree gives the button, when the stock
# tree has a key there (the R36 Ultra X's FN, L2 and R2).

# The clone tree's: each GPIO line it holds for every board, as (bank, pin,
# active low) as the board's stock tree names it, and the buttons' pins.
# The jack by its pin alone: dArkOSen's trees write it active low, the
# vendors' active high, and the clone tree reads it active high (its dts
# says why).
CLONE_TREE = {
    'dc_det': (3, 5, 0),       # the DC port (dc-charger)
    'vcc_host': (3, 4, 0),     # the OTG port's 5 V
    'sdio_cd': (0, 2, 1),      # the second slot's card detect
    'hp_det': (2, 22),         # the headphone jack
}
# An RK915's enable line (WIFI_REG_ON), high to run, on every board that
# carries one (board/r36s/dts/rk3326-rk915.dtsi says where that comes from):
# the slot's mmc-pwrseq-simple there. On a clone with a second slot the same
# pin is that slot's card detect (sdio_cd above)
RK915_ENABLE = (0, 2, 0)
# The buttons: each one's pin, its node there, and its code in the trees that
# name the joypad odroidgo3-joypad (NAMED_PADS), whose SELECT, START, L3, R3
# and FN are BTN_TRIGGER_HAPPY1 to 5
CLONE_KEYS = {
    (3, 22): ('sw1', 0x220, 'UP'), (3, 23): ('sw2', 0x221, 'DOWN'), (3, 20): ('sw3', 0x222, 'LEFT'),
    (3, 21): ('sw4', 0x223, 'RIGHT'), (3, 16): ('sw5', 0x131, 'A'), (3, 17): ('sw6', 0x130, 'B'),
    (3, 19): ('sw7', 0x134, 'Y'), (3, 18): ('sw8', 0x133, 'X'), (2, 13): ('sw11', 0x2c2, 'L3'),
    (2, 14): ('sw12', 0x2c3, 'R3'), (3, 10): ('sw13', 0x2c4, 'FN'), (3, 13): ('sw15', 0x136, 'L1'),
    (3, 11): ('sw16', 0x137, 'R1'), (3, 24): ('sw19', 0x2c0, 'SELECT'), (3, 12): ('sw20', 0x139, 'R2'),
    (3, 14): ('sw21', 0x138, 'L2'), (3, 25): ('sw22', 0x2c1, 'START'),
}
CLONE_BUTTONS = set(CLONE_KEYS)
# The RK817's rails a panel's power can be on, by the clone tree's labels
PMIC_RAILS = {'LDO_REG8': 'vcc3v0_dvp'}
GPIO_BANKS = {'ff040000': 0, 'ff250000': 1, 'ff260000': 2, 'ff270000': 3}
# The joypads, as above
NAMED_PADS = ('odroidgo3-joypad', 'rocknix-singleadc-joypad')
VENDOR_PADS = ('play_joystick', 'micro,gamepad')


class Node:
    def __init__(self, name, parent):
        self.name, self.parent, self.props, self.kids = name, parent, {}, []

    def u32s(self, k):
        v = self.props.get(k)
        return None if v is None else list(struct.unpack('>%dI' % (len(v) // 4), v))

    def text(self, k):
        v = self.props.get(k)
        return None if v is None else v.rstrip(b'\0').decode(errors='replace')

    def walk(self):
        yield self
        for k in self.kids:
            yield from k.walk()

    def child(self, name):
        return next((k for k in self.kids if k.name == name), None)

    def on(self):
        return self.text('status') in (None, 'okay', 'ok')

    def compatible(self, c):
        """Whether its compatible list names c ("rk817,battery", "rk817_fg")"""
        v = self.props.get('compatible')
        return v is not None and c in v.rstrip(b'\0').decode(errors='replace').split('\0')


def fdt_tree(path):
    """A .dtb's nodes (a .dts through dtc first): the flattened tree's own
    format, its structure block's tokens over its strings block"""
    with open(path, 'rb') as f:
        data = f.read()
    if data[:4] != b'\xd0\x0d\xfe\xed':
        data = subprocess.run(['dtc', '-q', '-I', 'dts', '-O', 'dtb', path], check=True,
                              capture_output=True).stdout
    _, _, off_struct, off_strings = struct.unpack('>IIII', data[:16])
    i, root, cur = off_struct, None, None
    while True:
        tok, = struct.unpack('>I', data[i:i + 4])
        i += 4
        if tok == 1:            # FDT_BEGIN_NODE
            end = data.index(b'\0', i)
            node = Node(data[i:end].decode(), cur)
            i = (end + 4) & ~3
            if cur:
                cur.kids.append(node)
            else:
                root = node
            cur = node
        elif tok == 2:          # FDT_END_NODE
            cur = cur.parent
        elif tok == 3:          # FDT_PROP
            size, name_at = struct.unpack('>II', data[i:i + 8])
            i += 8
            end = data.index(b'\0', off_strings + name_at)
            cur.props[data[off_strings + name_at:end].decode()] = data[i:i + size]
            i = (i + size + 3) & ~3
        elif tok == 9:          # FDT_END
            return root


class Stock:
    """A stock tree, with its phandles resolved"""
    def __init__(self, path):
        self.root = fdt_tree(path)
        self.by_phandle = {}
        for n in self.root.walk():
            v = n.u32s('phandle')
            if v:
                self.by_phandle[v[0]] = n

    def find(self, test):
        return [n for n in self.root.walk() if test(n)]

    def line(self, cells):
        """Three cells as (bank, pin, active low), or None. A phandle that
        names no GPIO bank (some stock trees carry numbers copied from
        another tree) is no line."""
        bank = self.by_phandle.get(cells[0])
        if bank is None or 'gpio-controller' not in bank.props or '@' not in bank.name:
            return None
        b = GPIO_BANKS.get(bank.name.split('@')[1])
        return None if b is None else (b, cells[1], cells[2] & 1)

    def gpio(self, node, prop):
        """A GPIO property's line, or None"""
        v = node.u32s(prop)
        return self.line(v) if v and len(v) == 3 else None

    def gpios(self, node, prop):
        """A property of several GPIO lines, three cells each"""
        v = node.u32s(prop) or []
        return [self.line(v[i:i + 3]) for i in range(0, len(v) - 2, 3)]

    def held(self, but=None):
        """Every line an enabled node's GPIO property names, but `but`'s"""
        out = set()
        for n in self.root.walk():
            if n is but or not n.on():
                continue
            for k in n.props:
                if (k.endswith(('-gpio', '-gpios')) or k in ('gpio', 'gpios')) and len(n.props[k]) % 12 == 0:
                    out |= {g[:2] for g in self.gpios(n, k) if g}
        return out


def pin_name(line):
    return 'gpio%d P%s%d' % (line[0], 'ABCD'[line[1] // 8], line[1] % 8)


def gpio_cells(line):
    return '<&gpio%d %d %d>;\t/* %s, active %s */' % (
        line[0], line[1], line[2], pin_name(line), 'low' if line[2] else 'high')


def pins_cells(line, pull='pcfg_pull_none'):
    return '<%d %d 0 &%s>;\t/* %s, a GPIO */' % (line[0], line[1], pull, pin_name(line))


def where(path, levels):
    """A file by its last folders and its name, as its comment names it"""
    parts = os.path.abspath(path).split(os.sep)
    return os.path.join(*parts[-levels - 1:])


def battery_of(st, charger, refuse, model=None):
    """The battery's overlay lines: the BSP battery's capacity and curve (21
    voltages from empty to full, in mV), resistance (mOhm), and its
    charger's current, voltage and end current (mA, mV), the voltage no
    higher than CHARGE_VOLTAGE gives the board"""
    bat = next(iter(st.find(lambda n: n.compatible('rk817,battery'))), None)
    if bat is None or charger is None:
        refuse('no rk817 battery and charger')
    one_of = lambda n, k: (n.u32s(k) or [None])[0]
    capacity, res = one_of(bat, 'design_capacity'), one_of(bat, 'bat_res')
    ocv = bat.u32s('ocv_table')
    current, voltage = one_of(charger, 'max_chrg_current'), one_of(charger, 'max_chrg_voltage')
    finish = one_of(charger, 'chrg_finish_cur')
    if not (capacity and res and current and voltage and finish and ocv and len(ocv) == 21):
        refuse('its battery or charger misses a number')
    pairs = ', '.join('<%d %d>' % (mv * 1000, 100 - 5 * k) for k, mv in enumerate(reversed(ocv)))
    why = ''
    if model in CHARGE_VOLTAGE and CHARGE_VOLTAGE[model][0] < voltage:
        voltage, why = CHARGE_VOLTAGE[model]
        why = ': %s (CHARGE_VOLTAGE)' % why
    return ['/* Its battery and charging%s */' % why,
            '&battery {',
            '\tcharge-full-design-microamp-hours = <%d>;' % (capacity * 1000),
            '\tfactory-internal-resistance-micro-ohms = <%d>;' % (res * 1000),
            '\tconstant-charge-current-max-microamp = <%d>;' % (current * 1000),
            '\tconstant-charge-voltage-max-microvolt = <%d>;' % (voltage * 1000),
            '\tcharge-term-current-microamp = <%d>;' % (finish * 1000),
            '\tocv-capacity-table-0 = %s;' % pairs,
            '};', '']


def memory_of(st, refuse, model):
    """The memory's overlay lines: the one step MEMORY_MHZ gives the board, at
    its stock tree's voltage; none for a board that is not in it"""
    if model not in MEMORY_MHZ:
        return [], []
    hz = MEMORY_MHZ[model] * 1000000
    dmc = next(iter(st.find(lambda n: n.compatible('rockchip,px30-dmc') and n.on())), None)
    table = dmc and st.by_phandle.get((dmc.u32s('operating-points-v2') or [0])[0])
    if not table or st.by_phandle.get((dmc.u32s('center-supply') or [0])[0]) is None:
        refuse('its stock tree runs no memory driver')
    step = next((k for k in table.kids if k.on() and k.u32s('opp-hz') == [0, hz]), None)
    if step is None:
        refuse('its stock tree has no %d MHz step on for its memory' % MEMORY_MHZ[model])
    return (['', '\tclone_dmc_opp_table: opp-table-dmc-clone {',
             '\t\tcompatible = "operating-points-v2";', '',
             '\t\topp-%d {' % hz,
             '\t\t\topp-hz = /bits/ 64 <%d>;' % hz,
             '\t\t\topp-microvolt = <%d>;' % step.u32s('opp-microvolt')[0],
             '\t\t};', '\t};'],
            ['/* Its memory at %d MHz, as its stock tree runs it (MEMORY_MHZ), not the loader\'s 333 */' % MEMORY_MHZ[model],
             '&dmc {', '\tcenter-supply = <&vdd_logic>;',
             '\toperating-points-v2 = <&clone_dmc_opp_table>;', '\tstatus = "okay";', '};', ''])


def clone_main(args):
    sticks_src = None
    if '--sticks' in args:
        i = args.index('--sticks')
        if i + 1 >= len(args):
            sys.exit('usage: r36s-panel.py --clone STOCK.dtb OUT.dtbo [NAME] [--sticks TREE]')
        sticks_src = args[i + 1]
        args = args[:i] + args[i + 2:]
    if len(args) not in (2, 3):
        sys.exit('usage: r36s-panel.py --clone STOCK.dtb OUT.dtbo [NAME] [--sticks TREE]')
    src, dst = args[:2]
    st = Stock(src)
    # The board's name: its stock tree's model, or NAME for an overlay that
    # serves several boards with the same facts
    model = (args[2] if len(args) == 3 else '') or st.root.text('model') or os.path.basename(src)
    refuse = lambda why: sys.exit('r36s-panel: %s: %s' % (model, why))

    panel = next(iter(st.find(lambda n: 'panel-init-sequence' in n.props)), None)
    if panel is None:
        refuse('no panel-init-sequence: not a stock tree?')
    lines, t, fmt, no_enable, n_init = panel_description(dts_of(src), src, stock_mode=STOCK_LINK.get(model, (None,))[0])

    # The panel's reset, and its power: a switch on a GPIO (a fixed
    # regulator, which the clone tree's vcc18_lcd0 is), an RK817 rail, or an
    # enable line on the panel itself
    reset = st.gpio(panel, 'reset-gpios')
    if reset is None:
        refuse('the panel has no reset line')
    enable = st.gpio(panel, 'enable-gpios')
    switch = rail = None
    psu = panel.u32s('power-supply')
    if psu:
        reg = st.by_phandle.get(psu[0])
        if reg is not None and reg.text('compatible') == 'regulator-fixed':
            switch = st.gpio(reg, 'gpio')
            if switch is None or switch[2] or 'enable-active-high' not in reg.props:
                refuse('the panel\'s power switch is not a GPIO on while high')
        elif reg is not None and reg.name in PMIC_RAILS:
            rail = PMIC_RAILS[reg.name]
        else:
            refuse('the panel\'s power is on %s, which the clone tree has no label for' %
                   (reg.name if reg is not None else 'nothing'))
    elif enable is None:
        refuse('the panel has neither a power supply nor an enable line')

    # The joypad: its sticks' lines, channels and orientation, and its
    # buttons on the clone tree's pins
    pad = next(iter(st.find(lambda n: n.text('compatible') in NAMED_PADS + VENDOR_PADS)), None)
    if pad is None:
        refuse('no joypad the clone tree knows (%s)' % ', '.join(NAMED_PADS + VENDOR_PADS))
    vendor = pad.text('compatible') in VENDOR_PADS
    extra = set()
    moved = {}
    named = pad
    if vendor:
        amux = {'amux-en-gpios': st.gpio(pad, 'rocker0-gpios'), 'amux-a-gpios': st.gpio(pad, 'rocker1-gpios'),
                'amux-b-gpios': st.gpio(pad, 'rocker-gpios')}
        if None in amux.values():
            refuse('the sticks\' lines are not all GPIOs')
        keys = st.gpios(pad, 'key-gpios')
        if not keys or None in keys:
            refuse('its key lines are not all GPIOs')
        keys = {k[:2] for k in keys}
        # A button the clone tree reads where this board has no key is only
        # a line nothing drives; one this board uses for something else is
        # refused
        taken = (CLONE_BUTTONS - keys) & st.held(but=pad)
        if taken:
            refuse('the clone tree reads a button on %s, which its stock tree uses for something else' %
                   ', '.join(pin_name(b + (0,)) for b in sorted(taken)))
        extra = keys - CLONE_BUTTONS
        if sticks_src is None:
            refuse('its stock tree names no channels or orientation for the sticks (its %s driver holds '
                   'them): give --sticks TREE, a tree for the same board that names them' % pad.text('compatible'))
        sk = Stock(sticks_src)
        named = next(iter(sk.find(lambda n: n.text('compatible') in NAMED_PADS)), None)
        if named is None:
            refuse('%s names no odroidgo3-joypad' % sticks_src)
        theirs = {k: sk.gpio(named, k) for k in amux}
        if theirs != amux:
            refuse('%s has the sticks on other lines (%s)' % (sticks_src, ', '.join(
                '%s %s' % (k, pin_name(v) if v else 'none') for k, v in sorted(theirs.items()))))
        # A button on another line than the clone tree's: the clone tree's
        # pin has no key in the stock tree, and the sticks' tree gives the
        # button a line the stock tree has a key on
        at = {(k.u32s('linux,code') or [None])[0]: sk.gpio(k, 'gpios') for k in named.kids}
        for pin in sorted(CLONE_BUTTONS - keys):
            line = at.get(CLONE_KEYS[pin][1])
            if line and line[:2] != pin and line[:2] in extra:
                moved[pin] = line
                extra = extra - {line[:2]}
    else:
        if sticks_src is not None:
            refuse('its stock tree names the sticks itself: no --sticks')
        amux = {k: st.gpio(pad, k) for k in ('amux-en-gpios', 'amux-a-gpios', 'amux-b-gpios')}
        if None in amux.values():
            refuse('the sticks\' lines are not all GPIOs')
        buttons = {st.gpio(k, 'gpios')[:2] for k in pad.kids if st.gpio(k, 'gpios')}
        if buttons != CLONE_BUTTONS:
            refuse('its buttons are on other pins than the clone tree\'s (%s)' %
                   ', '.join(pin_name(b + (0,)) for b in sorted(buttons ^ CLONE_BUTTONS)))
    mapping = named.u32s('amux-channel-mapping') or [0, 1, 2, 3]
    inverts = [k for k in ('invert-absx', 'invert-absy', 'invert-absrx', 'invert-absry') if k in named.props]

    # The volume keys on the ADC, as the clone tree has them
    if not st.find(lambda n: n.on() and n.text('compatible') in ('rockchip,key', 'adc-keys')):
        refuse('its volume keys are not on the ADC')

    # The lines the clone tree holds for every board, as this tree has them.
    # The OTG port's 5 V: a vcc_host switch (dArkOSen's trees), the vendors'
    # vbus-host-regulator, or their joypad's otg-gpio (the K36's driver
    # switches it)
    charger = next(iter(st.find(lambda n: n.text('compatible') == 'rk817,charger')), None)
    host = next(iter(st.find(lambda n: n.name in ('vcc_host', 'vbus-host-regulator')
                             or n.text('regulator-name') == 'vcc_host')), None)
    sdio = next(iter(st.find(lambda n: n.name.endswith('@ff380000') and n.on())), None)
    sound = next(iter(st.find(lambda n: n.name == 'rk817-sound')), None)
    jack = sound and (st.gpio(sound, 'simple-audio-card,hp-det-gpio') or st.gpio(sound, 'hp-det-gpio'))
    have = {
        'dc_det': charger and st.gpio(charger, 'dc_det_gpio'),
        'vcc_host': (host and st.gpio(host, 'gpio')) or (vendor and st.gpio(pad, 'otg-gpio')),
        'sdio_cd': sdio and st.gpio(sdio, 'cd-gpios'),
        'hp_det': jack and jack[:2],
    }
    # A board with no second slot: its sdio on and no card detect, a chip
    # soldered on there (the R36 Ultra's RK915 Wi-Fi), whose lines the clone
    # tree's slot must not read
    no_slot = sdio is not None and have['sdio_cd'] is None
    # Which chip is soldered there: Rockchip's 4.4 kernel reads it from the
    # wlan-platdata node's wifi_chip_type, its enable line (WIFI,poweren_gpio)
    # and its interrupt (WIFI,host_wake_irq) from the same node. An RK915 on
    # board/r36s/dts/rk3326-rk915.dtsi's lines (its enable on GPIO0_A2, high
    # to run) is turned on below, as that dtsi sets the slot up; any other
    # chip leaves the slot off
    wlan = next(iter(st.find(lambda n: n.on() and n.text('compatible') == 'wlan-platdata')), None)
    rk915 = None
    if no_slot and wlan is not None and wlan.text('wifi_chip_type') == 'rk915':
        enable_line, wake = st.gpio(wlan, 'WIFI,poweren_gpio'), st.gpio(wlan, 'WIFI,host_wake_irq')
        if enable_line != RK915_ENABLE:
            refuse('its RK915\'s enable line is %s, not %s as rk3326-rk915.dtsi has it' % (
                pin_name(enable_line) if enable_line else 'none', pin_name(RK915_ENABLE)))
        if wake is None or wake[0] != 0 or wake[2]:
            refuse('its RK915\'s host-wake line is not a GPIO0 line, high when it wakes')
        rk915 = wake
    for k, want in CLONE_TREE.items():
        if k == 'sdio_cd' and no_slot:
            continue
        if have[k] != want:
            refuse('its %s is %s, the clone tree\'s %s' % (
                k, pin_name(have[k] + (0,) * (3 - len(have[k]))) if have[k] else 'none',
                pin_name(want + (0,) * (3 - len(want)))))
    emmc = any(n.on() and n.name.endswith('@ff390000') for n in st.root.walk())

    # The speaker, as the stock kernel's codec plays it (the Rockchip BSP's
    # rk817_codec.c): with use-ext-amplifier its speaker path is the
    # headphone output, the speaker on an amplifier fed from it; without, the
    # speaker path is the RK817's own class D (SPKO). Either way the codec
    # raises its amplifier line (spk-ctl-gpios) with the speaker path; the
    # vendors' multicodecs card names it spk-con-gpio, rocknix_dtbo.py reads
    # that one first
    codec = next(iter(st.find(lambda n: n.text('compatible') == 'rockchip,rk817-codec')), None)
    amp = (sound and st.gpio(sound, 'spk-con-gpio')) or (codec and st.gpio(codec, 'spk-ctl-gpios'))
    from_hp = codec is not None and 'use-ext-amplifier' in codec.props
    if from_hp and not amp:
        refuse('its codec names an external amplifier but no line for it')
    # A board whose speaker is proven to be on the class D (SPEAKER_FROM_SPKO
    # says how), its stock tree's use-ext-amplifier notwithstanding
    if model in SPEAKER_FROM_SPKO:
        from_hp = False

    battery = battery_of(st, charger, refuse, model)
    memory_table, memory = memory_of(st, refuse, model)

    # Its lights: the clone tree's red one, and its blue one if it has it
    lights = [None] * len(CLONE_LIGHTS.get(model, ()))
    for i, prop in enumerate(CLONE_LIGHTS.get(model, ())):
        lit = next(iter(st.find(lambda n: prop in n.props)), None)
        lights[i] = lit and st.gpio(lit, prop)
        if lights[i] is None or (i == 0 and lights[i] != CLONE_RED_LED):
            refuse('its battery names no light as %s%s' % (prop, '' if i else ' on ' + pin_name(CLONE_RED_LED)))
    blue = lights[1] if len(lights) > 1 else None

    name = os.path.basename(dst)[:-5] if dst.endswith('.dtbo') else os.path.basename(dst)
    dts = ['/dts-v1/;', '/plugin/;', '',
           '/*',
           ' * The R36S clone board %s, on ZyperOS\'s clone tree' % model,
           ' * (rk3326-gameconsole-r36s-clone-zyperos.dts), from the stock tree of']
    if vendor:
        # Its model names the vendor's reference board, not this one: the
        # board by its folders
        dts += [' * %s (%s)' % (model, where(src, 2))]
        dts += [' * and its sticks\' channels and orientation%s from %s (%s)' % (
            ''.join(', its ' + CLONE_KEYS[p][2] for p in sorted(moved)),
            Stock(sticks_src).root.text('model'), where(sticks_src, 1))]
    else:
        dts += [' * %s (%s)' % (st.root.text('model'), where(src, 1))]
    dts += [' * by plastron/scripts/r36s-panel.py --clone']
    if emmc:
        dts += [' * Its eMMC, on in its stock tree, stays off: the clone tree runs from the card']
    dts += [' */']
    if no_enable:
        dts.append('/* %s: no enable wait (NO_ENABLE_WAIT in r36s-panel.py says why) */' % no_enable)
    size, link = panel_facts(lines)
    if size:
        dts.append(SIZE_SAID % (size[2], size[0], size[1]))
    if link:
        dts.append(LINK_SAID % link[1])
    dts += ['', '&{/} {', '\tmodel = "R36S clone: %s";' % model] + jack_proven(model)
    if rk915:
        # Its RK915's enable line, as the slot's power sequence (its sdio, below)
        dts += ['', '\trk915_pwrseq: rk915-pwrseq {',
                '\t\tcompatible = "mmc-pwrseq-simple";',
                '\t\treset-gpios = ' + gpio_cells(RK915_ENABLE[:2] + (1,)),
                '\t\tpost-power-on-delay-ms = <200>;',
                '\t};']
    dts += memory_table
    dts += ['};', '']
    dts += ['/* Its panel, on its own reset and power */',
            '&internal_display {', '\tcompatible = "rocknix,generic-dsi";']
    if link:
        dts.append('\tzyperos,init-lp-clock;')
    dts += described(lines)
    dts += ['\treset-gpios = ' + gpio_cells(reset)]
    if enable:
        dts += ['\tenable-gpios = ' + gpio_cells(enable)]
    supply = rail or 'vcc18_lcd0'
    dts += ['\tvdd-supply = <&%s>;' % supply, '\tiovcc-supply = <&%s>;' % supply, '};', '',
            '&lcd_rst {', '\trockchip,pins = ' + pins_cells(reset), '};', '']
    if switch:
        dts += ['/* Its power switch */',
                '&vcc18_lcd0 {', '\tgpio = ' + gpio_cells(switch), '};', '',
                '&vcc18_lcd_n {', '\trockchip,pins = ' + pins_cells(switch), '};', '']
    else:
        dts += ['/* No power switch: %s */' % ('the RK817\'s %s' % rail if rail else 'the panel\'s enable line'),
                '&vcc18_lcd0 {', '\tstatus = "disabled";', '};', '']
    dts += ['/* Its sticks\' multiplexer%s */' % (', and the buttons it has on other lines than the clone tree' if moved else '')]
    if extra:
        dts += ['/* Key lines in its stock tree that the clone tree reads no button on: %s */' %
                ', '.join(pin_name(b + (0,)) for b in sorted(extra))]
    dts += ['&joypad {',
            '\tamux-en-gpios = ' + gpio_cells(amux['amux-en-gpios']),
            '\tamux-a-gpios = ' + gpio_cells(amux['amux-a-gpios']),
            '\tamux-b-gpios = ' + gpio_cells(amux['amux-b-gpios']),
            '\tamux-channel-mapping = <%s>;' % ' '.join(map(str, mapping))]
    dts += ['\t%s;' % k for k in inverts]
    for pin, line in sorted(moved.items()):
        node, _, cap = CLONE_KEYS[pin]
        dts += ['', '\t%s {' % node, '\t\tgpios = %s: %s' % (gpio_cells(line)[:-3], cap) + ' */', '\t};']
    dts += ['};', '']
    if moved:
        lines_now = sorted((CLONE_BUTTONS - set(moved)) | {v[:2] for v in moved.values()})
        dts += ['/* Every button\'s pin a GPIO, pulled up */', '&btn_pins {', '\trockchip,pins =']
        dts += ['\t\t<%d %d 0 &pcfg_pull_up>%s' % (b + (';' if b == lines_now[-1] else ',',)) for b in lines_now]
        dts += ['};', '']
    # The sound card for where the stock kernel plays the speaker (above):
    # the EE clone's card with the amplifier, fed from the headphone output;
    # the clone tree's with the class D behind the amplifier line; or the
    # EE clone's without one, the class D alone
    if amp and from_hp:
        dts += ['/* Its speaker on an amplifier of its own, from the headphone output */',
                '&spk_amp {', '\tstatus = "okay";', '\tenable-gpios = ' + gpio_cells(amp), '};', '',
                '&spk_amp_enable_h {', '\trockchip,pins = ' + pins_cells(amp), '};', '',
                '&{/rk817-sound-amplified} {', '\tstatus = "okay";', '};', '']
    elif amp:
        dts += ['/* Its speaker on the RK817\'s class D (SPKO), its amplifier line up with it */',
                '&spk_amp {', '\tstatus = "okay";', '\tenable-gpios = ' + gpio_cells(amp), '};', '',
                '&spk_amp_enable_h {', '\trockchip,pins = ' + pins_cells(amp), '};', '',
                '&{/rk817-sound-classd-amp} {', '\tstatus = "okay";', '};', '']
    else:
        dts += ['/* No amplifier line in its stock tree: its speaker on the RK817\'s class D (SPKO) */',
                '&{/rk817-sound-simple} {', '\tstatus = "okay";', '};', '']
    if rk915:
        # The slot as board/r36s/dts/rk3326-rk915.dtsi sets it up. An overlay
        # cannot delete what the clone tree's slot has for a second card,
        # which the dtsi deletes: non-removable leaves its card detect
        # unread (the mmc core asks for one only on a removable slot), no-sd
        # and no-mmc its SD and eMMC modes
        dts += ['/*',
                ' * No second card slot: its sdio is its Wi-Fi, Rockchip\'s RK915 soldered on',
                ' * (wifi_chip_type "rk915" in its stock tree), set up as',
                ' * board/r36s/dts/rk3326-rk915.dtsi sets the slot up: the chip\'s enable line,',
                ' * %s, as the slot\'s mmc-pwrseq-simple (rk915-pwrseq, above), held 200 ms;' % pin_name(RK915_ENABLE),
                ' * SDIO only at 50 MHz, the card soldered on; its host-wake line its',
                ' * interrupt. The clone tree\'s card detect stays unread: the slot is',
                ' * non-removable',
                ' */',
                '&sdio {',
                '\t#address-cells = <1>;',
                '\t#size-cells = <0>;',
                '\tbus-width = <4>;',
                '\tcap-sd-highspeed;',
                '\tkeep-power-in-suspend;',
                '\tmax-frequency = <50000000>;',
                '\tmmc-pwrseq = <&rk915_pwrseq>;',
                '\tno-mmc;',
                '\tno-sd;',
                '\tnon-removable;',
                '\tsupports-rk915;',
                '\tstatus = "okay";', '',
                '\twifi@1 {',
                '\t\tcompatible = "rockchip,rk915";',
                '\t\treg = <1>;',
                '\t\tinterrupts-extended = <&gpio%d %d 1>;\t/* %s, its rising edge */' % (
                    rk915[0], rk915[1], pin_name(rk915)),
                '\t\tnvmem-cells = <&cpu_id>;',
                '\t\tnvmem-cell-names = "soc-id";',
                '\t};',
                '};', '']
    elif no_slot:
        dts += ['/* No second card slot: its sdio is a chip soldered on, with no card detect */',
                '&sdio {', '\tstatus = "disabled";', '};', '']
    if lights:
        # What LED Lights' Color offers: the colours, and Off, as each light
        # has a line of its own
        dts += ['/* Its blue light, on a line of its own beside the red one */' if blue else
                '/* Its light is red alone, on a line of its own */',
                '&red_status_led {', '\tled-high-color = "red";'] + ['\tled-low-color = "blue";'] * bool(blue) + [
                '\tled-goes-dark;', '};', '']
    if blue:
        # The gauge lights it (the board's etc/default/gauge, ONE_LIGHT_LOW)
        dts += ['&leds {',
                '\tblue_status_led: led-3 {',
                '\t\tcolor = <3>;\t/* LED_COLOR_ID_BLUE */',
                '\t\tfunction = "status";',
                '\t\tgpios = ' + gpio_cells(blue),
                '\t\tdefault-state = "on";',
                '\t};', '};', '',
                '&led_pins {', '\trockchip,pins = <%d %d 0 &pcfg_pull_none>, <%d %d 0 &pcfg_pull_none>;\t/* %s and %s, GPIOs */' % (
                    CLONE_RED_LED[:2] + blue[:2] + (pin_name(CLONE_RED_LED), pin_name(blue))), '};', '']
    dts += memory
    dts += battery
    dtc_overlay(dts, dst)
    print('r36s-panel: %s: %s: reset %s, power %s, sticks %s, %s, %d init commands, %dx%d' % (
        dst, model, pin_name(reset),
        pin_name(switch) if switch else rail or 'enable ' + pin_name(enable),
        pin_name(amux['amux-en-gpios']),
        ('amplifier ' if from_hp else 'class D, amplifier line ') + pin_name(amp) if amp else 'class D',
        n_init, t['h'][0], t['v'][0]) + (', RK915 Wi-Fi, host-wake %s' % pin_name(rk915) if rk915 else ''))


# ---- --y3506: a Y3506 board's overlay -----------------------------------------
#
# The boards printed Y3506 (the R36S "Soy Sauce") wire everything but the
# panel and the battery their own way, neither the genuine R36S's nor the
# clone tree's: ZyperOS's Y3506 tree holds it
# (board/r36s/dts/rk3326-gameconsole-r36s-y3506-zyperos.dts), and one
# overlay per board its panel and its battery. What the tree takes as given
# is checked against the board's stock tree here, and a board that differs
# is refused rather than written wrong.
#
# Its panel's mode is the stock tree's native one, as its own firmware
# drives it: every Y3506 tree names it "60Hz" whatever its numbers give (59
# to 107 Hz), and keeps the same "50Hz" and "75Hz" modes beside it whatever
# its panel, a template's. The nearest to 60 Hz would be that template's
# 50 Hz.

# The Y3506 tree's lines, as (bank, pin, active low) as the stock tree names
# them: the buttons by their codes in the stock joypad (its F1 to F5 are
# SELECT, START, L3, R3 and FN, as the genuine R36S's stock trees name
# theirs), the volume keys, the sticks' multiplexer, and the rest.
Y3506_BUTTONS = {
    0x220: (3, 7, 1), 0x221: (3, 8, 1), 0x222: (3, 10, 1), 0x223: (3, 9, 1),     # the d-pad
    0x131: (3, 14, 1), 0x130: (3, 12, 1), 0x134: (3, 11, 1), 0x133: (3, 13, 1),  # A B Y X
    0x136: (3, 3, 1), 0x137: (3, 0, 1), 0x138: (3, 2, 1), 0x139: (3, 1, 1),     # L1 R1 L2 R2
    0x2c0: (3, 5, 1), 0x2c1: (3, 6, 1), 0x2c2: (0, 11, 1), 0x2c3: (3, 27, 1),   # SELECT START L3 R3
    0x2c4: (3, 4, 1),                                                            # FN
}
Y3506_VOLUME = {0x73: (3, 22, 1), 0x72: (3, 21, 1)}
Y3506_STICKS = {'amux-en-gpios': (0, 17, 1), 'amux-a-gpios': (0, 13, 1), 'amux-b-gpios': (0, 12, 1)}
Y3506_TREE = {
    'pmic_int': (0, 7),        # the RK817's interrupt, low
    'dc_det': (3, 23, 0),      # the DC port (dc-charger)
    'sdmmc_cd': (0, 3, 1),     # the boot slot's card detect
    'sdio_cd': (0, 10, 1),     # the second slot's card detect
    'hp_det': (2, 22),         # the headphone jack, by its pin: its polarity is each board's
    'amp': (3, 20, 0),         # the speaker's amplifier line, where a board has one
    'reset': (3, 16, 1),       # the panel's reset
    'enable': (1, 18, 1),      # the panel's enable line
    'blue': (0, 0, 0),         # the blue light, where a tree names it
}


def y3506_main(args):
    if len(args) not in (2, 3):
        sys.exit('usage: r36s-panel.py --y3506 STOCK.dtb OUT.dtbo [NAME]')
    src, dst = args[:2]
    st = Stock(src)
    # The board's name: its stock tree's model, or NAME for a tree whose
    # model names no board
    model = (args[2] if len(args) == 3 else '') or st.root.text('model') or os.path.basename(src)
    refuse = lambda why: sys.exit('r36s-panel: %s: %s' % (model, why))
    line = lambda g: '%s active %s' % (pin_name(g), 'low' if g[2] else 'high') if g else 'none'
    differs = lambda what, have, want: refuse('its %s is %s, the Y3506 tree\'s %s' % (what, line(have), line(want)))

    panel = next(iter(st.find(lambda n: 'panel-init-sequence' in n.props)), None)
    if panel is None:
        refuse('no panel-init-sequence: not a stock tree?')
    lines, t, fmt, no_enable, n_init = panel_description(dts_of(src), src, use_native=True)
    for k, prop in (('reset', 'reset-gpios'), ('enable', 'enable-gpios')):
        if st.gpio(panel, prop) != Y3506_TREE[k]:
            differs('panel\'s ' + k, st.gpio(panel, prop), Y3506_TREE[k])
    # Its power: the RK817's LDO8, named as the panel's supply or not (LDO8
    # is always on in every Y3506 tree)
    psu = panel.u32s('power-supply')
    reg = st.by_phandle.get(psu[0]) if psu else None
    if psu and (reg is None or reg.name != 'LDO_REG8'):
        refuse('its panel\'s power is on %s, not the RK817\'s LDO8' % (reg.name if reg is not None else 'nothing'))
    ldo8 = next(iter(st.find(lambda n: n.name == 'LDO_REG8')), None)
    if ldo8 is None or ldo8.u32s('regulator-min-microvolt') != [3300000] or 'regulator-always-on' not in ldo8.props:
        refuse('its LDO8 is not at 3.3 V, always on')

    pad = next(iter(st.find(lambda n: n.text('compatible') == 'odroidgo3-joypad')), None)
    if pad is None:
        refuse('no odroidgo3-joypad')
    buttons = {k.u32s('linux,code')[0]: st.gpio(k, 'gpios') for k in pad.kids if 'gpios' in k.props}
    if buttons != Y3506_BUTTONS:
        refuse('its buttons are on other pins than the Y3506 tree\'s (%s)' % ', '.join(
            '0x%x %s' % (c, pin_name(buttons[c]) if buttons.get(c) else 'none')
            for c in sorted(set(buttons) | set(Y3506_BUTTONS)) if buttons.get(c) != Y3506_BUTTONS.get(c)))
    for k, want in Y3506_STICKS.items():
        if st.gpio(pad, k) != want:
            differs('sticks\' ' + k, st.gpio(pad, k), want)
    # The sticks' channels 3 2 0 1, or no order named: the board's own
    # stock tree (the 2551's) leaves it to its kernel's joypad driver, and
    # the Y3506 tree keeps the order every other Y3506 tree names
    mapping = pad.u32s('amux-channel-mapping')
    if (mapping not in ([3, 2, 0, 1], None) or (pad.u32s('io-channels') or [0, 0])[1] != 1
            or sorted(k for k in pad.props if k.startswith('invert-abs')) != ['invert-absx', 'invert-absy']):
        refuse('its sticks are not on ADC channel 1, channels 3 2 0 1, the left one turned round')
    keys = next(iter(st.find(lambda n: n.on() and n.text('compatible') == 'gpio-keys')), None)
    volume = {k.u32s('linux,code')[0]: st.gpio(k, 'gpios') for k in (keys.kids if keys else []) if 'gpios' in k.props}
    if volume != Y3506_VOLUME:
        refuse('its volume keys are not gpio-keys on gpio3 PC6 and PC5')

    pmic = next(iter(st.find(lambda n: n.text('compatible') == 'rockchip,rk817')), None)
    irq = pmic and st.by_phandle.get((pmic.u32s('interrupt-parent') or [0])[0])
    if irq is None or irq.name.split('@')[-1] != 'ff040000' or (pmic.u32s('interrupts') or [0])[0] != Y3506_TREE['pmic_int'][1]:
        refuse('its RK817\'s interrupt is not gpio0 PA7')
    charger = next(iter(st.find(lambda n: n.compatible('rk817,charger'))), None)
    if (charger and st.gpio(charger, 'dc_det_gpio')) != Y3506_TREE['dc_det']:
        differs('DC port', charger and st.gpio(charger, 'dc_det_gpio'), Y3506_TREE['dc_det'])
    for k, addr in (('sdmmc_cd', 'ff370000'), ('sdio_cd', 'ff380000')):
        slot = next(iter(st.find(lambda n: n.name.endswith('@' + addr) and n.on())), None)
        if (slot and st.gpio(slot, 'cd-gpios')) != Y3506_TREE[k]:
            differs(k, slot and st.gpio(slot, 'cd-gpios'), Y3506_TREE[k])
    for n in st.find(lambda n: any(k in n.props for k in ('led-blue1-gpios', 'led-blue'))):
        blue = st.gpio(n, 'led-blue1-gpios') or st.gpio(n, 'led-blue')
        if blue != Y3506_TREE['blue']:
            differs('blue light', blue, Y3506_TREE['blue'])
    # The jack on its pin, either way round: the stock trees write it both
    # ways, and the overlay keeps the board's own
    # ways, and the overlay keeps the board's own. On the sound card, or on
    # the BSP's headset node (rockchip_headset's headset_gpio, active high:
    # in when high), where the 2551's own tree has it
    sound = next(iter(st.find(lambda n: n.name == 'rk817-sound')), None)
    headset = next(iter(st.find(lambda n: n.compatible('rockchip_headset'))), None)
    jack = (sound and st.gpio(sound, 'simple-audio-card,hp-det-gpio')) or (headset and st.gpio(headset, 'headset_gpio'))
    if jack is None or jack[:2] != Y3506_TREE['hp_det']:
        refuse('its headphone jack is %s, the Y3506 tree\'s gpio2 PC6' % line(jack))
    jack_why = 'as its stock tree has it'
    if model in JACK_ACTIVE_HIGH and jack[2]:
        jack, jack_why = jack[:2] + (0,), 'its line low with nothing in it, its stock tree\'s active low notwithstanding'
    # The speaker, as the stock kernel's codec plays it (the Rockchip BSP's
    # rk817_codec.c, as the clone tree's dts says): no amplifier line and no
    # use-ext-amplifier, the RK817's class D alone (the R36S's card,
    # rk817-sound); the line on gpio3 PC4 without use-ext-amplifier, the
    # class D with the line raised (rk817-sound-classd-amp); with
    # use-ext-amplifier, an amplifier fed from the headphone output
    # (rk817-sound-amplified)
    codec = next(iter(st.find(lambda n: n.compatible('rockchip,rk817-codec'))), None)
    if codec is None:
        refuse('no rk817 codec')
    amp = st.gpio(codec, 'spk-ctl-gpios')
    from_hp = 'use-ext-amplifier' in codec.props
    if (from_hp and amp is None) or (amp is not None and amp != Y3506_TREE['amp']):
        refuse('its speaker\'s amplifier line is %s%s: the Y3506 tree has cards for none and for %s' % (
            line(amp), ' with use-ext-amplifier' if from_hp else '', line(Y3506_TREE['amp'])))
    card = 'rk817-sound-amplified' if from_hp else 'rk817-sound-classd-amp' if amp else 'rk817-sound'
    # A board whose amplifier is proven to hear the headphone output
    # (SPEAKER_FROM_HP says how), its stock tree's lines notwithstanding
    if model in SPEAKER_FROM_HP and amp is not None:
        card, from_hp = 'rk817-sound-amplified', True

    battery = battery_of(st, charger, refuse)
    dts = ['/dts-v1/;', '/plugin/;', '',
           '/*',
           ' * The Y3506 board %s, on ZyperOS\'s Y3506 tree' % model,
           ' * (rk3326-gameconsole-r36s-y3506-zyperos.dts), from its device tree',
           ' * (%s) by plastron/scripts/r36s-panel.py --y3506' % where(src, 1),
           ' */']
    if no_enable:
        dts.append('/* %s: no enable wait (NO_ENABLE_WAIT in r36s-panel.py says why) */' % no_enable)
    dts += ['', '&{/} {', '\tmodel = "R36S clone: %s";' % model] + jack_proven(model) + ['};', '',
            '/* Its panel, in its stock tree\'s native mode */',
            '&internal_display {', '\tcompatible = "rocknix,generic-dsi";']
    dts += described(lines)
    dts += ['};', '']
    jack_cells = '<&gpio%d %d %d>;\t/* %s, active %s, %s */' % (
        jack[0], jack[1], jack[2], pin_name(jack), 'low' if jack[2] else 'high', jack_why)
    if mapping is None:
        dts += ['/* Its stock tree names no order for the sticks\' channels: the Y3506 tree\'s 3 2 0 1 */', '']
    if amp:
        dts += ['/* Its speaker on %s, its amplifier line raised with it */' % (
                    'an amplifier of its own, from the headphone output' if from_hp else 'the RK817\'s class D (SPKO)'),
                '&y3506_spk_amp {', '\tstatus = "okay";', '};', '',
                '&{/rk817-sound} {', '\tstatus = "disabled";', '};', '',
                '&{/%s} {' % card, '\tstatus = "okay";',
                '\tsimple-audio-card,hp-det-gpios = ' + jack_cells, '};', '']
    else:
        dts += ['/* Its speaker on the RK817\'s class D (SPKO), the R36S\'s card */',
                '&{/rk817-sound} {', '\tsimple-audio-card,hp-det-gpios = ' + jack_cells, '};', '']
    dts += battery
    dtc_overlay(dts, dst)
    rate = t['clock'] * 1000.0 / (sum(t['h']) * sum(t['v']))
    print('r36s-panel: %s: %s: %d init commands, %dx%d at %.1f Hz, %s, the jack active %s' % (
        dst, model, n_init, t['h'][0], t['v'][0], rate,
        ('amplifier from HP on ' if from_hp else 'class D, amplifier line ') + pin_name(amp) if amp else 'class D',
        'low' if jack[2] else 'high'))


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--clone':
        return clone_main(sys.argv[2:])
    if len(sys.argv) > 1 and sys.argv[1] == '--y3506':
        return y3506_main(sys.argv[2:])
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__.split('\n\n')[1])
    src = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) == 3 else 'overlays/mipi-panel.dtbo'
    text = dts_of(src)
    lines, t, fmt, no_enable, n_init = panel_description(text, src)
    dts = ['/dts-v1/;', '/plugin/;', '',
           '/* A panel, from %s, by plastron/scripts/r36s-panel.py */' % os.path.basename(src)]
    if no_enable:
        dts.append('/* %s: no enable wait (NO_ENABLE_WAIT in r36s-panel.py says why) */' % no_enable)
    size, link = panel_facts(lines)
    if size:
        dts.append(SIZE_SAID % (size[2], size[0], size[1]))
    if link:
        dts.append(LINK_SAID % link[1])
    dts += ['&internal_display {', '\tcompatible = "rocknix,generic-dsi";']
    if link:
        dts.append('\tzyperos,init-lp-clock;')
    dts += described(lines)
    dts += ['};', '']
    period = backlight_period(text)
    if period:
        dts += ['/* The backlight\'s PWM period, as the stock tree has it */',
                '&backlight {', '\tpwms = <&pwm1 0 %d 0>;' % period, '};', '']
    dtc_overlay(dts, dst)
    print('r36s-panel: %s: %d init commands, %d mode(s), %dx%d %s' % (
        dst, n_init, 1, t['h'][0], t['v'][0], fmt))
    print('r36s-panel: copy it to the R36S card\'s boot partition as overlays/mipi-panel.dtbo')


if __name__ == '__main__':
    main()
