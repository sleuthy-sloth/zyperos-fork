/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_CTL_H
#define ZYREC_CTL_H

/* A recording of the whole system goes on as the launcher makes way for a
 * port and comes back, so it is nobody's child: whoever draws the screen
 * finds it at a socket of its own, and hears and says there, a line each:
 *
 *     REC\tms=N\tpath=FILE     to one that comes: how long it has run
 *     HIDDEN\t1 HIDDEN\t0      its pictures are the card from now on, or not
 *     FULL                     the card is nearly full, it ends
 *     BIG                      the file is as large as one can be, it ends
 *     SAVED\t... FAILED\t...   as zyrec says them (zyrec.c), then it is gone
 *     STOP                     to it: end it, and save
 *
 * Its last word is also in the socket's name with .last, with full=1 where it
 * was the card's room that ended it and path=, for a launcher that was not
 * there to hear it, which takes the file away. */
#include <poll.h>
#include <stdbool.h>
#include <stddef.h>

#define CTL_MOST 6              /* who can be there at once */
#define CTL_FDS  (CTL_MOST + 1)

typedef struct {
	int  door, n, fd[CTL_MOST];
	char path[100];
} ctl;

/* False where another recording has it, or there is no place for it */
bool ctl_open(ctl *c, const char *path);
/* What to wait for: how many */
int  ctl_wait(const ctl *c, struct pollfd *p);
/* After the wait: `hello` to one that came; true when one said STOP */
bool ctl_turn(ctl *c, const char *hello);
void ctl_say(ctl *c, const char *line);
/* `last` with it, NULL for none */
void ctl_close(ctl *c, const char *last);

#endif
