/* SPDX-License-Identifier: GPL-3.0-only */
/* The BatleXP G350's build and card (src/device/build.h): the Pixel 2's chip,
 * a Cortex-A35 on the aarch64 devices' A53 baseline, its Diatom port the
 * Pixel 2's with its keys and sticks (diatom/port/g350.c), and the Pixel 2's
 * card layout: MBR, G350BOOT at 1, root A at 2, games at 3, root B at 4
 * (plastron's board/g350/genimage.cfg and board/zyperos/post-image-slots.sh).
 *
 * Its helpers, the Pixel 2's, whose system it runs: Home (MENU+START,
 * tools/zyhome.c, its M from src/device/g350_input.h), System Update,
 * PortMaster's ports with portkeys over them (its M from its profile's
 * table, its hardware tools/pkdev_g350.c), NES Player 2's server, and your
 * PICO-8's Shader and Border. */
#include "build.h"

const dev_build device_build_g350 = {
	.id = "g350",
	.arch = "aarch64",
	.mcpu = "cortex-a53",
	.cpu = "cortex-a35",
	.backend = "g350",
	.diatom_port = "g350",
	.table = "mbr",
	.part_boot = 1,
	.part_root_a = 2,
	.part_root_b = 4,
	.part_games = 3,
	.helpers = DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_P2D |
	           DEV_HELPER_PORTS | DEV_HELPER_P8FX | DEV_HELPER_ZYCAP,
	/* Its 640x480 panel as it scans: the Shader list's pictures for it */
	.shaderdemo = "640x480",
	/* Its joypad driver's gain for each direction (plastron's kernel patch
	 * 8-px2-joypad-stick-tuning) */
	.sticks = "rocknix",
};
