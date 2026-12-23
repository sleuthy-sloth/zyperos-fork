/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LYRRUN_H
#define ZYPEROS_LYRRUN_H

#include <stdbool.h>

#include "library.h"

/* Get Lyrics: a run that asks LRCLIB for the words of each song that has
 * none (src/lyrfetch.h has its rules) and writes what it gets beside the
 * song as its .lrc file, which the Lyrics page reads (src/lyrics.h).
 *
 * As Album Art's run (src/mp4art.h): polled from a screen's loop and never
 * waited on, one request at a time on the launcher's async slot (net.h),
 * LR_GAP_MS apart. A 404 is a song LRCLIB does not have, not a failure; a
 * 429 is LRCLIB asking for time, which it is given once (LR_BUSY_MS) before
 * the run stops and says so; three failures in a row mean the network has
 * gone, and the run stops rather than find that out a song at a time.
 *
 * A song that already has its .lrc file when its turn comes is passed over
 * with no request: the file is looked for then and not before, so a run
 * over thousands of songs starts at once. */

#define LR_GAP_MS  400
#define LR_BUSY_MS 60000

typedef struct {
	char song[LIB_PATH];              /* its path from the card, the caller's name for it */
	char title[160], artist[160], album[160];
	int  seconds;                     /* its length; 0 not known */
	char lrc[LIB_PATH * 2];           /* where its words go, whole */
} lyrrun_job;

typedef struct {
	int  done, n;                     /* songs finished, of how many */
	int  found, missing, failed, had; /* written; LRCLIB has none; no answer; had its file already */
	char now[330];                    /* "Song - Artist", the one being asked about */
	/* A song the last step settled with no words (LRCLIB has none, or it is
	 * an instrumental), for the caller to remember: "" none. Seen once. */
	char none[LIB_PATH];
	bool landed;                      /* ...or one whose words were written on the last step */
	char problem[96];                 /* why it stopped early, or "" */
} lyrrun_status;

/* Start a run over `jobs` (copied). `reply` is where a reply is kept while
 * it is read; `base` LRCLIB's address (LF_BASE; a check's own). */
bool lyrrun_begin(const lyrrun_job *jobs, int n, const char *reply, const char *base,
                  const char *no_network, const char *busy);
/* One step; 0 when the run is over */
int  lyrrun_step(unsigned now);
void lyrrun_status_get(lyrrun_status *st);
void lyrrun_cancel(void);

#endif
