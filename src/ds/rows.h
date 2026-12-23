/* SPDX-License-Identifier: GPL-3.0-only */
/* A page's rows: a list on the ground, each row a picture or a number, a
 * name, and words at its end, the focus plate and the window gliding as the
 * List view's do (src/gamelist.c, DESIGN.md 11.39). MP4's Library, its
 * artists, its songs, an album's songs and Up Next (DESIGN.md 11.92).
 *
 * The List view is a shelf's: its rows are games, with a mark, a heart and a
 * folder's count, and its media stands beside them. These rows are any
 * page's, so what a row shows is the caller's: its name (data: it slides
 * while focused where it is longer than its room, and is cut elsewhere), the
 * words at its end (**chrome**, **text-dim**), and what stands before the
 * name, drawn by the caller in the box it is given (a cover, a mark, a
 * song's number).
 *
 * The focus is the look's Highlight, as on every list (src/ds/focus.h): Bar
 * a plate of **accent** with its words in **on-accent**, Border a ring, Lift
 * a plate of **surface** on a soft lift, None the name alone in **text**.
 *
 * Part of the design system (src/ds/, DESIGN.md "Where each part lives"):
 * nothing of src/main.c. */
#ifndef ZYPEROS_DS_ROWS_H
#define ZYPEROS_DS_ROWS_H

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

/* Where the list stands and where it is going, as rows: the first row in
 * sight and the plate, each easing from where it was to where the cursor has
 * put it (**move**, out). The caller keeps one a list. */
typedef struct {
	bool     set;
	int      cursor, count, rows;
	float    top_from, top_to, plate_from, plate_to;
	uint32_t moved;
	unsigned every;       /* the held repeat the move came on (src/keyrepeat.h) */
} ds_rows_motion;

typedef struct {
	/* The words' column: from x to x + w, the first row's top at y. The
	 * plate stands DS_ROWS_PLATE_OUT past it at each side. */
	SDL_Rect col;
	int rows;             /* rows in sight */
	int row_h;            /* a row: DS_LIST_ROW with a picture, DS_LOOK_LIST_ROW with none */
	int count, cursor;
	unsigned every;       /* the time between the held Up or Down's repeats; 0 a press */
	/* Row i's name, and the words at its end ("" or NULL for none) */
	const char *(*name_of)(void *ctx, int i);
	const char *(*end_of)(void *ctx, int i);
	/* What stands before the name, in `box` (lead_w wide, the row high):
	 * `ink` is the row's words' color. NULL with lead_w 0 for nothing. */
	void (*lead)(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink);
	int lead_w;
	/* A mark before the end's words, a ui_glyph, or -1: a favorite's heart,
	 * the song that plays. In **accent-ink**, the row's ink while focused
	 * on a plate. NULL for none on any row. */
	int (*mark_of)(void *ctx, int i);
} ds_rows;

/* Reset to the cursor, with no motion: a page opened, its list changed */
void ds_rows_reset(ds_rows_motion *m, int cursor, int count, int rows);
/* One frame. Returns when to draw again, in ms: 0 while it moves or a name
 * slides, UINT32_MAX when nothing does. `phase` is the sliding name's clock
 * (mq_phase). */
uint32_t ds_rows_draw(ds_rows_motion *m, SDL_Renderer *r, const ds_rows *in, void *ctx,
                      uint32_t now, uint32_t phase);
bool ds_rows_moving(const ds_rows_motion *m, uint32_t now);
/* The first row in sight for `cursor` of `count`, from `top` (-1: placed
 * again, the cursor in the middle): the cursor kept a row from the window's
 * edge where the list allows it, as the List view's */
int ds_rows_window(int cursor, int count, int top, int rows);

#endif
