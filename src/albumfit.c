/* SPDX-License-Identifier: GPL-3.0-only */
/* A picture made small for Album. See src/albumfit.h. */
#include "albumfit.h"

#include <stdio.h>
#include <string.h>

#include "card2io.h"

/* What a size is read from, a file or bytes in memory: `n` bytes at `at`
 * into `to`, and how many there were */
typedef struct {
	FILE *f;
	const unsigned char *b;
	size_t n;
} source;

static size_t get(const source *s, long at, void *to, size_t n)
{
	if (s->f) return fseek(s->f, at, SEEK_SET) == 0 ? fread(to, 1, n, s->f) : 0;
	if (!s->b || at < 0 || (size_t)at >= s->n) return 0;
	if (n > s->n - (size_t)at) n = s->n - (size_t)at;
	memcpy(to, s->b + at, n);
	return n;
}

/* A WebP's size, from its first 30 bytes: its first part is the picture (VP8,
 * or VP8L with nothing lost), or says what the parts after it are (VP8X),
 * whose size a decoder holds the picture's own to. */
static bool webp_size(const unsigned char *b, size_t n, int *w, int *h)
{
	const unsigned char *p = b + 20;

	if (n < 30 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WEBP", 4)) return false;
	if (!memcmp(b + 12, "VP8 ", 4)) {
		/* A frame that stands alone, its mark, then 14 bits a side */
		if ((p[0] & 1) || p[3] != 0x9d || p[4] != 0x01 || p[5] != 0x2a) return false;
		*w = (p[7] & 0x3f) << 8 | p[6];
		*h = (p[9] & 0x3f) << 8 | p[8];
		return true;
	}
	if (!memcmp(b + 12, "VP8L", 4)) {
		if (p[0] != 0x2f) return false;
		*w = ((p[2] & 0x3f) << 8 | p[1]) + 1;
		*h = ((p[4] & 0x0f) << 10 | p[3] << 2 | p[2] >> 6) + 1;
		return true;
	}
	if (!memcmp(b + 12, "VP8X", 4)) {
		/* One that moves has a frame's size of its own for each */
		if (p[0] & 0x02) return false;
		*w = (p[6] << 16 | p[5] << 8 | p[4]) + 1;
		*h = (p[9] << 16 | p[8] << 8 | p[7]) + 1;
		return true;
	}
	return false;
}

/* albumfit.h's rule, once for both */
static albumfit_kind size_of(const source *s, int *w, int *h)
{
	static const unsigned char PNG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	unsigned char b[30];
	const size_t n = get(s, 0, b, sizeof b);

	if (n >= 24 && !memcmp(b, PNG, sizeof PNG) && !memcmp(b + 12, "IHDR", 4)) {
		/* Over 2^31 - 1 a side is no PNG (its own rule), and no int */
		if ((b[16] & 0x80) || (b[20] & 0x80)) return ALBUMFIT_NONE;
		*w = (int)((unsigned)b[16] << 24 | (unsigned)b[17] << 16 | (unsigned)b[18] << 8 | b[19]);
		*h = (int)((unsigned)b[20] << 24 | (unsigned)b[21] << 16 | (unsigned)b[22] << 8 | b[23]);
		return ALBUMFIT_PNG;
	}
	if (webp_size(b, n, w, h)) return ALBUMFIT_WEBP;
	if (n >= 4 && b[0] == 0xff && b[1] == 0xd8) {
		/* A JPEG's parts, each a mark and its length, to the frame's (SOF0
		 * to SOF15, but for the three of those numbers that are no frame).
		 * Only the parts a JPEG has before its frame are stepped over, each
		 * by its own length: the tables, the restart interval, the
		 * application parts and a comment. Anything else there (a stuffed
		 * FF 00, a restart mark, bytes that are no mark) and the file is no
		 * picture here. A decoder that scans on past such bytes could find
		 * a frame this did not see, so the file never reaches it. */
		long at = 2;

		for (int parts = 0; parts < 4096 && get(s, at, b, 4) == 4; parts++) {
			unsigned mark = b[1], len = (unsigned)b[2] << 8 | b[3];

			if (b[0] != 0xff || len < 2) break;
			if (mark >= 0xc0 && mark <= 0xcf && mark != 0xc4 && mark != 0xc8 && mark != 0xcc) {
				if (get(s, at + 4, b, 5) != 5) break;
				*h = (int)((unsigned)b[1] << 8 | b[2]);
				*w = (int)((unsigned)b[3] << 8 | b[4]);
				return ALBUMFIT_JPEG;
			}
			if (mark != 0xc4 && mark != 0xcc && mark != 0xdb && mark != 0xdd && mark != 0xfe && (mark < 0xe0 || mark > 0xef)) break;
			at += 2 + (long)len;
		}
	}
	return ALBUMFIT_NONE;
}

static albumfit_kind file_size(const char *path, int *w, int *h)
{
	source s = { .f = path ? card2io_fopen(path, "rb") : NULL };
	albumfit_kind kind;

	if (!s.f) return ALBUMFIT_NONE;
	kind = size_of(&s, w, h);
	fclose(s.f);
	return kind;
}

bool albumfit_size(const char *path, int *w, int *h)
{
	return file_size(path, w, h) != ALBUMFIT_NONE;
}

albumfit_kind albumfit_kind_of(const char *path)
{
	int w, h;

	return file_size(path, &w, &h);
}

albumfit_kind albumfit_size_mem(const void *bytes, size_t n, int *w, int *h)
{
	const source s = { .b = bytes, .n = bytes ? n : 0 };

	return size_of(&s, w, h);
}

bool albumfit_reads_n(const char *path, long *pixels)
{
	int w, h;

	if (pixels) *pixels = 0;
	if (!albumfit_size(path, &w, &h) || w < 1 || h < 1) return false;
	if ((long long)w * h > ALBUMFIT_MAX_PIXELS) return false;
	if (pixels) *pixels = (long)w * h;
	return true;
}

SDL_Surface *albumfit_tile(SDL_Surface *src, int side)
{
	int lng, shrt, most;

	if (!src || side < 1) return src;
	lng = src->w > src->h ? src->w : src->h;
	shrt = src->w > src->h ? src->h : src->w;
	/* The longer side that has the shorter one at three quarters of `side` */
	most = (int)((long)lng * side * 3 / 4 / (shrt > 0 ? shrt : 1));
	return albumfit_shrink(src, most < side ? side : most > 4 * side ? 4 * side : most);
}

SDL_Surface *albumfit_shrink(SDL_Surface *src, int max_side)
{
	SDL_Surface *in, *out;
	int w, h, nw, nh;

	if (!src) return NULL;
	w = src->w;
	h = src->h;
	if (max_side < 1 || (w <= max_side && h <= max_side)) return src;
	if (w >= h) {
		nw = max_side;
		nh = (int)((long)h * max_side / w);
	} else {
		nh = max_side;
		nw = (int)((long)w * max_side / h);
	}
	if (nw < 1) nw = 1;
	if (nh < 1) nh = 1;

	in = src->format->format == SDL_PIXELFORMAT_ARGB8888 ? src : SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ARGB8888, 0);
	if (in != src) SDL_FreeSurface(src);
	if (!in) return NULL;
	out = SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!out || SDL_LockSurface(in) != 0) {
		SDL_FreeSurface(out);
		SDL_FreeSurface(in);
		return NULL;
	}
	if (SDL_LockSurface(out) != 0) {
		SDL_UnlockSurface(in);
		SDL_FreeSurface(out);
		SDL_FreeSurface(in);
		return NULL;
	}
	/* Each new pixel is the mean of the block of old ones it covers */
	for (int y = 0; y < nh; y++) {
		int y0 = (int)((long)y * h / nh), y1 = (int)((long)(y + 1) * h / nh);
		Uint32 *dst = (Uint32 *)((Uint8 *)out->pixels + (size_t)y * out->pitch);

		if (y1 <= y0) y1 = y0 + 1;
		for (int x = 0; x < nw; x++) {
			int x0 = (int)((long)x * w / nw), x1 = (int)((long)(x + 1) * w / nw);
			Uint64 a = 0, r = 0, g = 0, b = 0;
			Uint32 n;

			if (x1 <= x0) x1 = x0 + 1;
			for (int sy = y0; sy < y1; sy++) {
				const Uint32 *s = (const Uint32 *)((const Uint8 *)in->pixels + (size_t)sy * in->pitch) + x0;

				for (int sx = x0; sx < x1; sx++, s++) {
					a += *s >> 24;
					r += (*s >> 16) & 255;
					g += (*s >> 8) & 255;
					b += *s & 255;
				}
			}
			n = (Uint32)((y1 - y0) * (x1 - x0));
			dst[x] = (Uint32)(a / n) << 24 | (Uint32)(r / n) << 16 | (Uint32)(g / n) << 8 | (Uint32)(b / n);
		}
	}
	SDL_UnlockSurface(out);
	SDL_UnlockSurface(in);
	SDL_FreeSurface(in);
	return out;
}
