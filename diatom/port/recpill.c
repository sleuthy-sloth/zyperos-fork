/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/recpill.c, which is where it is changed. Copy it
 * back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
/* See recpill.h. */
#include "recpill.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hudglyphs.h"

/* The pill, in units */
#define H      ((float)DS_REC_PILL)
#define PAD    ((float)DS_REC_PILL_PAD)
#define DOT_R  (DS_REC_PILL_DOT / 2.0f)
#define GAP    ((float)DS_REC_PILL_GAP)
#define WGAP   ((float)DS_REC_PILL_AFTER)
#define RIM    ((float)DS_RULE)
#define EDGE   ((float)DS_INSET)       /* from the screen's edges, On-Screen Stats' Normal */
#define UNDER  ((float)DS_REC_PILL_UNDER)
/* The low-battery disc's left edge from the screen's right one, and a gap */
#define DISC   ((float)(DS_LOW_DISC_IN + DS_LOW_DISC_R + DS_REC_PILL_UNDER))

void recpill_at(uint32_t ms, recpill_look *l)
{
	l->secs = ms / 1000;
	l->hidden = false;
	l->lit = ms % DS_MS_REC_BLINK < DS_MS_REC_BLINK / 2;
	if (ms <= DS_MS_HOLD_REC_WORDS) l->open = 1;
	else if (ms >= DS_MS_HOLD_REC_WORDS + DS_MS_QUICK) l->open = 0;
	else l->open = 1 - ds_out((float)(ms - DS_MS_HOLD_REC_WORDS) / DS_MS_QUICK);
}

void recpill_again(uint32_t ms, uint32_t from, recpill_look *l)
{
	const uint32_t whole = from + DS_MS_QUICK, shut = whole + DS_MS_HOLD_REC_WORDS;

	if (!from || ms < from) return;
	/* Some of them from the first moment: they are up */
	if (ms < whole) l->open = ds_out((float)(ms - from + 1) / DS_MS_QUICK);
	else if (ms <= shut) l->open = 1;
	else if (ms >= shut + DS_MS_QUICK) l->open = 0;
	else l->open = 1 - ds_out((float)(ms - shut) / DS_MS_QUICK);
}

int recpill_words_wait(uint32_t ms, uint32_t from)
{
	const uint32_t shut = from ? from + DS_MS_QUICK + DS_MS_HOLD_REC_WORDS : 0;

	if (ms <= DS_MS_HOLD_REC_WORDS && (!from || ms < from)) return (int)(DS_MS_HOLD_REC_WORDS - ms) + 1;
	if (ms < DS_MS_HOLD_REC_WORDS + DS_MS_QUICK && (!from || ms < from)) return 0;
	if (!from || ms >= shut + DS_MS_QUICK) return -1;
	if (ms < from) return (int)(from - ms);
	return ms >= from + DS_MS_QUICK && ms <= shut ? (int)(shut - ms) + 1 : 0;
}

static const hudglyph_size *glyphs_for(float scale)
{
	int best = -1;

	for (int i = 0; i < HUDGLYPH_NSIZES; i++)
		if (HUDGLYPH_SIZES[i].type == DS_TYPE_SUPPORT &&
		    (best < 0 || fabsf(HUDGLYPH_SIZES[i].scale - scale) < fabsf(HUDGLYPH_SIZES[best].scale - scale)))
			best = i;
	return &HUDGLYPH_SIZES[best < 0 ? 0 : best];
}

static const hudglyph *glyph(const hudglyph_size *s, uint32_t cp)
{
	for (int i = 0; i < s->n; i++)
		if (s->glyph[i].cp == cp) return &s->glyph[i];
	return NULL;
}

/* A digit's cell, the widest one's, in 64ths: the time holds still */
static int cell_of(const hudglyph_size *s)
{
	int cell = 0;

	for (uint32_t d = '0'; d <= '9'; d++) {
		const hudglyph *g = glyph(s, d);

		if (g && g->adv64 > cell) cell = g->adv64;
	}
	return cell;
}

static void time_of(uint32_t secs, char *out, size_t n)
{
	const unsigned h = secs / 3600, m = secs / 60 % 60, s = secs % 60;

	if (h) snprintf(out, n, "%u:%02u:%02u", h, m, s);
	else snprintf(out, n, "%u:%02u", m, s);
}

static float time_width(const hudglyph_size *s, const char *t)
{
	const int cell = cell_of(s);
	int w = 0;

	for (; *t; t++) {
		const hudglyph *g = glyph(s, (uint32_t)(unsigned char)*t);

		w += *t == ':' ? (g ? g->adv64 : 0) : cell;
	}
	return (float)w / 64;
}

/* The pill's parts across, in pixels */
static float words_at(float scale, uint32_t secs)
{
	char t[16];

	time_of(secs, t, sizeof t);
	return (PAD + 2 * DOT_R + GAP) * scale + time_width(glyphs_for(scale), t);
}

void recpill_size(float scale, const recpill_look *l, int ww, int *w, int *h)
{
	const float words = ww > 0 ? ((float)ww + WGAP) * scale * l->open : 0;

	*w = (int)ceilf(words_at(scale, l->secs) + words + PAD * scale);
	*h = (int)lroundf(H * scale);
}

void recpill_place(float scale, int w, int sw, int under, bool disc, int *x, int *y)
{
	const float right = (float)sw - (disc && !under ? DISC : EDGE) * scale;

	*x = (int)lroundf(right) - w;
	*y = under > 0 ? under + (int)lroundf(UNDER * scale) : (int)lroundf(EDGE * scale);
}

static float cover(float d) { return fminf(fmaxf(0.5f - d, 0), 1); }

/* `r`, `g`, `b` at `a` over the straight-alpha pixel at d */
static void over(uint32_t *d, float r, float g, float b, float a)
{
	const float da = (float)(*d >> 24) / 255, oa = a + da * (1 - a), k = da * (1 - a);
	float R, G, B;

	if (oa <= 0 || a <= 0) return;
	R = (r * a + (float)((*d >> 16) & 255) * k) / oa;
	G = (g * a + (float)((*d >> 8) & 255) * k) / oa;
	B = (b * a + (float)(*d & 255) * k) / oa;
	*d = (uint32_t)lroundf(oa * 255) << 24 | (uint32_t)lroundf(R) << 16 | (uint32_t)lroundf(G) << 8 | (uint32_t)lroundf(B);
}

static void over_rgb(uint32_t *d, ds_rgb c, float a) { over(d, c.r, c.g, c.b, a); }

/* The lock screen's padlock (src/nowplaying_screen.c's lock_mark), from the
 * same numbers. How far a point from its middle is outside it. */
#define LOCK ((float)DS_REC_PILL_LOCK)
static float padlock(float x, float y)
{
	const float t = LOCK / 9, r = (DS_LOCK_SHACKLE / 100.0f * LOCK - t) / 2, arc = -LOCK / 2 + t / 2 + r, round = LOCK / 8;
	const float bx = fabsf(x) - (DS_LOCK_BODY / 200.0f * LOCK - round);
	const float by = fabsf(y - (0.5f - DS_LOCK_BODY_H / 200.0f) * LOCK) - (DS_LOCK_BODY_H / 200.0f * LOCK - round);
	const float body = hypotf(fmaxf(bx, 0), fmaxf(by, 0)) + fminf(fmaxf(bx, by), 0) - round;
	const float ring = (y < arc ? fabsf(hypotf(x, y - arc) - r) : fabsf(fabsf(x) - r)) - t / 2;

	return y > 0 ? body : fminf(body, ring);
}

/* The words' picture at a pixel of the panel's: the mean of the units it
 * covers, so small text keeps its strokes at 0.625 */
static void words_pixel(const uint8_t *w, int ww, int wh, float scale, int px, int py, float *r, float *g, float *b, float *a)
{
	const float x0 = (float)px / scale, x1 = (float)(px + 1) / scale, y0 = (float)py / scale, y1 = (float)(py + 1) / scale;
	float sum = 0, sa = 0, sr = 0, sg = 0, sb = 0;

	for (int y = (int)floorf(y0); (float)y < y1; y++) {
		const float ky = fminf((float)y + 1, y1) - fmaxf((float)y, y0);

		for (int x = (int)floorf(x0); (float)x < x1; x++) {
			const float k = ky * (fminf((float)x + 1, x1) - fmaxf((float)x, x0));
			const uint8_t *p;
			float pa;

			sum += k;
			if (x < 0 || y < 0 || x >= ww || y >= wh) continue;
			p = w + ((size_t)y * (size_t)ww + (size_t)x) * 4;
			pa = k * p[3];
			sa += pa;
			sb += pa * p[0];
			sg += pa * p[1];
			sr += pa * p[2];
		}
	}
	*a = sum > 0 ? sa / sum / 255 : 0;
	if (sa <= 0) return;
	*r = sr / sa;
	*g = sg / sa;
	*b = sb / sa;
}

void recpill_render(uint32_t *px, int w, int h, int stride, float scale, const recpill_look *l,
                    const uint8_t *words, int ww, int wh, const ds_theme *t)
{
	const hudglyph_size *s = glyphs_for(scale);
	const hudglyph *zero = glyph(s, '0');
	const float r = (float)h / 2, cx = (PAD + DOT_R) * scale, wx = words_at(scale, l->secs) + WGAP * scale;
	const float inner = (float)w - RIM * scale - 1;
	const int cell = cell_of(s), wy = (int)lroundf(((float)h - (float)wh * scale) / 2);
	const int top = zero ? (int)lroundf(r - ((float)zero->y + (float)zero->h / 2)) : 0;
	char time[16];
	int pen = (int)lroundf((PAD + 2 * DOT_R + GAP) * scale * 64);

	if (w <= 0 || h <= 0) return;
	for (int y = 0; y < h; y++) memset(px + (size_t)y * (size_t)stride, 0, (size_t)w * 4);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const float X = (float)x + 0.5f, Y = (float)y + 0.5f;
			const float d = hypotf(X - fminf(fmaxf(X, r), (float)w - r), Y - r) - r;
			uint32_t *o = &px[(size_t)y * (size_t)stride + (size_t)x];

			over_rgb(o, t->edge, cover(d));
			over_rgb(o, t->surface, cover(d + RIM * scale));
			/* The dot out is its ring's place kept, a shade of the edge */
			if (l->hidden) over_rgb(o, t->text, cover(padlock((X - cx) / scale, (Y - r) / scale) * scale));
			else over_rgb(o, l->lit ? t->warning : t->track, cover(hypotf(X - cx, Y - r) - DOT_R * scale));
		}

	time_of(l->secs, time, sizeof time);
	for (const char *p = time; *p; p++) {
		const hudglyph *g = glyph(s, (uint32_t)(unsigned char)*p);
		const int adv = *p == ':' ? (g ? g->adv64 : 0) : cell;

		for (int gy = 0; g && gy < g->h; gy++)
			for (int gx = 0; gx < g->w; gx++) {
				const int X = pen / 64 + g->x + (*p == ':' ? 0 : (cell - g->adv64) / 128) + gx, Y = top + g->y + gy;

				if (X >= 0 && X < w && Y >= 0 && Y < h)
					over_rgb(&px[(size_t)Y * (size_t)stride + (size_t)X], t->text, (float)s->alpha[g->off + gy * g->w + gx] / 255);
			}
		pen += adv;
	}

	if (!words || ww <= 0 || l->open <= 0) return;
	/* As much of them as the pill has room for, fading as it closes */
	for (int y = 0; y < h; y++)
		for (int x = (int)lroundf(wx); (float)x < inner; x++) {
			float R = 0, G = 0, B = 0, a;

			words_pixel(words, ww, wh, scale, x - (int)lroundf(wx), y - wy, &R, &G, &B, &a);
			if (a > 0) over(&px[(size_t)y * (size_t)stride + (size_t)x], R, G, B, a * l->open);
		}
}
