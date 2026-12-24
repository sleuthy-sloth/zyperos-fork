# Ports

How a program that is not a core runs on a handheld: a port from PortMaster, a standalone emulator, the player's own PICO-8. It takes the whole handheld, so the launcher and Diatom step aside for it. Read this before you change `launch.sh`, the volume keys, or anything that a port must still do right.

## What counts as a port

A system's line in `config/systems.cfg` names its core. Two values are not cores:

| The line says | What it is | Where it is used |
|---|---|---|
| `port` | A port's own start script, as PortMaster installs it | The Ports shelf |
| `run:` and a script's path | A program of the card that gets the game's file as its argument | OpenBOR, the player's own PICO-8, a standalone emulator |

The launcher treats both the same way: it does not ask Diatom for anything. [How a game starts](game-start.md) is the other path, for a game in a core.

## From A to the port's first picture

1. **The launcher writes the request,** `/tmp/zyperos_port`: one line, with tabs between the program, the game's file, and what the port gets with it, such as the in-game menu.
2. **It draws the loading picture** and saves it as a file for the system's `splash`.
3. **The launcher ends.** A port needs the memory.
4. **`launch.sh` reads the request** in its loop and runs the port. [What runs beside the launcher](running.md#when-the-launcher-ends) has the loop.
5. **It stops Diatom,** and the music player too.
6. **For a PortMaster port,** it puts ZyperOS's own files back into PortMaster first. They are below.
7. **It holds the loading picture** on the screen, with `splash`, until the port draws.
8. **It starts `portkeys`,** which keeps the handheld's keys working. It is below.
9. **It starts the port:** in the script's own folder, as a new session, with bash.
10. **It waits** for the port to end.

The port runs as root, in a root of its own: the image's root is read only, so a port sees a small file system in memory laid over it, in a mount namespace that is the port's alone. A game that asks how much room there is before it saves gets a true answer.

## What a port gets

| Thing | What ZyperOS gives it |
|---|---|
| The display | The whole of it. On a panel that is mounted turned, the system's SDL turns each frame, so the port draws in landscape. |
| The buttons | SDL's mapping for this handheld's pad, from the handheld's `device.sh`. |
| The sound | The handheld's output, through the same equalizer as a game, and a Bluetooth headset if one is on. |
| `HOME` | The handheld's folder in `.userdata`. |
| OpenGL | By handheld. See below. |
| Libraries | The list in `plastron/buildroot/board/zyperos/ports-libs.txt`, which a check holds each image to. |

### OpenGL, by handheld

A handheld on Mesa has OpenGL ES 1.1, OpenGL ES 2.0 to 3.1 and desktop OpenGL, all through EGL, with no X11. A handheld on a closed GPU driver has that driver's OpenGL ES alone, so a port that needs desktop OpenGL must bring its own layer for it. ["OpenGL for ports"](../porting.md#1-boot-display-input) in the porting guide says which handheld is which, and which library names are there.

## PortMaster

PortMaster is the port store that Linux handhelds share. ZyperOS installs PortMaster from PortMaster's own releases, and PortMaster then installs each port.

- **On the card** it is `Roms/Ports/PortMaster`, with each port's script in `Roms/Ports`.
- **Every port reads `control.txt` first,** for where things are and which handheld it is on. PortMaster writes one for the system it believes it is on, and none of its own knows ZyperOS. So `launch.sh` copies ZyperOS's over it before each port. The source is `res/portmaster/control.txt`.
- **Each handheld says what it is** in `sd/pixel2/portmaster.txt` and its like: its name, its chip, its screen's size, its pad.
- **The install** is a page of the launcher, `src/pminstall.c`. It takes the files over HTTPS from PortMaster's releases alone, and checks each one's size and its sum. With no Wi-Fi, a copy in `Roms/Ports/PortMaster-offline` installs the same way.

## portkeys: the handheld while a port runs

The launcher and Diatom read the volume keys themselves, and both are stopped for a port. `tools/portkeys.c` takes their place:

| The player | What portkeys does |
|---|---|
| Presses a volume key | Changes the volume, and draws the bar over the port's picture. |
| Holds **MENU** and presses a volume key | Changes the brightness. |
| Presses **MENU** | Shows the in-game menu over the port, where the launcher asked for one in the request. |
| Presses **POWER** | Tells `launch.sh`, which ends the port and powers the handheld off. |
| Lets the battery run low | Shows a notice: save your game now. A port keeps no save state. |

### The menu over a port

1. `portkeys` stops the port, with a signal that freezes it where it is.
2. It saves the port's frame and lets go of the display.
3. It starts the launcher for the menu alone, which draws over that frame.
4. The launcher ends, and its exit status is the answer: Continue, Quit or power off. Any other status, a launcher that could not start too, is Continue.
5. `portkeys` takes the display back and lets the port go on.

The menu over a port has Continue and Quit. It has no Save and no Load.

### The way out when all else is stuck

**MENU** and **START** held for a second end the port. `tools/zyhome.c` asks first, with the same signal as the menu's Quit, and ends the port's whole group of programs after 8 seconds if it is still there.

## What a port does not have

- **No save states,** and no resume point: the port saves by itself or not at all.
- **No achievements,** no cheats, no second player.
- **No Sync** while it runs, and no music from the music player, but over the player's own PICO-8.
- **Its play time is counted** from its start to its end, by one short run of the launcher after it.

## Which handhelds have ports

A handheld has ports when its `device.sh` sets `HAS_PORTS`. Every handheld with an image of its own does, but the Anbernic RG35XX SP: port scripts are bash, and its image has none.

## For your change

- **A port must still end.** Whatever you add to the way a port starts, try **MENU** and **START** held, **POWER**, and Quit from the menu. Each one must end it and leave the handheld as it should be.
- **A new key while a port runs** is `tools/portkeys.c`, not the launcher: the launcher is not running.
- **A library that ports need** is a line in the list of plastron, not a file copied onto the card.
- **Nothing here names a handheld.** What one handheld has is a switch in its `device.sh`.
