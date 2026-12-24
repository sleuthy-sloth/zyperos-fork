/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_PACE_H
#define ZYCAP_PACE_H

/* How many pictures a second are taken: what the readers asked for, or fewer
 * while a game has the GPU full, so that the game keeps its own.
 *
 * What says so is how long a picture is waited for. The capture's work is the
 * same few tenths of a millisecond each time and the last in the GPU's queue,
 * so the rest of the wait is the game's. On a Pixel 2 at 640x480 (2026-12-23)
 * it is 1.7 and 3.2 ms at the median in the two games that lost no picture to
 * it (SNES, Mario Kart 64), and 9.2 and 13.5 in the two that did (Stardew
 * Valley, God of War).
 *
 * It goes down a step a second and comes back one after ten quiet ones; where
 * that did not last, after twice as many. */
#include <stdbool.h>
#include <stdint.h>

#include "../capshare.h"

#define PACE_BUSY_MS (CAP_FULL / 1000.0)
#define PACE_CALM_MS 4.0
#define PACE_CALM_S  10
#define PACE_CALM_MOST 80
/* The least it goes down to: a picture of half the size costs little already,
 * and is chosen for a full GPU, so it is not taken down as far */
#define PACE_LEAST      10
#define PACE_LEAST_HALF 20
#define PACE_NONE  0.001          /* ms: known, and there was no wait */
#define PACE_KNOWN 6              /* so many pictures say how full it is */

typedef struct {
	int     most, least, fps;
	double  mid;              /* the middle wait, ms: the last second's, or so far; 0 not known */
	double  took[128];
	int     n;
	int64_t from;             /* the second under way, ns */
	int     calm, needs;      /* quiet seconds in a row, and how many a step up takes */
	int64_t up_at;            /* the last step up */
} pace;

void pace_open(pace *p, int most);
/* The readers' most, as they come and go */
void pace_most(pace *p, int most);
void pace_least(pace *p, int least);
/* A picture at `ns` was waited for `ms`; true where p->fps is another now */
bool pace_took(pace *p, int64_t ns, double ms);

#endif
