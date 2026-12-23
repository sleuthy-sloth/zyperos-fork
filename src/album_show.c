/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's slideshow. See src/album_show.h. */
#include "album_show.h"

#include "album_immich.h"
#include "album_screen.h"
#include "albumshow.h"
#include "aout_route.h"
#include "db.h"
#include "device/desk.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "home.h"
#include "levels.h"
#include "panel.h"
#include "randgame.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* How long the page's own holds Auto Off, as a video that plays does: a
 * slideshow is looked at with nothing pressed, and one that nobody looks at
 * any more must not run the battery flat */
#define AWAKE_MS (30u * 60u * 1000u)
/* The server's photos one can go through: more than half an hour of them,
 * which is when Auto Off ends it */
#define SHOW_MOST 600
/* The words' slab, as the screensaver's (src/saver_screen.c) */
#define SLAB_IN 48

/* One picture of it: its texture, and its words */
typedef struct {
	album_tex x;
	int i;                /* its place in the list, -1 none */
	unsigned gen;         /* texload_gen when it was asked for */
	char name[192], facts[224];
} slide;

typedef struct {
	album_state *st;      /* for its words and its renderer */
	const alb_item **it;
	const int *place;     /* where each is in the page's list; NULL for the screensaver's */
	int n;
	ashow s;
	slide on, next;
	bool came;            /* a picture came since the last frame */
} show;

/* The one that runs, for a picture that comes back */
static show *g_show;

static void slide_drop(slide *d)
{
	if (d->x.t) SDL_DestroyTexture(d->x.t);
	memset(d, 0, sizeof *d);
	d->i = -1;
}

static int panel_side(void)
{
	return (int)lroundf((float)(ZYPEROS_SCREEN_W > ZYPEROS_SCREEN_H ? ZYPEROS_SCREEN_W : ZYPEROS_SCREEN_H) * ds_focus_k());
}

/* Picture `i` of the list in `d`, asked for once */
static void slide_want(show *w, slide *d, int i)
{
	char path[1536];

	if (d->i != i) {
		slide_drop(d);
		d->i = i;
		album_words(w->st, w->it[i], d->name, sizeof d->name, d->facts, sizeof d->facts);
	}
	if (d->x.asked && d->gen != texload_gen()) d->x.asked = false;
	if (d->x.t || d->x.asked || d->x.failed) return;
	if (w->st->list_imm) {
		/* On its way from the server: asked again the next pass */
		if (!album_imm_show(w->st, w->place[i], path, sizeof path, &d->x.failed)) return;
	} else {
		album_path(w->it[i], path, sizeof path);
	}
	if (!texload_running()) {
		d->x.t = album_load_now(w->st->a->r, path, panel_side(), &d->x.w, &d->x.h);
		d->x.failed = !d->x.t;
	} else {
		d->gen = texload_gen();
		d->x.asked = texload_want_fit(ALBUM_SHOW_SYS, i, path, panel_side());
	}
	d->x.side = panel_side();
}

void album_show_got(texload_got *g)
{
	slide *d = !g_show ? NULL : g_show->on.i == g->idx && !g_show->on.x.t ? &g_show->on : g_show->next.i == g->idx ? &g_show->next : NULL;

	if (d && !d->x.t) {
		d->x.asked = false;
		if (g->surf && (d->x.t = SDL_CreateTextureFromSurface(g_show->st->a->r, g->surf))) {
			d->x.w = g->surf->w;
			d->x.h = g->surf->h;
			SDL_SetTextureBlendMode(d->x.t, SDL_BLENDMODE_BLEND);
		}
		d->x.failed = !d->x.t;
		g_show->came = true;
	}
	if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
}

/* The pictures follow the times: what is on, and what is read for after it */
static void follow(show *w)
{
	if (w->on.i != w->s.at && w->next.i == w->s.at) {
		slide_drop(&w->on);
		w->on = w->next;
		memset(&w->next, 0, sizeof w->next);
		w->next.i = -1;
	}
	slide_want(w, &w->on, w->s.at);
	if (w->s.next != w->s.at) slide_want(w, &w->next, w->s.next);
}

/* The first one that cannot be read has nothing to fade from */
static void step(show *w, unsigned now)
{
	follow(w);
	if (w->on.x.failed && w->s.next != w->s.at) {
		int at = w->s.next, passed = w->s.passed + 1;

		if (passed >= w->n) return;
		ashow_begin(&w->s, w->n, at, now);
		w->s.passed = passed;
		follow(w);
		return;
	}
	if (ashow_step(&w->s, now, w->next.x.t != NULL && w->on.x.t != NULL, w->next.x.failed)) follow(w);
}

static void draw_slide(show *w, const slide *d, float part)
{
	SDL_Renderer *r = w->st->a->r;
	const alb_item *it;
	float k = ds_focus_k();
	int pw = (int)lroundf((float)ZYPEROS_SCREEN_W * k), ph = (int)lroundf((float)ZYPEROS_SCREEN_H * k), ow, oh;
	bool shot;
	SDL_FRect q;

	if (!d->x.t || part <= 0) return;
	it = w->it[d->i];
	shot = it->kind == ALB_SHOT;
	alb_fit(d->x.w, d->x.h, pw, ph, shot, &ow, &oh);
	q.w = (float)ow / k;
	q.h = (float)oh / k;
	q.x = ((float)ZYPEROS_SCREEN_W - q.w) / 2;
	q.y = ((float)ZYPEROS_SCREEN_H - q.h) / 2;
	SDL_SetTextureScaleMode(d->x.t, shot && ow >= d->x.w ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
	SDL_SetTextureAlphaMod(d->x.t, (Uint8)lroundf(255 * part));
	SDL_RenderCopyF(r, d->x.t, NULL, &q);
	SDL_SetTextureAlphaMod(d->x.t, 255);
}

static void draw_words(show *w, const slide *d, float part)
{
	SDL_Renderer *r = w->st->a->r;
	TTF_Font *fl = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_META);
	int line_l = ui_font_line(UI_F_LABEL), line_m = ui_font_line(UI_F_META), h = DS_ALBUM_SLAB_PAD_Y * 2 + line_l + DS_ALBUM_SLAB_GAP + line_m;
	int most = ZYPEROS_SCREEN_W - 2 * SLAB_IN - 2 * DS_ALBUM_SLAB_PAD_X, wn, wf, y = ZYPEROS_SCREEN_H - SLAB_IN - h;
	char name[192], facts[224];
	SDL_Rect q;

	if (part <= 0) return;
	ui_fit_text(fl, d->name, name, sizeof name, most);
	ui_fit_text(fm, d->facts, facts, sizeof facts, most);
	wn = ui_text_width(fl, name);
	wf = ui_text_width(fm, facts);
	q = (SDL_Rect){ SLAB_IN, y, (wn > wf ? wn : wf) + 2 * DS_ALBUM_SLAB_PAD_X, h };
	ui_round_rect(r, &q, DS_RADIUS_PANEL < h / 2 ? DS_RADIUS_PANEL : h / 2, ui_col(theme()->surface, (Uint8)lroundf(255 * 0.85f * part)));
	ui_text(r, fl, name, q.x + DS_ALBUM_SLAB_PAD_X, ui_line_y(UI_F_LABEL, y + DS_ALBUM_SLAB_PAD_Y), -1, ui_fade(UI_TEXT, part));
	ui_text(r, fm, facts, q.x + DS_ALBUM_SLAB_PAD_X, ui_line_y(UI_F_META, y + DS_ALBUM_SLAB_PAD_Y + line_l + DS_ALBUM_SLAB_GAP), -1, ui_fade(UI_TEXT_DIM, part));
}

static void draw(show *w, unsigned now)
{
	SDL_Renderer *r = w->st->a->r;
	const ds_rgb ink = DS_THEME[DS_DARK].ink;
	float part = ashow_part(&w->s, now);

	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, 255);
	SDL_RenderFillRect(r, NULL);
	draw_slide(w, &w->on, 1 - part);
	draw_slide(w, &w->next, part);
	/* One's words go, then the other's come: never two over each other */
	if (part < .5f) draw_words(w, &w->on, 1 - 2 * part);
	else draw_words(w, &w->next, 2 * part - 1);
	w->came = false;
}

static void begin(show *w, album_state *st, const alb_item **it, const int *place, int n, int at)
{
	memset(w, 0, sizeof *w);
	w->st = st;
	w->place = place;
	w->it = it;
	w->n = n;
	w->on.i = w->next.i = -1;
	ashow_begin(&w->s, n, at, anim_now());
	g_show = w;
}

static void end(show *w)
{
	slide_drop(&w->on);
	slide_drop(&w->next);
	if (g_show == w) g_show = NULL;
}

/* Whether a picture has its turn: a video plays in the viewer */
static bool shown(const alb_item *it)
{
	return it->kind == ALB_SHOT || it->kind == ALB_PIC;
}

/* The list in sight as the show has it, and the place each is of. How many.
 * The page's own list stays as it is while the show runs, since nothing of
 * the page's turns then; the server's photos, whose items are made as they
 * are asked for, are copied into `own`, SHOW_MOST of them from `at` on. */
static int gather(const album_state *st, const alb_item **it, int *place, alb_item *own, int at)
{
	int n = 0, from = 0, to = st->nlist;

	if (st->list_imm && to > SHOW_MOST) {
		from = at > to - SHOW_MOST ? to - SHOW_MOST : at;
		to = from + SHOW_MOST;
	}
	for (int i = from; i < to; i++) {
		if (!shown(album_at(st, i)) || (st->list_imm && album_imm_ms(st, i))) continue;
		if (st->list_imm) own[n] = *album_at(st, i);
		it[n] = st->list_imm ? &own[n] : album_at(st, i);
		place[n++] = i;
	}
	return n;
}

static alb_item *own_make(const album_state *st)
{
	return st->list_imm ? malloc((size_t)(st->nlist < SHOW_MOST ? st->nlist + 1 : SHOW_MOST) * sizeof(alb_item)) : NULL;
}

static void got(void *ctx, texload_got *g)
{
	(void)ctx;
	if (album_put(g)) return;
	if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
}

static void base(app *a, void *ctx)
{
	(void)a;
	draw(ctx, anim_now());
}

int album_show(album_state *st, int at)
{
	app *a = st->a;
	const alb_item **it = malloc((size_t)(st->nlist > 0 ? st->nlist : 1) * sizeof *it);
	int *place = malloc((size_t)(st->nlist > 0 ? st->nlist : 1) * sizeof *place);
	alb_item *own = own_make(st);
	int n = it && place && (own || !st->list_imm) ? gather(st, it, place, own, at) : 0, from = 0, out = at;
	unsigned started = plat_now_ms(), last = 0;
	void (*was_page)(app *, void *) = g_base_page;
	void *was_ctx = g_base_ctx;
	show w;

	if (!n) {
		uisound_play(DS_SOUND_DENY);
		free(own);
		free(it);
		free(place);
		return at;
	}
	while (from < n - 1 && place[from] < at) from++;
	fprintf(stderr, "album: slideshow, %d pictures\n", n);
	begin(&w, st, it, place, n, from);
	g_base_page = base;
	g_base_ctx = &w;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	while (!want_quit && a->running) {
		unsigned now;
		bool press = false;

		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (plat_now_ms() - started < AWAKE_MS) a->idle.started = false;
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		levels_keys(&a->in, BOOST_HIDE);
		for (int b = 0; b < IN_COUNT; b++)
			if (a->in.pressed[b] && b != IN_VOLUP && b != IN_VOLDN && b != IN_BRIGHTUP && b != IN_BRIGHTDN) press = true;
		if (press) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		texload_deliver(theme_index(), got, NULL);
		tick_tint(a);
		tick_theme(a);
		now = anim_now();
		step(&w, now);
#ifdef ZYPEROS_DESK
		desk_note_focus("Album Slideshow", w.s.at, w.it[w.s.at]->path);
#endif
		/* A still picture is one drawn frame: drawn again as it changes, and
		 * once a second for the bar of a level */
		if (w.s.fading || w.came || !last || now - last >= 1000 || plat_osd_until() != UINT32_MAX) {
			draw(&w, now);
			last = now ? now : 1;
			panel_leave_draw(a, 0);
			plat_draw_osd(a->r);
			plat_present();
			if (w.s.fading) ui_frame_rest(16);
		} else {
			plat_input_wait(16);
		}
	}
	out = place[w.s.fading ? w.s.next : w.s.at];
	end(&w);
	g_base_page = was_page;
	g_base_ctx = was_ctx;
	free(own);
	free(it);
	free(place);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return out;
}

/* ---- the screensaver's ---------------------------------------------------- */

static struct {
	album_reader *rd;
	album_state *st;      /* the pictures it owns, and the app for their words */
	const alb_item **it;
	show w;
	bool on;
} g_sv;

void album_saver_end(void)
{
	if (g_sv.rd) album_read_drop(g_sv.rd);
	if (g_sv.on) end(&g_sv.w);
	if (g_sv.st) {
		free(g_sv.st->it);
		free(g_sv.st->del);
		free(g_sv.st);
	}
	free(g_sv.it);
	memset(&g_sv, 0, sizeof g_sv);
}

album_saver_is album_saver_begin(app *a)
{
	int n = 0, favs = 0;
	album_state *st;

	if (!g_sv.rd && !(g_sv.rd = album_read_start(a))) return ALBUM_SAVER_NONE;
	if (!album_read_done(g_sv.rd, 0)) return ALBUM_SAVER_WAIT;
	if (!(st = g_sv.st = calloc(1, sizeof *st))) { album_saver_end(); return ALBUM_SAVER_NONE; }
	st->a = a;
	album_read_take(g_sv.rd, &st->it, &st->n, &st->del, &st->ndel);
	g_sv.rd = NULL;
	alb_fav_load(db_lib(), P_CARD, st->it, st->n);
	for (int i = 0; i < st->n; i++) favs += st->it[i].fav && shown(&st->it[i]);
	g_sv.it = st->n > 0 ? malloc((size_t)st->n * sizeof *g_sv.it) : NULL;
	for (int i = 0; g_sv.it && i < st->n; i++)
		if (shown(&st->it[i]) && (!favs || st->it[i].fav)) g_sv.it[n++] = &st->it[i];
	if (!n) { album_saver_end(); return ALBUM_SAVER_NONE; }
	/* Another order each time: a screensaver that starts on the same
	 * picture every minute is that picture */
	for (int i = n - 1; i > 0; i--) {
		int j = (int)(rg_random() % (unsigned)(i + 1));
		const alb_item *x = g_sv.it[i];

		g_sv.it[i] = g_sv.it[j];
		g_sv.it[j] = x;
	}
	begin(&g_sv.w, st, g_sv.it, NULL, n, 0);
	g_sv.on = true;
	fprintf(stderr, "saver: starts, Album, %d %s\n", n, favs ? "favorites" : "pictures");
	return ALBUM_SAVER_READY;
}

bool album_saver_step(app *a, unsigned now)
{
	(void)a;
	if (!g_sv.on) return false;
	texload_deliver(theme_index(), got, NULL);
	step(&g_sv.w, now);
	return g_sv.w.s.fading || g_sv.w.came;
}

void album_saver_draw(app *a, unsigned now)
{
	if (g_sv.on) draw(&g_sv.w, now);
	plat_draw_osd(a->r);
	plat_present();
}

/* ---- a shot --------------------------------------------------------------- */

void album_show_shot(album_state *st, bool fade)
{
	static show w;
	static const alb_item **it;
	static int *place;
	static alb_item *own;

	if (!it) {
		it = calloc((size_t)st->nlist + 1, sizeof *it);
		place = calloc((size_t)st->nlist + 1, sizeof *place);
		own = own_make(st);
		if (!it || !place || (st->list_imm && !own)) return;
		begin(&w, st, it, place, gather(st, it, place, own, 0), 0);
		follow(&w);
	}
	if (fade) {
		w.s.fading = true;
		w.s.fade_at = anim_now() - DS_MS_SHOW_FADE / 2;
	}
	ui_fit_frame();
	draw(&w, anim_now());
}
