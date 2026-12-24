/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S's core options (src/device/profile.h, coreopts),
 * given at run time under the player's own rows (src/coreopts.h); the ones
 * every device takes are in src/coreopts.c.
 *
 * What its motor needs, as the other handhelds with one have it: the N64's
 * Rumble Pak in the controller and PrBoom's rumble; and the PlayStation's
 * analog switch on its sticks' clicks, as every handheld with sticks has
 * it. Its A523 and
 * Mali-G57 are far past the chips the other lists were measured on, so no
 * resolution or speed option is carried over from them: each core starts at
 * its own defaults until a Smart Pro S's logs say otherwise. */
#include "profile.h"

const dev_default dev_coreopts_smartpros[] = {
	/* The N64's Rumble Pak in the controller, in both cores, where each
	 * core's default is the Controller Pak: the in-game menu's Pak row
	 * gives a game that needs it the Controller Pak */
	{ "coreopt.N64.mupen64plus-pak1", "rumble" },
	{ "coreopt.N64.parallel-n64-pak1", "rumble" },
	/* PrBoom's rumble, off by its own default: a shot or a hit is felt */
	{ "coreopt.DOOM.prboom-rumble", "enabled" },
	/* The PlayStation's DualShock turns analog on L3+R3, the two sticks'
	 * clicks together, which a game's own buttons do not press as they
	 * can L1+R1+SELECT, the core's default */
	{ "coreopt.PS1.pcsx_rearmed_analog_combo", "l3+r3" },
	{ NULL, NULL },
};
