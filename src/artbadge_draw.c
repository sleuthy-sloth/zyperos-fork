/* SPDX-License-Identifier: GPL-3.0-only */
/* The art badge on screen: each (badge, theme, size) painted once by
 * ab_render into a texture and blitted from then on. See src/artbadge_draw.h.
 *
 * A row in motion draws a card at every size between a side card's and the
 * focused one's, and the badge goes with it a whole unit at a time
 * (ab_diameter): 29 to 40 on a games shelf, a dozen sizes, each painted the
 * first time it comes round, about 2300 pixels, and kept. AB_CACHE holds a
 * shelf's badges at all of them, in both themes, with room; past it the one
 * used longest ago makes way. Kept for the renderer they were made on, as the
 * top bar's marks are (src/topbar.c). */
#include "artbadge_draw.h"

#include "theme.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define AB_CACHE 48
#define AB_MAX_SIDE (AB_D * 2 + AB_PAD * 2)

static struct {
	SDL_Texture *tex;
	SDL_Renderer *r;
	int kind, theme, d;
	/* ...in these colors: MENU > Display > Theme changes the accent the
	 * badges are drawn in, and a badge kept from before would not follow */
	uint32_t glyph, disc;
	unsigned used;
} cache[AB_CACHE];

static uint32_t rgb_of(ds_rgb c) { return (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b; }
static unsigned clock_;

static SDL_Texture *badge_tex(SDL_Renderer *r, ab_kind kind, int theme, int d)
{
	static uint32_t px[AB_MAX_SIDE * AB_MAX_SIDE];
	int i, slot = -1, side = ab_buf_side(d);
	uint32_t glyph = rgb_of(ab_glyph_color(kind, theme)), disc = rgb_of(ab_disc_color(theme));

	if (side > AB_MAX_SIDE) return NULL;
	for (i = 0; i < AB_CACHE; i++) {
		if (cache[i].tex && cache[i].r == r && cache[i].kind == (int)kind &&
		    cache[i].theme == theme && cache[i].d == d &&
		    cache[i].glyph == glyph && cache[i].disc == disc) {
			cache[i].used = ++clock_;
			return cache[i].tex;
		}
		/* An empty slot first, else the one used longest ago */
		if (slot < 0 || (cache[slot].tex &&
		    (!cache[i].tex || cache[i].used < cache[slot].used)))
			slot = i;
	}
	if (cache[slot].tex) SDL_DestroyTexture(cache[slot].tex);
	cache[slot].tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
	                                    SDL_TEXTUREACCESS_STATIC, side, side);
	if (!cache[slot].tex) return NULL;
	ab_render(px, side, side, d, theme, kind);
	SDL_UpdateTexture(cache[slot].tex, NULL, px, side * 4);
	SDL_SetTextureBlendMode(cache[slot].tex, SDL_BLENDMODE_BLEND);
	cache[slot].r = r;
	cache[slot].kind = (int)kind;
	cache[slot].theme = theme;
	cache[slot].d = d;
	cache[slot].glyph = glyph;
	cache[slot].disc = disc;
	cache[slot].used = ++clock_;
	return cache[slot].tex;
}

void ab_draw(SDL_Renderer *r, ab_kind kind, float cx, float cy, float k, Uint8 alpha)
{
	int d = ab_diameter(k), side, theme = theme_index();
	SDL_Texture *t;

	if (!d || !alpha || kind < 0 || kind >= AB_KINDS) return;
	if (!(t = badge_tex(r, kind, theme, d))) return;
	side = ab_buf_side(d);
	SDL_SetTextureAlphaMod(t, alpha);
	/* On whole units, so the badge is the pixels it was painted as and not
	 * a resampling of them */
	SDL_RenderCopy(r, t, NULL, &(SDL_Rect){ (int)lroundf(cx - side / 2.0f),
	                                        (int)lroundf(cy - side / 2.0f), side, side });
}

void ab_draw_at(SDL_Renderer *r, ab_kind kind, float x, float y, float k, Uint8 alpha)
{
	float cx, cy;

	ab_center(x, y, k, &cx, &cy);
	ab_draw(r, kind, cx, cy, k, alpha);
}

/* ---- All Games' system pill (DESIGN.md 11.88) -------------------------------
 *
 * The art badge's ground as a stadium with the system's short name on it,
 * Lexend SemiBold at **chrome** (24) in **text**: one texture a (name,
 * theme) at a focused card's size, painted once and kept, and drawn smaller
 * with the card, as the card is. A shelf shows a dozen systems: AB_PILLS
 * holds them in both themes with room; past it the one used longest ago
 * makes way. */
#define AB_PILLS 40
#define AB_PILL_TEXT DS_TYPE_CHROME
/* The widest pill a buffer is kept for: a short name is a few letters */
#define AB_PILL_MOST 320

static struct {
	SDL_Texture *tex;
	SDL_Renderer *r;
	char label[32];
	int theme, w, h;
	uint32_t text, disc;
	unsigned used;
} pills[AB_PILLS];

static SDL_Texture *pill_tex(SDL_Renderer *r, const char *label, int theme, int *w, int *h)
{
	static uint32_t px[(AB_PILL_MOST + AB_PAD * 2) * (AB_D + AB_PAD * 2)];
	TTF_Font *f = ui_face_at(AB_PILL_TEXT, true);
	ds_rgb tc = theme_at(theme)->text;
	uint32_t text = rgb_of(tc), disc = rgb_of(ab_disc_color(theme));
	SDL_Surface *words, *ground;
	int i, slot = -1, pw, bw, bh = AB_D + AB_PAD * 2;

	for (i = 0; i < AB_PILLS; i++) {
		if (pills[i].tex && pills[i].r == r && pills[i].theme == theme && pills[i].text == text &&
		    pills[i].disc == disc && !strcmp(pills[i].label, label)) {
			pills[i].used = ++clock_;
			*w = pills[i].w;
			*h = pills[i].h;
			return pills[i].tex;
		}
		if (slot < 0 || (pills[slot].tex && (!pills[i].tex || pills[i].used < pills[slot].used))) slot = i;
	}
	if (!f || !(words = TTF_RenderUTF8_Blended(f, label, (SDL_Color){ tc.r, tc.g, tc.b, 255 }))) return NULL;
	pw = words->w + AB_PILL_PAD * 2;
	if (pw < AB_D) pw = AB_D;
	if (pw > AB_PILL_MOST) { SDL_FreeSurface(words); return NULL; }
	bw = pw + AB_PAD * 2;
	ab_render_pill(px, pw, bw, theme);
	ground = SDL_CreateRGBSurfaceWithFormatFrom(px, bw, bh, 32, bw * 4, SDL_PIXELFORMAT_ARGB8888);
	if (!ground) { SDL_FreeSurface(words); return NULL; }
	/* The words on the stadium's middle line, by their capitals */
	SDL_SetSurfaceBlendMode(words, SDL_BLENDMODE_BLEND);
	SDL_BlitSurface(words, NULL, ground,
	                &(SDL_Rect){ (bw - words->w) / 2, ui_cap_y(f, bh / 2), words->w, words->h });
	if (pills[slot].tex) SDL_DestroyTexture(pills[slot].tex);
	pills[slot].tex = SDL_CreateTextureFromSurface(r, ground);
	SDL_FreeSurface(ground);
	SDL_FreeSurface(words);
	if (!pills[slot].tex) return NULL;
	SDL_SetTextureBlendMode(pills[slot].tex, SDL_BLENDMODE_BLEND);
	pills[slot].r = r;
	snprintf(pills[slot].label, sizeof pills[slot].label, "%s", label);
	pills[slot].theme = theme;
	pills[slot].w = *w = bw;
	pills[slot].h = *h = bh;
	pills[slot].text = text;
	pills[slot].disc = disc;
	pills[slot].used = ++clock_;
	return pills[slot].tex;
}

void ab_pill_draw(SDL_Renderer *r, const char *label, float x, float y, float k, Uint8 alpha)
{
	SDL_Texture *t;
	int w, h;

	if (!label || !*label || !alpha || !ab_diameter(k)) return;
	if (!(t = pill_tex(r, label, theme_index(), &w, &h))) return;
	SDL_SetTextureAlphaMod(t, alpha);
	SDL_RenderCopyF(r, t, NULL, &(SDL_FRect){ x - AB_PAD * k, y - AB_PAD * k, w * k, h * k });
}

void ab_pill_draw_at(SDL_Renderer *r, const char *label, float x, float y, float k, Uint8 alpha)
{
	ab_pill_draw(r, label, x + AB_INSET * k, y + AB_INSET * k, k, alpha);
}
