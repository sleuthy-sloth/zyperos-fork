# How a game starts

What happens between **A** on a game and its first frame: which program does what, who has the screen at each moment, what **MENU** does over a game, and how a game ends. Read it before you change the launcher's start of a game, Diatom, or anything that draws.

## Two programs and one socket

A game in a core is the work of two programs. The launcher never stops for it, and Diatom never starts for it: both are running already.

- **The launcher** knows the card: the game's file, its system, its core, its settings, where its saves go.
- **Diatom** loads the core and runs the game. [What runs beside the launcher](running.md) says who starts it.

They talk over one Unix socket, `/tmp/diatom.sock`, with one connection that stays open from game to game. Each message is one line of text: a word, then pairs of a name and a value, with tabs between them.

| The launcher sends | Diatom answers |
|---|---|
| `RUN` with the core, the game and how to start it | `RUNNING`, or `ERROR` with the reason |
| `PAUSE`, `RESUME`, `STOP` | `PAUSED`, `RUNNING`, `EXIT` with the reason |
| `SAVE` and `LOAD` with a file's path | `SAVED`, `LOADED`, or `ERROR` |

`ERROR` means that the game never started. `EXIT` means that it ran and stopped. A word or a name that Diatom does not know is passed over and not refused, so a newer launcher can talk to an older Diatom.

The launcher's side is `src/resident.c`. Diatom's side is `diatom/src/proto.c`, whose first comment is the protocol's own text.

## From A to the first frame

1. **The press.** `src/shelf_keys.c` takes **A** on a game and calls the start, in `src/launch_screen.c`. **Y** starts the game fresh, without the point to resume from.
2. **The core.** The system's line in `config/systems.cfg` names its core. A system can name several, and then a game can keep a choice of its own.
3. **The checks.** The launcher looks for what would stop the start before it asks Diatom for anything: the game's file, the BIOS that the system needs. A start that cannot work ends here, with a message that says what is missing.
4. **The mark.** The launcher writes down which game is about to run, so that a start after a power off can go back into it.
5. **The settings.** The launcher sends Diatom what this game runs with, a line each: the core's options, the sound, the picture.
6. **The screen.** The launcher lets go of the display. From this line on it draws nothing.
7. **`RUN`.** One line with the core, the game, where to resume from and where the state goes at the end.
8. **Diatom loads.** It takes the core, loads the game into it, then the game's own save, then the state to resume from if there is one.
9. **`RUNNING`.** Diatom says it, and draws the game's first frame.

A core is loaded one time and kept for the next game of its system. Only a core that can run a single game for each load, and a core that did not come with ZyperOS, are closed after a game and opened again.

## Who has the screen

One program draws at a time, and they pass the display by hand: the launcher lets go of it before `RUN` and before `RESUME`, and takes it back when Diatom's answer says that the game paused or ended. On a handheld that draws through the kernel's DRM, letting go is giving up the DRM master, which Diatom then takes.

So the launcher has no start animation for a game. Two programs that draw at the same moment can stop the display on some handhelds, and a start is too short to animate over anyway. The shelf's last frame stays until the game's first frame replaces it.

## The loading picture

A start that is done in half a second shows nothing but the shelf and then the game.

A start that takes longer gets a loading picture after 500 ms. Diatom has the screen then and the launcher has the art, so they do it together: Diatom asks with `LOADING`, the launcher draws the picture into a file without touching the display, and Diatom shows that file.

- **For a start,** it is the game's cover, its name and a bar.
- **For a resume,** it is the frame the game paused on, dimmed.

## MENU over a game

1. Diatom reads the press, pauses the game, writes a small picture of the frame, and says `PAUSED`.
2. The launcher takes the display back and draws the in-game menu over the paused frame. That menu is `src/ingame_screen.c`.
3. A save state is `SAVE` with a file's path. A load first saves a state to go back to, then sends `LOAD`.
4. Continue lets go of the display again and sends `RESUME`. Diatom says `RUNNING`.

Diatom has no menu of its own. With no launcher on the other end of the socket, **MENU** does nothing.

## The end of a game

Each way out saves in the same order: the game's own save first, then the state to come back to. Losing the first is a defect. The second is a convenience.

| The way out | What happens |
|---|---|
| Quit, in the in-game menu | The launcher sends `STOP`. Diatom saves, says `EXIT`, and the launcher is back on the shelf, with the game first in Recents. |
| **POWER** | The launcher sends `STOP`, Diatom saves, and the launcher powers the handheld off. The next start goes back into the game, with the menu up. |
| **MENU** and **START** held | The game ends as it does on **POWER**, and the next thing on the screen is the home. |
| The battery runs flat, or Auto Off | The same as **POWER**. |

## When something dies

A core is loaded into Diatom itself, so a core that crashes takes Diatom with it. Three things keep that from being the end:

- **Diatom says so first.** Its handler sends `EXIT` with the reason `crash` before the program dies, so the launcher knows that it was a crash and not a quit.
- **The launcher starts Diatom again,** and is back on the shelf.
- **A Diatom that does not answer** at the start of a game does not stop the game: the launcher runs a Diatom of its own for this one game, and starts the waiting one again after it.

After a crash or a power cut, the next start goes to the home, not back into the game: only a power off that was asked for leaves the mark to resume.

## Games that are not in a core

A port, and a program such as a standalone emulator, do not go through Diatom. The launcher writes what to run into a small file and ends, and `launch.sh` stops Diatom, runs the program, and starts both again after it. [What runs beside the launcher](running.md#while-a-port-runs) has that side.

MP4, the player of music and video, is not a game start: it is a screen of the launcher with a helper program behind it.

## For your change

- **A new setting for a game** is a new name in a line that exists, or a new line, on both sides: `src/resident.c` and `diatom/src/proto.c`. An older Diatom passes over a name it does not know, so add, and do not change what a name means.
- **Nothing draws while the other program has the display.** If your screen must show during a load, it goes the way of the loading picture: drawn into a file by one, shown by the other.
- **A save comes before a state, always,** on every way out that you add.
