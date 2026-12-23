/* SPDX-License-Identifier: GPL-3.0-only */
/* The Search page's boxes and its window (DESIGN.md 11.89): the rows down
 * the page, each a cover at the left of its name, and the focused one open
 * to twice its height with its details under its name.
 *
 * The rows are as tall in all wherever the focus is: one of them is always
 * open. As the focus glides from a row to the next, the one it leaves closes
 * by as much as the one it comes to opens (sl_row_y), so the rows past the
 * two never move and the fill keeps its size.
 *
 * Pure, so tools/searchlist-check.c holds it on a build machine; drawn by
 * src/search_page.c. */
#ifndef ZYPEROS_SEARCHLIST_H
#define ZYPEROS_SEARCHLIST_H

#include <SDL.h>

#include "ds/layout.h"

/* A row's cover: a square, this far over a line's height */
#define SL_ART      68
/* A name's line in the middle of its row, half a line of air over and under */
#define SL_ROW      (2 * DS_LINE_META)
/* What the open row adds: its two lines of details under the name's line, the
 * air under them the same as over the name */
#define SL_OPEN     (DS_RELATED + 2 * DS_LINE_SUPPORT)

typedef struct {
	int rows;          /* the rows in sight, the open one counted once */
	SDL_Rect list;     /* the rows' column: from margin to margin, `rows` and SL_OPEN tall */
	int plate_x, plate_w;   /* the focus's fill: a section past the column at each side */
	/* In a row, from its own top left: the cover, the name's line, the two
	 * lines of details (in the open row), and the whole width's right end */
	SDL_Rect art, name, fact[2];
} sl_boxes;

/* The boxes under a heading's line `sys`, over the keys' top `keys_y`, the
 * first row where the List view has its own (src/listbox.h) */
sl_boxes sl_boxes_for(SDL_Rect sys, int keys_y, int screen_w, int screen_h);

/* The first row in sight for `cursor` among `count`, from the one there was
 * (`top`, negative for none): moved only as far as it must, a row kept in
 * sight past the cursor, as every list's (gl_window) */
int sl_window(int cursor, int count, int rows, int top);

/* Row `i`'s top from the list's, the window's first row at `top` and the
 * focus at `focus`, both in rows and both gliding */
float sl_row_y(int i, float top, float focus);
/* How open row `i` is with the focus at `focus`: 1 the focus, 0 a row away */
float sl_row_open(int i, float focus);

#endif
