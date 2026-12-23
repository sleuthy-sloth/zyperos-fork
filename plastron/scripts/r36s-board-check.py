#!/usr/bin/env python3
"""The genuine R36S boards' own overlays (make check-r36s-boards).

Some boards the R36S's card starts on its genuine tree
(board/r36s/dts/rk3326-gameconsole-r36s-zyperos.dts) have a part of their own
that tree leaves out. Each such board has an overlay,
board/r36s/overlays/board-ID.dtbo, that r36s-boot.txt's zy_board=ID picks,
and U-Boot lays it on the tree after the panel's overlay (boot-slots.cmd).
The genuine tree itself stays as it is for every other board.

  r36xx  the R36XX: its own Wi-Fi chip, an RTL8188ETV on the OTG
         controller's USB lines, powered by the RK817's LDO9 at 3.3 V, on
         for good (vcc_wifi), as the R36XX's own tree has it
         (lcdyk0517/arkos4clone at 984506ce201e1433aafacba87409a9969fab1943,
         boot/dArkOS/consoles/r36xx/rk3326-r36xx-linux.dtb, MIT, read as
         data). The genuine tree has LDO9 as an empty node, which the kernel
         turns off 30 s after the start.

  v30    board R36S-V30 2025-11-18 2603: the same rail for its Wi-Fi chip,
         as its own tree has it (dArkOSen-R36S), with no model. The card's
         zy_board_id=v30 lays it (zy_own_board), not a zy_board= line.

  r46h   the R46H on board HL-R46H-V20 2025-09-09: its vibration motor, on
         GPIO2_C5, active high (its stock tree's gpio-motor), as the
         joypad's force feedback (rumble-gpios, plastron's kernel patch
         9-px2-joypad-gpio-rumble.patch), its Wi-Fi chip's power, the RK817's
         LDO9 at 3.3 V, on for good (vcc_cam, its stock U-Boot tree's), and
         its name.

  r46hv22  the R46H on board HL-R46H-V22 2026-03-12: its motor on GPIO0_A0
         (its stock joypad's rumble line), its battery's capacity and curve
         as its stock tree has them (3140 mAh, board R36S-V12 Panel 0's), and
         its name.

  r45hv22  the R36H Pro Max on HL-R45H-V22: LDO9 powers its USB Wi-Fi,
           with the test card's backlight PWM, rumble GPIO and OPP settings.

  rgb20s the Powkiddy RGB20S: GPIO0_B7 is its rumble motor's line, driven by
         PWM0, not the OTG port's 5 V switch (vcc_host) it is on the genuine
         R36S, and the board powers its OTG port itself. vcc_host off, the
         OTG controller's 5 V a fixed one with no switch (vbus_otg), PWM0 on
         and the joypad's rumble on it, as the RGB20S's own tree
         (christianhaitian/linux, branch rg351, rk3326-rg351mp-linux.dts,
         (GPL-2.0+ OR MIT)) and ROCKNIX's (rk3326-powkiddy-rgb20s.dts at its
         20260901 tag, (GPL-2.0+ OR MIT)) have them, read as data.

  motor  a genuine R36S whose owner added a rumble motor on GPIO0_B7, the
         RGB20S's line on the same board design: the RGB20S's parts, and the
         model left as the R36S's (None below: the genuine tree's own).

And the light's colour with its line low, which differs by board and which
nothing on the board tells (one GPIO, gpio2 PB5: red high, green or blue
low). The genuine tree's light (red_green_led) names both it may have,
led-low-color "green", "blue"; overlays/light-ID.dtbo names one, which
r36s-boot.txt's zy_light=ID picks, laid after the board's overlay:

  green  my R36S-V21, seen green.
  blue   R36S-V22 2534 and R36S-V30 2603, whose makers' trees say so
         (led-high-color "red", led-low-color "blue" on their gpio_leds).

  r36s-board-check.py
      Each overlay: its .dtbo is dtc's build of its .dts; it holds the
      board's lines below and nothing else; the card, the boot scripts,
      r36s-boot.txt and usbrole know it.
  r36s-board-check.py --base R36S.dtb [--fdtoverlay PATH] [--dtc PATH]
      And each overlay laid on the built genuine tree after each panel's
      overlay, with fdtoverlay (libfdt's fdt_overlay_apply, as U-Boot's fdt
      apply): the tree that comes out has the board's lines, differs from
      the tree with the panel alone by those lines only, and the genuine
      tree alone has none of them. post-image.sh and make r36s-kernel run
      this on the trees they built.
  r36s-board-check.py --tree DTB --board ID
      Whether one whole device tree has the board's lines: it fails on the
      genuine tree and passes on the tree with the board's overlay.
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
# The clone check's device tree reader and its ok/FAIL lines, shared
_spec = importlib.util.spec_from_file_location('r36s_clone_check', os.path.join(HERE, 'r36s-clone-check.py'))
cc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(cc)
check, load, nodes, Overlay, pins_held = cc.check, cc.load, cc.nodes, cc.Overlay, cc.pins_held

PLASTRON = os.path.join(HERE, '..')
# The repository round plastron/, for read(): main() sets it for the
# repository's own check alone. An image build has plastron/ and nothing round
# it (/src), so what runs there too goes by PLASTRON
REPO = None
BOARD = os.path.join(PLASTRON, 'buildroot', 'board', 'r36s')
OVERLAYS = os.path.join(BOARD, 'overlays')
DTC = 'dtc'

# The RK817's LDO9 in the genuine tree: &i2c0 (px30.dtsi's i2c@ff180000),
# rk817: pmic@20, regulators, LDO_REG9 (rk3326-gameconsole-r3xs.dtsi)
LDO9 = '/i2c@ff180000/pmic@20/regulators/LDO_REG9'
BACKLIGHT = 'backlight'

# The joypad and the battery in the genuine tree (rk3326-gameconsole-r36s.dts,
# rk3326-gameconsole-r3xs.dtsi), by their labels
JOYPAD, BATTERY = 'joypad', 'battery'

# Each board: its model, and what its overlay does. A rail: the RK817 rail
# it needs on for good, the node, its name and its voltage, as the board's
# own tree has them. A motor: GPIO0_B7 is the rumble motor's (PWM0's), not
# vcc_host's, and the OTG controller's 5 V is a fixed one with no switch,
# its node, name and voltage. Lines: what its own tree has that the genuine
# tree leaves out, a motor's line for the joypad (rumble: bank, pin, flags)
# and its battery's capacity and curve (battery).
BOARDS = {
    'r36xx': dict(kind='rail', model='GameConsole R36XX', rail=LDO9, name='vcc_wifi', uv=3300000),
    'v30': dict(kind='rail', model=None, own=True, rail=LDO9, name='vcc_wifi', uv=3300000),
    'r45hv22': dict(kind='lines', model='HL-R45H-V22', rail=LDO9, name='vcc_cam', uv=3300000,
                    rail_boot_on=True, rumble=(2, 21, 0), backlight_pwm=(0, 40000, 0),
                    disabled_opp='/opp-table-0/opp-1416000000', fn=True),
    'rgb20s': dict(kind='motor', model='Powkiddy RGB20S', vbus='/regulator-vbus-otg', name='vbus_otg', uv=5000000),
    'motor': dict(kind='motor', model=None, vbus='/regulator-vbus-otg', name='vbus_otg', uv=5000000),
    'r46h': dict(kind='lines', model='HL-R46H-V20 2025-09-09', rail=LDO9, name='vcc_cam', uv=3300000,
                 rumble=(2, 21, 0)),
    'r46hv22': dict(kind='lines', model='HL-R46H-V22 2026-03-12', rumble=(0, 0, 0), battery=dict(uah=3140000, ocv=[
        (4177000, 100), (4105000, 95), (4036000, 90), (3990000, 85), (3955000, 80), (3928000, 75),
        (3886000, 70), (3842000, 65), (3812000, 60), (3790000, 55), (3760000, 50), (3726000, 45),
        (3697000, 40), (3666000, 35), (3633000, 30), (3604000, 25), (3574000, 20), (3537000, 15),
        (3494000, 10), (3442000, 5), (3400000, 0)])),
}

# The backlight's PWM period in ns, by panel, as each one's stock tree has it.
# The genuine tree's own is 25000 (ROCKNIX's), which left Panel 4 black at the
# lowest brightness levels
PANEL_PERIOD = {'0': 40000, '1': 40000, '2': 62745, '3': 62745, '4': 62745, '4v22': 62745,
                'plus': 40000, 'rgb20s': 62745, 'r46h': 40000, 'r46hv22': 40000}
# A panel whose period its board's own overlay gives (board-NAME's backlight_pwm)
BOARD_PERIOD = {'r45hv22'}

# The panel that needs the DSI clock lane in LP-11 while its init sequence goes
# out (r36s-panel.py's VENDOR_LINK), by hand: the property the kernel patch
# reads, the stock flags and the mode it lit with
LP_CLOCK = 'zyperos,init-lp-clock'
LP_PANELS = {'r46h': ['G size=81,61 delays=20,150,20,120,20 format=rgb888 lanes=4 flags=0xa03',
                      'M clock=52272 horizontal=1024,24,8,33 vertical=768,16,8,8 default=1']}
LP_PATCH = os.path.join(PLASTRON, 'buildroot', 'board', 'px2', 'patches', 'linux',
                        '9-dw-mipi-dsi-panel-init-lp-clock.patch')

# The battery's properties a board's overlay gives it
BATTERY_PROPS = ['charge-full-design-microamp-hours', 'ocv-capacity-table-0']

# The motor boards' joypad: PWM0, period 200000000 ns, normal polarity, and
# its rumble strength left as the board's tree has it (0, 0)
JOYPAD_PWM = [0, 200000000, 0]
JOYPAD_PROPS = ['pwm-names', 'pwms', 'rumble-boost-strong', 'rumble-boost-weak']
# The motor boards' overlay names these nodes of the genuine tree by label
MOTOR_LABELS = ['joypad', 'pwm0', 'usb20_otg', 'vcc_host']
# GPIO0_B7: bank 0, pin 15
B7 = (0, 15)
FN_MARKER = 'zyperos,joypad-fn'
FN_PIN = 'r45hv22_fn_pin'
FN_GROUP = 'r45hv22-buttons'
FN_GPIO = (0, 13, 1)
BTN_MODE = 0x13c


def targets(b):
    """The nodes a rail or lines board's overlay changes, as its fragments name them"""
    return (['/'] if b['model'] else []) + ([b['rail']] if 'rail' in b else []) + ([JOYPAD] if 'rumble' in b else []) + \
        ([BATTERY] if 'battery' in b else []) + ([BACKLIGHT] if 'backlight_pwm' in b else []) + \
        ([b['disabled_opp']] if 'disabled_opp' in b else []) + \
        (['/chosen', 'pinctrl'] if b.get('fn') else [])


def battery_ok(node, b):
    """The battery's capacity and curve, as the board's tree has them"""
    want = b['battery']
    return (node is not None and node.u32s('charge-full-design-microamp-hours') == [want['uah']]
            and node.u32s('ocv-capacity-table-0') == [x for pair in want['ocv'] for x in pair])


def rail_on(node, b):
    """The rail as the board needs it: named, at its voltage, always on"""
    return (node is not None and node.text('regulator-name') == b['name']
            and node.u32s('regulator-min-microvolt') == [b['uv']]
            and node.u32s('regulator-max-microvolt') == [b['uv']]
            and 'regulator-always-on' in node.props
            and (not b.get('rail_boot_on') or 'regulator-boot-on' in node.props))


def built(path):
    """An overlay's .dtbo is dtc's build of its .dts, and fits the room U-Boot makes for it"""
    with tempfile.TemporaryDirectory() as t:
        out = os.path.join(t, 'o.dtbo')
        try:
            r = subprocess.run([DTC, '-q', '-@', '-I', 'dts', '-O', 'dtb', '-o', out, path[:-5] + '.dts'])
        except FileNotFoundError:
            sys.exit('r36s-board-check: no %s (dtc: brew install dtc, apt install device-tree-compiler)' % DTC)
        same = r.returncode == 0 and nodes(load(out)) == nodes(load(path))
    check(same, 'its .dtbo is dtc\'s build of its .dts')
    with open(os.path.join(BOARD, 'boot-slots.cmd')) as f:
        room = int(re.search(r'fdt resize (\d+)', f.read()).group(1))
    check(os.path.getsize(path) < room, 'its %d bytes fit the %d bytes of room U-Boot makes (fdt resize)' % (
        os.path.getsize(path), room))


def check_panels():
    """Each panel's overlay runs the backlight at its stock tree's period"""
    print('the panels\' backlight')
    have = {f[len('panel-'):-len('.dtbo')] for f in os.listdir(OVERLAYS) if f.startswith('panel-') and f.endswith('.dtbo')}
    check(all('backlight_pwm' in BOARDS[name] for name in BOARD_PERIOD), 'board-%s gives its panel\'s' % ' '.join(sorted(BOARD_PERIOD)))
    have -= BOARD_PERIOD
    check(have == set(PANEL_PERIOD), 'every panel has its stock period here (%s)' % ' '.join(sorted(have)))
    for name in sorted(have & set(PANEL_PERIOD)):
        path = os.path.join(OVERLAYS, 'panel-%s.dtbo' % name)
        with open(path[:-5] + '.dts') as f:
            m = re.findall(r'^&backlight \{\n\tpwms = <&pwm1 0 (\d+) 0>;\n\};', f.read(), re.M)
        check(m == [str(PANEL_PERIOD[name])], 'panel-%s: %d ns' % (name, PANEL_PERIOD[name]))
        built(path)
        panel = Overlay(path).by.get('internal_display')
        lp = panel is not None and LP_CLOCK in panel.props
        check(lp == (name in LP_PANELS), 'panel-%s: the clock lane %s' % (
            name, 'in LP-11 for its init sequence' if name in LP_PANELS else 'as every other panel\'s'))
        if name in LP_PANELS:
            check((panel.texts('panel_description') or [])[:2] == LP_PANELS[name], 'panel-%s: its flags and mode' % name)
    with open(LP_PATCH) as f:
        check('"%s"' % LP_CLOCK in f.read(), 'the kernel patch reads %s' % LP_CLOCK)


def check_overlay(bid, b):
    path = os.path.join(OVERLAYS, 'board-%s.dtbo' % bid)
    print('board-%s' % bid)
    if not check(os.path.isfile(path) and os.path.isfile(path[:-5] + '.dts'), 'board-%s.dts and .dtbo are there' % bid):
        return
    built(path)
    o = Overlay(path)
    if b['kind'] == 'motor':
        return check_motor_overlay(o, b)
    check(sorted(o.by) == sorted(targets(b)),
          'it changes %s%s, nothing else: %s' % ('the model and ' if b['model'] else '', ' '.join(
              t for t in targets(b) if t != '/'), ' '.join(sorted(map(str, o.by)))))
    if b['model']:
        model = o.by.get('/') and o.by['/'].text('model')
        check(model == b['model'] and sorted(o.by['/'].props) == ['model'], 'model "%s"' % model)
    if 'rail' in b:
        rail = o.by.get(b['rail'])
        check(rail_on(rail, b), '%s: %s at %.1f V, always on' % (b['rail'], b['name'], b['uv'] / 1e6))
        if b.get('rail_boot_on'):
            check(rail is not None and set(rail.props) == {'regulator-name', 'regulator-min-microvolt',
                  'regulator-max-microvolt', 'regulator-always-on', 'regulator-boot-on'} and not rail.kids,
                  'the overlay sets the Wi-Fi rail at boot without changing its suspend state')
        else:
            mem = rail.at('regulator-state-mem') if rail is not None else None
            check(mem is not None and 'regulator-off-in-suspend' in mem.props,
                  'off in suspend, as the board\'s tree has it')
    if 'rumble' in b:
        pad = o.by.get(JOYPAD)
        props = {'rumble-gpios', 'pinctrl-0'} if b.get('fn') else {'rumble-gpios'}
        check(pad is not None and set(pad.props) == props and o.gpio(JOYPAD, 'rumble-gpios') == b['rumble'],
              'the joypad: its motor on %s, active high (rumble-gpios)' % cc.name(b['rumble']))
    if b.get('fn'):
        check_fn_overlay(o, pad)
    if 'battery' in b:
        bat = o.by.get(BATTERY)
        check(bat is not None and sorted(bat.props) == BATTERY_PROPS and battery_ok(bat, b),
              'the battery: %d mAh and its curve, nothing else' % (b['battery']['uah'] // 1000))
    if 'backlight_pwm' in b:
        bl = o.by.get(BACKLIGHT)
        check(bl is not None and set(bl.props) == {'pwms'} and bl.u32s('pwms')[1:] == list(b['backlight_pwm'])
              and o.refs.get((bl.path, 'pwms')) == {0: 'pwm1'}, 'the backlight uses PWM1 with a 40 us period')
    if 'disabled_opp' in b:
        opp = o.by.get(b['disabled_opp'])
        check(opp is not None and set(opp.props) == {'status'} and opp.text('status') == 'disabled',
              'the 1.416 GHz OPP is disabled')


def check_fn_overlay(o, pad):
    marker = o.by.get('/chosen')
    check(marker is not None and marker.props == {FN_MARKER: b''} and not marker.kids,
          'chosen declares only the physical Fn marker')
    pinctrl = o.by.get('pinctrl')
    group = pinctrl.at(FN_GROUP) if pinctrl is not None else None
    pin = group.at('fn-pin') if group is not None else None
    cells = pin.u32s('rockchip,pins') if pin is not None else None
    check(pin is not None and not pinctrl.props and not group.props and pinctrl.kids == [group]
          and group.kids == [pin] and not pin.kids and set(pin.props) == {'rockchip,pins', 'phandle'}
          and cells is not None and len(cells) == 4 and cells[:3] == [*FN_GPIO[:2], 0]
          and o.refs.get((pin.path, 'rockchip,pins')) == {12: 'pcfg_pull_up'},
          'Fn configures GPIO0_B5 as GPIO with a pull-up')
    sw = pad.at('sw13') if pad is not None else None
    check(sw is not None and pad.kids == [sw] and not sw.kids and set(sw.props) == {'gpios', 'linux,code'}
          and o.gpio_at(sw, 'gpios') == FN_GPIO and sw.u32s('linux,code') == [BTN_MODE],
          'sw13 is GPIO0_B5 active low and reports BTN_MODE')
    pins = pad.u32s('pinctrl-0') if pad is not None else None
    check(pin is not None and pins is not None and len(pins) == 2 and pins[1:] == pin.u32s('phandle')
          and o.refs.get((pad.path, 'pinctrl-0')) == {0: 'btn_pins'}
          and o.root.at('/__symbols__').text(FN_PIN) == pin.path,
          'the joypad keeps btn_pins and adds the Fn pin')


def check_r45hv22_panel():
    path = os.path.join(OVERLAYS, 'panel-r45hv22.dtbo')
    print('panel-r45hv22')
    if not check(os.path.isfile(path) and os.path.isfile(path[:-5] + '.dts'), 'its DTS and DTBO are there'):
        return
    built(path)
    o = Overlay(path)
    panel = o.by.get('internal_display')
    description = (panel.texts('panel_description') or []) if panel is not None else []
    check(set(o.by) == {'internal_display'} and panel.text('compatible') == 'rocknix,generic-dsi'
          and panel.props.get('zyperos,init-lp-clock') == b''
          and 'archr,init-in-video-mode' not in panel.props and len(description) >= 2
          and 'lanes=4 flags=0xa03' in description[0]
          and description[1] == 'M clock=52272 horizontal=1024,24,8,33 vertical=768,16,8,8 default=1',
          'the 1024x768 panel opts into low-power clock initialization with its four-lane timings')


def check_r46h_panel_clock():
    for name, expected in (('r46h', b''), ('r46hv22', None), ('0', None)):
        path = os.path.join(OVERLAYS, 'panel-%s.dtbo' % name)
        print('panel-%s clock' % name)
        if name == 'r46h':
            built(path)
        panel = Overlay(path).by.get('internal_display')
        check(panel is not None and panel.props.get('zyperos,init-lp-clock') == expected,
              'only the 1024x768 R46H panel opts into low-power clock initialization')


# The light's colours with its line low (zy_light=, light-ID.dtbo), on the
# genuine tree's light, which names both
LIGHTS = ('green', 'blue')
LIGHT = 'red_green_led'


def check_light_overlay(lid):
    path = os.path.join(OVERLAYS, 'light-%s.dtbo' % lid)
    print('light-%s' % lid)
    if not check(os.path.isfile(path) and os.path.isfile(path[:-5] + '.dts'), 'light-%s.dts and .dtbo are there' % lid):
        return
    built(path)
    o = Overlay(path)
    node = o.by.get(LIGHT)
    check(sorted(o.by) == [LIGHT] and node is not None and node.props == {'led-low-color': (lid + '\0').encode()}
          and not node.kids, 'it names the light\'s colour with its line low, "%s", on %s, and nothing else' % (lid, LIGHT))


def light_low(root):
    """The colours the light names with its line low, as a list"""
    led = labelled(root, LIGHT)
    raw = led.props.get('led-low-color') if led is not None else None
    return raw.decode().rstrip('\0').split('\0') if raw else None


def check_light_applied(base, tool):
    """Each light's overlay on the built genuine tree, after each panel's,
    and after panel 4's and each board's"""
    panels = sorted(f for f in os.listdir(OVERLAYS) if f.startswith('panel-') and f.endswith('.dtbo'))
    print('the light\'s colours on %s' % os.path.basename(base))
    genuine = load(base)
    led = labelled(genuine, LIGHT)
    check(led is not None and led.text('led-high-color') == 'red' and light_low(genuine) == list(LIGHTS),
          'the genuine tree alone: red high, "green" or "blue" low')
    stacks = [[p] for p in panels] + [['panel-4.dtbo', 'board-%s.dtbo' % bid] for bid in sorted(BOARDS)]
    with tempfile.TemporaryDirectory() as t:
        for lid in LIGHTS:
            light = os.path.join(OVERLAYS, 'light-%s.dtbo' % lid)
            for stack in stacks:
                alone, both = os.path.join(t, 'alone.dtb'), os.path.join(t, 'both.dtb')
                over = [os.path.join(OVERLAYS, o) for o in stack]
                r1 = subprocess.run([tool, '-i', base, '-o', alone] + over, capture_output=True, text=True)
                r2 = subprocess.run([tool, '-i', base, '-o', both] + over + [light], capture_output=True, text=True)
                what = ' then '.join(stack + ['light-%s' % lid])
                if not check(r1.returncode == 0 and r2.returncode == 0, '%s: fdtoverlay lays them%s' % (
                        what, (': ' + (r1.stderr + r2.stderr).strip()) if r1.returncode or r2.returncode else '')):
                    continue
                a, z = load(alone), load(both)
                path = labelled(z, LIGHT).path if labelled(z, LIGHT) is not None else None
                rest = lambda root: [(q, [kv for kv in props if (q, kv[0]) != (path, 'led-low-color')])
                                     for q, props in nodes(root)]
                check(light_low(a) == list(LIGHTS) and light_low(z) == [lid] and rest(a) == rest(z),
                      '%s: the light "%s" low, nothing else changed' % (what, lid))


def vbus_fixed(node, b):
    """The OTG controller's 5 V as a motor board has it: a fixed regulator,
    named, at its voltage, with no switch (no GPIO)"""
    return (node is not None and node.text('compatible') == 'regulator-fixed'
            and node.text('regulator-name') == b['name']
            and node.u32s('regulator-min-microvolt') == [b['uv']]
            and node.u32s('regulator-max-microvolt') == [b['uv']]
            and not any(k in node.props for k in ('gpio', 'gpios', 'enable-active-high')))


def check_motor_overlay(o, b):
    check(sorted(o.by) == sorted(['/'] + MOTOR_LABELS),
          'it changes %sthe OTG port\'s 5 V, vcc_host, PWM0 and the joypad, nothing else: %s'
          % ('the model, ' if b['model'] else '', ' '.join(sorted(map(str, o.by)))))
    top = o.by.get('/')
    model = top.text('model') if top is not None else None
    if b['model']:
        check(top is not None and model == b['model'] and sorted(top.props) == ['model'], 'model "%s"' % model)
    else:
        check(top is not None and not top.props, 'no model: the tree\'s own stays')
    name = b['vbus'].lstrip('/')
    vbus = top.at(name) if top is not None else None
    check(top is not None and [k.name for k in top.kids] == [name] and vbus_fixed(vbus, b)
          and sorted(vbus.props) == sorted(['compatible', 'regulator-name', 'regulator-min-microvolt',
                                            'regulator-max-microvolt', 'phandle']),
          '%s: %s, a fixed %.0f V with no switch, and nothing else added' % (b['vbus'], b['name'], b['uv'] / 1e6))
    host, pwm, otg, joy = (o.by.get(k) for k in ('vcc_host', 'pwm0', 'usb20_otg', 'joypad'))
    check(host is not None and host.props == {'status': b'disabled\0'} and not host.kids,
          'vcc_host: disabled, and nothing else of it')
    check(pwm is not None and pwm.props == {'status': b'okay\0'} and not pwm.kids, 'PWM0: okay, and nothing else of it')
    ph = vbus.u32s('phandle') if vbus is not None else None
    check(otg is not None and sorted(otg.props) == ['vbus-supply'] and ph and otg.u32s('vbus-supply') == ph,
          'the OTG controller: vbus-supply %s, and nothing else of it' % b['name'])
    pw = joy.u32s('pwms') if joy is not None else None
    refs = o.refs.get((joy.path, 'pwms'), {}) if joy is not None else {}
    check(joy is not None and sorted(joy.props) == JOYPAD_PROPS and pw is not None and pw[1:] == JOYPAD_PWM
          and refs == {0: 'pwm0'} and joy.text('pwm-names') == 'enable'
          and joy.u32s('rumble-boost-weak') == [0] and joy.u32s('rumble-boost-strong') == [0],
          'the joypad: pwms <&pwm0 0 200000000 0>, pwm-names "enable", rumble-boost-weak and -strong 0')


def check_source():
    """The node the overlays name is the genuine tree's own, left empty there"""
    print('the genuine tree')
    with open(os.path.join(BOARD, 'dts', 'rk3326-gameconsole-r3xs.dtsi')) as f:
        src = f.read()
    m = re.search(r'^&i2c0 \{.*?^\trk817: pmic@20 \{.*?^\t\tregulators \{(.*?)^\t\t\};', src, re.M | re.S)
    ldo9 = m and re.search(r'^\t\t\tLDO_REG9 \{(.*?)^\t\t\t\};', m.group(1), re.M | re.S)
    check(ldo9 is not None, 'rk3326-gameconsole-r3xs.dtsi has &i2c0, pmic@20, regulators, LDO_REG9 (%s)' % LDO9)
    check(ldo9 is not None and ldo9.group(1).strip() == '/* unused */',
          'and LDO_REG9 is empty there, so each board that needs it says so')
    # The trees a zy_board= overlay goes on: the genuine R36S's, not the
    # clone boards' (the clone tree, the Y3506 tree), which never get one
    # (boot-prelude.cmd empties zy_board for a zy_clone=); the Y3506 tree
    # sets its board's own LDO9
    for f in sorted(os.listdir(os.path.join(BOARD, 'dts'))):
        if f.startswith('rk3326-gameconsole-r36s') and 'clone' not in f and 'y3506' not in f:
            with open(os.path.join(BOARD, 'dts', f)) as h:
                check('LDO_REG9' not in h.read(), '%s leaves LDO9 to rk3326-gameconsole-r3xs.dtsi' % f)
    # The joypad has no motor of its own there, so only a board's
    # rumble-gpios gives it one, and the kernel's joypad drives that line
    with open(os.path.join(BOARD, 'dts', 'rk3326-gameconsole-r36s-zyperos.dts')) as f:
        pad = re.search(r'^&joypad \{(.*?)^\};', f.read(), re.M | re.S)
    check(pad is not None and '/delete-property/ pwms;' in pad.group(1) and '/delete-property/ pwm-names;' in pad.group(1),
          'rk3326-gameconsole-r36s-zyperos.dts: the joypad has no rumble of its own (no pwms, no pwm-names)')
    patch = os.path.join(PLASTRON, 'buildroot', 'board', 'px2', 'patches', 'linux', '9-px2-joypad-gpio-rumble.patch')
    text = open(patch).read() if os.path.isfile(patch) else ''
    check('+\t\tdevice_property_present(dev, "rumble-gpios");' in text and
          'devm_gpiod_get(dev, "rumble", GPIOD_OUT_LOW)' in text,
          'the kernel\'s joypad takes rumble-gpios as its motor (9-px2-joypad-gpio-rumble.patch)')


def read(rel):
    assert REPO, 'read(%r) in a part that an image build runs too: use PLASTRON' % rel
    with open(os.path.join(REPO, rel)) as f:
        return f.read()


def check_wiring():
    print('the card, the boot scripts and r36s-boot.txt')
    on_disk = sorted(f[6:-5] for f in os.listdir(OVERLAYS) if f.startswith('board-') and f.endswith('.dtbo'))
    check(on_disk == sorted(BOARDS), 'the overlays here are the boards above: %s' % ' '.join(on_disk))
    img = read('plastron/buildroot/board/r36s/genimage.cfg')
    check(all('file overlays/board-%s.dtbo { image = "board-%s.dtbo" }' % (i, i) in img for i in BOARDS),
          'genimage.cfg puts every overlay on the card')
    post = read('plastron/buildroot/board/r36s/post-image.sh')
    check(re.search(r'^cp .*"\$BOARD_DIR"/overlays/board-\*\.dtbo', post, re.M) is not None and
          re.search(r'^python3 -I "\$BR2_EXTERNAL_PX2_PATH/\.\./scripts/r36s-board-check\.py" \\\n'
                    r'\t--base "\$BINARIES_DIR/rk3326-gameconsole-r36s-zyperos\.dtb" ', post, re.M) is not None,
          'post-image.sh copies the overlays and checks them on the built genuine tree')
    check(re.search(r'^python3 -I /src/scripts/r36s-board-check\.py --base "\$IMAGES/rk3326-gameconsole-r36s-zyperos\.dtb"',
                    read('plastron/scripts/build-r36s-kernel.sh'), re.M) is not None,
          'make r36s-kernel checks them on the tree it built')
    slots = read('plastron/buildroot/board/r36s/boot-slots.cmd')
    m = re.search(r'\nif test -n "\$\{zy_board\}"; then\n'
                  r'\tif load \$\{devtype\} \$\{devnum\}:\$\{distro_bootpart\} \$\{zy_ovl_addr\} '
                  r'/overlays/board-\$\{zy_board\}\.dtbo; then\n'
                  r'\t\tfdt addr \$\{zy_fdt\}\n\t\tfdt resize \d+\n\t\tfdt apply \$\{zy_ovl_addr\}\n\tfi\nfi\n', slots)
    panel = slots.find('fdt apply ${zy_ovl_addr}')
    check(m is not None and panel != -1 and m.start() > panel and m.end() < slots.find('\nbooti '),
          'boot-slots.cmd: zy_board=ID lays overlays/board-ID.dtbo after the panel\'s, before booti')
    pre = read('plastron/buildroot/board/r36s/boot-prelude.cmd')
    clone = re.search(r'\nif test -n "\$\{zy_clone\}"; then\n(.*?)\nfi\n', pre, re.S)
    check(clone is not None and '\tsetenv zy_board\n' in clone.group(1) + '\n',
          'boot-prelude.cmd: a clone board never gets a genuine board\'s overlay')
    # A board's own parts, by the id the card names it with
    own = sorted(i for i in BOARDS if BOARDS[i].get('own'))
    om = re.search(r'\nif test -n "\$\{zy_own_board\}"; then\n'
                   r'\tif load \$\{devtype\} \$\{devnum\}:\$\{distro_bootpart\} \$\{zy_ovl_addr\} '
                   r'/overlays/board-\$\{zy_own_board\}\.dtbo; then\n'
                   r'\t\tfdt addr \$\{zy_fdt\}\n\t\tfdt resize \d+\n\t\tfdt apply \$\{zy_ovl_addr\}\n\tfi\nfi\n', slots)
    check(om is not None and m is not None and panel < om.start() < m.start(),
          'boot-slots.cmd: a board\'s own parts (zy_own_board) after the panel\'s, before zy_board\'s')
    check(re.findall(r'\nif test "\$\{zy_board_id\}" = "(\w+)"; then\n\tsetenv zy_own_board (\w+)\nfi\n', pre)
          == [(i, i) for i in own] and '\nsetenv zy_own_board\n' in pre
          and clone is not None and '\tsetenv zy_own_board\n' in clone.group(1) + '\n',
          'boot-prelude.cmd: zy_board_id= picks them (%s), never on a clone' % ' '.join(own))
    # Report a Bug names the board: the Installer's id, else the clone or the
    # panel, as zyperos.board= on the kernel's line; a card without the line
    # passes none from the card before it (the prelude empties it first)
    load = pre.find('/r36s-boot.txt')
    check(re.search(r'\nsetenv zy_board_id\n', pre[:load] if load != -1 else '') is not None,
          'boot-prelude.cmd: zy_board_id is emptied before the card\'s lines are read')
    # One-line ifs only, as the rest of the script (no elif there): the last set wins
    words = re.search(r'\nsetenv zy_board_arg\n'
                      r'if test -n "\$\{zy_panel\}"; then setenv zy_board_arg zyperos\.board=panel:\$\{zy_panel\}; fi\n'
                      r'if test -n "\$\{zy_clone\}"; then setenv zy_board_arg zyperos\.board=clone:\$\{zy_clone\}; fi\n'
                      r'if test -n "\$\{zy_board_id\}"; then setenv zy_board_arg zyperos\.board=\$\{zy_board_id\}; fi\n', slots)
    args = re.search(r'\nsetenv bootargs "[^"]*\$\{zy_board_arg\}"', slots)
    check(words is not None and args is not None,
          'boot-slots.cmd: zyperos.board= names the board for Report a Bug (its id, else the clone or the panel)')
    txt = read('plastron/buildroot/board/r36s/r36s-boot.txt')
    check(not re.search(r'^\s*zy_board=', txt, re.M) and all('\n#zy_board=%s\n' % i in txt for i in BOARDS if i not in own)
          and all('zy_board_id=%s' % i in txt for i in own),
          'r36s-boot.txt: each board\'s line there, commented out (a card as built picks none)')
    # The light's colours: every overlay on the card, laid after the
    # board's, never on a clone's tree, each line commented out
    on_disk = sorted(f[6:-5] for f in os.listdir(OVERLAYS) if f.startswith('light-') and f.endswith('.dtbo'))
    check(on_disk == sorted(LIGHTS), 'the light overlays here are the colours above: %s' % ' '.join(on_disk))
    check(all('file overlays/light-%s.dtbo { image = "light-%s.dtbo" }' % (i, i) in img for i in LIGHTS) and
          re.search(r'^\t"\$BOARD_DIR"/overlays/light-\*\.dtbo "\$BINARIES_DIR/"', post, re.M) is not None,
          'genimage.cfg puts every light overlay on the card, post-image.sh copies them')
    lm = re.search(r'\nif test -n "\$\{zy_light\}"; then\n'
                   r'\tif load \$\{devtype\} \$\{devnum\}:\$\{distro_bootpart\} \$\{zy_ovl_addr\} '
                   r'/overlays/light-\$\{zy_light\}\.dtbo; then\n'
                   r'\t\tfdt addr \$\{zy_fdt\}\n\t\tfdt resize \d+\n\t\tfdt apply \$\{zy_ovl_addr\}\n\tfi\nfi\n', slots)
    check(lm is not None and m is not None and lm.start() > m.start() and lm.end() < slots.find('\nbooti '),
          'boot-slots.cmd: zy_light=ID lays overlays/light-ID.dtbo after the board\'s, before booti')
    check(clone is not None and '\tsetenv zy_light\n' in clone.group(1) + '\n',
          'boot-prelude.cmd: a clone board never gets the genuine light\'s colour')
    check(not re.search(r'^\s*zy_light=', txt, re.M) and all('\n#zy_light=%s\n' % i in txt for i in LIGHTS),
          'r36s-boot.txt: each colour\'s line there, commented out (a card as built names none)')
    # Cards run through the boot scripts (scripts/ubootsh.py): a genuine
    # board's zy_light= loads its colour's overlay after its panel's and its
    # board's; no line, none; a clone board's, none
    sys.path.insert(0, os.path.join(PLASTRON, 'scripts'))
    from ubootsh import Hush
    files = {'/a/Image': 'Image', '/a/rk3326-gameconsole-r36s-zyperos.dtb': 'tree',
             '/a/rk3326-gameconsole-r36s-clone-zyperos.dtb': 'clone tree', '/overlays/clone-v2p1.dtbo': 'clone'}
    files.update({'/overlays/%s' % f: f for f in os.listdir(OVERLAYS) if f.endswith('.dtbo')})
    boot = pre + '\n' + slots
    for lines, want in (('zy_panel=4v22\nzy_board=motor\nzy_light=blue\n',
                         ['/overlays/panel-4v22.dtbo', '/overlays/board-motor.dtbo', '/overlays/light-blue.dtbo']),
                        ('zy_panel=4v22\nzy_light=green\n', ['/overlays/panel-4v22.dtbo', '/overlays/light-green.dtbo']),
                        ('zy_panel=4v22\n', ['/overlays/panel-4v22.dtbo']),
                        ('zy_panel=4v22\nzy_board_id=v30\n', ['/overlays/panel-4v22.dtbo', '/overlays/board-v30.dtbo']),
                        ('zy_panel=4v22\nzy_board=motor\nzy_light=blue\nzy_board_id=v30\n',
                         ['/overlays/panel-4v22.dtbo', '/overlays/board-v30.dtbo', '/overlays/board-motor.dtbo',
                          '/overlays/light-blue.dtbo']),
                        ('zy_panel=4v22\nzy_board_id=v21\n', ['/overlays/panel-4v22.dtbo']),
                        ('zy_clone=v2p1\nzy_board_id=v30\n', ['/overlays/clone-v2p1.dtbo']),
                        ('zy_panel=r45hv22\nzy_board=r45hv22\nzy_handheld=r46h\n',
                         ['/overlays/panel-r45hv22.dtbo', '/overlays/board-r45hv22.dtbo']),
                        ('zy_clone=v2p1\nzy_light=blue\n', ['/overlays/clone-v2p1.dtbo'])):
        card = dict(files, **{'/r36s-boot.txt': lines})
        sh = Hush({'slot': 'a', 'devtype': 'mmc', 'devnum': '1', 'distro_bootpart': '1'}, card=card).run(boot)
        got = [f for f in sh.loads if f.startswith('/overlays/')]
        check(got == want, 'a card with %s: %s' % (' '.join(lines.split()), ', then '.join(
            f.split('/')[-1] for f in got) or 'no overlay'))
    ur = read('plastron/buildroot/board/r36s/rootfs-overlay/etc/default/usbrole')
    check('file overlays/panel-r45hv22.dtbo { image = "panel-r45hv22.dtbo" }' in img
          and '\n#zy_panel=r45hv22\n' in txt, 'the R45H-V22 panel is carried and remains opt-in')
    names = re.search(r'^FACTS_REGULATORS="([^"]*)"', ur, re.M)
    check(names is not None and all(b['name'] in names.group(1).split() for b in BOARDS.values() if 'name' in b),
          'usbrole\'s facts name each board\'s rail, so a start\'s log says whether it is on')


def check_applied(bid, b, base, tool):
    """The board's overlay on the built genuine tree, after each panel's"""
    if b['kind'] == 'motor':
        return check_motor_applied(bid, b, base, tool)
    panels = sorted(f for f in os.listdir(OVERLAYS) if f.startswith('panel-') and f.endswith('.dtbo'))
    print('board-%s on %s, after each panel\'s overlay' % (bid, os.path.basename(base)))
    genuine = load(base)
    if 'rail' in b:
        check(not rail_on(genuine.at(b['rail']), b) and 'regulator-always-on' not in genuine.at(b['rail']).props,
              'the genuine tree alone: %s not always on (the board\'s rail is not there)' % b['rail'])
    if 'rumble' in b:
        check('rumble-gpios' not in genuine.at(sym(genuine, JOYPAD)).props,
              'the genuine tree alone: the joypad has no motor (no rumble-gpios)')
    if 'battery' in b:
        check(not battery_ok(genuine.at(sym(genuine, BATTERY)), b),
              'the genuine tree alone: its battery is not the board\'s')
    board = os.path.join(OVERLAYS, 'board-%s.dtbo' % bid)
    with tempfile.TemporaryDirectory() as t:
        for p in panels:
            alone, both = os.path.join(t, 'alone.dtb'), os.path.join(t, 'both.dtb')
            r1 = subprocess.run([tool, '-i', base, '-o', alone, os.path.join(OVERLAYS, p)], capture_output=True, text=True)
            r2 = subprocess.run([tool, '-i', base, '-o', both, os.path.join(OVERLAYS, p), board],
                                capture_output=True, text=True)
            if not check(r1.returncode == 0 and r2.returncode == 0, '%s then board-%s: fdtoverlay lays them%s' % (
                    p, bid, (': ' + (r1.stderr + r2.stderr).strip()) if r1.returncode or r2.returncode else '')):
                continue
            a, z = load(alone), load(both)
            ok, what = has_lines(z, b)
            # Nothing else moved: the same nodes and properties but the
            # rail's node (and its state-mem), the joypad's motor line, the
            # battery's numbers and the model
            changed = {('/', 'model')} if b['model'] else set()
            if 'rumble' in b:
                changed.add((sym(z, JOYPAD), 'rumble-gpios'))
            if 'battery' in b:
                changed |= {(sym(z, BATTERY), k) for k in BATTERY_PROPS}
            if 'backlight_pwm' in b:
                changed.add((sym(z, BACKLIGHT), 'pwms'))
            if 'disabled_opp' in b:
                changed.add((b['disabled_opp'], 'status'))
            rail = b.get('rail')
            added = set()
            if b.get('fn'):
                pad = sym(z, JOYPAD)
                pins = sym(z, 'pinctrl') + '/' + FN_GROUP
                added = {pins, pins + '/fn-pin'}
                changed |= {('/chosen', FN_MARKER), ('/__symbols__', FN_PIN),
                            (pad, 'pinctrl-0'), (pad + '/sw13', 'gpios'), (pad + '/sw13', 'linux,code')}
            skip = lambda path: path in added or (rail is not None and (path == rail or path.startswith(rail + '/')))
            rest = lambda root: [(p_, [kv for kv in props if (p_, kv[0]) not in changed])
                                 for p_, props in nodes(root) if not skip(p_)]
            host = z.at(z.at('/__symbols__').text('vcc_host'))
            otg = z.at(z.at('/__symbols__').text('usb20_otg'))
            ph = (host.u32s('phandle') or [None])[0] if host is not None else None
            check(ok and rest(a) == rest(z) and otg is not None and otg.u32s('vbus-supply') == [ph],
                  '%s then board-%s: %s, model "%s", the OTG port\'s 5 V still vcc_host, '
                  'nothing else changed' % (p, bid, what, z.text('model')))


def sym(root, label):
    """A label's node path, from the tree's __symbols__"""
    return root.at('/__symbols__').text(label)


def has_lines(root, b):
    """Whether a whole tree has the board's lines, and what they are"""
    ok, what = b['model'] in (None, root.text('model')), []
    if 'rail' in b:
        ok = ok and rail_on(root.at(b['rail']), b)
        what.append('%s %s at %.1f V always on' % (b['rail'].split('/')[-1], b['name'], b['uv'] / 1e6))
    if 'rumble' in b:
        pad = root.at(sym(root, JOYPAD))
        v = pad.u32s('rumble-gpios') if pad is not None else None
        bank = root.at(sym(root, 'gpio%d' % b['rumble'][0]))
        ph = (bank.u32s('phandle') or [None])[0] if bank is not None else None
        ok = ok and v == [ph, b['rumble'][1], b['rumble'][2]]
        what.append('the joypad\'s motor on %s' % cc.name(b['rumble']))
    if 'battery' in b:
        ok = ok and battery_ok(root.at(sym(root, BATTERY)), b)
        what.append('its battery %d mAh and its curve' % (b['battery']['uah'] // 1000))
    if 'backlight_pwm' in b:
        backlight, pwm = (labelled(root, label) for label in (BACKLIGHT, 'pwm1'))
        ok = ok and backlight is not None and pwm is not None and pwm.u32s('phandle') is not None \
            and backlight.u32s('pwms') == pwm.u32s('phandle') + list(b['backlight_pwm'])
        what.append('backlight on PWM1 at 40 us')
    if 'disabled_opp' in b:
        opp = root.at(b['disabled_opp'])
        ok = ok and opp is not None and not opp.on()
        what.append('1.416 GHz OPP disabled')
    if b.get('fn'):
        ok = ok and fn_lines(root)
        what.append('active-low Fn on GPIO0_B5')
    return ok, ', '.join(what)


def fn_lines(root):
    chosen = root.at('/chosen')
    pad, pin, buttons, pull_up = (labelled(root, label) for label in (JOYPAD, FN_PIN, 'btn_pins', 'pcfg_pull_up'))
    sw = pad.at('sw13') if pad is not None else None
    return (chosen is not None and chosen.props.get(FN_MARKER) == b''
            and sw is not None and sw.u32s('linux,code') == [BTN_MODE]
            and cc.gpio_of(root, by_phandle(root), sw, 'gpios') == FN_GPIO
            and pin is not None and buttons is not None and pull_up is not None
            and pin.path == sym(root, 'pinctrl') + '/' + FN_GROUP + '/fn-pin'
            and pin.u32s('rockchip,pins') == [*FN_GPIO[:2], 0] + pull_up.u32s('phandle')
            and pad.u32s('pinctrl-0') == buttons.u32s('phandle') + pin.u32s('phandle'))


def by_phandle(root):
    return {n.u32s('phandle')[0]: n for n in root.walk() if n.u32s('phandle')}


def labelled(root, label):
    sym = root.at('/__symbols__')
    return root.at(sym.text(label)) if sym is not None and sym.text(label) else None


def motor_lines(root, b):
    """A whole tree's lines of a motor board: vcc_host off, the OTG port on
    the fixed 5 V, PWM0 on and alone on GPIO0_B7, the joypad's rumble on it"""
    host, pwm, otg, joy = (labelled(root, k) for k in ('vcc_host', 'pwm0', 'usb20_otg', 'joypad'))
    vbus = root.at(b['vbus'])
    ph = by_phandle(root)
    pw = joy.u32s('pwms') if joy is not None else None
    return dict(
        host=host is not None and not host.on(),
        vbus=vbus_fixed(vbus, b) and vbus.on() and otg is not None
        and otg.u32s('vbus-supply') == vbus.u32s('phandle'),
        pwm=pwm is not None and pwm.on(),
        pin=pwm is not None and pins_held(root, ph).get(B7) == {pwm.path},
        joypad=joy is not None and pw is not None and pwm is not None and pwm.u32s('phandle') is not None
        and pw == pwm.u32s('phandle') + JOYPAD_PWM and joy.text('pwm-names') == 'enable'
        and joy.u32s('rumble-boost-weak') == [0] and joy.u32s('rumble-boost-strong') == [0],
        model=b['model'] is None or root.text('model') == b['model'])


def check_motor_applied(bid, b, base, tool):
    panels = sorted(f for f in os.listdir(OVERLAYS) if f.startswith('panel-') and f.endswith('.dtbo'))
    print('board-%s on %s, after each panel\'s overlay' % (bid, os.path.basename(base)))
    genuine = load(base)
    g = motor_lines(genuine, b)
    host = labelled(genuine, 'vcc_host')
    check(host is not None and host.on() and pins_held(genuine, by_phandle(genuine)).get(B7) == {host.path}
          and not g['pwm'] and not g['joypad'] and genuine.at(b['vbus']) is None,
          'the genuine tree alone: GPIO0_B7 is vcc_host\'s, the OTG port\'s 5 V switch; PWM0 off, no rumble')
    board = os.path.join(OVERLAYS, 'board-%s.dtbo' % bid)
    with tempfile.TemporaryDirectory() as t:
        for p in panels:
            alone, both = os.path.join(t, 'alone.dtb'), os.path.join(t, 'both.dtb')
            r1 = subprocess.run([tool, '-i', base, '-o', alone, os.path.join(OVERLAYS, p)], capture_output=True, text=True)
            r2 = subprocess.run([tool, '-i', base, '-o', both, os.path.join(OVERLAYS, p), board],
                                capture_output=True, text=True)
            if not check(r1.returncode == 0 and r2.returncode == 0, '%s then board-%s: fdtoverlay lays them%s' % (
                    p, bid, (': ' + (r1.stderr + r2.stderr).strip()) if r1.returncode or r2.returncode else '')):
                continue
            a, z = load(alone), load(both)
            lines = motor_lines(z, b)
            # Nothing else moved: the same nodes and properties but the
            # model, the new 5 V (and its symbol), vcc_host's and PWM0's
            # status, the OTG controller's vbus-supply and the joypad's rumble
            paths = {k: (labelled(a, k).path if labelled(a, k) is not None else None) for k in MOTOR_LABELS}
            moved = {('/', 'model'), (paths['vcc_host'], 'status'), (paths['pwm0'], 'status'),
                     (paths['usb20_otg'], 'vbus-supply'), ('/__symbols__', 'vbus_otg')}
            moved |= {(paths['joypad'], k) for k in JOYPAD_PROPS}
            skip = lambda path: path == b['vbus'] or path.startswith(b['vbus'] + '/')
            keep = lambda tree: [(q, [kv for kv in props if (q, kv[0]) not in moved])
                                 for q, props in nodes(tree) if not skip(q)]
            if b['model'] is None:
                moved.discard(('/', 'model'))
            check(all(lines.values()) and keep(a) == keep(z),
                  '%s then board-%s: vcc_host off, the OTG port on %s (a fixed %.0f V), PWM0 alone on GPIO0_B7, '
                  'the joypad\'s rumble on it, model "%s", nothing else changed%s' % (
                      p, bid, b['name'], b['uv'] / 1e6, z.text('model'),
                      '' if all(lines.values()) else ' (not: %s)' % ' '.join(k for k, v in lines.items() if not v)))


def check_tree(path, bid):
    b = BOARDS[bid]
    root = load(path)
    print('%s: the lines of board %s' % (os.path.basename(path), bid))
    if b['kind'] == 'motor':
        for k, v in motor_lines(root, b).items():
            check(v, '%s as board %s has it' % (k, bid))
        return
    ok, what = has_lines(root, b)
    check(ok, what)
    check(b['model'] in (None, root.text('model')), 'model "%s"' % root.text('model'))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--base')
    ap.add_argument('--fdtoverlay', default='fdtoverlay')
    ap.add_argument('--dtc', default='dtc')
    ap.add_argument('--tree')
    ap.add_argument('--board', choices=sorted(BOARDS))
    a = ap.parse_args()
    global DTC, REPO
    DTC = a.dtc
    if a.tree:
        check_tree(a.tree, a.board or 'r36xx')
    else:
        check_r45hv22_panel()
        check_r46h_panel_clock()
        for bid, b in sorted(BOARDS.items()):
            check_overlay(bid, b)
        for lid in LIGHTS:
            check_light_overlay(lid)
        check_panels()
        if a.base:
            for bid, b in sorted(BOARDS.items()):
                check_applied(bid, b, a.base, a.fdtoverlay)
            check_light_applied(a.base, a.fdtoverlay)
        else:
            REPO = os.path.join(PLASTRON, '..')
            check_source()
            check_wiring()
    if cc.failed:
        print('r36s-board-check: %d failed' % len(cc.failed))
        sys.exit(1)
    print('r36s-board-check: all held')


if __name__ == '__main__':
    main()
