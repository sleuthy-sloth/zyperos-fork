# From power-on to the home

What runs between the press of the power button and the first picture of the home, in order, and which part of the card each step reads. Read it before you change the start, or when a handheld does not start.

## The short answer

Ten steps, and three of them decide the rest:

- **Two copies of the system are on the card,** slot A and slot B. A small script chooses one at each start. A system update writes the other slot, so a bad update can always go back.
- **The first picture comes late, and from one program.** The loader and the kernel show nothing. A program named `splash` draws the logo as the first thing that init starts.
- **The launcher is not in the system image.** It is in the `ZyperOS` folder of the games partition, so it can be updated without a new system.

## The card

The start reads five parts of the card. This is a GKD Pixel 2's card, from its first byte to its last.

<div class="cardstrip" role="group" aria-label="The parts of the card, in order">
<div class="p-loader"><b>Loader</b><span>16 MB</span><span>no partition</span></div>
<div class="p-boot"><b>Boot</b><span>64 MB, FAT</span><span>the script, the state, the kernels</span></div>
<div class="p-root"><b>System A</b><span>512 MB, squashfs</span><span>read only</span></div>
<div class="p-rootb"><b>System B</b><span>512 MB</span><span>empty until the first system update</span></div>
<div class="p-games"><b>Games</b><span>the rest, exFAT</span><span>the ZyperOS folder, Roms, Saves, your files</span></div>
</div>

The widths are not to scale: on a 64 GB card the games partition is 98% of it.

## The steps

<div class="diagram" role="group" aria-label="The start of a GKD Pixel 2, step by step">
<h3>The start of a GKD Pixel 2</h3>
<p class="dia-sub">Read it from the top. Each step has what the screen shows at that moment, and the part of the card that the step reads.</p>
<div class="startflow">
<div class="sf-head">The screen</div><div class="sf-head">What runs</div><div class="sf-head">It reads</div>
<div class="sf-screen off" style="grid-row: 2 / span 5"><i></i>Dark</div>
<div class="sf-stage first"><span class="n">1</span><div><b>The chip's own start code</b><p>It is in the chip and cannot change. It reads the loader from a fixed place on the card: memory setup first, then U-Boot.</p></div></div>
<div class="sf-reads first"><span class="tag">Loader</span></div>
<div class="sf-stage"><span class="n">2</span><div><b>U-Boot</b><p>It has no screen driver, so it shows nothing. It starts a 30 second watchdog and runs the script <code>boot.scr</code>.</p><p class="where"><code>plastron/buildroot/board/px2/u-boot/</code></p></div></div>
<div class="sf-reads"><span class="tag boot">Boot</span></div>
<div class="sf-stage"><span class="n">3</span><div><b>The script picks a slot</b><p>It reads <code>bootstate.txt</code>: which slot, A or B, and whether that slot is on trial. A slot on trial that did not confirm two starts loses the third start to the other slot.</p><p class="where"><code>plastron/buildroot/board/zyperos/bootstate.cmd</code></p></div></div>
<div class="sf-reads"><span class="tag boot">Boot</span></div>
<div class="sf-stage"><span class="n">4</span><div><b>The kernel and the device tree</b><p>The script loads both from the slot's folder, <code>a/</code> or <code>b/</code>, and starts the kernel. There is no initramfs and no kernel logo.</p><p class="where"><code>plastron/buildroot/board/zyperos/boot-slots.cmd</code></p></div></div>
<div class="sf-reads"><span class="tag boot">Boot</span></div>
<div class="sf-stage"><span class="n">5</span><div><b>The system, read only</b><p>The kernel mounts the slot's system partition. It is one squashfs file system that nothing writes while it runs.</p></div></div>
<div class="sf-reads"><span class="tag root">System A or B</span></div>
<div class="sf-screen logo" style="grid-row: 7 / span 3"><i></i>The logo, moving</div>
<div class="sf-stage"><span class="n">6</span><div><b>init starts the logo first</b><p>BusyBox init runs the list in <code>/etc/inittab</code>. Its first line starts <code>splash</code>. This is the first picture of the start, and the only logo.</p><p class="where"><code>plastron/buildroot/board/zyperos/rootfs-overlay/etc/inittab</code></p></div></div>
<div class="sf-reads"><span class="tag root">System</span></div>
<div class="sf-stage"><span class="n">7</span><div><b>The card with your games</b><p><code>datapart</code> mounts the games partition. On the first start of a new card it makes that partition. Then <code>zyperos</code> applies an update that waits, and starts <code>launch.sh</code>.</p></div></div>
<div class="sf-reads"><span class="tag root">System</span><span class="tag games">Games</span></div>
<div class="sf-stage"><span class="n">8</span><div><b>launch.sh</b><p>It starts Diatom, which will run the games, so it is ready before the first game. Then it starts the launcher, <code>zyperos.elf</code>, and starts it again when it ends by itself. A launcher that ends to power off, to restart or to run a port has asked for that first.</p><p class="where"><code>sd/zyperos/launch.sh</code></p></div></div>
<div class="sf-reads"><span class="tag games">Games</span></div>
<div class="sf-screen home" style="grid-row: 10 / span 2"><i></i>The home</div>
<div class="sf-stage"><span class="n">9</span><div><b>The launcher draws the home</b><p>It takes the screen from <code>splash</code>, which holds its last picture until the launcher has shown two frames. The logo turns into the home with no dark frame between them.</p><p class="where"><code>src/main.c</code>, <code>src/device/pixel2.c</code></p></div></div>
<div class="sf-reads"><span class="tag games">Games</span></div>
<div class="sf-stage"><span class="n">10</span><div><b>The start is confirmed</b><p>When the launcher has run for about 10 seconds, it tells the system that this start is good. A slot on trial is on trial no more.</p><p class="where"><code>src/shelf_draw.c</code>, <code>update/main.c</code></p></div></div>
<div class="sf-reads"><span class="tag boot">Boot</span></div>
</div>
</div>

> You can watch steps 6 to 10 on a Mac, in [the Simulator](../simulator.md). It runs the Pixel 2's own system in a virtual machine. Steps 1 to 5 are not the same there: the virtual machine loads the kernel itself, and the logo is left out.

## What the steps are for

### Why a script picks the slot

`bootstate.txt` is a small text file on the boot partition. It holds six values: `slot`, `trial`, `try`, `fell`, `a` and `b`.

```keys title="bootstate.txt, after a system update to slot B"
slot=b
trial=1
try=0
```

When a system update has written the other slot, it sets `slot` to that slot and `trial` to 1. From then on the script counts each start in `try`. The launcher sets `trial` back to 0 when it has run for about 10 seconds (step 10). If that does not happen, the third start takes the other slot again, and `fell` remembers which slot failed.

The script checks no signature and no checksum. System Update does that work earlier: it checks every file against a signed list before it writes a slot, and reads the slot back from the card after.

### Why the logo comes from a program

A logo in the loader or in the kernel would come sooner. It would also need a screen driver in each of them, for every panel of every handheld. One program that draws through the kernel's screen driver works on all of them. It is the first line of the list that init runs:

```sh title="/etc/inittab"
::sysinit:/etc/init.d/splash start
```

`splash` also shows progress when a start has work to do: the first start of a new card copies ZyperOS onto the games partition, and that takes about a minute.

### Why Diatom starts before the launcher

Diatom is the program that runs the emulator cores. `launch.sh` starts it once, in the background, and it waits for the launcher on a local socket. When you press **A** on a game, the launcher hands Diatom the screen and one line of text. No program has to start at that moment.

### Why a start is confirmed after 10 seconds

A start that reaches the home and then fails at once is not a good start. So the launcher waits until it has run for about 10 seconds. Then it confirms two things, because there are two things that an update can replace:

| What was replaced | Where the count is | Who goes back |
|---|---|---|
| The `ZyperOS` folder (the launcher, Diatom, the cores) | The file `.trial` in that folder | A script of the system, before `launch.sh` starts |
| The system (the kernel, the device tree, the system partition) | `bootstate.txt` on the boot partition | The script in U-Boot, at step 3 |

A kernel or a device tree that U-Boot cannot start needs no count. The script tries it once more and then starts the other system at once. If there is no other system that starts, the TrimUI handhelds and the RG35XX SP turn off. On the others the screen stays dark: hold **POWER** for ten seconds. Then write the card again.

## How long it takes

The launcher writes the line `boot: first frame` to its log, `zyperos.log`, when it has shown its first frame.

| Measured | Result | From |
|---|---|---|
| From the start of init to that line, on a GKD Pixel 2 | 1.37 s, the middle one of 5 starts | ZyperOS 1.1.1-rc.10. The figure is written in `plastron/buildroot/board/px2/boot-read.sh`. |

To measure a change of yours, restart the handheld five times with it and five times without it, and compare the middle values. One start says little: the card decides much of the time.

## The other handhelds

The steps are the same on every handheld. These parts differ.

| Handheld | What differs |
|---|---|
| R36S and the handhelds on its card | The same loader and the same card as the Pixel 2. The script first reads `r36s-boot.txt`, where the installer wrote which board and which panel the handheld has, and loads the device tree for it. |
| TrimUI Brick, Brick Pro, Smart Pro and Smart Pro S | The loader is U-Boot with its own first stage. The card has one more small partition, for the system's own state, so the games partition is the fifth. The kernel starts with a small initramfs: one program that mounts the system partition and hands over to it. |
| Anbernic RG35XX SP | U-Boot with its own first stage. The script reads `rg35xxsp-boot.txt` for the panel. It also starts with the small initramfs. |

> No handheld sleeps. A press of **POWER** turns the handheld off, and saves the game first. The next start goes back into that game. This is why the start is short: it is also the way back from every pause.

## When a start fails

| What you see | Where to look |
|---|---|
| The screen stays dark | Steps 1 to 5. Nothing draws before `splash`. Read the serial port: U-Boot and the kernel write there. |
| The logo stays and the home never comes | Step 7 or 8. The games partition did not mount, or the `ZyperOS` folder is not whole. The log is `zyperos.log` in `.userdata/<handheld>/` on the games partition. |
| The handheld restarts by itself after 30 seconds | The watchdog of step 2. The kernel did not come far enough to take it over. |
| After a system update the old version is back | The new slot did not confirm (step 10) and the script went back. `fell` in `bootstate.txt` names the slot that failed. |
