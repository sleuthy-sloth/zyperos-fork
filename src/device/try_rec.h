/* SPDX-License-Identifier: GPL-3.0-only */
/* The systems a handheld records that nobody has measured yet (src/recsys.h,
 * .rec_systems): the ones drawn in 2D by a core on the CPU, as the Pixel 2's.
 * In a test version, so that a log from one says how it went (diatom's
 * "recording saved" line). A handheld whose log shows a frame or a sound lost,
 * or a game under its speed, or that sent none, has no list in a release: its
 * .rec_systems goes, and one whose log shows none of that gets a list of its
 * own. tools/release.sh stops a release while a profile still has this one. */
#ifndef ZYPEROS_TRY_REC_H
#define ZYPEROS_TRY_REC_H

#include <stddef.h>

static const char *const try_rec[] = {
	"NES", "SFC", "GB", "GBC", "GBA", "SMS", "GG", "MD", "SG1000", "PCE", "SEGACD",
	"NEOGEO", "NEOCD", "NGP", "NGPC", "WS", "WSC", "A2600", "A5200", "A7800", "LYNX",
	"COLECO", "MSX2", "GW", "PKMINI", "ARCADE", "TIC80", "PICO8", NULL
};

#endif
