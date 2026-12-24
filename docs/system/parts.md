# The parts

ZyperOS is four programs and a small Linux system. This page says what each one is, where its code is in the repository, and where it ends up on a handheld. Read it first: every other page names these parts.

## The short answer

| The part | What it does | Its code |
|---|---|---|
| The launcher | Every screen you see that is not a game: the home, the shelves, the menus, the settings. | [`src/`](../../src) |
| Diatom | It runs the emulator cores. A game's picture, sound, saves and save states are its work. | [`diatom/`](../../diatom) |
| plastron | The Linux system under both: the loader, the kernel, the drivers and the first picture. | [`plastron/`](../../plastron) |
| The card's scripts | They start the launcher and Diatom, and start a port when you pick one. | [`sd/`](../../sd) |
| System Update | It fetches a new version, checks it, switches to it, and goes back if it does not start. | [`update/`](../../update) |

The launcher and Diatom are written in C on SDL2. The scripts are shell. The build is make, shell and Python.

## Two places on the card

A handheld starts from a microSD card. ZyperOS is in two places on it, and the two are updated apart.

| | The system image | The `ZyperOS` folder |
|---|---|---|
| Where | Its own partition. There are two of them, slot A and slot B. | On the games partition, beside `Roms` and `Saves`. |
| What is in it | The kernel, the drivers, the programs that start the handheld. | The launcher, Diatom, the cores, the pictures and sounds, the scripts. |
| Can it change while it runs | No. It is read only. | Yes. |
| Made from | `plastron/` | `src/`, `diatom/`, `sd/`, `res/`, `design/` |
| Updated by | A system update, into the slot that is not running. | An update of the folder, which is much smaller and comes more often. |

So most changes to ZyperOS reach a handheld with no new system: a new launcher is one folder.

[From power-on to the home](start.md) follows both through a start, step by step.

## The launcher

One program, `zyperos.elf`. It draws with SDL2 on a canvas that is 768 units high on every handheld, so one layout fits a 4:3, a 16:9 and a square screen.

It never asks which handheld it runs on. Each handheld has a profile, a file of facts: its screen, its buttons as the case prints them, what it has and what it lacks. A screen reads the profile.

| To change | Look in |
|---|---|
| A screen or a menu | `src/`. Most screens are one file whose name ends in `_screen.c`. |
| A word on a screen | `res/strings/`. Each string is there one time, in every language. |
| A color, a size or a sound | `design/`. The code's values are made from it and are never typed in by hand. |
| What a handheld has | `src/device/`. Each handheld has its own files there. |

## Diatom

Diatom is the program that loads an emulator core and runs a game with it. It is started one time, when the handheld starts, and then waits. When you press **A** on a game, the launcher gives it the screen and one line of text: which core, which game, which save state. So a game starts with no program to load first.

The cores themselves are not in this repository. The build fetches each one at a set version. Diatom has its own license, the Mozilla Public License 2.0, and its own Makefile.

## plastron

plastron is the name of the Linux system. It is built with Buildroot. For each system image it has one folder with the kernel's settings, the device tree, the loader and the layout of the card.

| To change | Look in |
|---|---|
| A kernel option or a driver of one handheld | `plastron/buildroot/board/`, in that image's folder |
| What starts when the handheld starts | `plastron/buildroot/board/zyperos/rootfs-overlay/etc/inittab` |
| A small system program (the logo, the watchdog, the battery lights) | `plastron/buildroot/package/` |

## The rest of the repository

| Folder | What it is |
|---|---|
| [`config/`](../../config) | The list of systems and their cores, the list of handhelds, and each image's build settings. |
| [`design/`](../../design) | The one source of the look: colors, sizes, typefaces, sounds, pixel art, and the tools that make the code's values from them. |
| [`res/`](../../res) | What the launcher loads as it is: the strings, the menu music, the pages of File Transfer, the update keys. |
| [`mk/`](../../mk) | The build's own scripts. They are not on a handheld. |
| [`tools/`](../../tools) | The checks, the release tools, and helpers for work with a handheld. |
| [`installer/`](../../installer) | ZyperOS Installer for a computer, which writes a card. Rust and Tauri. |
| [`android/`](../../android) | ZyperOS Installer for an Android phone or handheld. |
| [`simulator/`](../../simulator) | The Simulator: a handheld on a Mac's screen, with ZyperOS in a virtual machine. |
| [`portal/`](../../portal) | The Board, zyperos.com/board, where every bug and idea is tracked. |
| [`site/`](../../site) | zyperos.com. |
| [`docs/`](..) | These pages, the player's guide, and the notes of each port. |

## Words you will meet

| Word | What it means |
|---|---|
| Shelf | A row of games or of systems on the screen. |
| Slot | One of the two partitions that can hold the system. One runs, and the other waits for the next system update. |
| Port | A game made for Linux itself, which runs as its own program and not in a core. |
| Profile | The file of facts about one handheld. |
| Core | An emulator built as a library, which Diatom loads. |
| Desk mode | The launcher in a window on your computer, drawn as a handheld. |
| The Board | zyperos.com/board. Every change starts with an item there. |
