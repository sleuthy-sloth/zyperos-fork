/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MP4D_INDEX_H
#define MP4D_INDEX_H

#include <stdbool.h>

/* The music index's run (src/mp4index.h): every song under <card>/Music read
 * for its tags, once, into <card>/Music/.media/index.tsv.
 *
 * ON A THREAD OF ITS OWN, BEHIND EVERYTHING. ARTIST and LENGTH read one
 * folder's headers on the socket's thread, a few milliseconds a track; a
 * whole card is minutes of that, and a command, a track's end or the bars
 * must never wait on it. So the run has its thread, at idle priority for the
 * processor and the card both (src/storage.c's walk_behind), and playing a
 * song costs it nothing but time.
 *
 * Two passes. The first lists the songs as the launcher's scan finds them
 * (Music/<artist>/<album>/<tracks> and Music/<name>/<tracks>, src/mp4lib.h)
 * and keeps the line of every one whose size and time are still the file's.
 * The second reads the others. The file is written again every
 * INDEX_SAVE_EVERY songs read, so a daemon stopped halfway has lost little,
 * and at the end only when something changed: a card that did not change
 * costs its listing and no write.
 *
 * Told through the main thread (`wake`), which sends what index_take gives. */

#define INDEX_SAVE_EVERY 200

/* Start a run over `card`. One at a time: a run under way for the same card
 * goes on, and one for another card is stopped first. */
void index_start(const char *card, void (*wake)(void));
/* Stop the run and wait for its thread; nothing when none runs */
void index_stop(void);

typedef struct {
	int  done, n;      /* songs read of the songs to read */
	int  songs;        /* songs in the index so far */
	bool end;          /* the run is over */
	bool changed;      /* ...and it wrote the file */
} index_status;

/* What there is to say since the last take, or always with `all`; false
 * when that is nothing (no run was ever started, or nothing moved) */
bool index_take(index_status *st, bool all);

#endif
