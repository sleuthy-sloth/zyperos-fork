/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's whole body, from the side: Try It's hero (src/stickhero.h moves
 * him). See zyper.h. His shapes are the stick calibration Zyper lab's. */
#include "zyper.h"

#include <math.h>
#include <string.h>

#include "design.h"   /* zyper-breathe */

#define PI_F 3.14159265f

/* ---- his shapes -------------------------------------------------------------
 *
 * In units of which he stands 100 high (drawn at BODY_SCALE), y down, his
 * hips' line the origin, facing right. */

#define BODY_SCALE 0.76f

typedef struct { float x, y; } pt;

static const pt BODY[] = { { -50, -14 }, { -46, -27 }, { 22, -30 }, { 36, -18 }, { 32, 2 }, { -34, 4 }, { -46, -2 } };
static const pt TAIL[] = { { -4, 2 }, { -9, -20 }, { -2, -23 }, { 5, -1 } };
static const pt NECK[] = { { 12, -28 }, { 30, -50 }, { 46, -42 }, { 36, -14 } };
static const pt LEG_UP[] = { { -6, -3 }, { 6, -3 }, { 5, 18 }, { -5, 18 } };
static const pt LEG_LO[] = { { -5, 15 }, { 5, 15 }, { 6, 29 }, { 9, 34 }, { -6, 34 } };
static const pt SKULL[] = { { -8, -10 }, { -4, -24 }, { 20, -26 }, { 28, -16 }, { 28, 2 }, { -6, 4 } };
static const pt CAP[] = { { -4, -24 }, { 20, -26 }, { 28, -16 }, { 26, -11 }, { 12, -9 }, { -8, -10 } };
static const pt MUZZLE[] = { { 22, -10 }, { 46, -9 }, { 50, -2 }, { 48, 3 }, { 22, 4 } };
static const pt BEARD[] = { { 16, 2 }, { 48, 2 }, { 46, 14 }, { 40, 24 }, { 33, 18 }, { 27, 27 }, { 19, 16 } };
static const pt BROW[] = { { 8, -13 }, { 20, -18 }, { 33, -13 }, { 36, -6 }, { 30, -7 }, { 22, -11 }, { 10, -9 } };
static const pt NOSE[] = { { 45, -11 }, { 51, -9 }, { 52, -3 }, { 46, -3 } };
static const pt MOUTH[] = { { 28, 4 }, { 44, 4 }, { 37, 10 } };
static const pt TONGUE[] = { { 33, 5 }, { 41, 5 }, { 40.5f, 15 }, { 37, 17 }, { 33.5f, 15 } };
static const pt EAR[] = { { -8, 2 }, { 4, -2 }, { 8, 4 }, { 4, 20 }, { -4, 22 }, { -9, 14 } };
static const pt EAR_PINK[] = { { -1, 4 }, { 4, 4 }, { 3, 15 }, { -1, 17 } };
/* Asleep (Try It's secret): dozing off, the neck reaches down to his head on
 * his paws, so no gap opens under his jaw */
static const pt NECK_LOW[] = { { 22, -30 }, { 42, -38 }, { 56, -14 }, { 56, 4 }, { 30, 4 } };
/* ...curled up: a round loaf on the ground (y 0 the ground), the haunch a
 * ring of the cap's grey, the near hind paw and both fore paws before him */
static const pt CURL[] = { { -44, -20 }, { -38, -34 }, { -20, -42 }, { 6, -42 }, { 26, -34 }, { 36, -20 },
                           { 34, -6 }, { 22, 0 }, { -30, 0 }, { -42, -8 } };
static const pt CURL_HIP[] = { { -38, -22 }, { -30, -30 }, { -16, -30 }, { -8, -20 }, { -12, -8 }, { -28, -4 },
                               { -38, -10 } };
static const pt CURL_HIP_IN[] = { { -33, -22 }, { -28, -27 }, { -18, -27 }, { -12, -20 }, { -15, -11 },
                                  { -27, -8 }, { -33, -12 } };
static const pt PAW_HIND[] = { { -26, -6 }, { -6, -6 }, { -4, 0 }, { -28, 0 } };
static const pt PAW_FORE[] = { { 14, -6 }, { 40, -6 }, { 42, 0 }, { 12, 0 } };
/* Waking, the yawn: his jaw dropped open, over the beard */
static const pt YAWN[] = { { 27, 3 }, { 45, 3 }, { 43, 9 }, { 37, 15 }, { 31, 12 } };
/* Flying: the cape, a cloth from his shoulders, its top edge and its hem
 * hanging over his back and falling behind his rump, tied at his neck. It
 * grows out of CAPE_AT as it unfurls; flying, it streams straight back
 * CAPE_FLY units from there, a ripple running down it six times a second. */
#define CAPE_N 9
static const pt CAPE_AT = { 18, -42 };
static const pt CAPE_TOP[CAPE_N] = { { 18, -42 }, { 8, -37 }, { -4, -34 }, { -16, -33 }, { -28, -32 }, { -40, -31 },
                                     { -50, -28 }, { -58, -20 }, { -64, -8 } };
static const pt CAPE_HEM[CAPE_N] = { { 22, -30 }, { 10, -22 }, { -2, -17 }, { -14, -15 }, { -26, -14 }, { -38, -12 },
                                     { -48, -6 }, { -56, 2 }, { -62, 9 } };
static const pt CAPE_TIE[] = { { 16, -46 }, { 30, -42 }, { 33, -36 }, { 20, -38 } };
#define CAPE_FLY 96.0f
/* The eye, on the grid: a disc that is a cell and a little more */
#define EYE_X    17.0f
#define EYE_Y    -4.0f
#define EYE_R    4.4f
#define EYE_SIDES 12

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* A place and a turn: x' = a x + c y + e, y' = b x + d y + f */
typedef struct { float a, b, c, d, e, f; } mat;

static mat moved(mat m, float x, float y)
{
	m.e += m.a * x + m.c * y;
	m.f += m.b * x + m.d * y;
	return m;
}

static mat sized(mat m, float sx, float sy)
{
	m.a *= sx; m.b *= sx;
	m.c *= sy; m.d *= sy;
	return m;
}

static mat turned(mat m, float rad)
{
	const float co = cosf(rad), si = sinf(rad);
	const mat r = { m.a * co + m.c * si, m.b * co + m.d * si, m.c * co - m.a * si, m.d * co - m.b * si, m.e, m.f };

	return r;
}

typedef uint8_t grid[ZY_BODY_ROWS][ZY_BODY_COLS];

/* One shape onto the grid, through `m`: a cell is its color when two of the
 * cell's four quarter points are inside (even-odd, so a shape may be dented) */
static void shape(grid g, mat m, const pt *p, int n, uint8_t color)
{
	enum { MOST = 2 * CAPE_N };
	static const float Q[4][2] = { { 0.25f, 0.25f }, { 0.75f, 0.25f }, { 0.25f, 0.75f }, { 0.75f, 0.75f } };
	float x[MOST], y[MOST], x0, x1, y0, y1;
	int i, j, cx, cy, q, c0, c1, r0, r1;

	if (n > MOST) n = MOST;
	for (i = 0; i < n; i++) {
		x[i] = m.a * p[i].x + m.c * p[i].y + m.e;
		y[i] = m.b * p[i].x + m.d * p[i].y + m.f;
	}
	x0 = x1 = x[0];
	y0 = y1 = y[0];
	for (i = 1; i < n; i++) {
		if (x[i] < x0) x0 = x[i];
		if (x[i] > x1) x1 = x[i];
		if (y[i] < y0) y0 = y[i];
		if (y[i] > y1) y1 = y[i];
	}
	c0 = (int)floorf(x0); c1 = (int)floorf(x1);
	r0 = (int)floorf(y0); r1 = (int)floorf(y1);
	if (c0 < 0) c0 = 0;
	if (r0 < 0) r0 = 0;
	if (c1 > ZY_BODY_COLS - 1) c1 = ZY_BODY_COLS - 1;
	if (r1 > ZY_BODY_ROWS - 1) r1 = ZY_BODY_ROWS - 1;
	for (cy = r0; cy <= r1; cy++)
		for (cx = c0; cx <= c1; cx++) {
			int in = 0;

			for (q = 0; q < 4; q++) {
				const float px = (float)cx + Q[q][0], py = (float)cy + Q[q][1];
				bool odd = false;

				for (i = 0, j = n - 1; i < n; j = i++)
					if ((y[i] > py) != (y[j] > py) && px < (x[j] - x[i]) * (py - y[i]) / (y[j] - y[i]) + x[i])
						odd = !odd;
				in += odd;
			}
			if (in >= 2) g[cy][cx] = color;
		}
}

/* The knee: where the lower leg turns as the leg bends */
#define KNEE_Y 15.0f
#define LEG_LEN 34.0f   /* from the hip to under the paw */

/* A leg from its hip, turned `rad`, its lower part bent `bend` more at the
 * knee (0: a straight leg) */
static void leg(grid g, mat m, float hip, float rad, float bend, bool far)
{
	pt lo[N(LEG_LO)];
	int i;

	m = turned(moved(m, hip, -2), rad);
	shape(g, m, LEG_UP, N(LEG_UP), far ? ZY_CAP : ZY_COAT);
	if (bend == 0.0f) {
		shape(g, m, LEG_LO, N(LEG_LO), far ? ZY_COAT : ZY_BEARD);
		return;
	}
	for (i = 0; i < N(LEG_LO); i++) lo[i] = (pt){ LEG_LO[i].x, LEG_LO[i].y - KNEE_Y };
	shape(g, turned(moved(m, 0, KNEE_Y), bend), lo, N(LEG_LO), far ? ZY_COAT : ZY_BEARD);
}

static float mix(float a, float b, float k)
{
	return a + (b - a) * k;
}

/* The legs' hips along him: far fore, far hind, near fore, near hind */
static const float HIP[4] = { 30, -30, 24, -36 };

/* A step, `at` of the way through it (any number; whole ones are the same
 * place): the paw is on the ground for `down` of it, going back under him at
 * the ground's own even pace, then lifts and swings forward. `x` is how far
 * ahead of its hip it is, to `reach` each way, `up` how high, to `lift`. */
static void step(float at, float down, float reach, float lift, float *x, float *up)
{
	at -= floorf(at);
	if (at < down) {
		*x = reach * (1.0f - 2.0f * at / down);
		*up = 0.0f;
	} else {
		const float k = (at - down) / (1.0f - down) * PI_F;

		*x = -reach * cosf(k);
		*up = lift * sinf(k);
	}
}

/* The leg's turn and its knee's bend that put its paw `x` ahead of its hip
 * and `y` under it, the knee going forward; out of its reach, a straight leg
 * that way */
static void to_paw(float x, float y, float *turn, float *bend)
{
	const float up = KNEE_Y, lo = LEG_LEN - KNEE_Y;
	float d = sqrtf(x * x + y * y), k;

	*turn = atan2f(-x, y);
	*bend = 0.0f;
	if (d >= LEG_LEN) return;
	if (d < lo - up + 1.0f) d = lo - up + 1.0f;
	k = (up * up + d * d - lo * lo) / (2.0f * up * d);
	*turn -= acosf(k > 1.0f ? 1.0f : k);
	k = (up * up + lo * lo - d * d) / (2.0f * up * lo);
	*bend = PI_F - acosf(k < -1.0f ? -1.0f : k);
}

/* His gaits: when in a step each leg puts its paw down (far fore, far hind,
 * near fore, near hind), so no two move as one. A walk is a dog's: a hind
 * paw, the fore paw of its side, then the other side's two, a quarter of a
 * step apart, two or three paws always down. A run is a gallop: his hind
 * paws one after the other, then his fore ones. His hips are `low` lower
 * than standing, for his knees to bend. */
typedef struct { float at[4], down, reach, lift, low; } gait_def;
static const gait_def WALK = { { 0.75f, 0.5f, 0.25f, 0.0f }, 2.0f / 3.0f, ZY_WALK_CELLS / 3.0f * ZY_BODY_CELL / BODY_SCALE, 7.0f, 3.0f };
static const gait_def RUN = { { 0.38f, 0.86f, 0.5f, 0.0f }, 0.4f, 22.0f, 11.0f, 3.0f };

/* How far under his hips the lowest of his paws and his body is, with each
 * leg at its turn and all of him turned `rock`: where the ground is, so he
 * stands on his lowest paw (the stretch), as lying keeps every paw out of
 * the ground */
static float lowest(const float turn[4], const float bend[4], float rock)
{
	const float sr = sinf(rock), cr = cosf(rock);
	float low = -1e9f;
	int k, i;

	for (k = 0; k < 4; k++) {
		const float st = sinf(turn[k]), ct = cosf(turn[k]), sb = sinf(bend[k]), cb = cosf(bend[k]);

		for (i = 0; i < N(LEG_LO); i++) {
			/* the point about the knee, then the leg about the hip */
			const float lx = LEG_LO[i].x * cb - (LEG_LO[i].y - KNEE_Y) * sb;
			const float ly = KNEE_Y + LEG_LO[i].x * sb + (LEG_LO[i].y - KNEE_Y) * cb;
			const float x = HIP[k] + lx * ct - ly * st;
			const float y = -2.0f + lx * st + ly * ct;

			if (x * sr + y * cr > low) low = x * sr + y * cr;
		}
	}
	for (i = 0; i < N(BODY); i++)
		if (BODY[i].x * sr + BODY[i].y * cr > low) low = BODY[i].x * sr + BODY[i].y * cr;
	return low;
}

/* His head's shapes through `part`: his eyes shut or open, his tongue out
 * as he pants, his mouth wide as he yawns, his ear back */
static void head(grid g, mat part, const zy_body_pose *h)
{
	pt eye[EYE_SIDES], tongue[N(TONGUE)];
	int i;

	shape(g, part, SKULL, N(SKULL), ZY_COAT);
	shape(g, part, CAP, N(CAP), ZY_CAP);
	shape(g, part, MUZZLE, N(MUZZLE), ZY_BEARD);
	shape(g, part, BEARD, N(BEARD), ZY_BEARD);
	if (h->yawn > 0.05f) {
		pt jaw[N(YAWN)];

		for (i = 0; i < N(YAWN); i++) jaw[i] = (pt){ YAWN[i].x, 3.0f + (YAWN[i].y - 3.0f) * h->yawn };
		shape(g, part, jaw, N(YAWN), ZY_INK);
		for (i = 0; i < N(TONGUE); i++) tongue[i] = (pt){ TONGUE[i].x - 1.0f, 3.0f + (TONGUE[i].y - 1.0f) * 0.7f * h->yawn };
		shape(g, part, tongue, N(TONGUE), ZY_TONGUE);
	} else if (h->pant > 0.05f) {
		shape(g, part, MOUTH, N(MOUTH), ZY_INK);
		for (i = 0; i < N(TONGUE); i++) tongue[i] = (pt){ TONGUE[i].x, 5.0f + (TONGUE[i].y - 5.0f) * h->pant };
		shape(g, part, tongue, N(TONGUE), ZY_TONGUE);
	}
	shape(g, part, BROW, N(BROW), ZY_BEARD);
	if (h->shut) {
		/* A shut eye is stamped, as the head's is (DESIGN.md 10.1): a dash
		 * of three cells of ink on the row through the eye's middle, on
		 * cells that are his */
		const float ex = part.a * EYE_X + part.c * EYE_Y + part.e, ey = part.b * EYE_X + part.d * EYE_Y + part.f;
		const int r = (int)floorf(ey), c0 = (int)lroundf(ex - 1.5f);
		int c;

		for (c = c0; c < c0 + 3; c++)
			if (r >= 0 && r < ZY_BODY_ROWS && c >= 0 && c < ZY_BODY_COLS && g[r][c]) g[r][c] = ZY_INK;
	} else {
		for (i = 0; i < EYE_SIDES; i++) {
			const float t = 2.0f * PI_F * (float)i / EYE_SIDES;

			eye[i] = (pt){ EYE_X + cosf(t) * EYE_R, EYE_Y + sinf(t) * EYE_R };
		}
		shape(g, part, eye, EYE_SIDES, ZY_INK);
	}
	shape(g, part, NOSE, N(NOSE), ZY_INK);
	part = turned(moved(part, 2, -24), h->ear * 1.2f);
	shape(g, part, EAR, N(EAR), ZY_CAP);
	shape(g, part, EAR_PINK, N(EAR_PINK), ZY_PINK);
}

/* His cape through `m`, unfurled `k`, streaming `fly`, at `now`: its lining,
 * the whole cloth, then its near face, the cloth less a cell's depth along
 * the hem, and its tie at his neck */
static void cape(grid g, mat m, float k, float fly, uint32_t now)
{
	const float t = (float)(now % 100000u);
	pt top[CAPE_N], hem[CAPE_N], cloth[2 * CAPE_N];
	int i;

	for (i = 0; i < CAPE_N; i++) {
		const float s = (float)i / (CAPE_N - 1);
		const float wave = sinf(t * 0.0377f - s * 5.2f) * (1.5f + 7.0f * s);
		const float sway = sinf(t * 0.006f - s * 3.0f) * 1.6f * s;
		const pt ft = { CAPE_AT.x - CAPE_FLY * s, CAPE_AT.y - 2.0f * s + wave }, fh = { ft.x, ft.y + 12.0f + 9.0f * s };
		pt a = { mix(CAPE_TOP[i].x, ft.x, fly), mix(CAPE_TOP[i].y, ft.y, fly) };
		pt b = { mix(CAPE_HEM[i].x + sway * (1.0f - fly), fh.x, fly), mix(CAPE_HEM[i].y, fh.y, fly) };

		top[i] = (pt){ mix(CAPE_AT.x, a.x, k), mix(CAPE_AT.y, a.y, k) };
		hem[i] = (pt){ mix(CAPE_AT.x, b.x, k), mix(CAPE_AT.y, b.y, k) };
	}
	for (i = 0; i < CAPE_N; i++) {
		cloth[i] = top[i];
		cloth[2 * CAPE_N - 1 - i] = hem[i];
	}
	shape(g, m, cloth, 2 * CAPE_N, ZY_CAPE_IN);
	for (i = 0; i < CAPE_N; i++) cloth[2 * CAPE_N - 1 - i].y -= 4.0f;
	shape(g, m, cloth, 2 * CAPE_N, ZY_CAPE);
	if (k > 0.5f) shape(g, m, CAPE_TIE, N(CAPE_TIE), ZY_CAPE);
}

/* Asleep, curled up: a round loaf, his tail tucked round him, his head on
 * his fore paws, his chest rising and falling with his breath */
static void curl(const zy_body_pose *h, grid g)
{
	const float br = 1.0f + 0.06f * h->breath;
	mat m = { 1, 0, 0, 1, 0, 0 }, body, part;

	m = moved(m, ZY_BODY_COLS / 2.0f, ZY_BODY_ROWS - 1.0f);
	m = sized(m, 1.0f / ZY_BODY_CELL, 1.0f / ZY_BODY_CELL);
	m = sized(m, BODY_SCALE, BODY_SCALE);
	body = sized(m, 1.0f, br);
	shape(g, turned(moved(m, -40, -14), -1.75f), TAIL, N(TAIL), ZY_COAT);
	shape(g, body, CURL, N(CURL), ZY_COAT);
	shape(g, body, CURL_HIP, N(CURL_HIP), ZY_CAP);
	shape(g, body, CURL_HIP_IN, N(CURL_HIP_IN), ZY_COAT);
	shape(g, m, PAW_HIND, N(PAW_HIND), ZY_BEARD);
	shape(g, m, PAW_FORE, N(PAW_FORE), ZY_BEARD);
	part = sized(turned(moved(m, 20, -31 * br), 0.12f), 1.08f, 1.08f);
	{
		zy_body_pose face = *h;

		face.shut = true;
		face.pant = face.yawn = face.ear = 0.0f;
		head(g, part, &face);
	}
}

/* Where each leg goes in the stretch and in flight (fore far, hind far, fore
 * near, hind near), and how all of him turns: the play bow, his elbows and
 * forearms down on the ground before him (each fore leg back from the
 * shoulder to the elbow and bent forward there) and his rump up on straight
 * hind legs; his hind legs stretched back with his chest up over straight
 * fore legs; and flying, fore legs ahead and hind legs back */
static const float BOW[4] = { 0.7f, -0.46f, 0.8f, -0.36f }, BOW_ROCK = 0.42f, BOW_X = -12.0f;
static const float BOW_BEND[4] = { -2.5f, 0.0f, -2.7f, 0.0f };
static const float REACH[4] = { 0.05f, 1.25f, -0.05f, 1.45f }, REACH_ROCK = -0.1f, REACH_X = -4.0f;
static const float FLY[4] = { -1.4f, 1.35f, -1.55f, 1.5f };

void zy_body(const zy_body_pose *h, uint32_t now, uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS])
{
	/* Lying down: his hips come down, his front legs reach out before him
	 * and his back legs go back behind him, as a dog lies */
	const float lie = h->duck * 1.45f;
	const float beat = h->phase * PI_F;
	const gait_def *const go = h->air ? NULL : h->gait == ZY_BODY_RUN ? &RUN : h->gait == ZY_BODY_WALK ? &WALK : NULL;
	const float sl = h->sleep, bw = h->bow, rc = h->reach, fl = h->fly;
	float fn = 0.0f, ff = 0.0f, bn = 0.0f, bf = 0.0f, bob, rock, hip_h, turn_head;
	float knee[4] = { 0.0f, 0.0f, 0.0f, 0.0f };   /* far fore, far hind, near fore, near hind */
	mat m = { 1, 0, 0, 1, 0, 0 }, part, chest;
	int i;

	memset(cells, ZY_NONE, ZY_BODY_ROWS * ZY_BODY_COLS);
	if (h->curled) {
		curl(h, cells);
		return;
	}
	/* a crawl, on his belly: each leg reaches on past where lying puts it
	 * and comes back, in the walk's order, so no leg comes in under him to
	 * lift him */
	if (h->gait == ZY_BODY_CRAWL && !h->air) {
		fn = -0.15f - 0.15f * sinf(beat); bn = 0.15f - 0.15f * cosf(beat);
		ff = -0.15f + 0.15f * sinf(beat); bf = 0.15f + 0.15f * cosf(beat);
	}
	if (h->air) { fn = ff = -0.95f; bn = bf = 0.85f; }
	fn -= lie; ff -= lie; bn += lie * 0.92f; bf += lie * 0.92f;
	/* the stretch and the flight: each leg on its way to its place in them */
	if (bw > 0.0f) { ff = mix(ff, BOW[0], bw); bf = mix(bf, BOW[1], bw); fn = mix(fn, BOW[2], bw); bn = mix(bn, BOW[3], bw); }
	if (rc > 0.0f) { ff = mix(ff, REACH[0], rc); bf = mix(bf, REACH[1], rc); fn = mix(fn, REACH[2], rc); bn = mix(bn, REACH[3], rc); }
	if (fl > 0.0f) { ff = mix(ff, FLY[0], fl); bf = mix(bf, FLY[1], fl); fn = mix(fn, FLY[2], fl); bn = mix(bn, FLY[3], fl); }
	/* ...as far as the lowest of his legs lets them: no paw under the ground */
	hip_h = 34.0f * cosf(lie);
	if (h->duck > 0.0f) {
		const float turn[4] = { fn, ff, bn, bf };
		int k;

		for (k = 0; k < 4; k++)
			for (i = 0; i < N(LEG_LO); i++) {
				const float low = LEG_LO[i].x * sinf(turn[k]) + LEG_LO[i].y * cosf(turn[k]) - 2.0f;

				if (low > hip_h) hip_h = low;
			}
	}
	/* his breath at rest (zyper-breathe), a bob in step (low, crawling),
	 * nothing in the air */
	bob = h->air || fl > 0.0f ? 0.0f
	      : h->gait == ZY_BODY_CRAWL ? -1.2f * fabsf(sinf(beat))
	      : h->gait == ZY_BODY_RUN ? -2.0f + 2.0f * cosf(beat - 0.9f)
	      : h->gait == ZY_BODY_WALK ? -1.0f + cosf(2.0f * beat)
	      : sinf((float)(now % DS_MS_ZYPER_BREATHE) / (float)DS_MS_ZYPER_BREATHE * 2.0f * PI_F) * 0.8f * (1.0f - h->duck);
	rock = h->air ? (h->jump_t - 0.5f) * 0.24f
	       : h->gait == ZY_BODY_RUN ? sinf(beat) * 0.05f : 0.0f;
	rock += h->rock + BOW_ROCK * bw + REACH_ROCK * rc;
	/* walking and running, each paw goes where its step has it, from his
	 * hips as high as they are now: a paw that is down stays on the ground */
	if (go && fl <= 0.0f && lie <= 0.0f) {
		float *const turn[4] = { &ff, &bf, &fn, &bn };
		int k;

		hip_h -= go->low;
		for (k = 0; k < 4; k++) {
			float x, up;

			step(h->phase * 0.5f - go->at[k], go->down, go->reach, go->lift, &x, &up);
			to_paw(x, LEG_LEN - go->low - bob - up - HIP[k] * rock, turn[k], &knee[k]);
		}
	}
	/* the stretch stands on its lowest paw; flying, his hips stay where
	 * standing has them, so all of him is inside the grid */
	if (bw > 0.0f || rc > 0.0f) {
		const float turn[4] = { ff, bf, fn, bn };
		const float bend[4] = { BOW_BEND[0] * bw, BOW_BEND[1] * bw, BOW_BEND[2] * bw, BOW_BEND[3] * bw };
		const float low = lowest(turn, bend, rock);

		hip_h = mix(hip_h, low, bw + rc > 1.0f ? 1.0f : bw + rc);
		bob *= 1.0f - (bw + rc > 1.0f ? 1.0f : bw + rc);
	}

	m = moved(m, ZY_BODY_COLS / 2.0f, ZY_BODY_ROWS - 1.0f);
	m = sized(m, 1.0f / ZY_BODY_CELL, 1.0f / ZY_BODY_CELL);
	m = moved(m, 0, -h->jy);
	m = sized(m, BODY_SCALE, BODY_SCALE * h->squash);
	/* ...and back a little in the stretch, his head inside the grid */
	m = turned(moved(m, BOW_X * bw + REACH_X * rc, -hip_h + bob), rock);

	leg(cells, m, HIP[0], ff, knee[0] + BOW_BEND[0] * bw, true);
	leg(cells, m, HIP[1], bf, knee[1], true);
	/* the tail: wagging; dozing off, laid back; in the bow, up; stretched
	 * back with his hind legs, and streaming as he flies */
	part = turned(moved(m, -44, -24), -0.15f + sinf((float)(now % 100000u) * 0.022f) * 0.5f * h->wag
	                                  - 1.0f * sl - BOW_ROCK * bw - 0.5f * rc - 0.9f * fl);
	shape(cells, part, TAIL, N(TAIL), ZY_COAT);
	/* asleep, his chest rises and falls with his breath */
	chest = sl > 0.0f ? sized(m, 1.0f, 1.0f + 0.07f * h->breath * sl) : m;
	shape(cells, chest, BODY, N(BODY), ZY_COAT);
	shape(cells, chest, NECK, N(NECK), ZY_COAT);
	if (sl > 0.3f) shape(cells, m, NECK_LOW, N(NECK_LOW), ZY_COAT);
	if (h->cape > 0.0f) cape(cells, m, h->cape, h->cape_fly, now);
	leg(cells, m, HIP[2], fn, knee[2] + BOW_BEND[2] * bw, false);
	leg(cells, m, HIP[3], bn, knee[3], false);

	/* his head: dozing off, down onto his paws; in the bow, held up against
	 * the bow's turn and up more as he yawns; up as he stretches his hind
	 * legs, and as he flies */
	turn_head = -h->pitch * 0.55f - (h->gait == ZY_BODY_RUN ? 0.06f : 0.0f) + h->duck * 0.12f + 0.16f * sl
	            - (0.3f + 0.3f * h->yawn) * bw + 0.05f * rc - 0.25f * fl;
	part = turned(moved(m, 33.0f + 3.0f * sl, -43.0f + 17.0f * sl), turn_head);
	part = sized(part, 1.14f, 1.14f);
	head(cells, part, h);
}

/* ---- his z's ----------------------------------------------------------------------- */

void zy_body_zee_cell(int *col, int *row)
{
	*col = 31;
	*row = 27;
}

/* z, z and Z, by row, top first: the beard's white */
static const char *const ZEE[ZY_ZEES][6] = {
	{ "1111", "0010", "0100", "1111" },
	{ "11111", "00010", "00100", "01000", "11111" },
	{ "111111", "000010", "000100", "001000", "010000", "111111" },
};

void zy_zee(int i, uint8_t c[ZY_ZEE_MAX][ZY_ZEE_MAX], int *w, int *h)
{
	const int n = i < 0 ? 0 : i >= ZY_ZEES ? ZY_ZEES - 1 : i;
	const int rows = n + 4, cols = (int)strlen(ZEE[n][0]);
	int x, y;

	memset(c, ZY_NONE, ZY_ZEE_MAX * ZY_ZEE_MAX);
	for (y = 0; y < rows; y++)
		for (x = 0; x < cols; x++)
			if (ZEE[n][y][x] == '1') c[y + 1][x + 1] = ZY_BEARD;
	*w = cols + 2;
	*h = rows + 2;
	zy_outline(&c[0][0], *w, *h, ZY_ZEE_MAX);
}

float zy_zee_at(int i, uint32_t t, int *dx, int *dy)
{
	const unsigned period = DS_MS_ZYPER_Z;
	const float ph = (float)((t + (unsigned)i * period / ZY_ZEES) % period) / (float)period;
	const float in = t >= 900u ? 1.0f : (float)t / 900.0f;

	/* each in a lane of its own, a step up and along from the last's, so
	 * none covers another; each drifts up three cells as it shows */
	*dx = (int)lroundf(1.0f + (float)i * 7.0f + ph);
	*dy = (int)lroundf(2.0f + (float)i * 5.0f + ph * 3.0f);
	return sinf(PI_F * ph) * in;
}
