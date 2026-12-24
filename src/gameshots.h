/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_GAMESHOTS_H
#define ZYPEROS_GAMESHOTS_H

/* One game's own screenshots, for Change Cover in its details (DESIGN.md
 * 11.34): the pictures of Screenshots/<its system>/ whose name begins with
 * the game's part (src/shotname.h). No recording is one. One folder read, as
 * the details open; never in a frame. No SDL: tools/shotname-check.c. */
#include <stdbool.h>
#include <stddef.h>

typedef struct {
	long when;          /* shot_secs */
	char ext[5];        /* ".png", or ".PNG" */
} gameshot;

/* The screenshots of the game named `name` on the shelf (game_entry.name) of
 * the system with folder `folder`, the newest first, into *out (malloc'd, the
 * caller frees; NULL for none, or where only the count is wanted). Returns
 * how many. */
int gameshots(const char *card, const char *folder, const char *name, gameshot **out);

/* The path of one of them; false when it does not fit */
bool gameshot_path(const char *card, const char *folder, const char *name, const gameshot *s, char *out, size_t n);

#endif
