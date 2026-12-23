# Adding a handheld

This is the way to bring ZyperOS to a handheld it does not run on yet, in
the order a port is done. It is written from how its handhelds came in.
Seven have a system image of their own (`config/devices`): the GKD Pixel 2
(RK3326S, the first), the TrimUI Brick (A133P), the TrimUI Smart Pro (A133P,
on the Brick's files), the R36S and the BatleXP G350 (RK3326, on the Pixel
2's), the TrimUI Smart Pro S (A523) and the Anbernic RG35XX SP (H700). Five
more are carried by one of those images, with a panel or a case of their own:
the R36S Plus, the R36H, the R46H and the Powkiddy RGB20S by the R36S's, and
the TrimUI Brick Pro by the Brick's. `config/handhelds` lists all twelve.
Their commits are the best examples there are:

    git log --reverse --oneline --grep='Smart Pro' --grep=smartpro
    git log --reverse --oneline -i --grep=r36s
    git log --reverse --oneline -i --grep=rg35xx

["What a complete port has"](#what-a-complete-port-has) is the whole list, so
look at it before you start: it asks for a 3D model and a page as well as a
card that starts.

Read [CONTRIBUTING.md](../CONTRIBUTING.md) first. Its rule, root cause and
not workarounds, holds for a port as for any change, and a port meets it
more than most: a value guessed for a handheld (a key code, a voltage, a
clock) is a workaround until it is measured or read from the handheld's own
firmware.

Post the handheld on the [ZyperOS Board](https://zyperos.com/board) first,
with its chip, its boards and its stock firmware, and say what already works
on a real unit. Then come to the
[ZyperOS Discord](https://discord.gg/Ust8sE22Tm): each handheld in testing
gets a channel of its own, where its test cards are passed round.

## What a complete port has

Every new handheld comes with all of these, whether it has an image of its
own or starts another's. `make check-port-complete` reads this table and
says what is missing, part by part. It takes a second:

    python3 tools/port-complete.py

| Part | What it is | Where | For |
|---|---|---|---|
| `profile` | what the handheld is: its own profile, or the one it wears | `src/device/<profile>_profile.c` | every handheld |
| `drawing` | the launcher's drawing of it, for the tutorial and Controls (step 5) | `src/device/<profile>_model.c` | every handheld |
| `build` | its build and its card's script (step 1) | `src/device/<id>_build.c`, `sd/<id>/device.sh` | its own image |
| `model` | the 3D model with its poster, thumbnail and music picture, and the script that makes them (step 5) | `design/handhelds/models/<id>.glb`, `<id>-poster.webp`, `<id>-thumb.png`, `<id>-music.png`, `tools/build-<id>-model.py` | every handheld |
| `page` | its page on zyperos.com: what works, how to install it, questions (step 9) | `site/handhelds/<page>.html` | every handheld |
| `card` | the picture a link to its page shows in each of the site's languages (`tools/site-og.py` draws them) | `site/og/<language>/<page>.jpg` | every handheld |
| `row` | its row on the site's list, with its screenshots (step 9) | `site/devices.json`, `res/readme/<id>/` | its own image |
| `place` | its place on the site's list: a row of its own, or its name in the `home` line of the handheld it sits with | `site/devices.json` | another's image |
| `readme` | its name under "The handhelds" | `README.md` | every handheld |
| `guide` | its name in the user guide, with what its owner needs to know | `docs/guide.md` | every handheld |
| `blog` | its name in a post, or in the draft of the release's (`site/blog/drafts/`) | `site/blog/` | every handheld |
| `llms` | its line under "Hardware notes" | `site/llms.txt` | every handheld |
| `notes` | its notes for developers: a page of its own, or a heading of its own in its image's | `docs/devices/<id>.md`, `docs/devices/<image>.md` | every handheld |
| `installer` | its button in ZyperOS Installer, or its boards in the Board list (step 8) | `installer/src-tauri/src/cards.rs` and `installer/ui/app.js`, or `installer/src-tauri/src/r36s.rs` | every handheld |
| `android` | the same in the Android app (`make installer-data` writes it) | `android/app/src/main/assets/installer-data.json` | every handheld |

**A board or a handheld?** A panel, a revision or a clone board of a
handheld already here is a row of the installer's and nothing more. A
handheld with a case and a name of its own is a new handheld, even when it
starts another's image with that one's profile. `config/family-boards` says
which one each row of the Board list is, and the check stops at a row it
does not name.

**You don't have to do it alone.** A pull request can open as a draft with
parts missing: say which in it. The 3D model and the page are the parts we
help with most, so ask there or on the
[ZyperOS Discord](https://discord.gg/Ust8sE22Tm). Good photos of each side
and the size in millimetres are a fine start for the model.

What the handhelds from before this table still lack is in
`config/port-gaps`, each with its reason. That list only gets shorter: a new
handheld joins it only with the maintainer's word. So does a `coming` line in
`config/family-boards`, for a handheld whose board was merged first: the check
says what it lacks, and asks for all of it once `config/handhelds` has it.

## The pieces, and where each one lives

`<id>` is the handheld's id: lower case letters and digits only
(`pixel2`, `brick`, `smartpro`, `r36s`). It becomes C names
(`device_profile_<id>`, `<ID>_INPUT`), the card's `.userdata/<id>` folder,
the release's file names (`ZyperOS-v<version>-<id>.img.xz`) and the site's
`?device=<id>`, so pick it once.

| Part | Files | Step |
|---|---|---|
| The list of handhelds | `config/handhelds` → `src/device/handhelds.h` (`make device-files`) | 1 |
| The system image | `plastron/buildroot/board/<board>/` with its `<id>.flavor`, `plastron/buildroot/configs/<id>_defconfig`, a target in `plastron/Makefile` | 1 |
| The boot loader and the boot script | `plastron/buildroot/board/<board>/u-boot/` and `bootloader/`, a boot loader target in `plastron/Makefile`, `boot-prelude.cmd` | 1 |
| The build and the card's layout | `src/device/<id>_build.c` → `config/device/<id>.mk`, `<id>.system` (`make device-files`) | 1 |
| The card's script | `sd/<id>/device.sh` | 1 |
| The keys | `src/device/<id>_input.h` | 1 |
| What the handheld is | `src/device/<id>_profile.c` | 2 |
| Its GPIO lines, for Developer Tools | `src/device/<id>_gpio.h`, the profile's `gpio` | 2 |
| What it does at run time | `src/device/<backend>.c`, `<backend>_hw.c`, `<backend>_levels.h` | 1, 4 |
| Diatom, over a game | `diatom/port/<port>.c`, `diatom/port/<port>.mk` | 3 |
| portkeys, over a port | `tools/pkdev_<backend>.c` (`tools/pkdev.h`): the codec, the backlight and the battery as portkeys drives them, and where its overlay goes, the DRM display's cursor window or a layer of the display's own (`pkdev_layer`, `tools/pklayer.h`) | 4 |
| The drawing for the tutorial and Controls | `src/device/<id>_model.c`, its art in `src/tourdevice.c` | 5 |
| The site's 3D model | `tools/build-<id>-model.py` (the Pixel 2's, the Smart Pro's and the Smart Pro S's are in `design/tools/`) → `design/handhelds/models/<id>.glb` and its pictures | 5 |
| The site and the README | `site/devices.json`, `README.md` | 9 |
| The installer | one row of `DEVICES` in `installer/src-tauri/src/cards.rs`, and its copy in `installer/ui/app.js` | 8 |
| Its page | `docs/devices/<id>.md` | all |
| What it has, feature by feature | [docs/feature-matrix.md](feature-matrix.md), written by `make feature-matrix` from the files above | all |

The Smart Pro's `<backend>` and `<port>` are `brick`: a handheld whose board
is another's says so in its `_build.c` and runs that one's files.

## The rule for device code

Everything that is one handheld's lives in that handheld's own files, behind
the shared hooks (`plat_*` in `src/platform.h`, `diatom_port_*` in
`diatom/include/diatom_port.h`). Shared code asks the profile what the
handheld has (`plat_profile()`, `plat_has_rumble()`) and the platform what
it is doing. It never asks which handheld it is: no `if` on a device's name
in `src/` outside `src/device/`, in plastron's shared packages or in
`sd/zyperos/`. `make check-devices` runs `tools/devices-lint.py`, which
fails on that.

Where a new handheld needs something no profile field or hook says yet (a
lid that closes, a second screen, a shape of screen not seen before), add
the field or the hook, give every existing profile its value, and use it
from shared code by what it is, never by the device. Say so in the pull
request.

## Pick the device to copy

Copy the handheld closest to yours, part by part. The board (boot loader,
kernel, device tree) and the platform layer (display, GPU, sound, power)
may come from different ones.

| Your handheld | Its board, from | Its platform layer and Diatom port, from |
|---|---|---|
| Rockchip RK3326 on a mainline kernel (ROCKNIX's) | `r36s` or `g350` (the Pixel 2's system and boot loader, their own kernel fragment, device trees and boot partition) | `src/device/r36s.c` or `g350.c`, and the Diatom port of the same name: each sets the `RK_*` switches and includes the Pixel 2's file |
| Allwinner H700 on a mainline kernel (ROCKNIX's H700 patches) | `rg35xxsp` (its own kernel config, patches and device trees, mainline U-Boot, an initramfs) | `src/device/rg35xxsp.c`, a platform file of its own on the Pixel 2's display and input path, and `diatom/port/rg35xxsp.c`, which sets the `RK_*` switches and includes the Pixel 2's file |
| Allwinner A133 or A133P on Allwinner's 4.9 kernel, PowerVR GPU | `smartpro` (the Brick's files with its own device tree, boot loader and panel) | `brick` (the Smart Pro runs the Brick's files: `ZYDEV_BACKEND = brick`) |
| Allwinner A523 on Allwinner's 5.15 BSP, its display on DRM/KMS, ARM's Mali driver | `smartpros` (its own board: the BSP kernel and device tree, mainline U-Boot with the A523's BL31, the Brick's card layout and post scripts) | `src/device/smartpros.c` and `diatom/port/smartpros.c`: each sets the Pixel 2's file's switches by feature (`RK_BATTERY`, `RK_FN_SW`, `RK_WIFI_CHIP`, `RK_POWER`, `RK_CPUFREQ2`, ...) and includes it; the motor is whichever input device rumbles, the pad's own first |
| Another chip on a mainline kernel with DRM/KMS and Panfrost | a new board, laid out as `rg35xxsp` is (a defconfig, a kernel config and fragment, the device tree, `boot-slot.cmd`, `genimage.cfg`, `post-image.sh`), with the chip's own U-Boot | the Pixel 2's display, GPU and input path (KMS, GBM, EGL, evdev) fits; its sound, backlight and battery are the RK817's, so a new `src/device/<id>.c` that copies what fits is cleaner than `#include "pixel2.c"` with new switches, as `rg35xxsp.c` is |

A switch inside a platform file names a feature (`RK_JACK`, `RK_STICKS`,
`RK_DMC`), never a device. That keeps the file shared and the rule above
true.

## 1. Boot, display, input

Goal: the card starts, the screen shows the launcher, every key reaches it.

**The image.** plastron builds it with Buildroot in Docker
([plastron/README.md](../plastron/README.md)). Copy the closest board:

- `plastron/buildroot/board/<board>/`: `genimage.cfg` (the card's
  partitions), `boot-prelude.cmd` and `boot-slots.cmd` (or the Brick's
  `boot-slot.cmd`: the start, and System Update's two system slots, A and
  B, which `board/zyperos/post-image-slots.sh` lays out for every
  handheld), `post-image.sh`, the kernel fragment (`linux-<id>.fragment`)
  or the kernel's patches, `dts/` (the device tree), and
  `rootfs-overlay/etc/default/*` for the board's own defaults (the data
  partition and its repair, the USB role and gadget, the jack, the lights'
  `gauge`, the charger the power-off watches (`lastoff`), the crash log,
  zram, the second card). A board names its own `.userdata/<id>` folder and
  boot label in `crashlog` and `datapart`: the shared ones in
  `board/zyperos` name the Pixel 2's.
- `plastron/buildroot/configs/<id>_defconfig`, with
  `BR2_PLASTRON_DEVICE="<id>"`.
- Its flavor file, `plastron/buildroot/board/<board>/<id>.flavor`: plain
  `KEY=value` lines that `plastron/scripts/flavor.sh` reads and explains
  (`DEVICE=<id>`, `NAME`, `SOC`, `DEFCONFIG=<id>_defconfig`, `FRAGMENTS`,
  `OUTPUT=/work/output-<id>`). The shared scripts (`build.sh`,
  `release.sh`, `third-party.py`, the kernel scripts) read it and name no
  device; what is one chip's is keyed on `SOC`. `make -C plastron` builds
  it with `FLAVOR=<id>`. Add a target in `plastron/Makefile`, as `r36s` has.
- The boot animation's facts in the defconfig, or in the board's fragment
  when the splash comes from one, as on the R36S (`BR2_PACKAGE_SPLASH_FB`,
  `_FRAMES`, `_FRAMES_LIGHT`, `_PICTURES`, `_SLOW`;
  `package/splash/Config.in` says each). The Pixel 2's are the defaults.
  `plastron/scripts/make-splash-frames.py` makes the frames from the boot
  video for a panel's size and turn, and they are committed in
  `package/splash/`.
- The boot partition's FAT label, at most 11 capitals (`R36SBOOT`,
  `SMARTBOOT`): the profile's `boot_label` and the installer read it.

The first build takes hours (the whole toolchain).

**OpenGL for ports.** On Mesa (the Pixel 2's system, `package/mesa3d-px2`: the
Pixel 2, the R36S, the G350, the RG35XX SP), the image has OpenGL ES 1.1,
OpenGL ES 2.0 to 3.1 and desktop OpenGL, all through EGL, with no X11:
libglvnd's `libEGL`, `libGLES*` and `libOpenGL.so.0` in front of Mesa
(`BR2_PACKAGE_LIBGLVND=y` in the defconfig), so a port that asks SDL for a
desktop OpenGL context gets one. There is no `libGL.so.1`: libglvnd builds it
only with GLX, which needs X11, and SDL loads `libOpenGL.so.0` when
`libGL.so.1` is not there; a port that links `libGL.so.1` itself brings its
own (PortMaster's ports bring gl4es). A handheld on a closed GPU driver (the
Brick's and the Smart Pro's PowerVR, the Smart Pro S's Mali-G57) has that
driver's OpenGL ES alone and no desktop OpenGL, so a port that needs desktop
GL and brings no gl4es does not start there. A new Mesa board sets the same
option, and `make check-portlibs` holds its config to
`board/px2/ports-libs.txt`.

A port that brings gl4es keeps it, Mesa or not, unless
`res/portmaster/libgl_ZyperOS.txt` names its folder: those use Mesa's own
desktop OpenGL, which costs the GPU less. A handheld says it has desktop
OpenGL with `PM_DESKTOP_GL=1` in its `sd/<id>/portmaster.txt`. A port goes
on the list once it was played both ways on a handheld; `make check-pmlibgl`
runs the file for each handheld.

**Ports' other needs.** `board/zyperos/ports-libs.txt` lists the libraries
ports load from the system, and a board adds its GPU's in its own
`ports-libs.txt` (the Pixel 2's and the Smart Pro S's). In `device.sh`,
`HAS_PORT_STILL` holds the loading screen until a port draws (plastron's
`splash --still`, which the Brick's framebuffer splash lacks), and
`HAS_PORT_TURN` turns a port onto a panel mounted turned (SDL's kmsdrm
rotation, `board/zyperos/patches/sdl2/`). A chip that runs 32-bit programs
can carry the armhf libraries PortMaster's 32-bit ports need, as the
RK3326 images do: `zyperos/ports-lib32.config` among the flavor's
`FRAGMENTS` and `lib/ld-linux-armhf.so.3` in its `IMAGE_NEEDS`.
`configs/lib32_defconfig` builds them (`make -C plastron lib32` alone), and
`board/zyperos/ports-libs-armhf.txt` lists them.

**The build.** `src/device/<id>_build.c` (`src/device/build.h`) says the
architecture, the platform layer and Diatom port it runs, the card's
partition table and numbers, and the helpers its payload carries. Start with
`DEV_HELPER_UPDATE` and add the rest when each is tried on one: the
R36S's first card carried Home and System Update only. `build.h` says what
each helper is: ports (portkeys, PortMaster), Home, Player 2, a Bluetooth
headset's buttons and sound, your PICO-8's shader and border, and the Smart
Pro's two serial halves as one gamepad (`tools/sppad.c`).

**The list.** Add the id to `config/handhelds`, the one list of the
handhelds in the tree, then `make device-files`: it writes
`src/device/handhelds.h` (the C lists' X-macro) and `config/device/<id>.*`.
Nothing else lists it by hand: the Makefile, `src/profile.c`, the
generator, `check-device-compile` and the shot checks all read it.
`make check-devicegen` fails while a profile, a build, a card folder or a
`config/device` file disagrees with the list. A handheld listed there has
its build and its profile (step 2) both, so the first pull request carries
the two.

A handheld that is another's board with another panel (the R36S Plus: the
R36S with a 720x720 screen) has no image of its own. Its line names the
image that carries it, `r36splus r36s`: it has its profile, and no build,
card folder or `config/device` files. The image's build links its profile,
the shots and the checks wear it as any other, and `make device-files`
writes it into `ZY_HANDHELDS` but not `ZY_IMAGES`.

The card tells the boot which handheld it is, and the boot puts
`zyperos.handheld=<id>` on the kernel's line, which the launcher wears
(`src/profile.c`). On the R36S's card it is a line in `r36s-boot.txt`
(`zy_handheld=<id>`, or the Plus's panel, `zy_panel=plus`). On the Brick's
card it is `zy_handheld=<id>` in `brick-boot.txt`, the only line its boot
takes from that file; a handheld there whose board needs its own device
tree has it in each slot beside `brick.dtb`, as `<id>.dtb`, which System
Update's system pack carries with the rest, and a slot without it boots as
the Brick (`make check-brick-carried`). ZyperOS Installer writes the line.

**A handheld with more than one panel.** Where nothing on the unit tells its
panels apart, the boot script reads a `zy_panel=` line from a file at the top
of the boot partition (`g350-boot.txt`, `rg35xxsp-boot.txt`,
`r36s-boot.txt`) and lays that panel's overlay over the tree
(`overlays/panel-N.dtbo`) or boots that panel's own tree (the RG35XX SP's
`rg35xxsp-v2panel.dtb`). ZyperOS Installer writes the line (step 8). An image
whose panels differ in size lists the extra ones in
`BR2_PACKAGE_SPLASH_PANELS`, so the splash plays the pictures for the mode
the panel came up in (`make check-splash-panel`). Where the mode itself tells
two boards apart (the R46H's V22, 640x480, beside its V20, 1024x768), the
profile's `panel_twin` names the other profile, worn when the panel comes up
(`plat_profile_panel`).

**The card's script.** `sd/<id>/device.sh` is sourced by
`sd/zyperos/launch.sh`: the card folder, the `HAS_*` switches for what is on
(`launch.sh` lists each at its top), and what differs on this handheld: the
functions `device_card`, `device_log`, `device_boot_mount`,
`device_boot_unmount`, `device_resident` and `device_radios`, and
`BACKLIGHT`, `WIFI_DOWN`, `OLD_USERDATA`, `EQ_SLAVE`, SDL's drivers and
`ZYPEROS_SDL_PAD` where they are needed. Copy the closest one and turn off
what is not tried.

**Flash Drive** (the image's `usbdrive`, `HAS_USBDRIVE=1`) has the Pixel 2's
facts built in. Another board states its own in
`plastron/buildroot/board/<id>/usbdrive.h` (its games partition, gadget,
panel turn, link owner and keys), as the R36S's and the G350's do.

**PortMaster's facts.** An image that runs ports has
`sd/<id>/portmaster.txt`, which PortMaster's `control.txt`
(`res/portmaster/control.txt`) sources: the handheld's name, screen and
sticks as its profile has them, and `PM_BOARD`, PortMaster's own name for
it where PortMaster's device list has one (`trimui-brick`, `r36s`), which
its GUI reads from `$HOME/.config/.DEVICE`. A handheld another's image
carries gets its own facts there, by the id the boot names
(`PM_HANDHELD`). `make check-pmdevice` holds each handheld's to its
profile.

**The keys.** `src/device/<id>_input.h` (`src/device/devinput.h`) is the
one table of the key codes and sticks the handheld sends, each mapped to a
logical button (`src/inmodel.h`). The launcher, Diatom
(`diatom/port/padmap.h`) and Home all read it. The codes come from
`evtest` on a real unit, or from its stock device tree until then; say which
in a comment. A handheld another's image carries sends its image's codes,
and new ones only for keys that image's handhelds lack (the Brick Pro's L3,
R3 and HOME), so Diatom and Home read one table for the image
(`<ID>_IMAGE_INPUT`). On the Brick's kernel, brick-pad takes each key's pin
and code from the handheld's own device tree (`make check-brick-pad`).

**The platform layer.** `src/device/<backend>.c` (and its `_hw.c`) is what
the launcher asks the handheld. Every hook in `src/platform.h`,
`src/device.h`, `src/usbpeer.h`, `src/usbport.h`, `src/hwreport.h` and
`src/stickcal.h` ends in one mark:

- `/* required */`: the platform file defines it (the display and its
  present, input, the levels, the backlight, the battery, the cable's
  address, the power key). About 27; nothing links without them.
- `/* optional: <default> */`: `src/platform_default.c` gives a weak
  default that says the handheld lacks the part, until the platform file
  defines its own. Add each when that part works.
- `/* shared: <file> */`: that file defines it for every handheld; a
  platform file never does.

Start with the required ones and add the rest part by part.
`make check-platform-hooks` finds each backend from `config/device/*.mk`
and fails on a required hook it lacks.

**Sticks to calibrate.** What reads the sticks is a file of its own,
`src/device/<name>_sticks.c`, which answers `plat_stick_gains` with a
reader (`src/stickcal.h`: here, measure, read, write, own); the build names
it (`sticks` in `src/device/<id>_build.c`, `ZYDEV_STICKS`). The R36S's is
`rocknix_sticks.c` (its joypad driver's gain files), the Smart Pro's
`sppad_sticks.c` (its pad program's socket). A handheld whose sticks read
the same way names that file; one of another kind adds its own. Nothing
shared changes: the Sticks row, the measure, Try It and the tutorial step
come with the reader (DESIGN.md 11.74). The profile's `stick_gains` says the
same, for the shots and desk mode. A pad that is not an input device of the
kernel's needs a program that makes one, as `tools/sppad.c` does for the
Smart Pros (`tools/sppad_<id>.c` has each one's facts). Checks: `make
check-stickcal`, `make check-platform-hooks`.

Checks: `make check-devicegen`, `make check-platform-hooks`, `make
check-plastron-flavors`, `make check-inmodel`, and on Linux `make
check-device-compile`. A first card is good when the screen, the keys
and the log come back (step 10).

### The kernel, its device tree and the radios

- **Config.** Never edit `board/px2/linux.config` by hand: change
  `linux-px2.config` (or `linux.config.rocknix`) and run `make kernel-config`
  in `plastron/` (`make check-kernel-config` fails a hand edit). An RK3326
  board lays `linux-<id>.fragment` over it, as `r36s` and `g350` do; a board
  of another chip brings its own config, as `rg35xxsp` does.
- **Patches** go in `board/<board>/patches/linux/` for a mainline kernel, and
  in `board/<board>/linux/patches/` for Allwinner's.
- **Device tree.** A mainline kernel builds a board's `dts/` only once
  `plastron/buildroot/external.mk` copies it in: add a hook as
  `R36S_LINUX_ADD_DTS` and `G350_LINUX_ADD_DTS` do, keyed on the tree's name
  in `BR2_LINUX_KERNEL_INTREE_DTS_NAME`. Allwinner's kernels take theirs in
  their own scripts (`plastron/scripts/build-brick-kernel.sh`,
  `build-smartpros-kernel.sh`).
- **Wi-Fi and Bluetooth.** The profile's `wifi` and `bluetooth` say what the
  handheld has; the image brings it up. Where the kernel has the driver, turn
  it on in the config, with its firmware (the RG35XX SP's RTL8821CS, in
  `linux-rg35xxsp.fragment`). Otherwise the driver and the firmware are
  plastron packages (`xr829-firmware` with `brick-kmods`, `aic8800-firmware`
  with `smartpros-kmods`, `rk915`, and `aic8800` for USB adapters). The
  board's `etc/init.d/wpa_supplicant` starts the radio: the boards on the
  Pixel 2's overlay share its script, and the Brick and the Smart Pro S have
  their own, with `etc/init.d/bluetooth`.

### The boot loader

Each card starts with a U-Boot built once and committed in
`board/<board>/bootloader/`, from the patches in `board/<board>/u-boot/`
(`make bootloader` in `plastron/` for the Pixel 2's, which the R36S and the
G350 use; `make brick-bootloader`, `smartpro-bootloader`,
`smartpros-bootloader` and `rg35xxsp-bootloader` for the rest). Then it runs
`boot.scr`: the board's `boot-prelude.cmd` (load addresses, the device tree,
the kernel's line) before its slot script. A port decides each of these:

- **No wait for a key** (`CONFIG_BOOTDELAY` in `px2.config` and the RG35XX
  SP's fragment) and no drivers it never uses.
- **The kernel at a 2 MiB-aligned address**, or `booti` moves it first
  (`board/px2/boot-prelude.cmd`).
- **Caches on early** (the Pixel 2's patch 0002, the Brick's 0007, the Smart
  Pro S's 0003).
- **The watchdog** started before the kernel where the chip allows it
  (`px2.config`; step 4), and a reset of the chip's that also restarts the
  power chip where the card cannot be read without it (the Pixel 2's patch
  0006, `zypmicrst`).
- **The power key and the radios.** How long a press turns it on (the Brick's
  patch 0008 makes it a tap), and a Wi-Fi chip left unpowered, as the stock
  loader leaves it (0013).
- **A charger plugged into a handheld that is off.** Either the loader powers
  it off again (the RG35XX SP's patch 0002), or it boots and puts `zycharge=1`
  on the kernel's line (the Pixel 2's patch 0005; the Brick's 0012, with its
  `boot-prelude.cmd` and `boot-slot.cmd`), which the splash and the launcher's
  charging screen read (`src/powerscreens.c`, `charge_boot`). For a charger
  that comes during a power-off, plastron's `lastoff` restarts the handheld
  (`etc/default/lastoff`'s `ONLINE`) and `device.sh` says `HAS_OFF_PENDING=1`.

### The start's time

A first card needs none of this; a release should start as fast as its
handheld can. Measure on a unit, one change at a time, over several restarts.

- **What to read.** U-Boot's bootstage record in
  `/proc/device-tree/bootstage` (the Pixel 2's patch 0003 adds marks; the
  R36S's and the G350's `device_bootstage` copies it into the log), the
  kernel's lines with their times in `.userdata/<id>/logs/zyperos.log`, and
  the launcher's `boot:` lines there, up to `boot: first frame`.
- **The order of the files in the image.** The squashfs root holds the boot's
  files first, so they come off the card in a few large reads
  (`plastron/buildroot/external.mk`). A board with `usbrole` gets the list
  made from `board/px2/boot-order.txt` and the libraries each program loads
  (`board/zyperos/boot-sort.sh`), and the build stops on a path the list
  names that the image lacks. The Brick's kind, with `brick-rootswitch`,
  takes `board/brick/squashfs-sort.txt`, written by hand. A board with
  neither gets no order, and nothing says so.
- **Read-ahead.** `board/px2/boot-read.sh` reads the same list in the
  background from the start's first moment. It is on for the Pixel 2 alone,
  where it was measured; a port turns it on only once measured on it.
- **The initramfs.** The RK3326 boards' kernel mounts the root itself. The
  Brick's, the Smart Pros' and the RG35XX SP's start through one program,
  rootswitch (`package/brick-rootswitch`, `package/rg35xxsp-rootswitch`):
  `post-image.sh` packs `initramfs.cpio.gz`, and the flavor's `SYSTEM_BOOT`
  names it beside the kernel.
- **The kernel's form.** Ship it LZ4-compressed only where the loader unpacks
  it faster than it reads the plain file: the Brick's decoder needed its patch
  0010 for that. `SYSTEM_BOOT` or `SYSTEM_BOOT_LZ4` in the flavor carries the
  form in System Update. A `SYSTEM_BOOT_LZ4` kernel goes into a slot only
  where the running loader declares `/chosen/zyperos,fast-lz4` (the Pixel 2's
  patch 0008): System Update never writes the loader
  ([updates.md](updates.md), "The kernel's form").

## 2. The device profile

`src/device/<id>_profile.c` (`src/device/profile.h`) is plain data: facts,
never guesses, each with where it came from.

- **Name:** `name` as people call it, `short_name` as one handheld names
  another and About's thanks name its kernel ("The G350 kernel": it fits
  beside the maker in every language, where a long full name does not),
  `kernel` who made that kernel.
- **Folders:** `userdata` (the id) and `boot_label`.
- **Screen:** the panel's pixels as it scans, its `turn`, the lit area in
  millimetres, the aspect. The canvas follows from it (`src/canvasfit.h`):
  at least 1024 x 768, wider on a wider shape and taller on a narrower one,
  1368 x 768 on 16:9, 1024 x 1024 on 1:1, any shape from 1:1 to 2:1
  (`check-devices` takes what the canvas takes; DESIGN.md 2 says where a
  screen puts the added room); and taller at its shape where the lit height
  is more than the R36S's 52.5 mm, so a unit is never larger on the glass
  than the R36S's (1624 x 912 on the Smart Pro's 61.8 mm 16:9). So the lit
  height is measured, not guessed: it sets the size of every letter. The
  aspect must be the panel's own shape: Diatom and portkeys know only the
  panel, and make the same canvas from it and the same lit height (the
  launcher sends Diatom its profile's with each game, RUN `panel_h_um=`;
  portkeys wears the profile the boot names; `src/canvasfit.h`, which the
  launcher's copy onto the panel, Diatom's level bar, On-Screen Stats and
  notices, and portkeys all take their place and scale from;
  `check-canvasfit` holds each profile to it and gives each its row). Its
  lit width over its canvas's width is how big a unit is on the glass:
  `check-devices` prints it for every handheld and fails one under the GKD
  Pixel 2's, 48.8 mm over 1024 units (0.0477 mm), the smallest screen
  ZyperOS ships, and its lit height over its canvas's height over the
  R36S's, 52.5 mm over 768 units (0.0684 mm); see Known gaps.
- **Buttons as printed** (`dev_button`): every control once, its label as
  the case prints it ("FN" where the R36S's MENU says FN), its cap (round,
  pill, rocker, d-pad, shoulder, stick) and its mark (DESIGN.md 11.9). A
  vendor's logo is never a mark: the key is then its word, as the Brick's
  MENU. A handheld with no MENU key prints none: the player's MENU Button
  is MENU there (src/menubutton.h: R3 first where it prints the stick, else
  SELECT held), which the launcher, Diatom, portkeys and Home read, and the
  buttons it prints decide what MENU Button offers (`make check-menubutton`).
- **Chords** (`dev_chords`): how brightness is changed (keys of its own,
  or MENU with a volume key), MENU seen when let go, Home on MENU+START, the
  battery's lights on L2+R2, a left stick that moves as the d-pad.
- **Input:** `.input = <ID>_INPUT`, and `sdl_pad` for PICO-8 where known.
- **What it has:** Bluetooth, Wi-Fi (none, adapter, built in), GPU shaders
  and GPU cores, one speaker or two, an FN switch, rumble, Screen Colors,
  Player 2 and the Link Cable. A feature is on when it was tried on one, not
  before; and a feature that is off with no hardware reason is work to
  finish, so its comment says what it waits for.
- **Power:** `thermal_zones` by the device tree's names, `batt_empty_mv`,
  `pwron`, the power chip that keeps how long POWER is held to turn the
  handheld on (section 4), and `throttle`, the trip of those zones that the
  tree's cooling maps hang on, its degrees and Slow Down At's default
  (`DEV_THROTTLE_PX30(85)` on an RK3326, whose trees all take px30.dtsi's
  zones), which MENU > System > Slow Down At moves 5 or 10 C up; leave it out
  (no row) where the tree's trips are other.
- **Card slots:** `card_slots`, 1, or 2 where a second microSD slot holds
  games beside the system card, and then `slot2_name`, the second slot's
  name as the case prints it ("TF2"). A second slot also needs its image's
  side: plastron's `cardslot` in its defconfig (it selects fsck.fat and
  e2fsck) and `etc/default/cardslot` in its board's overlay, naming the
  slot's disk as the device tree's mmc alias fixes it (`DISK=mmcblk1`), the
  same `SLOT=` and `CHECK_LOG=` on the system card
  (`plastron/buildroot/package/cardslot/src/cardslot.h`). A handheld that
  another's image carries states its own slots in its profile.
  `make check-cardslot-image` holds the two sides to each other.
- **The USB port's 5 V out:** `usb_5v`, the regulator its tree gives the
  USB controller as `vbus-supply`, by its `regulator-name` ("otg_switch",
  "vcc_host", "axp2202-drivevbus"); `NULL` where the tree has none.
- **The USB port's policy:** `usb_shared_port` where one port serves the
  computer and accessories, and `usb_port` where the port is not a device
  first (`host_default`, `udc_peer`, `host_demand`, `cable_hint`;
  `src/usbport.h` says each). The board's side is `etc/default/usbrole`
  (`ROLE=host`, `device` or `demand`, or none to follow the ID pin; `SUPPLY`,
  `PIN`, `LINK_GADGET`) and `etc/default/usbgadget` (`PRODUCT`, `USERDATA`).
  A cable that needs code of its own has it beside the platform layer
  (`src/device/rg35xxsp_usb.c`, `brick_cablenet.c`).
- **The FN switch:** `fn_switch`, and `fn_switch_job`, its job on a new card
  (`FNS_MUTE` where the switch always muted, `FNS_NOTHING` where it did
  nothing). The platform layer reads its position (`plat_fn_switch`); what
  each job does is shared (`src/fnswitch.h`, `make check-fnswitch`).
- **The lights:** `side_lights`, the parts of MENU > LED Lights they can
  show; `rgb_lights` and `light_zones` for RGB LEDs; `one_light` for one LED
  of two colors. The board's side is `etc/default/gauge` (`FRAME`,
  `FRAME_LEDS`, `FRAME_LIGHTS`, `FRAME_LEVELS`, `FRAME_ZONES` or
  `ONE_LIGHT`), and for RGB a kernel patch that takes a whole frame (the
  Brick's 0046). `make check-rgb-lights`.
- **Core options:** `coreopts`, the core defaults measured on its GPU and
  motor, in `src/device/<backend>_coreopts.c` (the Pixel 2's are linked on
  every device).
- **GPIO lines:** `.gpio` and `.n_gpio`, from a table in
  `src/device/<id>_gpio.h` (`src/device/devgpio.h`): every line the device
  tree names, a line each with its global number, its pin as the SoC's
  manual names it, its name in the tree, its group (keys, power, lights,
  other), in or out, active low, its pull, the node that owns it, and for a
  key the control it sends. A handheld on another's tree takes that one's
  table, as the R36S Plus takes the R36S's. Each line says which tree file
  it is read from.
- **Model:** `.model = &td_model_<id>`, or `NULL` until step 5.

**Developer Tools** (MENU > About, with Developer Mode on; DESIGN.md 11.80)
reads all of it, and adds nothing of its own: Buttons and Input's test
takes the buttons as printed, their codes from `.input` and the sticks'
calibration; GPIO takes the table above and the kernel's own list
(debugfs, mounted read only for the page); Power and USB takes
`thermal_zones`, `usb_5v` and `/sys/class/power_supply`; Clocks reads
cpufreq and every devfreq device the kernel has; Glyphs and 3D Model take
the buttons and `.model`. A port gives the facts in the profile and the
kernel's drivers; no page has a device's name in it.

With its id in `config/handhelds` (step 1), the host build links it,
`--device <id>` wears it and every check that poses each handheld takes
it. A check that holds each handheld to its own answers fails a handheld
with none, never passes it unlooked at: give it its row in
`tools/devices-check.c`'s `FACTS` (its function, as each handheld there
has), in `tools/zyhome-check.c`'s `FACTS` (its MENU and START codes, where
its payload carries zyhome), and in `tools/shotvideo-check.c`'s cases (its
canvas and panel, under the present code its platform layer runs). Look at
it on the computer:

    build-native/zyperos --shot /tmp/tour.png --device <id> --tour menu 2000

**The Shader list's pictures.** The in-game menu's Shader and Strength
lists show a scene through each filter at the panel's own pixels, read
from `res/shaderdemo/<W>x<H>/`, where W x H is the panel as the launcher
reads it (`dmode_surface`: the profile's panel, turned, which is Diatom's
surface too). A panel no handheld had before needs its own set, or the
list shows a black picture: add its row to `DEV` in `tools/shaderdemo.c`
(the 4:3 picture on the panel, the close-up at its pixels, Sharp-Shimmerless
on the CPU or the GPU as its Diatom port draws it), set `.shaderdemo =
"<W>x<H>"` in `src/device/<id>_build.c` (none carries 1024x768) and run
`make device-files`, then `make shaderdemo`, look at them, and
`python3 tools/shaderdemo-check.py --write`. Look at the list on the
computer:

    python3 tools/i18n-shots.py --lang en --device <id> --keep /tmp/shots gamemenu-shader-list-crt

Checks: `make check-devices`, `make check-cardslot-image`, `make check-inmodel`, `make check-shaderdemo`
(it fails on a listed handheld whose panel has no set, or whose build
carries another panel's).

## 3. Diatom

`diatom/port/<port>.c` is Diatom's side of the handheld: the
`diatom_port_*` functions in `diatom/include/diatom_port.h`. They are the
picture (`present`, the GPU path, the planes, the overlay and the border),
the sound (`audio_write`, `audio_set`, mute), the keys and sticks
(`input_poll`, `input_state`, `input_axes`, and `input_lstick`, the left
stick with the launcher's own dead middle out, for Left Stick as D-pad),
rumble, the volume and brightness bar (`level_*`), the power and clock
(`power`, `fast_clock`) and the low battery. A port on another's board is
that one's file with its own keys, as `diatom/port/r36s.c` is. Its libraries and extra sources go
in `diatom/port/<port>.mk` (a port on another's hardware includes that
one's, as `r36s.mk` includes `pixel2.mk`); `diatom/Makefile` names no
port. Add the port's line to `check-device-compile`'s Diatom part.

None of the functions has a default: a port that includes no other port's
file defines them all. The header says what one with no use for a function
does (a no-op, 0 or false), and `diatom_port_init` fills `caps` with what the
port has: the surface, the sound's rate and buffer, a GPU for a core's
frames, a motor and the panel's refresh.

Checks: Diatom's own (`make -C diatom check`), `make
check-device-compile` on Linux, and there `make check-diatom-ports`, which
holds the power ceilings, thermal zones and sound controls of the ports it
lists to their own handheld's.

## 4. Audio, power, battery, charging

These live in the platform layer, `src/device/<backend>.c`, with the
numbers in `src/device/<backend>_levels.h` (the Pixel 2's and the Brick's
say how each was found):

- **Volume:** which mixer control, the window the 21 positions span for the
  speaker and the headphones (set by ear on a unit, a game playing), the
  boost cells past the top (the profile's `boost_vol_cells` where the speaker
  takes fewer than six, as the R36S's takes four), and how the jack is read,
  if it is.
- **Sound's routing on the image:** the board's `etc/asound.conf` (the mix
  into the codec, and a USB DAC's), `etc/default/jackswitch` where the output
  is held rather than following the jack, `ALSA_CONFIG_PATH` in `device.sh`
  where alsa-lib's config is elsewhere, and `EQ_SLAVE` and `EQ_SLAVE_USB`
  there so the equalizer (`package/zyperos-eq`, `sd/zyperos/eq-port.sh`)
  reaches a port's sound: unset, a port plays without it.
- **Brightness:** the backlight's rungs and the boost over the top (a
  gamma table where the display has one, as the R36S's tree adds). A new
  card starts at `src/brightseed.h`'s rung; where the kernel leaves the
  backlight at 0, `BR2_PACKAGE_SPLASH_FIRST_BRIGHT` is that rung's value,
  which the splash lights the panel at (`make check-splashbright`).
- **Screen Colors and Night Mode:** `screen_colors` where the display engine
  has a gamma table (the Pixel 2's VOP, the Brick's TCON), and
  `plat_screen_colors` and `plat_night` in the platform layer.
- **Battery:** the fuel gauge or the PMIC's level, the empty voltage under
  load, charging from the charger's own state, and `no_charge_limit` where
  the battery also charges through a charger the system cannot stop (the
  R36S's DC port).
- **Rumble:** the profile's `rumble`. The motor is the pad's own force
  feedback (`diatom/port/rumble_evdev.c`) or a GPIO run as a duty cycle
  (`diatom/port/brick_motor.h`); one that only some owners have is a device
  tree overlay (`board-motor.dts`) and `plat_motor_found`.
- **Heat:** the profile's `thermal_zones`. Zyper says Getting hot at 85 C
  (`src/heat.h`): read the device tree's trips beside it. On Allwinner's
  kernels the crash log also reads why the power chip turned it on and off
  (the `PMIC_*` keys in `etc/default/crashlog`).
- **Charging while off, the charge limit, the side lights:** plastron's
  `gauge` and `lastoff` packages, with the board's defaults in
  `rootfs-overlay/etc/default/`.
- **The log pack's report:** `src/device/<backend>_hw.c`, `plat_hw_facts`.
- **Hardware Check** (Developer Tools): the motor's buzz is Rumble's own
  (`plat_rumble_buzz`), and the lights' walk goes through the LED class
  (`/sys/class/leds`); a handheld whose LEDs have a power line of their own
  that its kernel leaves off defines `plat_lights_power`, as the Brick's
  `src/device/brick_hw.c` does for PD11. The other handhelds need nothing:
  its default says the lights are powered.
- **POWER, to turn it on:** a handheld that is off is started by its power
  chip, which waits for POWER to be down for a time of its own and keeps
  that time for as long as it has a battery. ZyperOS sets the chip's
  shortest at every start, for the next one, and **MENU > Power Button >
  Turn On** gives the chip's longer times back (`src/pwron.h`). The
  profile's `.pwron` names the chip, from `src/device/pwron_chips.h`: the
  RK817's (0xF7, bit 7: 500 ms or 100 ms) and the AXP717's, which
  Allwinner's kernels call AXP2202 (0x26, bits 1:0: 128 ms, 512 ms, 1 s,
  2 s). A handheld with one of those needs:
  - the line in its profile;
  - a kernel with the I2C bus's device file (`CONFIG_I2C_CHARDEV`): the
    register is read and written there, beside the kernel's own driver for
    the chip, as no kernel here has a file for this time;
  - the chip's kernel device named with one of the entry's words
    (`cat /sys/bus/i2c/devices/*/name` on a unit), at the entry's address.

  A handheld on another chip adds an entry, from the chip's datasheet: the
  register, the time's bits in it, and each time with its bits, the
  shortest first, with its case in `tools/pwron-check.c`. Try it on a unit
  before the profile names it: read the register (`i2cget -f -y <bus>
  <address> <register>`), write the shortest time's bits with the others
  as read, turn the handheld off, and start it with a press. Without
  `.pwron`, or where the chip is not reached, the page has no Turn On row
  and the chip keeps the time it came with.
  Under Allwinner's kernels the key's own driver sets the time too, at its
  probe, from the device tree's `pmu_powkey_on_time` (the stock kernels
  take 512 as one second); ZyperOS writes after it at every start, so the
  time in force is ZyperOS's. A boot loader may set it as well, as the
  Brick's does (`board/brick/u-boot/patches/0008`).
- **The hardware watchdog:** a freeze with no panic must end in a restart,
  not a screen frozen until POWER is held. Every handheld's image pets its
  chip's watchdog with plastron's `hwdog` (`plastron/buildroot/package/hwdog`),
  which stops petting when the launcher's heartbeat has not changed for
  150 s (`src/wdog.h` writes it). The image needs:
  - `BR2_PACKAGE_HWDOG=y` in its Buildroot config;
  - in its `etc/inittab`, `hwdog -b` on a sysinit line and `hwdog` on a
    respawn line, with the same `-n FILE:OFFSET` if it keeps a note. A note
    under `/sys` needs the line after `mount -a`. Nothing else in the
    image's `etc/` writes `/dev/watchdog`;
  - a kernel with `CONFIG_WATCHDOG` and the SoC's driver built in
    (`SUNXI_WATCHDOG` for the A133 and the H700, `AW_WATCHDOG` for the A523,
    `DW_WATCHDOG` for the RK3326), and no `CONFIG_WATCHDOG_NOWAYOUT`, so a
    shutdown can stop it. `tools/hwdog-devices-check.sh` has a rule for each
    of those chips and fails one without: a new chip adds its own;
  - a device tree that has the watchdog on. The A133's tree carries the
    node, on. `px30.dtsi` has it off, so an RK3326 board's tree turns
    `&wdt` on, and so does the A523's board tree.

  The chips differ. On the RK3326, U-Boot starts the watchdog and the
  kernel pets it until `hwdog` opens it (60 s at most,
  `watchdog.open_timeout` in `boot-prelude.cmd`). On the A133, the BSP's
  `sunxi_wdt` starts it at its probe with 16 s and the kernel never pets
  it, so `hwdog` runs right after init's mounts and keeps the device's own
  timeout. The A133's RAM keeps nothing across the watchdog's reset, so
  `hwdog -n` keeps a short note of how the session ended in the RTC's
  general-purpose registers (kernel patch 0058, Linux's NVMEM provider for
  them), and says it in the kernel's log at the next start. The A523's driver
  starts it at its probe too, and its image keeps no note. The tests are in
  [docs/building.md](building.md), "A freeze, and the watchdogs".
- **Volume, brightness and battery over a port:** `tools/pkdev_<backend>.c`
  drives them as the launcher does, by `tools/pkdev.h`: `pkdev_volume`,
  `pkdev_brightness` and its ladder, `pkdev_battery`, and
  `pkdev_switch_mutes` for the FN switch's job.
- **The overlay over a port** (the volume bar, the notices, the low-battery
  disc, On-Screen Stats): portkeys (`tools/pkdev_<backend>.c`) puts it up
  over a running port without touching the port's display. Where the display
  is DRM's and the port holds its master (the Pixel 2, the R36S, the G350),
  it goes on the DRM display's cursor window, and `pkdev_layer` is `NULL`.
  Where the panel is a framebuffer no program is master of, `pkdev_layer`
  gives a layer of the display's own. The Brick, the Brick Pro and the Smart
  Pro have no DRM display (`/dev/dri/card0` is the GPU alone): their panel is
  Allwinner's disp2 engine, whose fb0 is one layer that each program's
  display context pans. `tools/pklayer_sunxi.c` puts one picture on the
  engine's channel 2, layer 0, at zorder 8, in three uncached buffers of the
  CMA heap, and turns it off as the last thing up goes. It reads the panel's
  size from the engine and its turn from fb0's `rotate` as portkeys starts,
  so a handheld on the same engine needs nothing more than its profile; a
  turn or a panel shape it does not know gets no overlay. A handheld on
  another display engine adds a backend behind `tools/pklayer.h`'s
  `pklayer_ops`. `make check-pklayer` runs the backend against a stand-in
  `/dev/disp` for the Brick, the Brick Pro and the Smart Pro; add a new
  A133 handheld's profile and model files to `PKLAYER_PROFILES` in
  `mk/checks/check-pklayer.mk`, and its row to `A133` in
  `tools/pklayer-check.c`.
- **Clocks and the governor:** `diatom_port_power` and
  `diatom_port_fast_clock` set the ceilings and floors of the CPU, the GPU and
  the memory from a table of the chip's own operating points
  (`diatom/port/port_power.h`); a port whose clocks are not measured has none.
  `plat_ram_idle` slows the memory on a still shelf, and `plat_sound_clocks`
  holds the clocks still while the launcher plays sound, where a change would
  be heard. The image picks the governor (the Pixel 2's `S01governor`:
  performance until the splash ends, then ondemand) and the CPU's ceiling for
  a first start's copy and a card's repair (`SETUP_CPU_MAX` in
  `etc/default/zyperos`, `CHECK_CPU_MAX` in `etc/default/datapart`); the ones
  in `board/zyperos` are the Pixel 2's. A memory clock that scales needs the
  kernel's DMC driver.

Every number comes from the handheld's stock firmware (its device tree, its
scripts, its kernel's driver) or from a measurement on a unit, said where it
is used. Copy the mechanism the stock firmware uses, as CONTRIBUTING.md
says.

Checks: `make check-battempty`, `make check-hwdog-devices`,
`make check-pklayer`, `make check-pwron`, `make check-devices`, and on
Linux `make check-device-compile`.

## 5. The 3D model and the drawing

There are two models of a handheld, and each wants calipers and photos of a
real one (the R36S's came from the maker's photos and iFixit's teardown;
`docs/devices/r36s.md`, "Measurements" and "Photos" say what to send).

**The launcher's drawing** (the tutorial beside its lessons, the Controls
tab, desk mode's window and the Simulator): `src/device/<id>_model.c`
(`src/device/td_model.h`). It holds each key's place on its face in
millimetres, the views the tutorial turns to, the kept boxes for its
textures, and `flat`, the handheld drawn flat for the two windows. Its body
is drawn by code in `src/tourdevice.c`, chosen by the model's `art`. The slab
art (a body of two blocks, `slab_draw`) draws the Brick, the Brick Pro, the
R36S, the R36S Plus, the G350, the RGB20S and the RG35XX SP, each with its
own measures (`SLAB_*`). The landscape art (`land_draw`) draws the Smart Pro
(the Smart Pro S wears its art), the R36H and the R46H (`LAND_*`). The Pixel 2
has its own. A handheld of one of those shapes adds its `td_art` name and
its measures; another shape needs an art of its own there. Then
`make handhelds` writes the Simulator's copy.

The kept boxes are how big each kept texture must be: the tutorial's, from
the screen's corner, and the Controls tab's, from the pose's middle
(`keep_tour` and `keep_tab`). The one camera is a mild perspective, so the
nearer side of a turning handheld grows past its flat drawing. Measure the
boxes on the built launcher, not by eye (the two checks below run it
headless, as `tools/tour-shot-check.py` shows):

    build-native/zyperos --shot box.png --theme light --device <id> --handheld-box tour
    build-native/zyperos --shot box.png --theme light --device <id> --handheld-box tab

`--handheld-box` (no word measures both) draws the handheld in every pose
and every frame of every turn, prints a `HANDHELD-BOX:` line for each pose
that leaves its box, and a count at the end. Make each box fit the reach
with a little to spare, until none is out. A box that is too small cuts the
figure off, on the handheld and on the host alike.

Checks: `make check-model` (every key once, the views, the kept boxes; add
the handheld's row in `tools/model-check.c`'s `FACTS`: one whose profile
has a model of its own and no row fails), `make check-simhandhelds`,
`make check-tour-shots` (its row in `tools/tour-shot-check.py`'s
`HANDHELD`, the sides its lessons' keys are lit on), and `make
check-keymap` for a button no handheld had before.

**The site's model:** `tools/build-<id>-model.py`, a Blender script (the
Pixel 2's and the Smart Pros' are in `design/tools/`), writes
`design/handhelds/models/<id>.glb` and its poster, thumb and music pictures
(`design/handhelds/models/README.md` says how the Pixel 2's was made and reviewed). The
site's hero picker reads `site/devices.json` (step 9) and puts that model
on the stage. `video/device/render-device.py` renders it for the videos.

## 6. Controls, tutorial chords, glyphs

Nothing here is written per handheld: the screens draw from the profile.

- **Glyphs** (DESIGN.md 11.9): a screen names a button by its id's name
  ("A", "SELECT", "L1") and the glyph is the one this handheld prints, from
  its `buttons` table. A chord is named by what it does
  (`dev_role_keys`), so each handheld says its own.
- **MENU > Controls and a game's Controls tab** (DESIGN.md 11.28):
  `src/controls.c`, drawn in this handheld's glyphs beside its drawing.
- **The tutorial** (DESIGN.md 11.10): every lesson answers from the input
  engine (`src/inengine.h`), with this handheld's chords and its MENU word.
- **Hotkeys** (DESIGN.md 11.61): the capture screens read the logical
  buttons.

Look at each on the computer with `--device <id>`, in both themes, and in
desk mode (`tools/desk run --device <id>`).

Checks: `make check-inmodel` (every code, stick, chord and lesson),
`make check-controls`, `make check-controls-shots`, `make
check-tour-chords`, `make check-capture-glyphs`, `make check-hotkeys`.

## 7. Strings and shots

A string must fit on every handheld it is drawn on. `tools/i18n-shots.py`
shoots every screen in every language as each handheld in
`config/handhelds`, and so do the other shot checks (`about-shot-check`,
`confirm-fit-check`, `capture-glyphs-check`, `tour-chords-check`,
`saver-place-check`, `tour-shot-check`'s Leave a Game): they read the
list through `tools/handhelds.py`, so a handheld is shot from the day it
is listed. The boot screen's checks (`tools/bootslow-check.c`,
`tools/bootword-check.py`) keep a row of facts a handheld (its frames,
their folder, turned or not) and fail on a listed handheld with none. A
line that
names the handheld's own key goes through the profile (`dev_menu_word`),
never a new string per device. A handheld with a new canvas (a 16:9 or a
square screen) needs its layouts looked at too: `--controls-fit` and the
shots say what is cut.

Checks: `make check-i18n-shots`, `make check-about-shots`, `make
check-confirm`. They are heavy: run them under a heavy slot
(`python3 tools/check-run.py check-i18n-shots`).

## 8. The installer

ZyperOS Installer ([installer/README.md](../installer/README.md)) knows
each handheld from one row of `DEVICES` in
`installer/src-tauri/src/cards.rs`: its id, its name as the profile says
it, its name in a sentence ("the R36S"), the line under its button, its
boot label, the variable that names a test image (`ZYPEROS_<ID>_IMAGE`),
where its card's boot loader starts (`boot_loader_at`: an update writes
from there through the root), whether its images list closed files
(`closed`), whether it runs ports, and its boards where a card differs by
board. Nothing else in the installer names a device. Add the row, and the
same words in `installer/ui/app.js`'s `DEVICES`, which draws the page's
device buttons. The tests hold the row to the profile's `name` and
`boot_label`, `boot_loader_at` to the u-boot offset in its board's
`genimage.cfg` (the plastron flavor whose `DEVICE` is its image's),
`closed` to its image's Buildroot config (one of plastron's packages it
builds writes a list in `/usr/share/zyperos/closed`), `ports` to
`ZYDEV_HELPERS` in `config/device/<id>.mk`, and the page's copy to the row.

A handheld another's image carries with a board of its own (the TrimUI
Brick Pro on the Brick's) has a row too, its `carried_by` that handheld's id:
its card is that image, written with `zy_handheld=<id>` in `brick-boot.txt`
(`installer/src-tauri/src/carried.rs`), and the installer offers it for an
image with its device tree (`a/<id>.dtb`) and refuses an older one. One on
an image whose boards are picked (the Powkiddy RGB20S on the R36S's) is that
image's board of the same id in its module (`r36s.rs`): its card gets that
board's lines, and an image with no overlays for them is refused. Each row
of that list goes on a handheld's line in `config/family-boards` too.

A handheld whose units come with one of a few panels has a row of them in
`installer/src-tauri/src/panels.rs`, named in its row's `panels`: the page
offers each, and the installer writes the `zy_panel=` line the boot script
reads. A handheld whose boards differ in a way the card must know (the R36S's
panels) has a module of its own for the choice, as
`installer/src-tauri/src/r36s.rs` is, named in its row's `boards`. The
installer offers a test device to everyone, with In testing under its
name, and writes its card only from an image file the tester picks, until a
release carries it. At that first release its id joins `config/devices` and
the `CARRIED` list in `app.js`.

ZyperOS Installer for Android ([android/README.md](../android/README.md)) has
no table of handhelds of its own. It reads
`android/app/src/main/assets/installer-data.json`, which
`tools/installer-data.py` writes from `config/handhelds`, `config/devices`,
the profiles (`name`, `boot_label`), `installer/ui/app.js`, plastron's
`usbdrive` and the desktop installer's tables in `installer/src-tauri/src/`
(`cards.rs`, `carried.rs`, `r36s.rs`, `panels.rs`, `home.rs`, `install.rs`,
`closed.rs`, `release.rs`). The desktop installer's tests hold the same file
to those tables. So after the row above, a new `config/handhelds` line or a
change to one of those tables, run `make installer-data` and commit the file;
never edit it by hand. A handheld that `config/devices` lists shows in the app
with no code change.

Checks: `make check-installer`, `make check-installer-data` (it fails when the
file is stale), and the Rust tests (`cargo test --locked` in
`installer/src-tauri`, which CI runs).

## 9. The site and the README

- `site/handhelds/<page>.html`: its page (`mk/blog.py` says each key, at
  "One page for each handheld"). Copy the one of the handheld closest to
  yours. `make check-blog` builds it and asks for its texts in every language
  (`site/i18n/`): we can help with those too.
- `site/og/<language>/<page>.jpg`: the picture a link to the page shows, in
  each language, which `tools/site-og.py` draws from the page and its poster.
- `site/devices.json`: one entry a handheld, with `"test": true` until a
  release carries it. Copy the R36S's: its name, size, color, model and
  pictures, captures, facts, what it is missing and why, and its own lines.
  `make check-site-devices` builds the site with made-up handhelds added
  and opens it in headless Chrome at a computer's and a phone's width.
- `README.md`: its line under the handhelds, saying plainly what works and
  what does not yet.
- `docs/guide.md`, `site/llms.txt` and a post of the blog: its name, and what
  its owner needs to know.
- `docs/devices/<id>.md`: its page, laid out as
  [docs/devices/r36s.md](devices/r36s.md) is: tried on a real unit (a
  table, part by part), what is done, which boards there are, the hardware
  with where each fact comes from, the boot loader, the kernel, a test card
  (building, flashing, what differs from a release, logs back), what is
  left in order, what to ask a tester, and what only a real unit can
  answer.

## 10. Release and test cards

**A test card** is one image built to test a change on one handheld:

    make -C plastron <id> DEV_KEYS=

It writes `plastron/out/<id>-sdcard.img`. Testers get it in the handheld's
Discord channel, with a short list of what changed, what to test and how
to write it (ZyperOS Installer, Image file). The maintainer publishes it as
a pre-release of its own; it is never a release. The card's log is in
`zyperos-setup.txt` on the boot partition and in `.userdata/<id>/logs/` on
the games partition; File Transfer's **Download logs** gets them too.

**A release** carries a handheld from the version a tester has passed it:
it joins `config/devices` then, never before, and stays. It needs its
`res/update/min-system-<id>` for System Update; in its flavor file
`RELEASE=1`, `SYSTEM_BOOT` for the boot files System Update's system pack
carries beside the kernel (and `SYSTEM_BOOT_LZ4` for the ones it carries
LZ4-compressed too, `docs/updates.md`, "The kernel's form"), and
`IMAGE_NEEDS` for the programs the image
must carry; a `board/<board>/release-sources.sh` that lists what is built
outside Buildroot (even nothing; `release.sh` refuses a released board
without one); and a `release-<id>` target in `plastron/Makefile`. Its board
also commits `third-party-packages.md`, the list of what its image carries:
`release.sh` makes it again from the build and stops on any difference
(`third-party.py` takes its name from the flavor's `NAME`). Add a
`third-party-<id>` target beside `third-party-r36s`, run it after a release
build and commit the list. A handheld that
needs closed files (the Brick's GPU and Wi-Fi) has them fetched by the
installer onto the player's card, never in the image or the release.

Checks: `make check-plastron-flavors`, `make check-release-devices`,
`make check-third-party-rows`.

## 11. The checks

Run the checks for what you changed (`make check-<name>`; each one's row is
in [docs/building.md](building.md)). For a new handheld:

| Check | What it holds |
|---|---|
| `check-port-complete` | every part of ["What a complete port has"](#what-a-complete-port-has) is there, and each row of the Board list says which handheld it is |
| `check-devices` | the profile whole, its own answers, no interface smaller than the Pixel 2's nor larger than the R36S's, and no device by name in shared code |
| `check-devicegen` | `config/device/<id>.*` is what its `_build.c` says, and `config/handhelds` agrees with every other list |
| `check-platform-hooks` | the platform layer defines every required hook |
| `check-plastron-flavors` | the flavor files agree with the configs |
| `check-device-compile` | every device file compiles (Linux, CI's `devices` job) |
| `check-inmodel` | every key, stick, chord and tutorial lesson |
| `check-model`, `check-simhandhelds` | the drawing and the Simulator's copy |
| `check-hwdog-devices` | its image pets the chip's watchdog with `hwdog`, and the kernel and device tree have the watchdog on |
| `check-kernel-config` | the Pixel 2's kernel config, the RK3326 boards' too, is what its sources make |
| `check-splash-panel`, `check-splashbright` | the splash's pictures for each panel the image runs, and its first backlight |
| `check-rgb-lights` | an RGB handheld's frame, levels and zones on its board |
| `check-third-party-rows` | its package list has a row for each package its defconfig turns on that another board's list names |
| `check-pklayer` | the overlay over a port on a display engine's own layer (the A133 handhelds) |
| `check-tour-shots`, `check-tour-chords` | the tutorial on it, its handheld inside its kept box (`--handheld-box tour`) |
| `check-shaderdemo` | the Shader list's pictures for its panel, and its payload carrying them |
| `check-controls`, `check-controls-shots`, `check-capture-glyphs` | Controls and Hotkeys in its glyphs, the Controls tab's handheld inside its kept box (`--handheld-box tab`) |
| `check-devtools` | every key in Buttons and Input's test, and its GPIO table (it fails on a handheld with none, a line twice, or a key line no button sends) |
| `check-devtools-shots` | every Developer Tools page drawn on it, light and dark, nothing cut |
| `check-i18n-shots`, `check-about-shots`, `check-confirm` | every string fits |
| `check-site-devices` | the site with its entry |
| `check-installer` | the installer |
| `check-installer-data` | the data both installers read is what `tools/installer-data.py` writes |
| `check-release-devices` | at its first release |
| `check-building-doc` | after adding a check |
| `check-feature-matrix` | its column in [docs/feature-matrix.md](feature-matrix.md), every cell that is no Yes with its reason in plain words, and its profile saying nothing its image lacks the part for |

A board may need its own check, as `check-smartpro-board` (the Smart Pro's
board is the Brick's but for its own lines) and `check-splash-r36s` (its
boot pictures are the Pixel 2's, turned) do: each is one file in
`mk/checks/`, with its row.

## What a new handheld needs

<!-- What a new handheld needs: make feature-matrix writes this list from tools/feature-matrix.py -->

Each feature a handheld can have, what a port adds for it and what it checks, from `tools/feature-matrix.py`'s rows. The [feature matrix](feature-matrix.md) says which handheld has which, and why not. A port aims at every one of them, and only the hardware closes one: a part the handheld lacks is `none` in `config/feature-gaps`, with how that is known; what it could have is `unbuilt`, and what waits for a try on a real one is `waiting` (off until then) or `untried` (on), each with what it needs.

For every handheld, whatever it has: its column comes by itself once it is in `config/handhelds`; run `make feature-matrix` and commit `docs/feature-matrix.md`, and `make check-handhelds` with `make check-feature-matrix`. A new feature adds its row to `ROWS` in `tools/feature-matrix.py`, with the profile field, build helper or package it reads, and a line in `config/feature-gaps` for each handheld without it; until it does, `make check-feature-matrix` fails.

- **Wi-Fi.** Add the profile's `wifi`; in its image, `wpa_supplicant` with nl80211 and the chip's driver and firmware (or, for adapters, the Pixel 2's `linux-firmware` options, `aic8800` and `usb_modeswitch_data`). Check: `make check-devices`, `make check-modeswitch` (adapters). Say it in [the guide](guide.md#wi-fi-file-transfer-with-no-network).
- **Hotspot (Wi-Fi File Transfer with no network).** Add `hostapd` with nl80211 in its image (`board/zyperos/zyperos.config` has it for the Rockchip images; an A133 image's defconfig names it). Check: `make check-captive`, `make check-p2page`. Say it in [the guide](guide.md#wi-fi-file-transfer-with-no-network).
- **Bluetooth.** Add the profile's `bluetooth`; `bluez5_utils` and `bluez-alsa` in its image; `DEV_HELPER_BTPLAYER` and `DEV_HELPER_BTALSA` in its build. Check: `make check-devices`, `make check-pcmmix`. Say it in [the guide](guide.md#bluetooth).
- **NES Player 2.** Add the profile's `player2` once it is tried; `DEV_HELPER_P2D` in its build. Check: `make check-p2`, `make check-p2d`, `make check-p2page`. Say it in [the guide](guide.md#player-2).
- **Link Cable over Wi-Fi.** Add the profile's `link_wifi` once it is tried. Check: `make check-link`, `make check-link-cut`. Say it in [the guide](guide.md#link-cable).
- **Link Cable over one USB-C cable.** Add the profile's `link_cable`; `usbrole` in its image, and its board's `etc/default/usbrole`. Check: `make check-link`, `make check-usbrole`, `make check-link-cut`. Say it in [the guide](guide.md#link-cable).
- **Sync.** Add `BR2_PACKAGE_SYNCTHING=y` in its image's defconfig. Check: `make check-sync`. Say it in [the guide](guide.md#sync).
- **Flash Drive.** Add `usbdrive` in its image, with its board's facts where its port is a host by default (`USBDRIVE_FACTS`), and `HAS_USBDRIVE=1` in `sd/<id>/device.sh`. Check: `make check-usbdrive`, `make check-usbhold`. Say it in [the guide](guide.md#plugging-into-a-computer).
- **A phone's internet over USB.** Add `CONFIG_USB_NET_RNDIS_HOST` in its kernel and a port that powers a phone; `plat_phone_link` in its platform layer (`src/device/usbhost.c`). Check: `make check-usbrole`. Say it in [the guide](guide.md#plugging-something-in).
- **USB pads and keyboards.** Add `CONFIG_USB_HID` in its kernel and a port that powers one.
- **Sound on a USB-C DAC.** Add `CONFIG_SND_USB_AUDIO` in its kernel, a port that powers one, and `plat_usb_audio_present` in its platform layer. Check: `make check-audioout`.
- **File Transfer over the cable.** Add its board's `etc/init.d/S*usbgadget`; `plat_cable_link` in its platform layer. Check: `make check-cableway`. Say it in [the guide](guide.md#file-transfer).
- **SSH over the cable.** Add `dropbear` in its image, and `IMAGE_NEEDS` in its flavor. Check: `make check-plastron-flavors`. Say it in [the guide](guide.md#ssh-over-the-cable).
- **Home.** Add `chords.home_chord` (or `home_key`); `DEV_HELPER_ZYHOME` in its build; its row in `tools/zyhome-check.c`'s `FACTS`. Check: `make check-zyhome`, `make check-devices`.
- **Brightness.** Add `chords.bright`. Check: `make check-inmodel`, `make check-tour-chords`.
- **Battery on the lights (L2+R2).** Add `chords.battery_chord` (and `lr2_taps`). Check: `make check-inmodel`.
- **Stick calibration.** Add the profile's `stick_gains`; a sticks reader, `src/device/<name>_sticks.c`, named by its build's `sticks`. Check: `make check-stickcal`, `make check-platform-hooks`.
- **Rumble.** Add the profile's `rumble`; `plat_rumble_buzz` in its platform layer and `diatom_port_rumble` in its Diatom port. Check: `make check-rumble`, `make check-devices`. Say it in [the guide](guide.md#rumble).
- **FN Switch.** Add the profile's `fn_switch` and `fn_switch_job`; `plat_fn_switch` in its platform layer. Check: `make check-fnswitch`, `make check-fnswitch-walk`.
- **Screen.** Add the profile's `screen`. Check: `make check-devices`, `make check-canvasfit`, `make check-shaderdemo`.
- **Screen Colors and Night Mode.** Add the profile's `screen_colors`; `plat_screen_colors` in its platform layer. Check: `make check-panelgamma` (or `check-panelgamma-sunxi`), `make check-ingame-colors`. Say it in [the guide](guide.md#screen-colors-and-night-mode).
- **GPU shaders.** Add the profile's `gpu_shaders`; its row in `tools/gpu-upright-check.py`'s `PORTS`. Check: `make check-gpu-upright`. Say it in [the guide](guide.md#shaders).
- **GPU consoles (N64, Dreamcast, PSP, Saturn).** Add the profile's `gpu_frames`. Check: `make check-gpuframes`.
- **Picture on a TV.** Add the kernel's driver of its video output, and `plat_display_changed` in its platform layer.
- **Speakers.** Add the profile's `speaker_mono`. Check: `make check-audioout`.
- **Headphones noticed when they go in.** Add the jack's line in its tree, and `RK_JACK` or `plat_headphones_present` in its platform layer. Check: `make check-audioout`.
- **Volume boost.** Add `boost_vol_cells` where its speaker takes fewer cells than the rest. Check: `make check-boost`. Say it in [the guide](guide.md#past-the-top-the-boost).
- **Equalizer over ports.** Add `zyperos-eq` in its image. Check: `make check-eqplugin`. Say it in [the guide](guide.md#equalizer).
- **Charge Limit.** Add `charge_control_end_threshold` in its charger's kernel driver, or `no_charge_limit` where a charger of its own feeds the battery. Check: `make check-gauge`. Say it in [the guide](guide.md#battery-care).
- **Saves before the battery cuts out.** Add `batt_empty_mv` once a unit's cutoff is measured under load. Check: `make check-battempty`.
- **LED Lights.** Add the profile's `side_lights`; plastron's `gauge` in its image, and its board's gauge file. Check: `make check-sidelights`, `make check-gauge`.
- **LED Lights' Color.** Add `rgb_lights` and `light_zones`, or `one_light`; `FRAME_LEVELS` and `FRAME_ZONES` in its board's gauge file. Check: `make check-rgb-lights`, `make check-devices`.
- **Hardware watchdog.** Add `hwdog` in its image, its inittab lines, the kernel's watchdog driver and the tree's node (step 4). Check: `make check-hwdog-devices`.
- **How long POWER is held to turn it on.** Add the profile's `pwron`, its power chip from `src/device/pwron_chips.h`. Check: `make check-pwron`, `make check-power-walk`.
- **Safe power off from a freeze.** Add `-p` on hwdog's two inittab lines, under the time its power chip cuts the power at. Check: `make check-hwdog`.
- **Temperature.** Add the profile's `thermal_zones`, by its device tree's names. Check: `make check-devices`.
- **Slow Down At.** Add the profile's `throttle`, by its device tree's cooling maps (an RK3326's is `DEV_THROTTLE_PX30`). Check: `make check-devices`.
- **Closing the lid.** Add its lid's switch, where it has a lid, once the shared hook is there (Known gaps).
- **Second card slot.** Add `card_slots` and `slot2_name`; `cardslot` in its image and its board's `etc/default/cardslot` (step 2). Check: `make check-cardslot-image`, `make check-card2`.
- **PortMaster ports.** Add `DEV_HELPER_PORTS` and `DEV_HELPER_PORTKEYS` in its build; `tools/pkdev_<backend>.c`; `HAS_PORTS` and the rest in `sd/<id>/device.sh`. Check: `make check-portkernel`, `make check-portlibs`, `make check-pkkeys`. Say it in [the guide](guide.md#portmaster).
- **Rumble in ports.** Add the motor on its pad's driver (`has_rumble`), or a pad for ports that has it. Check: `make check-rumble`. Say it in [the guide](guide.md#rumble).
- **32-bit ports.** Add `zyperos/ports-lib32.config` in its flavor, where its GPU's driver has a 32-bit build. Check: `make check-portlibs`. Say it in [the guide](guide.md#portmaster).
- **Desktop OpenGL for ports.** Add `BR2_PACKAGE_LIBGLVND=y` in its defconfig, on a Mesa driver. Check: `make check-portlibs`. Say it in [the guide](guide.md#portmaster).
- **PICO-8 Shader and Border.** Add `DEV_HELPER_P8FX` in its build. Check: `make check-p8fx`, `make check-gpu-upright`. Say it in [the guide](guide.md#pico-8).
- **Screen recording.** Add `rec_systems`, each system in it measured on one.
- **System Update.** Add `DEV_HELPER_UPDATE` in its build; at its first release, `res/update/min-system-<id>`. Check: `make check-sysupdate`, `make check-update`. Say it in [the guide](guide.md#system-update).
- **GPIO page.** Add `src/device/<id>_gpio.h`, read from its device tree line by line; the profile's `gpio` and `n_gpio`. Check: `make check-devtools`, `make check-devtools-shots`.
- **The USB port's 5 V.** Add the profile's `usb_5v`, its tree's `regulator-name`. Check: `make check-devtools`.
- **Its 3D model.** Add `design/handhelds/models/<id>.glb` and `tools/build-<id>-model.py` (step 5). Check: `make check-port-complete`.
- **Its 3D drawing (menu and tutorial).** Add `src/device/<id>_model.c`, its art in `src/tourdevice.c`, its rows in `tools/model-check.c` and `tools/tour-shot-check.py` (step 5). Check: `make check-model`, `make check-tour-shots`, `make check-controls-shots`.
- **Its poster and thumb.** Add `design/handhelds/models/<id>-poster.webp` and `<id>-thumb.png`, from its model's script. Check: `make check-port-complete`.
- **Its picture in the Music player.** Add `design/handhelds/models/<id>-music.png`, from its model's script. Check: `make check-port-complete`.
- **Its page on the site.** Add its entry in `site/devices.json` (`"test": true` until a release carries it) and its page in `site/handhelds/`. Check: `make check-site-devices`.
- **Its share picture.** Add `site/og/<language>/<page>.jpg`, which `tools/site-og.py` draws. Check: `make check-port-complete`.
- **Its README pictures.** Add its cell under "The handhelds" in `README.md`, and its screenshots in `res/readme/<id>/`. Check: `make check-port-complete`, `make check-readme`.
- **Its blog or launch article.** Add its name in a post of `site/blog/`, or in the draft of its release's. Check: `make check-port-complete`, `make check-blog`.
- **In the user guide.** Add its name in `docs/guide.md`, with what its owner needs to know. Check: `make check-port-complete`.
- **ZyperOS Installer.** Add its row in `installer/src-tauri/src/cards.rs` and `installer/ui/app.js`, then `make installer-data` (step 8). Check: `make check-installer`, `make check-installer-data`.
- **Its developer page.** Add `docs/devices/<id>.md`, laid out as `docs/devices/r36s.md`.
- **In a release.** Add its line in `config/devices` at its first release (step 10). Check: `make check-release-devices`.

<!-- The end of what a new handheld needs -->

## Known gaps

What a porter still meets that is not made from the profile or the lists
yet. Each is said here so a port does not take it for a rule.

- **The drawing's body is code per shape.** `td_model.h`'s `td_art` and
  the art switch in `src/tourdevice.c` (`slab_draw`, `land_draw`, the
  Pixel 2's) name each art. A handheld shaped like one of them takes that
  art with its own measures; a new shape adds an art there (step 5).
- **No lid yet.** What a closed lid does is decided: it pauses the game and
  turns the screen off, and opening it brings the player back at once. Music
  in MP4 plays on, downloads go on, and Auto Off counts as it does with the
  lid open. What is left is a profile field and one shared hook, so that every
  clamshell gets it, and a try on a unit. Until then nothing in the launcher
  can ask whether the lid is closed: the RG35XX SP's device tree has its
  switch, and nothing reads it. A new clamshell waits for the hook, or brings
  it, rather than reading the switch in its platform file.
- **Some of plastron's packages still name a device:** `package/usbdrive`
  takes the Brick's facts with `-DUSBDRIVE_BRICK` (`devices-lint` counts
  those five conditions as known, so they only go down),
  `package/zyperos/zyperos.mk` installs the SSH tools on `pixel2` alone,
  and `plastron/Makefile` has a target a handheld. A new board reads what
  it needs from its own files; one of these that does not fit is moved
  into the board's files in the port, not given one more case.
- **No handheld drawn smaller than the Pixel 2.** Every size in DESIGN.md
  is in canvas units, so a unit's millimetres on the glass are how big text
  and keys are. `check-devices` fails a handheld whose lit width over its
  canvas's width is under the GKD Pixel 2's (48.8 mm over 1024 units): its
  interface would be smaller than on any handheld ZyperOS ships. That is a
  design decision to make first (a canvas of fewer units for it, or
  layouts of its own), on the handheld's Board item, not a value to lower.
  The other way, nothing is drawn larger than on the R36S: a glass taller
  than its 52.5 mm gets a taller canvas by the rule itself
  (`src/canvasfit.h`), and `check-devices` fails a unit larger than its
  0.0684 mm up.
- **What stays by hand is facts, held per handheld.** Every check that
  poses each handheld takes its list from `config/handhelds`, the profiles
  or the builds (`tools/handhelds.py`, `src/device/handhelds.h`,
  `config/device/<id>.mk`, the flavor's kernel config through
  `tools/kernelcfg.sh`). What a check holds a handheld to, its own answers,
  is written by hand in a row keyed by its id (`devices-check.c`,
  `model-check.c`, `zyhome-check.c`, `tour-shot-check.py`,
  `gpu-upright-check.py`'s `PORTS` with its half in
  `diatom/test/upright_test.c`, `shotvideo-check.c`'s cases, the boot
  screen's rows in `bootslow-check.c` and `bootword-check.py`), and each of
  those checks fails a handheld that has the thing it holds and no row.
  Scenes a check sets on one handheld because the thing is there alone
  (the Link Cable page as the Pixel 2, the USB-C cable's joiner in desk
  mode; Left Stick as D-pad over your PICO-8 as the R36S) are scenes, not
  lists of handhelds.

## What makes a port mergeable

- **It aims at every feature.** The hope is that whoever picks up your
  handheld gets all of ZyperOS, so a port tries for every row of
  [what each handheld has](feature-matrix.md). Only the hardware closes a row:
  **No (hardware)** is for a part the handheld lacks, and the row's line in
  `config/feature-gaps` says so in plain words; the profile's comment says
  how you know (its device tree, a teardown, the maker's sheet). Every other row
  is open work, **Not built yet** or **Not tried yet**, and says what it needs.
  Open rows do not hold a port back, and nobody has to close them alone: name
  each one in the pull request and on the handheld's Board item, so the next
  person with that handheld knows where to help.
- **Root cause, not workarounds** (CONTRIBUTING.md). No delay against a
  race, no retry loop, no restart watch, no value lowered by guess.
- **Modular device code.** Its own files behind the shared hooks; no
  device name in a shared condition. `make check-devices` passes.
- **It is complete.** Every part of
  ["What a complete port has"](#what-a-complete-port-has) is in:
  `make check-port-complete` passes.
- **Every check that goes over the handhelds passes.** `make
  check-handhelds` runs each check that reads `config/handhelds` or goes
  over every handheld (each says `#@ handhelds` in its `mk/checks` file),
  for a new handheld and for a new row of one in a shared file (a device
  line in another handheld's board or init script, a carried handheld's
  line); then `make preflight` on main with the port merged, as for every
  pull request (docs/building.md).
- **Developer Tools knows it.** Its GPIO table in
  `src/device/<id>_gpio.h`, read from its device tree line by line, and its
  profile's `usb_5v`; `make check-devtools` fails on a handheld with no
  table, and `make check-devtools-shots` draws every page on it.
- **Evidence for every hardware fact.** A key code, a voltage, a panel, a
  clock or a GPIO says where it comes from: the stock firmware's device
  tree or scripts (with its version), upstream Linux, another firmware for
  it (ROCKNIX, Knulli, muOS, ArkOS) at a named commit, or a measurement on a
  unit. A fact not yet seen on a real unit is said to be untried.
- **No closed files beyond what the repository already accepts.** Closed
  firmware that a project redistributes under its own license (Rockchip's
  rkbin, linux-firmware) is listed in `plastron/THIRD-PARTY.md`. Closed
  libraries that ZyperOS may not pass on are never in the image or the
  release: the installer fetches them onto the player's card, as for the
  Brick. A port that needs a new one says so first. Its image lists it as
  the Brick's does: `board/brick/closed-files.txt` names each file, its
  SHA-256, its name on the card and where it comes from, its package checks
  and links them with `closed-files.sh` and writes
  `/usr/share/zyperos/closed/<package>.list` (`package/pvr-ge8300`; the Smart
  Pro S's `board/smartpros/closed-files.txt`), and `design/tools/genclosed.py`
  draws what a card without them says. Its installer row says
  `closed`, and its boot partition holds both slots and its closed files
  three times over (plastron's `board/zyperos/boot-room.py` checks it at
  every build).
- **Licenses.** Every source file has its SPDX line; code taken from another
  project keeps its license and its credit in `plastron/THIRD-PARTY.md` or
  `THIRD-PARTY-LICENSES.md`; art that is not ours never goes in.
- **Its column in [what each handheld has](feature-matrix.md),** written by
  `make feature-matrix`: every cell that is no Yes says why in
  `config/feature-gaps`, in words a tester understands, and
  `make check-feature-matrix` passes
  ([What a new handheld needs](#what-a-new-handheld-needs)).
- **A test card for testers,** and its results on the handheld's page.
- **The pull request's sections** (the template): Root cause ("Not a fix"
  for a new handheld), Why this is the proper fix (how the stock firmware
  and the other firmwares do it), Workaround?, What changes, Checked (the
  checks and the real unit), Not checked; and its Board item's line
  (CONTRIBUTING.md).

A port can come in parts, each a pull request that leaves every handheld
building: the board and a first test card, then the profile and the input,
then Diatom, then the drawing, and so on. Until the last part is in, they are
drafts: a handheld joins main complete.
