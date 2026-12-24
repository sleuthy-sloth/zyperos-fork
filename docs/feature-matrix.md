# What each handheld has

<!-- tools/feature-matrix.py writes this file (make feature-matrix): edit the sources it names, never here -->

Every handheld in `config/handhelds`, one column each, and what it has, made by `tools/feature-matrix.py` from the files that say it: the handheld's profile (`src/device/<id>_profile.c`), its image's build (`src/device/<image>_build.c`) and Buildroot config (its flavor's defconfig and fragments), `config/devices`, the installers' data, its page and the site. `config/feature-gaps` says by hand what none of them does: why a cell is no Yes, in plain words, whether that is the hardware or work not done yet, and what waits for a try on a real one. `make check-feature-matrix` fails while this file is not what those files say, while a cell that is no Yes has no reason, while a profile field, a build helper or a plastron package has no row, and while a handheld's profile says it has what its image lacks the part for. A new handheld gets its column by itself; a new feature adds its row in `tools/feature-matrix.py` ([what a new handheld needs](porting.md#what-a-new-handheld-needs)).

- **Yes**, or how it has it: it is there.
- **Partly**, or how much: it has some of it.
- **Not tried yet**: it is built, and waits for somebody to try or measure it on a real one.
- **Not built yet**: the handheld could have it, and ZyperOS does not do it there yet.
- **No (hardware)**: the handheld lacks the part it needs.
- **No (by choice)**: it is left out on purpose, on every handheld.
- **In work**, under "Coming in 1.1.3": it is being made and is not in main yet (`config/feature-coming`). **Tried** there: somebody tried it on that handheld, and its record says so.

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
| Sound on a USB-C DAC | Yes | Not built yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not built yet | Not tried yet | Not tried yet |
| File Transfer over the cable | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Not tried yet |
| SSH over the cable | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Not tried yet |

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
| Screen Colors and Night Mode | Yes | Yes | Yes | Yes | Not built yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| GPU shaders | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| GPU consoles (N64, Dreamcast, PSP, Saturn) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Picture on a TV | No (hardware) | No (hardware) | No (hardware) | No (hardware) | Not built yet | No (hardware) | Not built yet | No (hardware) | No (hardware) | No (hardware) | Not built yet | No (hardware) | No (hardware) |

## Sound

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Speakers | Mono | Stereo | Stereo | Mono | Mono | Mono | Stereo | Mono | Mono | Mono | Stereo | Mono | Mono |
| Headphones noticed when they go in | Yes | Yes | Yes | No (hardware) | Not built yet | Yes | Not tried yet | Not built yet | Not built yet | Not built yet | Yes | Not built yet | Not built yet |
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
| Rumble in ports | Yes | Not built yet | Not built yet | No (hardware) | Not built yet | Not tried yet | Not built yet | No (hardware) | No (hardware) | Not tried yet | Not built yet | Not tried yet | Not tried yet |
| 32-bit ports | Yes | Not built yet | Not built yet | Yes | Not built yet | Yes | Not built yet | Yes | Yes | Yes | Not built yet | Yes | Yes |
| Desktop OpenGL for ports | Yes | Not built yet | Not built yet | Yes | Not built yet | Yes | Not built yet | Yes | Yes | Yes | Not built yet | Yes | Yes |
| PICO-8 Shader and Border | Yes | Yes | Yes | Yes | Not built yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Screen recording | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet |
| System Update | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

## Developer Tools

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| GPIO page | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| The USB port's 5 V | `otg_switch` | `axp2202-drivevbus` | `axp2202-drivevbus` | `vcc_host` | `usb0-vbus` | `otg_switch` | Not built yet | `vcc_host` | `vcc_host` | `vbus_otg` | `axp2202-drivevbus` | `vcc_host` | `vcc_host` |

## Coming in 1.1.3

In work, and not in main yet. A feature here gets its own row and its rule above when it is in main; until then every cell says In work, but for a handheld with a line of its own in `config/feature-coming`.

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Private Network with Meshnet | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Private Network with Tailscale | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Share Games | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Album backup to Immich | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| USB Wi-Fi adapter turned off with the handheld | In work | No (by choice) | No (by choice) | In work | No (by choice) | Tried | No (by choice) | In work | In work | In work | No (by choice) | In work | In work |
| Album on Wi-Fi File Transfer's page | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| MENU on a handheld with no MENU key | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Album | Tried | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Clock screensaver | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| PSP on Vulkan, with OpenGL ES to fall back on | Tried | Not built yet | Not built yet | Tried | Not built yet | In work | Not built yet | In work | In work | In work | Not built yet | In work | In work |
| Russian language | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Music player | Tried | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| A kernel that starts sooner | Yes | Not built yet | Not built yet | Tried | Not built yet | In work | Not built yet | In work | In work | In work | Not built yet | In work | In work |
| LED Lights can be Off on the R36S's clone boards | No (by choice) | No (by choice) | No (by choice) | In work | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) |
| Zyper's bubble after a restart opens Report a Bug | In work | In work | In work | Tried | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| A card without its closed files says what to do | No (by choice) | In work | In work | No (by choice) | No (by choice) | No (by choice) | In work | No (by choice) | No (by choice) | No (by choice) | In work | No (by choice) | No (by choice) |
| App store | In work | In work | In work | In work | Not built yet | In work | In work | In work | In work | In work | In work | In work | In work |
| Files, with its text editor | In work | In work | In work | In work | Not built yet | In work | In work | In work | In work | In work | In work | In work | In work |
| Book reader | In work | In work | In work | In work | Not built yet | In work | In work | In work | In work | In work | In work | In work | In work |
| Search page and All Games | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| A screenshot as a game's cover | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Starter games | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| MSX2 cartridges start with no BIOS brought | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Beehive packs | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work | In work |
| Vulkan for ports | In work | Not built yet | Not built yet | In work | Not built yet | Not built yet | Not built yet | In work | In work | In work | Not built yet | In work | In work |
| Save states for Java games | In work | Not built yet | Not built yet | In work | Not built yet | In work | Not built yet | In work | In work | In work | Not built yet | In work | In work |
| Save states in ports | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet |

- **Private Network with Meshnet** joins Connections. (branch `mesh-net`) ([Board #246](https://zyperos.com/board/246))
- **Private Network with Tailscale** joins Connections. (branch `mesh-tailscale`) ([Board #246](https://zyperos.com/board/246))
- **Share Games** joins Connections. ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901)) ([Board #19](https://zyperos.com/board/19))
- **Album backup to Immich** joins Connections. (branch `album-pr4`) ([Board #57](https://zyperos.com/board/57))
- **USB Wi-Fi adapter turned off with the handheld** joins Connections. ([pull request #1040](https://github.com/tarikbc/ZyperOS/pull/1040)) ([Board #289](https://zyperos.com/board/289))
  - TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro (No (by choice)): its Wi-Fi is built in, so it has no adapter to turn off.
  - BatleXP G350 (Tried): it was tried on a real G350. ([pull request #1040](https://github.com/tarikbc/ZyperOS/pull/1040))
- **Album on Wi-Fi File Transfer's page** joins Connections. ([pull request #1162](https://github.com/tarikbc/ZyperOS/pull/1162)) ([Board #281](https://zyperos.com/board/281))
- **MENU on a handheld with no MENU key** joins Controls. ([pull request #1220](https://github.com/tarikbc/ZyperOS/pull/1220)) ([Board #298](https://zyperos.com/board/298))
- **Album** joins Display. ([pull request #1162](https://github.com/tarikbc/ZyperOS/pull/1162)) ([Board #57](https://zyperos.com/board/57))
  - GKD Pixel 2 (Tried): an earlier build was measured on one, with 10,031 pictures. ([pull request #1162](https://github.com/tarikbc/ZyperOS/pull/1162))
- **Clock screensaver** joins Display. (branch `album-pr2`) ([Board #57](https://zyperos.com/board/57))
- **PSP on Vulkan, with OpenGL ES to fall back on** joins Display. ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091)) ([Board #140](https://zyperos.com/board/140)) ([Board #95](https://zyperos.com/board/95))
  - GKD Pixel 2, R36S (Tried): PSP's menu opened 12 times on one. ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
  - TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro (Not built yet): it draws PSP with OpenGL ES, as before.
- **Russian language** joins Display. ([pull request #1209](https://github.com/tarikbc/ZyperOS/pull/1209)) ([pull request #1066](https://github.com/tarikbc/ZyperOS/pull/1066)) ([Board #235](https://zyperos.com/board/235))
- **Music player** joins Sound. ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121)) ([Board #311](https://zyperos.com/board/311)) ([Board #18](https://zyperos.com/board/18)) ([Board #29](https://zyperos.com/board/29)) ([Board #61](https://zyperos.com/board/61))
  - GKD Pixel 2 (Tried): its Library, its shelf and an album's page were opened on one. ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **A kernel that starts sooner** joins Power and lights. (branch `r36s-lz4-kernel`) ([Board #353](https://zyperos.com/board/353))
  - GKD Pixel 2 (Yes): Packed this way already.
  - TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro (Not built yet): this work is for the R36S's and the G350's images.
  - R36S (Tried): its kernel started 0.19 s sooner on one. ([Board #353](https://zyperos.com/board/353))
- **LED Lights can be Off on the R36S's clone boards** joins Power and lights. (branch `r36s-light-off`) ([Board #275](https://zyperos.com/board/275))
  - GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max (No (by choice)): this is for the clone boards that start as an R36S, whose light has a line of its own.
- **Zyper's bubble after a restart opens Report a Bug** joins Power and lights. ([pull request #1185](https://github.com/tarikbc/ZyperOS/pull/1185)) ([Board #339](https://zyperos.com/board/339))
  - R36S (Tried): a crash of the launcher was said at the next start on one. ([pull request #1185](https://github.com/tarikbc/ZyperOS/pull/1185))
- **A card without its closed files says what to do** joins Storage. ([pull request #1218](https://github.com/tarikbc/ZyperOS/pull/1218)) ([Board #344](https://zyperos.com/board/344))
  - GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max (No (by choice)): its card has no closed files, which only the TrimUI handhelds need.
- **App store** joins Games and ports. (branch `apps-113`) ([Board #124](https://zyperos.com/board/124)) ([pull request #1221](https://github.com/tarikbc/ZyperOS/pull/1221))
  - Anbernic RG35XX SP (Not built yet): its image cannot start apps yet.
- **Files, with its text editor** joins Games and ports. (branch `tarikbc/app-files-551081`) ([Board #22](https://zyperos.com/board/22))
  - Anbernic RG35XX SP (Not built yet): it is an app, and its image cannot start apps yet.
- **Book reader** joins Games and ports. (branch `tarikbc/app-reader-17a8c8`) ([Board #253](https://zyperos.com/board/253))
  - Anbernic RG35XX SP (Not built yet): it is an app, and its image cannot start apps yet.
- **Search page and All Games** joins Games and ports. ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111)) ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90))
- **A screenshot as a game's cover** joins Games and ports. ([pull request #1162](https://github.com/tarikbc/ZyperOS/pull/1162)) ([Board #21](https://zyperos.com/board/21))
- **Starter games** joins Games and ports. (branch `starter-games`) ([Board #292](https://zyperos.com/board/292))
- **MSX2 cartridges start with no BIOS brought** joins Games and ports. ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174)) ([Board #316](https://zyperos.com/board/316))
- **Beehive packs** joins Games and ports. ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **Vulkan for ports** joins Games and ports. (branch `ports-vulkan`)
  - TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, TrimUI Brick Pro (Not built yet): its image does not build the part that these ports draw with.
- **Save states for Java games** joins Games and ports. (branch `port-states`) ([Board #80](https://zyperos.com/board/80))
  - TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro (Not built yet): its kernel cannot save a running program yet. ([pull request #1221](https://github.com/tarikbc/ZyperOS/pull/1221))
  - Anbernic RG35XX SP, TrimUI Smart Pro S (Not built yet): the launcher shows no rows for it there yet.
- **Save states in ports** joins Games and ports. ([Board #80](https://zyperos.com/board/80))

## Material

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R46H | R36H Pro Max |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Its 3D model | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not yet | Not yet | Yes | Yes | Not yet | Yes |
| Its 3D drawing (menu and tutorial) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its poster and thumb | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not yet | Not yet | Yes | Yes | Not yet | Yes |
| Its picture in the Music player | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not yet | Not yet | Yes | Yes | Not yet | Yes |
| Its page on the site | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes, In testing |
| Its share picture | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its README pictures | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its blog or launch article | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| In the user guide | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| ZyperOS Installer | Yes | Yes | Yes | Yes | Yes | Yes | Yes | On the R36S's card | On the R36S's card | Yes | Yes | On the R36S's card | On the R36S's card |
| Its developer page | Not yet | Not yet | Yes | Yes | Yes | Yes | Yes | On the R36S's | On the R36S's | On the R36S's | Yes | On the R36S's | On the R36S's |
| In a release | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not yet |

## Why not

The reason for each cell that is no Yes, for people who test; what the tool read for it is folded under it.

### Wi-Fi

- **GKD Pixel 2, BatleXP G350, R36H, Powkiddy RGB20S** (USB adapter): it has no Wi-Fi inside, so it takes a USB adapter.
- **R36S** (USB adapter): most have no Wi-Fi inside and take a USB adapter, and a few have one soldered on.
- **R46H** (USB adapter): some have Wi-Fi inside, and the others take a USB adapter.

<details><summary>How the table knows</summary>

Yes where the profile's `wifi` is `DEV_WIFI_BUILTIN`, Partly (a USB adapter) where it is `DEV_WIFI_ADAPTER`, No where it is `DEV_WIFI_NONE`.

- GKD Pixel 2: no radio of its own: Wi-Fi comes from a USB adapter in its port (its profile's `wifi` is `DEV_WIFI_ADAPTER`)
- R36S: A USB adapter on the OTG port, as the Pixel 2 takes one (docs/devices/r36s.md, "Wi-Fi"). Most boards have no radio of their own; some, the R36S-V22 for one, have an RTL8723BU soldered on the OTG port's own USB lines, which the system sees as an adapter in that port (rtl8xxxu, rtlwifi/rtl8723bu_nic.bin), so the answer is the same for both (`src/device/r36s_profile.c`, `.wifi`)
- BatleXP G350: No built-in radio; takes a USB Wi-Fi adapter on the top USB-C port (as on the Pixel 2 and R36S) (`src/device/g350_profile.c`, `.wifi`)
- R36H: No radio of its own (its trees have none); a USB adapter on the OTG port, as the R36S takes one (`src/device/r36h_profile.c`, `.wifi`)
- Powkiddy RGB20S: A USB adapter on the OTG port, as the R36S takes one: no tree for it names a radio, and its listings say an external Wi-Fi module. Tried on a unit with an RTL8821CU, as a hotspot and joining a network (`src/device/rgb20s_profile.c`, `.wifi`)
- R46H: Wi-Fi: an RTL8188ETV on some V20 boards, a USB adapter in the box of others; the trees name no radio, so a USB adapter, as the R36S takes one (docs/devices/r36s.md, "The R46H") (`src/device/r46h_profile.c`, `.wifi`)

</details>

### Hotspot (Wi-Fi File Transfer with no network)

- **Anbernic RG35XX SP** (Not tried yet): nobody has used its own network yet.
- **R36H Pro Max** (Not tried yet): it joined a network on the one unit tried, and its own network has not been tried. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where it has Wi-Fi and its image carries hostapd (the "has" line's `hostapd`, `plat_system_has`).

</details>

### Bluetooth

- **GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it has no Bluetooth radio.
- **Anbernic RG35XX SP** (Not built yet): its Wi-Fi chip has Bluetooth too, and ZyperOS does not run that half yet. ([Board #126](https://zyperos.com/board/126))

<details><summary>How the table knows</summary>

Yes where the profile's `bluetooth` is true.

- GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: its profile leaves `bluetooth` off (no Bluetooth)
- Anbernic RG35XX SP: the chip is an RTL8821CS; its image has no driver or tools for the radio; The RTL8821CS is on the board (plastron's kernel and firmware); no Bluetooth radio is built (`src/device/rg35xxsp_profile.c`, `.bluetooth`)

</details>

### NES Player 2

- **Anbernic RG35XX SP** (Not built yet): nobody has turned it on and played it there yet.
- **BatleXP G350** (Not tried yet): nobody has played it on a G350 yet.
- **R36H Pro Max** (Not tried yet): nobody has played it on one yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where the profile's `player2` is true (built and tried on it).

- Anbernic RG35XX SP: not built or tried on it (`src/device/rg35xxsp_profile.c`, `.player2`)

</details>

### Link Cable over Wi-Fi

- **Anbernic RG35XX SP** (Not built yet): nobody has turned it on and played it there yet.
- **BatleXP G350** (Not tried yet): nobody has played it on a G350 yet.
- **R36H Pro Max** (Not tried yet): nobody has played it on one yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where the profile's `link_wifi` is true.

- Anbernic RG35XX SP: its profile leaves `link_wifi` off (not tried on it)

</details>

### Link Cable over one USB-C cable

- **TrimUI Brick** (Not tried yet): nobody has joined a Brick and another handheld with a cable yet.
- **TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **BatleXP G350** (Not tried yet): nobody has played it on a G350 yet.
- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen another handheld on that port yet.
- **TrimUI Brick Pro** (Not tried yet): nobody has joined a Brick Pro and another handheld with a cable yet.
- **R36H Pro Max** (Not tried yet): nobody has tried its USB ports yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where the profile's `link_cable` is true: a port that can be the host for the other one.

- TrimUI Smart Pro: Not on the USB cable: its kernel is the Brick's, with the USB host (src/device/brick_profile.c), but its AXP2202's Type-C logic is off (TrimUI's own tree: pmu_usb_typec_used 0), so usbrole never sees a sink on its port and never makes it the host; and whether another handheld's port takes it for a sink to feed is not known (`src/device/smartpro_profile.c`, `.link_cable`)
- Anbernic RG35XX SP: its board's `etc/default/usbrole` says `ROLE=device`; its profile leaves `link_cable` off (its port is not a host for another)
- TrimUI Smart Pro S: Not on the USB cable: its port's role is its Type-C chip's (HUSB311), which no driver of this system runs yet, so usbrole could never make it the host (`src/device/smartpros_profile.c`, `.link_cable`)

</details>

### Sync

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image carries Syncthing (the "has" line's `syncthing`).

</details>

### Flash Drive

- **Anbernic RG35XX SP** (Not built yet): the program is there and kept off, because it does not know this handheld's USB port yet. ([Board #92](https://zyperos.com/board/92)) ([pull request #978](https://github.com/tarikbc/ZyperOS/pull/978))
- **TrimUI Smart Pro S** (Not built yet): its system can do it, and the program is not in yet. ([Board #366](https://zyperos.com/board/366)) ([pull request #1222](https://github.com/tarikbc/ZyperOS/pull/1222))
- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a computer on that port yet.
- **R36H Pro Max** (Not tried yet): nobody has tried its USB ports yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where its image carries usbdrive (the "has" line's `usbdrive`) and its start script runs it (`HAS_USBDRIVE` in `sd/<image>/device.sh`).

- Anbernic RG35XX SP: the board's own USB facts (`usbdrive.h`) are missing; its image carries usbdrive and its start script leaves it off (`sd/rg35xxsp/device.sh`, `HAS_USBDRIVE=0`: Flash Drive: its OTG port as a USB device is untried)
- TrimUI Smart Pro S: the board's own USB facts (`usbdrive.h`) are missing; its image does not carry usbdrive: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`) sets `BR2_PACKAGE_USBDRIVE`

</details>

### A phone's internet over USB

- **TrimUI Brick, TrimUI Brick Pro** (Not built yet): its system leaves out the driver of a phone's network.
- **TrimUI Smart Pro** (Not built yet): its USB port gives no power, so a phone does not start on it.
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **BatleXP G350** (Not tried yet): nobody has tried a phone on a G350 yet.
- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a phone on that port yet.
- **R46H** (Not tried yet): it works on the R36S, the R36H and the RGB20S, and nobody has tried it on an R46H yet.
- **R36H Pro Max** (Not tried yet): it works on the R36S, the R36H and the RGB20S, and nobody has tried its USB ports yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where its port can be a USB host (usbrole's `ROLE` in its board's `etc/default/usbrole`) and its kernel has the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`).

- TrimUI Brick, TrimUI Brick Pro: its kernel leaves out the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`)
- TrimUI Smart Pro: the Type-C logic of its AXP2202 is off, as in TrimUI's own tree, and its kernel leaves out the driver of a phone's network; its kernel leaves out the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`)
- Anbernic RG35XX SP, TrimUI Smart Pro S: its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)

</details>

### USB pads and keyboards

- **GKD Pixel 2, TrimUI Brick, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max** (Not built yet): its system leaves out the driver of USB pads and keyboards.
- **TrimUI Smart Pro** (Not built yet): its USB port gives no power, and its system leaves out the driver.
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.

<details><summary>How the table knows</summary>

Yes where its port can be a USB host and its kernel has `CONFIG_USB_HID`.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max: its kernel leaves out USB keyboards and pads (`CONFIG_USB_HID`)
- Anbernic RG35XX SP: its kernel has the drivers; its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)
- TrimUI Smart Pro S: its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)

</details>

### Sound on a USB-C DAC

- **TrimUI Brick, TrimUI Brick Pro** (Not built yet): its system leaves out USB sound.
- **TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **R36S** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an R36S yet.
- **BatleXP G350** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on a G350 yet.
- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has tried a DAC on that port yet.
- **R36H** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an R36H yet.
- **Powkiddy RGB20S** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an RGB20S yet.
- **R46H** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an R46H yet.
- **R36H Pro Max** (Not tried yet): nobody has tried its USB ports yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where its port can be a USB host and its kernel has `CONFIG_SND_USB_AUDIO`.

- TrimUI Brick, TrimUI Brick Pro: nothing on its board tells that a DAC is in, so `plat_usb_audio_present` says no too; its kernel's config leaves out `CONFIG_SND_USB_AUDIO`
- TrimUI Smart Pro: its kernel's config leaves out `CONFIG_SND_USB_AUDIO`
- Anbernic RG35XX SP, TrimUI Smart Pro S: its board's `etc/default/usbrole` says `ROLE=device`

</details>

### File Transfer over the cable

- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a computer on that port yet.
- **R36H Pro Max** (Not tried yet): nobody has tried its USB ports yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where its board's `usbgadget` script gives the cable a network of its own.

</details>

### SSH over the cable

- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a computer on that port yet.
- **R36H Pro Max** (Not tried yet): it works over Wi-Fi, and nobody has tried its USB ports yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where its image carries dropbear (its flavor's `IMAGE_NEEDS`).

</details>

### Home

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile's chords have `home_key` (a HOME key) or `home_chord` (MENU+START held).

</details>

### Brightness

Every handheld has it.

<details><summary>How the table knows</summary>

F1/F2 where the profile's `chords.bright` is `DEV_BRIGHT_KEYS`, else MENU with a volume key.

</details>

### Battery on the lights (L2+R2)

- **R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it has no lights that can show the battery's four levels.

<details><summary>How the table knows</summary>

Yes where the profile's `chords.battery_chord` is true.

- R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: its profile leaves `chords.battery_chord` off (L2+R2 flashes the level on lights of its own)

</details>

### Stick calibration

- **GKD Pixel 2, TrimUI Brick, Anbernic RG35XX SP** (No (hardware)): it has no sticks.

<details><summary>How the table knows</summary>

Yes where the profile's `stick_gains` is true.

- GKD Pixel 2, TrimUI Brick, Anbernic RG35XX SP: its profile leaves `stick_gains` off (no sticks whose reader takes a gain)

</details>

### Rumble

- **R36S, R36S Plus, R36H** (No (hardware)): it has no motor.
- **Anbernic RG35XX SP** (Not tried yet): it has a motor, and ZyperOS keeps it off until somebody has felt it.
- **R46H** (Not tried yet): nobody has felt it yet, and some units may have no motor.
- **R36H Pro Max** (Not tried yet): nothing shook on the one unit tried, so whether it has a motor is not known.

<details><summary>How the table knows</summary>

Yes where the profile's `rumble` is true.

- R36S, R36S Plus, R36H: None: ROCKNIX's R36S joypad sets no rumble and its tree has no pwm-vibrator (`src/device/r36s_profile.c`, `.rumble`)
- Anbernic RG35XX SP: The joypad's motor is on PWM channel 2 and the pad is its FF_RUMBLE device (plastron's dts: pwms "enable"; the kernel builds the single-ADC joypad driver): false until a unit has felt the buzz. (`src/device/rg35xxsp_profile.c`, `.rumble`)
- R36H Pro Max: its board has a motor's line; Its overlay names a motor's line, but the unit tried gave no vibration at any strength: on once one is felt (`src/device/r36hpromax_profile.c`, `.rumble`)

</details>

### FN Switch

- **GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it has no such switch.

<details><summary>How the table knows</summary>

Yes where the profile's `fn_switch` is true; the cell names `fn_switch_job`, its job on a new card.

- GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: its profile leaves `fn_switch` off (no FN switch)
- Anbernic RG35XX SP: no side switch (`src/device/rg35xxsp_profile.c`, `.fn_switch`)

</details>

### Screen

Every handheld has it.

<details><summary>How the table knows</summary>

The panel's pixels as the launcher draws them (the profile's `screen`, turned), and its other board's (`panel_twin`).

</details>

### Screen Colors and Night Mode

- **Anbernic RG35XX SP** (Not built yet): its display driver cannot change the colors yet.
- **BatleXP G350** (Not tried yet): nobody has looked at them on a G350 yet.

<details><summary>How the table knows</summary>

Yes where the profile's `screen_colors` is true (a gamma table between the frame and the panel): both rows follow it (`plat_night_here`).

- Anbernic RG35XX SP: it has no gamma table; This kernel has no gamma table: mainline sun4i-drm has no DRM GAMMA_LUT and does not build the sunxi node (/dev/disp), so the Screen Colors and Night Mode rows would offer controls that do nothing. (`src/device/rg35xxsp_profile.c`, `.screen_colors`)

</details>

### GPU shaders

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile's `gpu_shaders` is true (Diatom's old screens are a GPU's pass).

</details>

### GPU consoles (N64, Dreamcast, PSP, Saturn)

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile's `gpu_frames` is true.

</details>

### Picture on a TV

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it has no video output.
- **Anbernic RG35XX SP** (Not built yet): it has a mini HDMI port, and ZyperOS shows nothing on it yet. ([Board #101](https://zyperos.com/board/101)) ([pull request #955](https://github.com/tarikbc/ZyperOS/pull/955))
- **TrimUI Smart Pro S** (Not built yet): its USB-C port can carry a picture, and ZyperOS does not use it yet.
- **TrimUI Brick Pro** (Not built yet): its back USB-C port can carry a picture, and ZyperOS does not use it yet. ([Board #88](https://zyperos.com/board/88))

<details><summary>How the table knows</summary>

Yes where its device file moves the picture to a display that is plugged in (`plat_display_changed`).

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max: its device file moves the picture to no other display (`plat_display_changed`)
- TrimUI Smart Pro S: DisplayPort through its HUSB311 Type-C chip; its device file moves the picture to no other display (`plat_display_changed`)

</details>

### Speakers

Every handheld has it.

<details><summary>How the table knows</summary>

Mono where the profile's `speaker_mono` is true, else stereo; a mono case can have two speakers on the one path.

</details>

### Headphones noticed when they go in

- **R36S** (No (hardware)): its jack gives no signal, so headphones play and no mark shows.
- **Anbernic RG35XX SP** (Not built yet): ZyperOS reads no headphone jack on it, and whether it has one is to be looked at first.
- **TrimUI Smart Pro S** (Not tried yet): nobody has plugged headphones into a Smart Pro S yet.
- **R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (Not built yet): the R36S's card reads no jack, and nobody has looked whether this one gives a signal.

<details><summary>How the table knows</summary>

Yes where its device file reads the jack (`RK_JACK`, `plat_headphones_present`): the headphones' mark and their own volume.

- R36S: gpio2 PC6 reads high with a plug in and with none; `src/device/r36s.c` says `RK_JACK 0`
- Anbernic RG35XX SP: its tree says it has none, its maker's drawing shows one; its device file has no `plat_headphones_present`
- R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: `src/device/r36s.c` says `RK_JACK 0`

</details>

### Volume boost

- **R36S, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (4 of 6 cells): four steps are as loud as its speaker goes and still sounds good.

<details><summary>How the table knows</summary>

The profile's `boost_vol_cells`, or every handheld's 6 where it gives none; Partly where it gives fewer.

- R36S, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: Four of the boost's 3 dB cells: 12 dB over its top is test.7's first cell, as far as I want it (r36s_levels.h) (`src/device/r36s_profile.c`, `.boost_vol_cells`)

</details>

### Equalizer over ports

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image carries zyperos-eq.

</details>

### Charge Limit

- **TrimUI Smart Pro** (Not tried yet): it works on the Brick, and nobody has seen it stop a charge on a Smart Pro yet.
- **R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (No (hardware)): it charges through a chip of its own, which ZyperOS cannot stop.
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): the driver of its charger cannot stop at a level yet.

<details><summary>How the table knows</summary>

Yes where its kernel's charger driver takes a limit (a patch adds `charge_control_end_threshold`), unless the profile's `no_charge_limit` is true (a charger the system cannot stop).

- R36S, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: No Charge Limit: its DC port feeds a charger of its own, beside the RK817's, and no line in its stock tree turns it off. With a charger in, the RK817's charger says CHRG_OFF and its input reads 0 V while the battery's current stops being negative (test.8, 2026-11-30), so the RK817's limit holds nothing (docs/devices/r36s.md, "Charging") (`src/device/r36s_profile.c`, `.no_charge_limit`)
- Anbernic RG35XX SP: an AXP717; its charger's driver has no limit to set: no patch of its kernel adds `charge_control_end_threshold`
- BatleXP G350: No Charge Limit: proven on real hardware (2026-12-07) that charging goes through an external charger IC (dc-charger/online=1 while rk817-charger/online=0 and in=0 V), so RK817's charge-control threshold cannot stop charging (same hardware pattern as R36S). (`src/device/g350_profile.c`, `.no_charge_limit`)
- TrimUI Smart Pro S: its charger's driver has no limit to set: no patch of its kernel adds `charge_control_end_threshold`

</details>

### Saves before the battery cuts out

- **R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (Not tried yet): the battery's level alone turns it off until somebody measures how low its battery really goes.

<details><summary>How the table knows</summary>

The profile's `batt_empty_mv`: under it, the launcher saves and powers off; No where it gives none.

- R36S, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: the voltage where it cuts out under load; None until a real R36S's cutoff is measured: ROCKNIX's battery table for it (rk3326-gameconsole-r3xs.dtsi, the BSP's curve) puts 3.38 V at 20%, under the design minimum its trees give (3.50 V in its 20260901 release, 3.40 V since), so the Pixel 2's 3.45 V would power it off with a fifth of the battery left. The level's rule alone. (`src/device/r36s_profile.c`, `.batt_empty_mv`)
- Anbernic RG35XX SP: the voltage where it cuts out under load; None until a real SP's cutoff is measured: the level's rule alone (`src/device/rg35xxsp_profile.c`, `.batt_empty_mv`)
- BatleXP G350: the voltage where it cuts out under load; None until a real G350's battery cutoff is measured under load (`src/device/g350_profile.c`, `.batt_empty_mv`)

</details>

### LED Lights

- **R36S, R36S Plus, Powkiddy RGB20S** (4 of 6 parts): its one light shows charging, low battery and files moving, and cannot show levels.
- **Anbernic RG35XX SP, BatleXP G350** (No (hardware)): it has no lights that ZyperOS can set.
- **R36H, R46H** (Not tried yet (4 of 6 parts)): nobody has seen its light on yet.
- **R36H Pro Max** (Not tried yet (4 of 6 parts)): nobody has seen its light on yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

The parts of MENU > LED Lights the profile's `side_lights` shows: Yes for all 6, Partly for some, No for none.

- R36S, R36S Plus: Its one light, red or green on one line (gpio2 PB5) and never dark, shows what a colour can say: the charging (red, green when full), the low battery's red flash, files moving and Done, the sparkle. Not Battery Level's four steps or the volume's eight (docs/devices/r36s.md, "The light") (`src/device/r36s_profile.c`, `.side_lights`)
- Anbernic RG35XX SP: its profile leaves `side_lights` off (no lights of its own)
- BatleXP G350: No side LEDs on the G350: hide MENU > Side Lights (`src/device/g350_profile.c`, `.side_lights`)
- R36H: The V21's tree has the R36S V21's light line (the BSP charger's bat_low_gpio, gpio2 PB5); the V20's has none, as the R36S V12's. Not yet seen lit on an R36H (`src/device/r36h_profile.c`, `.side_lights`)
- Powkiddy RGB20S: One light, on the R36S's line (gpio2 PB5): its tree keeps that one and deletes the other, as it has only the one (`src/device/rgb20s_profile.c`, `.side_lights`)
- R46H: Both boards' trees have the R36S V21's light line (the BSP charger's bat_low_gpio, gpio2 PB5); the maker's picture names a light beside START. Not yet seen lit on an R46H (`src/device/r46h_profile.c`, `.side_lights`)
- R36H Pro Max: The R36S's light line; its case has one light beside the glass. Its colours are not reported yet (`src/device/r36hpromax_profile.c`, `.side_lights`)

</details>

### LED Lights' Color

- **GKD Pixel 2, Anbernic RG35XX SP, BatleXP G350** (No (hardware)): it has no lights of more than one color that ZyperOS can set.
- **TrimUI Brick** (No zones): all its lights have one color together, until somebody says which light is where.
- **R36S, R36S Plus, Powkiddy RGB20S** (One light, two colors): it has one light, red or green.
- **R36H, R46H** (Not tried yet (One light, two colors)): nobody has seen its light on yet.
- **R36H Pro Max** (Not tried yet (One light, two colors)): nobody has seen its light on yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

Yes where the profile's `rgb_lights` is true, with the zones of its `light_zones`; Partly where it names no zones, or where its one light has two colors (`one_light`).

- GKD Pixel 2, Anbernic RG35XX SP, BatleXP G350: its profile leaves `rgb_lights` off (its lights are not RGB)
- TrimUI Brick: RGB, with Color, Effect and Brightness at rest; no zones, since which LED is where is not seen on a unit yet (`src/device/brick_profile.c`, `.rgb_lights`)
- R36S, R36S Plus: ...on one LED of two colours: LED Lights' Color where its tree names them (`src/device/r36s_profile.c`, `.one_light`)
- R36H: The V21's tree has the R36S V21's light line (the BSP charger's bat_low_gpio, gpio2 PB5); the V20's has none, as the R36S V12's. Not yet seen lit on an R36H (`src/device/r36h_profile.c`, `.one_light`)
- Powkiddy RGB20S: One light, on the R36S's line (gpio2 PB5): its tree keeps that one and deletes the other, as it has only the one (`src/device/rgb20s_profile.c`, `.one_light`)
- R46H: Both boards' trees have the R36S V21's light line (the BSP charger's bat_low_gpio, gpio2 PB5); the maker's picture names a light beside START. Not yet seen lit on an R46H (`src/device/r46h_profile.c`, `.one_light`)
- R36H Pro Max: The R36S's light line; its case has one light beside the glass. Its colours are not reported yet (`src/device/r36hpromax_profile.c`, `.one_light`)

</details>

### Hardware watchdog

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image carries hwdog.

</details>

### How long POWER is held to turn it on

- **TrimUI Brick** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Brick yet. ([Board #345](https://zyperos.com/board/345))
- **TrimUI Smart Pro** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Smart Pro yet. ([Board #345](https://zyperos.com/board/345))
- **Anbernic RG35XX SP** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on an RG35XX SP yet. ([Board #345](https://zyperos.com/board/345))
- **BatleXP G350** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on a G350 yet. ([Board #345](https://zyperos.com/board/345))
- **TrimUI Smart Pro S** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Smart Pro S yet. ([Board #345](https://zyperos.com/board/345))
- **R36S Plus** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an R36S Plus yet. ([Board #345](https://zyperos.com/board/345))
- **R36H** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an R36H yet. ([Board #345](https://zyperos.com/board/345))
- **Powkiddy RGB20S** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an RGB20S yet. ([Board #345](https://zyperos.com/board/345))
- **TrimUI Brick Pro** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Brick Pro yet. ([Board #345](https://zyperos.com/board/345))
- **R46H** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an R46H yet. ([Board #345](https://zyperos.com/board/345))
- **R36H Pro Max** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an R36H Pro Max yet. ([Board #345](https://zyperos.com/board/345))

<details><summary>How the table knows</summary>

The times of the power chip the profile's `pwron` names: MENU > Power Button > Turn On.

- TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro: from its chip's datasheet

</details>

### Safe power off from a freeze

- **GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (Not built yet): holding POWER in a freeze cuts the power without saving the card first.
- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not tried yet (Held 6 s)): nobody has held POWER through a freeze on one yet. ([Board #250](https://zyperos.com/board/250))

<details><summary>How the table knows</summary>

Yes where its inittab gives hwdog `-p`: POWER held that long saves the card and turns it off, before the power chip cuts the power itself.

- GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max: how long its power chip takes to cut it is to be read first; its inittab gives `hwdog` no `-p`

</details>

### Temperature

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile names its `thermal_zones`.

</details>

### Slow Down At

- **TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): it slows down when it is hot at a heat of its own, which no menu row moves yet.

<details><summary>How the table knows</summary>

Yes where the profile's `throttle` names its kernel's trip; the cell is where it stands on a new card.

- TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro: its kernel's trips are at other degrees than the RK3326's; its profile's `throttle` is left out: its kernel's own trips stay as they are

</details>

### Sleep

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max** (No (by choice)): Auto Off and POWER turn it off, and the next start comes back to the game.

<details><summary>How the table knows</summary>

Yes where the launcher suspends the system (`/sys/power/state`).

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max: nothing in the launcher suspends the system

</details>

### Closing the lid

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max** (No (hardware)): it has no lid.
- **Anbernic RG35XX SP** (Not built yet): a closed lid is to pause the game and turn the screen off, and ZyperOS does not notice it yet.

<details><summary>How the table knows</summary>

Yes where its device file reads its lid's switch (`SW_LID`).

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max: its device file reads no lid switch (`SW_LID`)

</details>

### Second card slot

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (No (hardware)): it has one card slot.
- **Anbernic RG35XX SP** (Not built yet): it has a second slot, and ZyperOS does not read it yet.
- **Powkiddy RGB20S, R46H** (Not tried yet (TF2)): nobody has tried a card in it yet.
- **R36H Pro Max** (Not tried yet (TF2)): nobody has tried a card in it yet. ([Board #91](https://zyperos.com/board/91))

<details><summary>How the table knows</summary>

The second slot's name where the profile's `card_slots` is 2.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro: one card slot (its profile's `card_slots`)

</details>

### PortMaster ports

- **Anbernic RG35XX SP** (Not built yet): its system has none of the parts that ports need yet. ([Board #117](https://zyperos.com/board/117))

<details><summary>How the table knows</summary>

Yes where its image's build carries PortMaster (`DEV_HELPER_PORTS`) and portkeys over a port (`DEV_HELPER_PORTKEYS`).

- Anbernic RG35XX SP: no bash among them; its image's build (`src/device/rg35xxsp_build.c`) carries no PortMaster (`DEV_HELPER_PORTS`)

</details>

### Rumble in ports

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): a port asks the pad for rumble, and this one's pad offers none yet. ([Board #128](https://zyperos.com/board/128)) ([pull request #1168](https://github.com/tarikbc/ZyperOS/pull/1168))
- **R36S, R36S Plus, R36H** (No (hardware)): it has no motor.
- **Anbernic RG35XX SP** (Not built yet): it runs no ports yet. ([Board #117](https://zyperos.com/board/117))
- **BatleXP G350, Powkiddy RGB20S** (Not tried yet): it rumbles in games, and nobody has said yet that it does in a port.
- **R46H** (Not tried yet): nobody has felt it yet, and some units may have no motor.
- **R36H Pro Max** (Not tried yet): nothing shook on the one unit tried, so whether it has a motor is not known.

<details><summary>How the table knows</summary>

Yes where it runs ports, the profile's `rumble` is true and its pad's driver has force feedback, which is what a port asks.

- TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro: its pad's driver has no force feedback
- R36S, R36S Plus, R36H, R36H Pro Max: its profile's `rumble` is off
- Anbernic RG35XX SP: its image's build (`src/device/rg35xxsp_build.c`) carries no PortMaster (`DEV_HELPER_PORTS`)

</details>

### 32-bit ports

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): the driver of its graphics chip is its maker's, for 64-bit programs alone. ([Board #81](https://zyperos.com/board/81))
- **Anbernic RG35XX SP** (Not built yet): it runs no ports yet. ([Board #117](https://zyperos.com/board/117))

<details><summary>How the table knows</summary>

Yes where its image carries the 32-bit libraries (`lib32`).

- TrimUI Brick, TrimUI Brick Pro: its image does not carry the 32-bit libraries: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`) sets `BR2_PACKAGE_LIB32`
- TrimUI Smart Pro: its image does not carry the 32-bit libraries: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`) sets `BR2_PACKAGE_LIB32`
- Anbernic RG35XX SP: its image does not carry the 32-bit libraries: no file of its config (`plastron/buildroot/configs/rg35xxsp_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/rg35xxsp/rg35xxsp.config`) sets `BR2_PACKAGE_LIB32`
- TrimUI Smart Pro S: its image does not carry the 32-bit libraries: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`) sets `BR2_PACKAGE_LIB32`

</details>

### Desktop OpenGL for ports

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): the driver of its graphics chip is its maker's, which has no desktop OpenGL.
- **Anbernic RG35XX SP** (Not built yet): it runs no ports yet. ([Board #117](https://zyperos.com/board/117))

<details><summary>How the table knows</summary>

Yes where it runs ports and its image carries libglvnd, which gives a port Mesa's desktop OpenGL.

- TrimUI Brick, TrimUI Brick Pro: its image does not carry libglvnd, desktop OpenGL's library: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`) sets `BR2_PACKAGE_LIBGLVND`
- TrimUI Smart Pro: its image does not carry libglvnd, desktop OpenGL's library: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`) sets `BR2_PACKAGE_LIBGLVND`
- Anbernic RG35XX SP: its image's build (`src/device/rg35xxsp_build.c`) carries no PortMaster (`DEV_HELPER_PORTS`)
- TrimUI Smart Pro S: its image does not carry libglvnd, desktop OpenGL's library: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`) sets `BR2_PACKAGE_LIBGLVND`

</details>

### PICO-8 Shader and Border

- **Anbernic RG35XX SP** (Not built yet): your own PICO-8 runs as a port, and it runs no ports yet. ([Board #117](https://zyperos.com/board/117))

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_P8FX`.

- Anbernic RG35XX SP: its image's build (`src/device/rg35xxsp_build.c`) carries no `DEV_HELPER_P8FX`

</details>

### Screen recording

- **GKD Pixel 2** (Not built yet): it is built for 2D systems inside one game and measured on the Pixel 2, and a recording of the whole system is under study. ([Board #343](https://zyperos.com/board/343)) (branch `album-pr3`)
- **TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): it is built for 2D systems inside one game and is on in test versions only until a log shows that a recording loses nothing on it, and a recording of the whole system is under study. ([Board #343](https://zyperos.com/board/343)) (branch `album-pr3`)
- **R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R46H** (Not built yet): it is built for 2D systems inside one game on the R36S's chip, and a recording of the whole system is under study. ([Board #343](https://zyperos.com/board/343)) (branch `album-pr3`)
- **R36H Pro Max** (Not built yet): it has the R36S's chip, and follows once a recording is measured on that. ([Board #343](https://zyperos.com/board/343))

<details><summary>How the table knows</summary>

Yes where the profile's `rec_systems` lists the systems measured to run as well with a recording as without.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R46H, R36H Pro Max: no recorder in this tree: the profile has no `rec_systems`

</details>

### System Update

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_UPDATE`.

</details>

### GPIO page

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile has its `gpio` table.

</details>

### The USB port's 5 V

- **TrimUI Smart Pro S** (Not built yet): its USB port gives no power yet.

<details><summary>How the table knows</summary>

The regulator the profile's `usb_5v` names.

- TrimUI Smart Pro S: The port's 5 V: none in this image. Its tree keeps the USB-C port the gadget's alone (plastron's board/smartpros dts: usbc0's usb_port_type 0, the HUSB311 Type-C chip and the OTG port's host off), so nothing gives 5 V out. (`src/device/smartpros_profile.c`, `.usb_5v`)

</details>

### Its 3D model

- **R36S Plus, R36H, R46H** (Not yet): shown with the R36S's model; its own is still to build.

<details><summary>How the table knows</summary>

Yes where `design/handhelds/models/` has its own `.glb` and the script that makes it (the `model` part of a complete port).

- R36S Plus: `make check-port-complete` misses design/handhelds/models/r36splus.glb; tools/build-r36splus-model.py
- R36H: `make check-port-complete` misses design/handhelds/models/r36h.glb; tools/build-r36h-model.py
- R46H: `make check-port-complete` misses design/handhelds/models/r46h.glb; tools/build-r46h-model.py

</details>

### Its 3D drawing (menu and tutorial)

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile has a `model` of its own.

</details>

### Its poster and thumb

- **R36S Plus, R36H, R46H** (Not yet): shown with the R36S's model; its own is still to build.

<details><summary>How the table knows</summary>

Yes where `design/handhelds/models/` has its own `-poster.webp` and `-thumb.png`.

- R36S Plus: `make check-port-complete` misses design/handhelds/models/r36splus-poster.webp; design/handhelds/models/r36splus-thumb.png
- R36H: `make check-port-complete` misses design/handhelds/models/r36h-poster.webp; design/handhelds/models/r36h-thumb.png
- R46H: `make check-port-complete` misses design/handhelds/models/r46h-poster.webp; design/handhelds/models/r46h-thumb.png

</details>

### Its picture in the Music player

- **R36S Plus, R36H, R46H** (Not yet): shown with the R36S's model; its own is still to build.

<details><summary>How the table knows</summary>

Yes where `design/handhelds/models/` has its own `-music.png`.

- R36S Plus: `make check-port-complete` misses design/handhelds/models/r36splus-music.png
- R36H: `make check-port-complete` misses design/handhelds/models/r36h-music.png
- R46H: `make check-port-complete` misses design/handhelds/models/r46h-music.png

</details>

### Its page on the site

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `site/devices.json` has its entry, or `site/handhelds/` a page with its name.

</details>

### Its share picture

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `site/og/` has the picture a link to its page shows, in each language (the `card` part).

</details>

### Its README pictures

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where README.md names it under "The handhelds", and `res/readme/` has the screenshots of a handheld with its own image (the `readme` and `row` parts).

</details>

### Its blog or launch article

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where a post of `site/blog/`, or a draft there, names it (the `blog` part).

</details>

### In the user guide

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `docs/guide.md` names it (the `guide` part).

</details>

### ZyperOS Installer

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the installers' data has its row, or its image's boards or boot files name it.

</details>

### Its developer page

- **GKD Pixel 2, TrimUI Brick** (Not yet): what is known about its hardware is on no page of its own yet.
- **R36S Plus, R36H, Powkiddy RGB20S, R46H, R36H Pro Max** (On the R36S's): what is known about its hardware is in the R36S's notes.

<details><summary>How the table knows</summary>

Yes where `docs/devices/<id>.md` is there.

- GKD Pixel 2: no `docs/devices/pixel2.md`
- TrimUI Brick: no `docs/devices/brick.md`
- R36S Plus: no `docs/devices/r36splus.md`; `docs/devices/r36s.md` names the R36S Plus
- R36H: no `docs/devices/r36h.md`; `docs/devices/r36s.md` names the R36H
- Powkiddy RGB20S: no `docs/devices/rgb20s.md`; `docs/devices/r36s.md` names the Powkiddy RGB20S
- R46H: no `docs/devices/r46h.md`; `docs/devices/r36s.md` names the R46H
- R36H Pro Max: no `docs/devices/r36hpromax.md`; `docs/devices/r36s.md` names the R36H Pro Max

</details>

### In a release

- **R36H Pro Max** (Not yet): it comes with 1.1.3, and 1.1.2 is the newest release.

<details><summary>How the table knows</summary>

Yes where `config/devices` lists it, or the image that carries it.

- R36H Pro Max: `site/release.json`'s `latest`, and its page's `since`

</details>
