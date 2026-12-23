/* SPDX-License-Identifier: GPL-3.0-only */
/* Report a Bug's panel. See reportpanel.h; the code's tile is Wi-Fi File
 * Transfer's (src/hotpanel.c), the slab, its rule and its legend every
 * panel's (src/ds/panel.h). I picked the layout in the Report a Bug lab
 * (2026-12-18): its own screen, a large code, one name, one line, the
 * address, nothing else. Test This Build's three steps in place of the line
 * and the address, and its bar, in the Tests and Pack lab (2026-12-18). The
 * column lined up with the code, in the Report a Bug lab's second round
 * (2026-12-19): the column floated in the middle of the tile, as wide as the
 * address, so it touched the panel's edge and lined up with nothing. */
#include <stdio.h>
#include <string.h>

#include "canvas.h"
#include "config.h"   /* CFG_NO_COLOR: the neutral light */
#include "design.h"
#include "ds/focus.h"  /* ds_round_ring: a step's ring */
#include "ds/glyph.h"
#include "ds/mark.h"   /* ds_bar */
#include "ds/panel.h"
#include "hotpanel.h"
#include "i18n.h"
#include "keyhints.h"
#include "platform.h"
#include "reportpanel.h"
#include "ui.h"

/* The panel's air and its gaps, on the grid; the panel as wide as the 4:3
 * block less 40 a side (Player 2's with its code, src/p2panel.c), between
 * the status corner's row and the screen's foot */
#define RP_PAD       (4 * DS_GRID)
#define RP_GAP       (2 * DS_GRID)       /* between the column's entries */
#define RP_COL_GAP   (5 * DS_GRID)       /* between the tile and the column */
/* The column's least width: the name on one line and the line on two in
 * English, and air between the address and the panel's edge. The tile is
 * what is left; on a 4:3 canvas the code is 33 squares of 10 units (37 of 9
 * with a ticket), where the address's width alone left 11 (10). */
#define RP_COL_MIN   (52 * DS_GRID)
#define RP_W         (CANVAS_W - 2 * DS_CAPTION_INSET)
#define RP_TOP       (12 * DS_GRID)      /* a grid step under the status corner's row */
#define RP_FOOT      24                  /* off the screen's foot */
#define RP_TITLE_LINES 2
#define RP_LINE_LINES 3
#define RP_STATUS_LINES 3
#define RP_TICK      30                  /* the tick before "Logs sent", as the lab's */
#define RP_TICK_GAP  (DS_GRID + DS_GRID / 2)
/* A step's number: the size of the top bar's, as the Tests and Pack lab's
 * (2026-12-18); its disc a grid step taller than a **meta** line, the
 * words a tick's gap beside it */
#define RP_STEP_PT   DS_TYPE_TOPBAR
#define RP_STEP_D    (ui_font_line(UI_F_META) + DS_GRID)
/* The code faded while the logs go: the panel's **surface** over it */
#define RP_DIM_A     191

typedef struct {
	SDL_Rect panel;
	int      side, module, col_x, col_w;
	int      col_y;                  /* the column's first line's top */
	int      foot_y;                 /* the status's room's top: its last line on the code's last row */
	int      rule_y, legend_cy;
	char     title[RP_TITLE_LINES][LB_LINE];
	int      ntitle;
	char     line[RP_LINE_LINES][LB_LINE];
	int      nline;
	char     status[RP_STATUS_LINES][LB_LINE];
	int      nstatus, status_room;   /* the status's lines, and the most of the three's */
	char     step[REPORT_STEPS][RP_LINE_LINES][LB_LINE];
	int      nstep[REPORT_STEPS], step_h[REPORT_STEPS];
} rp_geom;

/* The status line's words in the column: a mark's room before Logs sent
 * and Logs saved on the card */
static int status_lines(const char *s, bool tick, int col_w, char lines[][LB_LINE])
{
	return ui_balance_lines(ui_font(UI_F_META), s, col_w - (tick ? RP_TICK + RP_TICK_GAP : 0), RP_STATUS_LINES,
	                        lines);
}

static bool marked(report_logs l)
{
	return l == REPORT_LOGS_SENT || l == REPORT_LOGS_SAVED;
}

/* From a line's top to its capitals' top, and to its baseline (ui_line_y's
 * rule: the capitals' middle two fifths of the way down the line) */
static int cap_top_in(ui_font_role role)
{
	return ui_font_line(role) * 2 / 5 - ui_cap_height(ui_font(role)) / 2;
}

static int baseline_in(ui_font_role role)
{
	return ui_font_line(role) * 2 / 5 + ui_cap_height(ui_font(role)) / 2;
}

static void geom(const reportpanel *p, rp_geom *g)
{
	TTF_Font *fl = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_META);
	const int label = ui_font_line(UI_F_LABEL), meta = ui_font_line(UI_F_META);
	/* the most the panel can be tall: the screen less its top and foot */
	const int room_h = ZYPEROS_SCREEN_H - RP_TOP - RP_FOOT;
	/* the foot: a rule, then the legend's row */
	const int foot = RP_GAP + DS_RULE + RP_GAP + KEYHINTS_ROW;
	int col, k, most, n, col_h, inner;

	memset(g, 0, sizeof *g);
	g->panel.w = RP_W;
	inner = g->panel.w - 2 * RP_PAD;
	/* The column: as wide as the address, which is the same in every
	 * language and never breaks, and never under RP_COL_MIN; the rest goes
	 * on more lines in it, so the code is as large in every language */
	col = ui_text_width(fm, p->addr ? p->addr : "");
	if (col < RP_COL_MIN) col = RP_COL_MIN;
	/* The code: a tile as large as is left beside the column and under the
	 * panel's top, the same whatever the link (it holds still as the ticket
	 * comes), and the code drawn now in it as large as it holds, whole units
	 * a module with its four modules of light each side: a link with a
	 * ticket has more modules, each a unit smaller */
	most = inner - RP_COL_GAP - col;
	if (most > room_h - 2 * RP_PAD - foot) most = room_h - 2 * RP_PAD - foot;
	n = hotpanel_code_side(p->qr_most && *p->qr_most ? p->qr_most : p->qr, 1);
	if ((k = hotpanel_code_side(p->qr, 1)) > n) n = k;
	if (n < 1) n = 1;
	g->side = most > n ? most : n;
	k = hotpanel_code_side(p->qr, 1);
	g->module = k > 0 && g->side / k > 1 ? g->side / k : 1;
	g->col_x = RP_PAD + g->side + RP_COL_GAP;
	g->col_w = g->panel.w - RP_PAD - g->col_x;

	g->ntitle = p->title && *p->title ? ui_balance_lines(fl, p->title, g->col_w, RP_TITLE_LINES, g->title) : 0;
	/* balanced, so no word stands alone on the last line */
	g->nline = !p->nsteps && p->line && *p->line ? ui_balance_lines(fm, p->line, g->col_w, RP_LINE_LINES, g->line) : 0;
	/* Test This Build's steps: each its disc and its words beside it, as
	 * tall as the two's taller */
	for (k = 0; k < p->nsteps && k < REPORT_STEPS; k++) {
		g->nstep[k] = p->step[k] && *p->step[k]
		            ? ui_fill_lines(fm, p->step[k], g->col_w - RP_STEP_D - RP_TICK_GAP, RP_LINE_LINES, g->step[k]) : 0;
		g->step_h[k] = g->nstep[k] * meta > RP_STEP_D ? g->nstep[k] * meta : RP_STEP_D;
	}
	g->nstatus = p->status && *p->status ? status_lines(p->status, marked(p->logs), g->col_w, g->status) : 0;
	/* Room for the longest of them, so nothing moves as the logs go: Test
	 * This Build's four, and Report a Bug's ways to the card too */
	{
		static const str_id ROOM[] = { S_REPORT_SENDING, S_REPORT_SENT, S_REPORT_NOT_SENT, S_REPORT_LIMIT,
		                                S_REPORT_SAVING, S_REPORT_SAVED, S_REPORT_SAVED_NO_WIFI,
		                                S_REPORT_NOT_SAVED };
		char tmp[RP_STATUS_LINES][LB_LINE];
		int m, i, last = p->nsteps ? 4 : (int)(sizeof ROOM / sizeof ROOM[0]);

		g->status_room = 0;
		for (i = 0; i < last; i++) {
			bool mark = ROOM[i] == S_REPORT_SENT || ROOM[i] == S_REPORT_SAVED || ROOM[i] == S_REPORT_SAVED_NO_WIFI;

			if ((m = status_lines(T(ROOM[i]), mark, g->col_w, tmp)) > g->status_room) g->status_room = m;
		}
		if (p->status && (m = status_lines(p->status, marked(p->logs), g->col_w, tmp)) > g->status_room)
			g->status_room = m;
	}
	/* The column lined up with the code: the first line's capitals' top on
	 * its first row, and the status's room at the foot, its last line's
	 * baseline on its last row (Test This Build's bar's foot there instead).
	 * Words too long for the two to fit apart put the status under the
	 * rest, and the panel grows to hold it. */
	{
		int cn = hotpanel_code_modules(p->qr), q0, q1, top_h, foot_h;

		q0 = RP_PAD + (g->side - cn * g->module) / 2;
		q1 = q0 + cn * g->module;
		g->col_y = q0 - cap_top_in(g->ntitle ? UI_F_LABEL : UI_F_META);
		if (g->col_y < RP_PAD) g->col_y = RP_PAD;
		top_h = g->ntitle * label;
		if (p->nsteps)
			for (k = 0; k < p->nsteps && k < REPORT_STEPS; k++) top_h += RP_GAP + g->step_h[k];
		else
			top_h += RP_GAP + g->nline * meta + RP_GAP + meta;
		if (!g->ntitle) top_h -= RP_GAP;
		col_h = top_h;
		if (p->logs != REPORT_LOGS_NONE) {
			foot_h = g->status_room * meta + (p->nsteps ? RP_GAP + DS_BAR : 0);
			g->foot_y = p->nsteps ? q1 - foot_h : q1 - baseline_in(UI_F_META) - (g->status_room - 1) * meta;
			if (g->foot_y < g->col_y + top_h + RP_GAP) g->foot_y = g->col_y + top_h + RP_GAP;
			col_h = g->foot_y + foot_h - g->col_y;
		}
		col_h += g->col_y - RP_PAD;
	}

	g->rule_y = RP_PAD + (g->side > col_h ? g->side : col_h) + RP_GAP;
	g->legend_cy = g->rule_y + DS_RULE + RP_GAP + KEYHINTS_ROW / 2;
	g->panel.h = g->legend_cy + KEYHINTS_ROW / 2 + RP_PAD - DS_GRID;

	g->panel.x = (ZYPEROS_SCREEN_W - g->panel.w) / 2;
	g->panel.y = (ZYPEROS_SCREEN_H - g->panel.h) / 2;
	if (g->panel.y < RP_TOP) g->panel.y = RP_TOP;
	if (g->panel.y + g->panel.h > ZYPEROS_SCREEN_H - RP_FOOT) g->panel.y = ZYPEROS_SCREEN_H - RP_FOOT - g->panel.h;
	g->col_x += g->panel.x;
	g->col_y += g->panel.y;
	g->foot_y += g->panel.y;
	g->rule_y += g->panel.y;
	g->legend_cy += g->panel.y;
}

/* Test This Build's steps from `y`, under the name: each a disc with its
 * number, **accent** with **on-accent** for the one lit, an **edge** ring
 * for the others, a tick in it for one done; the words beside it in
 * **meta**, **text** for the one lit, **text-soft** done, **text-dim** to
 * come. Where the column ends. */
static int draw_steps(SDL_Renderer *r, const reportpanel *p, const rp_geom *g, int y)
{
	TTF_Font *fm = ui_font(UI_F_META), *fn = ui_face_at(RP_STEP_PT, true);
	const int meta = ui_font_line(UI_F_META), d = RP_STEP_D;
	int k, i;

	for (k = 0; k < p->nsteps && k < REPORT_STEPS; k++) {
		const bool now = k == p->step_now, done = k < p->step_now;
		SDL_Color c = now ? UI_TEXT : done ? UI_TEXT_SOFT : UI_TEXT_DIM;
		/* the disc centred on the words' first line, or the words on the
		 * disc where they are one line */
		int top = y + RP_GAP, ty = top + (g->nstep[k] > 1 ? 0 : (d - meta) / 2);
		int dy = top + (g->nstep[k] > 1 ? (meta - d) / 2 : 0), cx = g->col_x + d / 2, cy = dy + d / 2;
		SDL_Rect disc = { g->col_x, dy, d, d };

		if (now) {
			ui_round_rect(r, &disc, d / 2, ui_col(theme()->accent, 255));
		} else {
			SDL_Rect hole = { disc.x + DS_FRAME, disc.y + DS_FRAME, d - 2 * DS_FRAME, d - 2 * DS_FRAME };

			ds_round_ring(r, disc, hole, d / 2, d / 2 - DS_FRAME, ui_col(theme()->edge, 255));
		}
		if (done) {
			ui_glyph_draw(r, UI_GLYPH_CHECK, cx, cy, RP_TICK, c);
		} else if (fn) {
			char num[4];

			snprintf(num, sizeof num, "%d", k + 1);
			ui_text(r, fn, num, cx, ui_cap_y(fn, cy), 0, now ? ui_col(theme()->on_accent, 255) : c);
		}
		for (i = 0; i < g->nstep[k]; i++)
			ui_text(r, fm, g->step[k][i], g->col_x + d + RP_TICK_GAP, ui_line_y(UI_F_META, ty + i * meta), -1, c);
		if (g->nstep[k] > 1) ui_fit_drawn(p->step[k]);
		y = top + g->step_h[k];
	}
	return y;
}

SDL_Rect reportpanel_rect(const reportpanel *p)
{
	rp_geom g;

	geom(p, &g);
	return g.panel;
}

void reportpanel_draw(SDL_Renderer *r, const reportpanel *p, bool lift)
{
	TTF_Font *fl = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_META);
	const int label = ui_font_line(UI_F_LABEL), meta = ui_font_line(UI_F_META);
	rp_geom g;
	int i, y, lx, w;

	geom(p, &g);
	lx = g.panel.x + RP_PAD;
	w = g.panel.w - 2 * RP_PAD;
	/* DESIGN.md 11.3: **surface** in an **edge** frame, lifted off the shelf */
	ds_panel_slab(r, &g.panel, CFG_NO_COLOR, lift);
	if (p->open) hotpanel_code_in_open(r, lx, g.panel.y + RP_PAD, g.side, g.module, p->qr);
	else hotpanel_code_in(r, lx, g.panel.y + RP_PAD, g.side, g.module, p->qr);
	if (p->code_dim) {
		/* the panel's **surface** over the tile: the code at a quarter */
		SDL_Rect t = { lx, g.panel.y + RP_PAD, g.side, g.side };

		ui_round_rect(r, &t, DS_RADIUS_ROW, ui_col(theme()->surface, RP_DIM_A));
	}

	y = g.col_y;
	for (i = 0; i < g.ntitle; i++, y += label)
		ui_text(r, fl, g.title[i], g.col_x, ui_line_y(UI_F_LABEL, y), -1, UI_TEXT);
	if (g.ntitle > 1) ui_fit_drawn(p->title);
	if (p->nsteps) {
		y = draw_steps(r, p, &g, y);
	} else {
		y += RP_GAP;
		for (i = 0; i < g.nline; i++, y += meta)
			ui_text(r, fm, g.line[i], g.col_x, ui_line_y(UI_F_META, y), -1, UI_TEXT_SOFT);
		if (g.nline > 1) ui_fit_drawn(p->line);
		y += RP_GAP;
		ui_text(r, fm, p->addr ? p->addr : "", g.col_x, ui_line_y(UI_F_META, y), -1, UI_TEXT_DIM);
		y += meta;
	}
	if (p->logs != REPORT_LOGS_NONE && g.nstatus) {
		int x = g.col_x;
		SDL_Color c = UI_TEXT_DIM;

		/* at the foot of its room, its last line on the code's last row */
		y = g.foot_y + (g.status_room - g.nstatus) * meta;
		if (p->logs == REPORT_LOGS_SENT) {
			/* a tick, then the words, both in **accent-ink** */
			c = ui_col(theme()->accent_ink, 255);
			ui_glyph_draw(r, UI_GLYPH_CHECK, x + RP_TICK / 2, y + meta / 2, RP_TICK, c);
			x += RP_TICK + RP_TICK_GAP;
		} else if (p->logs == REPORT_LOGS_SAVED) {
			/* the to-card mark, then the words, both in **text-soft** */
			c = UI_TEXT_SOFT;
			ui_glyph_draw(r, UI_GLYPH_TO_CARD, x + RP_TICK / 2, y + meta / 2, RP_TICK, c);
			x += RP_TICK + RP_TICK_GAP;
		} else if (p->logs == REPORT_LOGS_LIMIT) {
			c = ui_col(theme()->warning, 255);
		}
		for (i = 0; i < g.nstatus; i++, y += meta)
			ui_text(r, fm, g.status[i], x, ui_line_y(UI_F_META, y), -1, c);
		if (g.nstatus > 1) ui_fit_drawn(p->status);
		/* Test This Build's bar: **track**, filled in **accent-ink** */
		if (p->bar && p->logs == REPORT_LOGS_SENDING) {
			int pc = p->percent < 0 ? 0 : p->percent > 100 ? 100 : p->percent;

			ds_bar(r, g.col_x, g.foot_y + g.status_room * meta + RP_GAP, g.col_w, g.col_w * pc / 100, 255);
		}
	}
	/* The rule in **edge** and the button hints centred at the foot, as
	 * every panel's (DESIGN.md 11.4) */
	ds_panel_rule(r, lx, g.rule_y, w, ui_col(theme()->edge, 255));
	ds_panel_legend(r, p->legend, lx, lx + w, g.legend_cy);
}
