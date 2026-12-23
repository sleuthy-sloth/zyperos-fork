/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4PLAYS_H
#define ZYPEROS_MP4PLAYS_H

#include <stdbool.h>

/* What was played, for the two playlists MP4 keeps by itself (DESIGN.md
 * 11.92): Recently Played and Most Played.
 *
 * MP4 kept no record of what was played (src/mp4lib.h says so of its
 * orders). This is that record and no more: for each song that was started,
 * how many times and when last. One file beside the music index,
 * Music/.media/plays.tsv, text, a song a line, written whole when a song
 * starts (a few milliseconds, once a song). A cache of habit, not of the
 * card: a missing or cut file is a card nothing was played on.
 *
 * A song is its path from the card. Pure: no SDL, so tools/mp4plays-check.c
 * holds it. */

#define MP_FILE ".media/plays.tsv"   /* under Music/ */

typedef struct { char *song; int count; long long last; } mp_play;
typedef struct { mp_play *plays; int n, cap; } mp_plays;

/* Read `file`; false leaves `out` empty */
bool mp_load(const char *file, mp_plays *out);
bool mp_save(const char *file, const mp_plays *p);
void mp_free(mp_plays *p);

/* `song` was started at `now` (seconds): once more, and last then */
bool mp_bump(mp_plays *p, const char *song, long long now);

/* The songs last started, newest first, into `out` (at most `max`): places
 * in p->plays. Returns how many. */
int mp_recent(const mp_plays *p, int *out, int max);
/* The songs started most, the most first, a tie to the one started last */
int mp_most(const mp_plays *p, int *out, int max);

#endif
