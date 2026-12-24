/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CAPSAY_H
#define ZYPEROS_CAPSAY_H

/* What a program that draws says to the capture of the whole system
 * (src/capshare.h, the CAP_SCREEN role): a secret is coming, hide; it is
 * gone, clear. With no recording and no stream there is no capture and no
 * socket, and nothing here is asked for anything: capsay_on is false.
 *
 * The capture is hidden until this says clear, and again when the connection
 * ends, so a program that stops or crashes hides it.
 *
 * The launcher says it by frames (src/private.h). A program that never draws
 * a secret opens this once and says clear. Plain C, no SDL. */

#include <stdbool.h>

/* The most one answer is waited for, ms: the capture answers between two
 * pictures, so a tenth of a second is three of them at 30 a second */
#define CAPSAY_WAIT_MS 100

/* Connects as the program `name`, hidden. False with no capture there, at
 * once and with nothing in the log, so it can be asked again and again; false
 * too with one that did not take it within CAPSAY_WAIT_MS, which is logged
 * once: the capture then stays hidden. */
bool capsay_open(const char *name);
/* Another door than CAP_SOCK, for a host's checks; kept, not copied */
void capsay_at(const char *sock);
/* The same on a socket already connected, which is this module's from now on
 * (the checks' own capture) */
bool capsay_take(int fd, const char *name);
void capsay_close(void);
bool capsay_on(void);
/* Reads what the capture sent and never waits: capsay_on is false after it
 * when the capture has ended. For a program that has nothing to say. */
void capsay_look(void);

/* CAPSAY_HIDDEN: nothing drawn from now on is read. CAPSAY_WAITS: no answer
 * in `ms`, so do not draw the secret; ask again at the next frame.
 * CAPSAY_GONE: the capture ended, and there is nothing to hide from. */
typedef enum { CAPSAY_HIDDEN, CAPSAY_WAITS, CAPSAY_GONE } capsay_said;
capsay_said capsay_hide(int ms);
/* The last picture with a secret has left the panel. False when it could not
 * be said: the capture stays hidden, and it is said again. */
bool capsay_clear(void);

#endif
