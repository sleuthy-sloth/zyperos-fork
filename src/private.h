/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PRIVATE_H
#define ZYPEROS_PRIVATE_H

/* What must never be in a recording or a stream of the whole system:
 * passwords, PINs, codes that let somebody in, all typed text, and names that
 * tell who and where the player is.
 *
 * THE FRAME IS PRIVATE, never the screen. The part that draws a secret calls
 * private_mark() as it draws. That frame goes on the panel only once the
 * capture is hidden, and the capture shows its card until a few frames
 * without a mark have been on the panel. So a panel that leaves is drawn by
 * the same code and marks itself, and a jump to another screen, a power press
 * or an error needs nothing taken back. The handheld's own screen is the same
 * with a capture and without.
 *
 * A NAME that tells who or where (a network, an account, an address, a
 * computer) is drawn by whatever draws text: a row, a question, a message.
 * It goes through private_name(), which puts a tag in front of it that no
 * text shows, and src/ui.c marks the frame as it draws a text with the tag
 * in it, wherever the text was kept in between. Every string shown is one to
 * tag; one that is compared, saved or sent is not.
 *
 * With no capture a mark costs one variable. Plain C, no SDL, so the menus'
 * builders can use it; src/platform.c puts it in every present.
 * tools/private-check.py fails on a screen with a secret and no mark. */

#include <stdbool.h>

/* This frame has a secret in it */
void private_mark(void);
/* `name` with the tag, to be drawn; good for as long as a screen keeps it.
 * NULL and "" as they are. */
const char *private_name(const char *name);
/* `s` without tags: itself when it has none, else a copy good for the next
 * few calls. For the text's own measure and for what reads a label back. */
const char *private_plain(const char *s);
/* private_plain for a text being drawn: a tag in it marks the frame */
const char *private_drawn(const char *s);

/* Joins the capture, hidden until frames without a mark have been shown.
 * With no capture there it is false at once and says nothing in the log, so
 * the launcher's loop can ask a few times a second. After a true one the loop
 * draws a frame (redraw_now). */
bool private_begin(const char *program);
bool private_begin_on(int fd, const char *program);     /* the checks' */
void private_end(void);
/* A capture runs. It looks at the connection: false as soon as the capture
 * ended, and all here is then as private_end leaves it. */
bool private_on(void);

/* Another program draws on the panel now and this one waits behind it (a game
 * in Diatom): the capture may look, though no frame comes from here to say
 * so. For the loop that waits, each time round, after private_begin too.
 * False while the last secret drawn here may still be on the panel. */
bool private_away(void);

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
