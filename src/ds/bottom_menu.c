/* SPDX-License-Identifier: GPL-3.0-only */
/* The bottom menu. See src/ds/bottom_menu.h. */
#include "ds/bottom_menu.h"

#include "ds/focus.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "ds/panel.h"
#include "home.h"
#include "platform.h"   /* ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H */
#include "theme.h"
#include "ui.h"

#include <math.h>

static int in_sight(int nrows)
{
	return nrows < DS_BOTTOM_ROWS ? nrows : DS_BOTTOM_ROWS;
}

int ds_bottom_menu_first(int first, int sel, int nrows)
{
	int n = in_sight(nrows);

	if (first > nrows - n) first = nrows - n;
	if (first < sel - n + 1) first = sel - n + 1;
	if (first > sel) first = sel;
	return first > 0 ? first : 0;
}

ds_bottom_lay ds_bottom_menu_layout(int nlines, int nrows, int w, int h)
{
	ds_bottom_lay l = { 0 };
	int y = DS_BOTTOM_TOP;

	l.title_y = y + DS_BOTTOM_TITLE / 2;
	y += DS_BOTTOM_TITLE;
	for (int k = 0; k < nlines && k < DS_BOTTOM_LINES; k++, y += DS_BOTTOM_LINE)
		l.line_y[k] = y + DS_BOTTOM_LINE / 2;
	l.rule_y = y + DS_BOTTOM_RULE_AT;
	l.row_y = y + DS_BOTTOM_ROWS_AT;
	y = l.row_y + in_sight(nrows) * DS_BOTTOM_ROW + DS_BOTTOM_FOOT;
	l.panel = (SDL_Rect){ DS_BOTTOM_SIDE, h - y, w - 2 * DS_BOTTOM_SIDE, y };
	return l;
}

void ds_bottom_menu_draw(SDL_Renderer *r, const ds_bottom_menu *m, unsigned now)
{
	TTF_Font *title = ui_face_at(DS_BOTTOM_TITLE_SIZE, true), *meta = page_font(PAGE_META);
	TTF_Font *rowf = ui_face_at(DS_BOTTOM_ROW_SIZE, false);
	ds_bottom_lay l = ds_bottom_menu_layout(m->nlines, m->nrows, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	float in = !m->at || now - m->at >= DS_MS_MOVE ? 1 : ds_out((float)(now - m->at) / (float)DS_MS_MOVE);
	int x = l.panel.x, w = l.panel.w, y = l.panel.y + (int)lroundf((float)DS_BOTTOM_RISE * (1 - in));
	int n = in_sight(m->nrows), first = ds_bottom_menu_first(m->first, m->sel, m->nrows);
	char name[192];

	ui_scrim(r, 0);
	/* Its foot's corners are under the screen's edge, risen or rising */
	ui_panel(r, &(SDL_Rect){ x, y, w, l.panel.h + DS_RADIUS_PANEL + DS_BOTTOM_RISE }, DS_RADIUS_PANEL);
	ui_fit_text(title, m->title, name, sizeof name, w - 2 * DS_BOTTOM_PAD);
	ui_text(r, title, name, x + DS_BOTTOM_PAD, ui_cap_y(title, y + l.title_y), -1, UI_TEXT);
	for (int k = 0; k < m->nlines && k < DS_BOTTOM_LINES; k++)
		ui_text(r, meta, m->line[k], x + DS_BOTTOM_PAD, ui_cap_y(meta, y + l.line_y[k]), -1, UI_TEXT_DIM);
	ds_panel_rule(r, x + DS_BOTTOM_PAD, y + l.rule_y, w - 2 * DS_BOTTOM_PAD, ui_col(theme()->edge, 255));
	/* The upper one's foot is on the first row's edge: the rows go over it */
	if (first > 0)
		ds_more(r, (float)x + (float)w / 2, (float)(y + l.rule_y + DS_RULE + DS_BOTTOM_MORE_UP), true, UI_TEXT_DIM);
	if (first + n < m->nrows)
		ds_more(r, (float)x + (float)w / 2, (float)(y + l.row_y + n * DS_BOTTOM_ROW + DS_BOTTOM_MORE_DOWN), false, UI_TEXT_DIM);
	for (int k = 0; k < n; k++) {
		const ds_bottom_row *q = &m->row[first + k];
		int ry = y + l.row_y + k * DS_BOTTOM_ROW, cy = ui_cap_y(rowf, ry + DS_BOTTOM_ROW / 2), room = w - 2 * DS_BOTTOM_PAD;
		bool on = first + k == m->sel;
		SDL_Color over = ui_col(theme()->on_accent, q->dead ? 140 : 255);

		if (on)
			ui_round_rect(r, &(SDL_Rect){ x + DS_BOTTOM_FILL_IN, ry, w - 2 * DS_BOTTOM_FILL_IN, DS_BOTTOM_ROW },
			              DS_RADIUS_ROW, ui_col(theme()->accent, 255));
		if (q->value) {
			ui_text(r, rowf, q->value, x + w - DS_BOTTOM_PAD, cy, 1, on ? over : UI_TEXT_DIM);
			room -= ui_text_width(rowf, q->value) + DS_BOTTOM_VALUE_GAP;
		}
		ui_fit_text(rowf, q->word, name, sizeof name, room);
		ui_text(r, rowf, name, x + DS_BOTTOM_PAD, cy, -1, on ? over : q->dead ? UI_TEXT_DIM : UI_TEXT_SOFT);
	}
}
