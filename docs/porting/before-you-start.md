# Before you start

What to find out and what to collect before the first line of a port. A port that starts with these in hand has no guessed value in it, and nobody has to ask you for them later.

## Is your handheld a candidate?

The chip decides most of it. A port copies the handheld closest to yours, part by part:

| Its chip | Copy from |
|---|---|
| Rockchip RK3326 or RK3326S | The R36S or the BatleXP G350, which run on the GKD Pixel 2's kernel and loader |
| Allwinner H700 | The Anbernic RG35XX SP |
| Allwinner A133 or A133P | The TrimUI Smart Pro's board and the TrimUI Brick's platform code |
| Allwinner A523 | The TrimUI Smart Pro S |
| Another chip that mainline Linux runs, with DRM/KMS and Panfrost | A new board, laid out as the RG35XX SP's |

[Pick the device to copy](../porting.md#pick-the-device-to-copy) has the whole table.

- **A sibling is the short path.** A handheld that is the board of one ZyperOS already runs on, with another panel or in another case, gets no image of its own. It is one line in `config/handhelds` that names the image which carries it, and a profile.
- **One name can hide two boards.** The label on the back or the name printed on the board says which one you have, and sometimes even that does not settle it. [The R36S's page](../devices/r36s.md) shows how far that goes.

Four things need a decision before any code, so put them in your Board item:

- a screen smaller than the GKD Pixel 2's,
- a lid,
- a body with a shape that no handheld here has,
- a closed library that the image would need.

[Known gaps](../porting.md#known-gaps) says why for each.

## What to collect

Collect these from the handheld as it is, on its stock firmware. Nothing here writes to it.

| What | Why |
|---|---|
| The model on the label, and the board's name and version as printed on the board, with a photo | It says which board you have. |
| The stock firmware itself, the image or its update file, with its version | Every number of a port comes from it or from a measurement. |
| The device tree it starts with: the `.dtb` file on the boot partition of its card | The keys, the panel, the power chip and the pins are in it. |
| The full `dmesg`, as a file | The drivers it loads, and the chips they find. |
| `/proc/device-tree/model`, `/proc/device-tree/compatible` and `/proc/cmdline` | What the system calls itself, and how it was started. |
| The folders in `/sys/class/power_supply`, and `cat /sys/bus/i2c/devices/*/name` | The battery's gauge and the power chip. |
| `evtest` on each input device, with every button pressed and each stick moved | The code of each key, and the range of each stick. |
| A log of a start over the serial pads, if you can reach them | It is the only thing that speaks when the panel stays dark. |
| Photos of the handheld with a ruler in the picture, and caliper measures of its case, its glass and its buttons | Its drawing in the tutorial and its 3D model are made to its measures. |

[For a tester with an R36S](../devices/r36s.md#for-a-tester-with-an-r36s) is this list written out for one handheld, with each command. Use it as the pattern.

## Every fact says where it comes from

A key's code, a voltage, a panel's timing, a clock or a pin says where it comes from: the stock firmware's device tree or scripts, with its version, upstream Linux, or a measurement on a unit. A fact that nobody has seen on a real unit is marked as untried.

A value that is only guessed is a workaround, and [the rule of the root cause](../../CONTRIBUTING.md#root-cause-not-workarounds) does not take those.

## Post it on the Board

A new handheld starts as [an item on the Board](https://zyperos.com/board/new?kind=idea), before any code. Say:

- its chip, its board or boards, and its stock firmware,
- what already works on a real unit, if you have started,
- which of the four decisions above it needs.

Add the `.dtb` file to the item: the Board takes it as a file. Other people with the same handheld find the item, vote for it, and can send what you lack.

Then come to [the ZyperOS Discord](../contributing/ask.md). A handheld in testing gets a channel of its own.

## What comes next

- [The order of a port](the-order.md): each step, and what proves it.
- [One handheld, file by file](one-handheld.md): what a finished port looks like in the repository.
