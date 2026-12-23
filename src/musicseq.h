/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MUSICSEQ_H
#define ZYPEROS_MUSICSEQ_H

/* The order of Downloads' music lane (src/musicdl.h): its parts one after
 * the other, the covers and then the lyrics, as one run with one count.
 *
 * A part begins and says how many it asks about (0: it has none, and the
 * next part is tried); each step says whether it goes on, how many it has
 * asked about and found, what it asks about now, and why it stopped early
 * if it did. A part that stops for a reason ends the run there: what
 * stopped it (the network gone) would stop the next part a song at a time.
 * The end by any road cancels the part that runs.
 *
 * Pure, the parts given: tools/musicseq-check.c holds it. */

#include <stdbool.h>
#include <stddef.h>

#define MUSICSEQ_PARTS 2

typedef struct {
	bool going;                /* false: the part is over */
	int  done, found;
	char now[330];
	char problem[96];          /* why it stopped early, or "" */
} musicseq_step_t;

typedef struct {
	int  (*begin)(void);                              /* how many it asks about; 0 none */
	void (*step)(unsigned now_ms, musicseq_step_t *out);
	void (*cancel)(void);                             /* stopped while it ran */
} musicseq_part;

typedef struct {
	int  part;                 /* the part that runs, from 1; 0 none yet, MUSICSEQ_PARTS + 1 over */
	int  done, n;              /* asked about, of how many, the parts together */
	int  found[MUSICSEQ_PARTS];
	char now[330];
	char problem[96];
} musicseq_status;

/* Begin with `parts` (kept: the caller's statics). False when no part has
 * anything to ask about, or a run goes on. */
bool musicseq_begin(const musicseq_part parts[MUSICSEQ_PARTS]);
/* One step: 1 going, 0 over */
int  musicseq_step(unsigned now_ms);
/* The end by any road: the part that runs is cancelled */
void musicseq_end(void);
bool musicseq_running(void);
void musicseq_status_get(musicseq_status *st);

#endif
