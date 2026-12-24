# Words we use

The names you meet in the code, in a pull request and on the Board, each with what it means and where it lives. Some are ZyperOS's own, and some are common words that mean one exact thing here.

## The programs

| Word | What it is | Where |
|---|---|---|
| ZyperOS | The whole: four programs and a small Linux system, for retro handhelds. | The repository |
| Zyper | The dog that ZyperOS is named after. He is its mark, drawn in pixel art, and he teaches the buttons in the tutorial. | `src/zyper.h` |
| The launcher | Every screen that is not a game: the home, the shelves, the menus, the settings. | `src/` |
| Diatom | The program that loads an emulator core and runs a game with it. It starts once and waits for the launcher to hand it a game. | `diatom/` |
| A core | An emulator built as a library, which Diatom loads. The cores are not in the repository: the build fetches them. | `mk/fetch-vendor.sh` |
| plastron | The Linux system under the launcher and Diatom: the loader, the kernel, the drivers, the first picture. It is built with Buildroot. | `plastron/` |
| splash | The program that draws the boot animation, until the launcher takes the screen. | `plastron/buildroot/package/splash/` |
| The resident | Diatom, kept running between games. `src/resident.c` is the launcher's side of the socket to it. | `src/resident.c` |
| portkeys | The program that keeps the volume keys working while a port runs. | `tools/portkeys.c` |

## On the screen

| Word | What it is |
|---|---|
| The home | The launcher's first screen, with the systems. It has three layouts: Spotlight, Gallery and Grid. |
| A system | A console: the NES, the PlayStation. It has its folder under `Roms/`, its core and its kinds of file (`config/systems.cfg`). "The system" with no console in sight is the Linux system image. |
| A shelf | A row of games or of systems on the screen. In the strings, the shelf is a system's games. |
| MENU | A button on the handheld, and the menu it opens. It is never translated. |
| The in-game menu | What **MENU** opens over a running game. |
| The tutorial | The first thing ZyperOS shows on a new card: Zyper teaches each button. The code calls it the tour (`src/tour.h`). |
| A port | A game made for Linux itself, which runs as its own program and not in a core. Porting is something else: bringing ZyperOS to a handheld it does not run on yet. |
| File Transfer | The card's folders in a web browser, over Wi-Fi or the USB cable, behind a PIN. |
| Flash Drive | The card's games drive as a USB drive on a computer. |
| Developer Mode | How a player turns on SSH on a release, on purpose: hold **L2** and **R2** for five seconds on About's first page. |
| Achievements | RetroAchievements, as the screen names them. The code and the card's folders say cheevos (`src/cheevos.h`). |

## The card and updates

| Word | What it is |
|---|---|
| The card | The microSD card the handheld starts from. ZyperOS is on it twice: the system image in its own partitions, and the `ZyperOS` folder on the games drive, beside `Roms`. |
| A slot | One of the two partitions that can hold the system. One runs, and the other waits for the next system update. A game's save slots are another thing. |
| bootstate.txt | A small text file on the boot partition. It says which slot starts, and whether that slot is on trial. |
| System Update | How a handheld updates itself. It fetches a new version, checks it, switches to it, and goes back if it does not start. |
| A pack | The file System Update fetches: every file of the `ZyperOS` folder, one after the other, with a signed list. A second pack holds the system image. |
| The payload | The files of the card's `ZyperOS` folder, put together by the build (`mk/payload.sh`). |
| The Stable channel, the Test channel | What System Update offers: releases alone, or release candidates too. |

## Handhelds

| Word | What it is |
|---|---|
| A handheld | The thing in your hand. `config/handhelds` lists each one the code knows, by its id. |
| A device | The code's word for a handheld. `config/devices` lists the ids that a release has files for: fewer, because one image can carry several handhelds. |
| A board | The hardware inside: one model of a handheld can have several. Also the folder of a kernel and a loader, `plastron/buildroot/board/`. With a capital B, the Board is the website. |
| A profile | The file of facts about one handheld: its name, its screen, its buttons, what it has (`src/device/profile.h`). Shared code asks the profile, never which handheld it is. |
| A platform file | The file that knows the hardware, behind `src/platform.h`. |
| px2 | Short for the GKD Pixel 2. `tools/px2` and the `px2-` tools work on a handheld over SSH, or on the virtual machine. |

## With no handheld

| Word | What it is |
|---|---|
| Desk mode | The launcher in a window on your computer, drawn as a handheld: `make desk`. |
| The Simulator | A Mac app that draws a GKD Pixel 2, with the whole of ZyperOS running in QEMU on its screen. |
| The virtual machine | ZyperOS on QEMU's arm64 machine, in place of a Pixel 2. |
| The pseudo-locale | `xx`, a language that does not exist: every string longer and in brackets, to find a text that does not fit. |

## Work, checks and releases

| Word | What it is |
|---|---|
| The Board | zyperos.com/board. Every change starts with an item there. |
| An item | One bug or one idea on the Board. It goes from New to Accepted, In progress, Ready to test and Released. |
| A claim | Your name on an item, after you pressed Work on it. |
| Bones | The Board's points for help. |
| A check | A test of one thing, run with `make` and its name: `make check-strings`. `make check` runs them all. |
| Preflight | `make preflight`: the checks that take under a minute, and every check that reads what you changed. |
| A merge train | Several pull requests put on main together and checked once (`tools/merge-train.py`). The gate is that run of every check. |
| The pixel gate | A check that a change which means to alter nothing on the screen draws the same pixels as main. |
| A release candidate | The version testers try before a release: `v1.1.3-rc.2`. |
| A test card | One card image, made to try one change on one handheld before it goes into a release. |
| A test kit | How a new handheld is tested before it joins `config/devices`: a pre-release with its own installer. |

## Words and looks

| Word | What it is |
|---|---|
| A string | A text the launcher shows. It has an ID, and `res/strings/` holds it in every language. |
| A token | A named value of the design: a color, a size, a time. It is typed once, in `design/tools/designdef.py`, and the code uses the name. |
| Beard, Salt & Pepper | The light theme and the dark theme. |
| Lexend | The typeface of the whole interface. |
| `design/export/` | The pictures at the sizes each part wants, written by `make design`. Never change one by hand. |
