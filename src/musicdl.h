/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MUSICDL_H
#define ZYPEROS_MUSICDL_H

/* Downloads' music lane (DESIGN.md 11.53): what MP4's songs lack, got with
 * everything else by the one Download press and behind the screens as the
 * other lanes are (src/dlq.h). One run of two parts, one after the other on
 * the lane's own network slot: Album Art's (src/mp4art.h: a cover for each
 * album with none, or one too small) and then Get Lyrics' (src/lyrrun.h:
 * the words of each song that has none). The two screens in MP4's menu run
 * the same parts by themselves.
 *
 * And the count the Music row shows before a run: the albums Album Art
 * would ask about, and the songs with no words in their tags, none asked
 * about lately and no .lrc file beside them. The files are looked for a
 * few a frame (musicdl_count_step), so a library of thousands never holds
 * a frame. */

#include <stdbool.h>

#include "app.h"

typedef struct {
	int  part;                 /* 0 none, 1 the covers, 2 the lyrics, 3 over */
	int  done, n;              /* albums and songs asked about, of how many */
	int  covers, lyrics;       /* found */
	char now[330];             /* the album or the song being asked about */
	char problem[96];          /* why a part stopped early, or "" */
} musicdl_status;

/* In the Download run or left out of it (the Music row's Left and Right):
 * in until it is turned off */
bool musicdl_in(void);
void musicdl_set(bool in);

/* A run: begin (false: nothing to ask about), a step (1 going, 0 over), and
 * its end by any road, which lets its requests go and keeps its lists */
bool musicdl_begin(app *a);
int  musicdl_step(unsigned now_ms);
void musicdl_end(void);
bool musicdl_running(void);
void musicdl_status_get(musicdl_status *st);

/* The count: again from the start, a step of at most `budget_ms` (true
 * while there is more to count), and what it has: how many albums and
 * songs a run would ask about; `known` false until it has counted all */
void musicdl_count_again(void);
bool musicdl_count_step(unsigned budget_ms);
int  musicdl_count(int *covers, int *lyrics, bool *known);

#endif
