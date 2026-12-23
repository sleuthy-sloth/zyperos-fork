/* SPDX-License-Identifier: GPL-3.0-only */
/* See rows.h. */
#include "ds/rows.h"

#include "design.h"
#include "ds/focus.h"
#include "ds/glyph.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "home.h"          /* page_font: the shelves' type */
#include "keyrepeat.h"     /* repeat_paced: a held list's glide */
#include "look.h"
#include "theme.h"
#include "ui.h"

#include <math.h>
#include <stdlib.h>

/* A row's corner, the List view's and a menu row's */
#define ROWS_RADIUS DS_RADIUS_CELL

void ds_rows_reset(ds_rows_motion *m, int cursor, int count, int rows)
{
	int top = ds_rows_window(cursor, count, -1, rows);

	*m = (ds_rows_motion){ .set = true, .cursor = cursor, .count = count, .rows = rows,
	                       .top_from = (float)top, .top_to = (float)top,
	                       .plate_from = (float)cursor, .plate_to = (float)cursor };
}

int ds_rows_window(int cursor, int count, int top, int rows)
{
	int most = count - rows;

	if (count <= rows) return 0;
	if (top < 0) top = cursor - rows / 2;
	if (cursor < top + 1) top = cursor - 1;
	if (cursor > top + rows - 2) top = cursor - rows + 2;
	if (top > most) top = most;
	if (top < 0) top = 0;
	return top;
}

static float lerp_out(float from, float to, uint32_t since)
{
	float k = (float)since / DS_MS_MOVE;

	if (k >= 1) return to;
	return from + (to - from) * ds_out(k);
}

static uint32_t since_of(const ds_rows_motion *m, uint32_t now)
{
	return repeat_paced(now - m->moved, m->every);
}

bool ds_rows_moving(const ds_rows_motion *m, uint32_t now)
{
	return m->set && since_of(m, now) < DS_MS_MOVE &&
	       (m->top_from != m->top_to || m->plate_from != m->plate_to);
}

/* The cursor moved: both glide from where they are to where it put them; a
 * jump of more than a row (a letter, a page, round past an end) shows where
 * it lands and a short glide into it, so no row races past */
static void follow(ds_rows_motion *m, const ds_rows *in, uint32_t now)
{
	float top, plate;
	int to;

	if (!m->set || m->count != in->count || m->rows != in->rows) {
		ds_rows_reset(m, in->cursor, in->count, in->rows);
		return;
	}
	if (m->cursor == in->cursor) return;
	top = lerp_out(m->top_from, m->top_to, since_of(m, now));
	plate = lerp_out(m->plate_from, m->plate_to, since_of(m, now));
	to = ds_rows_window(in->cursor, in->count, (int)lroundf(m->top_to), in->rows);
	if (abs(in->cursor - m->cursor) > 1) {
		int dir = in->cursor > m->cursor ? 1 : -1;

		top = (float)to - (to != (int)lroundf(m->top_to) ? dir * .2f : 0);
		plate = (float)in->cursor - dir * .2f;
	}
	m->top_from = top;
	m->top_to = (float)to;
	m->plate_from = plate;
	m->plate_to = (float)in->cursor;
	m->cursor = in->cursor;
	m->moved = now;
	m->every = in->every;
}

static void row(SDL_Renderer *r, const ds_rows *in, void *ctx, int i, int y, bool focus, bool on_fill,
                uint32_t phase, uint32_t *wait)
{
	TTF_Font *f = page_font(PAGE_META), *small = page_font(PAGE_CHROME);
	const int cy = y + in->row_h / 2;
	SDL_Color ink = focus ? (on_fill ? ui_col(theme()->on_accent, 255) : UI_TEXT) : UI_TEXT_SOFT;
	SDL_Color dim = focus && on_fill ? ui_col(theme()->on_accent, 255) : UI_TEXT_DIM;
	const char *name = in->name_of(ctx, i), *end = in->end_of ? in->end_of(ctx, i) : NULL;
	int x1 = in->col.x + in->col.w, nx = in->col.x + in->lead_w, mark = in->mark_of ? in->mark_of(ctx, i) : -1;
	int room;

	if (in->lead && in->lead_w > 0)
		in->lead(ctx, r, i, (SDL_Rect){ in->col.x, y, in->lead_w, in->row_h }, focus, ink);
	if (end && end[0]) {
		x1 -= ui_text_tabular_width(small, end);
		ui_text_tabular(r, small, end, in->col.x + in->col.w, ui_cap_y(small, cy), 1, dim);
		x1 -= DS_HINT_GAP;
	}
	if (mark >= 0) {
		x1 -= DS_LINE_CHROME;
		ui_glyph_draw(r, (ui_glyph)mark, x1 + DS_LINE_CHROME / 2, cy, DS_LINE_CHROME,
		              focus && on_fill ? ui_col(theme()->on_accent, 255) : ui_col(theme()->accent_ink, 255));
		x1 -= DS_HINT_GAP;
	}
	/* None (Highlight): no plate, so the focused name stands in a little */
	if (focus && look_focus() == LOOK_FOCUS_NONE) nx += DS_HINT_GAP;
	room = x1 - DS_HINT_GAP - nx;
	if (room <= 0) return;
	if (focus && ui_text_width(f, name) > room) {
		unsigned next;

		ui_text_marquee(r, f, name, nx, ui_cap_y(f, cy), room, phase, ink);
		next = ui_pingpong_wait(ui_text_width(f, name) - room, phase);
		if (next < *wait) *wait = next;
	} else {
		/* LB_LINE, the most ui_fit_text remembers (src/gamelist.c) */
		char fit[LB_LINE];

		ui_fit_text(f, name, fit, sizeof fit, room);
		ui_text(r, f, fit, nx, ui_cap_y(f, cy), -1, ink);
	}
}

uint32_t ds_rows_draw(ds_rows_motion *m, SDL_Renderer *r, const ds_rows *in, void *ctx,
                      uint32_t now, uint32_t phase)
{
	const ds_focus_marks mk = ds_focus_marks_of(DS_FOCUS_COVER);
	const int px = in->col.x - DS_ROWS_PLATE_OUT, pw = in->col.w + 2 * DS_ROWS_PLATE_OUT;
	uint32_t wait = UINT32_MAX;
	float top, plate;
	int first, i;

	follow(m, in, now);
	if (ds_rows_moving(m, now)) wait = 0;
	top = lerp_out(m->top_from, m->top_to, since_of(m, now));
	plate = lerp_out(m->plate_from, m->plate_to, since_of(m, now));

	SDL_RenderSetClipRect(r, &(SDL_Rect){ 0, in->col.y, px + pw + DS_ROWS_PLATE_OUT, in->rows * in->row_h });
	if (in->count > 0 && mk.focus != LOOK_FOCUS_NONE) {
		SDL_Rect pl = { px, in->col.y + (int)lroundf((plate - top) * in->row_h), pw, in->row_h };

		if (mk.focus == LOOK_FOCUS_BORDER)
			ds_focus_ring_in(r, (SDL_FRect){ (float)pl.x, (float)pl.y, (float)pl.w, (float)pl.h }, ROWS_RADIUS, 255);
		else if (mk.focus == LOOK_FOCUS_LIFT) {
			ui_lift_focus(r, &pl, false, 1);
			ui_round_rect(r, &pl, ROWS_RADIUS, ui_col(theme()->surface, 255));
		} else
			ui_round_rect(r, &pl, ROWS_RADIUS, ui_col(theme()->accent, 255));
	}
	first = (int)floorf(top);
	for (i = first; i <= first + in->rows && i < in->count; i++) {
		if (i < 0) continue;
		row(r, in, ctx, i, in->col.y + (int)lroundf((i - top) * in->row_h), i == in->cursor,
		    mk.focus == LOOK_FOCUS_BAR, phase, &wait);
	}
	SDL_RenderSetClipRect(r, NULL);
	/* More above, more below: the menus' small triangles */
	if (top > 0.01f)
		ds_more(r, px + pw / 2.0f, in->col.y - DS_RELATED - DS_MORE_H / 2.0f, true, UI_TEXT_DIM);
	if (top + in->rows < in->count - 0.01f)
		ds_more(r, px + pw / 2.0f, in->col.y + in->rows * in->row_h + DS_RELATED + DS_MORE_H / 2.0f, false,
		        UI_TEXT_DIM);
	return wait;
}
