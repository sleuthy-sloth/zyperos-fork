/* SPDX-License-Identifier: GPL-3.0-only */
/* The systems the R36S and the handhelds with its chip and its memory record
 * (src/recsys.h, .rec_systems): the R36S, the R36S Plus, the R36H, the RGB20S,
 * the R46H and the G350, all the RK3326. One list, so a system that one of
 * them is measured to lose a frame on is off on them all. It is the Pixel 2's,
 * whose chip it is too (src/device/pixel2_profile.c says what was measured
 * there); not measured on one of these yet. */
#ifndef ZYPEROS_R36_REC_H
#define ZYPEROS_R36_REC_H

#include <stddef.h>

static const char *const r36_rec[] = {
	"NES", "SFC", "GB", "GBC", "GBA", "SMS", "GG", "MD", "SG1000", "PCE", "SEGACD",
	"NEOGEO", "NEOCD", "NGP", "NGPC", "WS", "WSC", "A2600", "A5200", "A7800", "LYNX",
	"COLECO", "MSX2", "GW", "PKMINI", "ARCADE", "TIC80", "PICO8", NULL
};

#endif
