# The R36Max

Working page for the R36Max port (ZyperOS Board item
[#230](https://zyperos.com/board/230)). The profile, overlays' sources,
boot mapping, installer rows and check rows are in the tree, with the three
overlay binaries built from the stock trees; nothing here has run on a unit.

## What it is

The XiFan (稀范科技) R36Max is a vertical RK3326 handheld with the R35S/R36S
family's chip and PMIC and its own 4.0 in 720 x 720 square panel:

| Part | Fact | Where it comes from |
| --- | --- | --- |
| Chip | Rockchip RK3326 (4x Cortex-A35, Mali-G31 MP2), RK817 PMIC and codec, 1 GB RAM | `rk3326-r36max-type1-linux.dts` (`rockchip,rk3326`); retrocatalog and the box sheet |
| Screen | 4.0 in IPS, 720 x 720, 50.000 MHz; the stock tree has a 60.60 Hz native mode and a 60.00 Hz one, and `r36s-panel.py` takes the nearest to 60 Hz (60.00 Hz); reset and power lines differ by hardware type | the same stock tree's `display-timings`; Retro Handhelds and retrocatalog |
| Input | Two sticks on the R36S clones' GPIO mux (A gpio2 PC0, B gpio2 PB7, enable gpio2 PB4, channels 2 3 1 0, left stick turned); A/B/X/Y, d-pad, L1/L2/R1/R2, SELECT/START, L3/R3 and FN on the clone tree's pins | the stock tree's `odroidgo3-joypad` |
| Face keys | D-pad left, ABXY right, soccer-ball "Function" button between them, SELECT and START beside it, two sticks below; R1/R2/L1/L2 on the back | Manufacturer's key diagram and Retro Handhelds' hands-on |
| Storage | Two microSD slots: TF1-OS on the right and TF-game on the left; the stock tree enables `sdio` with card detect on gpio0 PA2 | Box sheet, retrocatalog, stock tree's `&sdio` |
| Radio | No Wi-Fi or Bluetooth built in on the original R36Max; a USB adapter on the OTG port | Box sheet, retrocatalog, ArkOS4Clone issue #475 (an RTL8188EU adapter) |
| LEDs | The stock tree names a red light on gpio0 PC1 and a blue one on gpio0 PA0; the clone tree drives the red one alone so far | `arkos4clone-led` in the stock tree |
| Battery | 4000 mAh on the box; the stock tree's RK817 battery says 2832 mAh design capacity, 2000 mA charge, 4.2 V | Box sheet; stock tree `battery` and `charger` |
| Body | 83 x 153 x 35 mm on the maker's sheet; 4 shoulder buttons; USB-C charging and OTG, 3.5 mm jack | Box spec sheet, Retro Handhelds' photos |

The name covers more than one board: ArkOS4Clone issue #321 reports an
R36Max with an "R36S-V12 2023-08-18" board, and issue #519 reports a factory
DTB named `rf3536k4ka.dtb` (a name also used by another model, the P50 Pro).
The unit's board photo and stock `.dtb` still settle which hardware it is.

## The three stock trees

ArkOS4Clone's 4.4 kernel has three R36Max trees (all
`GPL-2.0+ OR MIT`, copyright 2025 kk&lcdyk, at
`lcdyk0517/arkos.bsp.4.4`, branch `rg351`, commit
`7a02cb5edc3d58d16342d1788138270b0b1d7135`,
`arch/arm64/boot/dts/rockchip/`):

- `rk3326-r36max-type1-linux.dts` — the full board
- `rk3326-r36max-type2-linux.dts` — includes Type1 and changes the panel lines, backlight and audio
- `rk3326-r36max-type3-linux.dts` — includes Type1 and removes the amplifier

| | Type1 | Type2 | Type3 |
| --- | --- | --- | --- |
| Panel reset | gpio3 PB7, active low | gpio3 PD3, active low | gpio3 PB7, active low |
| Panel enable / power | gpio0 PB5, active high | gpio3 PA3, active high | gpio0 PB5, active high |
| Backlight | `pwm1`, 25 us | `pwm0`, 25 us | `pwm1`, 25 us |
| Codec | `spk-ctl-gpios` gpio3 PA7, `use-ext-amplifier` | no amplifier line, no `use-ext-amplifier` | no amplifier line, no `use-ext-amplifier` |
| Sound card the stock codec plays | amplifier fed from HP (`rk817-sound-amplified`) | class D alone (`rk817-sound-simple`) | class D alone (`rk817-sound-simple`) |
| Panel init and mode | same 24 commands and 720 x 720 at 50 MHz | same | same |
| Battery | 2832 mAh, 2000 mA charge | same | same |
| Second card slot | `sdio`, card detect gpio0 PA2 | same | same |
| Sticks | clone tree's lines, channels 2 3 1 0, left turned | same | same |

The panel's init sequence is the same as the R36 Ultra V1's in
`plastron/buildroot/board/r36s/overlays/clone-ultrav1.dts`; its stock tree
has two modes (its native 60.60 Hz and a 60.00 Hz one), and the overlay
takes the 60.00 Hz one as nearest 60 Hz. Its stock tree gives
`width-mm = 153`, `height-mm = 85`, a 16:9 template's size, for a 4.0 in
square (72 x 72 mm by the diagonal, as the R36S Plus and R36 Ultra; no unit
measured yet).

R36Max2 is a different model (4.5 in 1024 x 768, RK3326, eMMC, built-in
2.4 GHz Wi-Fi, its own ArkOS4Clone tree `rk3326-r36max2-linux.dts`), not a
revision of this port. R36T Max was requested in a comment on Board #230 and
is not implemented.

## How it fits ZyperOS

The R36Max's buttons, sticks, DC-in line (gpio3 PA5), OTG 5 V switch
(gpio3 PA4), second-slot card detect (gpio0 PA2), headphone jack (gpio2 PC6)
and ADC volume keys are the clone tree's, so it goes on the R36S's clone
tree (`plastron/buildroot/board/r36s/dts/rk3326-gameconsole-r36s-clone-zyperos.dts`)
with one overlay per type:

- `plastron/buildroot/board/r36s/overlays/clone-r36maxt1.dts`,
  `clone-r36maxt2.dts`, `clone-r36maxt3.dts`: what `r36s-panel.py --clone`
  writes from the stock trees, with `model = "R36S clone: R36Max Type 1"`
  and so on, and their `.dtbo` builds beside them.
- `plastron/scripts/r36s-panel.py --clone` knows the R36Max's stock model
  for its 72 x 72 mm glass (`PANEL_SIZE_BY_MODEL`), switches the overlay's
  backlight to `pwm0` when the stock tree wires it there (Type2), and reads
  the stock tree's `vbus_host` regulator for the OTG 5 V line.
- The profile is `src/device/r36max_profile.c` with its GPIO table
  `src/device/r36max_gpio.h`, carried by the R36S image
  (`r36max r36s` in `config/handhelds`). `boot-prelude.cmd` names
  `zy_handheld=r36max` for the three clone ids, so the launcher wears it
  (720 x 720, 1:1, 71.8 mm glass that is still an estimate; Wi-Fi adapter,
  two card slots, no drawing yet).
- The installer's Clone boards list offers `r36maxt1`, `r36maxt2` and
  `r36maxt3`; `genimage.cfg`, `r36s-boot.txt`, Android's installer data and
  the PortMaster case (720 x 720, aspect 1:1, no PortMaster board name) know
  the same ids.
- `plastron/scripts/r36s-clone-check.py` holds the three overlays' lines
  (mode, 24 init commands, reset/enable, PWM0 for Type2, battery, sound card)
  and `docs/devices/r36s.md` lists the boards.

## Still to do, in order

1. Test on a real unit: which type it is, screen, sound (all three types on
   both speaker and headphones), sticks, card in TF2, Wi-Fi adapter, LEDs,
   battery percentage and charge cutoff.
2. Model, site page, README row and installer release bring-up once a unit
   passes.

Unproven assumptions to check before claiming hardware support: the 71.8 mm
glass size, 85 C Slow Down At default, red-only LED, `.no_charge_limit`, and
the Type2 PWM0 backlight timing.

## What to ask a tester (and what to send from the unit)

- A photo of the board under the back cover, with the printed name.
- The stock card's `.dtb` (from its boot partition) and `zyperos-setup.txt`
  and `.userdata/r36s/logs/zyperos.log` after a test card boots.
- Whether the speaker plays, whether the panel lights with the card, which
  type (Type1/2/3) was picked, and whether the sticks move the right way.
- Whether a card in TF2 mounts, and whether a USB Wi-Fi adapter joins a
  network on the OTG port.

## Sources

- ArkOS4Clone's 4.4 kernel trees, `lcdyk0517/arkos.bsp.4.4`:
  `arch/arm64/boot/dts/rockchip/rk3326-r36max-type{1,2,3}-linux.dts`
  (GPL-2.0+ OR MIT), commit
  `7a02cb5edc3d58d16342d1788138270b0b1d7135`.
- ArkOS4Clone issue #519 (R36MAX audio, factory `rf3536k4ka.dtb`),
  issue #475 (Type-3 speaker, RTL8188EU adapter), issue #321 (R36S-V12
  board), issue #442/#451/#452 (wrong type: sound or no boot).
- Retro Handhelds, "Game Console R36MAX Hands-On: No Goal!", 3 Dec 2024,
  <https://retrohandhelds.gg/game-console-r36max-first-impressions/>.
- Retrocatalog, "Game Console R36 Max Handheld Full Specifications",
  <https://retrocatalog.com/retro-handhelds/r36-max>.
- Handheld Database (Miraheze mirror), "R36MAX",
  <https://handhelds.miraheze.org/wiki/R36MAX>.
- ZyperOS's R36S clone notes and overlays: `docs/devices/r36s.md`,
  `plastron/buildroot/board/r36s/overlays/README`.
