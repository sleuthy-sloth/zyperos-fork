/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SEARCH_PAGE_H
#define ZYPEROS_SEARCH_PAGE_H

/* What Search Games finds, as a page (DESIGN.md 11.89): each game's cover at
 * the left of its name, and the focused row open with its details under its
 * name. A picks it, X opens its details over the page, Y starts it from its
 * beginning where it would resume, B goes back to the keyboard. With nothing
 * found, the page says so.
 *
 * src/search_screen.c runs it: it gathers the games, asks the keyboard for
 * the query and hands over what it finds. The boxes are src/searchlist.h's,
 * a cover's tile src/covertile.h's. */
#include "app.h"
#include "search.h"

#include <SDL.h>
#include <stdbool.h>

/* The covers' slots at the art workers (src/texload.h), apart from every
 * shelf's: shelf_put hands them to search_page_put */
#define SEARCH_LOADER_SYS (-201)
void search_page_put(int i, SDL_Surface *s);

typedef enum {
	SPG_KEYBOARD,   /* B: the query again */
	SPG_PICK,       /* A: the game under the cursor */
	SPG_FRESH,      /* Y: the same, from its beginning */
	SPG_CHANGED,    /* its details closed: the games may be others now */
	SPG_LEAVE,      /* MENU, POWER, the launcher ending */
} spg_end;

typedef struct search_page search_page;

/* The page, over whatever is on screen: a base its panels open on, the
 * keyboard's and a game's details'. `places`: the hits' games are places on
 * All Games' shelf, and A lands on one, nothing starting; NULL when there is
 * no memory for it. */
search_page *search_page_open(app *a, bool places);
/* What a query found, best first; the caller's, and it stays until the next
 * call. `keep`: the cursor stays on the game it is on, or on its place where
 * that is gone. False with no memory for it. */
bool search_page_show(search_page *p, const char *query, const sr_item *hit, int n, bool keep);
/* Its loop, until a key ends it; the cursor's hit in *at */
spg_end search_page_run(search_page *p, int *at);
/* Gone: back to the menu's panel, or with `all` everything under it closes
 * too (a game picked, MENU) */
void search_page_close(search_page *p, bool all);

/* --search QUERY [CURSOR]: the page at rest, for a shot */
extern const char *shot_search;
extern int shot_search_at;
void search_page_shot(search_page *p);

#endif
