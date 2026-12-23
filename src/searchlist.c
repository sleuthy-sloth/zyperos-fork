/* SPDX-License-Identifier: GPL-3.0-only */
/* See searchlist.h. */
#include "searchlist.h"

#include "ds/flex.h"
#include "listbox.h"     /* the List view's first row, this page's too */

#include <math.h>

sl_boxes sl_boxes_for(SDL_Rect sys, int keys_y, int screen_w, int screen_h)
{
	ds_flex F;
	sl_boxes b;
	const int top = gl_boxes_for(sys, screen_w, screen_h).list.y;
	const int air = (SL_ROW - DS_LINE_META) / 2;
	int row, words, name, one, two;

	b.rows = (keys_y - DS_FOOT_GAP - top - SL_OPEN) / SL_ROW;
	b.list = (SDL_Rect){ sys.x, top, sys.w, b.rows * SL_ROW + SL_OPEN };
	b.plate_x = b.list.x - DS_SECTION;
	b.plate_w = b.list.w + 2 * DS_SECTION;

	row = ds_flex_begin(&F, b.list.w, SL_ROW + SL_OPEN,
	                    &(ds_box){ .dir = DS_ROW, .gap = DS_SECTION, .align = DS_A_START });
	one = ds_flex_add(&F, row, &(ds_box){ .pad = { 0, (SL_ROW - SL_ART) / 2, 0, 0 },
	                                      .w = SL_ART, .h = (SL_ROW + SL_ART) / 2 });
	const int art = ds_flex_add(&F, one, &(ds_box){ .w = SL_ART, .h = SL_ART });
	words = ds_flex_add(&F, row, &(ds_box){ .dir = DS_COL, .pad = { 0, air, 0, air }, .grow = 1 });
	name = ds_flex_add(&F, words, &(ds_box){ .h = DS_LINE_META });
	two = ds_flex_add(&F, words, &(ds_box){ .dir = DS_COL, .pad = { 0, DS_RELATED, 0, 0 } });
	one = ds_flex_add(&F, two, &(ds_box){ .h = DS_LINE_SUPPORT });
	two = ds_flex_add(&F, two, &(ds_box){ .h = DS_LINE_SUPPORT });
	ds_flex_solve(&F);
	b.art = ds_flex_rect(&F, art);
	b.name = ds_flex_rect(&F, name);
	b.fact[0] = ds_flex_rect(&F, one);
	b.fact[1] = ds_flex_rect(&F, two);
	return b;
}

int sl_window(int cursor, int count, int rows, int top)
{
	const int most = count - rows;

	if (most <= 0) return 0;
	if (top < 0) top = cursor - rows / 2;
	if (cursor < top + 1) top = cursor - 1;
	if (cursor > top + rows - 2) top = cursor - rows + 2;
	return top > most ? most : top < 0 ? 0 : top;
}

float sl_row_open(int i, float focus)
{
	return fmaxf(0, 1 - fabsf((float)i - focus));
}

float sl_row_y(int i, float top, float focus)
{
	/* The rows over the focus are closed; those past it stand under all of
	 * what is open; the one it comes to, under the part it has not taken */
	const float past = (float)i - focus;

	return ((float)i - top) * SL_ROW + SL_OPEN * (past <= 0 ? 0 : past >= 1 ? 1 : past);
}
