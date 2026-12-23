/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36HPROMAX_BUTTONS_H
#define ZYPEROS_R36HPROMAX_BUTTONS_H

/* The R36H Pro Max's controls as printed (src/device/profile.h): the maker's
 * six straight views, and a purple one at an angle for the marks. Its case
 * is its own, a landscape body with the R46H's front and an FN key on its
 * top edge, which is its MENU. */

#include "profile.h"

static const dev_button r36hpromax_buttons[] = {
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	/* A right, B bottom, X top, Y left, the letters on the caps */
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* Round the top corners, L1 and R1 in front, L2 and R2 behind them, the
	 * names moulded on them */
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	/* The sticks, pressed: drawn as the stick, its name on it */
	{ IN_L3,     "L3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	{ IN_R3,     "R3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	/* Small keys beside the glass's top corners: round with a mark on the
	 * white one, near-square on the clear ones, the words printed beside
	 * them there: the glyph is the word */
	{ IN_SELECT, "SELECT", DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_START,  "START",  DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* Two pills on the top edge, - and + on them */
	{ IN_VOLUP,  "VOL+",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	/* A small round key right of them, nothing on it: FN, as its listings
	 * name it, the R36S's name for its MENU */
	{ IN_MENU,   "FN",     DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* A pill on the top edge, the power mark on it */
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The RK3326's two sensors, as the R36S's (r36s_buttons.h): the same chip */
static const char *const r36hpromax_zones[] = { "soc-thermal", "gpu-thermal", NULL };

#endif
