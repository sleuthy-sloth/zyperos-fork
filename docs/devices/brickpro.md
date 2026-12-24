# The TrimUI Brick Pro

**TG4040 only.** The Brick Pro is TrimUI's TG4040: the Brick's Allwinner
A133P with 1 GB of memory, a 3.95 in 1024x768 panel, two sticks, L3, R3 and
HOME, in an 86 x 130 x 22 mm body. TrimUI also sells the TG4070, "Brick Pro
U" or "Brick Hammer Pro U", in the same body with a Snapdragon G2 Gen 1 and
Android; ZyperOS does not run on it. The model is on the label on the back.

The Brick's image carries the Brick Pro (`config/handhelds`: `brickpro
brick`): one kernel and one system for both, with a device tree of its own in
each slot. ZyperOS Installer's **TrimUI Brick Pro** writes the Brick's image
with a line in `brick-boot.txt` on the boot partition, `zy_handheld=brickpro`;
the boot then starts `brickpro.dtb` and tells the system it runs on a Brick
Pro (`zyperos.handheld=brickpro` on the kernel's line). A card with no such
line is a Brick card. The card's folder is the Brick's, `.userdata/brick`.

A Brick Pro started from a Brick card runs the Brick's tree: L1 and L2 trade
places, MENU and SELECT turn the brightness, START opens the menu, F1 and F2
are SELECT and START, and the sticks and HOME do nothing. The Installer reads
the line on a card, so a Brick Pro's card is named the Brick Pro's and its
update keeps the line; an update of a Brick card as the Brick Pro's adds it.

From 1.1.2 a release carries it, on the Brick's card.

## Tried on a real Brick Pro

| Part | State |
|---|---|
| A Brick card (1.1.1) | It starts: the panel lights with the Brick's settings, white or split (a tester's photo, 2026-12-09). The cause is the panel (below) |
| The test card | Not yet |

## What is done

- The card names the handheld, and the boot starts its device tree from the
  slot (`make check-brick-carried`).
- Its device tree (`plastron/buildroot/board/brick/dts/sun50iw10p1-trimui-brickpro.dts`)
  includes the Brick's and changes what TrimUI's own Brick Pro tree has
  otherwise: the panel's timings and backlight pin, twi3 for the sticks, the
  sticks' 5 V, the battery (`make check-brickpro-board`).
- Its panel, the gh7003, in the kernel's panel driver beside the Brick's six,
  found by its ID as TrimUI's U-Boot finds it (patch 0053).
- Its keys and sticks: brick-pad reads the pins its device tree names, and
  the sticks on I2C, on both handhelds (patch 0057, `make check-brick-pad`).
- HOME goes Home, as MENU+START held does (`tools/zyhome.c`).
- Its bottom USB-C port a USB host, as the Brick's: its tree leaves the
  Brick's USB nodes as they are, and TrimUI's own Brick Pro tree has the same
  (`make check-a133host`); so the Link Cable goes over one USB-C cable too.
- Its profile (`src/device/brickpro_profile.c`), its 3D drawing
  (`src/device/brickpro_model.c`, `src/device/brickpro_measures.h`) and its
  facts in `make check-devices`, `make check-model` and `make check-inmodel`.
- ZyperOS Installer's button, for a Brick image that has `a/brickpro.dtb`.

## The hardware

From TrimUI's Brick Pro firmware 1.1.1 (`trimui_tg4040_20260717_v1.1.1.7z`:
its device tree, U-Boot, start scripts and input daemon), read as data.

| Part | Brick Pro | Where from |
|---|---|---|
| Chip, memory | A133P, LPDDR3 at 672 MHz, the Brick's settings but for the per-unit DX delays, which its boot0 finds on each unit | boot0's header and sys_config |
| Panel | 1024x768, 60 Hz; the gh7003 (ID bytes 70 03 0a) on the units seen, or the Brick's jd9168; 57 MHz, 1184 x 800 in all; backlight enable PH11 | its tree's lcd0, its U-Boot's panel tables |
| Keys | 22 pins: A PD12, B PD13, X PD18, Y PD19, the d-pad PD14 to PD17, L1 PB2, L2 PB4, R1 PH17, R2 PB5, SELECT PH13, START PH14, MENU PH12, F1 PH15, F2 PH16, HOME PH18, L3 PE7, R3 PE8, VOL- PD20, VOL+ PD21 | `trimui_inputd`'s pin table |
| Sticks | Two converters on I2C bus 3 (twi3, PE3 and PE4): the left at 0x29, the right at 0x28, register 0xb0, four bytes (X, Y, 12 bits each), every 16 ms | `trimui_inputd`'s stick thread |
| Sticks' power | PD11 (GPIO 107), high from the start | `runtrimui.sh` |
| Side switch | PH19 (GPIO 243), the Brick's pin: the FN switch, its job MENU > System > FN Switch's, Mute as it ships, as on the Brick | `runtrimui.sh`, `trimui_inputd` |
| Rumble | PH3 (GPIO 227), the Brick's | `runtrimui.sh` |
| Speakers | Two, amplifier on PH6, as the Brick's | its tree |
| LEDs | 23 on the Brick's controller | its tree, `init_leds.sh` |
| Battery | 5000 mAh on its box; its tree keeps the Brick's 3000 | box, tree |
| Wi-Fi, Bluetooth | XR829, its firmware byte for byte the Brick's | its root file system |
| USB | The bottom USB-C for charging and the computer, and a USB host as the Brick's (the same OTG port, ehci0 and ohci0 on the AXP2202's drivevbus, its Type-C logic on); the back one, a host only (ehci1 and ohci1, its 5 V switched by PL08), and video out are not used yet | its tree, `usb_host.sh` |

### The keys and the sticks

brick-pad takes each key's pin, pull and code from the `brick-pad` node of
the handheld's device tree, and the sticks where the node names their I2C
bus. The Brick's node has its 19 keys as before. The Brick Pro's has its 22:
the Brick's codes, and three the Brick never sends, so one table of codes
serves the Brick, the Smart Pro and the Brick Pro (`src/device/brick_input.h`,
which Diatom reads too): L3 and R3 are `BTN_TRIGGER_HAPPY2` and `3` (the
Brick's F1 and F2 are the `THUMB` codes), and HOME `KEY_HOMEPAGE`, the code
TrimUI's own pad sends for it. The input device is "Brick Gamepad" on both,
so SDL numbers its buttons as on the Brick: the d-pad from b13, A b0.

Each stick axis reports -1800 to 1800: its distance from where it rests as
brick-pad starts, times a gain each way, inverted as TrimUI's daemon reports
it (a higher reading is left and up), with a round dead middle of 180 (the
daemon's 0.1). The gains in the tree put TrimUI's defaults at full scale
(1450 and 2750 about 2048: 302% and 257%). **Sticks** in MENU measures each
unit's own and writes them to brick-pad's files
(`/sys/devices/platform/brick-pad/abs_*_tuning`, the R36S's names; the
reader is `src/device/rocknix_sticks.c`).

Both polls run on the kernel's freezable workqueue and stop in brick-pad's
own suspend, so nothing reads the sticks' bus while it goes down (TrimUI's
daemon stops its polling by hand before a suspend; a Brick Pro that polled
into a suspend did not wake, on another system). ZyperOS does not suspend
the handheld today: this is for the day it does.

### The drawing

`src/device/brickpro_measures.h` has every number with where it comes from:
TrimUI's dimension sheet (86 x 130 x 22 mm) and its six straight views of
the body, at one scale (5.57 px a mm). Those views' back label says TG4070:
the body is the same. What no view showed well is in its GUESSED block: the
lit screen's size, the sticks' rings and caps, the ribs' width.

## A test card

The Brick's image built from a branch with the Brick Pro: `make -C plastron
brick DEV_KEYS=` (`docs/porting.md`, step 10). It has `a/brick.dtb` and
`a/brickpro.dtb` in its boot partition.

Write it with ZyperOS Installer: **Image file**, the Brick's `.img.xz`, then
**TrimUI Brick Pro**. The installer refuses a Brick image without
`a/brickpro.dtb`. By hand: write the Brick's image, then put a file
`brick-boot.txt` with one line, `zy_handheld=brickpro`, at the top of the
BRICKBOOT partition.

Logs: the card's `.userdata/brick/logs`, or File Transfer's **Download logs**.
The kernel's log says which panel it found (`brick panel: gh7003` or
`jd9168`), and `/proc/cmdline` has `zyperos.handheld=brickpro`.

## What is left, in order

1. The first test card on two or more units: the screen, every key, the
   sticks, the lock.
2. The LEDs' order on the chain, for the battery's lights.
3. One discharge log, for the battery's 3000 or 5000 mAh.
4. USB names ("TrimUI Brick Pro" on a computer).
5. The site's entry and 3D model.
6. The top USB-C port and video out, later.

## For a tester with a Brick Pro

1. The label on the back: TG4040 or TG4070. Only the TG4040 runs ZyperOS.
2. A photo of the front and one of the back, straight on, with a ruler.
3. On the test card: start it from off five times; press every key (the
   d-pad, A B X Y, L1 L2 R1 R2, SELECT, START, MENU, HOME, F1, F2, L3, R3,
   VOL+, VOL-, POWER) and slide the switch; push both sticks to each end and
   run **Sticks** in MENU; lock the screen with POWER and open it again five
   times, the sticks still reading; then Download logs.

## What only a real Brick Pro can answer

- Whether every unit starts with the Brick's boot loader, whose memory
  settings differ from TrimUI's only in the per-unit DX delays.
- Which way each stick is left and up, and where each rests.
- The LEDs' order, and the battery's capacity as its gauge sees it.
