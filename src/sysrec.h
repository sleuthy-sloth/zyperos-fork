/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYSREC_H
#define ZYPEROS_SYSREC_H

/* A recording of the whole system (DESIGN.md 11.61), for whoever draws the
 * screen: the launcher, or portkeys over a port. The two programs that make
 * it, zycap and zyrec, are nobody's children, so it goes on as the launcher
 * makes way for a port and is found again after. Plain C, no SDL. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


#define SYSREC_DOOR "/tmp/zyrec.sock"

typedef enum {
	SYSREC_NONE,
	SYSREC_ON,                  /* `ms` and `path` */
	SYSREC_ENDED,               /* said once: the rest */
} sysrec_state;

typedef struct {
	sysrec_state state;
	long ms;                    /* how long it has run, or is */
	bool saved, full;           /* full: the card's room ended it, or let none begin */
	bool big;                   /* its file came to the largest there is */
	bool half;                  /* made at half the size, for a game that has the GPU full */
	bool hidden;                /* its pictures are the card now: a private screen */
	bool cut;                   /* it ended with no word: Album makes it whole (album.h) */
	char path[1100];
	char why[120];              /* not saved: what zyrec said */
} sysrec;

/* Starts one: `programs` the folder zycap and zyrec are in, `file` the video.
 * False where one runs, or a program is not to be started. Whether it came to
 * a picture is said by sysrec_look. */
bool sysrec_start(const char *programs, const char *file, int fps);
/* What there is of one now, whoever started it. Never waits; a few times a
 * second is enough. */
void sysrec_look(sysrec *r);
/* True once a recording, as its pill's first words are over (`ms` on the
 * asker's clock): it is made at half the size (`half`), and the pill's second
 * words say so. One found under way later than that was said where it began. */
bool sysrec_fewer(const sysrec *r, long ms);
/* Only ever looked at from here: how it ended stays to be said by another
 * program, which is told of it as if this one had not looked */
void sysrec_watch(void);
/* It ends, and is saved: heard by sysrec_look as every other end */
void sysrec_stop(void);

/* Other sockets than the system's: the checks' */
void sysrec_at(const char *capture, const char *door);

#endif
