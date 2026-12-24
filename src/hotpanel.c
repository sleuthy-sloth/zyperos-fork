/* SPDX-License-Identifier: GPL-3.0-only */
/* The hotspot's screen. See hotpanel.h, and DESIGN.md 11.16 for the layout
 * I picked in the hotspot lab (2026-11-05, "A whole
 * screen"). */
#include <stdio.h>
#include <string.h>

#include "design.h"
#include "ds/layout.h"
#include "ds/panel.h"
#include "hotpanel.h"
#include "platform.h"
#include "private.h"
#include "qr.h"
#include "ui.h"
#include "keyhints.h"
#include "keyhints_draw.h"

/* Everything starts 6 grid steps in from the left, as the lab drew it */
#define HOT_LEFT     (6 * DS_GRID)
#define HOT_TITLE_Y  (7 * DS_GRID)       /* the title's line */
#define HOT_SUB_Y    (17 * DS_GRID)      /* the line under it */
#define HOT_CODE_Y   (26 * DS_GRID)      /* the code's tile */
/* One module of the code is 12 units: half again the grid step, so the code is
 * 444 units, 5.5 cm on the Pixel 2, which a phone reads from arm's length.
 * On the panel that is 7.5 pixels, so every other module's edge falls between
 * two pixels; tools/qr-check.c's reading is of a picture at the panel's own
 * size for that reason. Four modules of light around it, as the standard asks. */
#define HOT_MODULE   12
#define HOT_QUIET    4
/* The column beside the code: its gap from the code, where it starts, and
 * each of its three entries' step down it */
#define HOT_GAP      (8 * DS_GRID)
#define HOT_COL_Y    (27 * DS_GRID)
#define HOT_STEP     (15 * DS_GRID)
#define HOT_ROWS_Y   (73 * DS_GRID)      /* Phones, then Now under it */
#define HOT_ROW_STEP (6 * DS_GRID)

/* The code for `text`, made once and kept until the text changes: it changes
 * once a screen. Two kept, for a screen with two codes (About's last page,
 * the Discord's and the tip's), the one used longer ago made again. */
static int code(const char *text, const unsigned char **mods)
{
	static unsigned char m[2][QR_SIZE_MAX * QR_SIZE_MAX];
	static char made[2][192];
	static int size[2], last;
	int k;

	if (!text) text = "";
	for (k = 0; k < 2; k++)
		if (size[k] && !strcmp(made[k], text)) break;
	if (k == 2) {
		k = !last;
		snprintf(made[k], sizeof made[k], "%s", text);
		size[k] = qr_encode(text, m[k]);
	}
	last = k;
	*mods = m[k];
	return size[k];
}

int hotpanel_code_side(const char *qr, int module)
{
	const unsigned char *m;

	return (code(qr, &m) + 2 * HOT_QUIET) * module;
}

int hotpanel_code_modules(const char *qr)
{
	const unsigned char *m;

	return code(qr, &m);
}

/* The tile `side` units across, framed in the theme's **edge** as every
 * surface is, and the code's `n` modules of `module` units centred on it: ink
 * on Beard's surface in both themes, since a phone's camera reads dark on
 * light */
static void draw_tile(SDL_Renderer *r, int x, int y, int side, int module, int n, const unsigned char *m)
{
	const ds_rgb paper = DS_THEME[DS_LIGHT].surface, ink = theme()->ink;
	int i, j, k, ox = x + (side - n * module) / 2, oy = y + (side - n * module) / 2;
	SDL_Rect t = { x, y, side, side }, in = { x + DS_FRAME, y + DS_FRAME,
	                                         side - 2 * DS_FRAME, side - 2 * DS_FRAME };

	ui_round_rect(r, &t, DS_RADIUS_ROW, ui_col(theme()->edge, 255));
	ui_round_rect(r, &in, DS_RADIUS_ROW - DS_FRAME, ui_col(paper, 255));
	if (!n) return;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, 255);
	/* A run of dark modules in a row is one rectangle */
	for (j = 0; j < n; j++)
		for (i = 0; i < n; i = k) {
			if (!m[j * n + i]) { k = i + 1; continue; }
			for (k = i; k < n && m[j * n + k]; k++) { }
			SDL_RenderFillRect(r, &(SDL_Rect){ ox + i * module, oy + j * module, (k - i) * module, module });
		}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

/* The code on its tile, its quiet zone round it. The tile is `side` units,
 * or the code's own with its quiet zone when `side` is 0, the code centred
 * in it. Returns the tile's side. */
int hotpanel_code_in_open(SDL_Renderer *r, int x, int y, int side, int module, const char *qr)
{
	const unsigned char *m;
	int n = code(qr, &m), own = (n + 2 * HOT_QUIET) * module;

	if (side < own) side = own;
	draw_tile(r, x, y, side, module, n, m);
	return side;
}

int hotpanel_code_in(SDL_Renderer *r, int x, int y, int side, int module, const char *qr)
{
	private_mark();
	return hotpanel_code_in_open(r, x, y, side, module, qr);
}

/* The code as big as the tile `side` units across lets it: whole units a
 * module, one module of light between the code and the frame */
void hotpanel_code_fill_open(SDL_Renderer *r, int x, int y, int side, const char *qr)
{
	const unsigned char *m;
	int n = code(qr, &m), module = n ? (side - 2 * DS_FRAME) / (n + 2) : 1;

	draw_tile(r, x, y, side, module > 1 ? module : 1, n, m);
}

int hotpanel_code(SDL_Renderer *r, int x, int y, int module, const char *qr)
{
	return hotpanel_code_in(r, x, y, 0, module, qr);
}

/* One of the column's entries: what it is in **meta** **text-dim**, and under
 * it the value in **text**, at menu size or, for the PIN, title. */
static void entry(SDL_Renderer *r, int x, int y, int room, const char *what,
                  const char *value, ui_font_role role, unsigned since_ms)
{
	TTF_Font *fs = ui_font(UI_F_META), *fv = ui_font(role);
	int vy = ui_line_y(role, y + ui_font_line(UI_F_META));

	ui_text(r, fs, what, x, ui_line_y(UI_F_META, y), -1, UI_TEXT_DIM);
	if (!value) value = "";
	if (ui_text_tabular_width(fv, value) <= room)
		ui_text_tabular(r, fv, value, x, vy, -1, UI_TEXT);
	else
		ui_text_marquee(r, fv, value, x, vy, room, since_ms, UI_TEXT);
}

/* A status line under the column: the name in **text-soft**, the value
 * right-aligned in **text-dim**, both **meta**, the value scrolling when it is
 * wider than the name leaves it. */
static void status(SDL_Renderer *r, int x, int w, int y, const char *label,
                   const char *value, unsigned since_ms)
{
	TTF_Font *f = ui_font(UI_F_META);
	int ly = ui_line_y(UI_F_META, y);
	int lw = ui_text(r, f, label, x, ly, -1, UI_TEXT_SOFT);
	int room = w - lw - 2 * DS_GRID * 3;

	if (!value || !*value) return;
	if (ui_text_width(f, value) <= room)
		ui_text(r, f, value, x + w, ly, 1, UI_TEXT_DIM);
	else
		ui_text_marquee(r, f, value, x + w - room, ly, room, since_ms, UI_TEXT_DIM);
}

void hotpanel_draw(SDL_Renderer *r, const hotpanel *p, unsigned now_ms)
{
	static char last_now[128];
	static unsigned now_since;
	const ds_rgb g = theme()->ground;
	int side, kx, room;

	private_mark();         /* the network's password and the PIN, with the code or without */
	/* The whole screen is this one: the ground under everything */
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, g.r, g.g, g.b, 255);
	SDL_RenderFillRect(r, NULL);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

	ui_text(r, ui_font(UI_F_TITLE), p->heading, HOT_LEFT,
	        ui_line_y(UI_F_TITLE, HOT_TITLE_Y), -1, UI_TEXT);
	ui_text(r, ui_font(UI_F_META), T(S_HOTPANEL_SCAN),
	        HOT_LEFT, ui_line_y(UI_F_META, HOT_SUB_Y), -1, UI_TEXT_DIM);

	side = hotpanel_code(r, HOT_LEFT, HOT_CODE_Y, HOT_MODULE, p->qr);
	kx = HOT_LEFT + side + HOT_GAP;
	room = ZYPEROS_SCREEN_W - HOT_LEFT - kx;
	entry(r, kx, HOT_COL_Y, room, T(S_HOTPANEL_NETWORK), p->ssid, UI_F_MENU, now_ms);
	entry(r, kx, HOT_COL_Y + HOT_STEP, room, T(S_PANEL_PASSWORD), p->pass, UI_F_MENU, now_ms);
	entry(r, kx, HOT_COL_Y + 2 * HOT_STEP, room, "PIN", p->pin, UI_F_TITLE, now_ms);

	/* The Now line's marquee starts over when its news does */
	if (strcmp(last_now, p->now ? p->now : "")) {
		snprintf(last_now, sizeof last_now, "%s", p->now ? p->now : "");
		now_since = now_ms;
	}
	status(r, kx, room, HOT_ROWS_Y, T(S_HOTPANEL_PHONES), p->phones, 0);
	status(r, kx, room, HOT_ROWS_Y + HOT_ROW_STEP, T(S_XFER_NOW), p->now, now_ms - now_since);

	/* The button hints (DESIGN.md 11.4, keyhints.h), centered at the foot */
	{
		const char *leg = p->legend ? p->legend
		                : keyhints_legend((key_hint[]){ { "B", T(S_KEYHINT_CLOSE) } }, 1);
		/* at a page's foot (src/ds/page.h), as File Transfer's page has them once
		 * someone comes in (it was 718, a line of **meta** over the inset and a
		 * grid step) */
		int cy = canvas_foot_y();

		ds_panel_legend(r, leg, DS_INSET, ZYPEROS_SCREEN_W - DS_INSET, cy);
	}
}
