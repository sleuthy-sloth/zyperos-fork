/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock screensaver's picture (src/clockscene.h), cell for cell:
 *
 *   - the same time and the same ms are the same picture;
 *   - every size it is asked for, a sliver and the most, at every hour, stays
 *     in its own memory (built with the address sanitizer) and is whole;
 *   - each minute has its own digits, 12 hours and 24 theirs, and the colon
 *     beats once a second;
 *   - the day's words are read on the sky they are over, all day long;
 *   - Zyper is up by day and asleep by night;
 *   - each thing he gets up to, every 50 ms of it, begins and ends where he
 *     stands or sleeps with nothing of him jumping, all of them before one
 *     comes again in every place, season and hour, and moves the time's
 *     digits only where it is meant to;
 *   - a minute of its own (12:34, 11:11) has its scene on the wall's clock,
 *     and no other begins in it; midnight's digits come down;
 *   - each half of the world has its own seasons, the weather is the date's
 *     and never snow in Maringa, fog only at dawn, a rainbow only after rain;
 *   - each day of its own is on its date, Easter on Easter;
 *   - the moon is red in the minutes of a total eclipse, for the whole world
 *     at once, and what is rare is as rare as it says;
 *   - the south has its own place, moon and stars, by the time zone;
 *   - the moon is new and full on the days it was.
 *
 *     make check-clockscene */
#include "clockscene.h"
#include "clockscene_in.h"
#include "hemisphere.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed, passed;

static void ok(bool good, const char *what, int a, int b)
{
	if (good) {
		passed++;
		return;
	}
	failed++;
	fprintf(stderr, "check-clockscene: %s (%d, %d)\n", what, a, b);
}

static struct tm hm(int h, int m, int s)
{
	return (struct tm){ .tm_year = 126, .tm_mon = 11, .tm_mday = 22, .tm_wday = 2, .tm_hour = h, .tm_min = m, .tm_sec = s };
}

static bool g_south;

static struct tm on(int y, int m, int d, int h, int min, int s)
{
	return (struct tm){ .tm_year = y - 1900, .tm_mon = m - 1, .tm_mday = d, .tm_hour = h, .tm_min = min, .tm_sec = s };
}

static clockscene_now now_at(struct tm tm, bool h24, uint32_t ms)
{
	return (clockscene_now){ .tm = tm, .h24 = h24, .south = g_south, .ms = ms };
}

static int egg_at(struct tm tm, uint32_t ms, uint32_t *t)
{
	const clockscene_now n = now_at(tm, true, ms);

	return clockscene_egg(&n, t);
}

/* What the place is then: its season, weather, day and sky, as the picture is told them */
static scene told(struct tm tm, uint32_t ms)
{
	static clockscene_now n;
	scene s = { .w = 160, .h = 120, .ms = ms, .now = &n, .hour = (float)tm.tm_hour + (float)tm.tm_min / 60 };

	n = now_at(tm, true, ms);
	s.stars = tm.tm_hour >= 21 || tm.tm_hour < 5 ? 1 : 0;
	s.flash = -1;
	clockmore_setup(&s);
	return s;
}

/* How many cells differ between two pictures where he stands or sleeps: the 61 cells about his place, from
 * over his head to under his paws */
static int him_moved(const uint32_t *a, const uint32_t *b, int w)
{
	int n = 0;

	for (int y = 70; y < 113; y++)
		for (int x = w * 27 / 100 - 30; x <= w * 27 / 100 + 30; x++) n += a[y * w + x] != b[y * w + x];
	return n;
}

static uint32_t *draw(int w, int h, struct tm tm, bool h24, uint32_t ms);

/* The most of his place that changes from one picture to the next, 50 ms on, over sixteen of them from `ms`
 * with nothing on: his breath, his tail, his z's, rain, a firefly */
static int quiet_most(int w, int h, struct tm tm, uint32_t ms)
{
	uint32_t *was = draw(w, h, tm, true, ms);
	int most = 0;

	for (int k = 1; k <= 16; k++) {
		uint32_t *is = draw(w, h, tm, true, ms + (uint32_t)k * 50);
		const int moved = him_moved(was, is, w);

		if (moved > most) most = moved;
		free(was);
		was = is;
	}
	free(was);
	return most;
}

static uint32_t *draw(int w, int h, struct tm tm, bool h24, uint32_t ms)
{
	const clockscene_now n = { .tm = tm, .h24 = h24, .south = g_south, .ms = ms };
	uint32_t *px = calloc((size_t)w * (size_t)h, sizeof *px);

	if (!px) exit(2);
	clockscene_draw(px, w, h, &n);
	return px;
}

static bool same(const uint32_t *a, const uint32_t *b, int w, int y0, int y1)
{
	return !memcmp(a + y0 * w, b + y0 * w, (size_t)(y1 - y0) * (size_t)w * sizeof *a);
}

/* A picture at a moment of the wall clock: `sub` ms into its second */
static uint32_t *draw_sub(int w, int h, struct tm tm, int sub, uint32_t ms)
{
	const clockscene_now n = { .tm = tm, .h24 = true, .south = g_south, .ms = ms, .sub = (uint16_t)sub };
	uint32_t *px = calloc((size_t)w * (size_t)h, sizeof *px);

	if (!px) exit(2);
	clockscene_draw(px, w, h, &n);
	return px;
}

/* How many cells of a box differ between two pictures */
static int box_moved(const uint32_t *a, const uint32_t *b, int w, int x0, int x1, int y0, int y1)
{
	int n = 0;

	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++) n += a[y * w + x] != b[y * w + x];
	return n;
}

/* How many cells of a box are a gold coat's: his friend's, and nothing else's on that grass */
static int gold(const uint32_t *px, int w, int x0, int x1, int y0, int y1)
{
	int n = 0;

	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++) {
			const int r = (int)(px[y * w + x] >> 16 & 255), g = (int)(px[y * w + x] >> 8 & 255), b = (int)(px[y * w + x] & 255);

			n += r > 150 && r > g + 40 && g > b + 40;
		}
	return n;
}

#define VISITS (1ul << PIXEL_CLOCK_SCENE_FRIENDPLAY | 1ul << PIXEL_CLOCK_SCENE_FRIENDREST | 1ul << PIXEL_CLOCK_SCENE_FRIENDNIGHT)

static double lum(uint32_t c)
{
	double v[3] = { (c >> 16 & 255) / 255.0, (c >> 8 & 255) / 255.0, (c & 255) / 255.0 };

	for (int i = 0; i < 3; i++) v[i] = v[i] <= .03928 ? v[i] / 12.92 : pow((v[i] + .055) / 1.055, 2.4);
	return .2126 * v[0] + .7152 * v[1] + .0722 * v[2];
}

int main(void)
{
	static const int SIZE[][2] = { { 160, 120 }, { 214, 120 }, { 171, 128 }, { 120, 120 }, { 60, 120 }, { 1, 1 }, { 3, 200 }, { CLOCKSCENE_MOST, CLOCKSCENE_MOST } };
	const int W = 160, H = 120;

	for (size_t i = 0; i < 2 * sizeof SIZE / sizeof *SIZE; i++)
		for (int h = 0; h < 24; h += SIZE[i / 2][0] > 300 ? 6 : 1) {
			const int w = SIZE[i / 2][0], n = SIZE[i / 2][1];

			g_south = i & 1;

			uint32_t *a = draw(w, n, hm(h, h * 2 + 1, 0), h & 1, (uint32_t)h * 7919u), *b = draw(w, n, hm(h, h * 2 + 1, 0), h & 1, (uint32_t)h * 7919u);
			bool whole = true;

			for (int k = 0; k < w * n; k++) whole &= a[k] >> 24 == 255;
			ok(whole, "a cell not drawn", w, h);
			ok(same(a, b, w, 0, n), "the same time drawn two ways", w, h);
			free(a);
			free(b);
		}
	/* The clock that only goes up wraps after 49 days */
	free(draw(W, H, hm(12, 0, 0), true, UINT32_MAX));

	{
		uint32_t *was = draw(W, H, hm(23, 59, 0), true, 0);

		for (int m = 0; m < 24 * 60; m++) {
			uint32_t *is = draw(W, H, hm(m / 60, m % 60, 0), true, 0);

			ok(!same(was, is, W, 12, 50), "a minute with the digits of the one before", m / 60, m % 60);
			free(was);
			was = is;
		}
		free(was);
	}
	{
		uint32_t *a = draw(W, H, hm(15, 8, 0), true, 0), *b = draw(W, H, hm(15, 8, 0), false, 0), *c = draw(W, H, hm(15, 8, 1), true, 0);

		ok(!same(a, b, W, 12, 50), "15:08 the same in 12 hours", 15, 8);
		ok(!same(a, c, W, 12, 50), "the colon does not beat", 15, 8);
		free(a);
		free(b);
		free(c);
	}

	/* 3 to 1 is what words this large need (WCAG 1.4.3), with the shade
	 * under them the sky they are over counts for */
	for (int m = 0; m < 2 * 24 * 60; m += 10) {
		struct tm tm = hm(m / 60 % 24, m % 60, 0);

		g_south = m >= 24 * 60;

		uint32_t *a = draw(W, H, tm, true, 0);
		const clockscene_now told_now = now_at(tm, true, 0);
		const double ink = lum(clockscene_words_ink(&told_now)) + .05;
		double worst = 99;

		for (int y = clockscene_words_row(H); y < clockscene_words_row(H) + 7; y++)
			for (int x = W / 5; x < W * 4 / 5; x++) {
				const double sky = lum(a[y * W + x]) + .05, r = ink > sky ? ink / sky : sky / ink;

				if (r < worst) worst = r;
			}
		ok(worst >= 3, "the day's words not read on the sky, of 100", m, (int)(worst * 100));
		free(a);
	}

	{
		/* Standing he is twice as high as he is curled: at his head's height
		 * by night there is only what is behind him, which does not change
		 * with a breath */
		uint32_t *day = draw(W, H, hm(12, 0, 0), true, 0), *day2 = draw(W, H, hm(12, 0, 0), true, 13000);
		uint32_t *night = draw(W, H, hm(3, 0, 0), true, 0), *night2 = draw(W, H, hm(3, 0, 0), true, 1200);

		ok(!same(day, day2, W, 75, 95), "Zyper still by day", 12, 0);
		ok(!same(night, night2, W, 92, 110), "Zyper does not breathe by night", 3, 0);
		free(day);
		free(day2);
		free(night);
		free(night2);
	}
	/* What he gets up to: in both places, by day and by night, in every season, on the days with a scene
	 * of their own */
	{
		static const struct { int y, m, d, h, min; } WHEN[] = { { 2026, 6, 14, 12, 30 }, { 2026, 6, 14, 23, 10 }, { 2026, 1, 14, 12, 30 }, { 2026, 10, 14, 15, 30 },
		                                                        { 2026, 4, 5, 10, 30 }, { 2026, 10, 31, 15, 30 }, { 2026, 12, 10, 9, 30 }, { 2026, 5, 23, 12, 30 } };
		/* The ones that move a digit: his flight, his jumps at them, the birds on them. (The football knocks
		 * the colon, whose foot is not on the row this reads.) */
		const unsigned long lifts = 1ul << PIXEL_CLOCK_SCENE_FLY | 1ul << PIXEL_CLOCK_SCENE_BUMP | 1ul << PIXEL_CLOCK_SCENE_PERCH | 1ul << PIXEL_CLOCK_SCENE_OWL;
		unsigned long played = 0;
		int worst = 0;

		for (size_t w = 0; w < 2 * sizeof WHEN / sizeof *WHEN; w++) {
			const struct tm tm = on(WHEN[w / 2].y, WHEN[w / 2].m, WHEN[w / 2].d, WHEN[w / 2].h, WHEN[w / 2].min, 40);
			const bool night = WHEN[w / 2].h >= 22;
			unsigned long round = 0, next = 0;
			uint32_t t = 0;
			int n = 0;

			g_south = w & 1;
			/* A round is as many turns as it takes for one to come again */
			for (; n <= CLOCKSCENE_EGGS; n++) {
				const int which = egg_at(tm, (uint32_t)n * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT, &t);

				ok(which >= 0 && t == 0, "nothing on where one begins", (int)w, n);
				if (which < 0 || round & 1ul << which) break;
				round |= 1ul << which;
			}
			/* (His friend's day has the two things they do, and no other) */
			ok(n >= (WHEN[w / 2].m == 5 && WHEN[w / 2].d == 23 ? 2 : 3) && n < CLOCKSCENE_EGGS, "a round of too few, or of all there are", (int)w, n);
			for (int k = n; k < 2 * n; k++) {
				const int which = egg_at(tm, (uint32_t)k * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT, &t);

				ok(which >= 0 && !(next & 1ul << which), "one comes twice before all have", (int)w, k);
				if (which >= 0) next |= 1ul << which;
			}
			ok(round == next, "the next round is not of the same ones", (int)w, n);
			for (int k = 0; k < n; k++) {
				const uint32_t from = (uint32_t)k * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT;
				const int which = egg_at(tm, from, &t);
				clockscene_now before = now_at(tm, true, from - 1), there = now_at(tm, true, from);
				uint32_t ms, foot[160];
				int lifted = 0, feet = 0;
				uint32_t *was, *quiet;

				/* Each is looked at once, in the first place and hour that has it */
				if (which < 0 || played & 1ul << which) continue;
				played |= 1ul << which;
				ok(clockscene_egg(&before, &t) < 0 && clockscene_frame_ms(&before) == CLOCKSCENE_FRAME_MS && clockscene_frame_ms(&there) == CLOCKSCENE_BUSY_MS, "one on before its time", which, k);
				/* Its first picture is the quiet one's of the moment before, but for what the place itself
				 * moves there in as long (rain, a firefly, his own breath): nothing of him jumps */
				quiet = draw(W, H, tm, true, from - 50);
				was = draw(W, H, tm, true, from);
				{
					const int moved = him_moved(quiet, was, W) - quiet_most(W, H, tm, from - 850);

					if (moved > worst) worst = moved;
					ok(moved < 20, "he jumps as one begins", which, moved);
				}
				free(quiet);
				memcpy(foot, was + 45 * W, sizeof foot);
				for (int x = 0; x < W; x++) feet += lum(foot[x]) > .8;
				ok(night || feet > 30, "no foot of a digit where this looks", which, feet);
				for (ms = 50; egg_at(tm, from + ms, &t) == which; ms += 50) {
					uint32_t *is = draw(W, H, tm, true, from + ms);
					int moved = 0;

					/* From one frame to the next the whole picture never jumps */
					for (int c = 0; c < W * H; c++) moved += is[c] != was[c];
					ok(moved < W * H * 45 / 100, "a jump in the middle of one", which, (int)ms);
					/* The digits' foot, in front of all that passes: gone from its place only when the digit is */
					for (int x = 0; x < W; x++) lifted += lum(foot[x]) > .8 && is[45 * W + x] != foot[x];
					free(was);
					was = is;
				}
				/* ...and its last picture is the quiet one's of the moment after */
				quiet = draw(W, H, tm, true, from + ms);
				{
					const int moved = him_moved(was, quiet, W) - quiet_most(W, H, tm, from + ms);

					if (moved > worst) worst = moved;
					ok(moved < 20, "he jumps as one ends", which, moved);
				}
				free(quiet);
				free(was);
				ok(ms == clockscene_egg_ms(which) && ms > 8000 && from + ms < (uint32_t)(k + 1) * CLOCKSCENE_TURN_MS - 8000, "one too short, or up to the next", which, (int)ms);
				ok(night || (lifted > 0) == !!(lifts & 1ul << which), "the time moved, or not where it is meant to", which, lifted);
			}
		}
		/* All of them but the two that are a minute's own, and the three of his friend's visit */
		ok(played == ((1ul << CLOCKSCENE_EGGS) - 1 & ~(1ul << PIXEL_CLOCK_SCENE_WAVE | 1ul << PIXEL_CLOCK_SCENE_WISH | VISITS)), "a scene that never plays", (int)(played >> 16), (int)(played & 0xFFFF));
		printf("check-clockscene: as a scene begins or ends, the most of his place that moves beyond what it moves by itself: %d cells\n", worst);
	}
	/* A minute of its own */
	{
		uint32_t t = 0;
		clockscene_now n;

		g_south = false;
		ok(egg_at(on(2026, 6, 14, 12, 34, 20), 60000, &t) == PIXEL_CLOCK_SCENE_WAVE && t == 0, "12:34 has no wave", 12, 34);
		ok(egg_at(on(2026, 6, 14, 12, 34, 19), 60000, &t) < 0, "12:34's wave before its time", 12, 34);
		ok(egg_at(on(2026, 6, 14, 23, 45, 22), 60000, &t) == PIXEL_CLOCK_SCENE_WAVE && t == 2000, "23:45 has no wave", 23, 45);
		ok(egg_at(on(2026, 6, 14, 11, 11, 21), 60000, &t) == PIXEL_CLOCK_SCENE_WISH, "11:11 has no wish", 11, 11);
		ok(egg_at(on(2026, 6, 14, 22, 22, 21), 60000, &t) == PIXEL_CLOCK_SCENE_WISH, "22:22 has no wish", 22, 22);
		ok(egg_at(on(2026, 6, 14, 13, 23, 21), 40000, &t) < 0, "13:23 is in a row", 13, 23);
		ok(egg_at(on(2026, 6, 14, 0, 0, 21), 40000, &t) < 0, "00:00 is a wish", 0, 0);
		/* 1:23 by a clock of twelve hours */
		n = now_at(on(2026, 6, 14, 13, 23, 21), false, 60000);
		ok(clockscene_egg(&n, &t) == PIXEL_CLOCK_SCENE_WAVE, "1:23 has no wave on a clock of twelve hours", 13, 23);
		/* One of the turn's that began a second ago, in that minute, waits; one that began in the minute before plays on */
		ok(egg_at(on(2026, 6, 14, 12, 34, 40), CLOCKSCENE_EGG_AT + 1000, &t) < 0, "a scene begins in 12:34", 12, 34);
		ok(egg_at(on(2026, 6, 14, 12, 34, 5), CLOCKSCENE_EGG_AT + 8000, &t) >= 0, "a scene from 12:33 is cut at 12:34", 12, 34);
		ok(egg_at(on(2026, 6, 14, 12, 35, 40), CLOCKSCENE_EGG_AT + 1000, &t) >= 0, "12:35 has nothing", 12, 35);
		{
			/* The wave moves the time; midnight's digits are up out of their place as it comes */
			uint32_t *a = draw(W, H, on(2026, 6, 14, 12, 34, 19), true, 60000), *b;
			clockscene_now mid = now_at(on(2026, 6, 15, 0, 0, 0), true, 60000);
			uint32_t *c = calloc((size_t)W * H, sizeof *c), *d = draw(W, H, on(2026, 6, 15, 0, 0, 4), true, 60000);

			n = now_at(on(2026, 6, 14, 12, 34, 20), true, 60000);
			n.sub = 500;
			b = calloc((size_t)W * H, sizeof *b);
			clockscene_draw(b, W, H, &n);
			ok(!same(a, b, W, 44, 48), "12:34's wave leaves the digits where they were", 12, 34);
			mid.sub = 100;
			clockscene_draw(c, W, H, &mid);
			ok(!same(c, d, W, 30, 48), "midnight's digits are in their places at once", 0, 0);
			free(a);
			free(b);
			free(c);
			free(d);
		}
	}
	/* The seasons, the weather, the days and the sky */
	{
		static const int EASTER[][3] = { { 2026, 4, 5 }, { 2027, 3, 28 }, { 2028, 4, 16 }, { 2030, 4, 21 }, { 2038, 4, 25 }, { 2043, 3, 29 } };
		int wet[2][12] = { { 0 } }, snow[2] = { 0 }, fog = 0, bows = 0, gold = 0, lights = 0;

		for (int m = 1; m <= 12; m++) {
			g_south = false;
			ok(told(on(2026, m, 14, 12, 0, 0), 0).season == (m <= 2 || m == 12 ? SEASON_WINTER : m <= 5 ? SEASON_SPRING : m <= 8 ? SEASON_SUMMER : SEASON_AUTUMN), "the north's season", m, 0);
			g_south = true;
			ok(told(on(2026, m, 14, 12, 0, 0), 0).season == (m <= 2 || m == 12 ? SEASON_SUMMER : m <= 5 ? SEASON_AUTUMN : m <= 8 ? SEASON_WINTER : SEASON_SPRING), "the south's season", m, 0);
		}
		/* Six years of it, two hours at a time */
		for (int south = 0; south < 2; south++)
			for (int y = 2026; y < 2032; y++)
				for (int m = 1; m <= 12; m++)
					for (int d = 1; d <= 28; d++)
						for (int h = 1; h < 24; h += 2) {
							scene s, was;

							g_south = south;
							s = told(on(y, m, d, h, 30, 0), 0);
							ok(s.much >= 0 && s.much <= 1 && s.wx >= WX_CLEAR && s.wx <= WX_RAINBOW, "weather that is none", s.wx, (int)(s.much * 100));
							wet[south][m - 1] += s.wx == WX_RAIN || s.wx == WX_STORM;
							snow[south] += s.wx == WX_SNOW;
							ok(s.wx != WX_SNOW || (!south && s.season == SEASON_WINTER), "snow out of the valley's winter", m, h);
							ok(s.wx != WX_FOG || (h >= 4 && h < 8), "fog that is not dawn's", m, h);
							fog += s.wx == WX_FOG;
							/* A rainbow is the first half hour of a spell, which begins on an even hour */
							was = told(on(y, m, d, h - 1, 10, 0), 0);
							if (was.wx == WX_RAINBOW) {
								const scene rain = told(on(y, m, d, h - 2, 30, 0), 0);

								ok((rain.wx == WX_RAIN || rain.wx == WX_STORM) && h - 1 >= 7 && h - 1 < 17, "a rainbow with no rain before it, or by night", m, h);
								ok(told(on(y, m, d, h - 1, 40, 0), 0).wx != WX_RAINBOW, "a rainbow past its half hour", m, h);
								bows++;
							}
							/* The same again is the same */
							was = told(on(y, m, d, h, 30, 0), 0);
							ok(was.wx == s.wx && was.much == s.much && was.day == s.day, "the same hour has two weathers", m, h);
						}
		ok(snow[0] > 100 && snow[1] == 0, "the valley's snow, and Maringa's none", snow[0], snow[1]);
		ok(wet[1][0] > 2 * wet[1][7], "Maringa's January is not wetter than its August", wet[1][0], wet[1][7]);
		ok(fog > 5 && bows > 5, "never fog, or never a rainbow", fog, bows);
		g_south = true;
		ok(told(on(2026, 12, 31, 23, 30, 0), 0).day == DAY_NEWYEAR && told(on(2027, 1, 1, 0, 10, 0), 0).day == DAY_NEWYEAR && told(on(2027, 1, 1, 0, 40, 0), 0).day == DAY_NONE
		   && told(on(2026, 12, 31, 22, 0, 0), 0).day == DAY_NONE, "New Year's night is not its hour and a half", 0, 0);
		ok(told(on(2026, 12, 24, 9, 0, 0), 0).day == DAY_XMAS && told(on(2026, 12, 25, 9, 0, 0), 0).hat == HAT_SANTA && told(on(2026, 12, 26, 9, 0, 0), 0).day == DAY_NONE, "Christmas", 0, 0);
		ok(told(on(2026, 6, 13, 9, 0, 0), 0).day == DAY_JUNINA && told(on(2026, 6, 24, 9, 0, 0), 0).hat == HAT_STRAW && told(on(2026, 6, 29, 9, 0, 0), 0).day == DAY_JUNINA, "June's three nights in Maringa", 0, 0);
		ok(told(on(2026, 5, 10, 9, 0, 0), 0).day == DAY_CITY && told(on(2026, 11, 5, 9, 0, 0), 0).hat == HAT_PARTY && told(on(2026, 8, 26, 9, 0, 0), 0).hat == HAT_CROWN
		   && told(on(2026, 10, 31, 9, 0, 0), 0).day == DAY_HALLOWEEN, "Maringa's day, November 5, the dogs' day or October 31", 0, 0);
		ok(told(on(2026, 6, 14, 13, 37, 0), 0).hat == HAT_SHADES && told(on(2026, 6, 14, 13, 38, 0), 0).hat == HAT_NONE, "13:37's glasses", 13, 37);
		g_south = false;
		ok(told(on(2026, 6, 24, 9, 0, 0), 0).day == DAY_NONE && told(on(2026, 5, 10, 9, 0, 0), 0).day == DAY_NONE, "Maringa's days in the valley", 0, 0);
		for (size_t i = 0; i < sizeof EASTER / sizeof *EASTER; i++)
			ok(told(on(EASTER[i][0], EASTER[i][1], EASTER[i][2], 9, 0, 0), 0).day == DAY_EASTER && told(on(EASTER[i][0], EASTER[i][1], EASTER[i][2] - 7, 9, 0, 0), 0).day != DAY_EASTER,
			   "Easter is not on its Sunday", EASTER[i][0], EASTER[i][1] * 100 + EASTER[i][2]);
		/* The moon is red for the whole world at once: 2028-12-31 16:52 UTC, whole in the shadow for 71 minutes */
		{
			struct tm brazil = on(2028, 12, 31, 13, 52, 0), japan = on(2029, 1, 1, 1, 52, 0);

			brazil.tm_gmtoff = -3 * 3600;
			japan.tm_gmtoff = 9 * 3600;
			ok(told(brazil, 0).sky & SKY_BLOOD && told(japan, 0).sky & SKY_BLOOD, "no red moon in the middle of an eclipse", 2028, 1231);
			brazil.tm_min += 35;
			ok(told(brazil, 0).sky & SKY_BLOOD, "the red moon ends before its time", 2028, 35);
			brazil.tm_min += 2;
			ok(!(told(brazil, 0).sky & SKY_BLOOD), "the red moon goes on after its time", 2028, 37);
			ok(!(told(on(2028, 12, 30, 13, 52, 0), 0).sky & SKY_BLOOD), "a red moon the night before", 2028, 1230);
		}
		/* What is rare is rare: his gold coat one turn in 512, northern lights one winter night in twenty and
		 * never in the south, a comet all of July 2061 */
		for (uint32_t turn = 0; turn < 51200; turn++) gold += !!(told(on(2026, 6, 14, 12, 0, 0), turn * CLOCKSCENE_TURN_MS).sky & SKY_SHINY);
		ok(gold > 60 && gold < 150, "his gold coat is not one turn in 512, of 51200", gold, 0);
		for (int d = 0; d < 400; d++) {
			g_south = false;
			lights += !!(told(on(2026 + d / 28, 1, 1 + d % 28, 23, 0, 0), 0).sky & SKY_AURORA);
			ok(!(told(on(2026 + d / 28, 7, 1 + d % 28, 23, 0, 0), 0).sky & SKY_AURORA), "northern lights in summer", d, 0);
			g_south = true;
			ok(!(told(on(2026 + d / 28, 7, 1 + d % 28, 23, 0, 0), 0).sky & SKY_AURORA), "northern lights over Maringa", d, 0);
		}
		ok(lights > 6 && lights < 40, "northern lights are not one winter night in twenty, of 400", lights, 0);
		{
			int comets = 0;

			for (int d = 0; d < 3600; d++) comets += !!(told(on(2026 + d / 336, 1 + d / 28 % 12, 1 + d % 28, 23, 0, 0), 0).sky & SKY_COMET);
			ok(comets > 30 && comets < 150, "a comet is not there about four nights a year, of 3600 nights", comets, 0);
		}
		ok(told(on(2061, 7, 28, 23, 0, 0), 0).sky & SKY_COMET && told(on(2061, 8, 20, 23, 0, 0), 0).sky & SKY_COMET, "Halley's comet is not there in 2061", 2061, 7);
		ok(told(on(2026, 12, 13, 23, 0, 0), 0).sky & SKY_METEORS && !(told(on(2026, 12, 11, 23, 0, 0), 0).sky & SKY_METEORS), "the Geminids' nights", 12, 13);
	}
	{
		uint32_t *a, *b;

		/* In June neither has snow, whose flakes are as bright as the digits */
		g_south = false;
		a = draw(W, H, on(2026, 6, 14, 10, 8, 0), true, 0);
		g_south = true;
		b = draw(W, H, on(2026, 6, 14, 10, 8, 0), true, 0);
		ok(!same(a, b, W, 60, 100), "the south has the north's place", 10, 8);
		/* Its cathedral's cone, three cells in the middle of it: the
		 * floodlights' colors by night, the same concrete by day */
		for (int k = 0; k < 6; k++) {
			const uint32_t ms = (uint32_t)k * 10000u, cone = (uint32_t)(80 * W + W * 78 / 100);
			uint32_t *n0 = draw(W, H, hm(23, 10, 0), true, ms), *n1 = draw(W, H, hm(23, 10, 0), true, ms + 10000u);
			uint32_t *d0 = draw(W, H, hm(12, 30, 0), true, ms), *d1 = draw(W, H, hm(12, 30, 0), true, ms + 10000u);

			ok(n0[cone] != n1[cone], "the cathedral keeps its color by night", k, 0);
			ok(d0[cone] == d1[cone], "the cathedral changes color by day", k, 0);
			free(n0);
			free(n1);
			free(d0);
			free(d1);
		}
		{
			/* The time's digits are the same cells in both, whatever sky each place has behind them */
			int off = 0;

			for (int c = 16 * W; c < 46 * W; c++) off += (lum(a[c]) > .6) != (lum(b[c]) > .6);
			ok(off == 0, "the time is not the same in the south", 10, off);
		}
		free(a);
		free(b);
	}
	{
		static const struct { const char *zone; bool south; } ZONE[] = {
			{ "America/Sao_Paulo", true }, { "America/Argentina/Buenos_Aires", true }, { "America/Buenos_Aires", true }, { "Brazil/East", true },
			{ "America/Bahia", true }, { "America/Santiago", true }, { "America/La_Paz", true }, { "Africa/Johannesburg", true },
			{ "Australia/Sydney", true }, { "Australia/Adelaide", true }, { "Pacific/Auckland", true }, { "Asia/Jakarta", true }, { "NZ", true },
			{ "America/Bahia_Banderas", false }, { "America/New_York", false }, { "America/Boa_Vista", false }, { "America/Bogota", false },
			{ "Africa/Lagos", false }, { "Asia/Singapore", false }, { "Europe/London", false }, { "Pacific/Honolulu", false }, { "Asia/Tokyo", false },
			{ "UTC", false }, { "Etc/GMT+3", false }, { "America/", false }, { "America", false }, { "", false }, { NULL, false }, { "America/Paulo", false },
			{ "America/Rio_Branco Rosario", false },
		};

		for (size_t i = 0; i < sizeof ZONE / sizeof *ZONE; i++)
			ok(zone_south(ZONE[i].zone) == ZONE[i].south, ZONE[i].zone ? ZONE[i].zone : "no zone", (int)i, ZONE[i].south);
	}
	{
		static const struct { int y, m, d; float age; } MOON[] = {
			{ 2000, 1, 6, 0 }, { 2000, 1, 21, .5f }, { 2024, 4, 8, 0 }, { 2024, 2, 24, .5f }, { 2026, 8, 12, 0 }, { 2026, 12, 24, .5f }, { 2027, 2, 28, .75f },
		};

		for (size_t i = 0; i < sizeof MOON / sizeof *MOON; i++) {
			struct tm tm = { .tm_year = MOON[i].y - 1900, .tm_mon = MOON[i].m - 1, .tm_mday = MOON[i].d, .tm_hour = 12 };
			float off = fabsf(clockscene_moon(&tm) - MOON[i].age);

			if (off > .5f) off = 1 - off;
			ok(off < .04f, "the moon's age wrong, off by thousandths", MOON[i].y * 100 + MOON[i].m, (int)(off * 1000));
		}
	}
	/* His friend's visit: one minute in each four hours is its own, the same one in both places; by day
	 * they play or lie down together, by night he lies down by Zyper; never in the rain, never on a day that
	 * has things of its own */
	{
		static const int MDAYS[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		const int span = CLOCKSCENE_VISIT_MIN, blocks = 1440 / span;
		int visits = 0, kinds[3] = { 0 }, days = 0;
		struct tm first[3] = { { 0 } };
		bool south_of[3] = { false, false, false }, have[3] = { false, false, false };

		ok(span == 240, "his friend's visits are not four hours apart", span, 0);
		/* Every third day of a year */
		for (int m = 1; m <= 12; m++)
			for (int d = 1 + m % 3; d <= MDAYS[m - 1]; d += 3, days++) {
				int at[2][6];

				for (int half = 0; half < 2; half++) {
					g_south = half;
					for (int b = 0; b < blocks; b++) {
						int n = 0;

						at[half][b] = -1;
						for (int min = b * span; min < (b + 1) * span; min++) {
							const struct tm tm = on(2026, m, d, min / 60, min % 60, 20);
							uint32_t t = 9;
							const int which = egg_at(tm, 60000, &t);
							scene s;

							if (which < 0 || !(VISITS & 1ul << which)) continue;
							n++;
							at[half][b] = min;
							s = told(tm, 60000);
							ok(t == 0, "his friend's visit does not begin 20 seconds into its minute", m * 100 + d, min);
							ok(s.day == DAY_NONE, "his friend comes on a day of its own", m * 100 + d, s.day);
							ok(!((s.wx == WX_RAIN || s.wx == WX_STORM) && s.much > .4f), "his friend comes in the rain", m * 100 + d, s.wx);
							ok((which == PIXEL_CLOCK_SCENE_FRIENDNIGHT) == s.night, "the night's visit by day, or the day's by night", m * 100 + d, min);
							kinds[which - PIXEL_CLOCK_SCENE_FRIENDPLAY]++;
							/* The pictures below are looked at under a clear sky, where nothing else moves much */
							if (!have[which - PIXEL_CLOCK_SCENE_FRIENDPLAY] && s.wx == WX_CLEAR)
								first[which - PIXEL_CLOCK_SCENE_FRIENDPLAY] = tm, south_of[which - PIXEL_CLOCK_SCENE_FRIENDPLAY] = half, have[which - PIXEL_CLOCK_SCENE_FRIENDPLAY] = true;
							visits++;
							/* Not a moment before, and over when it is as long as it says */
							{
								struct tm near = tm;

								near.tm_sec = 19;
								ok(egg_at(near, 60000, &t) != which, "his friend's visit is on before its time", m * 100 + d, min);
								near.tm_sec = 20 + (int)(clockscene_egg_ms(which) / 1000) + 1;
								ok(egg_at(near, 60000, &t) != which, "his friend's visit goes on after its end", m * 100 + d, min);
							}
						}
						ok(n <= 1, "his friend comes twice in four hours", m * 100 + d, b);
					}
				}
				/* The date fixes the minute, not the place */
				for (int b = 0; b < blocks; b++) ok(at[0][b] < 0 || at[1][b] < 0 || at[0][b] == at[1][b], "his friend's minute is not the same in both places", m * 100 + d, b);
			}
		ok(kinds[0] > 20 && kinds[1] > 20 && kinds[2] > 20, "one of his friend's three visits is not there", kinds[0] * 1000 + kinds[1], kinds[2]);
		/* Rare, and not gone: more than half of the minutes that could have one, in the two places */
		ok(visits > days * 2 * blocks / 2 && visits <= days * 2 * blocks, "his friend comes too seldom, or too often", visits, days);
		printf("check-clockscene: his friend's visits on %d days in the two places: %d (%d to play, %d to lie down, %d by night)\n", days, visits, kinds[0], kinds[1], kinds[2]);
		/* Each of the three: its first picture is the quiet one's, its car is there in the middle and stands
		 * under the time, and its last picture is the quiet one's again */
		ok(have[0] && have[1] && have[2], "no visit under a clear sky to look at", have[0] * 100 + have[1] * 10 + have[2], 0);
		for (int k = 0; k < 3; k++) {
			const int which = PIXEL_CLOCK_SCENE_FRIENDPLAY + k;
			const uint32_t len = clockscene_egg_ms(which);
			struct tm tm = first[k], before = first[k];
			uint32_t foot[160];
			uint32_t *quiet, *was, *still;
			int lifted = 0, feet = 0, most = 0;

			if (!have[k]) continue;
			g_south = south_of[k];
			before.tm_sec = 19;
			quiet = draw_sub(W, H, before, 950, 59950);
			was = draw_sub(W, H, tm, 0, 60000);
			ok(him_moved(quiet, was, W) - quiet_most(W, H, before, 59000) < 20, "he jumps as his friend's visit begins", which, him_moved(quiet, was, W));
			ok(box_moved(quiet, was, W, 100, 160, 58, 112) < 200, "his friend's car is there before it has come", which, box_moved(quiet, was, W, 100, 160, 58, 112));
			free(quiet);
			still = draw_sub(W, H, tm, 0, 60000);
			memcpy(foot, was + 45 * W, sizeof foot);
			for (int x = 0; x < W; x++) feet += lum(foot[x]) > .8;
			for (uint32_t ms = 50; ms < len; ms += 50) {
				uint32_t *is;
				int moved = 0;

				tm.tm_sec = 20 + (int)(ms / 1000);
				is = draw_sub(W, H, tm, (int)(ms % 1000), 60000 + ms);
				for (int c = 0; c < W * H; c++) moved += is[c] != was[c];
				ok(moved < W * H * 45 / 100, "a jump in the middle of his friend's visit", which, (int)ms);
				/* The time is in front of all of it: he rides in behind the digits, and none moves */
				for (int x = 0; x < W; x++) lifted += feet > 30 && lum(foot[x]) > .8 && is[45 * W + x] != foot[x];
				if (ms == 4200) {
					const int there = box_moved(still, is, W, 90, 160, 58, 112);

					ok(there > 1500, "his friend's car is not there once it has stopped", which, there);
					ok(gold(is, W, 50, 140, 60, 113) > (which == PIXEL_CLOCK_SCENE_FRIENDNIGHT ? -1 : 300), "his friend is not down on the grass by then", which, gold(is, W, 50, 140, 60, 113));
				}
				if (moved > most) most = moved;
				free(was);
				was = is;
			}
			ok(!lifted, "his friend's visit moves the time", which, lifted);
			tm.tm_sec = 20 + (int)(len / 1000);
			quiet = draw_sub(W, H, tm, (int)(len % 1000), 60000 + len);
			ok(him_moved(was, quiet, W) - quiet_most(W, H, tm, 60000 + len + 1000) < 20, "he jumps as his friend's visit ends", which, him_moved(was, quiet, W));
			/* Were it in the picture at the last, it would be gone from it at the next */
			ok(box_moved(was, quiet, W, 0, 60, 58, 112) < 200 && box_moved(was, quiet, W, 100, 160, 58, 112) < 200, "his friend's car is still there when the visit is over", box_moved(was, quiet, W, 0, 60, 58, 112), box_moved(was, quiet, W, 100, 160, 58, 112));
			free(quiet);
			free(was);
			free(still);
		}
		g_south = false;
	}
	/* May 23, his friend's day: a fair one in both places; he is there from the morning and stays the night;
	 * all day only what the two do plays, but at sunset, which they look at; no visit, for he is there */
	for (int half = 0; half < 2; half++) {
		scene s, eve, after;
		unsigned long seen = 0;
		uint32_t t = 0;
		uint32_t *there, *gone, *night, *other;
		const int sx = W * 27 / 100 + 30, sy = H * 11 / 100 / 2;

		g_south = half;
		s = told(on(2026, 5, 23, 12, 30, 0), 5000);
		eve = told(on(2026, 5, 22, 12, 30, 0), 5000);
		after = told(on(2026, 5, 24, 12, 30, 0), 5000);
		ok(s.day == DAY_FRIEND && eve.day != DAY_FRIEND && after.day != DAY_FRIEND, "May 23 is not his friend's day, or another day is", half, s.day);
		for (int h = 0; h < 24; h++) {
			const scene at = told(on(2026, 5, 23, h, 10, 0), 5000);

			ok(at.wx == WX_CLEAR && at.much == 0, "his friend's day is not a fair one", half, h);
		}
		for (int min = 0; min < 1440; min++) {
			const int which = egg_at(on(2026, 5, 23, min / 60, min % 60, 21), 60000, &t);

			ok(which < 0 || !(VISITS & 1ul << which), "his friend comes on the day he is there", half, min);
		}
		for (int k = 0; k < 8; k++) {
			const int which = egg_at(on(2026, 5, 23, 12, 30, 40), (uint32_t)k * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT, &t);

			ok(which == PIXEL_CLOCK_SCENE_HISDAYPLAY || which == PIXEL_CLOCK_SCENE_HISDAYREST, "another scene on his friend's day", half, which);
			if (which >= 0) seen |= 1ul << which;
			ok(egg_at(on(2026, 5, 23, 17, 30, 40), (uint32_t)k * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT + 1000, &t) < 0, "a scene at the sunset the two look at", half, k);
			ok(egg_at(on(2026, 5, 23, 23, 10, 40), (uint32_t)k * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT + 1000, &t) < 0, "a scene in the night his friend sleeps by him", half, k);
			ok(egg_at(on(2026, 5, 24, 12, 30, 40), (uint32_t)k * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT, &t) < PIXEL_CLOCK_SCENE_HISDAYPLAY, "his friend's day goes on the day after", half, k);
		}
		ok(seen == (1ul << PIXEL_CLOCK_SCENE_HISDAYPLAY | 1ul << PIXEL_CLOCK_SCENE_HISDAYREST), "the two do not both play and lie down that day", half, (int)seen);
		/* With nothing on he is there, in his gold coat before his car; the day after the grass is empty */
		there = draw(W, H, on(2026, 5, 23, 10, 30, 0), true, 5000);
		gone = draw(W, H, on(2026, 5, 24, 10, 30, 0), true, 5000);
		ok(gold(there, W, 50, 140, 60, 113) > 300 && gold(gone, W, 50, 140, 60, 113) < 120, "his friend is not there on his day, or is the day after", gold(there, W, 50, 140, 60, 113), gold(gone, W, 50, 140, 60, 113));
		free(there);
		free(gone);
		/* That night one star over the two is gold, and no other night's is */
		night = draw(W, H, on(2026, 5, 23, 23, 30, 0), true, 5000);
		other = draw(W, H, on(2026, 5, 22, 23, 30, 0), true, 5000);
		{
			const uint32_t star = night[sy * W + sx + 1], sky = other[sy * W + sx + 1];

			ok((star >> 16 & 255) > 200 && (star >> 8 & 255) > 160 && (star & 255) < 170 && (sky >> 16 & 255) < 150, "no gold star over the two that night, or one on another", (int)(star & 0xFFFFFF), (int)(sky & 0xFFFFFF));
		}
		free(night);
		free(other);
		g_south = false;
	}
	if (failed) {
		fprintf(stderr, "check-clockscene: %d wrong, %d right\n", failed, passed);
		return 1;
	}
	printf("check-clockscene: %d right: every hour at every size, each minute's digits, the day's words on their sky, Zyper and all he gets up to, the minutes and the days of their own, his friend's visit and his friend's day, the seasons and the weather, the two halves of the world, the moon\n", passed);
	return 0;
}
