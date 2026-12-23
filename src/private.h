/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PRIVATE_H
#define ZYPEROS_PRIVATE_H

/* What must never be in a recording or a stream of the whole system:
 * passwords, PINs, codes that let somebody in, all typed
 * text, and names that tell who and where the player is.
 *
 * TWO CASES.
 *
 * A secret: the part that draws it calls private_mark() as it draws. The
 * frame is then private, and it goes on the panel only once the capture is
 * hidden; the capture shows its card until a few frames without a mark have
 * been on the panel. The mark is the frame's, never the screen's: a panel
 * that leaves is drawn by the same code and marks itself, and a jump to
 * another screen, a power press or an error needs nothing taken back.
 *
 * A name in an ordinary menu (a network, an account, a computer): its text
 * goes through private_name(), which gives a cover in its place while a
 * capture runs. The rest of the menu stays to be seen.
 *
 * With no capture both cost a test of one variable. Plain C, no SDL, so the
 * menus' builders can use it; src/platform.c puts it in every present.
 * tools/private-check.py fails on a screen with a secret and no mark. */

#include <stdbool.h>

/* This frame has a secret in it */
void private_mark(void);
/* `name`, or its cover while a capture runs. NULL and "" as they are. */
const char *private_name(const char *name);

/* Joins the capture, hidden until frames without a mark have been shown.
 * With no capture there it is false at once, says nothing in the log and
 * changes nothing here, so the launcher's loop can ask a few times a second.
 * After a true one the loop draws a frame (redraw_now). */
bool private_begin(const char *program);
bool private_begin_on(int fd, const char *program);     /* the checks' */
void private_end(void);
/* A capture runs and names are covered. It looks at the connection: false as
 * soon as the capture ended, and all here is then as private_end leaves it. */
bool private_on(void);
/* Another number each time a capture starts or ends: text kept from before
 * (a menu's snapshot) may hold names as they are */
unsigned private_epoch(void);

/* ---- src/platform.c's, around each present ------------------------------ */

/* May the frame drawn go on the panel? False when it has a secret and the
 * capture did not say in time that it is hidden: something else goes up. */
bool private_may_show(void);
/* The frame is presented. `landed` waits up to `ms` for it to be on the
 * panel and says whether it is. */
void private_shown(bool (*landed)(int ms));
/* Another frame is wanted soon, with nothing new in it: the capture waits
 * for the ones that say the secret has gone, or the secret for its answer. A
 * still screen draws once a second otherwise. */
bool private_wants_frame(void);

#endif
