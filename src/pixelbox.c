/* SPDX-License-Identifier: GPL-3.0-only */
/* A box of pixel art. See src/pixelbox.h. */
#include "pixelbox.h"

#include "clockscene.h"
#include "ds/focus.h"
#include "platform.h"
#include "ui.h"

#include <math.h>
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

/* Whether a cell is in a `w` by `h` shape whose corners go in by `cut` steps */
static bool within(int x, int y, int w, int h, int cut)
{
	const int ex = x < w - 1 - x ? x : w - 1 - x, ey = y < h - 1 - y ? y : h - 1 - y;

	return ex >= 0 && ey >= 0 && ex + ey >= cut;
}

static void paint(uint32_t *px, const pixelbox *b)
{
	static const Uint8 WEAVE[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	const ds_rgb line = DS_THEME[DS_DARK].ink, fill = b->key ? theme()->raised : theme()->surface;
	const ds_rgb white = { 255, 255, 255 }, black = { 0, 0, 0 };
	const ds_rgb tint = { (Uint8)(b->tint >> 16), (Uint8)(b->tint >> 8), (Uint8)b->tint };
	const bool dark = theme_index() == DS_DARK;
	const ds_rgb top = toward(fill, white, dark ? .2f : .7f), foot = toward(fill, black, dark ? .4f : .2f);
	const int cut = b->key ? 1 : 2;
	const int W = b->w + !b->key, H = b->h + !b->key;

	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			uint32_t *c = &px[y * W + x];

			if (!within(x, y, b->w, b->h, cut)) *c = !b->key && within(x - 1, y - 1, b->w, b->h, cut) ? argb(black, 110) : 0;
			else if (!within(x - 1, y - 1, b->w - 2, b->h - 2, cut)) *c = argb(line, 255);
			else if (y == 1) *c = argb(top, 255);
			else if (y >= b->h - 2 - b->key) *c = argb(foot, 255);
			else if (x <= b->tile) *c = argb((float)WEAVE[y & 3][x & 3] / 16 < .1f + .9f * (float)y / (float)b->h ? toward(fill, tint, .75f) : fill, 255);
			else *c = argb(x == b->tile + 1 && b->tile ? foot : fill, 255);
		}
}

void pixelbox_draw(SDL_Renderer *r, pixelbox *b, float x, float y, int w, int h, int tile, unsigned tint, bool key, Uint8 alpha)
{
	const float c = pixelbox_cell();
	const int W = w + !key, H = h + !key;

	if (w < 6 || h < 6 || !alpha) return;
	if (!b->t || b->w != w || b->h != h || b->tile != tile || b->tint != tint || b->key != key || b->theme != theme_index()) {
		uint32_t *px = malloc((size_t)W * (size_t)H * sizeof *px);

		pixelbox_free(b);
		*b = (pixelbox){ .w = w, .h = h, .tile = tile, .tint = tint, .key = key, .theme = theme_index() };
		if (px) b->t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, W, H);
		if (b->t) {
			paint(px, b);
			SDL_UpdateTexture(b->t, NULL, px, W * (int)sizeof *px);
			SDL_SetTextureScaleMode(b->t, SDL_ScaleModeNearest);
			SDL_SetTextureBlendMode(b->t, SDL_BLENDMODE_BLEND);
		}
		free(px);
	}
	if (!b->t) return;
	SDL_SetTextureAlphaMod(b->t, alpha);
	SDL_RenderCopyF(r, b->t, NULL, &(SDL_FRect){ x, y, (float)W * c, (float)H * c });
}

void pixelbox_free(pixelbox *b)
{
	if (b->t) SDL_DestroyTexture(b->t);
	b->t = NULL;
}

void pixelbox_play(SDL_Renderer *r, float x, float y, SDL_Color c)
{
	const float u = pixelbox_cell();

	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
	for (int row = 0; row < 5; row++)
		SDL_RenderFillRectF(r, &(SDL_FRect){ x + 3 * u, y + (float)(row + 1) * u, (float)((row < 4 - row ? row : 4 - row) + 1) * u, u });
}
