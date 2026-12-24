/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RECSIGN_H
#define ZYPEROS_RECSIGN_H

/* The pill of a recording of the whole screen, over the launcher's own
 * screens (DESIGN.md 11.61): src/recpill.h's, as over a game, put on the
 * panel beside the frame and never in it (plat_sign_show), so it is in no
 * video and no screenshot. Over a game Diatom puts it there, over a port
 * portkeys does.
 *
 * Here it stands in the top bar's row (src/topbar.h), its middle on the row's
 * and its right end the battery's, which is not drawn while it is up. A game
 * and a port have no such row: there it is in the corner (recpill_place). */
#include "sysrec.h"

#include <stdbool.h>

/* At every poll of the buttons: `r` as it was last looked at. The time goes
 * on by itself between two looks. Where the display is a game's, or has no
 * room beside the frame, nothing. */
void recsign_tick(const sysrec *r);
/* The same where nothing else asks after the recording: the menu over a
 * port. How it ended is left for portkeys to say. */
void recsign_poll(void);
/* The pill's left edge on a frame being drawn, in the canvas's units, with
 * its words closed; 0 where none is up. The top bar's corner ends there
 * (src/topbar.h). `words`: they are open over it now. */
int recsign_left(bool *words);
/* Its top left for a pill `w` x `h`, on a surface `sw` wide at `scale` */
void recsign_place(float scale, int w, int h, int sw, int *x, int *y);
/* For a shot: a recording `ms` long, which stands still. A frame has the bar
 * as the video does; record_pill_shot draws the pill over it. */
void recsign_shot(unsigned ms);

#endif
