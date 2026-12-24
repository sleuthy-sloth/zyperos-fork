#!/usr/bin/env python3
"""The R36S clone boards' device trees (make check-r36s-clones).

ZyperOS's clone tree (board/r36s/dts/rk3326-gameconsole-r36s-clone-zyperos.dts,
on ROCKNIX's EE clone) holds what the R36S-V12 clones share, and one overlay
per board (board/r36s/overlays/clone-*.dtbo, made from each board's stock
tree by scripts/r36s-panel.py --clone) holds what differs. r36s-boot.txt's
zy_clone= picks one, and U-Boot lays it on the clone tree with "fdt apply".

Each board's lines are below as its stock tree has them (dArkOSen-R36S,
djparentx/dArkOSen-R36S at 28f5427f7ae953ee6e813618705baf569fef0f27, MIT,
boot/dtb/clone/*/rk3326-r36s-linux.dtb; the K36's, the R36 Ultra's and the
R36 Ultra X's own, rk3326-evb-lp3-v12-linux.dtb, and the R36S EE clone's, rf3536k3ka.dtb,
with their sticks' channels and orientation from lcdyk0517/arkos4clone at
de38c910be11d9de9e287db0e80eecab5523ca24, MIT, boot/dArkOS/consoles/k36/,
r36ultra/, r36ultrax/, "clone type1 panel1"/ and "clone type1 panel2"/),
written out here by hand, apart
from the script that makes the overlays, so a change to either shows.

  r36s-clone-check.py
      Every overlay: its .dtbo is dtc's build of its .dts; its lines are the
      board's below; the card, the boot script and the installer know every
      board, and only those; and each board's sound, from the files: the
      speaker with nothing in the jack, the headphones with a plug.
  r36s-clone-check.py --base CLONE.dtb --y3506 Y3506.dtb [--fdtoverlay PATH] [--dtc PATH]
      And each overlay laid on the built tree it goes on (the clone tree, or
      the Y3506 tree for a Y3506 board) with fdtoverlay (libfdt's
      fdt_overlay_apply, as U-Boot's fdt apply): the tree that comes out
      drives the board's lines, has the parts every board on that tree
      shares, and no pin is held by two parts. post-image.sh runs this on
      the card's own files, with the kernel's own fdtoverlay and dtc.
  r36s-clone-check.py --stock DIR
      And each overlay made again from DIR's stock trees (their file names as
      dArkOSen-R36S's folders, below), the same bytes as the one here.
  r36s-clone-check.py --vendor DIR --sticks DIR
      The same for the boards whose stock trees are their vendors' own (the
      K36's, the R36 Ultra's, the R36 Ultra X's and the R36S EE clone's,
      in DIR as their folders below), with
      arkos4clone's boot/dArkOS/consoles/ for their sticks.
  r36s-clone-check.py --y3506-stock DIR
      The same for the Y3506 boards, from DIR's stock trees (a folder each,
      named as BOARDS has it: Y3506_V05_20251215-2551, R36S Soy Sauce Panel
      5), made by r36s-panel.py --y3506.

The Y3506 boards (the R36S "Soy Sauce") go on a tree of their own,
board/r36s/dts/rk3326-gameconsole-r36s-y3506-zyperos.dts, on ZyperOS's R36S
tree: their overlays hold their panel and their battery, and the tree
everything else, checked here on the built tree line by line (Y3506 below).
"""
import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile

PLASTRON = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
REPO = os.path.join(PLASTRON, '..')
BOARD = os.path.join(PLASTRON, 'buildroot', 'board', 'r36s')
OVERLAYS = os.path.join(BOARD, 'overlays')
DTC = 'dtc'
BASE_DTS = os.path.join(BOARD, 'dts', 'rk3326-gameconsole-r36s-clone-zyperos.dts')
BASE_DTB = 'rk3326-gameconsole-r36s-clone-zyperos.dtb'
Y3506_DTS = os.path.join(BOARD, 'dts', 'rk3326-gameconsole-r36s-y3506-zyperos.dts')
Y3506_DTB = 'rk3326-gameconsole-r36s-y3506-zyperos.dtb'
PANEL_PY = os.path.join(PLASTRON, 'scripts', 'r36s-panel.py')

# (bank, pin) from a pin's name, gpio3 PD3 = (3, 27)
def P(name):
    m = re.fullmatch(r'gpio(\d) P([ABCD])(\d)', name)
    return int(m.group(1)), 'ABCD'.index(m.group(2)) * 8 + int(m.group(3))

# The panels' modes: clock (kHz), horizontal and vertical (active, front
# porch, sync, back porch), the one nearest 60 Hz in each stock tree
MODE_A = '30000 640,168,8,161 480,16,2,14'
MODE_B = '30000 640,150,40,135 480,20,6,12'
# And a board on its stock tree's other mode, 58.5 Hz, whose screen is right
# only so and with a DSI clock that never stops (r36s-panel.py's STOCK_LINK;
# Board 212): the overlay leaves out MIPI_DSI_CLOCK_NON_CONTINUOUS
MODE_B585 = '30000 640,150,50,150 480,20,6,12'
CLOCK_STOPS = 0x400

# The sound cards an overlay turns on, by where the board's stock kernel
# plays its speaker (the clone tree's dts says why): an amplifier fed from
# the headphone output (its codec names use-ext-amplifier), the class D
# behind an amplifier line (a line, no use-ext-amplifier), the class D alone
# (no line), but for a board proven otherwise (r36s-panel.py's
# SPEAKER_FROM_SPKO)
AMPLIFIED, CLASSD_AMP, SIMPLE = 'rk817-sound-amplified', 'rk817-sound-classd-amp', 'rk817-sound-simple'
CARDS = (AMPLIFIED, CLASSD_AMP, SIMPLE)
LEFT = ['invert-absx', 'invert-absy']
BOTH = LEFT + ['invert-absrx', 'invert-absry']

# Each board, as its stock tree has it: the stock folder's name; the panel's
# reset; its power (a switch on a GPIO, or the RK817 rail it is on); the
# sticks' enable line and which axes the tree turns round; the speaker
# amplifier's line, or None, and its sound card; the battery's capacity
# (mAh); the panel's init commands and mode. An overlay that serves several
# boards has a name of its own, and the other boards' folders, whose trees
# give the same overlay but for the lines that name the trees (also). A
# board on its vendor's stock tree (vendor) has it under that folder (as
# VENDOR_FILE, or its own file name), and its sticks' tree (sticks) in
# arkos4clone's consoles; one with no second
# card slot (slot False) has its sdio turned off, or set up for the Wi-Fi
# chip soldered there: an RK915 (wifi, its host-wake line), as
# board/r36s/dts/rk3326-rk915.dtsi sets the slot up. One with buttons on
# other lines than the clone tree's names them (keys, by their node there),
# and one that charges below what its stock tree says, the voltage (volts,
# r36s-panel.py's CHARGE_VOLTAGE); one whose memory runs past the loader's 333
# MHz, its one rate in MHz and that step's voltage (memory, MEMORY_MHZ
# there), and no other board's overlay turns the DMC on; quiet: its panel's start sequence goes out
# with the clock lane at rest (r36s-panel.py's VENDOR_LINK).
# A board whose stock tree names the red light alone (red: bat_low_gpio on
# gpio0 PC1) names it on its light, with led-goes-dark: Color has Red and Off.
BOARDS = {
    'v1p3a': dict(stock='R36S-V12 2023-08-18 Variant 1 Panel 3 A', reset=P('gpio3 PD3'),
                  switch=P('gpio3 PA3'), rail=None, sticks=P('gpio2 PB3'), amp=P('gpio3 PA7'),
                  card=AMPLIFIED, mah=3124, init=151, mode=MODE_A),
    # Its stock tree names use-ext-amplifier, but its speaker is on the class
    # D (r36s-panel.py's SPEAKER_FROM_SPKO): silent on the amplified card,
    # playing on SPKO, on two units (1.1.2)
    'v1p8a': dict(stock='R36S-V12 2023-08-18 Variant 1 Panel 8 A', reset=P('gpio3 PD3'),
                  switch=P('gpio3 PA3'), rail=None, sticks=P('gpio2 PB3'), amp=P('gpio3 PA7'),
                  card=CLASSD_AMP, mah=3124, init=24, mode=MODE_B585, steady=True),
    'v2p1': dict(stock='R36S-V12 2023-08-18 Variant 2 Panel 1', reset=P('gpio3 PD3'),
                 switch=None, rail='vcc3v0_dvp', sticks=P('gpio2 PB4'), amp=None, red=True,
                 card=SIMPLE, mah=2808, init=24, mode=MODE_B),
    'v2p1a': dict(stock='R36S-V12 2023-08-18 Variant 2 Panel 1 A', reset=P('gpio3 PD3'),
                  switch=None, rail='vcc3v0_dvp', sticks=P('gpio2 PB4'), amp=P('gpio3 PA7'), red=True,
                  card=AMPLIFIED, mah=2808, init=24, mode=MODE_B),
    'v3p3': dict(stock='R36S-V12 2023-08-18 Variant 3 Panel 3', reset=P('gpio3 PB7'),
                 switch=P('gpio0 PB5'), rail=None, sticks=P('gpio2 PB3'), amp=P('gpio3 PA7'),
                 card=CLASSD_AMP, mah=3124, init=151, mode='26400 640,119,2,119 480,13,2,5'),
    'v3pa': dict(stock='R36S-V12 2023-08-18 Variant 3 Panel A', reset=P('gpio3 PB7'),
                 switch=P('gpio0 PB5'), rail=None, sticks=P('gpio2 PB3'), amp=P('gpio3 PA7'),
                 card=CLASSD_AMP, mah=3124, init=23, mode='30000 640,120,10,120 480,65,4,13'),
    'g80p8': dict(stock='G80CA-MB V1.2-20250422 Panel 8', name='G80C-MB and G80CA-MB Panel 8',
                  also=['G80C-MB V1.1-20250319 Panel 8', 'G80CA-MB V1.2-20250423 Panel 8',
                        'G80CA-MB V1.3-20251212 Panel 8'],
                  reset=P('gpio3 PD3'), switch=P('gpio3 PA3'), rail=None, sticks=P('gpio2 PB3'),
                  amp=None, card=SIMPLE, mah=3124, init=24, mode=MODE_B),
    'g80p9': dict(stock='G80CA-MB V1.2-20250422 Panel 9', name='G80C-MB and G80CA-MB Panel 9',
                  also=['G80C-MB V1.1-20250319 Panel 9', 'G80CA-MB V1.2-20250423 Panel 9'],
                  reset=P('gpio3 PD3'), switch=P('gpio3 PA3'), rail=None, sticks=P('gpio2 PB3'),
                  amp=None, card=SIMPLE, mah=3124, init=151, mode=MODE_A),
    # The K36: its stock trees' Panel 1 (and the same with "V2" and "2TF")
    # and Panel 4; its right stick turned round as well as its left
    # (arkos4clone's k36 tree, and a K36 on 1.1.2-rc.1, whose right stick
    # ran the wrong way with the left alone turned); a blue light beside the
    # red one, all four trees' charge_blue_gpio, as the R36 Ultra's below
    'k36p1': dict(stock='K36/Stock (Panel1)', name='K36 Panel 1',
                  also=['K36/Stock (Panel1 V2)', 'K36/Stock (Panel1 2TF)'], vendor=True,
                  sticks_tree='k36/rk3326-k36-linux.dtb', inverts=BOTH, blue=P('gpio0 PA0'),
                  reset=P('gpio3 PB7'), switch=P('gpio0 PB5'), rail=None, sticks=P('gpio2 PB4'),
                  amp=P('gpio3 PA7'), card=CLASSD_AMP, mah=2353, init=24,
                  mode='30000 640,150,50,150 480,20,6,12'),
    # The R36S-V12 EE clone (an R36S clone on the K36's board, printed
    # R36S-V12 2023-08-18 too), Panel 1: the K36 Panel 1's lines and panel,
    # its own battery, and its right stick NOT turned round. The board comes
    # both ways: arkos4clone has a tree for each ("clone type1 panel1", the
    # left stick turned alone, and "clone type1 panel1 invert", all four, as
    # its K36 tree), and nothing on the board tells them apart. A unit that
    # ran k36p1 on 1.1.2-rc.2 ran its right stick the wrong way on both axes
    # (the same unit, with the left turned alone, on 1.1.2-rc.1: right).
    # Its stock tree's file is rf3536k3ka.dtb. The third EE clone Panel 1
    # tree, Stock (P1) (from handhelds.wiki), names another battery (1848
    # mAh). Its lights are the K36's two
    'eep1': dict(stock='R36S EE-Clone/Stock (P1) [E93995] (2025)', name='R36S-V12 EE clone Panel 1',
                 also=['R36S EE-Clone/Stock (P1) [Indian] (shared by Nico Angelis)'], vendor=True,
                 file='rf3536k3ka.dtb', sticks_tree='clone type1 panel1/rk3326-r36s-type1-panel1-linux.dtb',
                 inverts=LEFT, blue=P('gpio0 PA0'), reset=P('gpio3 PB7'), switch=P('gpio0 PB5'), rail=None, sticks=P('gpio2 PB4'),
                 amp=P('gpio3 PA7'), card=CLASSD_AMP, mah=2808, init=24,
                 mode='30000 640,150,50,150 480,20,6,12'),
    # The R36S EE clone, Panel 4: the K36 Panel 4's lines and panel, its own
    # battery, and its right stick NOT turned round, as eep1 is to k36p1.
    # arkos4clone's tree for the R36S clone on this board with this panel
    # ("clone type1 panel2": the same reset, power and sticks' lines, the
    # same 151 init commands byte for byte, the same 2808 mAh) turns the left
    # stick alone. A unit printed R36S-V20 2025-05-18 ran k36p4 on 1.1.2 with
    # its right stick the wrong way on both axes; the stock tree it came with
    # gives this overlay, as does Stock (P4) [E93995-2020]. Stock (P4) (2024)
    # and (from handhelds.wiki) name other batteries (2675 and 2353 mAh). Its
    # lights are the K36's two
    'eep4': dict(stock='R36S EE-Clone/Stock (P4) [E93995-2022] (2025)', name='R36S EE clone Panel 4',
                 also=['R36S EE-Clone/Stock (P4) [E93995-2020] (shared by Celestia Yohane)'], vendor=True,
                 file='rf3536k3ka.dtb', sticks_tree='clone type1 panel2/rk3326-r36s-type1-panel2-linux.dtb',
                 inverts=LEFT, blue=P('gpio0 PA0'), reset=P('gpio3 PB7'), switch=P('gpio0 PB5'), rail=None, sticks=P('gpio2 PB4'),
                 amp=P('gpio3 PA7'), card=CLASSD_AMP, mah=2808, init=151,
                 mode='30000 640,46,2,44 480,16,2,14'),
    'k36p4': dict(stock='K36/Stock (Panel4)', name='K36 Panel 4', vendor=True,
                  sticks_tree='k36/rk3326-k36-linux.dtb', inverts=BOTH, blue=P('gpio0 PA0'),
                  reset=P('gpio3 PB7'), switch=P('gpio0 PB5'), rail=None, sticks=P('gpio2 PB4'),
                  amp=P('gpio3 PA7'), card=CLASSD_AMP, mah=2353, init=151,
                  mode='30000 640,46,2,44 480,16,2,14'),
    # The R36 Ultra: its two stock trees, the same 720x720 panel at 50 and
    # 45 MHz; its sdio is its RK915 Wi-Fi's, no second slot: both trees'
    # wireless-wlan, wifi_chip_type "rk915", its enable on gpio0 PA2
    # (WIFI,poweren_gpio) and its host-wake on gpio0 PA1 (WIFI,host_wake_irq);
    # and a blue light (blue) beside the clones' red one, both trees'
    # charge_blue_gpio. A board with blue names both on its red light, with
    # led-goes-dark: LED Lights' Color has Blue, Red and Off
    'ultrav1': dict(stock='R36 Ultra (emmc)/Stock', name='R36 Ultra V1', vendor=True,
                    sticks_tree='r36ultra/rk3326-r36ultra-linux.dtb', slot=False, wifi=P('gpio0 PA1'),
                    blue=P('gpio0 PA0'),
                    reset=P('gpio3 PD3'), switch=P('gpio3 PA3'), rail=None, sticks=P('gpio2 PB3'),
                    amp=P('gpio3 PA7'), card=CLASSD_AMP, mah=2832, init=24,
                    mode='50000 720,140,80,140 720,20,4,20'),
    'ultrav2': dict(stock='R36 Ultra (emmc)/Stock V2', name='R36 Ultra V2', vendor=True,
                    sticks_tree='r36ultra/rk3326-r36ultra-linux.dtb', slot=False, wifi=P('gpio0 PA1'),
                    blue=P('gpio0 PA0'),
                    reset=P('gpio3 PD3'), switch=P('gpio3 PA3'), rail=None, sticks=P('gpio2 PB3'),
                    amp=P('gpio3 PA7'), card=CLASSD_AMP, mah=2832, init=24,
                    mode='45000 720,140,80,140 720,20,4,20'),
    # The R36 Ultra X, board GRC802-MB V1.1-20260305: a 1024x768 panel on a
    # power switch of its own, FN, R2 and L2 on other lines than the clone
    # tree's, the R36 Ultra's RK915, and a 4.2 V cell its stock tree charges
    # to 4.35 V. Its panel lit with its stock tree's own mode and the clock
    # lane running, on 1.1.2 (Board 272), where the R46H's, on a controller of
    # the same kind, did not. Its stock tree names a second light's line
    # (charge_blue_gpio, gpio0 PA0) too, but nobody has said which lights its
    # case shows
    'ultrax': dict(stock='R36 Ultra X/Stock', name='R36 Ultra X', vendor=True,
                   sticks_tree='r36ultrax/rk3326-r36ultrax-linux.dtb', slot=False, wifi=P('gpio0 PA1'),
                   reset=P('gpio3 PD3'), switch=P('gpio2 PA4'), rail=None, sticks=P('gpio2 PB3'),
                   amp=P('gpio3 PA7'), card=AMPLIFIED, mah=3587, volts=4.2, memory=(528, 975000), init=160,
                   mode='62000 1024,90,80,80 768,16,8,8',
                   keys=dict(sw13=P('gpio3 PD2'), sw20=P('gpio3 PA0'), sw21=P('gpio3 PA6')),
                   jack_proof='its line low with nothing in it, high with a plug (a tester\'s log, 2026-12-24)'),
    # The Y3506 boards, on the Y3506 tree (tree='y3506'): their overlays
    # hold the panel, in its stock tree's native mode, the sound card (the
    # R36S's for the class D alone, the class D's with its amplifier line,
    # or the one with an amplifier fed from HP), the jack's polarity and the
    # battery, and nothing else (Y3506 below holds the rest). Each from the
    # stock tree its owner's unit came with: the 2551's, its own
    # rk3326-r35s-linux.dtb (file), in a folder named as its board; the
    # 2601's "GameConsole R36S Soy Sauce Panel 5", in a folder of that name,
    # whose panel lit it on 1.1.2-rc.1. Its jack is active high though its
    # tree says low (r36s-panel.py's JACK_ACTIVE_HIGH): "headphones in" at ten
    # starts of ten with its speaker playing (a tester's logs on 1.1.2,
    # 2026-12-21), and on a test card that turned the speaker off by it, its
    # line low and the handheld silent with nothing in, high and playing with
    # a plug (2026-12-23). jack_proof is a log that shows the jack reading
    # "out" with nothing in it, or its line at the level that is "out" on this
    # overlay: only a board with one has its speaker turned off while
    # headphones are in (JACK_PROVEN there, the overlay's zyperos,jack-proven)
    'ss2551': dict(stock='Y3506_V05_20251215-2551', name='Y3506_V05_20251215 2551', file='rk3326-r35s-linux.dtb',
                   tree='y3506', mah=3188, init=51, mode='40000 640,60,2,60 480,20,4,14',
                   card='rk817-sound-classd-amp', jack_low=False),
    'ss2601': dict(stock='R36S Soy Sauce Panel 5', name='Y3506_V05_20251215 2601', tree='y3506', mah=3156,
                   init=23, mode='40000 640,46,2,44 480,16,2,14', card='rk817-sound-amplified', jack_low=False,
                   jack_proof='its line low with nothing in it, high with a plug (a tester\'s logs, 2026-12-23)'),
    # The Y3506's other panels, each from a device tree made for the boards
    # with it (in folders R36S Soy Sauce Panel N): the 2601's tree but for
    # the panel. Panel 3 is the 2551's. Their jack stays as those trees have
    # it: no log of such a board yet
    'ssp1': dict(stock='R36S Soy Sauce Panel 1', name='Y3506 Panel 1', tree='y3506', mah=3156, init=19,
                 mode='40000 640,120,120,120 480,17,5,13', card='rk817-sound-amplified', jack_low=True),
    'ssp2': dict(stock='R36S Soy Sauce Panel 2', name='Y3506 Panel 2', tree='y3506', mah=3156, init=2,
                 mode='40000 640,120,120,120 480,17,5,13', card='rk817-sound-amplified', jack_low=True),
    'ssp4': dict(stock='R36S Soy Sauce Panel 4', name='Y3506 Panel 4', tree='y3506', mah=3156, init=151,
                 mode='40000 640,46,2,44 480,16,2,14', card='rk817-sound-amplified', jack_low=True),
    # Y3506_V04_20250529 marked 2548, from its own tree (in a folder of that
    # name and "Panel 2"): Panel 2's panel, the 2551's amplifier line and
    # jack (active high on the headset node) and battery, but its speaker's
    # amplifier fed from the headphone output (r36s-panel.py's
    # SPEAKER_FROM_HP): on the class D card its speaker stayed silent and
    # played once headphones moved the mux to HP (a tester's logs on 1.1.2),
    # and a unit of it on clone-ssp2 played its speaker from the headphone
    # output and read its jack the wrong way round (1.1.2-rc.3)
    'ss2548': dict(stock='Y3506_V04_20250529 2548 Panel 2', name='Y3506_V04_20250529 2548', tree='y3506',
                   mah=3188, init=2, mode='40000 640,120,120,120 480,17,5,13', card='rk817-sound-amplified',
                   jack_low=False, jack_proof='"headphones out" at five starts of six, its speaker playing, and '
                                              '"in" with each plug (a tester\'s logs, 2026-12-23)'),
}
VENDOR_FILE = 'rk3326-evb-lp3-v12-linux.dtb'

# What the Y3506 tree holds for every Y3506 board, as their stock trees have
# it (rk3326-gameconsole-r36s-y3506-zyperos.dts says why): each button by its
# code (the joypad's F1 to F5 as SELECT, START, L3, R3, FN), the volume keys,
# the sticks' multiplexer, the RK817's interrupt, the DC port, the second
# slot's card detect, the jack, the light, the panel's reset and enable
Y3506 = dict(
    buttons={
        0x220: P('gpio3 PA7'), 0x221: P('gpio3 PB0'), 0x222: P('gpio3 PB2'), 0x223: P('gpio3 PB1'),
        0x131: P('gpio3 PB6'), 0x130: P('gpio3 PB4'), 0x134: P('gpio3 PB3'), 0x133: P('gpio3 PB5'),
        0x136: P('gpio3 PA3'), 0x137: P('gpio3 PA0'), 0x138: P('gpio3 PA2'), 0x139: P('gpio3 PA1'),
        0x13a: P('gpio3 PA5'), 0x13b: P('gpio3 PA6'), 0x13d: P('gpio0 PB3'), 0x13e: P('gpio3 PD3'),
        0x13c: P('gpio3 PA4'),
    },
    volume={115: P('gpio3 PC6'), 114: P('gpio3 PC5')},
    sticks={'amux-en-gpios': P('gpio0 PC1'), 'amux-a-gpios': P('gpio0 PB5'), 'amux-b-gpios': P('gpio0 PB4')},
    pmic_int=P('gpio0 PA7'), dc=P('gpio3 PC7'), sdio_cd=P('gpio0 PB2'), jack=P('gpio2 PC6'),
    led=P('gpio0 PA5'), blue=P('gpio0 PA0'), reset=P('gpio3 PC0'), enable=P('gpio1 PC2'), amp=P('gpio3 PC4'),
)
Y3506_CARDS = ('rk817-sound', 'rk817-sound-classd-amp', 'rk817-sound-amplified')

# An RK915's slot, as board/r36s/dts/rk3326-rk915.dtsi sets it up: its enable
# line, GPIO0_A2, the slot's power sequence; the slot's switches
RK915_ENABLE = P('gpio0 PA2')
RK915_SLOT = ('non-removable', 'no-sd', 'no-mmc', 'supports-rk915', 'keep-power-in-suspend', 'mmc-pwrseq')

# The clone tree's buttons, by their node: each one's line and its code
CLONE_KEYS = dict(
    sw1=(P('gpio3 PC6'), 0x220), sw2=(P('gpio3 PC7'), 0x221), sw3=(P('gpio3 PC4'), 0x222), sw4=(P('gpio3 PC5'), 0x223),
    sw5=(P('gpio3 PC0'), 0x131), sw6=(P('gpio3 PC1'), 0x130), sw7=(P('gpio3 PC3'), 0x134), sw8=(P('gpio3 PC2'), 0x133),
    sw11=(P('gpio2 PB5'), 0x13d), sw12=(P('gpio2 PB6'), 0x13e), sw13=(P('gpio3 PB2'), 0x13c),
    sw15=(P('gpio3 PB5'), 0x136), sw16=(P('gpio3 PB3'), 0x137), sw19=(P('gpio3 PD0'), 0x13a),
    sw20=(P('gpio3 PB4'), 0x139), sw21=(P('gpio3 PB6'), 0x138), sw22=(P('gpio3 PD1'), 0x13b),
)

# What the clone tree holds for every board (rk3326-gameconsole-r36s-clone-zyperos.dts)
SHARED = dict(dc=P('gpio3 PA5'), host=P('gpio3 PA4'), led=P('gpio0 PC1'), jack=P('gpio2 PC6'))

# The headphone jack's line, gpio2 PC6 with its pull-up, as a clone reads it:
# low with nothing in the jack, high with a plug. A G80CA-MB Panel 8 read it
# low at two starts that played nothing at all ("gpio-22 ... in lo", the
# pin's pull up), held at HP, where its headphones play, so none were in; in
# a later test the line moved with each plug, and its speaker stayed silent
# with headphones in or out (a tester's logs, 2026-12-11)
JACK_LINE = dict(empty=0, plug=1)

failed = []

# What a tree says of the light, for LED Lights' Color (src/sidelights.h,
# side_one_read): each light that says any of it, as (high, low, goes dark)
LIGHT_PROPS = ('led-high-color', 'led-low-color', 'led-goes-dark')
def light_names(leds):
    return [(n.text('led-high-color') or None, n.text('led-low-color') or None, 'led-goes-dark' in n.props)
            for n in leds.kids if any(c in n.props for c in LIGHT_PROPS)]



def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        failed.append(what)
    return ok


def name(line):
    return 'gpio%d P%s%d' % (line[0], 'ABCD'[line[1] // 8], line[1] % 8)


# ---- a flattened device tree ------------------------------------------------

class Node:
    def __init__(self, nm, parent):
        self.name, self.parent, self.props, self.kids = nm, parent, {}, []

    @property
    def path(self):
        if self.parent is None:
            return '/'
        up = self.parent.path
        return (up if up != '/' else '') + '/' + self.name

    def u32s(self, k):
        v = self.props.get(k)
        return None if v is None else list(struct.unpack('>%dI' % (len(v) // 4), v))

    def text(self, k):
        v = self.props.get(k)
        return None if v is None else v.rstrip(b'\0').decode(errors='replace')

    def texts(self, k):
        v = self.props.get(k)
        return [] if v is None else [x.decode() for x in v.rstrip(b'\0').split(b'\0')]

    def walk(self):
        yield self
        for k in self.kids:
            yield from k.walk()

    def at(self, path):
        n = self
        for part in [p for p in path.split('/') if p]:
            n = next((k for k in n.kids if k.name == part), None)
            if n is None:
                return None
        return n

    def on(self):
        n = self
        while n is not None:
            if n.text('status') not in (None, 'okay', 'ok'):
                return False
            n = n.parent
        return True


def fdt(data):
    _, _, off_struct, off_strings = struct.unpack('>IIII', data[:16])
    i, root, cur = off_struct, None, None
    while True:
        tok, = struct.unpack('>I', data[i:i + 4])
        i += 4
        if tok == 1:
            end = data.index(b'\0', i)
            node = Node(data[i:end].decode(), cur)
            i = (end + 4) & ~3
            if cur:
                cur.kids.append(node)
            else:
                root = node
            cur = node
        elif tok == 2:
            cur = cur.parent
        elif tok == 3:
            size, at = struct.unpack('>II', data[i:i + 8])
            i += 8
            end = data.index(b'\0', off_strings + at)
            cur.props[data[off_strings + at:end].decode()] = data[i:i + size]
            i = (i + size + 3) & ~3
        elif tok == 9:
            return root


def load(path):
    with open(path, 'rb') as f:
        return fdt(f.read())


def nodes(root):
    """A tree as its nodes and their properties, in order: two dtc versions
    can lay the same tree out in other bytes (the strings block)"""
    return [(n.path, sorted(n.props.items())) for n in root.walk()]


# ---- an overlay, read alone --------------------------------------------------

class Overlay:
    """An overlay's fragments by what they name: a label (&label) or a path
    (&{/path}), and the labels its cells name (its __fixups__)"""
    def __init__(self, path):
        self.root = load(path)
        self.by = {}
        self.refs = {}     # (fragment path, property) -> {offset: label}
        fix = self.root.at('/__fixups__')
        targets = {}
        for label, v in (fix.props.items() if fix else []):
            for ref in v.rstrip(b'\0').decode().split('\0'):
                where, prop, off = ref.rsplit(':', 2)
                if prop == 'target':
                    targets[where] = label
                else:
                    self.refs.setdefault((where, prop), {})[int(off)] = label
        for frag in self.root.kids:
            if not frag.name.startswith('fragment@'):
                continue
            key = targets.get(frag.path) or frag.text('target-path')
            self.by[key] = frag.at('__overlay__')

    def gpio(self, key, prop):
        """A GPIO property of the fragment for key, as (bank, pin, flags)"""
        node = self.by.get(key)
        v = node.u32s(prop) if node else None
        refs = self.refs.get((node.path, prop), {}) if node else {}
        if not v or len(v) != 3 or not refs.get(0, '').startswith('gpio'):
            return None
        return int(refs[0][4:]), v[1], v[2]

    def gpio_at(self, node, prop):
        """A GPIO property of any node of the overlay, as (bank, pin, flags)"""
        v = node.u32s(prop)
        refs = self.refs.get((node.path, prop), {})
        if not v or len(v) != 3 or not refs.get(0, '').startswith('gpio'):
            return None
        return int(refs[0][4:]), v[1], v[2]

    def pins(self, key):
        node = self.by.get(key)
        v = node.u32s('rockchip,pins') if node else None
        return None if not v or len(v) != 4 else (v[0], v[1], v[2])


def check_overlay(oid, b):
    path = os.path.join(OVERLAYS, 'clone-%s.dtbo' % oid)
    print('clone-%s (%s)' % (oid, b['stock']))
    if not check(os.path.isfile(path) and os.path.isfile(path[:-5] + '.dts'), 'clone-%s.dts and .dtbo are there' % oid):
        return
    with tempfile.TemporaryDirectory() as t:
        out = os.path.join(t, 'o.dtbo')
        try:
            r = subprocess.run([DTC, '-q', '-@', '-I', 'dts', '-O', 'dtb', '-o', out, path[:-5] + '.dts'])
        except FileNotFoundError:
            sys.exit('r36s-clone-check: no %s (dtc: brew install dtc, apt install device-tree-compiler)' % DTC)
        same = r.returncode == 0 and nodes(load(out)) == nodes(load(path))
    check(same, 'its .dtbo is dtc\'s build of its .dts')
    # U-Boot lays it on the tree in place, in the room boot-slots.cmd's fdt
    # resize makes: everything the overlay adds is in it, so it fits when the
    # overlay itself does
    with open(os.path.join(BOARD, 'boot-slots.cmd')) as f:
        room = int(re.search(r'fdt resize (\d+)', f.read()).group(1))
    check(os.path.getsize(path) < room, 'its %d bytes fit the %d bytes of room U-Boot makes (fdt resize)' % (
        os.path.getsize(path), room))
    o = Overlay(path)
    model = o.by.get('/') and o.by['/'].text('model')
    check(model == 'R36S clone: ' + b.get('name', b['stock']), 'model "%s"' % model)
    # Its speaker may be turned off with headphones in, only with a proof
    proven = any('zyperos,jack-proven' in n.props for n in o.by.values())
    at_root = 'zyperos,jack-proven' in o.by['/'].props if o.by.get('/') else False
    check(proven == at_root == bool(b.get('jack_proof')),
          'its jack %s' % ('proven: ' + b['jack_proof'] if b.get('jack_proof') else
                           'not proven, so nothing turns its speaker off'))
    panel = o.by.get('internal_display')
    if not check(panel is not None and panel.text('compatible') == 'rocknix,generic-dsi',
                 'the panel is generic-dsi\'s'):
        return
    desc = panel.texts('panel_description')
    m = next((l for l in desc if l.startswith('M ')), '')
    got = re.match(r'M clock=(\d+) horizontal=([\d,]+) vertical=([\d,]+)', m)
    check(got and ' '.join(got.groups()) == b['mode'], 'its mode %s' % b['mode'])
    flags = re.search(r'^G .* flags=(0x[0-9a-f]+)$', next((l for l in desc if l.startswith('G ')), ''))
    check(flags and bool(int(flags.group(1), 16) & CLOCK_STOPS) != b.get('steady', False),
          'its DSI clock %s' % ('never stops' if b.get('steady') else 'stops between lines'))
    check(sum(1 for l in desc if l.startswith('I ')) == b['init'], 'its %d init commands' % b['init'])
    check(('zyperos,init-lp-clock' in panel.props) == b.get('quiet', False),
          'its start sequence with the clock lane %s' % ('at rest' if b.get('quiet') else 'running'))
    if b.get('tree') == 'y3506':
        # Its panel, its sound card and its battery alone: the Y3506 tree
        # holds the rest
        amped = b['card'] != 'rk817-sound'
        want = ['/', '/rk817-sound', 'battery', 'internal_display'] + (
            ['/' + b['card'], 'y3506_spk_amp'] if amped else [])
        check(sorted(o.by) == sorted(want) and sorted(panel.props) == ['compatible', 'panel_description'],
              'nothing but its model, its panel\'s mode and init, its sound card, its battery')
        card = o.by.get('/' + b['card'])
        check(card is not None and o.gpio_at(card, 'simple-audio-card,hp-det-gpios') ==
              Y3506['jack'] + (1 if b['jack_low'] else 0,) and (card.text('status') == 'okay') == amped,
              'its card %s, the jack active %s' % (b['card'], 'low' if b['jack_low'] else 'high'))
        if amped:
            check(o.by['y3506_spk_amp'].text('status') == 'okay' and o.by['/rk817-sound'].text('status') == 'disabled',
                  'its amplifier on, the R36S\'s card off')
        bat = o.by.get('battery')
        check(bat is not None and bat.u32s('charge-full-design-microamp-hours') == [b['mah'] * 1000],
              'a %d mAh battery' % b['mah'])
        return
    check(o.gpio('internal_display', 'reset-gpios') == b['reset'] + (1,), 'reset on %s, active low' % name(b['reset']))
    check(o.pins('lcd_rst') == b['reset'] + (0,), 'the reset pin is a GPIO (lcd_rst)')
    supply = b['rail'] or 'vcc18_lcd0'
    sup = [o.refs.get((panel.path, k), {}).get(0) for k in ('vdd-supply', 'iovcc-supply')]
    check(sup == [supply, supply], 'the panel\'s vdd and iovcc on %s' % supply)
    if b['switch']:
        check(o.gpio('vcc18_lcd0', 'gpio') == b['switch'] + (0,), 'its power switch on %s, on while high' % name(b['switch']))
        check(o.pins('vcc18_lcd_n') == b['switch'] + (0,), 'the switch\'s pin is a GPIO (vcc18_lcd_n)')
    else:
        check(o.by.get('vcc18_lcd0') is not None and o.by['vcc18_lcd0'].text('status') == 'disabled',
              'no power switch: vcc18_lcd0 off')
    check(o.gpio('joypad', 'amux-en-gpios') == b['sticks'] + (1,), 'the sticks\' enable on %s' % name(b['sticks']))
    pad = o.by.get('joypad')
    turned = sorted(k for k in BOTH if pad is not None and k in pad.props)
    check(turned == sorted(b.get('inverts', LEFT)), 'the sticks\' axes turned round: %s' % ' '.join(b.get('inverts', LEFT)))
    own = {k.name: o.gpio_at(k, 'gpios') for k in (pad.kids if pad is not None else [])}
    check(own == {k: v + (1,) for k, v in b.get('keys', {}).items()} and ('btn_pins' in o.by) == bool(own),
          'its buttons %s' % (', '.join('%s on %s' % (k, name(v)) for k, v in sorted(b['keys'].items()))
                              if b.get('keys') else 'on the clone tree\'s lines'))
    if b['amp']:
        check(o.gpio('spk_amp', 'enable-gpios') == b['amp'] + (0,), 'the amplifier line on %s' % name(b['amp']))
    else:
        check('spk_amp' not in o.by, 'no amplifier line')
    check(o.by.get('/' + b['card']) is not None and not any('/' + c in o.by for c in CARDS if c != b['card']),
          'the sound card %s' % b['card'])
    sdio = o.by.get('sdio')
    if b.get('slot', True):
        check(sdio is None, 'the second slot left as the clone tree has it')
    elif b.get('wifi'):
        check(sdio is not None and sdio.text('status') == 'okay'
              and all(k in sdio.props for k in RK915_SLOT)
              and sdio.u32s('max-frequency') == [50000000],
              'no second slot: sdio is the RK915\'s, %s, at 50 MHz' % ', '.join(RK915_SLOT))
        seq = o.by.get('/') and o.by['/'].at('rk915-pwrseq')
        check(seq is not None and seq.text('compatible') == 'mmc-pwrseq-simple'
              and o.gpio_at(seq, 'reset-gpios') == RK915_ENABLE + (1,)
              and seq.u32s('post-power-on-delay-ms') == [200]
              and sdio.u32s('mmc-pwrseq') == seq.u32s('phandle'),
              'its power sequence: the RK915\'s enable on %s, active low, 200 ms' % name(RK915_ENABLE))
        chip = sdio.at('wifi@1') if sdio is not None else None
        check(chip is not None and chip.text('compatible') == 'rockchip,rk915' and chip.u32s('reg') == [1]
              and o.gpio_at(chip, 'interrupts-extended') == b['wifi'] + (1,)
              and o.refs.get((chip.path, 'nvmem-cells'), {}).get(0) == 'cpu_id',
              'wifi@1 is the RK915, its interrupt %s on its rising edge, its MAC from cpu_id' % name(b['wifi']))
    else:
        check(sdio is not None and sdio.text('status') == 'disabled', 'no second slot: sdio off')
    bat = o.by.get('battery')
    check(bat is not None and bat.u32s('charge-full-design-microamp-hours') == [b['mah'] * 1000],
          'a %d mAh battery' % b['mah'])
    if b.get('volts'):
        check(bat is not None and bat.u32s('constant-charge-voltage-max-microvolt') == [int(b['volts'] * 1000000)],
              'charged to %.2f V' % b['volts'])
    dmc = o.by.get('dmc')
    if b.get('memory'):
        table = o.by['/'].at('opp-table-dmc-clone')
        check(dmc is not None and dmc.text('status') == 'okay'
              and o.refs.get((dmc.path, 'center-supply'), {}).get(0) == 'vdd_logic'
              and table is not None and dmc.u32s('operating-points-v2') == table.u32s('phandle')
              and memory_steps(table) == [b['memory']],
              'its memory at %d MHz and %.3f V, its one step' % (b['memory'][0], b['memory'][1] / 1e6))
    else:
        check(dmc is None, 'its memory left at the loader\'s 333 MHz: no board\'s until its RAM\'s type is known')


def memory_steps(table):
    """A DMC table's steps that are on, (MHz, uV)"""
    return [(k.u32s('opp-hz')[1] // 1000000, k.u32s('opp-microvolt')[0]) for k in table.kids if k.on()]


# ---- an overlay on the built clone tree --------------------------------------

def gpio_of(root, by_phandle, node, prop):
    v = node.u32s(prop)
    if not v or len(v) != 3:
        return None
    bank = by_phandle.get(v[0])
    banks = {'ff040000': 0, 'ff250000': 1, 'ff260000': 2, 'ff270000': 3}
    if bank is None or '@' not in bank.name or bank.name.split('@')[1] not in banks:
        return None
    return banks[bank.name.split('@')[1]], v[1], v[2]


def pins_held(root, by_phandle):
    """Each pin an enabled part holds: by its default pin states and by its
    GPIO lines, (bank, pin) -> {the part}"""
    held = {}

    def owner(n):
        while n is not None and 'compatible' not in n.props:
            n = n.parent
        return n.path if n is not None else '?'
    for n in root.walk():
        if n.path.startswith('/__') or not n.on() or (n.parent and n.parent.name == 'pinctrl'):
            continue
        if n.path.startswith('/pinctrl'):
            continue
        names = n.texts('pinctrl-names')
        for k in n.props:
            if k.startswith('pinctrl-') and k != 'pinctrl-names':
                idx = int(k.split('-')[1])
                if idx >= len(names) or names[idx] not in ('default', 'init'):
                    continue
                for h in n.u32s(k):
                    st = by_phandle.get(h)
                    pins = (st.u32s('rockchip,pins') if st else None) or []
                    for j in range(0, len(pins) - 3, 4):
                        held.setdefault((pins[j], pins[j + 1]), set()).add(owner(n))
            elif k == 'cd-gpios' and 'non-removable' in n.props:
                # The mmc core asks for a slot's card detect only when it is
                # removable (mmc_of_parse, drivers/mmc/core/host.c), so a
                # non-removable slot's, left from the tree it was laid on,
                # holds no pin
                continue
            elif (k.endswith('-gpios') or k.endswith('-gpio') or k == 'gpios' or k == 'gpio') \
                    and len(n.props[k]) == 12:
                g = gpio_of(root, by_phandle, n, k)
                if g:
                    held.setdefault(g[:2], set()).add(owner(n))
    return held


def applied(oid, base, tool, what):
    """The overlay laid on the built tree with fdtoverlay, and its phandles
    and labels; None if it does not apply"""
    with tempfile.TemporaryDirectory() as t:
        out = os.path.join(t, 'applied.dtb')
        r = subprocess.run([tool, '-i', base, '-o', out, os.path.join(OVERLAYS, 'clone-%s.dtbo' % oid)],
                           capture_output=True, text=True)
        if not check(r.returncode == 0, 'fdtoverlay lays it on the %s%s' % (
                what, (': ' + r.stderr.strip()) if r.returncode else '')):
            return None
        root = load(out)
    ph = {}
    for n in root.walk():
        v = n.u32s('phandle')
        if v:
            ph[v[0]] = n
    return root, ph, lambda lb: root.at(root.at('/__symbols__').text(lb))


def check_y3506_applied(oid, b, base, tool):
    print('clone-%s on %s' % (oid, os.path.basename(base)))
    got = applied(oid, base, tool, 'Y3506 tree')
    if got is None:
        return
    root, ph, label = got
    gp = lambda n, k: n is not None and gpio_of(root, ph, n, k)
    Y = Y3506
    check(root.text('model') == 'R36S clone: ' + b.get('name', b['stock']), 'model "%s"' % root.text('model'))
    panel = label('internal_display')
    check(panel.text('compatible') == 'rocknix,generic-dsi' and panel.on(), 'the panel: generic-dsi, on')
    check(gp(panel, 'reset-gpios') == Y['reset'] + (1,) and gp(panel, 'enable-gpios') == Y['enable'] + (1,),
          'the panel\'s reset on %s and its enable on %s, both active low' % (name(Y['reset']), name(Y['enable'])))
    vdd = ph.get((panel.u32s('vdd-supply') or [0])[0])
    io = ph.get((panel.u32s('iovcc-supply') or [0])[0])
    check(vdd is io and vdd is not None and vdd.name == 'LDO_REG8' and vdd.u32s('regulator-min-microvolt') ==
          [3300000] and 'regulator-always-on' in vdd.props, 'the panel\'s power: the RK817\'s LDO8 at 3.3 V, always on')
    pad = label('joypad')
    codes = {k.u32s('linux,code')[0]: gp(k, 'gpios') for k in pad.kids if 'gpios' in k.props}
    check(codes == {c: l + (1,) for c, l in Y['buttons'].items()},
          'its %d buttons on their pins, each active low' % len(Y['buttons']))
    pulled = set()
    for h in pad.u32s('pinctrl-0') or []:
        pins = ph[h].u32s('rockchip,pins') if h in ph else []
        pulled |= {(pins[j], pins[j + 1]) for j in range(0, len(pins) - 3, 4) if pins[j + 2] == 0}
    check(pulled == set(Y['buttons'].values()), 'btn-pins: each button\'s pin a GPIO, pulled up, and no other')
    check(all(gp(pad, k) == v + (1,) for k, v in Y['sticks'].items()) and pad.u32s('amux-channel-mapping') ==
          [3, 2, 0, 1] and pad.u32s('io-channels')[1:] == [1]
          and sorted(k for k in BOTH if k in pad.props) == sorted(LEFT),
          'the sticks: enable %s, select %s and %s, ADC channel 1, channels 3 2 0 1, the left turned round' % (
              name(Y['sticks']['amux-en-gpios']), name(Y['sticks']['amux-a-gpios']), name(Y['sticks']['amux-b-gpios'])))
    check([pad.u32s(k) for k in ('joypad-vendor', 'joypad-product', 'joypad-revision')] ==
          [[0x0001], [0x1188], [0x0188]] and pad.text('joypad-name') == 'r36s_Gamepad' and 'pwms' not in pad.props,
          'the pad as the genuine R36S\'s, r36s_Gamepad 0001:1188:0188 (R36S_SDL_PAD), no rumble')
    vol = root.at('/gpio-keys-vol')
    keys = {k.u32s('linux,code')[0]: gp(k, 'gpios') for k in vol.kids if 'gpios' in k.props} if vol else {}
    check(vol is not None and vol.on() and keys == {c: l + (1,) for c, l in Y['volume'].items()},
          'the volume keys on gpio-keys, up %s, down %s' % (name(Y['volume'][115]), name(Y['volume'][114])))
    pmic = label('rk817')
    irq = ph.get((pmic.u32s('interrupt-parent') or [0])[0])
    check(irq is not None and irq.name.endswith('@ff040000') and pmic.u32s('interrupts') == [Y['pmic_int'][1], 8]
          and label('pmic_int').u32s('rockchip,pins') == [0, Y['pmic_int'][1], 0, label('pcfg_pull_up').u32s('phandle')[0]],
          'the RK817\'s interrupt on %s, low, pulled up' % name(Y['pmic_int']))
    dc = root.at('/dc-charger')
    check(dc is not None and not dc.on() and gp(dc, 'gpios') == Y['dc'] + (0,),
          'no dc-charger: %s reads high with a charger and without one, and the RK817 is its charger' % name(Y['dc']))
    host = label('vcc_host')
    otg = label('otg_switch')
    check('gpio' not in host.props and ph.get((host.u32s('vin-supply') or [0])[0]) is otg
          and ph.get(label('usb20_otg').u32s('vbus-supply')[0]) is host and not label('pwm0').on(),
          'the OTG port\'s 5 V: vcc_host on the RK817\'s otg_switch, under the controller; PWM0 off')
    for slot in ('sdmmc', 'sdio'):
        n = label(slot)
        io = ph.get(n.u32s('vqmmc-supply')[0])
        check(n.on() and 'sd-uhs-sdr104' in n.props and io.u32s('regulator-min-microvolt') == [1800000]
              and io.u32s('regulator-max-microvolt') == [3300000],
              '%s with its UHS modes, its I/O rail from 1.8 to 3.3 V' % slot)
    check(gp(label('sdio'), 'cd-gpios') == Y['sdio_cd'] + (1,), 'the second slot\'s card detect on %s' % name(Y['sdio_cd']))
    cards = {c: root.at('/' + c) for c in Y3506_CARDS}
    card = cards[b['card']]
    route = list(zip(*[iter(card.texts('simple-audio-card,routing'))] * 2)) if card else []
    check(card is not None and card.on() and not any(n.on() for c, n in cards.items() if c != b['card'])
          and gp(card, 'simple-audio-card,hp-det-gpios') == Y['jack'] + (1 if b['jack_low'] else 0,),
          'the sound card %s, the only one on, the jack on %s active %s' % (
              b['card'], name(Y['jack']), 'low' if b['jack_low'] else 'high'))
    amp = label('y3506_spk_amp')
    if b['card'] != 'rk817-sound':
        feed = ('HPOL', 'HPOR') if b['card'] == 'rk817-sound-amplified' else ('SPKO', 'SPKO')
        check(amp.on() and gp(amp, 'enable-gpios') == Y['amp'] + (0,)
              and ph.get(card.u32s('simple-audio-card,aux-devs')[0]) is amp
              and ('Speaker Amp INL', feed[0]) in route and ('Speaker Amp INR', feed[1]) in route
              and ('Internal Speakers' in card.texts('simple-audio-card,pin-switches')) == (feed[0] == 'HPOL'),
              'the speaker on its amplifier, its line on %s, fed from %s' % (name(Y['amp']), ' and '.join(sorted(set(feed)))))
    else:
        check(not amp.on() and ('Speaker', 'SPKO') in route, 'the speaker on the class D (SPKO), no amplifier line')
    led = [n for n in label('leds').kids if n.on() and 'gpios' in n.props]
    check(sorted((n.u32s('color'), gp(n, 'gpios'), n.text('function')) for n in led)
          == [([1], Y['led'] + (0,), 'status'), ([3], Y['blue'] + (0,), 'status')],
          'two lights, red:status on %s and blue:status on %s' % (name(Y['led']), name(Y['blue'])))
    check(light_names(label('leds')) == [(None, 'blue', True)],
          'the light names blue alone, and goes dark: Color has Blue and Off')
    regs = {n.name: n for n in pmic.at('regulators').kids}
    check('regulator-always-on' in regs['LDO_REG7'].props and regs['LDO_REG9'].u32s('regulator-min-microvolt')
          == [1100000] and 'regulator-always-on' in regs['LDO_REG9'].props
          and regs['LDO_REG4'].u32s('regulator-min-microvolt') == [3000000],
          'LDO7 always on, LDO9 at 1.1 V always on, the PMU\'s I/O at 3.0 V')
    bat = label('battery')
    check(bat.u32s('charge-full-design-microamp-hours') == [b['mah'] * 1000], 'a %d mAh battery' % b['mah'])
    aliases = root.at('/aliases')
    check(label('wdt').on() and aliases.text('mmc0') == label('sdmmc').path and aliases.text('mmc1') == label('sdio').path,
          'the watchdog on, the boot card mmc0, the other slot mmc1')
    rst = label('soc_slppin_rst').u32s('rockchip,pins')
    check(rst is not None and rst[:3] == [0, 4, 2], 'the RK817\'s reset line, gpio0 PA4 in function 2 (zypmicrst)')
    twice = {p: o for p, o in pins_held(root, ph).items() if len(o) > 1}
    check(not twice, 'no pin held by two parts%s' % ''.join(
        '; %s: %s' % (name(p), ', '.join(sorted(o))) for p, o in sorted(twice.items())))


def check_applied(oid, b, base, tool):
    print('clone-%s on %s' % (oid, os.path.basename(base)))
    with tempfile.TemporaryDirectory() as t:
        out = os.path.join(t, 'applied.dtb')
        r = subprocess.run([tool, '-i', base, '-o', out, os.path.join(OVERLAYS, 'clone-%s.dtbo' % oid)],
                           capture_output=True, text=True)
        if not check(r.returncode == 0, 'fdtoverlay lays it on the clone tree%s' % (
                (': ' + r.stderr.strip()) if r.returncode else '')):
            return
        root = load(out)
    ph = {}
    for n in root.walk():
        v = n.u32s('phandle')
        if v:
            ph[v[0]] = n
    label = lambda lb: root.at(root.at('/__symbols__').text(lb))
    gp = lambda n, k: n is not None and gpio_of(root, ph, n, k)
    check(root.text('model') == 'R36S clone: ' + b.get('name', b['stock']), 'model "%s"' % root.text('model'))
    panel = label('internal_display')
    check(panel.text('compatible') == 'rocknix,generic-dsi' and panel.on(), 'the panel: generic-dsi, on')
    check(gp(panel, 'reset-gpios') == b['reset'] + (1,), 'the panel\'s reset on %s' % name(b['reset']))
    vdd = ph.get((panel.u32s('vdd-supply') or [0])[0])
    io = ph.get((panel.u32s('iovcc-supply') or [0])[0])
    if b['switch']:
        check(vdd is io and vdd is not None and vdd.on() and vdd.text('compatible') == 'regulator-fixed'
              and gp(vdd, 'gpio') == b['switch'] + (0,), 'the panel\'s power: a switch on %s' % name(b['switch']))
    else:
        check(vdd is io and vdd is not None and vdd.text('regulator-name') == b['rail'] and vdd.on()
              and vdd.u32s('regulator-min-microvolt') == [3300000],
              'the panel\'s power: the RK817\'s %s at 3.3 V' % b['rail'])
        check(not label('vcc18_lcd0').on(), 'vcc18_lcd0 off, its pin left alone')
    pad = label('joypad')
    check(gp(pad, 'amux-en-gpios') == b['sticks'] + (1,), 'the sticks\' enable on %s' % name(b['sticks']))
    check([pad.u32s(k) for k in ('joypad-vendor', 'joypad-product', 'joypad-revision')] ==
          [[0x0001], [0x1188], [0x0188]] and pad.text('joypad-name') == 'r36s_Gamepad',
          'the pad as the genuine R36S\'s, r36s_Gamepad 0001:1188:0188 (R36S_SDL_PAD)')
    turned = sorted(k for k in BOTH if k in pad.props)
    check(turned == sorted(b.get('inverts', LEFT)) and pad.u32s('amux-channel-mapping') == [2, 3, 1, 0],
          'the sticks\' channels 2 3 1 0, their axes turned round: %s' % ' '.join(b.get('inverts', LEFT)))
    keys = {n: (l, c) for n, (l, c) in CLONE_KEYS.items()}
    keys.update({n: (l, CLONE_KEYS[n][1]) for n, l in b.get('keys', {}).items()})
    check({k.name: (gp(k, 'gpios'), k.u32s('linux,code')) for k in pad.kids if 'gpios' in k.props} ==
          {n: (l + (1,), [c]) for n, (l, c) in keys.items()}, 'its %d buttons on their pins, each active low' % len(keys))
    pulled = set()
    for h in pad.u32s('pinctrl-0') or []:
        pins = ph[h].u32s('rockchip,pins') if h in ph else []
        pulled |= {(pins[j], pins[j + 1]) for j in range(0, len(pins) - 3, 4) if pins[j + 2] == 0
                   and pins[j + 3] == label('pcfg_pull_up').u32s('phandle')[0]}
    check(pulled == {l for l, _ in keys.values()}, 'btn-pins: each button\'s pin a GPIO, pulled up, and no other')
    amp = label('spk_amp')
    cards = {c: root.at('/' + c) for c in CARDS}
    card = cards[b['card']]
    check(None not in cards.values(), 'the tree has the three sound cards (%s)' % ', '.join(CARDS))
    check(card is not None and card.on() and not any(n is not None and n.on() for c, n in cards.items() if c != b['card']),
          'the sound card %s, the only one on' % b['card'])
    if b['amp']:
        check(amp.on() and gp(amp, 'enable-gpios') == b['amp'] + (0,), 'the amplifier line on %s' % name(b['amp']))
    else:
        check(not amp.on(), 'no amplifier line')
    check(card is not None and gp(card, 'simple-audio-card,hp-det-gpios') == SHARED['jack'] + (0,),
          'the jack on gpio2 PC6, active high')
    bat = label('battery')
    check(bat.u32s('charge-full-design-microamp-hours') == [b['mah'] * 1000], 'a %d mAh battery' % b['mah'])
    # Its memory: the DMC driver on its one step, on vdd_logic, whose range
    # has the step's voltage; off on every other board
    dmc, logic = label('dmc'), label('vdd_logic')
    if b.get('memory'):
        table = ph.get((dmc.u32s('operating-points-v2') or [0])[0])
        check(dmc.on() and dmc.text('compatible') == 'rockchip,px30-dmc'
              and ph.get((dmc.u32s('center-supply') or [0])[0]) is logic
              and table is not None and memory_steps(table) == [b['memory']]
              and logic.u32s('regulator-min-microvolt')[0] <= b['memory'][1] <= logic.u32s('regulator-max-microvolt')[0],
              'its memory driver on, one step, %d MHz at %.3f V, in vdd_logic\'s range' % (
                  b['memory'][0], b['memory'][1] / 1e6))
    else:
        check(not dmc.on(), 'its memory driver off: the loader\'s 333 MHz')
    # The parts every clone shares
    dc = root.at('/dc-charger')
    check(dc is not None and dc.on() and gp(dc, 'gpios') == SHARED['dc'] + (0,), 'the DC port: dc-charger on gpio3 PA5')
    host = label('vcc_host')
    check(gp(host, 'gpio') == SHARED['host'] + (0,) and 'regulator-always-on' not in host.props
          and ph.get(label('usb20_otg').u32s('vbus-supply')[0]) is host,
          'the OTG port\'s 5 V on gpio3 PA4, under the controller')
    led = [n for n in label('leds').kids if n.on() and 'gpios' in n.props]
    red = [n for n in led if n.u32s('color') == [1]]
    check(len(red) == 1 and gp(red[0], 'gpios') == SHARED['led'] + (0,) and red[0].text('function') == 'status',
          'its red light, red:status on gpio0 PC1')
    named = light_names(label('leds'))
    if b.get('blue'):
        blue = [n for n in led if n.u32s('color') == [3]]
        check(len(led) == 2 and len(blue) == 1 and gp(blue[0], 'gpios') == b['blue'] + (0,)
              and blue[0].text('function') == 'status', 'its blue light, blue:status on %s, and no other' % name(b['blue']))
        check(named == [('red', 'blue', True)], 'the light names red and blue, and goes dark: Color has Blue, Red and Off')
        pins = label('led_pins').u32s('rockchip,pins')
        check({tuple(pins[j:j + 2]) for j in range(0, len(pins), 4)} == {SHARED['led'], b['blue']}, 'both lights\' pins GPIOs')
    elif b.get('red'):
        check(len(led) == 1 and named == [('red', None, True)], 'the light names red alone, and goes dark: Color has Red and Off')
    else:
        check(len(led) == 1 and not named,
              'its one red LED names nothing: no LED Lights Color, dark at rest')
    check(label('wdt').on() and not label('emmc').on() and label('adc_keys').on(),
          'the watchdog on, no eMMC, the volume keys on the ADC')
    # What adc-keys makes of a reading (0 to 1023 of 1.8 V): the nearest of the
    # keys' voltages and the one with no key down (adc_keys_poll)
    keys = label('adc_keys')
    levels = [(keys.u32s('keyup-threshold-microvolt')[0], 0)] + [
        (n.u32s('press-threshold-microvolt')[0], n.u32s('linux,code')[0]) for n in keys.kids]
    reads = lambda raw: min(levels, key=lambda l: abs(l[0] - raw * 1800000 // 1024))[1]
    check(len(levels) == 3 and [reads(r) for r in (9, 166)] == [115, 114],
          'the volume keys: 9 is VOL+, 166 is VOL-')
    check(not any(reads(r) for r in range(500, 1024)),
          'no volume key from 500 up: a K36\'s line rests at 587 to 607, not at 1023')
    aliases = root.at('/aliases')
    check(aliases.text('mmc0') == label('sdmmc').path and aliases.text('mmc1') == label('sdio').path
          and 'mmc2' not in aliases.props, 'the boot card mmc0, the other slot mmc1')
    sdio = label('sdio')
    if b.get('wifi'):
        seq = ph.get((sdio.u32s('mmc-pwrseq') or [0])[0])
        chip = sdio.at('wifi@1')
        cell = ph.get((chip.u32s('nvmem-cells') or [0])[0]) if chip is not None else None
        check(sdio.on() and all(k in sdio.props for k in RK915_SLOT) and sdio.u32s('max-frequency') == [50000000],
              'no second slot: sdio on for the RK915, %s, at 50 MHz' % ', '.join(RK915_SLOT))
        check(seq is not None and seq.on() and seq.text('compatible') == 'mmc-pwrseq-simple'
              and gp(seq, 'reset-gpios') == RK915_ENABLE + (1,) and seq.u32s('post-power-on-delay-ms') == [200],
              'the RK915\'s enable on %s, the slot\'s mmc-pwrseq-simple, active low, 200 ms' % name(RK915_ENABLE))
        check(chip is not None and chip.text('compatible') == 'rockchip,rk915'
              and gp(chip, 'interrupts-extended') == b['wifi'] + (1,)
              and cell is not None and label('cpu_id') is cell,
              'wifi@1 is the RK915, its interrupt on %s, rising, its MAC from the OTP\'s cpu_id' % name(b['wifi']))
    else:
        check(sdio.on() == b.get('slot', True), 'the second slot %s' % ('on' if b.get('slot', True) else 'off'))
    # The SoC's reset out to the RK817's sleep pin, GPIO0_A4 in function 2,
    # which U-Boot's zypmicrst sets (u-boot/patches/0006): the state the
    # stock trees name pmic-reset, as the genuine R36S's
    rst = label('soc_slppin_rst').u32s('rockchip,pins')
    check(rst is not None and rst[:3] == [0, 4, 2], 'the RK817\'s reset line, gpio0 PA4 in function 2 (zypmicrst)')
    twice = {p: o for p, o in pins_held(root, ph).items() if len(o) > 1}
    check(not twice, 'no pin held by two parts%s' % ''.join(
        '; %s: %s' % (name(p), ', '.join(sorted(o))) for p, o in sorted(twice.items())))


# ---- the card, the boot script, the installer --------------------------------

def read(rel):
    with open(os.path.join(REPO, rel)) as f:
        return f.read()


def check_wiring():
    print('the card, the boot script and the installer')
    on_disk = sorted(f[6:-5] for f in os.listdir(OVERLAYS) if f.startswith('clone-') and f.endswith('.dtbo'))
    check(on_disk == sorted(BOARDS), 'the overlays here are the boards above: %s' % ' '.join(on_disk))
    img = read('plastron/buildroot/board/r36s/genimage.cfg')
    check(all('file overlays/clone-%s.dtbo ' % o in img for o in BOARDS) and 'file a/%s ' % BASE_DTB in img,
          'genimage.cfg puts the clone tree and every overlay on the card')
    post = read('plastron/buildroot/board/r36s/post-image.sh')
    check('overlays/clone-*.dtbo' in post and 'r36s-clone-check.py' in post,
          'post-image.sh copies the overlays and checks them on the built clone tree')
    pre = read('plastron/buildroot/board/r36s/boot-prelude.cmd')
    check(re.search(r'if test -n "\$\{zy_clone\}"; then\n\tsetenv zy_dtb %s\n\tsetenv zy_overlay overlays/clone-\$\{zy_clone\}\.dtbo\n'
                    % re.escape(BASE_DTB), pre) is not None,
          'boot-prelude.cmd: zy_clone=ID boots the clone tree with overlays/clone-ID.dtbo')
    check(pre.rfind('zy_clone') > pre.rfind('setenv zy_panel_default 4'),
          'boot-prelude.cmd: zy_clone comes after the panel\'s default, so it wins')
    y3506 = sorted(o for o, b in BOARDS.items() if b.get('tree') == 'y3506')
    picks = re.findall(r'^if test "\$\{zy_clone\}" = "([a-z0-9]+)"; then\n\tsetenv zy_dtb %s\nfi$' % re.escape(Y3506_DTB),
                       pre, re.M)
    check(sorted(picks) == y3506 and pre.find('setenv zy_dtb %s' % Y3506_DTB) > pre.find('setenv zy_dtb %s' % BASE_DTB),
          'boot-prelude.cmd: zy_clone= of a Y3506 board (%s) boots the Y3506 tree, after the clone block' % ' '.join(y3506))
    # Each board's card, run through the boot scripts (scripts/ubootsh.py,
    # the part of U-Boot's hush they use): its zy_clone= line loads the tree
    # the board goes on and its own overlay, and its sound follows the jack
    sys.path.insert(0, os.path.join(PLASTRON, 'scripts'))
    from ubootsh import Hush
    boot = pre + '\n' + read('plastron/buildroot/board/r36s/boot-slots.cmd')
    for oid, b in sorted(BOARDS.items()):
        tree = Y3506_DTB if b.get('tree') == 'y3506' else BASE_DTB
        card = {'/r36s-boot.txt': 'zy_clone=%s\n' % oid, '/a/Image': 'Image', '/a/' + BASE_DTB: 'clone tree',
                '/a/' + Y3506_DTB: 'Y3506 tree', '/overlays/panel-4.dtbo': 'panel 4',
                '/overlays/clone-%s.dtbo' % oid: 'overlay'}
        sh = Hush({'slot': 'a', 'devtype': 'mmc', 'devnum': '1', 'distro_bootpart': '1'}, card=card).run(boot)
        check(sh.loaded.get('${fdt_addr_r}') == '/a/' + tree
              and sh.loaded.get('${zy_ovl_addr}') == '/overlays/clone-%s.dtbo' % oid
              and ' zyaudio=JACK ' in sh.env.get('bootargs', ''),
              'a card with zy_clone=%s boots %s with overlays/clone-%s.dtbo, zyaudio=JACK' % (oid, tree, oid))
        # A Y3506's port follows its ID pin (package/usbrole): the RK817's
        # 5 V on it, a host's, stops its charge; every other board's port
        # stays a host for good
        pin = re.search(r'(^| )zyusbrole=pin( |$)', sh.env.get('bootargs', '')) is not None
        check(pin == (b.get('tree') == 'y3506'),
              'a card with zy_clone=%s: %s' % (oid, 'zyusbrole=pin, its port follows its ID pin' if pin
                                               else 'no zyusbrole=, its port a host for good'))
    check('file a/%s ' % Y3506_DTB in img, 'genimage.cfg puts the Y3506 tree on the card')
    for rel in ('plastron/buildroot/configs/r36s_defconfig', 'plastron/scripts/build-r36s-kernel.sh',
                'plastron/buildroot/external.mk'):
        check(Y3506_DTB[:-4] in read(rel), '%s builds the Y3506 tree' % rel.split('/')[-1])
    check(all('--y3506 ' in read(rel) and Y3506_DTB in read(rel) for rel in (
        'plastron/buildroot/board/r36s/post-image.sh', 'plastron/scripts/build-r36s-kernel.sh')),
        'post-image.sh and build-r36s-kernel.sh lay the Y3506 boards on the built Y3506 tree')
    rs = read('installer/src-tauri/src/r36s.rs')
    ids = re.findall(r'^\s*clone\("([a-z0-9]+)",', rs, re.M)
    check(sorted(ids) == sorted(BOARDS), 'the installer\'s Clone boards are the boards above: %s' % ' '.join(ids))
    for rel in ('plastron/buildroot/configs/r36s_defconfig', 'plastron/scripts/build-r36s-kernel.sh',
                'plastron/buildroot/external.mk'):
        check(BASE_DTB[:-4] in read(rel), '%s builds the clone tree' % rel.split('/')[-1])
    check('CONFIG_SND_SOC_SIMPLE_AMPLIFIER=y' in read('plastron/buildroot/board/r36s/linux-r36s.fragment'),
          'the kernel has simple-audio-amplifier, the clones\' speaker amplifier')
    # The light's two colours (LED Lights' Color) are the genuine R36S's, on
    # its LED, led-1, and those of a clone with a blue light of its own
    # (blue above): the clone tree names none, and the Y3506
    # tree, which is laid on the genuine one, deletes that LED
    dts = 'plastron/buildroot/board/r36s/dts/'
    clone = [dts + 'rk3326-gameconsole-eeclone.dts', dts + 'rk3326-gameconsole-r36s-clone-zyperos.dts'] + \
        ['plastron/buildroot/board/r36s/overlays/clone-%s.dts' % o for o, b in BOARDS.items()
         if not b.get('blue') and not b.get('red')]
    check(not any(c in code_of(read(r)) for r in clone for c in LIGHT_PROPS),
          'the clone tree, and the overlays of the boards whose lights are not known, name nothing for the light')
    # and an overlay of a board whose lights are known names them, before
    # any tree is built: high red, low blue where it has a blue one, dark
    for o, b in BOARDS.items():
        if not b.get('blue') and not b.get('red'):
            continue
        over = code_of(read('plastron/buildroot/board/r36s/overlays/clone-%s.dts' % o))
        light = block(over, '&red_status_led {') or ''
        check('led-high-color = "red";' in light and 'led-goes-dark;' in light
              and ('led-low-color = "blue";' in light) == ('blue_status_led:' in over) == bool(b.get('blue')),
              'clone-%s names its %s, and that the light goes dark' % (o, 'red and blue lights' if b.get('blue') else 'red light alone'))
    # The genuine R36S's light is one line, never dark: no tree or overlay of
    # its may say it is, or LED Lights would offer an Off that shows a colour
    own = [dts + 'rk3326-gameconsole-r36s-zyperos.dts'] + ['plastron/buildroot/board/r36s/overlays/' + f for f in
           sorted(os.listdir(OVERLAYS)) if f.endswith('.dts') and not f.startswith('clone-')]
    check(len(own) > 10 and not any('led-goes-dark' in code_of(read(r)) for r in own),
          'the genuine R36S\'s tree and its boards\' overlays never say the light goes dark: no Off there')
    # and the gauge has that blue light's name
    check('ONE_LIGHT_LOW=/sys/class/leds/blue:status/brightness' in read(
        'plastron/buildroot/board/r36s/rootfs-overlay/etc/default/gauge').splitlines(),
        'the gauge\'s board file names the blue light, blue:status')
    leds = block(code_of(read(dts + 'rk3326-gameconsole-r36s-y3506-zyperos.dts')), '&leds {')
    check(leds is not None and '/delete-node/ led-1;' in leds and 'led-high-color' not in leds
          and leds.count('led-low-color = "blue";') == leds.count('led-low-color') == leds.count('led-goes-dark;') == 1,
          'the Y3506 tree deletes the genuine light (led-1) and its colours with it, and names its own blue one, which goes dark')


# ---- the sound: what plays with nothing in the jack, and with headphones ----
#
# The codec's "Playback Mux" (upstream rk817_codec.c) powers one of its two
# outputs: HP, the headphone output, or SPK, the RK817's own class D (SPKO).
# A speaker on the class D (the EE clone's card without an amplifier, its
# "Internal Speakers" on SPKO) is silent at HP; a speaker on an amplifier fed
# from the headphone output (the card with one) is silent at SPK. jackswitch
# sets the mux (package/jackswitch): one output for good (zyaudio=HP or SPK
# on the kernel's line, else OUTPUT= in the image's etc/default/jackswitch),
# or it follows the jack (zyaudio=JACK): HP while the kernel's switch says
# headphones, else the speaker's output, HP where the card has an "Internal
# Speakers Switch" (its pin-switches), SPK otherwise. Each board's boot is
# read from the files: the kernel's line boot-prelude.cmd and boot-slots.cmd
# give a clone, the image's etc/default/jackswitch, the clone tree's jack,
# the card its overlay turns on.

def code_of(text, script=False):
    """A dts without its /* */ and // comments, or a script without its #
    ones"""
    if script:
        return re.sub(r'^\s*#.*\n', '', text, flags=re.M)
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'//.*$', '', text, flags=re.M)


def block(text, head):
    """The body of the first node or block that starts with `head` (which
    ends with its opening brace), to its closing brace"""
    i = text.find(head)
    if i < 0:
        return None
    i += len(head)
    depth, j = 1, i
    while depth:
        depth += {'{': 1, '}': -1}.get(text[j], 0)
        j += 1
    return text[i:j - 1]


def strings(body, prop):
    m = re.search(re.escape(prop) + r'\s*=\s*(.*?);', body or '', re.S)
    return re.findall(r'"([^"]*)"', m.group(1)) if m else []


def jack_active_low(card, clone, ee):
    """The card's jack in the built clone tree: the clone tree's line over
    the EE clone's, True if active low"""
    for body in (block(clone, '&{/%s} {' % card), block(clone, '\t%s {' % card), block(ee, '\t%s {' % card)):
        m = re.search(r'simple-audio-card,hp-det-gpios\s*=\s*<&gpio2 RK_PC6 GPIO_ACTIVE_(LOW|HIGH)>', body or '')
        if m:
            return m.group(1) == 'LOW'
    return None


def card_body(card, clone, ee):
    """A card's node: the EE clone's, or the clone tree's own"""
    return block(ee, '\t%s {' % card) or block(clone, '\t%s {' % card)


def speaker_on(card, clone, ee):
    """Where the card's speaker plays from, by its routing: SPK (the class
    D's SPKO, straight or through an amplifier) or HP (an amplifier whose
    inputs are HPOL and HPOR)"""
    route = strings(card_body(card, clone, ee), 'simple-audio-card,routing')
    feeds = {}
    for sink, source in zip(route[0::2], route[1::2]):
        feeds.setdefault(sink, set()).add(source)
    spk = feeds.get('Internal Speakers', set())
    if spk == {'SPKO'}:
        return 'SPK'
    amp_in = set().union(*(feeds.get(s.replace('OUT', 'IN'), set()) for s in spk)) if spk else set()
    if not spk or not all(s.startswith('Speaker Amp OUT') for s in spk):
        return None
    return {frozenset({'HPOL', 'HPOR'}): 'HP', frozenset({'SPKO'}): 'SPK'}.get(frozenset(amp_in))


def jackswitch_mux(mode, switch, headphones):
    """jackswitch's "Playback Mux": its one output for good, or the jack's"""
    if mode in ('HP', 'SPK'):
        return mode
    return 'HP' if headphones else ('HP' if switch else 'SPK')


def speaker_switch(b, headphones):
    """jackswitch's "Internal Speakers Switch": off only with headphones in,
    on a board whose jack is proven"""
    return not (headphones and b.get('jack_proof'))


def check_speaker_switch(oid, b, said):
    """A speaker on the headphone output: a proven jack turns it off with a
    plug and on without one; any other board never turns it off, whichever way
    its jack reads"""
    if b.get('jack_proof'):
        check(speaker_switch(b, said(JACK_LINE['empty'])) and not speaker_switch(b, said(JACK_LINE['plug'])),
              'clone-%s: its speaker on with nothing in the jack, off with headphones in' % oid)
    else:
        check(speaker_switch(b, True) and speaker_switch(b, False),
              'clone-%s: its speaker stays on whatever its jack reads' % oid)


def check_sound():
    print('the sound on each board, with nothing in the jack and with headphones')
    B = 'plastron/buildroot/board/r36s/'
    clone, ee = code_of(read(B + 'dts/rk3326-gameconsole-r36s-clone-zyperos.dts')), \
        code_of(read(B + 'dts/rk3326-gameconsole-eeclone.dts'))
    pre, slots = code_of(read(B + 'boot-prelude.cmd'), True), code_of(read(B + 'boot-slots.cmd'), True)
    js = read('plastron/buildroot/package/jackswitch/src/jackswitch.c')
    # jackswitch as the model above has it
    check('"JACK"' in js and re.search(r'if \(fixed && !strcmp\(fixed, "JACK"\)\)\s*fixed = NULL;', js)
          and 'snd_ctl_elem_id_set_name(id, "Internal Speakers Switch");' in js
          and '? "SPK" : "HP";' in js and 'headphones ? "HP" : speaker' in js
          and 'int off = headphones && proven;' in js and js.count('set_speaker(ctl, !off)') == 1
          and js.count('set_speaker(ctl,') == 1
          and '#define JACK_PROVEN "/proc/device-tree/zyperos,jack-proven"' in js
          and 'int proven = access(JACK_PROVEN, F_OK) == 0;' in js,
          'jackswitch: zyaudio=JACK follows the jack, the speaker on HP with an "Internal Speakers Switch" '
          '(off with headphones in, on a board whose jack is proven), else SPK')
    # The kernel's line on a clone's boot: zy_audio as boot-prelude.cmd
    # leaves it with no zy_audio= in r36s-boot.txt, which boot-slots.cmd
    # passes as zyaudio=
    body = re.search(r'^if test -n "\$\{zy_clone\}"; then\n(.*?)^fi$', pre, re.S | re.M)
    body = body.group(1) if body else ''
    m = re.search(r'if test -z "\$\{zy_audio\}"; then\s*setenv zy_audio (\S+)\s*fi', body)
    passed = 'zyaudio=${zy_audio}' in slots
    mode = m.group(1) if m and passed else None
    check(pre.count('setenv zy_audio') == (1 if m else 0),
          'boot-prelude.cmd sets zy_audio only for a clone, the genuine R36S keeps its file\'s output')
    out = re.search(r'^OUTPUT=(\S+)$', read(B + 'rootfs-overlay/etc/default/jackswitch'), re.M)
    mode = mode or (out.group(1) if out else None)
    print('  a clone boots with %s' % ('zyaudio=%s' % m.group(1) if m and passed else
                                      'no zyaudio=, so jackswitch reads OUTPUT=%s' % (out and out.group(1))))
    # The Y3506 boards: the R36S's card (rk3326-gameconsole-r3xs.dtsi), its
    # speaker on SPKO, no "Internal Speakers Switch"; or the Y3506 tree's
    # amplified card, its amplifier fed from HPOL and HPOR, with one
    r3xs = code_of(read(B + 'dts/rk3326-gameconsole-r3xs.dtsi'))
    y3506 = code_of(read(B + 'dts/rk3326-gameconsole-r36s-y3506-zyperos.dts'))
    bodies = {'rk817-sound': block(r3xs, '\trk817-sound {'),
              'rk817-sound-classd-amp': block(y3506, '\trk817-sound-classd-amp {'),
              'rk817-sound-amplified': block(y3506, '\trk817-sound-amplified {')}
    for oid, b in sorted(BOARDS.items()):
        if b.get('tree') != 'y3506':
            continue
        body = bodies[b['card']]
        route = list(zip(*[iter(strings(body, 'simple-audio-card,routing'))] * 2))
        if ('Speaker', 'SPKO') in route or (('Speaker Amp INL', 'SPKO') in route and ('Speaker Amp INR', 'SPKO') in route):
            need = 'SPK'
        elif ('Speaker Amp INL', 'HPOL') in route and ('Speaker Amp INR', 'HPOR') in route:
            need = 'HP'
        else:
            need = None
        switch = 'Internal Speakers' in strings(body, 'simple-audio-card,pin-switches')
        if not check(need is not None, 'clone-%s: %s, its speaker on %s' % (oid, b['card'], need)):
            continue
        # The overlay's jack: active low or high, so the switch says
        # headphones at the level a plug gives
        said = lambda level: (level == 0) if b['jack_low'] else (level == 1)
        empty = jackswitch_mux(mode, switch, said(JACK_LINE['empty']))
        check(empty == need, 'clone-%s, nothing in the jack: Playback Mux %s, %s' % (
            oid, empty, 'the speaker plays' if empty == need else 'the speaker on %s stays silent' % need))
        plug = jackswitch_mux(mode, switch, said(JACK_LINE['plug']))
        check(plug == 'HP', 'clone-%s, headphones in: Playback Mux %s, %s' % (
            oid, plug, 'the headphones play' if plug == 'HP' else 'the headphones stay silent'))
        if switch:
            check_speaker_switch(oid, b, said)
    for oid, b in sorted(BOARDS.items()):
        if b.get('tree') == 'y3506':
            continue
        card = b['card']
        need = speaker_on(card, clone, ee)
        low = jack_active_low(card, clone, ee)
        switch = 'Internal Speakers' in strings(card_body(card, clone, ee), 'simple-audio-card,pin-switches')
        if not check(need is not None and low is not None,
                     'clone-%s: %s, its speaker on %s, its jack active %s' % (
                         oid, card, need, 'low' if low else 'high')):
            continue
        said = lambda level: (level == 0) if low else (level == 1)
        empty = jackswitch_mux(mode, switch, said(JACK_LINE['empty']))
        check(empty == need, 'clone-%s, nothing in the jack: the switch says %s, Playback Mux %s, %s' % (
            oid, 'headphones' if said(JACK_LINE['empty']) else 'none', empty,
            'the speaker plays' if empty == need else 'the speaker on %s stays silent' % need))
        plug = jackswitch_mux(mode, switch, said(JACK_LINE['plug']))
        check(plug == 'HP', 'clone-%s, headphones in: Playback Mux %s, %s' % (
            oid, plug, 'the headphones play' if plug == 'HP' else 'the headphones stay silent'))
        if switch:
            check_speaker_switch(oid, b, said)


def check_stock(stock, vendor=False, sticks=None):
    print('the overlays made again from the stock trees in %s' % stock)
    file = VENDOR_FILE if vendor else 'rk3326-r36s-linux.dtb'
    with tempfile.TemporaryDirectory() as t:
        for oid, b in sorted(BOARDS.items()):
            if b.get('vendor', False) != vendor or b.get('tree') == 'y3506':
                continue
            extra = ['--sticks', os.path.join(sticks, b['sticks_tree'])] if vendor else []
            own = b.get('file', file)
            src = os.path.join(stock, b['stock'], own)
            if not check(os.path.isfile(src), '%s is there' % os.path.relpath(src, stock)):
                continue
            out = os.path.join(t, 'clone-%s.dtbo' % oid)
            r = subprocess.run([sys.executable, '-I', PANEL_PY, '--clone', src, out, b.get('name', '')] + extra,
                               capture_output=True, text=True)
            mine = os.path.join(OVERLAYS, 'clone-%s.dts' % oid)
            made = out[:-5] + '.dts'
            same = r.returncode == 0 and open(made).read() == open(mine).read()
            check(same, 'clone-%s.dts: the same as r36s-panel.py --clone makes%s' % (
                oid, (': ' + r.stderr.strip()) if r.returncode else ''))
            # All but the line that names the stock tree
            body = lambda t: [l for l in t.splitlines() if not l.endswith(own + ')')]
            for other in b.get('also', []):
                src = os.path.join(stock, other, own)
                out = os.path.join(t, 'also.dtbo')
                r = subprocess.run([sys.executable, '-I', PANEL_PY, '--clone', src, out, b['name']] + extra,
                                   capture_output=True, text=True)
                check(r.returncode == 0 and body(open(out[:-5] + '.dts').read()) == body(open(mine).read()),
                      'clone-%s serves %s too' % (oid, other))


def check_y3506_stock(stock):
    print('the Y3506 boards\' overlays made again from the stock trees in %s' % stock)
    with tempfile.TemporaryDirectory() as t:
        for oid, b in sorted(BOARDS.items()):
            if b.get('tree') != 'y3506':
                continue
            src = os.path.join(stock, b['stock'], b.get('file', 'rk3326-r36s-linux.dtb'))
            if not check(os.path.isfile(src), '%s is there' % os.path.relpath(src, stock)):
                continue
            out = os.path.join(t, 'clone-%s.dtbo' % oid)
            r = subprocess.run([sys.executable, '-I', PANEL_PY, '--y3506', src, out, b.get('name', '')],
                               capture_output=True, text=True)
            same = r.returncode == 0 and open(out[:-5] + '.dts').read() == open(os.path.join(OVERLAYS, 'clone-%s.dts' % oid)).read()
            check(same, 'clone-%s.dts: the same as r36s-panel.py --y3506 makes%s' % (
                oid, (': ' + r.stderr.strip()) if r.returncode else ''))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--base')
    ap.add_argument('--fdtoverlay', default='fdtoverlay')
    ap.add_argument('--dtc', default='dtc')
    ap.add_argument('--stock')
    ap.add_argument('--vendor')
    ap.add_argument('--sticks')
    ap.add_argument('--y3506')
    ap.add_argument('--y3506-stock')
    a = ap.parse_args()
    if bool(a.vendor) != bool(a.sticks):
        ap.error('--vendor and --sticks go together')
    if bool(a.base) != bool(a.y3506):
        ap.error('--base and --y3506 go together: each board is laid on the tree it goes on')
    global DTC
    DTC = a.dtc
    for oid, b in sorted(BOARDS.items()):
        check_overlay(oid, b)
    if a.base:
        for oid, b in sorted(BOARDS.items()):
            if b.get('tree') == 'y3506':
                check_y3506_applied(oid, b, a.y3506, a.fdtoverlay)
            else:
                check_applied(oid, b, a.base, a.fdtoverlay)
    else:
        check_wiring()
        check_sound()
    if a.stock:
        check_stock(a.stock)
    if a.vendor:
        check_stock(a.vendor, True, a.sticks)
    if a.y3506_stock:
        check_y3506_stock(a.y3506_stock)
    if failed:
        print('r36s-clone-check: %d failed' % len(failed))
        sys.exit(1)
    print('r36s-clone-check: all held')


if __name__ == '__main__':
    main()
