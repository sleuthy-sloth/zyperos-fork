/* SPDX-License-Identifier: GPL-3.0-only */
/* See picture.h. */
#include "picture.h"

#include <stdlib.h>
#include <string.h>

bool pic_open(pic *p, int w, int h)
{
	memset(p, 0, sizeof *p);
	p->w = w;
	p->h = h;
	p->rgb = malloc((size_t)w * 6);
	p->map = malloc((size_t)w * sizeof *p->map);
	if (p->rgb && p->map) return true;
	pic_close(p);
	return false;
}

void pic_close(pic *p)
{
	free(p->rgb);
	free(p->map);
	memset(p, 0, sizeof *p);
}

/* A row's pixels as three rows of bytes, 5 and 6 bits spread to 8 */
static void row565(const uint16_t *restrict s, int n, uint8_t *restrict r, uint8_t *restrict g, uint8_t *restrict b)
{
	for (int x = 0; x < n; x++) {
		const uint16_t v = s[x];

		r[x] = (uint8_t)(((v >> 8) & 0xf8) | (v >> 13));
		g[x] = (uint8_t)(((v >> 3) & 0xfc) | ((v >> 9) & 3));
		b[x] = (uint8_t)(((v << 3) & 0xf8) | ((v >> 2) & 7));
	}
}

static void row8888(const uint32_t *restrict s, int n, uint8_t *restrict r, uint8_t *restrict g, uint8_t *restrict b)
{
	for (int x = 0; x < n; x++) {
		const uint32_t v = s[x];

		r[x] = (uint8_t)(v >> 16);
		g[x] = (uint8_t)(v >> 8);
		b[x] = (uint8_t)v;
	}
}

static void row_mapped(const pic *p, const void *s, int bpp, uint8_t *r, uint8_t *g, uint8_t *b)
{
	for (int x = 0; x < p->w; x++) {
		if (bpp == 2) row565((const uint16_t *)s + p->map[x], 1, r + x, g + x, b + x);
		else          row8888((const uint32_t *)s + p->map[x], 1, r + x, g + x, b + x);
	}
}

static void luma(const uint8_t *restrict r, const uint8_t *restrict g, const uint8_t *restrict b, int n, uint8_t *restrict y)
{
	for (int x = 0; x < n; x++)
		y[x] = (uint8_t)(((uint16_t)(66 * r[x] + 129 * g[x] + 25 * b[x] + 128) >> 8) + 16);
}

/* Two rows' chroma, each value the mean of its four pixels */
static void chroma(const uint8_t *restrict t, const uint8_t *restrict e, int w, uint8_t *restrict u, uint8_t *restrict v)
{
	const uint8_t *r0 = t, *g0 = t + w, *b0 = t + 2 * w, *r1 = e, *g1 = e + w, *b1 = e + 2 * w;

	for (int x = 0; x < w / 2; x++) {
		const int16_t r = (int16_t)((r0[2 * x] + r0[2 * x + 1] + r1[2 * x] + r1[2 * x + 1] + 2) >> 2);
		const int16_t g = (int16_t)((g0[2 * x] + g0[2 * x + 1] + g1[2 * x] + g1[2 * x + 1] + 2) >> 2);
		const int16_t b = (int16_t)((b0[2 * x] + b0[2 * x + 1] + b1[2 * x] + b1[2 * x + 1] + 2) >> 2);

		u[x] = (uint8_t)(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
		v[x] = (uint8_t)(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
	}
}

void pic_make(pic *p, const void *px, int sw, int sh, int bpp,
              uint8_t *y, int ys, uint8_t *u, int us, uint8_t *v, int vs)
{
	const int w = p->w;
	/* The rows of the frame the file's are, but for an odd height's last */
	const bool rows = pic_even(sh) == p->h;

	if (sw != p->sw || sh != p->sh) {
		const bool cols = pic_even(sw) == w;

		for (int x = 0; x < w; x++) {
			const int at = cols ? x : (int)((long)x * sw / w);

			p->map[x] = at < sw ? at : sw - 1;
		}
		p->plain = sw == w;
		p->sw = sw;
		p->sh = sh;
	}
	for (int j = 0; j < p->h; j += 2) {
		for (int k = 0; k < 2; k++) {
			uint8_t *r = p->rgb + (size_t)k * 3 * (size_t)w, *g = r + w, *b = g + w;
			int from = rows ? j + k : (int)((long)(j + k) * sh / p->h);
			const uint8_t *s;

			if (from >= sh) from = sh - 1;
			s = (const uint8_t *)px + (size_t)from * (size_t)sw * (size_t)bpp;
			if (!p->plain)     row_mapped(p, s, bpp, r, g, b);
			else if (bpp == 2) row565((const uint16_t *)(const void *)s, w, r, g, b);
			else               row8888((const uint32_t *)(const void *)s, w, r, g, b);
			luma(r, g, b, w, y + (size_t)(j + k) * (size_t)ys);
		}
		chroma(p->rgb, p->rgb + 3 * (size_t)w, w, u + (size_t)(j / 2) * (size_t)us, v + (size_t)(j / 2) * (size_t)vs);
	}
}
