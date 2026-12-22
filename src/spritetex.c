/* SPDX-License-Identifier: GPL-3.0-only */
/* Pixel art drawn by the launcher. See src/spritetex.h. */
#include "spritetex.h"

#include "ds/focus.h"
#include "pixelart.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

SDL_Texture *sprite_texture(SDL_Renderer *r, const char *const *rows, int w, int h)
{
	static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w + 2, h + 2, 32, SDL_PIXELFORMAT_RGBA32);
	SDL_Texture *t;

	if (!s) return NULL;
	SDL_FillRect(s, NULL, SDL_MapRGBA(s->format, 0, 0, 0, 0));
	for (int y = -1; y <= h; y++)
		for (int x = -1; x <= w; x++) {
			char c = y >= 0 && y < h && x >= 0 && x < w ? rows[y][x] : '.';
			long rgb = -1;

			if (c == '.') {
				bool edge = false;

				for (int k = 0; k < 4 && !edge; k++) {
					int nx = x + D[k][0], ny = y + D[k][1];
					char o = ny >= 0 && ny < h && nx >= 0 && nx < w ? rows[ny][nx] : '.';

					edge = o != '.' && o != 'k';
				}
				if (!edge) continue;
				c = 'k';
			}
			for (size_t k = 0; k < sizeof PIXEL_PALETTE / sizeof *PIXEL_PALETTE; k++)
				if (PIXEL_PALETTE[k].letter == c) rgb = PIXEL_PALETTE[k].rgb;
			if (rgb < 0) continue;
			SDL_FillRect(s, &(SDL_Rect){ x + 1, y + 1, 1, 1 },
			             SDL_MapRGBA(s->format, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255));
		}
	t = SDL_CreateTextureFromSurface(r, s);
	SDL_FreeSurface(s);
	if (t) {
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
	}
	return t;
}

void sprite_draw_in(SDL_Renderer *r, SDL_Texture *t, int w, int h, int cell, const SDL_Rect *room)
{
	const float k = ds_focus_k();
	int px = (int)((float)cell * k);
	SDL_FRect dst;

	if (!t) return;
	if (px < 1) px = 1;
	dst.w = (float)((w + 2) * px) / k;
	dst.h = (float)((h + 2) * px) / k;
	dst.x = (float)((int)lroundf((float)(room->x + room->w / 2) * k) - (w + 2) * px / 2) / k;
	dst.y = (float)((int)lroundf((float)(room->y + room->h / 2) * k) - (h + 2) * px / 2) / k;
	SDL_RenderCopyF(r, t, NULL, &dst);
}
