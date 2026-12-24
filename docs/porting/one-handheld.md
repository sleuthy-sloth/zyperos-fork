# One handheld, file by file

What a finished port looks like in the repository: the R36S's own files, from its kernel to its row in the installer, with what each one holds and the step that writes it. [The pieces, and where each one lives](../porting.md#the-pieces-and-where-each-one-lives) is the same list for any handheld.

The R36S is a good pattern because it has an image of its own and every part. One thing it lacks: a boot loader of its own. It starts with the GKD Pixel 2's.

## The least a handheld has

A check asks for these, and names the one that is missing:

- **Every handheld:** a line in `config/handhelds` and a profile.
- **A handheld with an image of its own,** also: its build's facts, its folder of card scripts, and two files in `config/device/` that are made from the build's facts.

A handheld that another's image carries is a line with two ids, its own and the image's: the R36S Plus is `r36splus r36s`.

## The system

Step 1 writes these. They are plastron's: the partitions, the kernel, the first picture.

| File | What it holds |
|---|---|
| `config/handhelds` | The id, `r36s`. Everything else is found by it. |
| `plastron/buildroot/configs/r36s_defconfig` | What Buildroot builds for its image. |
| `plastron/buildroot/board/r36s/r36s.flavor` | The facts of the image, a name and a value each. |
| `plastron/buildroot/board/r36s/genimage.cfg` | The card's partitions. |
| `plastron/buildroot/board/r36s/linux-r36s.fragment` | The kernel's settings on top of the shared ones. |
| `plastron/buildroot/board/r36s/dts` | Its device trees. |
| `plastron/buildroot/board/r36s/overlays` | A small tree for each panel, each board and each clone. |
| `plastron/buildroot/board/r36s/usbdrive.h` | Flash Drive's facts. |
| `plastron/buildroot/package/splash/r36s` | The pictures of the start, at its panels' sizes. |

## The launcher's side

Steps 1, 2 and 4 write these. Each is the handheld's own file, and shared code never names it.

| File | What it holds |
|---|---|
| `src/device/r36s_build.c` | The build's facts: the chip's kind, which platform code and which Diatom port, the partitions, the helper programs. |
| `config/device/r36s.mk`, `config/device/r36s.system` | The same facts for the Makefiles and the scripts. They are made from the file above, never written by hand. |
| `src/device/r36s_profile.c` | The profile: every fact of the handheld as data, each with its source. |
| `src/device/r36s_input.h` | The code of each key, and the sticks. |
| `src/device/r36s.c`, `src/device/r36s_hw.c` | The platform code: the volume, the backlight, the battery, power. |
| `src/device/r36s_levels.h` | The numbers behind the steps of volume and brightness. |
| `src/device/r36s_gpio.h` | The table of its pins, for Developer Tools. |
| `src/device/r36s_coreopts.c` | The settings that each core starts with on it. |
| `sd/r36s/device.sh` | The card's side: its folder, what it has, and its own functions for the start script. |
| `sd/r36s/portmaster.txt` | What ports need to know about it. |

## Games

Steps 3 and 4.

| File | What it holds |
|---|---|
| `diatom/port/r36s.c`, `diatom/port/r36s.mk` | Diatom's side of the handheld: the picture, the sound, the buttons, the time. |
| `tools/pkdev_r36s.c` | The volume keys, the backlight and the battery while a port runs. |

## Its picture

Step 5.

| File | What it holds |
|---|---|
| `src/device/r36s_model.c` | The drawing of the handheld in the tutorial, to its measures. |
| `tools/build-r36s-model.py` | The script that makes its 3D model. |
| `design/handhelds/models/r36s.glb` | The 3D model the site shows, with its poster and its small pictures beside it. |

## The installer, the site and the texts

Steps 8 and 9.

| File | What it holds |
|---|---|
| `installer/src-tauri/src/cards.rs`, `installer/ui/app.js` | Its row in ZyperOS Installer. |
| `installer/src-tauri/src/r36s.rs` | Its boards, which the installer asks about. |
| `android/app/src/main/assets/installer-data.json` | The same for the Android installer. It is made by `make installer-data`. |
| `site/devices.json` | Its entry on zyperos.com. |
| `site/handhelds/r36s.html` | Its page on the site. |
| `res/readme/r36s` | The pictures of its screens. |
| `docs/devices/r36s.md` | Its page here: what is done, each hardware fact with its source, and what was tried on a real unit. |

## The release

Step 10.

| File | What it holds |
|---|---|
| `config/devices` | The handhelds a release carries. A handheld joins with its first release, never before. |
| `res/update/min-system-r36s` | The oldest system image that a new ZyperOS folder still runs on. |
| `plastron/buildroot/board/r36s/release-sources.sh`, `plastron/buildroot/board/r36s/third-party-packages.md` | The sources and the licenses that a release must name. |

## Its checks

A handheld adds no check by being there: the checks go over `config/handhelds`. A board with something of its own gets a check of its own, as `mk/checks/check-r36s-board.mk`. Some checks keep a row of facts for each handheld, and fail one that has no row. [Is the port whole?](whole.md) says which.
