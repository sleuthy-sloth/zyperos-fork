/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LYRICS_H
#define ZYPEROS_LYRICS_H

#include <stdbool.h>

/* A song's words, as MP4's Lyrics page shows them (DESIGN.md 11.92).
 *
 * Two kinds of text. An .lrc file gives each line its time: "[01:23.45]
 * Here it comes", a line with several times once for each, tags such as
 * [ar:...] that are no words, and [offset:+250] that moves every time (in
 * ms, a positive one sooner, as the format has it). Words kept inside a
 * song's tags are usually the plain text, a line a line, with no times at
 * all. Both are read here: lines in time order when they have times, in the
 * text's order when they have none (`timed` says which), an empty line kept
 * as a pause between verses.
 *
 * Pure: text in, lines out, so tools/lyrics-check.c holds it. */

typedef struct {
	int         ms;      /* when the line is sung; -1 in a text with no times */
	const char *text;    /* "" for a pause between verses */
} lyr_line;

typedef struct {
	lyr_line *lines;
	int       n;
	bool      timed;
	char     *buf;       /* the text the lines point into */
} lyr_text;

/* Read `text` (it is copied). False when it holds no words at all. */
bool lyr_parse(const char *text, lyr_text *out);
void lyr_free(lyr_text *l);

/* The line sung at `ms` of a timed text: the last whose time has come; -1
 * before the first, and for a text with no times */
int lyr_at(const lyr_text *l, int ms);

/* Where a song's own .lrc file is: `song` with its end changed
 * ("01 First Light.mp3" to "01 First Light.lrc"). False when it does not
 * fit `out`. */
bool lyr_file_for(const char *song, char *out, int n);

#endif
