/* SPDX-License-Identifier: GPL-3.0-only */
/* See search_page.h. */
#include "search_page.h"

#include "aout_route.h"
#include "artbadge_draw.h"
#include "card2_shelf.h"
#include "collect.h"
#include "covertile.h"
#include "ds/flex.h"
#include "ds/focus.h"
#include "ds/mark.h"
#include "esmedia.h"
#include "favorites.h"
#include "games.h"
#include "gameinfo_screen.h"
#include "gridrule.h"
#include "home.h"
#include "keyhints_draw.h"
#include "keyrepeat.h"
#include "levels.h"
#include "look.h"
#include "menumotion.h"
#include "panel.h"
#include "searchlist.h"
#include "shelf_draw.h"
#include "stats.h"
#include "shelfbuild.h"
#include "texload.h"
#include "uisound.h"
#include "zyperdraw.h"

#ifdef ZYPEROS_DESK
#include "device/desk.h"   /* desk_note_focus: tools/desk's `state` */
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A tile's corners: the fill's own less what is between them, so the curves
 * nest (DESIGN.md 5); the cover's in it half that, as the Grid's */
#define SP_CORNER (DS_RADIUS_CELL - (SL_ROW - SL_ART) / 2)
/* Tiles kept on each side of the window, in windows of rows; past them they
 * go, and come again as the window does */
#define SP_KEEP 3
/* The rows a page holds while its games may be moving under it */
#define SP_HELD 32
/* Games whose details are kept read, a game's place by its hit's number: many
 * screens of them, so those round the cursor are always here */
#define SP_FACTS 64
#define SP_HEART 11       /* a favorite's heart, as the List's */

enum { TILE_WANTED, TILE_HERE, TILE_NONE };

/* A row as it is drawn, its words its own: while the game's details are open
 * the page is drawn from rows read before (held), and a rename or a delete
 * there moves the shelves and their games. */
typedef struct {
	char title[LIB_NAME];
	char label[64];          /* its system's short name */
	char tag[16];
	unsigned accent;
	bool fav, grey;
} sp_row;

/* A hit's details, as the open row says them */
typedef struct {
	int  hit;                /* -1 for none */
	bool resume;
	char line[2][512];
} sp_facts;

struct search_page {
	app *a;
	bool places;
	int  level;                 /* the base it is (panel_base) */
	char query[64];
	const sr_item *hit;
	int  n, cursor;

	SDL_Texture  **tile;        /* a hit's cover, and what is known of it */
	unsigned char *state;
	unsigned look;              /* the look and the tone they were made in */
	int  tone;

	/* The window and the focus, in rows, gliding (DESIGN.md 11.3) */
	float top_from, top_to, foc_from, foc_to;
	unsigned moved, every;

	/* The details read, and since when the focused game's are shown */
	sp_facts facts[SP_FACTS];
	bool     shown;
	unsigned shown_at;

	/* Its details are open: the rows as they were */
	bool   held;
	int    held_from, held_n;
	sp_row held_row[SP_HELD];
	/* The game the cursor was on when they opened, to find again */
	char   on_tag[32], on_file[LIB_PATH];
};

static search_page *g_page;     /* the one up, for the art workers' pictures */

static const sl_boxes *boxes(void)
{
	static sl_boxes b;
	static bool done;

	if (!done) {
		const shelf_frame sf = games_frame();

		b = sl_boxes_for(sf.sys, sf.keys.y, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
		done = true;
	}
	return &b;
}

static const game_entry *entry_of(const search_page *p, int i)
{
	return sys_game(&p->a->view[p->places ? shelf_all_at(p->a) : p->hit[i].shelf], p->hit[i].game);
}

static const system_cfg *system_of(const search_page *p, int i)
{
	return &p->a->sys.systems[p->hit[i].shelf];
}

static void row_read(const search_page *p, int i, sp_row *r)
{
	const system_cfg *s = system_of(p, i);
	const game_entry *g = entry_of(p, i);

	snprintf(r->title, sizeof r->title, "%s", g->title);
	snprintf(r->tag, sizeof r->tag, "%s", s->tag);
	snprintf(r->label, sizeof r->label, "%s", home_label(s->tag, s->name));
	r->accent = s->accent;
	r->fav = fav_is(s->tag, g->file);
	r->grey = card2_shelf_grey(g);
}

/* ---- motion -------------------------------------------------------------- */

static float glide(const search_page *p, float from, float to, unsigned now)
{
	const float k = (float)repeat_paced(now - p->moved, p->every) / DS_MS_MOVE;

	return k >= 1 ? to : from + (to - from) * ds_out(k);
}

static void place(search_page *p, int cursor)
{
	p->cursor = cursor;
	p->top_from = p->top_to = (float)sl_window(cursor, p->n, boxes()->rows, -1);
	p->foc_from = p->foc_to = (float)cursor;
	p->moved = anim_now() - DS_MS_MOVE;
	p->every = 0;
	p->shown = false;
}

/* The cursor moves: both glide from where they are now. A jump of more than
 * a row shows where it lands and a short glide into it, as the List's do. */
static void follow(search_page *p, int cursor, unsigned now)
{
	float top = glide(p, p->top_from, p->top_to, now), foc = glide(p, p->foc_from, p->foc_to, now);
	const int was = (int)lroundf(p->top_to), to = sl_window(cursor, p->n, boxes()->rows, was);

	if (cursor == p->cursor) return;
	if (abs(cursor - p->cursor) > 1) {
		const float in = cursor > p->cursor ? .2f : -.2f;

		top = (float)to - (to != was ? in : 0);
		foc = (float)cursor - in;
	}
	p->top_from = top;
	p->top_to = (float)to;
	p->foc_from = foc;
	p->foc_to = (float)cursor;
	p->cursor = cursor;
	p->moved = now;
	p->every = in_held_every(&p->a->in);
	p->shown = false;
	/* What was asked for the rows just passed goes: the rows in sight ask
	 * again this frame */
	if (to != was) texload_forget();
}

/* ---- covers --------------------------------------------------------------- */

static void tile_drop(search_page *p, int i)
{
	if (p->tile[i]) SDL_DestroyTexture(p->tile[i]);
	p->tile[i] = NULL;
	p->state[i] = TILE_WANTED;
}

static void tiles_drop(search_page *p)
{
	for (int i = 0; i < p->n; i++) tile_drop(p, i);
}

/* Hit `i`'s picture into its tile, `s` freed; NULL for a game with none */
static void tile_take(search_page *p, int i, SDL_Surface *s)
{
	const float k = ds_focus_k();
	SDL_Surface *t = NULL;

	if (s) {
		cover_tile_look l = {
			.side = (int)ceilf(SL_ART * k), .corner = look_square() ? 0 : SP_CORNER * k,
			.inner = look_square() ? 0 : SP_CORNER * k / 2,
			.ground = theme()->ground, .tone = theme_index() == DS_DARK ? 90 : 50,
			.card = theme()->surface,
		};

		if (card2_shelf_grey(entry_of(p, i))) card2_grey_surface(s);
		t = cover_tile(s, &l);
		SDL_FreeSurface(s);
	}
	tile_drop(p, i);
	if (t) {
		p->tile[i] = SDL_CreateTextureFromSurface(p->a->r, t);
		SDL_FreeSurface(t);
	}
	if (p->tile[i]) {
		SDL_SetTextureBlendMode(p->tile[i], SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(p->tile[i], SDL_ScaleModeLinear);
	}
	p->state[i] = p->tile[i] ? TILE_HERE : TILE_NONE;
	redraw_now();
}

void search_page_put(int i, SDL_Surface *s)
{
	search_page *p = g_page;

	if (!p || p->held || i < 0 || i >= p->n || p->state[i] != TILE_WANTED) {
		if (s) SDL_FreeSurface(s);
		return;
	}
	tile_take(p, i, s);
}

/* The covers of the rows in sight and one past each end, asked for every
 * frame until they are in (asking again costs nothing); the workers take the
 * newest ask first, so the focus's is last. Those far from the window go. */
static void tiles_ask(search_page *p)
{
	const int rows = boxes()->rows, top = (int)lroundf(p->top_to), keep = SP_KEEP * rows;

	/* Made in a look that is no longer on (a theme, Square) */
	if (p->look != look_gen() || p->tone != theme_index()) {
		p->look = look_gen();
		p->tone = theme_index();
		tiles_drop(p);
	}
	for (int i = 0; i < p->n; i++)
		if (p->tile[i] && (i < top - keep || i > top + rows + keep)) tile_drop(p, i);
	for (int d = rows + 1; d >= 0; d--)
		for (int side = -1; side <= (d ? 1 : -1); side += 2) {
			const int i = p->cursor + side * d;
			SDL_Surface *now;

			if (i < 0 || i >= p->n || i < top - 1 || i > top + rows || p->state[i] != TILE_WANTED) continue;
			if (!game_cover_ask(p->a, SEARCH_LOADER_SYS, i, p->hit[i].shelf, entry_of(p, i), &now))
				tile_take(p, i, now);
		}
}

/* ---- the details ----------------------------------------------------------- */

/* One more fact on a line, a dot between */
static void fact_add(char *line, size_t n, const char *fact)
{
	const size_t at = strlen(line);

	if (fact && *fact) snprintf(line + at, n - at, "%s%s", at ? " \xc2\xb7 " : "", fact);
}

/* About the game: its system, its year and its genres. Then about it and its
 * player: how long it was played, its achievements, its collections. A copy
 * among others of its name on one system has its brackets in its name
 * already (lib_titles_apart). */
static void facts_read(search_page *p, int i)
{
	sp_facts *to = &p->facts[i % SP_FACTS];
	const system_cfg *s = system_of(p, i);
	const game_entry *g = entry_of(p, i);
	const char *folder = game_folder(s, g), *roms = game_roms_root(s, g);
	static game_page_state f;
	static game_meta m;
	char part[256], in[256] = "";

	to->line[0][0] = to->line[1][0] = '\0';
	fact_add(to->line[0], sizeof to->line[0], s->name);
	/* EmulationStation's list only where it is read already: the first
	 * read of a folder's would stop a frame */
	if (db_game_get(db_lib(), folder, g->file, &m) ||
	    (es_ready(roms, folder) && es_details(roms, folder, g->file, g->name, &m, NULL))) {
		size_t k = 0;

		snprintf(part, sizeof part, "%.4s", m.year);
		fact_add(to->line[0], sizeof to->line[0], part);
		/* a space after each comma, as the details page has them */
		for (const char *c = m.genres; *c && k + 2 < sizeof part; c++) {
			part[k++] = *c;
			if (*c == ',' && c[1] != ' ') part[k++] = ' ';
		}
		part[k] = '\0';
		fact_add(to->line[0], sizeof to->line[0], part);
	}
	game_facts_mine(p->a, p->hit[i].shelf, g, &f);
	to->resume = f.resume;
	if (f.played[0]) {
		snprintf(part, sizeof part, T(S_GAMES_PLAYED), f.played);
		fact_add(to->line[1], sizeof to->line[1], part);
	}
	if (f.achievements) {
		snprintf(part, sizeof part, T(S_GAMES_ACHIEVEMENTS), f.earned, f.total);
		fact_add(to->line[1], sizeof to->line[1], part);
	}
	for (int c = 0; c < coll_count(); c++)
		if (coll_has(c, folder, g->file)) {
			const size_t at = strlen(in);

			snprintf(in + at, sizeof in - at, "%s%s", at ? ", " : "", coll_name(c));
		}
	if (in[0]) {
		snprintf(part, sizeof part, T(S_SEARCH_IN), in);
		fact_add(to->line[1], sizeof to->line[1], part);
	}
	if (!to->line[1][0]) snprintf(to->line[1], sizeof to->line[1], "%s", T(S_SEARCH_NOT_PLAYED));
	to->hit = i;
}

/* Hit `i`'s details where they are read, or NULL */
static const sp_facts *facts_of(const search_page *p, int i)
{
	const sp_facts *f = &p->facts[i % SP_FACTS];

	return f->hit == i ? f : NULL;
}

/* One game's details a frame, the cursor's first, then its neighbors' out to
 * the window's reach and one past: read before the cursor comes to them, they
 * open with their row */
static void facts_ahead(search_page *p)
{
	const int reach = boxes()->rows + 1;

	for (int d = 0; d <= reach; d++)
		for (int side = 1; side >= (d ? -1 : 1); side -= 2) {
			const int i = p->cursor + side * d;

			if (i < 0 || i >= p->n || facts_of(p, i)) continue;
			facts_read(p, i);
			return;
		}
}

/* ---- drawing ---------------------------------------------------------------- */

/* A line in its room, sliding where it is wider and `slides`, else cut */
static void line_draw(SDL_Renderer *r, TTF_Font *f, const char *s, int x, int mid, int room, bool slides,
                      unsigned phase, SDL_Color c)
{
	if (slides && ui_text_width(f, s) > room) {
		ui_text_marquee(r, f, s, x, ui_cap_y(f, mid), room, phase, c);
		redraw_at(plat_now_ms() + ui_pingpong_wait(ui_text_width(f, s) - room, phase));
	} else {
		char fit[LB_LINE];

		ui_fit_text(f, s, fit, sizeof fit, room);
		ui_text(r, f, fit, x, ui_cap_y(f, mid), -1, c);
	}
}

/* The room a tag keeps from its tile's edges */
#define SP_TAG_PAD 4

/* A tag as a tile has it, on one line or two: the three whose first word
 * alone fills a tile by a shorter form (its row says the whole name), and
 * another too wide for a line before the digits it ends in, before the second
 * of its two words, or in its middle */
static void tag_lines(TTF_Font *f, const char *tag, char line[2][16])
{
	static const char *const word[] = { "CD", "GEO", "MINI" };
	static const struct { const char *tag, *tile; } brief[] = {
		{ "SEGACD", "SCD" }, { "SCUMMVM", "SVM" }, { "OPENBOR", "BOR" },
	};
	size_t n, at;

	for (size_t i = 0; i < sizeof brief / sizeof *brief; i++)
		if (!strcmp(tag, brief[i].tag)) tag = brief[i].tile;
	n = strlen(tag);
	line[1][0] = '\0';
	if (n < 2 || ui_text_width(f, tag) <= SL_ART - 2 * SP_TAG_PAD) {
		snprintf(line[0], 16, "%s", tag);
		return;
	}
	at = n;
	while (at > 0 && tag[at - 1] >= '0' && tag[at - 1] <= '9') at--;
	if (at == n || at == 0) at = (n + 1) / 2;
	for (size_t i = 0; i < sizeof word / sizeof *word; i++) {
		const size_t w = strlen(word[i]);

		if (n > w + 1 && !strcmp(tag + n - w, word[i])) at = n - w;
	}
	snprintf(line[0], 16, "%.*s", (int)at, tag);
	snprintf(line[1], 16, "%s", tag + at);
}

/* A game with no art: a tile in its system's color with its short tag, in
 * whichever of the theme's ink and ground reads on it */
static void tag_tile(SDL_Renderer *r, SDL_Rect t, const sp_row *row)
{
	const unsigned c = ui_sys_mark(row->accent);
	const ds_rgb fill = { (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c };
	const ds_theme *th = theme();
	const SDL_Color ink = ui_col(look_ratio(th->ground, fill) >= look_ratio(th->text, fill) ? th->ground
	                                                                                       : th->text, 255);
	TTF_Font *f = page_font(PAGE_CHROME);
	const int x = t.x + t.w / 2, y = t.y + t.h / 2, half = (ui_cap_height(f) + DS_RELATED) / 2;
	char line[2][16];

	ui_round_rect(r, &t, SP_CORNER, ui_col(fill, 255));
	tag_lines(f, row->tag, line);
	if (!line[1][0]) {
		ui_text(r, f, line[0], x, ui_cap_y(f, y), 0, ink);
		return;
	}
	ui_text(r, f, line[0], x, ui_cap_y(f, y - half), 0, ink);
	ui_text(r, f, line[1], x, ui_cap_y(f, y + half), 0, ink);
}

static void row_draw(search_page *p, int i, const sp_row *row, float y, bool focus, bool on_fill, float details,
                     unsigned phase)
{
	SDL_Renderer *r = p->a->r;
	const sl_boxes *b = boxes();
	TTF_Font *name = ui_font(UI_F_META), *small = page_font(PAGE_META);
	const int x = b->list.x, top = b->list.y + (int)lroundf(y);
	const int mid = top + b->name.y + b->name.h / 2;
	const SDL_Color on = ui_col(theme()->on_accent, 255);
	SDL_Color ink = focus ? on_fill ? on : UI_TEXT : UI_TEXT_SOFT, dim = focus && on_fill ? on : UI_TEXT_DIM;
	SDL_Rect art = { x + b->art.x, top + b->art.y, b->art.w, b->art.h };
	const int left = x + b->name.x;
	int end = x + b->list.w;

	if (row->grey && !(focus && on_fill)) ink = UI_TEXT_DIM;
	if (p->state[i] == TILE_HERE)
		SDL_RenderCopy(r, p->tile[i], NULL, &art);
	else if (p->state[i] == TILE_NONE)
		tag_tile(r, art, row);
	else
		ui_round_rect(r, &art, SP_CORNER, ui_col(theme()->raised, 255));

	/* Its system's short name at the row's end, a favorite's heart before it */
	ui_text(r, small, row->label, end, ui_cap_y(small, mid), 1, dim);
	end -= ui_text_width(small, row->label) + DS_SECTION;
	if (row->fav) {
		draw_heart(r, (float)(end + DS_SECTION - DS_LIST_ROW_GAP - SP_HEART), (float)mid, SP_HEART,
		           focus && on_fill ? on : ui_col(theme()->favorite, 255));
		end -= DS_LIST_ROW_GAP + 2 * SP_HEART;
	}
	line_draw(r, name, row->title, left, mid, end - left, focus, phase, ink);
	for (int k = 0; k < 2 && details > 0; k++)
		line_draw(r, small, facts_of(p, i)->line[k], x + b->fact[k].x, top + b->fact[k].y + b->fact[k].h / 2,
		          b->fact[k].w, true, phase, ui_fade(on_fill ? on : UI_TEXT_SOFT, details));
}

/* The focus's plate, by Highlight, as the List's (src/gamelist.c); None has
 * none, and its name does not stand in as the List's does: the row that is
 * open is the focused one, and its name keeps its facts' edge */
static void plate_draw(SDL_Renderer *r, SDL_Rect pl, int focus)
{
	if (focus == LOOK_FOCUS_NONE) return;
	if (focus == LOOK_FOCUS_BORDER) {
		ds_focus_ring_in(r, (SDL_FRect){ (float)pl.x, (float)pl.y, (float)pl.w, (float)pl.h }, DS_RADIUS_CELL, 255);
		return;
	}
	if (focus == LOOK_FOCUS_LIFT) ui_lift_focus(r, &pl, false, 1);
	ui_round_rect(r, &pl, DS_RADIUS_CELL, ui_col(focus == LOOK_FOCUS_LIFT ? theme()->surface : theme()->accent, 255));
}

/* The heading's line, where every shelf has its own: what was searched, and
 * where the cursor is, or how many there are when they are all in sight */
static void head_draw(search_page *p, unsigned phase)
{
	const SDL_Rect s = games_frame().sys;
	TTF_Font *meta = ui_font(UI_F_META), *chrome = page_font(PAGE_CHROME);
	const int mid = s.y + s.h / 2;
	char head[160], count[64];

	snprintf(head, sizeof head, T(S_SEARCH_HEADING), p->query);
	if (p->n > boxes()->rows) snprintf(count, sizeof count, "%d / %d", p->cursor + 1, p->n);
	else snprintf(count, sizeof count, TN(S_SEARCH_FOUND, p->n), p->n);
	ui_text_tabular(p->a->r, chrome, count, s.x + s.w, ui_cap_y(chrome, mid), 1, UI_TEXT_DIM);
	line_draw(p->a->r, meta, head, s.x, mid, s.w - ui_text_tabular_width(chrome, count) - DS_HINTS_GAP, true,
	          phase, UI_TEXT_SOFT);
}

static void list_draw(search_page *p, unsigned now)
{
	SDL_Renderer *r = p->a->r;
	const sl_boxes *b = boxes();
	const float top = glide(p, p->top_from, p->top_to, now), foc = glide(p, p->foc_from, p->foc_to, now);
	const int focus = ds_focus_marks_of(DS_FOCUS_COVER).focus, first = (int)floorf(top);
	const unsigned phase = mq_phase(MQ_FIXED, p->cursor, (int)p->moved);
	const float cx = b->list.x + b->list.w / 2.0f;
	const int out = (DS_FOOT_GAP - DS_MORE_H) / 2;
	const SDL_Rect clip = { b->plate_x, b->list.y, b->plate_w, b->list.h };
	float details = 0;

	/* The details come in as the row opens; held down, once let go */
	if (p->shown)
		details = shot_search || now - p->shown_at >= DS_MS_QUICK
		          ? 1 : ds_out((float)(now - p->shown_at) / DS_MS_QUICK);
	if (focus == LOOK_FOCUS_LIFT) SDL_RenderSetClipRect(r, NULL);
	else SDL_RenderSetClipRect(r, &clip);
	plate_draw(r, (SDL_Rect){ b->plate_x, b->list.y + (int)lroundf((foc - top) * SL_ROW), b->plate_w,
	                          SL_ROW + SL_OPEN }, focus);
	SDL_RenderSetClipRect(r, &clip);
	for (int i = first; i <= first + b->rows && i < p->n; i++) {
		static sp_row row;
		const bool on = i == p->cursor;

		if (i < 0) continue;
		if (p->held) {
			const int h = i - p->held_from;

			if (h < 0 || h >= p->held_n) continue;
			row = p->held_row[h];
		} else {
			row_read(p, i, &row);
		}
		/* A row still opening shows no more than its own height, so its
		 * details never lie on the row under it */
		if (on && details > 0 && sl_row_open(i, foc) < 1) {
			const SDL_Rect open = { b->plate_x, b->list.y + (int)lroundf(sl_row_y(i, top, foc)), b->plate_w,
			                        SL_ROW + (int)lroundf(SL_OPEN * sl_row_open(i, foc)) };
			SDL_Rect in;

			if (!SDL_IntersectRect(&open, &clip, &in)) continue;
			SDL_RenderSetClipRect(r, &in);
		}
		row_draw(p, i, &row, sl_row_y(i, top, foc), on, focus == LOOK_FOCUS_BAR, on ? details : 0, phase);
		SDL_RenderSetClipRect(r, &clip);
	}
	SDL_RenderSetClipRect(r, NULL);
	/* More above, more below: every list's small triangles */
	if (top > .01f) ds_more(r, cx, (float)(b->list.y - out - DS_MORE_H), true, UI_TEXT_DIM);
	if (top + b->rows < p->n - .01f) ds_more(r, cx, (float)(b->list.y + b->list.h + out), false, UI_TEXT_DIM);
}

/* Nothing found: Zyper, what was not found, and what to try, in the middle
 * of the list's place */
static void none_draw(search_page *p)
{
	SDL_Renderer *r = p->a->r;
	const SDL_Rect l = boxes()->list;
	TTF_Font *menu = ui_font(UI_F_MENU), *small = ui_font(UI_F_META);
	char said[192], hint[2][LB_LINE], line[2][LB_LINE];
	ds_flex F;
	int root, zyper = -1, words, tip, n, m;

	snprintf(said, sizeof said, T(S_SEARCH_NONE), p->query);
	n = ui_balance_lines(menu, said, l.w, 2, line);
	m = ui_balance_lines(small, T(S_SEARCH_NONE_TIP), l.w, 2, hint);
	ui_fit_drawn(said);
	ui_fit_drawn(T(S_SEARCH_NONE_TIP));
	root = ds_flex_begin(&F, l.w, l.h, &(ds_box){ .dir = DS_COL, .gap = DS_SECTION, .justify = DS_J_CENTER });
	if (!look_zyper_off()) zyper = ds_flex_add(&F, root, &(ds_box){ .h = DS_PAGE_ZYPER_H });
	words = ds_flex_add(&F, root, &(ds_box){ .h = n * DS_LINE_MENU });
	tip = ds_flex_add(&F, root, &(ds_box){ .h = m * DS_LINE_META });
	ds_flex_solve(&F);
	if (zyper >= 0) {
		const SDL_Rect z = ds_flex_rect(&F, zyper);

		draw_zyper(r, l.x + l.w / 2.0f, l.y + z.y + z.h / 2.0f, DS_PAGE_ZYPER_H, ZYPER_TILT_DEG, 0.0f, 0.0f, 255);
	}
	for (int i = 0; i < n; i++)
		ui_text(r, menu, line[i], l.x + l.w / 2,
		        ui_cap_y(menu, l.y + ds_flex_rect(&F, words).y + i * DS_LINE_MENU + DS_LINE_MENU / 2), 0, UI_TEXT);
	for (int i = 0; i < m; i++)
		ui_text(r, small, hint[i], l.x + l.w / 2,
		        ui_cap_y(small, l.y + ds_flex_rect(&F, tip).y + i * DS_LINE_META + DS_LINE_META / 2), 0, UI_TEXT_SOFT);
}

static void page_draw(search_page *p)
{
	app *a = p->a;
	const SDL_Rect keys = games_frame().keys;
	const unsigned now = anim_now();
	key_hint foot[3];
	int nf = 0;

	if (p->n && !p->held) {
		/* held faster than the first pace too: the covers land as they
		 * come, and what the window has passed is let go of (follow) */
		tiles_ask(p);
		facts_ahead(p);
		if (!p->shown && facts_of(p, p->cursor) && !in_held_every(&a->in)) {
			p->shown = true;
			p->shown_at = now;
		}
	}
	draw_background(a);
	draw_topbar(a->r, theme_index(), UI_TEXT_SOFT, frames_wanted());
	head_draw(p, mq_phase(MQ_HEAD, (int)strlen(p->query), p->n));
	if (p->n) list_draw(p, now);
	else none_draw(p);

	foot[nf++] = (key_hint){ "B", T(S_SEARCH_KEYBOARD) };
	if (p->n && !p->places && facts_of(p, p->cursor) && facts_of(p, p->cursor)->resume) foot[nf++] = (key_hint){ "Y", T(S_GAMES_FRESH) };
	if (p->n) foot[nf++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	keyhints_draw(a->r, foot, nf, keys.x, keys.x + keys.w, keys.y + keys.h / 2, KEYHINTS_SPREAD, true, 255);
}

static void page_base(app *a, void *ctx)
{
	(void)a;
	page_draw(ctx);
}

/* ---- its loop ----------------------------------------------------------------- */

search_page *search_page_open(app *a, bool places)
{
	search_page *p = calloc(1, sizeof *p);

	if (!p) return NULL;
	p->a = a;
	p->places = places;
	p->look = look_gen();
	p->tone = theme_index();
	g_page = p;
	if (shot_search) return p;
	p->level = panel_base();
	g_base_page = page_base;
	g_base_ctx = p;
	return p;
}

bool search_page_show(search_page *p, const char *query, const sr_item *hit, int n, bool keep)
{
	SDL_Texture **tile = calloc((size_t)(n > 0 ? n : 1), sizeof *tile);
	unsigned char *state = calloc((size_t)(n > 0 ? n : 1), 1);
	const int was = p->cursor, top = (int)p->top_to;
	int at = 0;

	if (!tile || !state) {
		free(tile);
		free(state);
		return false;
	}
	/* What is on its way is for the hits there were */
	texload_bump();
	if (p->tile) tiles_drop(p);
	free(p->tile);
	free(p->state);
	p->tile = tile;
	p->state = state;
	p->hit = hit;
	p->n = n;
	p->held = false;
	/* A game's details may have changed since: none kept, and every
	 * session's time added up once for all of them */
	for (int i = 0; i < SP_FACTS; i++) p->facts[i].hit = -1;
	stats_summarize(STATS_ALL, false, (long)time(NULL));
	snprintf(p->query, sizeof p->query, "%s", query);
	if (keep && n > 0) {
		for (at = 0; at < n; at++)
			if (!strcmp(system_of(p, at)->tag, p->on_tag) && !strcmp(entry_of(p, at)->file, p->on_file)) break;
		if (at == n) at = was < n ? was : n - 1;
	}
	place(p, at);
	/* the window where it was, not found again in the middle */
	if (keep && n > 0) p->top_from = p->top_to = (float)sl_window(at, n, boxes()->rows, top);
	return true;
}

/* X: the game's details over the page. The page holds its rows meanwhile, and
 * the caller searches again after: a rename or a delete moved the games. */
static void details_open(search_page *p)
{
	const int first = (int)p->top_to - 1;
	const system_cfg *s = system_of(p, p->cursor);
	const game_entry *g = entry_of(p, p->cursor);

	if (!facts_of(p, p->cursor)) facts_read(p, p->cursor);
	p->shown = true;
	p->held_from = first > 0 ? first : 0;
	for (p->held_n = 0; p->held_n < SP_HELD && p->held_from + p->held_n < p->n &&
	                    p->held_n < boxes()->rows + 2; p->held_n++)
		row_read(p, p->held_from + p->held_n, &p->held_row[p->held_n]);
	p->held = true;
	snprintf(p->on_tag, sizeof p->on_tag, "%s", s->tag);
	snprintf(p->on_file, sizeof p->on_file, "%s", g->file);
	game_info_of(p->a, p->hit[p->cursor].shelf, g, p->on_file, sizeof p->on_file);
	plat_input_flush();
	memset(&p->a->in, 0, sizeof p->a->in);
}

/* Up and Down a row, L1 and R1 a screenful, as every list (DESIGN.md 11.3) */
static void step(search_page *p)
{
	app *a = p->a;
	in_button b = in_repeat(&a->in, IN_UP) ? IN_UP : in_repeat(&a->in, IN_DOWN) ? IN_DOWN : IN_NONE;
	int to;

	if (b != IN_NONE) {
		follow(p, list_step_heard(a, b, p->n, p->cursor), anim_now());
		return;
	}
	b = in_repeat_even(&a->in, IN_L1) ? IN_L1 : in_repeat_even(&a->in, IN_R1) ? IN_R1 : IN_NONE;
	if (b == IN_NONE) return;
	to = gg_page(p->cursor, p->n, boxes()->rows, b == IN_L1 ? -1 : 1, a->in.pressed[b]);
	step_sound(a, b, p->cursor, to);
	follow(p, to, anim_now());
}

spg_end search_page_run(search_page *p, int *at)
{
	app *a = p->a;

	while (!want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		if (a->in.pressed[IN_SELECT]) mp4_open(a, NULL, NULL);
		levels_keys(&a->in, BOOST_HIDE);

		if (a->in.pressed[IN_MENU]) { menu_leaving(a); break; }
		if (a->in.pressed[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			return SPG_KEYBOARD;
		}
		if (!p->n) {
			if (a->in.pressed[IN_ACCEPT] || a->in.pressed[IN_X] || a->in.pressed[IN_Y])
				uisound_play(DS_SOUND_DENY);
		} else if (a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			*at = p->cursor;
			return SPG_PICK;
		} else if (a->in.pressed[IN_Y]) {
			/* From its beginning, where it has a resume point, as on a
			 * shelf (src/shelf_keys.c); not where A only lands on it */
			if (!p->places && !facts_of(p, p->cursor)) facts_read(p, p->cursor);
			if (!p->places && facts_of(p, p->cursor)->resume) {
				uisound_play(DS_SOUND_ACCEPT);
				*at = p->cursor;
				return SPG_FRESH;
			}
			uisound_play(DS_SOUND_DENY);
		} else if (a->in.pressed[IN_X]) {
			uisound_play(DS_SOUND_ACCEPT);
			details_open(p);
			if (g_menu_closing) break;
			return SPG_CHANGED;
		} else {
			step(p);
		}
		if (g_menu_closing) break;

		tick_tint(a);
		tick_theme(a);
		texload_drain(a);
		page_draw(p);
		/* A panel closed onto the page leaving it, with its scrim */
		panel_leave_draw(a, 0);
#ifdef ZYPEROS_DESK
		desk_note_focus("search", p->n ? p->cursor : -1, p->n ? entry_of(p, p->cursor)->title : "");
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	return SPG_LEAVE;
}

void search_page_close(search_page *p, bool all)
{
	texload_bump();
	g_page = NULL;
	if (!shot_search) {
		/* With everything under it closing, the menu's panel is not on
		 * screen to leave */
		if (all) g_snap->ok = false;
		mm_close(p->level, anim_now(), 0, all);
		g_base_page = NULL;
		g_base_ctx = NULL;
	}
	if (p->tile) tiles_drop(p);
	free(p->tile);
	free(p->state);
	free(p);
}

/* ---- a shot of it --------------------------------------------------------------- */

const char *shot_search;
int shot_search_at;

void search_page_shot(search_page *p)
{
	place(p, shot_search_at < p->n ? shot_search_at : p->n - 1);
	page_draw(p);
}
