/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock screensaver's picture. See src/clockscene.h. */
#include "clockscene.h"

#include "clockscene_in.h"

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
rgb clockscene_sky_cell(const scene *s, int x, int y)
{
	const int bands = 16;
	float t = (float)y / (float)SKY_FOOT(s->h) * (float)bands, k = floorf(t);

	if ((t - k - .5f) * 2.4f + .5f > weave(x, y)) k++;
	return sky_at(s, k > (float)bands ? 1 : k / (float)bands);
}

static void sky(scene *s)
{
	for (int y = 0; y < s->h; y++)
		for (int x = 0; x < s->w; x++) put(s, x, y, clockscene_sky_cell(s, x, y));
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
	/* The Southern Cross, where it is seen */
	if (s->now->south) {
		static const signed char CROSS[5][2] = { { 0, -6 }, { 1, 6 }, { -4, -1 }, { 4, 0 }, { 2, 2 } };

		for (int i = 0; i < 5; i++) {
			const int x = s->w * 90 / 100 + CROSS[i][0], y = s->h * 46 / 100 + CROSS[i][1];

			over(s, x, y, white, s->stars * (i == 4 ? .5f : 1));
			for (int k = 0; k < 4 && i < 4; k++) over(s, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), cool, s->stars * .3f);
		}
	}
	/* Now and then one falls */
	{
		const uint32_t every = s->sky & SKY_METEORS ? 2900u : 23000u, turn = s->ms / every, t = s->ms % every;

		if (t < 700 && s->stars > .6f && s->much < .3f) {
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
				/* Behind the weather it is only a paler place in the cloud */
				if (s->wx != WX_CLEAR && s->wx != WX_RAINBOW && s->wx != WX_FOG && d <= (float)ring && cx + x >= 0 && cx + x < s->w && cy + y >= 0 && cy + y < s->h)
					over(s, cx + x, cy + y, clockscene_sky_cell(s, cx + x, cy + y), .86f * s->much);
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
				const float sx = s->now->south ? (float)-x : (float)x;   /* the south sees it the other way round */
				const bool on = age < .5f ? sx >= edge : sx <= -edge;
				rgb c = face;

				for (size_t k = 0; k < sizeof SPOT / sizeof *SPOT; k++)
					if ((x - SPOT[k][0]) * (x - SPOT[k][0]) + (y - SPOT[k][1]) * (y - SPOT[k][1]) <= SPOT[k][2] * SPOT[k][2]) c = spot;
				if (s->sky & SKY_BLOOD) c = mix(c, INK(MOON_RED), .82f);
				if (on) over(s, cx + x, cy + y, c, .35f + .65f * s->stars);
				else over(s, cx + x, cy + y, (rgb){ 60, 68, 110 }, .30f * s->stars);
			} else if ((1 - (d - (float)r) / 8) * .5f * full > weave(cx + x, cy + y)) {
				over(s, cx + x, cy + y, s->sky & SKY_BLOOD ? INK(MOON_RED_GLOW) : face, .16f * s->stars);
			}
		}
}

/* ---- sprites -------------------------------------------------------------- */

static void clouds(scene *s)
{
	static const struct { const char *const *rows; int w, h; } KIND[3] = {
		{ PIXEL_THINGS_CLOCK_CLOUD_A, PIXEL_THINGS_CLOCK_CLOUD_A_W, PIXEL_THINGS_CLOCK_CLOUD_A_H },
		{ PIXEL_THINGS_CLOCK_CLOUD_B, PIXEL_THINGS_CLOCK_CLOUD_B_W, PIXEL_THINGS_CLOCK_CLOUD_B_H },
		{ PIXEL_THINGS_CLOCK_CLOUD_C, PIXEL_THINGS_CLOCK_CLOUD_C_W, PIXEL_THINGS_CLOCK_CLOUD_C_H },
	};
	const bool grey = s->wx == WX_CLOUD || s->wx == WX_RAIN || s->wx == WX_STORM || s->wx == WX_SNOW;
	const int base = 3 + s->w / 60, n = base + (grey ? (int)lroundf((float)base * 2 * s->much) : 0), room = s->w + 60;
	const rgb keep = s->light;

	if (grey) s->light = mix(s->light, (rgb){ s->light.r * 6 / 10, s->light.g * 6 / 10, s->light.b * 68 / 100 }, s->much);
	for (int i = 0; i < n; i++) {
		/* Over the digits or under them, never behind: the time stays plain */
		const int k = i % 3, y = i % 2 ? s->h * 49 / 100 + (int)(part((uint32_t)i, 31) * (float)s->h * .06f) : 1 + (int)(part((uint32_t)i, 31) * (float)s->h * .04f);
		/* A cell every one to two seconds, the lower the slower */
		const float cells = (float)s->ms / (900 + 14 * (float)y);
		const int x = (int)(((long)(part((uint32_t)i, 32) * (float)room) + (long)cells) % room) - 30;

		/* One in a while comes out in the shape of a bone, for as long as it takes to go by */
		if (i == 1 && (s->sky & SKY_BONECLOUD)) {
			sprite(s, PIXEL_THINGS_CLOCK_CLOUD_BONE, PIXEL_THINGS_CLOCK_CLOUD_BONE_W, PIXEL_THINGS_CLOCK_CLOUD_BONE_H, x, y, .95f - .5f * s->stars);
			continue;
		}
		sprite(s, KIND[k].rows, KIND[k].w, KIND[k].h, x, y, .92f - .5f * s->stars);
	}
	s->light = keep;
}

/* Where the bone cloud is (clockzyper looks up at it): its middle, or -1000 */
int clockscene_bonecloud_x(const scene *s)
{
	const int room = s->w + 60, y = s->h * 49 / 100 + (int)(part(1u, 31) * (float)s->h * .06f);
	const float cells = (float)s->ms / (900 + 14 * (float)y);

	if (!(s->sky & SKY_BONECLOUD)) return -1000;
	return (int)(((long)(part(1u, 32) * (float)room) + (long)cells) % room) - 30 + PIXEL_THINGS_CLOCK_CLOUD_BONE_W / 2;
}

static void birds(scene *s)
{
	const uint32_t turn = s->ms / 34000u, t = s->ms % 34000u;
	const float day = 1 - s->stars * 2;
	const int x0 = (int)(t / 130u) - 14, y0 = s->h * 53 / 100 + (int)(part(turn, 41) * 5);

	if (day <= 0 || x0 > s->w + 14 || ((s->wx == WX_RAIN || s->wx == WX_STORM) && s->much > .4f)) return;
	for (int i = 0; i < 4; i++) {
		const int x = x0 - i * 7 + (i & 1), y = y0 + (i == 0 ? 0 : i * 2 - 3) + (int)lroundf(sinf((float)t / 900 + (float)i));
		const bool up = (s->ms / 180u + (uint32_t)i) & 1;
		/* Parakeets, green and loud, over Maringa */
		const rgb c = lit(s->now->south ? (rgb){ 60, 150, 62 } : (rgb){ 52, 60, 84 }, s->light);

		over(s, x, y, c, .85f * day);
		over(s, x - 1, y - up, c, .85f * day);
		over(s, x + 1, y - up, c, .85f * day);
		over(s, x - 2, y - up + !up, c, .6f * day);
		over(s, x + 2, y - up + !up, c, .6f * day);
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

uint32_t clockscene_words_ink(const clockscene_now *now)
{
	const struct tm *tm = &now->tm;
	scene s = { .w = 160, .h = CLOCKSCENE_ROWS, .ms = now->ms, .now = now, .hour = (float)tm->tm_hour + (float)tm->tm_min / 60, .glint = -1, .flash = -1 };

	hour_colors(&s);
	/* The sky as the weather has it: grey under rain is neither a day's sky nor a night's */
	clockmore_setup(&s);
	{
		/* Dark on a day's sky and light on a night's: the one of the two
		 * that stands out more there */
		const rgb there = sky_at(&s, (float)(clockscene_words_row(CLOCKSCENE_ROWS) + 4) / (float)SKY_FOOT(CLOCKSCENE_ROWS));
		const rgb dark = mix((rgb){ 14, 18, 34 }, s.top, .16f), white = mix((rgb){ 255, 255, 255 }, s.light, .25f);
		const float sky = bright(there) + .05f, on_dark = (sky) / (bright(dark) + .05f), on_white = (bright(white) + .05f) / sky;

		return pack(on_dark > on_white ? dark : white) & 0xFFFFFF;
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
				if (s->glint >= 0 && fabsf((float)(x0 + x) + (float)y * .5f - s->glint) < 3) put(s, x0 + x, y0 + y, s->stars > .3f ? (rgb){ 255, 255, 255 } : INK(SPARK));
				else put(s, x0 + x, y0 + y, !twice(rows, w, x, y - 1) || y == 0 ? mix((rgb){ 255, 255, 255 }, s->light, .22f * s->stars) : (t - .35f) * 1.25f > weave(x0 + x, y0 + y) ? foot : face);
			}
		}
}

/* How wide the time is, with two digits for its hour or one */
static int digits_wide(bool two)
{
	return (two ? 4 : 3) * 2 * DIGIT_W + 2 * COLON_W + (two ? 2 : 1) * DIGIT_AIR + 2 * COLON_AIR;
}

/* The sky where the time will be, before anything that may pass behind it */
static void digits_ground(scene *s, bool two)
{
	const int total = digits_wide(two), y = s->h * 11 / 100;

	/* The sun and the moon pass behind the time, and go dim as they come to
	 * it: a digit's open part is the sky's, never the moon's */
	for (int cy = y - 6; cy < y + 2 * DIGIT_H + 6; cy++)
		for (int cx = (s->w - total) / 2 - 6; cx < (s->w + total) / 2 + 6; cx++) {
			const int ox = abs(2 * cx - s->w) / 2 - total / 2, oy = cy < y ? y - cy : cy - (y + 2 * DIGIT_H - 1), off = ox > oy ? ox : oy;

			if (cx >= 0 && cx < s->w && cy >= s->h * 9 / 100 && cy < s->h) over(s, cx, cy, clockscene_sky_cell(s, cx, cy), .88f * (off <= 0 ? 1 : 1 - (float)off / 6));
		}
}

static bool two_digits(const scene *s)
{
	return s->now->h24 || (s->now->tm.tm_hour + 11) % 12 + 1 > 9;
}

int clockscene_digit_y(const scene *s) { return s->h * 11 / 100; }

int clockscene_digit_x(const scene *s, int i)
{
	const bool two = two_digits(s);
	const int full = 2 * DIGIT_W;
	int x = (s->w - digits_wide(two)) / 2;

	if (i == 0) return two ? x + full / 2 : -1;
	if (two) x += full + DIGIT_AIR;
	if (i == 1) return x + full / 2;
	x += full + COLON_AIR;
	if (i == 2) return x + COLON_W;
	x += 2 * COLON_W + COLON_AIR;
	if (i == 3) return x + full / 2;
	return x + full + DIGIT_AIR + full / 2;
}

static void digits(scene *s, const struct tm *tm, bool h24)
{
	static const char *const *const D[10] = { PIXEL_GLYPHS_CLOCK_0, PIXEL_GLYPHS_CLOCK_1, PIXEL_GLYPHS_CLOCK_2, PIXEL_GLYPHS_CLOCK_3, PIXEL_GLYPHS_CLOCK_4,
	                                          PIXEL_GLYPHS_CLOCK_5, PIXEL_GLYPHS_CLOCK_6, PIXEL_GLYPHS_CLOCK_7, PIXEL_GLYPHS_CLOCK_8, PIXEL_GLYPHS_CLOCK_9 };
	const int hh = h24 ? tm->tm_hour : (tm->tm_hour + 11) % 12 + 1, two = h24 || hh > 9;
	const int full = 2 * DIGIT_W, total = digits_wide(two), y = s->h * 11 / 100;

	for (int pass = 0; pass < 3; pass++) {
		int x = (s->w - total) / 2;

		if (two) {
			glyph(s, D[hh / 10], DIGIT_W, x, y - s->lift[0], pass);
			x += full + DIGIT_AIR;
		}
		glyph(s, D[hh % 10], DIGIT_W, x, y - s->lift[1], pass);
		x += full + COLON_AIR;
		/* A beat a second, as a clock's */
		if (tm->tm_sec % 2 == 0) glyph(s, PIXEL_GLYPHS_CLOCK_COLON, COLON_W, x, y - s->lift[2], pass);
		x += 2 * COLON_W + COLON_AIR;
		glyph(s, D[tm->tm_min / 10], DIGIT_W, x, y - s->lift[3], pass);
		x += full + DIGIT_AIR;
		glyph(s, D[tm->tm_min % 10], DIGIT_W, x, y - s->lift[4], pass);
	}
}

void clockscene_draw(uint32_t *px, int w, int h, const clockscene_now *now)
{
	const struct tm *tm = &now->tm;
	scene s = { .px = px, .w = w, .h = h, .ms = now->ms, .now = now,
	            .hour = (float)tm->tm_hour + (float)tm->tm_min / 60 + (float)tm->tm_sec / 3600 };

	hour_colors(&s);
	s.glint = -1;
	s.flash = -1;
	clockmore_setup(&s);
	sky(&s);
	stars(&s);
	clockmore_sky(&s);
	moon(&s, clockscene_moon(tm));
	sun(&s);
	digits_ground(&s, now->h24 || (tm->tm_hour + 11) % 12 + 1 > 9);
	clockmore_back(&s);
	clouds(&s);
	birds(&s);
	clockplace_draw(&s);
	clockmore_land(&s);
	clockzyper_draw(&s);
	clockmore_front(&s);
	digits(&s, tm, now->h24);
}
