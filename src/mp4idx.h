/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4IDX_H
#define ZYPEROS_MP4IDX_H

#include <stdbool.h>

#include "mp4index.h"

/* The launcher's copy of the music index (src/mp4index.h), and when its run
 * is asked for.
 *
 * NOT AT A START. The index is for MP4's pages, and a start that never opens
 * them should not load a file or wake the daemon for it: the copy is loaded
 * the first time a page asks for a song, and the run is asked for when MP4
 * opens (mp4idx_open) - once for each time the library was read off the
 * card, since that is when its songs can have changed. The run is the
 * daemon's, behind the music (src/mp4d/index.h); when it ends having written
 * the file, the copy is loaded again and mp4idx_gen moves, so a page that
 * built its lists from the old one builds them again.
 *
 * Until a song is in the index MP4 shows it as it always did: its file's
 * name, its folders' names, no length. No page waits for the run. */

/* MP4 has opened: ask for a run if the library was read again since the
 * last one */
void mp4idx_open(void);
/* Each poll (mp4_poll): a run's end taken, the copy loaded again */
void mp4idx_step(void);

/* What the index says of the song at `path` (relative to the card), or NULL
 * when it is not in it (yet) */
const mi_song *mp4idx_song(const char *path);
/* The copy itself, for what builds from it (src/mp4songs.h) */
const mi_index *mp4idx_get(void);
/* Moves each time the copy is loaded again */
unsigned mp4idx_gen(void);
/* A run under way: songs read of the songs to read (`n` 0 until it has
 * listed them) */
bool mp4idx_running(int *done, int *n);

/* A shot's index, never loaded from a card (--mp4-index FILE) */
void mp4idx_shot(const char *file);

#endif
