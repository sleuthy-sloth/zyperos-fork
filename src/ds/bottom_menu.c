/* SPDX-License-Identifier: GPL-3.0-only */
/* The bottom menu. See src/ds/bottom_menu.h. */
#include "ds/bottom_menu.h"

#include "ds/focus.h"
#include "ds/layout.h"
#include "ds/panel.h"
#include "home.h"
#include "platform.h"   /* ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H */
#include "theme.h"
#include "ui.h"

#include <math.h>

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
	y = l.row_y + nrows * DS_BOTTOM_ROW + DS_BOTTOM_FOOT;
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
	char name[192];

	ui_scrim(r, 0);
	/* Its foot's corners are under the screen's edge, risen or rising */
	ui_panel(r, &(SDL_Rect){ x, y, w, l.panel.h + DS_RADIUS_PANEL + DS_BOTTOM_RISE }, DS_RADIUS_PANEL);
	ui_fit_text(title, m->title, name, sizeof name, w - 2 * DS_BOTTOM_PAD);
	ui_text(r, title, name, x + DS_BOTTOM_PAD, ui_cap_y(title, y + l.title_y), -1, UI_TEXT);
	for (int k = 0; k < m->nlines && k < DS_BOTTOM_LINES; k++)
		ui_text(r, meta, m->line[k], x + DS_BOTTOM_PAD, ui_cap_y(meta, y + l.line_y[k]), -1, UI_TEXT_DIM);
	ds_panel_rule(r, x + DS_BOTTOM_PAD, y + l.rule_y, w - 2 * DS_BOTTOM_PAD, ui_col(theme()->edge, 255));
	for (int k = 0; k < m->nrows; k++) {
		const ds_bottom_row *q = &m->row[k];
		int ry = y + l.row_y + k * DS_BOTTOM_ROW;
		bool on = k == m->sel;

		if (on)
			ui_round_rect(r, &(SDL_Rect){ x + DS_BOTTOM_FILL_IN, ry, w - 2 * DS_BOTTOM_FILL_IN, DS_BOTTOM_ROW },
			              DS_RADIUS_ROW, ui_col(theme()->accent, 255));
		ui_text(r, rowf, q->word, x + DS_BOTTOM_PAD, ui_cap_y(rowf, ry + DS_BOTTOM_ROW / 2), -1,
		        on ? ui_col(theme()->on_accent, q->dead ? 140 : 255) : q->dead ? UI_TEXT_DIM : UI_TEXT_SOFT);
	}
}
