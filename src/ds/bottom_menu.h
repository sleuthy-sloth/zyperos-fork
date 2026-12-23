/* SPDX-License-Identifier: GPL-3.0-only */
/* The bottom menu (DESIGN.md 11.3, "The bottom menu"): what can be done with
 * the thing on the screen, risen from the screen's foot over it - a title,
 * up to three lines of its facts, a rule and the rows, six in sight and the
 * more marks where there are others. Part of the design
 * system (src/ds/, DESIGN.md "Where each part lives"): it lays out and
 * draws. The page under it, the words, the cursor and what a row does are
 * the caller's, which draws its page first and this over it each frame, so
 * a page that moves goes on moving. */
#ifndef ZYPEROS_DS_BOTTOM_MENU_H
#define ZYPEROS_DS_BOTTOM_MENU_H

#include <SDL.h>
#include <stdbool.h>

#define DS_BOTTOM_LINES 3

typedef struct {
	const char *word;
	bool dead;                /* it does nothing here: **text-dim**, and the cursor still stops on it */
	const char *value;        /* what it is set to, at its right end; NULL for none */
} ds_bottom_row;

typedef struct {
	const char *title;        /* one line, cut with an ellipsis when it is too long */
	const char *line[DS_BOTTOM_LINES];
	int nlines;               /* 0 to DS_BOTTOM_LINES */
	const ds_bottom_row *row;
	int nrows, sel;           /* all of them, and the one under the cursor */
	int first;                /* the first in sight (ds_bottom_menu_first) */
	unsigned at;              /* when it opened (anim_now), which it rises from; 0 at rest */
} ds_bottom_menu;

typedef struct {
	SDL_Rect panel;           /* at rest: its foot is the screen's */
	int title_y;              /* the title's middle, then each line's and the rule's top, */
	int line_y[DS_BOTTOM_LINES];
	int rule_y, row_y;        /* and the first row's: from the panel's top */
} ds_bottom_lay;

/* The first row in sight after the cursor moved: `first` still, or as little
 * past it as brings row `sel` in. The page keeps it from frame to frame. */
int ds_bottom_menu_first(int first, int sel, int nrows);

/* Where everything goes on a canvas `w` by `h`, with `nrows` in all: six
 * are the most it is high for. No SDL call. */
ds_bottom_lay ds_bottom_menu_layout(int nlines, int nrows, int w, int h);

/* The scrim over the page, and the menu on it at `now` (anim_now) */
void ds_bottom_menu_draw(SDL_Renderer *r, const ds_bottom_menu *m, unsigned now);

#endif
