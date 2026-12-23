/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36HPROMAX_INPUT_H
#define ZYPEROS_R36HPROMAX_INPUT_H

/* The R36H Pro Max's controls as its board sends them: the R36S's
 * (r36s_input.h), FN's code BTN_MODE among them. Its board, HL-R45H-V22,
 * has FN on a pin of its own (GPIO0_B5, active low, found with a capture of
 * the unit's lines as it was pressed), which its overlay gives the joypad
 * under the R36S's code (plastron's board/r36s/overlays/board-r45hv22.dts);
 * the pins of every other key and stick are the R36S's, each answered on a
 * unit by the tutorial and the sticks' calibration. */
#include "r36s_input.h"

#define R36HPROMAX_INPUT   R36S_INPUT
/* r36s_Gamepad as SDL knows it, the R36S's: the same joypad node */
#define R36HPROMAX_SDL_PAD R36S_SDL_PAD

#endif
