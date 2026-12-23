/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LYRFETCH_H
#define ZYPEROS_LYRFETCH_H

#include <stdbool.h>
#include <stddef.h>

/* A song's words from LRCLIB (lrclib.net), for a song with none on the card
 * (DESIGN.md 11.92, my pick in the Music Player lab, 2026-12-22).
 *
 * LRCLIB is a public database of lyrics that asks for no key and no
 * account. Its rules, as its documentation has them (read 2026-12-22): a
 * User-Agent naming the application, its version and where it lives (net.c
 * sends the project's); requests one after another, a few hundred
 * milliseconds apart; and a 429 honored for as long as its Retry-After says.
 * It finds a song by its title and artist, and its album and length where
 * they are given: the length has to be the record's within two seconds, so
 * it is only sent when the index knows it.
 *
 * The reply has the words twice where LRCLIB has both: `syncedLyrics`, a
 * time for each line, which is an .lrc file's text as it is; and
 * `plainLyrics`. The first is taken where there is one. `instrumental` is a
 * song with no words: nothing is written, and the song is not asked about
 * again.
 *
 * Pure: a URL out of names, words out of a reply. tools/lyrfetch-check.c
 * holds both against replies as LRCLIB gives them. */

#define LF_BASE "https://lrclib.net/api/get"

/* The request for a song, as a URL under `base` (LF_BASE; a check's own):
 * `album` "" and `seconds` 0 leave theirs out. False when the song has no
 * title or no artist to ask by, or it does not fit. */
bool lf_url(const char *base, const char *title, const char *artist, const char *album, int seconds,
            char *out, size_t n);

typedef enum {
	LF_NONE,          /* no words in the reply, or no reply LRCLIB gives */
	LF_INSTRUMENTAL,  /* LRCLIB knows the song, and it has no words */
	LF_PLAIN,
	LF_SYNCED,
} lf_kind;

/* The words in a reply, the caller's to free: the synced ones where it has
 * them, else the plain; NULL for LF_NONE and LF_INSTRUMENTAL */
lf_kind lf_words(const char *json, size_t len, char **out);

#endif
