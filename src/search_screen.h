/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SEARCH_SCREEN_H
#define ZYPEROS_SEARCH_SCREEN_H

/* MENU > Search Games: the query on the keyboard, then what it finds
 * (src/search.h) on a page (src/search_page.h). The run is
 * src/search_screen.c. */
#include "app.h"

#include <stdbool.h>

/* True with the game picked in *shelf and *game, from its beginning with
 * *fresh: the menu is to close */
bool search_screen(app *a, int *shelf, int *game, bool *fresh);
/* All Games' own (DESIGN.md 11.88): over that shelf's games, true with the
 * one picked as its place there in *place */
bool search_screen_places(app *a, int *place);
/* The page at rest, for a shot (--search, src/search_page.h) */
void search_shot(app *a);

#endif
