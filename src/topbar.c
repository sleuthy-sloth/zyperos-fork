/* SPDX-License-Identifier: GPL-3.0-only */
/* See topbar.h. */
#include "topbar.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "design.h"
#include "home.h"
#include "look.h"
#include "theme.h"
#include "tween.h"
#include "ui.h"

static bool marks_same(const status_marks *a, const status_marks *b)
{
	return a->wifi == b->wifi && a->bt == b->bt && a->batt == b->batt &&
	       a->charging == b->charging && a->held == b->held &&
	       a->blink_off == b->blink_off && a->pct_w == b->pct_w &&
	       !a->num.a == !b->num.a && a->num.adv == b->num.adv && a->num.y == b->num.y &&
	       a->beside_apart == b->beside_apart &&
	       a->xfer == b->xfer && a->xfer_moving == b->xfer_moving &&
	       a->xfer_pct == b->xfer_pct && a->phones == b->phones &&
	       a->sync == b->sync && a->sync_pct == b->sync_pct &&
	       a->usb == b->usb && a->update == b->update &&
	       a->update_pct == b->update_pct && a->muted == b->muted &&
	       a->tether == b->tether && a->card2 == b->card2 &&
	       a->card2_step == b->card2_step;
}

/* The marks as a texture: painted by status_marks_render when what they show,
 * the theme or the renderer changes - a minute's clock does not touch it, a
 * blink does, once a second - and blitted every frame at the row's right end.
 * One for the launcher, as the volume bar's is. It is painted where
 * everything comes to rest; while the corner glides (topbar_draw), the marks
 * before the battery are blitted `dx_marks` units right of there and the
 * battery and its room `dx_cell`, cut in the middle of the gap between them,
 * so a glide paints nothing. */
static void marks_blit(SDL_Renderer *r, const status_marks *m, int theme, int right, int dx_marks, int dx_cell)
{
	/* 378 for every mark at once (a plug waiting, System Update, File
	 * Transfer, the rune, headphones, the fan, the mute switch down and the
	 * battery, seven gaps), 53 for the phone's link and 40 for the second
	 * card with their gaps, the battery's cell grown for its digits (up to
	 * 30 more, where "100" takes 4) and the bolt's room beside it, and the
	 * room of the time left and the gap between them */
	static uint32_t      px[(STATUS_PAD * 2 + 378 + 53 + 40 + 30 + STATUS_BESIDE + STATUS_PCT_GAP +
	                         STATUS_PCT_MAX) * (STATUS_PAD * 2 + STATUS_ROW)];
	static SDL_Texture  *tex;
	static SDL_Renderer *tex_for;
	static status_marks  painted;
	static int           painted_theme = -1, tw, th;
	static unsigned      painted_gen;
	status_marks others = *m;
	int w, h, x, y = TOPBAR_TOP - STATUS_PAD, cut, ow, mw = status_marks_width(m);

	if (!mw) return;
	status_marks_size(m, 1.0f, &w, &h);
	if ((size_t)w * h > sizeof px / sizeof px[0]) return;
	if (tex_for != r || w != tw || h != th) {
		if (tex) SDL_DestroyTexture(tex);
		tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
		tex_for = NULL;
		if (!tex) return;
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		tex_for = r;
		tw = w;
		th = h;
		painted_theme = -1;
	}
	/* and again when the look changed under the same theme (look_gen) */
	if (theme != painted_theme || !marks_same(m, &painted) || look_gen() != painted_gen) {
		status_marks_render(px, w, h, w, 1.0f, theme, m);
		SDL_UpdateTexture(tex, NULL, px, w * 4);
		painted = *m;
		painted_theme = theme;
		painted_gen = look_gen();
	}
	x = right - mw - STATUS_PAD;
	/* The marks before the battery: the row without it */
	others.batt = -1;
	ow = status_marks_width(&others);
	if (m->batt < 0 || !ow || dx_marks == dx_cell) {
		SDL_RenderCopy(r, tex, NULL, &(SDL_Rect){ x + dx_cell, y, w, h });
		return;
	}
	cut = STATUS_PAD + ow + STATUS_GAP / 2;
	SDL_RenderCopy(r, tex, &(SDL_Rect){ 0, 0, cut, h }, &(SDL_Rect){ x + dx_marks, y, cut, h });
	SDL_RenderCopy(r, tex, &(SDL_Rect){ cut, 0, w - cut, h }, &(SDL_Rect){ x + cut + dx_cell, y, w - cut, h });
}

/* The bolt or the plug beside the battery with its charge in it, drawn apart
 * from the marks so it can come and go on its own (status_beside_render):
 * its room's left at `x`, at `alpha` */
static void beside_blit(SDL_Renderer *r, int x, bool held, int theme, Uint8 alpha)
{
	static uint32_t      px[(STATUS_BESIDE + STATUS_PAD * 2) * (STATUS_ROW + STATUS_PAD * 2)];
	static SDL_Texture  *tex;
	static SDL_Renderer *tex_for;
	static int           painted = -1;     /* theme * 2 + held */
	static unsigned      painted_gen;
	int w, h, want = theme * 2 + (held ? 1 : 0);

	status_beside_size(1.0f, &w, &h);
	if ((size_t)w * h > sizeof px / sizeof px[0]) return;
	if (tex_for != r) {
		if (tex) SDL_DestroyTexture(tex);
		tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
		tex_for = NULL;
		if (!tex) return;
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		tex_for = r;
		painted = -1;
	}
	if (want != painted || look_gen() != painted_gen) {
		status_beside_render(px, w, h, w, 1.0f, theme, held);
		SDL_UpdateTexture(tex, NULL, px, w * 4);
		painted = want;
		painted_gen = look_gen();
	}
	SDL_SetTextureAlphaMod(tex, alpha);
	SDL_RenderCopy(r, tex, NULL, &(SDL_Rect){ x - STATUS_PAD, TOPBAR_TOP - STATUS_PAD, w, h });
}

void topbar_song_mark(SDL_Renderer *r, int x, int theme, bool paused)
{
	static uint32_t      px[(STATUS_NOTE + STATUS_PAD * 2) * (STATUS_ROW + STATUS_PAD * 2)];
	static SDL_Texture  *tex;
	static SDL_Renderer *tex_for;
	static int           painted = -1;     /* theme * 2 + paused */
	static unsigned      painted_gen;
	int w, h, want = theme * 2 + (paused ? 1 : 0);

	status_note_size(1.0f, &w, &h);
	if ((size_t)w * h > sizeof px / sizeof px[0]) return;
	if (tex_for != r) {
		if (tex) SDL_DestroyTexture(tex);
		tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
		tex_for = NULL;
		if (!tex) return;
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		tex_for = r;
		painted = -1;
	}
	if (want != painted || look_gen() != painted_gen) {
		status_note_render(px, w, h, w, 1.0f, theme, paused);
		SDL_UpdateTexture(tex, NULL, px, w * 4);
		painted = want;
		painted_gen = look_gen();
	}
	SDL_RenderCopy(r, tex, NULL, &(SDL_Rect){ x - STATUS_PAD, TOPBAR_TOP - STATUS_PAD, w, h });
}

/* The charge's digits for the cell (status_digits): "82", in Lexend
 * SemiBold at **cell**, the largest the cell's height allows (16 units
 * tall), the ink of a 0 on the row's middle. Rendered once a value and kept,
 * as the marks' texture is; false, and no number, when the face will not
 * open or draw. */
static bool cell_digits(int pct, status_digits *d)
{
	static uint8_t       a[64 * 48];
	static status_digits kept;
	static TTF_Font     *kept_face;
	static int           kept_pct = -1;
	TTF_Font *f = ui_face_at(DS_TYPE_CELL, true);
	SDL_Surface *g, *c = NULL;
	int minx, maxx, miny, maxy, adv, w, h, x, y;
	char s[8];
	bool ok = false;

	if (!f) return false;
	if (pct > 100) pct = 100;
	if (pct < 0) pct = 0;
	if (pct == kept_pct && f == kept_face) {
		*d = kept;
		return true;
	}
	kept_pct = -1;
	snprintf(s, sizeof s, "%d", pct);
	if (TTF_GlyphMetrics(f, '0', &minx, &maxx, &miny, &maxy, &adv) != 0 ||
	    TTF_SizeUTF8(f, s, &w, &h) != 0)
		return false;
	g = TTF_RenderUTF8_Blended(f, s, (SDL_Color){ 255, 255, 255, 255 });
	if (g) c = SDL_ConvertSurfaceFormat(g, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(g);
	if (c && (size_t)c->w * c->h <= sizeof a && SDL_LockSurface(c) == 0) {
		for (y = 0; y < c->h; y++)
			for (x = 0; x < c->w; x++)
				a[y * c->w + x] = (uint8_t)(((const uint32_t *)((const uint8_t *)c->pixels +
				                                                 (size_t)y * c->pitch))[x] >> 24);
		SDL_UnlockSurface(c);
		/* The baseline is the face's ascent down the surface, and a 0's
		 * ink stands from miny to maxy over it: that ink's middle on the
		 * row's, to the unit */
		kept = (status_digits){ a, c->w, c->h, w,
		                        (int)floorf(STATUS_ROW / 2.0f - (float)TTF_FontAscent(f) +
		                                    (float)(maxy + miny) / 2.0f + 0.5f) };
		kept_face = f;
		kept_pct = pct;
		*d = kept;
		ok = true;
	}
	SDL_FreeSurface(c);
	return ok;
}

/* The corner's glide (DESIGN.md 11.12, 2026-12-11): three widths, each in
 * **move** on the **out** curve from wherever it is (src/tween.h), so what
 * stands left of the battery moves to its new place rather than jumping
 * there when one changes - the bolt's room beside the battery (it comes and
 * goes with the cable), the battery's own (it grows for 100), and the time
 * left's room and its gap. One corner for the launcher, as the marks'
 * texture is: a screen that draws it next goes on from where the last one
 * left it. */
static struct {
	bool  primed;
	tween beside, batt, room;
	bool  held;    /* the plug rather than the bolt, the last one shown */
} glide;

void topbar_draw(SDL_Renderer *r, topbar *t, topbar_drawn *out)
{
	const ds_theme *th = theme_at(t->theme);
	TTF_Font *fb = page_font(PAGE_TOPBAR);
	int bw_to = 0, cw_to = 0, room_to = 0, dx_cell, dx_marks, mw;
	const int end = t->right ? t->right : TOPBAR_RIGHT;
	float bw, cw, room;
	bool moving;

	memset(out, 0, sizeof *out);
	/* MENU > Battery Icon > Percentage or Both: the charge in the cell */
	t->marks.num = (status_digits){ 0 };
	if (t->num && t->marks.batt >= 0) cell_digits(t->marks.batt, &t->marks.num);
	/* Time Left or Both: room left of the battery for "2h 15m", "On hold" or
	 * "Charged", digits in cells, so 2h 15m to 2h 10m moves only itself */
	t->marks.pct_w = 0;
	if (t->batt && t->batt[0]) {
		out->batt_natural = ui_text_tabular_width(fb, t->batt);
		t->marks.pct_w = out->batt_natural > STATUS_PCT_MAX ? STATUS_PCT_MAX : out->batt_natural;
	}
	/* The bolt beside the battery goes on its own, so it can fade */
	t->marks.beside_apart = true;
	out->batt_w = t->marks.batt >= 0 ? status_batt_width(&t->marks) : 0;
	/* Where each width is going, and where it is now */
	if (t->marks.batt >= 0) {
		bw_to = t->marks.num.a && t->marks.charging ? STATUS_BESIDE : 0;
		cw_to = out->batt_w - bw_to;
		room_to = t->marks.pct_w > 0 ? t->marks.pct_w + STATUS_PCT_GAP : 0;
	}
	if (bw_to) glide.held = t->marks.held;
	if (t->still || !glide.primed) {
		tween_snap(&glide.beside, (float)bw_to);
		tween_snap(&glide.batt, (float)cw_to);
		tween_snap(&glide.room, (float)room_to);
		glide.primed = true;
	} else {
		tween_to(&glide.beside, (float)bw_to, DS_MS_MOVE, t->start);
		tween_to(&glide.batt, (float)cw_to, DS_MS_MOVE, t->start);
		tween_to(&glide.room, (float)room_to, DS_MS_MOVE, t->start);
	}
	bw = tween_at(&glide.beside, t->now);
	cw = tween_at(&glide.batt, t->now);
	room = tween_at(&glide.room, t->now);
	moving = tween_moving(&glide.beside, t->now) || tween_moving(&glide.batt, t->now) ||
	         tween_moving(&glide.room, t->now);
	out->glide_wait = moving ? 0 : UINT32_MAX;
	/* The battery's left edge (the bolt's room and the battery's width
	 * there), and the marks before it (the time's room too), from where
	 * they rest, in whole units */
	dx_cell = (int)lroundf((float)(bw_to + cw_to) - (bw + cw));
	dx_marks = (int)lroundf((float)(bw_to + cw_to + room_to) - (bw + cw + room));
	marks_blit(r, &t->marks, t->theme, end, dx_marks, dx_cell);
	/* The bolt fades in and out with its room */
	if (bw > 0.5f) beside_blit(r, end - (int)lroundf(bw), glide.held, t->theme,
	                           (Uint8)lroundf(255.0f * (bw < STATUS_BESIDE ? bw / STATUS_BESIDE : 1.0f)));
	if (t->marks.pct_w > 0) {
		/* The caller's colour, or warning when the battery is low */
		SDL_Color c = status_batt_level(t->marks.batt, t->marks.charging)
		            ? ui_col(th->warning, 255) : t->soft;
		int right = end - out->batt_w - STATUS_PCT_GAP + dx_cell;
		int open = (int)lroundf(room) - STATUS_PCT_GAP;

		if (moving && open < t->marks.pct_w) {
			/* Its room opening: the words only as far as it has, so
			 * they never reach under the marks still on their way */
			SDL_Rect was, clip = { right - (open > 0 ? open : 0), TOPBAR_TOP - 8,
			                       (open > 0 ? open : 0) + STATUS_PCT_GAP / 2, STATUS_ROW + 16 };
			bool clipped = SDL_RenderIsClipEnabled(r);

			SDL_RenderGetClipRect(r, &was);
			if (clipped) SDL_IntersectRect(&clip, &was, &clip);
			if (clip.w > STATUS_PCT_GAP / 2) {
				SDL_RenderSetClipRect(r, &clip);
				ui_text_tabular(r, fb, t->batt, right, ui_cap_y(fb, TOPBAR_MID), 1, c);
			}
			SDL_RenderSetClipRect(r, clipped ? &was : NULL);
		} else {
			ui_text_tabular(r, fb, t->batt, right, ui_cap_y(fb, TOPBAR_MID), 1, c);
		}
	}
	/* Where it stands now: the marks' left edge glides with them */
	mw = status_marks_width(&t->marks) - dx_marks;
	out->marks_w = mw;
	/* and what stands at its end with them, for topbar_half */
	out->marks = (SDL_Rect){ end - mw, TOPBAR_TOP, mw + TOPBAR_RIGHT - end, STATUS_ROW };
	if (t->clock && t->clock[0]) {
		int w = topbar_clock(r, t->clock, t->theme, 1.0f);

		out->clock = (SDL_Rect){ TOPBAR_CLOCK_X, TOPBAR_TOP, w, STATUS_ROW };
	}
}

int topbar_clock(SDL_Renderer *r, const char *clock, int theme, float k)
{
	TTF_Font *fc = page_font(PAGE_TOPBAR_CLOCK);

	if (!fc || !clock || !clock[0]) return 0;
	/* Digits in cells, so 9:59 to 10:00 moves nothing but the hour */
	return ui_text_tabular(r, fc, clock, TOPBAR_CLOCK_X, ui_cap_y(fc, TOPBAR_MID), -1,
	                       ui_fade(ui_col(theme_at(theme)->text, 255), k));
}

int topbar_half(const topbar_drawn *d)
{
	const int mid = canvas_w / 2;
	int half = mid, gap = DS_GRID * 3;

	if (d->clock.w && mid - (d->clock.x + d->clock.w + gap) < half)
		half = mid - (d->clock.x + d->clock.w + gap);
	if (d->marks.w && d->marks.x - gap - mid < half)
		half = d->marks.x - gap - mid;
	return half < 0 ? 0 : half;
}
