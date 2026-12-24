# What runs beside the launcher

Which programs run on a handheld while ZyperOS is on, who starts each one, and what it is for. Read it before you add a program, or when a list of processes shows a name you do not know.

## Who starts what

Four things start programs, each one started by the one before it:

1. **`init`,** BusyBox's init, reads the list in `/etc/inittab` of the system image. It starts the system's own programs, and the script below.
2. **`/etc/init.d/zyperos`,** a script of the system image, puts the `ZyperOS` folder on the card when the card lacks it, applies an update that waits, and starts `launch.sh`.
3. **`launch.sh`,** the script in the `ZyperOS` folder of the card, starts Diatom, two small helpers, and the launcher, in a loop. Its source is `sd/zyperos/launch.sh`.
4. **The launcher,** `zyperos.elf`, starts a helper when a screen needs it, and stops it after.

So the first two are in the system image, and change with a system update. The last two are in the `ZyperOS` folder, and change with an update of the folder.

## The system's programs

These come from the list in `/etc/inittab`. On the GKD Pixel 2, the R36S, the BatleXP G350 and the Anbernic RG35XX SP it is the file `plastron/buildroot/board/zyperos/rootfs-overlay/etc/inittab`. The TrimUI handhelds have a list of their own, with the same programs but the one for the headphone jack.

| Program | What it does | It runs |
|---|---|---|
| `splash` | Draws the first picture, until the launcher takes the screen. It is the first line of the list. | At the start |
| `hwdog` | Pets the chip's hardware watchdog, so that a handheld which stops is reset and not left frozen. | Always |
| `datapart` | Mounts the games drive. On a new card's first start it makes it. | Once, at the start |
| `crashlog` | Saves what the kernel kept in memory across a reset, as a report on the card. | Once, at the start |
| `jackswitch` | Makes the sound follow the headphone jack. It is not in every image. | Always |
| `usbrole` | Makes the USB port a host while something that wants power is plugged in, and a device otherwise. | Always |
| `gauge` | Shows the battery on the lights on the side, and what ZyperOS asks them to show. It is not in every image. | Always |
| `cardslot` | Owns the second card slot. Only on a handheld with two slots. | Always |

`init` starts `jackswitch`, `usbrole`, `gauge` and `cardslot` again if one of them ends. The system also sets up a swap in memory at each start: half the memory, compressed.

## What launch.sh keeps running

`launch.sh` starts these, in this order:

1. **`zyperos.elf --kernel-follow`:** a second, small run of the launcher's program that copies the kernel's log into ZyperOS's own log, for the whole session.
2. **`diatom`:** it waits for the launcher to hand it a game. [The parts](parts.md) says what Diatom is.
3. **The radios,** in the background: Wi-Fi's `wpa_supplicant`, where the handheld has Wi-Fi and it is on. On the GKD Pixel 2 and the R36S this is a loop that watches for the Wi-Fi adapter, so a list of processes shows a second `launch.sh` there.
4. **`zyhome`:** it watches for **MENU** and **START** held together for a second, which ends whatever runs and goes back to the home. It is the way out of a program that stopped answering.
5. **`zyperos.elf`,** the launcher, in a loop: when it ends, the script looks at why, and starts it again.

### When the launcher ends

A game in a core does not end the launcher. The launcher stays up and talks to Diatom.

When the launcher does end, it has left a small file in `/tmp` that says what it wants, and `launch.sh` reads it:

| The launcher asked for | What `launch.sh` does |
|---|---|
| A power off | Leaves the loop and powers the handheld off. |
| A restart of the handheld | Leaves the loop and restarts. System Update asks for it. |
| A port, or another program of its own | Stops Diatom, runs the program, and starts Diatom and the launcher again after it. |
| The card as a USB drive | Hands the handheld to the program that does that, which starts `launch.sh` again at the end. |
| Nothing | The launcher ended by itself. The script starts Diatom again if it is gone, and the launcher. |

An end in under 5 seconds with no request counts as a failed start. After five in a row the script gives up: it sets itself aside and powers the handheld off, and the next start copies the `ZyperOS` folder from the system image again, as a new card's first start does. The games and the saves are not touched.

## What the launcher starts

Each of these runs only while its screen or its setting needs it.

| Program | For | Where its code is |
|---|---|---|
| `mp4d` | MP4, the player of music and video: the half that plays. | `src/mp4d/` |
| `p2d` | A second player for an NES game, in a phone's browser. | `src/p2d/` |
| `syncthing` | Sync, while the player has it on. The launcher stops it while a game runs, so that it takes no processor time, and lets it go on after. | `src/syncd.c` starts it |
| `zyperos-update` | System Update: it checks, fetches and stages an update. | `update/` |
| `dropbear` | SSH, when File Transfer or Developer Mode asks for it. A release has no SSH running otherwise. | The system image |

## While a port runs

A port takes the whole handheld, so the launcher is not running then, and Diatom is stopped. What runs in their place:

- **the port itself,**
- **`portkeys`:** it keeps the volume keys and **POWER** working, and shows the bar that says what they did. On **MENU** it shows the in-game menu over the port.
- **`zyhome`,** as always.

When the port ends, one short run of `zyperos.elf` closes the record of the time played, and the loop starts Diatom and the launcher again.

## Not on every handheld

A handheld says what it has in its own file on the card, `device.sh`, with a switch for each of these. A switch that is not set is off.

| Switch | What it turns on |
|---|---|
| `HAS_PORTS` | Ports and other programs of their own, which the launcher hands over. |
| `HAS_PORTMASTER` | PortMaster's files put back before each port. |
| `HAS_PORTKEYS` | The volume keys, **POWER** and the in-game menu over a port. |
| `HAS_PORT_STILL` | The loading picture held until a port draws. |
| `HAS_PORT_TURN` | A port's picture turned, for a panel that is mounted turned. |
| `HAS_ZYHOME` | **MENU** and **START** held, back to the home. |
| `HAS_USBDRIVE` | The card as a USB drive on a computer. |
| `HAS_OFF_PENDING` | The mark that lets a charger, plugged in during a power off, start the charging screen. |

`sd/pixel2/device.sh` has all eight on. `sd/r36s/device.sh` has `HAS_PORT_TURN` off: its panel is not turned.

## A power off

The order matters, because a game may be running:

1. `launch.sh` is stopped first. It would start the launcher again the moment the launcher goes.
2. The launcher, `mp4d` and Diatom are asked to end. Diatom saves the running game when it is asked, and the script waits up to 2 seconds for it.
3. Every other program is asked to end.
4. The games drive is unmounted.
5. The handheld powers off. If a charger was plugged in during this, it starts again onto the charging screen.

## For your change

- **A new program that the launcher needs** is started by the launcher when it needs it, and stopped after. It is not a new line in `launch.sh`.
- **A new program that must run with no launcher,** as `zyhome` does, is a line in `launch.sh` behind a switch of `device.sh`.
- **A new program of the system** is a package of plastron with a line in the list of `init`, and it needs a system update to reach a handheld.
