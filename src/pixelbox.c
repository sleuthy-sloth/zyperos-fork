/* SPDX-License-Identifier: GPL-3.0-only */
/* A box of pixel art. See src/pixelbox.h. */
#include "pixelbox.h"

#include "clockart.h"
#include "clockscene.h"
#include "ds/focus.h"
#include "platform.h"
#include "ui.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

float pixelbox_cell(void)
{
	const float k = ds_focus_k();
	const int px = (int)lroundf((float)ZYPEROS_SCREEN_H * k / CLOCKSCENE_ROWS);

	return (float)(px < 1 ? 1 : px) / k;
}

int pixelbox_cells(float units)
{
	return (int)ceilf(units / pixelbox_cell() - .01f);
}

static uint32_t argb(ds_rgb c, uint32_t a)
{
	return a << 24 | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
}

static ds_rgb toward(ds_rgb a, ds_rgb b, float k)
{
	return (ds_rgb){ (Uint8)lroundf((float)a.r + (float)(b.r - a.r) * k), (Uint8)lroundf((float)a.g + (float)(b.g - a.g) * k),
	                 (Uint8)lroundf((float)a.b + (float)(b.b - a.b) * k) };
}

/* Whether a cell is in a `w` by `h` shape whose corners go in by two steps */
static bool within(int x, int y, int w, int h)
{
	const int ex = x < w - 1 - x ? x : w - 1 - x, ey = y < h - 1 - y ? y : h - 1 - y;

	return ex >= 0 && ey >= 0 && ex + ey >= 2;
}

static void paint(uint32_t *px, const pixelbox *b)
{
	static const Uint8 WEAVE[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	const ds_rgb line = DS_THEME[DS_DARK].ink, fill = theme()->surface;
	const ds_rgb white = { 255, 255, 255 }, black = { 0, 0, 0 };
	const ds_rgb tint = { (Uint8)(b->tint >> 16), (Uint8)(b->tint >> 8), (Uint8)b->tint };
	const bool dark = theme_index() == DS_DARK;
	const ds_rgb top = toward(fill, white, dark ? .2f : .7f), foot = toward(fill, black, dark ? .4f : .2f);
	const int W = b->w + 1, H = b->h + 1;

	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			uint32_t *c = &px[y * W + x];

			if (!within(x, y, b->w, b->h)) *c = within(x - 1, y - 1, b->w, b->h) ? argb(black, 110) : 0;
			else if (!within(x - 1, y - 1, b->w - 2, b->h - 2)) *c = argb(line, 255);
			else if (y == 1) *c = argb(top, 255);
			else if (y >= b->h - 2) *c = argb(foot, 255);
			else if (x <= b->tile) *c = argb((float)WEAVE[y & 3][x & 3] / 16 < .1f + .9f * (float)y / (float)b->h ? toward(fill, tint, .75f) : fill, 255);
			else *c = argb(x == b->tile + 1 && b->tile ? foot : fill, 255);
		}
}

/* Its texture, painted again where `is` is not what it is of; digits on it by
 * `told`: the hour, the minute, and whether the colon is lit */
static void digits(uint32_t *px, const pixelbox *b);

static bool made(SDL_Renderer *r, pixelbox *b, pixelbox is)
{
	const int W = is.w + 1, H = is.h + 1;
	uint32_t *px;

	is.theme = theme_index();
	if (is.w < 6 || is.h < 6) return false;
	if (b->t && b->w == is.w && b->h == is.h && b->tile == is.tile && b->tint == is.tint && b->told == is.told && b->theme == is.theme) return true;
	if (b->t && (b->w != is.w || b->h != is.h)) pixelbox_free(b);
	is.t = b->t;
	*b = is;
	if (!b->t && (b->t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, W, H))) {
		SDL_SetTextureScaleMode(b->t, SDL_ScaleModeNearest);
		SDL_SetTextureBlendMode(b->t, SDL_BLENDMODE_BLEND);
	}
	if (!b->t) return false;
	if (!(px = malloc((size_t)W * (size_t)H * sizeof *px))) {
		pixelbox_free(b);
		return false;
	}
	paint(px, b);
	if (b->told) digits(px, b);
	SDL_UpdateTexture(b->t, NULL, px, W * (int)sizeof *px);
	free(px);
	return true;
}

static void put(SDL_Renderer *r, const pixelbox *b, float x, float y, Uint8 alpha)
{
	const float c = pixelbox_cell();

	SDL_SetTextureAlphaMod(b->t, alpha);
	SDL_RenderCopyF(r, b->t, NULL, &(SDL_FRect){ x, y, (float)(b->w + 1) * c, (float)(b->h + 1) * c });
}

void pixelbox_draw(SDL_Renderer *r, pixelbox *b, float x, float y, int w, int h, int tile, unsigned tint, Uint8 alpha)
{
	if (alpha && made(r, b, (pixelbox){ .w = w, .h = h, .tile = tile, .tint = tint })) put(r, b, x, y, alpha);
}

void pixelbox_free(pixelbox *b)
{
	if (b->t) SDL_DestroyTexture(b->t);
	b->t = NULL;
}

#define TIME_W    PIXEL_GLYPHS_TIME_0_W
#define TIME_H    PIXEL_GLYPHS_TIME_0_H
#define COLON_W   PIXEL_GLYPHS_TIME_COLON_W
#define TIME_AIR  1
#define COLON_AIR 2

static int hour_of(const struct tm *tm, bool h24)
{
	return h24 ? tm->tm_hour : (tm->tm_hour + 11) % 12 + 1;
}

static int time_w(bool two)
{
	return (two ? 4 : 3) * TIME_W + (two ? 2 : 1) * TIME_AIR + 2 * COLON_AIR + COLON_W;
}

int pixelbox_time_h(void)
{
	/* The outline, the light and the shade, and a cell of air each way */
	return TIME_H + 6;
}

int pixelbox_time_w(const struct tm *tm, bool h24, int pad)
{
	return time_w(h24 || hour_of(tm, h24) > 9) + 2 * pad;
}

static int glyph(uint32_t *px, int W, const char *const *rows, int w, int x, int y, uint32_t c)
{
	for (int row = 0; row < TIME_H; row++)
		for (int k = 0; k < w; k++)
			if (rows[row][k] != '.') px[(y + row) * W + x + k] = c;
	return x + w;
}

/* told: two digits for its hour or one, the hour, the minute, the colon */
#define TOLD(two, hh, mm, lit) (1 << 14 | (two) << 13 | (hh) << 8 | (mm) << 1 | (lit))

static void digits(uint32_t *px, const pixelbox *b)
{
	static const char *const *const D[10] = { PIXEL_GLYPHS_TIME_0, PIXEL_GLYPHS_TIME_1, PIXEL_GLYPHS_TIME_2, PIXEL_GLYPHS_TIME_3, PIXEL_GLYPHS_TIME_4,
	                                          PIXEL_GLYPHS_TIME_5, PIXEL_GLYPHS_TIME_6, PIXEL_GLYPHS_TIME_7, PIXEL_GLYPHS_TIME_8, PIXEL_GLYPHS_TIME_9 };
	const uint32_t c = argb(theme()->text, 255);
	const bool two = b->told >> 13 & 1;
	const int W = b->w + 1, hh = b->told >> 8 & 31, mm = b->told >> 1 & 63, y = (b->h - TIME_H) / 2;
	int x = (b->w - time_w(two)) / 2;

	/* Only where the box has the room */
	if (x < 1 || y < 1) return;
	if (two) x = glyph(px, W, D[hh / 10], TIME_W, x, y, c) + TIME_AIR;
	x = glyph(px, W, D[hh % 10], TIME_W, x, y, c) + COLON_AIR;
	if (b->told & 1) glyph(px, W, PIXEL_GLYPHS_TIME_COLON, COLON_W, x, y, c);
	x = glyph(px, W, D[mm / 10], TIME_W, x + COLON_W + COLON_AIR, y, c) + TIME_AIR;
	glyph(px, W, D[mm % 10], TIME_W, x, y, c);
}

void pixelbox_time(SDL_Renderer *r, pixelbox *b, float x, float y, int h, int pad, const struct tm *tm, bool h24)
{
	const int hh = hour_of(tm, h24);

	if (made(r, b, (pixelbox){ .w = pixelbox_time_w(tm, h24, pad), .h = h, .told = TOLD(h24 || hh > 9, hh, tm->tm_min, tm->tm_sec % 2 == 0) })) put(r, b, x, y, 255);
}
