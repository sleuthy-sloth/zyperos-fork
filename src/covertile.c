/* SPDX-License-Identifier: GPL-3.0-only */
/* See covertile.h. */
#include "covertile.h"

#include "gamegrid.h"   /* gg_blur_small */
#include "gridrule.h"   /* GG_NEAR, gg_cutout */

#include <math.h>

/* A cut-out's margin in its card, as the Grid's */
#define CT_CUTOUT_SHARE .12f

typedef struct { float a, r, g, b; } px4;   /* color times alpha, 0 to 255 */

static const Uint32 *row_of(const SDL_Surface *s, int y)
{
	return (const Uint32 *)((const Uint8 *)s->pixels + y * s->pitch);
}

/* The mean of the art from (x0, y0) to (x1, y1), its own pixels, each by how
 * much of it is inside */
static px4 mean(const SDL_Surface *s, float x0, float y0, float x1, float y1)
{
	px4 o = { 0, 0, 0, 0 };
	float all = 0;

	for (int y = (int)y0; y < s->h && y < y1; y++) {
		const Uint32 *p = row_of(s, y);
		const float hy = fminf(y1, y + 1.0f) - fmaxf(y0, (float)y);

		for (int x = (int)x0; x < s->w && x < x1; x++) {
			const float w = hy * (fminf(x1, x + 1.0f) - fmaxf(x0, (float)x));
			const float a = (float)(p[x] >> 24), wa = w * a / 255;

			o.a += w * a;
			o.r += wa * (float)((p[x] >> 16) & 255);
			o.g += wa * (float)((p[x] >> 8) & 255);
			o.b += wa * (float)(p[x] & 255);
			all += w;
		}
	}
	if (all > 0) { o.a /= all; o.r /= all; o.g /= all; o.b /= all; }
	return o;
}

/* A small picture between its texels, `u` and `v` 0 to 1 across it */
static px4 between(const SDL_Surface *s, float u, float v)
{
	const float fx = fminf(fmaxf(u * s->w - .5f, 0), s->w - 1.0f), fy = fminf(fmaxf(v * s->h - .5f, 0), s->h - 1.0f);
	const int x = (int)fx, y = (int)fy, xx = x + 1 < s->w ? x + 1 : x, yy = y + 1 < s->h ? y + 1 : y;
	const float kx = fx - x, ky = fy - y;
	const Uint32 c[4] = { row_of(s, y)[x], row_of(s, y)[xx], row_of(s, yy)[x], row_of(s, yy)[xx] };
	const float w[4] = { (1 - kx) * (1 - ky), kx * (1 - ky), (1 - kx) * ky, kx * ky };
	px4 o = { 255, 0, 0, 0 };

	for (int i = 0; i < 4; i++) {
		o.r += w[i] * (float)((c[i] >> 16) & 255);
		o.g += w[i] * (float)((c[i] >> 8) & 255);
		o.b += w[i] * (float)(c[i] & 255);
	}
	return o;
}

/* How much of the pixel at (x, y) is inside the box with corners `rad` */
static float inside(float x, float y, SDL_FRect b, float rad)
{
	const float cx = b.x + b.w / 2, cy = b.y + b.h / 2;
	const float qx = fabsf(x + .5f - cx) - b.w / 2 + rad, qy = fabsf(y + .5f - cy) - b.h / 2 + rad;
	const float d = hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - rad;

	return fminf(fmaxf(.5f - d, 0), 1);
}

/* The art's height without the empty rows some come with under it */
static int art_height(const SDL_Surface *s)
{
	int h = s->h;

	for (; h > 1; h--)
		for (int x = 0; x < s->w; x++)
			if (row_of(s, h - 1)[x] >> 24 > 8) return h;
	return h;
}

SDL_Surface *cover_tile(const SDL_Surface *art, const cover_tile_look *l)
{
	const int n = l->side;
	SDL_Surface *t, *blur = NULL;
	SDL_FRect in, all = { 0, 0, (float)n, (float)n };
	bool cutout, fills;
	float f, ah, rel, sx = 0, sy = 0;

	if (!art || n <= 0 || art->w <= 0 || art->h <= 0 || art->format->format != SDL_PIXELFORMAT_ARGB8888)
		return NULL;
	if (!(t = SDL_CreateRGBSurfaceWithFormat(0, n, n, 32, SDL_PIXELFORMAT_ARGB8888))) return NULL;
	ah = (float)art_height(art);
	rel = art->w / ah;
	cutout = gg_cutout(art);
	fills = !cutout && rel > 1 / GG_NEAR && rel < GG_NEAR;
	if (fills) {
		/* Near a square: it fills the tile, the sliver over cut from its middle */
		f = n / fminf((float)art->w, ah);
		in = all;
		sx = (art->w - n / f) / 2;
		sy = (ah - n / f) / 2;
	} else {
		const float room = n * (cutout ? 1 - 2 * CT_CUTOUT_SHARE : 1);

		f = fminf(room / art->w, room / ah);
		in = (SDL_FRect){ (n - art->w * f) / 2, (n - ah * f) / 2, art->w * f, ah * f };
		if (!cutout) blur = gg_blur_small(art);
	}
	for (int y = 0; y < n; y++) {
		Uint32 *p = (Uint32 *)((Uint8 *)t->pixels + y * t->pitch);

		for (int x = 0; x < n; x++) {
			px4 o = { 255, l->card.r, l->card.g, l->card.b };
			const float k = fills ? 1 : inside((float)x, (float)y, in, cutout ? 0 : l->inner);
			const float edge = inside((float)x, (float)y, all, l->corner);

			if (blur && k < 1) {
				/* the blur's middle at the tile's shape */
				const float u = (x + .5f) / n, v = (y + .5f) / n, tone = l->tone / 255.0f;
				const float bw = rel > 1 ? 1 / rel : 1, bh = rel > 1 ? 1 : rel;

				o = between(blur, .5f + (u - .5f) * bw, .5f + (v - .5f) * bh);
				o.r += (l->ground.r - o.r) * tone;
				o.g += (l->ground.g - o.g) * tone;
				o.b += (l->ground.b - o.b) * tone;
			}
			if (k > 0) {
				const float x0 = fmaxf(sx + (x - in.x) / f, 0), y0 = fmaxf(sy + (y - in.y) / f, 0);
				const px4 c = mean(art, x0, y0, fminf(sx + (x + 1 - in.x) / f, (float)art->w),
				                   fminf(sy + (y + 1 - in.y) / f, ah));
				const float under = 1 - k * c.a / 255;

				o.r = o.r * under + k * c.r;
				o.g = o.g * under + k * c.g;
				o.b = o.b * under + k * c.b;
			}
			p[x] = (Uint32)lroundf(255 * edge) << 24 | (Uint32)lroundf(fminf(o.r, 255)) << 16 |
			       (Uint32)lroundf(fminf(o.g, 255)) << 8 | (Uint32)lroundf(fminf(o.b, 255));
		}
	}
	if (blur) SDL_FreeSurface(blur);
	return t;
}
