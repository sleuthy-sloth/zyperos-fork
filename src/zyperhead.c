/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's head as pixel art: see zyper.h. This is design/tools/zyperdef.py's
 * head() and cells() in C, operation for operation and in doubles, so a
 * frame here is the definition's cell for cell (tools/zyperhead-check.c
 * holds the two to it over thousands of poses and sizes). A multiply and an
 * add are not fused into one: that rounds once where Python rounds twice,
 * and would move a cell where a sample falls on an edge. */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(__GNUC__)
#pragma GCC optimize("fp-contract=off")
#endif

#define ZYPER_SHAPES
#include "zyper.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const uint32_t zy_rgb[ZY_COLORS] = ZS_RGB;

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define MOST 24            /* points in a shape, at most */
#define SHAPES 13          /* head()'s fifteen less the eyes */

enum { I_TONGUE = 14, I_MOUTH = 12 };

typedef struct {
	uint8_t kind;          /* ZY_ color */
	int     i;             /* its place in head()'s list */
	int     n;
	zs_pt   p[MOST];
	double  x0, y0, x1, y1;
} shape;

static double rad(double deg)
{
	return deg * (M_PI / 180.0);
}

static double jround(double v)
{
	return floor(v + 0.5);
}

static void put(shape *s, uint8_t kind, int i, const zs_pt *p, int n)
{
	s->kind = kind;
	s->i = i;
	s->n = n;
	memcpy(s->p, p, (size_t)n * sizeof *p);
}

/* head()'s mirror: the points in the other order, x the other way */
static void mirror(shape *s, uint8_t kind, int i, const shape *of, double dy)
{
	int k;

	s->kind = kind;
	s->i = i;
	s->n = of->n;
	for (k = 0; k < of->n; k++) {
		s->p[k].x = -of->p[of->n - 1 - k].x;
		s->p[k].y = of->p[of->n - 1 - k].y - dy;
	}
}

static void swing(shape *s, double deg)
{
	const double c = cos(rad(deg)), sn = sin(rad(deg));
	const double ax = ZS_EAR_FOLD_X, ay = ZS_EAR_FOLD_Y;
	int k;

	for (k = 0; k < s->n; k++) {
		const double x = s->p[k].x, y = s->p[k].y;

		s->p[k].x = (x - ax) * c - (y - ay) * sn + ax;
		s->p[k].y = (x - ax) * sn + (y - ay) * c + ay;
	}
}

/* head(), less the eyes: its shapes back to front, in a pose */
static int head(const zy_look *o, double tongue, double mouth, shape *S)
{
	const double tilt = o->tilt;
	const double lift = ZS_BROW_LIFT * (tilt / ZS_TILT);
	const double shut = fmax(fmin(1.0, mouth), 1.0 - tongue);
	const double tx = ZS_TONGUE_X + o->tdx;
	int n = 0, k;

	put(&S[n++], ZY_COAT, 0, zs_coat, N(zs_coat));
	put(&S[n++], ZY_CAP, 1, zs_cap, N(zs_cap));
	put(&S[n], ZY_CAP, 2, zs_ear, N(zs_ear));
	put(&S[n + 2], ZY_PINK, 4, zs_pink, N(zs_pink));
	if (o->ears) {
		swing(&S[n], o->ears);
		swing(&S[n + 2], o->ears);
	}
	mirror(&S[n + 1], ZY_CAP, 3, &S[n], 0.0);
	mirror(&S[n + 3], ZY_PINK, 5, &S[n + 2], 0.0);
	n += 4;
	put(&S[n++], ZY_BEARD, 6, zs_bridge, N(zs_bridge));
	put(&S[n++], ZY_BEARD, 9, zs_brow, N(zs_brow));
	mirror(&S[n], ZY_BEARD, 10, &S[n - 1], lift);
	n++;
	put(&S[n++], ZY_BEARD, 11, zs_beard, N(zs_beard));
	put(&S[n], ZY_INK, I_MOUTH, zs_mouth, N(zs_mouth));
	if (shut > 0)
		for (k = 0; k < S[n].n; k++)
			S[n].p[k].y = ZS_MOUTH_Y + (S[n].p[k].y - ZS_MOUTH_Y) * (1.0 - ZS_MOUTH_SHUT * shut);
	n++;
	put(&S[n++], ZY_INK, 13, zs_nose, N(zs_nose));
	put(&S[n], ZY_TONGUE, I_TONGUE, zs_tongue, N(zs_tongue));
	for (k = 0; k < S[n].n; k++) {
		S[n].p[k].x = tx + S[n].p[k].x;
		S[n].p[k].y = ZS_TONGUE_Y0 + (S[n].p[k].y - ZS_TONGUE_Y0) * tongue;
	}
	n++;
	if (tilt != 0.0) {
		const double c = cos(rad(tilt)), sn = sin(rad(tilt));
		int i;

		for (i = 0; i < n; i++)
			for (k = 0; k < S[i].n; k++) {
				const double x = S[i].p[k].x, y = S[i].p[k].y;

				S[i].p[k].x = x * c - y * sn;
				S[i].p[k].y = x * sn + y * c;
			}
	}
	return n;
}

static int crossings(const shape *s, double y, double *out)
{
	int i, j = s->n - 1, m = 0;

	for (i = 0; i < s->n; i++) {
		const double xi = s->p[i].x, yi = s->p[i].y, xj = s->p[j].x, yj = s->p[j].y;

		if ((yi > y) != (yj > y))
			out[m++] = (xj - xi) * (y - yi) / (yj - yi) + xi;
		j = i;
	}
	return m;
}

zy_look zy_look_at(const zr_pose *p)
{
	zy_look o;
	int t = (int)jround(p->tongue * 8.0f);

	memset(&o, 0, sizeof o);
	o.tilt = (int)jround(p->tilt / 2.0f) * 2;
	o.tongue = t < 0 ? 0 : t > 8 ? 8 : t;
	o.ears = (int)jround(p->ears);
	o.asleep = p->mouth >= 0.5f;
	o.squash = p->squash < 0.985f;
	o.shut = p->blink >= 0.5f;
	o.pant = p->tongue > 0.5f && p->pant > 0.5f;
	o.outline = true;
	return o;
}

void zy_grid(float h, float sc, int *n, int *cpx)
{
	const double cref = h <= 80.0f ? 2.0 : h <= 160.0f ? 3.0 : 4.0;
	const int k = (int)jround(ZS_VW * h * 0.625 / (ZS_ZH * cref));
	const int c = (int)jround(cref / 0.625 * sc);

	*n = k > 10 ? k : 10;
	*cpx = c > 1 ? c : 1;
}

void zy_origin(int n, int cpx, float sc, float cx, float cy, int *x, int *y)
{
	const double u = ZS_VW / n, k = ((double)cpx / sc) / u;

	*x = (int)jround((cx + (ZS_VX - ZS_ZCX) * k) * sc);
	*y = (int)jround((cy + (ZS_VY - ZS_ZCY) * k) * sc);
}

void zy_outline(uint8_t *c, int w, int h, int stride)
{
#define ON(x, y) ((y) >= 0 && (y) < h && (x) >= 0 && (x) < w && c[(y) * stride + (x)] && \
                  c[(y) * stride + (x)] != ZY_OUT)
	int x, y;

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			if (!c[y * stride + x] && (ON(x - 1, y) || ON(x + 1, y) || ON(x, y - 1) || ON(x, y + 1)))
				c[y * stride + x] = ZY_OUT;
#undef ON
}

/* The cell at (x, y) of `f`, or none past its edges */
static uint8_t at(const zy_frame *f, int x, int y)
{
	return x >= 0 && y >= 0 && x < f->w && y < f->h ? f->c[y][x] : ZY_NONE;
}

static void set(zy_frame *f, int x, int y, uint8_t c)
{
	if (at(f, x, y)) f->c[y][x] = c;
}

/* A shut mouth, its lower edge corner to corner, as a joined line of cells */
static void mouth_line(zy_frame *f, const shape *m, double u)
{
	int k;

	/* from the second point round to the first */
	for (k = 0; k < m->n - 1; k++) {
		const zs_pt a = m->p[k + 1], b = m->p[(k + 2) % m->n];
		int x = (int)floor((a.x - ZS_VX) / u - f->i0), y = (int)floor((a.y - ZS_VY) / u - f->j0);
		const int x1 = (int)floor((b.x - ZS_VX) / u - f->i0), y1 = (int)floor((b.y - ZS_VY) / u - f->j0);
		const int dx = abs(x1 - x), dy = -abs(y1 - y), stx = x < x1 ? 1 : -1, sty = y < y1 ? 1 : -1;
		int e = dx + dy;

		for (;;) {
			const uint8_t c = at(f, x, y);
			const int e2 = 2 * e;

			if (c && c != ZY_TONGUE) f->c[y][x] = ZY_INK;
			if (x == x1 && y == y1) break;
			if (e2 >= dy) { e += dy; x += stx; }
			if (e2 <= dx) { e += dx; y += sty; }
		}
	}
}

/* An eye may meet the nose or the mouth at a corner, never along a side */
static bool clean(const zy_frame *f, int ax, int ay, int eh)
{
	int x, y;

	for (y = ay - 1; y <= ay + eh; y++)
		for (x = ax - 1; x <= ax + 2; x++) {
			const bool in = y >= ay && y < ay + eh && x >= ax && x < ax + 2;
			const bool corner = (y == ay - 1 || y == ay + eh) && (x == ax - 1 || x == ax + 2);

			if (in && !at(f, x, y)) return false;
			if (!in && !corner && at(f, x, y) == ZY_INK) return false;
		}
	return true;
}

static bool light(const zy_frame *f, int x, int y)
{
	const uint8_t c = at(f, x, y);

	return c == ZY_BEARD || c == ZY_SHINE;
}

bool zy_head(int n, const zy_look *o, zy_frame *f)
{
	static shape S[SHAPES];
	const double u = ZS_VW / n, tongue = o->tongue / 8.0, mouth = o->asleep ? 1.0 : 0.0;
	const double sq = o->squash ? ZS_SQUASH : 1.0, wide = sq != 1.0 ? 1.0 / sqrt(sq) : 1.0;
	const double chin = ZS_ZCY + ZS_ZH / 2.0;
	const double shutby = fmax(fmin(1.0, mouth), 1.0 - tongue);
	const bool big = n >= 30;
	double X0 = 1e9, Y0 = 1e9, X1 = -1e9, Y1 = -1e9, cr[MOST], xs[4 * ZY_MAX];
	uint8_t row[4][4 * ZY_MAX];
	shape *mline = NULL, mouth_shape;
	int ns, i, k, px, py, sx, sy, side;

	if (n < 3) return false;
	ns = head(o, tongue, mouth, S);
	if (o->pant)
		for (k = 0; k < S[ns - 1].n; k++) S[ns - 1].p[k].y = S[ns - 1].p[k].y + u;
	if (o->tongue == 0) ns--;
	for (i = 0; i < ns; i++) {
		shape *s = &S[i];

		if (sq != 1.0)
			for (k = 0; k < s->n; k++) {
				s->p[k].x = ZS_ZCX + (s->p[k].x - ZS_ZCX) * wide;
				s->p[k].y = chin + (s->p[k].y - chin) * sq;
			}
		s->x0 = s->x1 = s->p[0].x;
		s->y0 = s->y1 = s->p[0].y;
		for (k = 1; k < s->n; k++) {
			s->x0 = fmin(s->x0, s->p[k].x); s->x1 = fmax(s->x1, s->p[k].x);
			s->y0 = fmin(s->y0, s->p[k].y); s->y1 = fmax(s->y1, s->p[k].y);
		}
	}
	/* A mouth thinner than a cell, shut or nearly, is drawn as a line after */
	if (ZS_MOUTH_DEPTH * (1.0 - ZS_MOUTH_SHUT * shutby) * sq < u) {
		for (i = 0; i < ns && S[i].i != I_MOUTH; i++) {}
		mouth_shape = S[i];
		mline = &mouth_shape;
		memmove(&S[i], &S[i + 1], (size_t)(ns - i - 1) * sizeof S[0]);
		ns--;
	}
	for (i = 0; i < ns; i++) {
		X0 = fmin(X0, S[i].x0); Y0 = fmin(Y0, S[i].y0);
		X1 = fmax(X1, S[i].x1); Y1 = fmax(Y1, S[i].y1);
	}
	f->n = n;
	f->i0 = (int)floor((X0 - ZS_VX) / u) - 1;
	f->j0 = (int)floor((Y0 - ZS_VY) / u) - 1;
	f->w = (int)ceil((X1 - ZS_VX) / u) + 1 - f->i0;
	f->h = (int)ceil((Y1 - ZS_VY) / u) + 1 - f->j0;
	if (f->w > ZY_MAX || f->h > ZY_MAX) return false;
	memset(f->c, 0, sizeof f->c);

	for (px = 0; px < f->w; px++)
		for (sx = 0; sx < 4; sx++)
			xs[4 * px + sx] = ZS_VX + ((double)(f->i0 + px) + (sx + 0.5) / 4) * u;
	for (py = 0; py < f->h; py++) {
		/* each sample takes the last shape it is in, back to front */
		for (sy = 0; sy < 4; sy++) {
			const double y = ZS_VY + ((double)(f->j0 + py) + (sy + 0.5) / 4) * u;

			memset(row[sy], 0, (size_t)(4 * f->w));
			for (i = 0; i < ns; i++) {
				const shape *s = &S[i];
				int m, j;

				if (!(s->y0 <= y && y <= s->y1)) continue;
				m = crossings(s, y, cr);
				for (j = 0; j < 4 * f->w; j++) {
					const double x = xs[j];
					int c, odd = 0;

					if (!(s->x0 <= x && x <= s->x1)) continue;
					for (c = 0; c < m; c++) odd ^= x < cr[c];
					if (odd) row[sy][j] = s->kind;
				}
			}
		}
		/* a cell is the color most of its 16 are, the first seen of two as
		 * many; empty under 7; the ink from 4, the tongue from 5 */
		for (px = 0; px < f->w; px++) {
			uint8_t order[ZY_COLORS];
			int cnt[ZY_COLORS] = { 0 }, seen = 0, cov = 0;

			for (sy = 0; sy < 4; sy++)
				for (sx = 0; sx < 4; sx++) {
					const uint8_t c = row[sy][4 * px + sx];

					if (!c) continue;
					if (!cnt[c]) order[seen++] = c;
					cnt[c]++;
					cov++;
				}
			if (cov >= 7) {
				int best = -1;
				uint8_t col = ZY_NONE;

				for (k = 0; k < seen; k++)
					if (cnt[order[k]] > best) { best = cnt[order[k]]; col = order[k]; }
				if (cnt[ZY_INK] >= 4) col = ZY_INK;
				else if (cnt[ZY_TONGUE] >= 5) col = ZY_TONGUE;
				f->c[py][px] = col;
			}
		}
	}
	if (mline) mouth_line(f, mline, u);

	/* The eyes, stamped where the sampled eye is, a little out and up */
	for (side = -1; side <= 1; side += 2) {
		const double c = cos(rad(o->tilt)), sn = sin(rad(o->tilt));
		const double ex0 = side * ZS_EYE_X, ey0 = ZS_EYE_Y;
		double ex = ex0 * c - ey0 * sn, ey = ex0 * sn + ey0 * c, cx, cy;

		if (sq != 1.0) {
			ex = ZS_ZCX + (ex - ZS_ZCX) * wide;
			ey = chin + (ey - chin) * sq;
		}
		cx = (ex - ZS_VX) / u - f->i0 + side * 0.7;
		cy = (ey - ZS_VY) / u - f->j0 - 0.6;
		if (o->shut) {
			const int y = (int)jround(cy), x0 = (int)jround(cx - (big ? 1.5 : 1.0));
			int x;

			for (x = x0; x < x0 + (big ? 3 : 2); x++) set(f, x, y, ZY_INK);
			if (big) set(f, x0 + (side < 0 ? 0 : 2), y - 1, ZY_INK);
		} else {
			static const int fit[6][2] = { { 0, 0 }, { 1, 0 }, { 0, -1 }, { 1, -1 }, { 0, 1 }, { 1, 1 } };
			const int eh = big ? 3 : 2;
			int x0 = (int)jround(cx - 1.0), y0 = (int)jround(cy - (big ? 1.5 : 1.0)), x, y;

			for (k = 0; k < 6; k++) {
				const int dx = fit[k][0] * side, dy = fit[k][1];

				if (clean(f, x0 + dx, y0 + dy, eh)) {
					x0 += dx;
					y0 += dy;
					break;
				}
			}
			for (y = y0; y < y0 + eh; y++)
				for (x = x0; x < x0 + 2; x++) set(f, x, y, ZY_INK);
			/* the light cell needs dark round it: none where it meets a brow */
			if (big && !light(f, x0, y0 - 1) && !light(f, x0 - 1, y0)) set(f, x0, y0, ZY_SHINE);
		}
	}
	if (o->outline) zy_outline(&f->c[0][0], f->w, f->h, ZY_MAX);
	return true;
}
