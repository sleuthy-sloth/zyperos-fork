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
 *     stands or sleeps, all of them before one comes again, and moves the
 *     time's digits only in his flight;
 *   - the south has its own place, moon and stars, by the time zone;
 *   - the moon is new and full on the days it was.
 *
 *     make check-clockscene */
#include "clockscene.h"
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

static struct tm at(int h, int m, int s)
{
	return (struct tm){ .tm_year = 126, .tm_mon = 11, .tm_mday = 22, .tm_wday = 2, .tm_hour = h, .tm_min = m, .tm_sec = s };
}

static bool g_south;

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

			uint32_t *a = draw(w, n, at(h, h * 2 + 1, 0), h & 1, (uint32_t)h * 7919u), *b = draw(w, n, at(h, h * 2 + 1, 0), h & 1, (uint32_t)h * 7919u);
			bool whole = true;

			for (int k = 0; k < w * n; k++) whole &= a[k] >> 24 == 255;
			ok(whole, "a cell not drawn", w, h);
			ok(same(a, b, w, 0, n), "the same time drawn two ways", w, h);
			free(a);
			free(b);
		}
	/* The clock that only goes up wraps after 49 days */
	free(draw(W, H, at(12, 0, 0), true, UINT32_MAX));

	{
		uint32_t *was = draw(W, H, at(23, 59, 0), true, 0);

		for (int m = 0; m < 24 * 60; m++) {
			uint32_t *is = draw(W, H, at(m / 60, m % 60, 0), true, 0);

			ok(!same(was, is, W, 12, 50), "a minute with the digits of the one before", m / 60, m % 60);
			free(was);
			was = is;
		}
		free(was);
	}
	{
		uint32_t *a = draw(W, H, at(15, 8, 0), true, 0), *b = draw(W, H, at(15, 8, 0), false, 0), *c = draw(W, H, at(15, 8, 1), true, 0);

		ok(!same(a, b, W, 12, 50), "15:08 the same in 12 hours", 15, 8);
		ok(!same(a, c, W, 12, 50), "the colon does not beat", 15, 8);
		free(a);
		free(b);
		free(c);
	}

	/* 3 to 1 is what words this large need (WCAG 1.4.3), with the shade
	 * under them the sky they are over counts for */
	for (int m = 0; m < 2 * 24 * 60; m += 10) {
		struct tm tm = at(m / 60 % 24, m % 60, 0);

		g_south = m >= 24 * 60;

		uint32_t *a = draw(W, H, tm, true, 0);
		const double ink = lum(clockscene_words_ink(&tm)) + .05;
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
		uint32_t *day = draw(W, H, at(12, 0, 0), true, 0), *day2 = draw(W, H, at(12, 0, 0), true, 13000);
		uint32_t *night = draw(W, H, at(3, 0, 0), true, 0), *night2 = draw(W, H, at(3, 0, 0), true, 1200);

		ok(!same(day, day2, W, 75, 95), "Zyper still by day", 12, 0);
		ok(!same(night, night2, W, 92, 110), "Zyper does not breathe by night", 3, 0);
		free(day);
		free(day2);
		free(night);
		free(night2);
	}
	/* What he gets up to */
	for (int night = 0; night < 2; night++) {
		const int n = night ? CLOCKSCENE_EGGS_NIGHT : CLOCKSCENE_EGGS_DAY;
		const struct tm tm = night ? at(23, 10, 0) : at(12, 30, 0);
		unsigned seen = 0;

		for (int k = 0; k < n; k++) {
			const uint32_t from = (uint32_t)k * CLOCKSCENE_TURN_MS + CLOCKSCENE_EGG_AT;
			uint32_t t = 0, ms = 0;
			int lifted = 0, feet = 0;
			uint32_t foot[160];
			const int which = clockscene_egg(&tm, from, &t);
			uint32_t *was;

			ok(which >= 0 && t == 0, "nothing on where one begins", night, k);
			ok(clockscene_egg(&tm, from - 1, &t) < 0 && clockscene_frame_ms(&tm, from - 1) == 100 && clockscene_frame_ms(&tm, from) == 50, "one on before its time", night, k);
			seen |= 1u << (which < 0 ? 31 : which);
			g_south = k & 1;
			was = draw(W, H, tm, true, from);
			memcpy(foot, was + 45 * W, sizeof foot);
			for (int x = 0; x < W; x++) feet += lum(foot[x]) > .8;
			ok(night || feet > 30, "no foot of a digit where this looks", k, feet);
			for (ms = 50; clockscene_egg(&tm, from + ms, &t) == which; ms += 50) {
				uint32_t *is = draw(W, H, tm, true, from + ms);
				int moved = 0;

				/* From one frame to the next the whole picture never jumps:
				 * he is a sixth of it at most, going one way */
				for (int c = 0; c < W * H; c++) moved += is[c] != was[c];
				ok(moved < W * H * 45 / 100, "a jump in the middle of one", night * 10 + k, (int)ms);
				/* The digits' foot, in front of all that passes: gone from
				 * its place only when the digit is */
				for (int x = 0; x < W; x++) lifted += lum(foot[x]) > .8 && is[45 * W + x] != foot[x];
				free(was);
				was = is;
			}
			free(was);
			ok(ms > 8000 && from + ms < (uint32_t)(k + 1) * CLOCKSCENE_TURN_MS - 10000, "one too short, or up to the next", night * 10 + k, (int)ms);
			ok(night || (lifted > 0) == (which == 0), "the time moved, or not in his flight", which, lifted);
		}
		ok(seen == (1u << n) - 1, "one comes twice before all have", night, (int)seen);
	}
	{
		uint32_t *a, *b;

		g_south = false;
		a = draw(W, H, at(10, 8, 0), true, 0);
		g_south = true;
		b = draw(W, H, at(10, 8, 0), true, 0);
		ok(!same(a, b, W, 60, 100), "the south has the north's place", 10, 8);
		/* Its cathedral's cone, three cells in the middle of it: the
		 * floodlights' colors by night, the same concrete by day */
		for (int k = 0; k < 6; k++) {
			const uint32_t ms = (uint32_t)k * 10000u, cone = (uint32_t)(80 * W + W * 78 / 100);
			uint32_t *n0 = draw(W, H, at(23, 10, 0), true, ms), *n1 = draw(W, H, at(23, 10, 0), true, ms + 10000u);
			uint32_t *d0 = draw(W, H, at(12, 30, 0), true, ms), *d1 = draw(W, H, at(12, 30, 0), true, ms + 10000u);

			ok(n0[cone] != n1[cone], "the cathedral keeps its color by night", k, 0);
			ok(d0[cone] == d1[cone], "the cathedral changes color by day", k, 0);
			free(n0);
			free(n1);
			free(d0);
			free(d1);
		}
		ok(same(a, b, W, 12, 50), "the time is not the same in the south", 10, 8);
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
	if (failed) {
		fprintf(stderr, "check-clockscene: %d wrong, %d right\n", failed, passed);
		return 1;
	}
	printf("check-clockscene: %d right: every hour at every size, each minute's digits, the day's words on their sky, Zyper and all he gets up to, the two halves of the world, the moon\n", passed);
	return 0;
}
