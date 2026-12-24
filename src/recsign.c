/* SPDX-License-Identifier: GPL-3.0-only */
/* See recsign.h. */
#include "recsign.h"

#include "app.h"
#include "platform.h"
#include "recpill.h"
#include "record.h"
#include "theme.h"
#include "topbar.h"

#include <SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define LOOK_MS 250

static struct {
	bool         on, up;             /* one runs; its pill is on the panel */
	bool         can;                /* and has been, so it can be here */
	int          left;               /* recsign_left's as last told, and its words */
	bool         open;
	Uint32       began;
	long         ms;                 /* what its clock was taken from */
	SDL_Surface *words;              /* what is said now: how to stop it, or that it is smaller */
	Uint32       again;              /* when the second began, ms into it, 0 for not */
	bool         asked;
	recpill_look look;
	ds_theme     colors;
	uint32_t    *px;
	size_t       room;
} G;

static bool     g_shot;          /* recsign_shot's */
static unsigned g_shot_ms;

void recsign_shot(unsigned ms)
{
	g_shot = true;
	g_shot_ms = ms;
	G.on = G.can = true;
}

void recsign_place(float scale, int w, int h, int sw, int *x, int *y)
{
	*x = (int)lroundf((float)sw - (float)(canvas_w - TOPBAR_RIGHT) * scale) - w;
	*y = (int)lroundf((float)TOPBAR_MID * scale - (float)h / 2);
}

static void look_at(Uint32 ms, recpill_look *l)
{
	memset(l, 0, sizeof *l);
	recpill_at(ms, l);
	recpill_again(ms, G.again, l);
}

static void words_gone(void)
{
	if (G.words) SDL_FreeSurface(G.words);
	G.words = NULL;
}

/* Painted and put up; false where it did not go up, and is tried again */
static bool put(const recpill_look *l, int sw, float scale)
{
	int w, h, x, y;
	size_t n;

	recpill_size(scale, l, G.words ? G.words->w : 0, &w, &h);
	n = (size_t)w * (size_t)h;
	if (n > G.room) {
		uint32_t *more = realloc(G.px, n * sizeof *more);

		if (!more) return false;
		G.px = more;
		G.room = n;
	}
	recsign_place(scale, w, h, sw, &x, &y);
	recpill_render(G.px, w, h, w, scale, l, G.words ? G.words->pixels : NULL, G.words ? G.words->w : 0,
	               G.words ? G.words->h : 0, theme());
	return plat_sign_show(G.px, w, h, x, y);
}

int recsign_left(bool *words)
{
	recpill_look l;
	int w, h, x, y;

	*words = false;
	if (!G.on || !G.can) return 0;
	look_at(g_shot ? g_shot_ms : plat_now_ms() - G.began, &l);
	*words = l.open > 0;
	recpill_size(1, &l, 0, &w, &h);
	recsign_place(1, w, h, canvas_w, &x, &y);
	return x;
}

/* The bar is drawn again as the pill comes, goes or takes a digit more */
static void bar_moved(void)
{
	bool words;
	const int left = recsign_left(&words);

	if (left == G.left && words == G.open) return;
	G.left = left;
	G.open = words;
	redraw_now();
}

static void tick(const sysrec *r)
{
	const Uint32 now = plat_now_ms();
	recpill_look l;
	float scale;
	int sw;

	if (r->state != SYSREC_ON) {
		if (G.up) plat_sign_show(NULL, 0, 0, 0, 0);
		words_gone();
		G.on = G.up = G.asked = false;
		G.again = 0;
		return;
	}
	/* Its clock is the recording's, taken again at each new look */
	if (!G.on || r->ms != G.ms) {
		G.ms = r->ms;
		G.began = now - (Uint32)r->ms;
	}
	G.on = true;
	if (!plat_sign_room(&sw, &scale)) {
		G.up = false;
		return;
	}
	if (sysrec_fewer(r, (long)(now - G.began))) {
		G.again = now - G.began;
		words_gone();
		G.words = record_words_half(plat_renderer());
	}
	look_at(now - G.began, &l);
	l.hidden = r->hidden;
	/* Made once for a recording, and only while they are said */
	if (l.open > 0 && !G.asked) {
		G.asked = true;
		G.words = record_words(plat_renderer());
	} else if (l.open <= 0) {
		words_gone();
	}
	if (G.up && !memcmp(&l, &G.look, sizeof l) && !memcmp(theme(), &G.colors, sizeof G.colors)) return;
	G.look = l;
	G.colors = *theme();
	G.up = put(&l, sw, scale);
	if (G.up) G.can = true;
}

void recsign_tick(const sysrec *r)
{
	tick(r);
	bar_moved();
}

void recsign_poll(void)
{
	static sysrec now;
	static Uint32 due;
	const Uint32 t = plat_now_ms();

	if (!due || (Sint32)(t - due) >= 0) {
		due = t + LOOK_MS ? t + LOOK_MS : 1;
		sysrec_watch();
		sysrec_look(&now);
	}
	recsign_tick(&now);
}
