/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_EAR_H
#define ZYCAP_EAR_H

/* The sound that every program mixes into the codec's ring (alsa-lib's dmix),
 * taken from the ring itself.
 *
 * What has been played is gone: dmix has the kernel write silence behind the
 * place that plays, up to that very place each time anyone asks where it is.
 * So a period read once it has begun has a hole at its start. And what is
 * still to be played can be mixed into until it is. So each turn reads all
 * that is ahead, over what the last turn read there, and what is kept of a
 * frame is the last look at it before it played. A turn can come late by as
 * much as was read ahead (EAR_AHEAD, or most of a shorter ring) and lose
 * nothing. It plays on while the ring is read, so the place is asked again
 * after the read: from there on nothing was silence yet.
 *
 * And the codec's clock against CLOCK_MONOTONIC, for the pictures: where it
 * says it plays is late by as much as a period, never early, so the highest
 * of what it said is the truth and it is let fall only slowly. */
#include <stdbool.h>
#include <stdint.h>

#define EAR_KEEP  4096u               /* frames; a power of two */
#define EAR_AHEAD 1536u               /* 32 ms at 48000 */

typedef struct {
	/* The place that plays, in the codec's frames since it began; negative
	 * where it cannot be asked */
	int64_t (*at)(void *me);
	/* `n` frames of the ring from `from`, 16-bit stereo */
	void    (*copy)(void *me, int64_t from, int16_t *to, unsigned n);
	void     *me;
	unsigned  ring;
} ear_codec;

typedef struct {
	int16_t  kept[2 * EAR_KEEP];
	unsigned ahead;
	bool     on;
	int64_t  read;                    /* kept up to here */
	int64_t  given;                   /* and given up to here */
	int64_t  last;                    /* the codec's last word */
	int64_t  missed;                  /* frames that played before a turn came */
} ear;

void ear_start(ear *e, unsigned ring);

/* A turn: the frames that are now sure, `*from` on, into `out` (EAR_KEEP
 * frames' room), and how many; -1 where the codec is gone or began again.
 * `*at` is the place it plays. */
int ear_turn(ear *e, const ear_codec *c, int64_t *from, int16_t *out, int64_t *at);

typedef struct {
	bool    on;
	double  at;
	int64_t ns;
} ear_clock;

/* The place at `ns`; what the codec said it was at `ns` */
int64_t ear_clock_at(const ear_clock *c, int64_t ns, unsigned rate);
void    ear_clock_said(ear_clock *c, int64_t ns, int64_t at, unsigned rate);

#endif
