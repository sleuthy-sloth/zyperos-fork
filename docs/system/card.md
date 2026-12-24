# The card

What is on the microSD card that a handheld starts from: its partitions, the folders of the games drive, and who writes each part. Read it before you change anything that reads or writes the card.

## The partitions

The GKD Pixel 2's card is the pattern. The others differ in the loader and in the sizes, and each one's layout is the file `genimage.cfg` in its folder under `plastron/buildroot/board/`.

| Part | What is in it |
|---|---|
| The loader | The boot loader, before the first partition. It is the one part with no second copy. |
| Boot, FAT | The boot script, `bootstate.txt`, and a folder for each slot with its kernel and its device tree. |
| System, slot A | The system image, read only. |
| System, slot B | Empty on a new card. The first system update writes it. |
| The games drive, exFAT | Everything else. A computer shows it as ZYPEROS. |

[The card](../updates.md#the-card) in the updates' text has each one's place and size, and says why a card keeps the slot size it was made with.

Two facts hold on every handheld:

- **The games drive is partition 3,** whatever comes before it. The installer and every script count on it.
- **The games drive is made at the first start,** after slot B, and takes the rest of the card. So one image fits a card of any size.

## The games drive

| Folder | What it holds, and who writes it |
|---|---|
| `ZyperOS/` | The launcher, Diatom, the cores, the pictures and sounds, the scripts. **Written by:** the first start, which copies it from the system image, and each update, which replaces it. |
| `ZyperOS.prev/` | The folder as it was before the last update, kept so that the update can be taken back. **Written by:** the update. |
| `Roms/` | The games, in a folder for each system. **Written by:** the player. The folders are there, empty, from the first start. |
| `Bios/` | BIOS files, loose in the folder. **Written by:** the player. |
| `Saves/` | The games' own saves, as a cartridge's battery kept them. **Written by:** Diatom, while a game runs, and a core or a port that keeps files of its own there. |
| `.userdata/` | Settings, save states and achievements. It has a folder for each handheld the card was in, as `.userdata/pixel2`, with its settings, its Wi-Fi networks and its logs, and a folder `shared` for what belongs to the card: the favorites, for one. **Written by:** the launcher and Diatom. |
| `Music/`, `Audiobooks/`, `Videos/` | The player's albums, books and films. **Written by:** the player. |
| `Menu Music/` | Music of the player's own for the menus. **Written by:** the player. |
| `Screenshots/` | The pictures that the Screenshot hotkey takes, in a folder for each system. **Written by:** Diatom, with the name the launcher gives. |
| `Cheats/` | The cheats that were downloaded, in a folder for each system. **Written by:** the launcher. |
| `Collections/` | The player's own lists of games, a text file each. **Written by:** the launcher. |
| `Developer/` | A key for SSH, where the player puts one for Developer Mode. It is outside `ZyperOS/` so that an update keeps it. **Written by:** the player. |
| `Licenses/` | The licenses and notices of everything the card carries. **Written by:** the system image. |
| `.plastron/` | The system's own mark of a start that is under way. The launcher removes it at the home's first frame, so a start that died leaves it for the report. **Written by:** the system, during a start. |

A card that was in a computer or a phone also has folders that those made. They are not ZyperOS's.

`config/systems.cfg` names each system's folder under `Roms/`. A system with nothing in its folder is not on the home.

Nothing of the player's is anywhere else. A card that is formatted has lost all of it.

## Who writes what, in time

1. **ZyperOS Installer writes the image:** the loader, boot and slot A. It does not make the games drive.
2. **The first start makes the games drive,** copies the `ZyperOS` folder onto it and makes the empty folders. It takes about a minute, and the screen shows the progress.
3. **The player adds games:** with the card in a computer, over File Transfer, or over Flash Drive.
4. **Playing writes** `Saves/`, `.userdata/` and `Screenshots/`.
5. **An update of the folder** is fetched into `ZyperOS.next/` and checked there, file by file. The next start swaps it in, and the folder it replaces stays as `ZyperOS.prev/`. No other folder changes: `.userdata/` holds the settings, so they stay.
6. **A system update writes the slot that is not running,** then changes `bootstate.txt` so that the next start tries it.

[From power-on to the home](start.md) follows the card through a start. [The parts](parts.md) says which folder of the repository each part is made from.

## For your change

- **A new file that the player must keep** goes under `.userdata/`. An update replaces `ZyperOS/` whole.
- **A new file that comes with ZyperOS** goes into `ZyperOS/`, through `mk/payload.sh`, which lays that folder out for every handheld.
- **Nothing writes to the system image.** It is read only. What must change at a start is in the games drive or in memory.
