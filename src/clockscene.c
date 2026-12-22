/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock screensaver's picture. See src/clockscene.h. */
#include "clockscene.h"

#include "clockart.h"
#include "zyper.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TAU 6.28318530718f

typedef struct { int r, g, b; } rgb;

typedef struct {
	uint32_t *px;
	int w, h;
	uint32_t ms;
	float hour;                  /* 0 to 24 */
	rgb top, mid, low, far, near, hill, grass, light;
	float stars;                 /* 0 by day to 1 by night */
} scene;

/* ---- colors -------------------------------------------------------------- */

static rgb of(uint32_t c)
{
	return (rgb){ (int)(c >> 16 & 255), (int)(c >> 8 & 255), (int)(c & 255) };
}

static rgb mix(rgb a, rgb b, float t)
{
	if (t <= 0) return a;
	if (t >= 1) return b;
	return (rgb){ a.r + (int)lroundf((float)(b.r - a.r) * t), a.g + (int)lroundf((float)(b.g - a.g) * t), a.b + (int)lroundf((float)(b.b - a.b) * t) };
}

/* A sprite's color in the hour's light */
static rgb lit(rgb c, rgb light)
{
	return (rgb){ c.r * light.r / 255, c.g * light.g / 255, c.b * light.b / 255 };
}

/* How bright a color is to the eye, 0 to 1 (WCAG's relative luminance) */
static float bright(rgb c)
{
	return .2126f * powf((float)c.r / 255, 2.2f) + .7152f * powf((float)c.g / 255, 2.2f) + .0722f * powf((float)c.b / 255, 2.2f);
}

static uint32_t pack(rgb c)
{
	return 0xFF000000u | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | (uint32_t)c.b;
}

static void put(scene *s, int x, int y, rgb c)
{
	if (x >= 0 && y >= 0 && x < s->w && y < s->h) s->px[y * s->w + x] = pack(c);
}

static rgb at(const scene *s, int x, int y)
{
	return of(s->px[y * s->w + x]);
}

static void over(scene *s, int x, int y, rgb c, float a)
{
	if (x >= 0 && y >= 0 && x < s->w && y < s->h) put(s, x, y, mix(at(s, x, y), c, a));
}

/* ---- chance that is the same each time ----------------------------------- */

static uint32_t roll(uint32_t x, uint32_t seed)
{
	x ^= seed * 0x9E3779B1u;
	x ^= x >> 15;
	x *= 0x85EBCA77u;
	x ^= x >> 13;
	x *= 0xC2B2AE3Du;
	return x ^ x >> 16;
}

static float part(uint32_t x, uint32_t seed)
{
	return (float)(roll(x, seed) & 0xFFFF) / 65535.0f;
}

/* A line of hills: heights every `step` cells, smooth between them */
static float ridge(float x, float step, uint32_t seed)
{
	float k = floorf(x / step), t = x / step - k;

	t = t * t * (3 - 2 * t);
	return part((uint32_t)(int)k + 1000u, seed) * (1 - t) + part((uint32_t)(int)k + 1001u, seed) * t;
}

/* The order a 4 x 4 of cells turns from one color to the next: a gradient
 * in pixel art is two colors woven, never a blur */
static float weave(int x, int y)
{
	static const unsigned char B[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

	return ((float)B[y & 3][x & 3] + .5f) / 16;
}

/* ---- the hour ------------------------------------------------------------ */

static void hour_colors(scene *s)
{
	const int n = (int)(sizeof PIXEL_CLOCK_SKY / sizeof *PIXEL_CLOCK_SKY);
	int m = (int)(s->hour * 60), i = 0;
	float t;

	while (i + 1 < n && PIXEL_CLOCK_SKY[i + 1].minute <= m) i++;
	{
		const int j = (i + 1) % n, from = PIXEL_CLOCK_SKY[i].minute, to = j ? PIXEL_CLOCK_SKY[j].minute : 24 * 60;

		t = (s->hour * 60 - (float)from) / (float)(to - from);
#define HOUR(field) s->field = mix(of(PIXEL_CLOCK_SKY[i].field), of(PIXEL_CLOCK_SKY[j].field), t)
		HOUR(top); HOUR(mid); HOUR(low); HOUR(far); HOUR(near); HOUR(hill); HOUR(grass); HOUR(light);
#undef HOUR
		s->stars = ((float)PIXEL_CLOCK_SKY[i].stars * (1 - t) + (float)PIXEL_CLOCK_SKY[j].stars * t) / 100;
	}
}

/* ---- the sky ------------------------------------------------------------- */

#define SKY_FOOT(h) ((h) * 80 / 100)

static rgb sky_at(const scene *s, float t)
{
	return t < .55f ? mix(s->top, s->mid, t / .55f) : mix(s->mid, s->low, (t - .55f) / .45f);
}

/* The sky at a cell with nothing on it: bands of one color, woven only where
 * two meet */
static rgb sky_cell(const scene *s, int x, int y)
{
	const int bands = 16;
	float t = (float)y / (float)SKY_FOOT(s->h) * (float)bands, k = floorf(t);

	if ((t - k - .5f) * 2.4f + .5f > weave(x, y)) k++;
	return sky_at(s, k > (float)bands ? 1 : k / (float)bands);
}

static void sky(scene *s)
{
	for (int y = 0; y < s->h; y++)
		for (int x = 0; x < s->w; x++) put(s, x, y, sky_cell(s, x, y));
}

static void stars(scene *s)
{
	const int n = s->w * 11 / 20, foot = SKY_FOOT(s->h) - 12;
	const rgb white = { 255, 255, 255 }, warm = { 255, 226, 180 }, cool = { 180, 206, 255 };

	if (s->stars <= .02f) return;
	for (int i = 0; i < n; i++) {
		const int x = (int)(roll((uint32_t)i, 11) % (uint32_t)s->w), y = (int)(part((uint32_t)i, 12) * part((uint32_t)i, 15) * (float)foot);
		const float beat = .5f + .5f * sinf((float)s->ms / (900 + 1400 * part((uint32_t)i, 13)) + (float)i);
		const float big = part((uint32_t)i, 14);
		const rgb c = big > .85f ? warm : big > .7f ? cool : white;
		const float a = s->stars * (.25f + .35f * big + .4f * beat * (big > .5f));

		/* None behind the day's words, which are read there */
		if (abs(y - clockscene_words_row(s->h) - 4) < 8 && abs(x - s->w / 2) < 60) continue;

		over(s, x, y, c, a);
		/* A few are bright enough to have rays */
		if (big > .95f)
			for (int k = 0; k < 4; k++) over(s, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), c, a * .45f * beat);
	}
	/* Now and then one falls */
	{
		const uint32_t turn = s->ms / 23000u, t = s->ms % 23000u;

		if (t < 700 && s->stars > .6f) {
			const int x0 = (int)(part(turn, 21) * .7f * (float)s->w) + s->w / 6, y0 = 4 + (int)(part(turn, 22) * 20);
			const int go = (int)t * 40 / 700;

			for (int k = 0; k < 11; k++) over(s, x0 + go - k, y0 + (go - k) / 2, white, (1 - (float)k / 11) * (t > 500 ? (700 - (float)t) / 200 : 1));
		}
	}
}

/* Where what rises at `up` and sets at `down` is, by the hour: false while it is down */
static bool across(const scene *s, float up, float down, float *x, float *y)
{
	float span = down > up ? down - up : down + 24 - up, gone = s->hour >= up ? s->hour - up : s->hour + 24 - up, t = gone / span;

	if (t < 0 || t > 1) return false;
	*x = (-.06f + 1.12f * t) * (float)s->w;
	/* Up fast and long at the top: it is past the day's words, to the side of
	 * them, before it is as far in as they are */
	*y = (float)SKY_FOOT(s->h) - powf(fmaxf(0, sinf(t * TAU / 2)), .6f) * (float)s->h * .66f + 4;
	return true;
}

static void sun(scene *s)
{
	const rgb core = { 255, 248, 214 }, body = { 255, 214, 92 }, deep = { 255, 122, 62 };
	float fx, fy, low;
	int cx, cy;

	if (!across(s, 5.9f, 18.9f, &fx, &fy)) return;
	cx = (int)lroundf(fx);
	cy = (int)lroundf(fy);
	/* Low in the sky it is large and red */
	low = 1 - ((float)SKY_FOOT(s->h) - fy) / ((float)s->h * .4f);
	low = low < 0 ? 0 : low > 1 ? 1 : low;
	{
		const int r = 9 + (int)lroundf(3 * low), ring = r + 9;
		const rgb disc = mix(body, deep, low * .75f), in = mix(core, body, low);

		for (int y = -ring; y <= ring; y++)
			for (int x = -ring; x <= ring; x++) {
				const float d = sqrtf((float)(x * x + y * y)), glow = 1 - (d - (float)r) / 9;

				if (d <= (float)r - .4f) put(s, cx + x, cy + y, d <= (float)r - 3.4f ? in : disc);
				else if (glow > 0 && glow * .62f > weave(cx + x, cy + y)) over(s, cx + x, cy + y, disc, .38f);
			}
	}
}

float clockscene_moon(const struct tm *tm)
{
	/* Days since the new moon of 2000-01-06 18:14, by the month of 29.53 */
	const int y = tm->tm_year + 1900 - (tm->tm_mon < 2), m = (tm->tm_mon + 10) % 12;
	const long days = 365L * y + y / 4 - y / 100 + y / 400 + (m * 306L + 5) / 10 + tm->tm_mday - 730426L;
	double age = fmod((double)days + (tm->tm_hour + tm->tm_min / 60.0) / 24 - 5.76, 29.530588853);

	if (age < 0) age += 29.530588853;
	return (float)(age / 29.530588853);
}

static void moon(scene *s, float age)
{
	static const signed char SPOT[][3] = { { -3, -2, 2 }, { 3, 1, 1 }, { -1, 4, 1 }, { 2, -4, 1 }, { -5, 2, 1 } };
	const rgb face = { 238, 236, 220 }, spot = { 206, 204, 196 };
	const int r = 8;
	float fx, fy;
	int cx, cy;

	if (s->stars <= .05f || !across(s, 18.3f, 6.2f, &fx, &fy)) return;
	cx = (int)lroundf(fx);
	cy = (int)lroundf(fy);
	for (int y = -r - 8; y <= r + 8; y++)
		for (int x = -r - 8; x <= r + 8; x++) {
			const float d = sqrtf((float)(x * x + y * y)), full = 1 - fabsf(age - .5f) * 2;

			if (d <= (float)r + .2f) {
				/* The edge of its light is half an ellipse: from the right as
				 * it grows, from the left as it goes */
				const float half = sqrtf((float)(r * r) + .4f - (float)(y * y) > 0 ? (float)(r * r) + .4f - (float)(y * y) : 0), edge = cosf(age * TAU) * half;
				const bool on = age < .5f ? (float)x >= edge : (float)x <= -edge;
				rgb c = face;

				for (size_t k = 0; k < sizeof SPOT / sizeof *SPOT; k++)
					if ((x - SPOT[k][0]) * (x - SPOT[k][0]) + (y - SPOT[k][1]) * (y - SPOT[k][1]) <= SPOT[k][2] * SPOT[k][2]) c = spot;
				if (on) over(s, cx + x, cy + y, c, .35f + .65f * s->stars);
				else over(s, cx + x, cy + y, (rgb){ 60, 68, 110 }, .30f * s->stars);
			} else if ((1 - (d - (float)r) / 8) * .5f * full > weave(cx + x, cy + y)) {
				over(s, cx + x, cy + y, face, .16f * s->stars);
			}
		}
}

/* ---- sprites -------------------------------------------------------------- */

static bool letter(char l, rgb *c)
{
	for (size_t k = 0; k < sizeof PIXEL_PALETTE / sizeof *PIXEL_PALETTE; k++)
		if (PIXEL_PALETTE[k].letter == l && PIXEL_PALETTE[k].rgb >= 0) {
			*c = of((uint32_t)PIXEL_PALETTE[k].rgb);
			return true;
		}
	return false;
}

static void sprite(scene *s, const char *const *rows, int w, int h, int x0, int y0, float a)
{
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			rgb c;

			if (letter(rows[y][x], &c)) over(s, x0 + x, y0 + y, lit(c, s->light), a);
		}
}

static void clouds(scene *s)
{
	static const struct { const char *const *rows; int w, h; } KIND[3] = {
		{ PIXEL_THINGS_CLOCK_CLOUD_A, PIXEL_THINGS_CLOCK_CLOUD_A_W, PIXEL_THINGS_CLOCK_CLOUD_A_H },
		{ PIXEL_THINGS_CLOCK_CLOUD_B, PIXEL_THINGS_CLOCK_CLOUD_B_W, PIXEL_THINGS_CLOCK_CLOUD_B_H },
		{ PIXEL_THINGS_CLOCK_CLOUD_C, PIXEL_THINGS_CLOCK_CLOUD_C_W, PIXEL_THINGS_CLOCK_CLOUD_C_H },
	};
	const int n = 3 + s->w / 60, room = s->w + 60;

	for (int i = 0; i < n; i++) {
		/* Over the digits or under them, never behind: the time stays plain */
		const int k = i % 3, y = i % 2 ? s->h * 49 / 100 + (int)(part((uint32_t)i, 31) * (float)s->h * .06f) : 1 + (int)(part((uint32_t)i, 31) * (float)s->h * .04f);
		/* A cell every one to two seconds, the lower the slower */
		const float cells = (float)s->ms / (900 + 14 * (float)y);
		const int x = (int)(((long)(part((uint32_t)i, 32) * (float)room) + (long)cells) % room) - 30;

		sprite(s, KIND[k].rows, KIND[k].w, KIND[k].h, x, y, .92f - .5f * s->stars);
	}
}

static void birds(scene *s)
{
	const uint32_t turn = s->ms / 34000u, t = s->ms % 34000u;
	const float day = 1 - s->stars * 2;
	const int x0 = (int)(t / 130u) - 14, y0 = s->h * 53 / 100 + (int)(part(turn, 41) * 5);

	if (day <= 0 || x0 > s->w + 14) return;
	for (int i = 0; i < 4; i++) {
		const int x = x0 - i * 7 + (i & 1), y = y0 + (i == 0 ? 0 : i * 2 - 3) + (int)lroundf(sinf((float)t / 900 + (float)i));
		const bool up = (s->ms / 180u + (uint32_t)i) & 1;
		const rgb c = lit((rgb){ 52, 60, 84 }, s->light);

		over(s, x, y, c, .85f * day);
		over(s, x - 1, y - up, c, .85f * day);
		over(s, x + 1, y - up, c, .85f * day);
		over(s, x - 2, y - up + !up, c, .6f * day);
		over(s, x + 2, y - up + !up, c, .6f * day);
	}
}

/* ---- the land ------------------------------------------------------------- */

/* A range is peaks at about every `step` cells: whose the ground at `x` is,
 * where its top is there, and that peak's own place and height */
typedef struct { float step, high, foot, slope; uint32_t seed; } range;

static float range_top(const range *g, int x, float *px, float *py)
{
	const int k0 = (int)floorf((float)x / g->step);
	float best = g->foot;

	*px = (float)x;
	*py = g->foot;
	for (int k = k0 - 2; k <= k0 + 2; k++) {
		const uint32_t n = (uint32_t)(k + 1000);
		const float ax = ((float)k + .2f + .6f * part(n, g->seed)) * g->step, ay = g->foot - g->high * (.45f + .55f * part(n, g->seed + 1));
		const float away = fabsf((float)x - ax);
		/* Steep near its top, easing to its foot, its edge a little broken */
		const float y = ay + away * g->slope * (1 - .22f * fminf(1, away / g->step)) + 1.6f * (part((uint32_t)(x / 2) + 77, g->seed + 2) - .5f) * fminf(1, away / 3);

		if (y < best) {
			best = y;
			*px = ax;
			*py = ay;
		}
	}
	return best;
}

/* Which face of its peak a cell is on: the line between them goes down from
 * the top in a zigzag, and ribs run off it down each face. 1 in the light,
 * -1 in the shade, 0 a rib. */
static int face_at(const range *g, int x, int y, float px, float py)
{
	const float down = (float)y - py, line = px + down * .22f + 2.2f * sinf(down * .55f + px) + 1.5f * (part((uint32_t)(y / 2) + (uint32_t)(int)px, g->seed + 3) - .5f);
	const float off = (float)x - line, rib = fmodf(fabsf(off) + down * .62f + 100, 11);

	if (down > 5 && fabsf(off) > 2.5f && rib < 1.6f) return 0;
	return off < 0 ? 1 : -1;
}

static float hill_top(int x, int h)
{
	return (float)h * .835f - ridge((float)x + 17, 47, 55) * .055f * (float)h;
}

static float grass_top(int x, int w, int h)
{
	/* A rise at the left, where Zyper is, and down to the right */
	return (float)h * .905f - 3 * cosf(((float)x / (float)w - .27f) * 4.2f);
}

static void pine(scene *s, int x, int foot, int high, rgb c)
{
	const rgb light = mix(c, s->light, .22f), dark = mix(c, (rgb){ 0, 0, 0 }, .22f);

	put(s, x, foot - 1, dark);
	put(s, x, foot, dark);
	for (int y = 0; y < high; y++) {
		/* Three skirts, each wider than the one over it */
		const int tier = high / 3 + 1, half = y / tier + (y % tier) * 3 / (tier + 1);

		for (int k = -half; k <= half; k++) put(s, x + k, foot - 1 - high + y, k < 0 ? light : k > half / 2 ? dark : c);
	}
}

static void land(scene *s)
{
	const rgb snow = mix((rgb){ 255, 255, 255 }, s->low, .18f), haze = s->low;
	const float h = (float)s->h;
	const range far = { 27, h * .235f, h * .74f, .86f, 51 }, near = { 34, h * .125f, h * .80f, .5f, 81 };

	for (int x = 0; x < s->w; x++) {
		float fx, fy, nx, ny;
		const int f0 = (int)range_top(&far, x, &fx, &fy), n0 = (int)range_top(&near, x, &nx, &ny), h0 = (int)hill_top(x, s->h), g0 = (int)grass_top(x, s->w, s->h);

		for (int y = f0 < n0 ? f0 : n0; y < s->h; y++) {
			rgb c;

			if (y >= g0) {
				c = y == g0 ? mix(s->grass, s->light, .28f) : (float)(y - g0 - 5) / 3 > weave(x, y) ? mix(s->grass, (rgb){ 0, 0, 0 }, (float)(y - g0 - 10) / 3 > weave(x, y) ? .20f : .11f) : s->grass;
			} else if (y >= h0) {
				c = y == h0 ? mix(s->hill, s->light, .16f) : (float)(y - h0 - 4) / 3 > weave(x, y) ? mix(s->hill, (rgb){ 0, 0, 0 }, .13f) : s->hill;
			} else if (y >= n0) {
				const int f = face_at(&near, x, y, nx, ny);

				c = f > 0 ? mix(s->near, s->light, .10f) : f < 0 ? mix(s->near, (rgb){ 0, 0, 0 }, .08f) : s->near;
				if (((float)y / h - .775f) * 22 > weave(x, y)) c = mix(c, haze, .16f);
			} else {
				/* Snow on what is highest, its foot ragged */
				const int f = face_at(&far, x, y, fx, fy);
				const float cap = fy + (far.foot - fy) * .36f + 4 * (part((uint32_t)(x / 2) + 5, 56) - .5f) + (f > 0 ? 1.5f : -1);
				const bool white = far.foot - fy > far.high * .6f && (float)y < cap;

				c = f > 0 ? mix(s->far, s->light, .15f) : f < 0 ? mix(s->far, (rgb){ 0, 0, 0 }, .10f) : s->far;
				if (white) c = f > 0 ? lit(snow, s->light) : mix(lit(snow, s->light), s->far, f < 0 ? .5f : .28f);
				if (((float)y / h - .665f) * 14 > weave(x, y)) c = mix(c, haze, .20f);
			}
			put(s, x, y, c);
		}
	}
}

static void woods(scene *s)
{
	/* Pines along the hill, thick at the right and away from the cabin */
	const int cabin = s->w * 76 / 100;

	for (int x = 2; x < s->w; x += 5) {
		const float want = (float)x / (float)s->w > .5f ? .8f : .34f;
		const int at = x + (int)(roll((uint32_t)x, 61) % 3), high = 7 + (int)(roll((uint32_t)x, 62) % 8);

		if (part((uint32_t)x, 63) > want || (at > cabin - 5 && at < cabin + PIXEL_THINGS_CLOCK_CABIN_W + 4)) continue;
		pine(s, at, (int)hill_top(at, s->h) + 2, high, mix(s->hill, (rgb){ 10, 26, 34 }, .34f));
	}
}

static void cabin(scene *s)
{
	const int x0 = s->w * 76 / 100, foot = (int)hill_top(x0 + PIXEL_THINGS_CLOCK_CABIN_W / 2, s->h) + 3, y0 = foot - PIXEL_THINGS_CLOCK_CABIN_H;
	const rgb lamp = { 255, 206, 96 }, glass = { 126, 160, 186 };
	/* Lit from dusk until late, one lamp left on through the night */
	const bool window = s->stars > .08f && (s->hour > 12 ? s->hour < 23.4f : s->hour > 5.2f), door = s->stars > .08f;

	for (int y = 0; y < PIXEL_THINGS_CLOCK_CABIN_H; y++)
		for (int x = 0; x < PIXEL_THINGS_CLOCK_CABIN_W; x++) {
			const char l = PIXEL_THINGS_CLOCK_CABIN[y][x];
			rgb c;

			if (!letter(l, &c)) continue;
			if (l == 'y') c = window ? lamp : lit(glass, s->light);
			else if (l == 'Y') c = door && !window && y < 11 ? mix(lamp, c, .3f) : lit(mix(c, (rgb){ 60, 36, 20 }, .45f), s->light);
			else if (l == 'b' && (y & 1)) c = lit(mix(c, (rgb){ 0, 0, 0 }, .12f), s->light);
			else if (l == 'B' && y > 1 && PIXEL_THINGS_CLOCK_CABIN[y - 1][x] == '.') c = lit(mix(c, (rgb){ 255, 255, 255 }, .22f), s->light);
			else c = lit(c, s->light);
			put(s, x0 + x, y0 + y, c);
		}
	/* The window's light on the grass, and round it */
	if (window)
		for (int y = -5; y <= 7; y++)
			for (int x = -7; x <= 7; x++) {
				const float d = sqrtf((float)(x * x + y * y * 2));

				if (d > 2 && (1 - d / 8) * .5f > weave(x0 + 5 + x, y0 + 10 + y)) over(s, x0 + 5 + x, y0 + 10 + y, lamp, .28f);
			}
	/* Smoke, a puff at a time, leaning with the wind */
	for (int i = 0; i < 4; i++) {
		const uint32_t t = (s->ms + (uint32_t)i * 1500u) % 6000u;
		const float up = (float)t / 6000;
		const int x = x0 + 13 + (int)(up * up * 9 + sinf((float)t / 700 + (float)i)), y = y0 - 1 - (int)(up * 17), r = up > .35f ? 1 : 0;
		const rgb c = mix(lit((rgb){ 236, 236, 236 }, s->light), s->mid, .3f);

		for (int dy = -r; dy <= r; dy++)
			for (int dx = -r; dx <= r; dx++)
				if (!(dx && dy)) over(s, x + dx, y + dy, c, (1 - up) * .7f);
	}
}

static void meadow(scene *s)
{
	static const rgb BLOOM[3] = { { 255, 236, 130 }, { 255, 150, 170 }, { 240, 240, 255 } };

	for (int x = 0; x < s->w; x++) {
		const int g0 = (int)grass_top(x, s->w, s->h);
		const float p = part((uint32_t)x, 71);

		/* Tufts along the edge, that lean when the wind comes by */
		if (p > .62f) {
			const float wind = sinf((float)s->ms / 1300 - (float)x / 13);
			const int lean = wind > .75f;

			put(s, x, g0 - 1, mix(s->grass, s->light, .2f));
			if (p > .84f) put(s, x + lean, g0 - 2, mix(s->grass, s->light, .3f));
		}
		if (p < .10f) {
			const int y = g0 + 3 + (int)(roll((uint32_t)x, 72) % 8);
			const rgb c = lit(BLOOM[roll((uint32_t)x, 73) % 3], s->light);

			put(s, x, y, c);
			put(s, x, y + 1, mix(s->grass, (rgb){ 0, 0, 0 }, .3f));
		}
	}
	/* Fireflies */
	if (s->stars > .5f)
		for (int i = 0; i < 9; i++) {
			const float t = (float)s->ms / 2600 + (float)i * 1.7f, glow = sinf(t * 1.9f + (float)i);
			const int x = (int)((.06f + .88f * part((uint32_t)i, 74)) * (float)s->w + 7 * sinf(t * .7f)), y = (int)((float)s->h * .87f - 9 * part((uint32_t)i, 75) + 3 * sinf(t));

			if (glow <= 0) continue;
			over(s, x, y, (rgb){ 226, 255, 120 }, glow);
			for (int k = 0; k < 4; k++) over(s, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), (rgb){ 190, 242, 60 }, glow * .3f);
		}
}

/* ---- Zyper ----------------------------------------------------------------- */

static void zyper(scene *s)
{
	uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS];
	const bool asleep = s->hour >= 21.5f || s->hour < 6.6f;
	const int cx = s->w * 27 / 100, ground = (int)grass_top(cx, s->w, s->h) + 3, x0 = cx - ZY_BODY_COLS / 2, y0 = ground - (ZY_BODY_ROWS - 1);
	const uint32_t beat = s->ms % 21000u, blink = s->ms % 4300u;
	zy_body_pose p = { .squash = 1 };
	/* He is what one looks at: tinted by the hour, and never as far as the land */
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, asleep ? .22f : .4f);

	if (asleep) {
		p.duck = 1;
		p.sleep = 1;
		p.curled = true;
		p.shut = true;
		p.breath = .5f - .5f * cosf((float)s->ms / 2400 * TAU);
	} else {
		/* He stands and looks out; now and then up at what flies, or he
		 * wags and pants, or barks up at nothing at all */
		p.gait = ZY_BODY_STAND;
		p.shut = blink < 130;
		p.wag = beat < 6000 ? 1 : 0;
		p.pant = beat < 6000 || s->hour > 11.5f ? 1 : 0;
		p.pitch = beat > 11000 && beat < 15500 ? .8f : 0;
		p.ear = beat > 11000 && beat < 11400 ? 1 : 0;
	}
	/* What he stands on is darker under him */
	for (int x = -13; x <= 13; x++)
		for (int y = 0; y < 2; y++)
			if (abs(x) + y * 4 <= 13) over(s, cx + x, ground - 1 + y, (rgb){ 0, 0, 0 }, .22f);
	zy_body(&p, s->ms, cells);
	zy_outline(&cells[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	for (int y = 0; y < ZY_BODY_ROWS; y++)
		for (int x = 0; x < ZY_BODY_COLS; x++)
			if (cells[y][x]) put(s, x0 + x, y0 + y, lit(of(zy_rgb[cells[y][x]]), light));
	if (asleep)
		for (int i = 0; i < ZY_ZEES; i++) {
			uint8_t z[ZY_ZEE_MAX][ZY_ZEE_MAX];
			int zw, zh, dx, dy, col, row;
			const float a = zy_zee_at(i, s->ms, &dx, &dy);

			if (a <= 0) continue;
			zy_zee(i, z, &zw, &zh);
			zy_body_zee_cell(&col, &row);
			for (int y = 0; y < zh; y++)
				for (int x = 0; x < zw; x++)
					if (z[y][x]) over(s, x0 + col + dx + x, y0 + row - dy - zh + y, of(zy_rgb[z[y][x]]), a);
		}
}

/* ---- the time --------------------------------------------------------------- */

#define DIGIT_W PIXEL_GLYPHS_CLOCK_0_W
#define DIGIT_H PIXEL_GLYPHS_CLOCK_0_H
#define COLON_W PIXEL_GLYPHS_CLOCK_COLON_W
/* Between two digits, and either side of the colon, at the size they are drawn */
#define DIGIT_AIR 4
#define COLON_AIR 5

int clockscene_words_row(int h)
{
	return h * 11 / 100 + 2 * DIGIT_H + 4;
}

uint32_t clockscene_words_ink(const struct tm *tm)
{
	scene s = { .hour = (float)tm->tm_hour + (float)tm->tm_min / 60 };

	hour_colors(&s);
	{
		/* Dark on a day's sky and light on a night's: the one of the two
		 * that stands out more there */
		const rgb there = sky_at(&s, (float)(clockscene_words_row(CLOCKSCENE_ROWS) + 4) / (float)SKY_FOOT(CLOCKSCENE_ROWS));
		const rgb dark = mix((rgb){ 14, 18, 34 }, s.top, .16f), white = mix((rgb){ 255, 255, 255 }, s.light, .25f);

		return pack(bright(there) > .18f ? dark : white) & 0xFFFFFF;
	}
}

static bool cell(const char *const *rows, int w, int x, int y)
{
	return x >= 0 && y >= 0 && x < w && y < DIGIT_H && rows[y][x] == 'X';
}

/* A digit at twice its size with its corners rounded at the scene's own
 * cells: each cell is four, one of them the neighbors' where two that meet
 * at that corner agree and the others do not */
static bool twice(const char *const *rows, int w, int x, int y)
{
	const int cx = x >> 1, cy = y >> 1;
	const bool p = cell(rows, w, cx, cy), a = cell(rows, w, cx, cy - 1), b = cell(rows, w, cx + 1, cy), c = cell(rows, w, cx - 1, cy), d = cell(rows, w, cx, cy + 1);

	if (!(y & 1) && !(x & 1)) return c == a && c != d && a != b ? a : p;
	if (!(y & 1)) return a == b && a != c && b != d ? b : p;
	if (!(x & 1)) return d == c && d != b && c != a ? c : p;
	return b == d && b != a && d != c ? d : p;
}

static void glyph(scene *s, const char *const *rows, int w, int x0, int y0, int pass)
{
	const rgb face = mix((rgb){ 255, 255, 255 }, s->light, .16f + .30f * s->stars), foot = mix(face, s->low, .34f), edge = mix((rgb){ 17, 19, 28 }, s->top, .18f);

	for (int y = -1; y <= 2 * DIGIT_H; y++)
		for (int x = -1; x <= 2 * w; x++) {
			const bool on = x >= 0 && y >= 0 && x < 2 * w && y < 2 * DIGIT_H && twice(rows, w, x, y);

			if (pass == 0) {
				/* Its shade on the sky, two cells down */
				if (on) over(s, x0 + x + 1, y0 + y + 3, (rgb){ 8, 10, 22 }, .30f);
			} else if (pass == 1) {
				bool near = false;

				for (int dy = -1; dy <= 1 && !near; dy++)
					for (int dx = -1; dx <= 1 && !near; dx++) {
						const int nx = x + dx, ny = y + dy;

						near = nx >= 0 && ny >= 0 && nx < 2 * w && ny < 2 * DIGIT_H && twice(rows, w, nx, ny);
					}
				if (near && !on) put(s, x0 + x, y0 + y, edge);
			} else if (on) {
				const float t = (float)y / (2 * DIGIT_H);

				/* A light along the top of each stroke, and woven to its foot's color */
				put(s, x0 + x, y0 + y, !twice(rows, w, x, y - 1) || y == 0 ? mix((rgb){ 255, 255, 255 }, s->light, .22f * s->stars) : (t - .35f) * 1.25f > weave(x0 + x, y0 + y) ? foot : face);
			}
		}
}

static void digits(scene *s, const struct tm *tm, bool h24)
{
	static const char *const *const D[10] = { PIXEL_GLYPHS_CLOCK_0, PIXEL_GLYPHS_CLOCK_1, PIXEL_GLYPHS_CLOCK_2, PIXEL_GLYPHS_CLOCK_3, PIXEL_GLYPHS_CLOCK_4,
	                                          PIXEL_GLYPHS_CLOCK_5, PIXEL_GLYPHS_CLOCK_6, PIXEL_GLYPHS_CLOCK_7, PIXEL_GLYPHS_CLOCK_8, PIXEL_GLYPHS_CLOCK_9 };
	const int hh = h24 ? tm->tm_hour : (tm->tm_hour + 11) % 12 + 1, two = h24 || hh > 9;
	const int full = 2 * DIGIT_W, total = (two ? 4 : 3) * full + 2 * COLON_W + (two ? 2 : 1) * DIGIT_AIR + 2 * COLON_AIR;
	const int y = s->h * 11 / 100;

	/* The sun and the moon pass behind the time, and go dim as they come to
	 * it: a digit's open part is the sky's, never the moon's */
	for (int cy = y - 6; cy < y + 2 * DIGIT_H + 6; cy++)
		for (int cx = (s->w - total) / 2 - 6; cx < (s->w + total) / 2 + 6; cx++) {
			const int ox = abs(2 * cx - s->w) / 2 - total / 2, oy = cy < y ? y - cy : cy - (y + 2 * DIGIT_H - 1), off = ox > oy ? ox : oy;

			if (cx >= 0 && cx < s->w && cy >= s->h * 9 / 100 && cy < s->h) over(s, cx, cy, sky_cell(s, cx, cy), .88f * (off <= 0 ? 1 : 1 - (float)off / 6));
		}
	for (int pass = 0; pass < 3; pass++) {
		int x = (s->w - total) / 2;

		if (two) {
			glyph(s, D[hh / 10], DIGIT_W, x, y, pass);
			x += full + DIGIT_AIR;
		}
		glyph(s, D[hh % 10], DIGIT_W, x, y, pass);
		x += full + COLON_AIR;
		/* A beat a second, as a clock's */
		if (tm->tm_sec % 2 == 0) glyph(s, PIXEL_GLYPHS_CLOCK_COLON, COLON_W, x, y, pass);
		x += 2 * COLON_W + COLON_AIR;
		glyph(s, D[tm->tm_min / 10], DIGIT_W, x, y, pass);
		x += full + DIGIT_AIR;
		glyph(s, D[tm->tm_min % 10], DIGIT_W, x, y, pass);
	}
}

void clockscene_draw(uint32_t *px, int w, int h, const struct tm *tm, bool h24, uint32_t ms)
{
	scene s = { .px = px, .w = w, .h = h, .ms = ms, .hour = (float)tm->tm_hour + (float)tm->tm_min / 60 + (float)tm->tm_sec / 3600 };

	hour_colors(&s);
	sky(&s);
	stars(&s);
	moon(&s, clockscene_moon(tm));
	sun(&s);
	clouds(&s);
	birds(&s);
	land(&s);
	woods(&s);
	cabin(&s);
	/* The grass again over the woods' feet is not needed: they stand on the
	 * hill, behind it */
	meadow(&s);
	zyper(&s);
	digits(&s, tm, h24);
}
