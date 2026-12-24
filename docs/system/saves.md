# Saves and save states

Where a player's progress goes, what each kind of save holds, when each is written, and what makes it safe. Read it before you change anything on the way into or out of a game, or anything that moves files on the card.

## Two kinds

| | The battery save | A save state |
|---|---|---|
| What it is | The game's own save, as a cartridge's battery or a memory card kept it. | The whole machine, frozen at one moment. |
| Who decides when | The game: at a save point, or when it likes. | The player, or ZyperOS at the end of a game. |
| Its file | `.srm` | `.state` |
| Where | `Saves/` | `.userdata/shared/.zyperos/`, in a folder for each system |
| Good across cores | Yes. It is the console's own format. | No. It belongs to one core, and to its version. |

The first is the one that must never be lost. The second is a convenience. Everything below follows from that order.

## The battery save

Diatom reads the battery save when a game loads, before anything else, and writes it while the game runs. `diatom/src/save.c` is all of it.

- **Its name** is the game's file name with `.srm` in place of its ending: `Roms/NES/Zelda.nes` saves to `Saves/Zelda.srm`. The core's name is not in it, so another core for the same system reads the same save.
- **A game with no battery makes no file.** An empty `.srm` is never written.
- **It is compared every eighth frame,** and written only when it changed, at most one time a second. The write is on a thread of its own, so the game does not wait for the card.
- **At the end of a game the write is done in line,** before the program goes on, so that nothing is left in a queue.
- **A clock is a file beside it.** A cartridge with a clock keeps it in a `.rtc` file with the same name.

### Safe against a power cut

A save is written to a new file with `.tmp` at its end, pushed to the card, and then renamed over the old one. The rename is the moment the save changes. A power cut can lose the new save. It cannot leave half of one in the place of the old one.

### With Sync on

Sync keeps a player's saves the same on several handhelds. With it on, a game's battery save is in a folder for its system, `Saves/` and then the system's folder under `Roms/`, and the launcher tells Diatom that folder for the game. A newer save is fetched before the game starts, and the save is sent when the game ends. Sync never runs while a game runs.

### Cores with files of their own

Some cores keep their saves in the console's own files, and not in an `.srm`. Diatom gives every core the `Saves` folder and the `Bios` folder, and these keep files of their own there:

| System | Where its saves are |
|---|---|
| PSP | `Saves/PSP/SAVEDATA`, the PSP's own memory stick files |
| Arcade, in FinalBurn Neo | `Saves/fbneo` |
| Arcade, in MAME 2003-Plus | `Saves/mame2003-plus` |
| Dreamcast | Its memory unit is a file in `Bios/dc`, where the core looks for it. The standalone emulator keeps its own in `Saves/flycast`. |
| PICO-8 | `Saves/cdata` |

`config/systems.cfg` says it for each system in the comment above its line. Delete Game knows each of these places, in `src/gamedel.c`: a core with a new place of its own needs a line there.

## Save states

A save state is one file: a header, the core's own bytes, and two small parts at the end. `diatom/src/statefile.h` is the format.

| Part | What it holds |
|---|---|
| The header | The mark `DIATOMST`, the format's version, the core's name and the core's version. |
| The core's bytes | What the core gave when it was asked for its state, packed with LZ4. |
| Achievement progress | Where the game's achievements stood. |
| The save mark | The size and the time of the battery save when the state was made. |

### Where they are

`.userdata/shared/.zyperos/`, then the system's folder, then the game's file name with its ending, a slot, and `.state`:

```title="The states of one game"
.userdata/shared/.zyperos/NES/Zelda.nes.auto.state
.userdata/shared/.zyperos/NES/Zelda.nes.1.state
.userdata/shared/.zyperos/NES/Zelda.nes.undo.state
```

A picture with the same name and `.bmp` at its end is beside each one: the frame the state holds, which the menu shows.

### The slots

| Slot | What it is |
|---|---|
| `auto` | The resume point. Diatom writes it at the end of a game, after the battery save. |
| `1` to `6` | The player's own. The in-game menu's Save and Load pick one. |
| `undo` | The game as it was a moment before the last Load. One is kept for each game, until the next Load replaces it. |

The Quick Slot is one of the six, 1 at first, that **SELECT** with **R1** saves to and **SELECT** with **L1** loads from. It is kept for each system.

### A state that does not fit

A state is good only for the core that made it. Diatom compares the core's name and version in the header with the core that is loaded, and refuses a state that is another's. The few versions that may read each other's states are a list in `diatom/src/save.c`.

- **At the start of a game,** a refused resume point is no error. The game starts from its battery save, and the launcher moves the state aside so that it is not tried again.
- **From the menu,** a refused Load says so, and the game goes on as it was.

### When the resume point is not used

A game goes back to its resume point unless something says that the point is stale. The launcher checks, in `src/launch_screen.c`, before it sends the start:

- the player pressed **Y** to start fresh,
- another core is set for the game than the one that made the state,
- the system's BIOS, or on a Nintendo DS its language, is not what the state was made with,
- the battery save on the card is not the one the state was made with. The save mark says so. A player who puts in a save from another device wants that save, and going on from the state would bring the old one back.

### Systems with no save states

Three systems have none: ScummVM, J2ME and TIC-80. A port and a standalone emulator have none either, since they do not run in Diatom.

## Going back into a game after a power off

The launcher keeps a small file, `.playing`, with the system and the game that is running. A power off that was asked for adds one more line to it. At the next start, that line and a resume point that can be read send the player back into the game, with the in-game menu up.

A crash or a power cut leaves no such line. The next start is the home, and the game starts from its battery save and its last resume point as on any other day.

## For your change

- **The battery save comes first** on every way out of a game: it is written before the state. A new way out keeps that order.
- **A file that must not break is written as a save is:** to a new name, pushed to the card, then renamed.
- **A change to what a core puts in its state** makes every old state of that core a stranger. Diatom refuses them by the version. If the old states still load, add the pair to the list in `diatom/src/save.c`, and only after you tried it.
- **A new place where a core keeps saves** is a line in three places: `config/systems.cfg`'s comment, Delete Game in `src/gamedel.c`, and Sync's folders in `src/syncfolders.c`.
