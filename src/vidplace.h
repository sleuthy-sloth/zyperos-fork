/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDPLACE_H
#define ZYPEROS_VIDPLACE_H

/* A video's place (DESIGN.md 11.14): the second each file was left at, one
 * row a file in the handheld's database, "video.<path>". None in a file's
 * first and last minute: starting near the start is starting it, and a place
 * near the end would only replay the credits.
 *
 * Arriving at a file changes nothing. Until it has been past its first minute
 * this time, its row stays as it was found, so R1, L1 or the next episode
 * starting by itself loses no place.
 *
 * Written as a book's place is (src/main.c's book_keep): as the file plays,
 * each time it is VIDPLACE_EVERY from the second last written, so a handheld
 * that loses its battery goes back half a minute at most; and at once when it
 * pauses or plays, is left, or the launcher powers off.
 *
 * The rules alone, with no database and no player, so tools/vidplace-check.c
 * can hold them to their word. */

#include <stdbool.h>

#include "library.h"

/* No place nearer than this to either end, in seconds */
#define VIDPLACE_EDGE 60.0
/* Seconds of the file from one write to the next, a seek that far included */
#define VIDPLACE_EVERY 30.0

typedef struct {
	char   track[LIB_PATH];         /* the file on the player, "" none */
	bool   past;                    /* past its first minute, this time */
	bool   playing;                 /* as last seen */
	double at, len;                 /* as last seen */
	double wrote;                   /* the second last written, or arrived at */
} vidplace;

/* A file's row to write: the second, or "" for no place */
typedef void (*vidplace_put)(const char *track, const char *value);

/* The player as it is now: `track` the video on it, NULL when what plays is
 * none; `heard` it is playing or paused; `now` a write whatever changed (a
 * power-off, or a new queue about to replace this one). The file before, when
 * the queue has moved on, is written first, as it was left. */
void vidplace_see(vidplace *v, const char *track, bool heard, bool playing, double at,
                  double len, bool now, vidplace_put put);

/* `track` played out to its end: it has no place */
void vidplace_ended(vidplace *v, const char *track, vidplace_put put);

#endif
