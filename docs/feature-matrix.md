# What each handheld has

<!-- tools/feature-matrix.py writes this file (make feature-matrix): edit the sources it names, never here -->

Every handheld in `config/handhelds`, one column each, and what it has, made by `tools/feature-matrix.py` from the files that say it: the handheld's profile (`src/device/<id>_profile.c`), its image's build (`src/device/<image>_build.c`) and Buildroot config (its flavor's defconfig and fragments), `config/devices`, the installers' data, its page and the site. `config/feature-gaps` says by hand what none of them does: whether a No is the hardware's or work not done yet, and what waits for a try on a real one. `make check-feature-matrix` fails while this file is not what those files say, while a No has no reason, while a profile field, a build helper or a plastron package has no row, and while a handheld's profile says it has what its image lacks the part for. A new handheld gets its column by itself; a new feature adds its row in `tools/feature-matrix.py` ([what a new handheld needs](porting.md#what-a-new-handheld-needs)).

- **Yes**, or how it has it: it is there.
- **Partly**, or how much: it has some of it.
- **Not tried yet**: it is built, and waits for somebody to try or measure it on a real one.
- **Not built yet**: the handheld could have it, and ZyperOS does not do it there yet.
- **No (hardware)**: the handheld lacks the part it needs.
- **No (by choice)**: it is left out on purpose, on every handheld.

The goal is every feature on every handheld, so only the hardware closes a cell: every Not built yet and Not tried yet is open work, and help with one is welcome. Each says why, and what it waits for, under the tables.

A handheld another's image carries (the R36S Plus on the R36S's, the R36H on the R36S's, the Powkiddy RGB20S on the R36S's, the TrimUI Brick Pro on the Brick's, the R46H on the R36S's, the R36H Pro Max on the R36S's) has a column of its own: its profile is its own, its image's build and config the other's.

The R36S's column holds for its clone boards too, which wear its profile: R36S-V12 Variant 1 · Panel 3 A, R36S-V12 Variant 1 · Panel 8 A, R36S-V12 Variant 2 · Panel 1, R36S-V12 Variant 2 · Panel 1 A, R36S-V12 Variant 3 · Panel 3, R36S-V12 Variant 3 · Panel A, G80C-MB or G80CA-MB · Panel 8, G80C-MB or G80CA-MB · Panel 9, R36S-V12 EE clone · Panel 1, K36 · Panel 1, R36S EE clone · Panel 4, K36 · Panel 4, R36 Ultra · V1, R36 Ultra · V2, Y3506_V05_20251215 · 2551 (Panel 3), Y3506_V05_20251215 · 2601 (Panel 5), Y3506 · Panel 1, Y3506 · Panel 2, Y3506 · Panel 4, Y3506_V04_20250529 · 2548 (Panel 2).

## Connections

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Wi-Fi | USB adapter | Built in | Built in | USB adapter | Built in | USB adapter | Built in | Built in | USB adapter | USB adapter | Built in | USB adapter | Built in |
| Hotspot (Wi-Fi File Transfer with no network) | Yes | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet |
| Bluetooth | No (hardware) | Yes | Yes | No (hardware) | Not built yet | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) |
| NES Player 2 | Yes | Yes | Yes | Yes | Not built yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet |
| Link Cable over Wi-Fi | Yes | Yes | Yes | Yes | Not built yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet |
| Link Cable over one USB-C cable | Yes | Not tried yet | Not built yet | Yes | Not built yet | Not tried yet | Not built yet | Not tried yet | Yes | Yes | Not tried yet | Yes | Not tried yet |
| Sync | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Flash Drive | Yes | Yes | Yes | Yes | Not built yet | Yes | Not built yet | Not tried yet | Yes | Yes | Yes | Yes | Not tried yet |
| A phone's internet over USB | Yes | Not built yet | Not built yet | Yes | Not built yet | Not tried yet | Not built yet | Not tried yet | Yes | Yes | Not built yet | Not tried yet | Not tried yet |
| USB pads and keyboards | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet |
| SSH over the cable | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet |

## Controls

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Home | MENU+START | MENU+START | MENU+START | MENU+START | MENU+START | MENU+START | HOME key | MENU+START | MENU+START | MENU+START | HOME key | MENU+START | MENU+START |
| Brightness | MENU+VOL | F1/F2 | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | F1/F2 | MENU+VOL | MENU+VOL |
| Battery on the lights (L2+R2) | Yes | Yes | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) |
| Stick calibration | No (hardware) | No (hardware) | Yes | Yes | No (hardware) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Rumble | Yes | Yes | Yes | No (hardware) | Not tried yet | Yes | Yes | No (hardware) | No (hardware) | Yes | Yes | Not tried yet | Not tried yet |
| FN Switch | No (hardware) | Mute | Nothing | No (hardware) | No (hardware) | No (hardware) | Mute | No (hardware) | No (hardware) | No (hardware) | Mute | No (hardware) | No (hardware) |

## Display

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Screen | 640x480 | 1024x768 | 1280x720 | 640x480 | 640x480 | 640x480 | 1280x720 | 720x720 | 640x480 | 640x480 | 1024x768 | 1024x768 or 640x480 | 1024x768 |
| Screen Colors | Yes | Yes | Yes | Yes | Not built yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| GPU shaders | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| GPU consoles (N64, Dreamcast, PSP, Saturn) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

## Sound

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Speakers | Mono | Stereo | Stereo | Mono | Mono | Mono | Stereo | Mono | Mono | Mono | Stereo | Mono | Mono |
| Volume boost | 6 cells | 6 cells | 6 cells | 4 of 6 cells | 6 cells | 6 cells | 6 cells | 4 of 6 cells | 4 of 6 cells | 4 of 6 cells | 6 cells | 4 of 6 cells | 4 of 6 cells |
| Equalizer over ports | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

## Power and lights

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Charge Limit | Yes | Yes | Not tried yet | No (hardware) | Not built yet | No (hardware) | Not built yet | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) |
| Saves before the battery cuts out | 3.45 V | 3.40 V | 3.40 V | Not tried yet | Not tried yet | Not tried yet | 3.40 V | Not tried yet | Not tried yet | Not tried yet | 3.40 V | Not tried yet | Not tried yet |
| LED Lights | All 6 parts | All 6 parts | All 6 parts | 4 of 6 parts | No (hardware) | No (hardware) | All 6 parts | 4 of 6 parts | Not tried yet (4 of 6 parts) | 4 of 6 parts | All 6 parts | Not tried yet (4 of 6 parts) | Not tried yet (4 of 6 parts) |
| LED Lights' Color | No (hardware) | No zones | Yes, 3 zones | One light, two colors | No (hardware) | No (hardware) | Yes, 3 zones | One light, two colors | Not tried yet (One light, two colors) | One light, two colors | Yes, 4 zones | Not tried yet (One light, two colors) | Not tried yet (One light, two colors) |
| Hardware watchdog | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| How long POWER is held to turn it on | 0.1 to 0.5 s | Not tried yet (0.1 to 2.0 s) | Not tried yet (0.1 to 2.0 s) | 0.1 to 0.5 s | Not tried yet (0.1 to 2.0 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 2.0 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 2.0 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) |
| Safe power off from a freeze | Not built yet | Not tried yet (Held 6 s) | Not tried yet (Held 6 s) | Not built yet | Not built yet | Not built yet | Not tried yet (Held 6 s) | Not built yet | Not built yet | Not built yet | Not tried yet (Held 6 s) | Not built yet | Not built yet |
| Temperature | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Slow Down At | 85 C | Not built yet | Not built yet | 90 C | Not built yet | 85 C | Not built yet | 85 C | 85 C | 85 C | Not built yet | 85 C | 85 C |
| Sleep | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) |
| Closing the lid | No (hardware) | No (hardware) | No (hardware) | No (hardware) | Not built yet | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |

## Storage

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Second card slot | No (hardware) | No (hardware) | No (hardware) | TF2 | Not built yet | TF2 | No (hardware) | TF2 | TF2 | Not tried yet (TF2) | No (hardware) | Not tried yet (TF2) | Not tried yet (TF2) |

## Games and ports

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| PortMaster ports | Yes | Yes | Yes | Yes | Not built yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| 32-bit ports | Yes | Not built yet | Not built yet | Yes | Not built yet | Yes | Not built yet | Yes | Yes | Yes | Not built yet | Yes | Yes |
| Desktop OpenGL for ports | Yes | Not built yet | Not built yet | Yes | Not built yet | Yes | Not built yet | Yes | Yes | Yes | Not built yet | Yes | Yes |
| PICO-8 Shader and Border | Yes | Yes | Yes | Yes | Not built yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| System Update | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

## Developer Tools

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| GPIO page | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| The USB port's 5 V | `otg_switch` | `axp2202-drivevbus` | `axp2202-drivevbus` | `vcc_host` | `usb0-vbus` | `otg_switch` | Not built yet | `vcc_host` | `vcc_host` | `vbus_otg` | `axp2202-drivevbus` | `vcc_host` | `vcc_host` |

## The port

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Its 3D drawing | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| ZyperOS Installer | Yes | Yes | Yes | Yes | Yes | Yes | Yes | On the R36S's card | On the R36S's card | Yes | Yes | On the R36S's card | On the R36S's card |
| In a release | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not yet |
| Its page | Not yet | Not yet | Yes | Yes | Yes | Yes | Yes | On the R36S's | On the R36S's | On the R36S's | Yes | On the R36S's | On the R36S's |
| On the site | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes, In testing |

## Why not

Each row's rule, and the reason for each cell that is no Yes.

### Wi-Fi

Yes where the profile's `wifi` is `DEV_WIFI_BUILTIN`, Partly (a USB adapter) where it is `DEV_WIFI_ADAPTER`, No where it is `DEV_WIFI_NONE`.

- **GKD Pixel 2** (USB adapter): no radio of its own: Wi-Fi comes from a USB adapter in its port (its profile's `wifi` is `DEV_WIFI_ADAPTER`)
- **R36S** (USB adapter): A USB adapter on the OTG port, as the Pixel 2 takes one (docs/devices/r36s.md, "Wi-Fi"). Most boards have no radio of their own; some, the R36S-V22 for one, have an RTL8723BU soldered on the OTG port's own USB lines, which the system sees as an adapter in that port (rtl8xxxu, rtlwifi/rtl8723bu_nic.bin), so the answer is the same for both (`src/device/r36s_profile.c`, `.wifi`)
- **BatleXP G350** (USB adapter): No built-in radio; takes a USB Wi-Fi adapter on the top USB-C port (as on the Pixel 2 and R36S) (`src/device/g350_profile.c`, `.wifi`)
- **R36H** (USB adapter): No radio of its own (its trees have none); a USB adapter on the OTG port, as the R36S takes one (`src/device/r36h_profile.c`, `.wifi`)
- **Powkiddy RGB20S** (USB adapter): A USB adapter on the OTG port, as the R36S takes one: no tree for it names a radio, and its listings say an external Wi-Fi module. Tried on a unit with an RTL8821CU, as a hotspot and joining a network (`src/device/rgb20s_profile.c`, `.wifi`)
- **R46H** (USB adapter): Wi-Fi: an RTL8188ETV on some V20 boards, a USB adapter in the box of others; the trees name no radio, so a USB adapter, as the R36S takes one (docs/devices/r36s.md, "The R46H") (`src/device/r46h_profile.c`, `.wifi`)

### Hotspot (Wi-Fi File Transfer with no network)

Yes where it has Wi-Fi and its image carries hostapd (the "has" line's `hostapd`, `plat_system_has`).

- **Anbernic RG35XX SP** (Not tried yet): it is built, and nobody has used it on one yet
- **R36H Pro Max** (Not tried yet): its own chip joined a network on the one unit tried; its hotspot has not been seen there ([Board #91](https://zyperos.com/board/91))

### Bluetooth

Yes where the profile's `bluetooth` is true.

- **GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it has no Bluetooth radio
- **Anbernic RG35XX SP** (Not built yet): its Wi-Fi chip, an RTL8821CS, has a Bluetooth radio, and its image has no driver or tools for it ([Board #126](https://zyperos.com/board/126))

### NES Player 2

Yes where the profile's `player2` is true (built and tried on it).

- **Anbernic RG35XX SP** (Not built yet): not built or tried on it (`src/device/rg35xxsp_profile.c`, `.player2`)
- **BatleXP G350** (Not tried yet): on, and nobody has played it on a G350
- **R36H Pro Max** (Not tried yet): on, and nobody has played it on one ([Board #91](https://zyperos.com/board/91))

### Link Cable over Wi-Fi

Yes where the profile's `link_wifi` is true.

- **Anbernic RG35XX SP** (Not built yet): not turned on: nobody has built and tried it there
- **BatleXP G350** (Not tried yet): on, and nobody has played it on a G350
- **R36H Pro Max** (Not tried yet): on, and nobody has played it on one ([Board #91](https://zyperos.com/board/91))

### Link Cable over one USB-C cable

Yes where the profile's `link_cable` is true: a port that can be the host for the other one.

- **TrimUI Brick** (Not tried yet): no two handhelds with a Brick at one end have been joined by a cable
- **TrimUI Smart Pro** (Not built yet): Not on the USB cable: its kernel is the Brick's, with the USB host (src/device/brick_profile.c), but its AXP2202's Type-C logic is off (TrimUI's own tree: pmu_usb_typec_used 0), so usbrole never sees a sink on its port and never makes it the host; and whether another handheld's port takes it for a sink to feed is not known (`src/device/smartpro_profile.c`, `.link_cable`)
- **Anbernic RG35XX SP** (Not built yet): its port is only ever a computer's device (its board's `etc/default/usbrole`, `ROLE=device`)
- **BatleXP G350** (Not tried yet): on, and nobody has played it on a G350
- **TrimUI Smart Pro S** (Not built yet): Not on the USB cable: its port's role is its Type-C chip's (HUSB311), which no driver of this system runs yet, so usbrole could never make it the host (`src/device/smartpros_profile.c`, `.link_cable`)
- **R36S Plus** (Not tried yet): its own Wi-Fi chip is on its OTG port's lines, and no handheld has been seen on that port yet
- **TrimUI Brick Pro** (Not tried yet): no two handhelds with a Brick Pro at one end have been joined by a cable
- **R36H Pro Max** (Not tried yet): its USB ports have not been tried ([Board #91](https://zyperos.com/board/91))

### Sync

Yes where its image carries Syncthing (the "has" line's `syncthing`).

### Flash Drive

Yes where its image carries usbdrive (the "has" line's `usbdrive`) and its start script runs it (`HAS_USBDRIVE` in `sd/<image>/device.sh`).

- **Anbernic RG35XX SP** (Not built yet): its image carries the program and its start script leaves it off (`sd/rg35xxsp/device.sh`, `HAS_USBDRIVE=0`): the board's own USB facts for it (`usbdrive.h`) are not there ([Board #92](https://zyperos.com/board/92)) ([pull request #978](https://github.com/tarikbc/ZyperOS/pull/978))
- **TrimUI Smart Pro S** (Not built yet): its kernel can be a USB drive; the program is not in its image, for want of the board's own USB facts (`usbdrive.h`)
- **R36S Plus** (Not tried yet): its own Wi-Fi chip is on its OTG port's lines, and no computer has been seen on that port yet
- **R36H Pro Max** (Not tried yet): its USB ports have not been tried ([Board #91](https://zyperos.com/board/91))

### A phone's internet over USB

Yes where its port can be a USB host (usbrole's `ROLE` in its board's `etc/default/usbrole`) and its kernel has the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`).

- **TrimUI Brick, TrimUI Brick Pro** (Not built yet): its kernel leaves out the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`)
- **TrimUI Smart Pro** (Not built yet): its port is never a USB host: the Type-C logic of its AXP2202 is off, as in TrimUI's own tree, so nothing makes it power a phone (and its kernel leaves out the driver of a phone's network)
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)
- **BatleXP G350** (Not tried yet): on, and nobody has tried a phone on a G350
- **R36S Plus** (Not tried yet): its own Wi-Fi chip is on its OTG port's lines, and no phone has been seen on that port yet
- **R46H** (Not tried yet): it works on the R36S, the R36H and the RGB20S, and has not been tried on an R46H
- **R36H Pro Max** (Not tried yet): it works on the R36S, the R36H and the RGB20S; its USB ports have not been tried ([Board #91](https://zyperos.com/board/91))

### USB pads and keyboards

Yes where its port can be a USB host and its kernel has `CONFIG_USB_HID`.

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max** (Not built yet): its kernel leaves out USB keyboards and pads (`CONFIG_USB_HID`)
- **Anbernic RG35XX SP** (Not built yet): its kernel has the drivers, and its port is only ever a computer's device (its board's `etc/default/usbrole`, `ROLE=device`)
- **TrimUI Smart Pro S** (Not built yet): its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)

### SSH over the cable

Yes where its image carries dropbear (its flavor's `IMAGE_NEEDS`).

- **R36H Pro Max** (Not tried yet): its USB ports have not been tried; SSH over Wi-Fi worked on one ([Board #91](https://zyperos.com/board/91))

### Home

Yes where the profile's chords have `home_key` (a HOME key) or `home_chord` (MENU+START held).

### Brightness

F1/F2 where the profile's `chords.bright` is `DEV_BRIGHT_KEYS`, else MENU with a volume key.

### Battery on the lights (L2+R2)

Yes where the profile's `chords.battery_chord` is true.

- **R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it has no lights that can show the battery's four levels

### Stick calibration

Yes where the profile's `stick_gains` is true.

- **GKD Pixel 2, TrimUI Brick, Anbernic RG35XX SP** (No (hardware)): it has no sticks

### Rumble

Yes where the profile's `rumble` is true.

- **R36S, R36S Plus, R36H** (No (hardware)): it has no motor
- **Anbernic RG35XX SP** (Not tried yet): its motor is in the kernel and its tree, and ZyperOS keeps it off until somebody has felt it on a unit
- **R46H** (Not tried yet): built from its boards' device trees, not felt on a unit yet; some units may have no motor
- **R36H Pro Max** (Not tried yet): its board has a motor's line, and nothing shook on the one unit tried: whether it has a motor is not known

### FN Switch

Yes where the profile's `fn_switch` is true; the cell names `fn_switch_job`, its job on a new card.

- **GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it has no such switch

### Screen

The panel's pixels as the launcher draws them (the profile's `screen`, turned), and its other board's (`panel_twin`).

### Screen Colors

Yes where the profile's `screen_colors` is true (a gamma table between the frame and the panel).

- **Anbernic RG35XX SP** (Not built yet): its kernel's display driver has no gamma table for them to set
- **BatleXP G350** (Not tried yet): the Pixel 2's, not seen on a G350 yet

### GPU shaders

Yes where the profile's `gpu_shaders` is true (Diatom's old screens are a GPU's pass).

### GPU consoles (N64, Dreamcast, PSP, Saturn)

Yes where the profile's `gpu_frames` is true.

### Speakers

Mono where the profile's `speaker_mono` is true, else stereo; a mono case can have two speakers on the one path.

### Volume boost

The profile's `boost_vol_cells`, or every handheld's 6 where it gives none; Partly where it gives fewer.

- **R36S, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (4 of 6 cells): Four of the boost's 3 dB cells: 12 dB over its top is test.7's first cell, as far as I want it (r36s_levels.h) (`src/device/r36s_profile.c`, `.boost_vol_cells`)

### Equalizer over ports

Yes where its image carries zyperos-eq.

### Charge Limit

Yes where its kernel's charger driver takes a limit (a patch adds `charge_control_end_threshold`), unless the profile's `no_charge_limit` is true (a charger the system cannot stop).

- **TrimUI Smart Pro** (Not tried yet): the Brick's, not seen to stop a charge on a Smart Pro yet
- **R36S, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): its DC port feeds a charger chip of its own, which the system cannot stop
- **Anbernic RG35XX SP** (Not built yet): its charger's driver (the AXP717's) has no limit to set, so the row does not show
- **BatleXP G350** (No (hardware)): its port feeds a charger chip of its own, which the system cannot stop
- **TrimUI Smart Pro S** (Not built yet): its charger's driver has no limit to set, so the row does not show

### Saves before the battery cuts out

The profile's `batt_empty_mv`: under it, the launcher saves and powers off; No where it gives none.

- **R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (Not tried yet): the voltage where its battery cuts out under load has not been measured on one, so until then the battery's level alone turns it off

### LED Lights

The parts of MENU > LED Lights the profile's `side_lights` shows: Yes for all 6, Partly for some, No for none.

- **R36S, R36S Plus** (4 of 6 parts): Its one light, red or green on one line (gpio2 PB5) and never dark, shows what a colour can say: the charging (red, green when full), the low battery's red flash, files moving and Done, the sparkle. Not Battery Level's four steps or the volume's eight (docs/devices/r36s.md, "The light") (`src/device/r36s_profile.c`, `.side_lights`)
- **Anbernic RG35XX SP, BatleXP G350** (No (hardware)): it has no lights the system can set
- **R36H** (Not tried yet (4 of 6 parts)): not seen lit on an R36H
- **Powkiddy RGB20S** (4 of 6 parts): One light, on the R36S's line (gpio2 PB5): its tree keeps that one and deletes the other, as it has only the one (`src/device/rgb20s_profile.c`, `.side_lights`)
- **R46H** (Not tried yet (4 of 6 parts)): not seen lit on an R46H
- **R36H Pro Max** (Not tried yet (4 of 6 parts)): one light beside the glass in the maker's picture, not seen lit ([Board #91](https://zyperos.com/board/91))

### LED Lights' Color

Yes where the profile's `rgb_lights` is true, with the zones of its `light_zones`; Partly where it names no zones, or where its one light has two colors (`one_light`).

- **GKD Pixel 2, Anbernic RG35XX SP, BatleXP G350** (No (hardware)): it has no lights of more than one color the system can set
- **TrimUI Brick** (No zones): RGB, with Color, Effect and Brightness at rest; no zones, since which LED is where is not seen on a unit yet (`src/device/brick_profile.c`, `.rgb_lights`)
- **R36S, R36S Plus** (One light, two colors): ...on one LED of two colours: LED Lights' Color where its tree names them (`src/device/r36s_profile.c`, `.one_light`)
- **R36H** (Not tried yet (One light, two colors)): not seen lit on an R36H
- **Powkiddy RGB20S** (One light, two colors): One light, on the R36S's line (gpio2 PB5): its tree keeps that one and deletes the other, as it has only the one (`src/device/rgb20s_profile.c`, `.one_light`)
- **R46H** (Not tried yet (One light, two colors)): not seen lit on an R46H
- **R36H Pro Max** (Not tried yet (One light, two colors)): not seen lit on one ([Board #91](https://zyperos.com/board/91))

### Hardware watchdog

Yes where its image carries hwdog.

### How long POWER is held to turn it on

The times of the power chip the profile's `pwron` names: MENU > Power Button > Turn On.

- **TrimUI Brick, Anbernic RG35XX SP, TrimUI Smart Pro S** (Not tried yet (0.1 to 2.0 s)): its chip's times are from the datasheet, not tried on one yet ([Board #345](https://zyperos.com/board/345))
- **TrimUI Smart Pro, TrimUI Brick Pro** (Not tried yet (0.1 to 2.0 s)): the Brick's, not tried on one yet ([Board #345](https://zyperos.com/board/345))
- **BatleXP G350** (Not tried yet (0.1 to 0.5 s)): the R36S's chip, not tried on a G350 yet ([Board #345](https://zyperos.com/board/345))
- **R36S Plus** (Not tried yet (0.1 to 0.5 s)): the R36S's chip, not tried on an R36S Plus yet ([Board #345](https://zyperos.com/board/345))
- **R36H** (Not tried yet (0.1 to 0.5 s)): the R36S's chip, not tried on an R36H yet ([Board #345](https://zyperos.com/board/345))
- **Powkiddy RGB20S** (Not tried yet (0.1 to 0.5 s)): the R36S's chip, not tried on an RGB20S yet ([Board #345](https://zyperos.com/board/345))
- **R46H** (Not tried yet (0.1 to 0.5 s)): the R36S's chip, not tried on an R46H yet ([Board #345](https://zyperos.com/board/345))
- **R36H Pro Max** (Not tried yet (0.1 to 0.5 s)): the R36S's chip, not tried on an R36H Pro Max yet ([Board #345](https://zyperos.com/board/345))

### Safe power off from a freeze

Yes where its inittab gives hwdog `-p`: POWER held that long saves the card and turns it off, before the power chip cuts the power itself.

- **GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (Not built yet): its image does not save the card when POWER is held in a freeze; how long its power chip takes to cut the power is to be read first
- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not tried yet (Held 6 s)): on, and nobody has held POWER through a freeze on one yet ([Board #250](https://zyperos.com/board/250))

### Temperature

Yes where the profile names its `thermal_zones`.

### Slow Down At

Yes where the profile's `throttle` names its kernel's trip; the cell is where it stands on a new card.

- **TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): its kernel slows the chip at trips of its own, at other degrees than the RK3326's, and no row moves them

### Sleep

Yes where the launcher suspends the system (`/sys/power/state`).

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max** (No (by choice)): auto Off and POWER turn it off, and the next start comes back to the game

### Closing the lid

Yes where its device file reads its lid's switch (`SW_LID`).

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max** (No (hardware)): it has no lid
- **Anbernic RG35XX SP** (Not built yet): its lid's switch is in its device tree, and nothing in ZyperOS reads it: a closed lid is to pause the game and turn the screen off

### Second card slot

The second slot's name where the profile's `card_slots` is 2.

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (No (hardware)): it has one card slot
- **Anbernic RG35XX SP** (Not built yet): it has a second slot, and ZyperOS does not read it yet
- **Powkiddy RGB20S, R46H** (Not tried yet (TF2)): no card has been tried in it
- **R36H Pro Max** (Not tried yet (TF2)): no card has been tried in it ([Board #91](https://zyperos.com/board/91))

### PortMaster ports

Yes where its image's build carries PortMaster (`DEV_HELPER_PORTS`) and portkeys over a port (`DEV_HELPER_PORTKEYS`).

- **Anbernic RG35XX SP** (Not built yet): its image has no bash and none of the ports' parts (`sd/rg35xxsp/device.sh`, `HAS_PORTS=0`) ([Board #117](https://zyperos.com/board/117))

### 32-bit ports

Yes where its image carries the 32-bit libraries (`lib32`).

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): its GPU's driver is its maker's closed 64-bit one, with no 32-bit build to draw with ([Board #81](https://zyperos.com/board/81))
- **Anbernic RG35XX SP** (Not built yet): it runs no ports ([Board #117](https://zyperos.com/board/117))

### Desktop OpenGL for ports

Yes where it runs ports and its image carries libglvnd, which gives a port Mesa's desktop OpenGL.

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): its GPU's driver is its maker's closed one, with OpenGL ES alone
- **Anbernic RG35XX SP** (Not built yet): it runs no ports ([Board #117](https://zyperos.com/board/117))

### PICO-8 Shader and Border

Yes where its image's build carries `DEV_HELPER_P8FX`.

- **Anbernic RG35XX SP** (Not built yet): your own PICO-8 runs as a port, and it runs no ports ([Board #117](https://zyperos.com/board/117))

### System Update

Yes where its image's build carries `DEV_HELPER_UPDATE`.

### GPIO page

Yes where the profile has its `gpio` table.

### The USB port's 5 V

The regulator the profile's `usb_5v` names.

- **TrimUI Smart Pro S** (Not built yet): The port's 5 V: none in this image. Its tree keeps the USB-C port the gadget's alone (plastron's board/smartpros dts: usbc0's usb_port_type 0, the HUSB311 Type-C chip and the OTG port's host off), so nothing gives 5 V out. (`src/device/smartpros_profile.c`, `.usb_5v`)

### Its 3D drawing

Yes where the profile has a `model` of its own.

### ZyperOS Installer

Yes where the installers' data has its row, or its image's boards or boot files name it.

### In a release

Yes where `config/devices` lists it, or the image that carries it.

- **R36H Pro Max** (Not yet): it comes with 1.1.3, and 1.1.2 is the newest release (`site/release.json`)

### Its page

Yes where `docs/devices/<id>.md` is there.

- **GKD Pixel 2** (Not yet): no `docs/devices/pixel2.md`
- **TrimUI Brick** (Not yet): no `docs/devices/brick.md`
- **R36S Plus** (On the R36S's): no `docs/devices/r36splus.md`; `docs/devices/r36s.md` names the R36S Plus
- **R36H** (On the R36S's): no `docs/devices/r36h.md`; `docs/devices/r36s.md` names the R36H
- **Powkiddy RGB20S** (On the R36S's): no `docs/devices/rgb20s.md`; `docs/devices/r36s.md` names the Powkiddy RGB20S
- **R46H** (On the R36S's): no `docs/devices/r46h.md`; `docs/devices/r36s.md` names the R46H
- **R36H Pro Max** (On the R36S's): no `docs/devices/r36hpromax.md`; `docs/devices/r36s.md` names the R36H Pro Max

### On the site

Yes where `site/devices.json` has its entry, or `site/handhelds/` a page with its name.
