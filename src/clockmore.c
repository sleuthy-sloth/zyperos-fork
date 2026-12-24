/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock screensaver's season, its weather and its days. See src/clockscene_in.h.
 *
 * All of it is the date's and the hour's: the same day at the same hour has the same weather, on every
 * handheld in that half of the world. Nothing is asked of a network. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* tm_gmtoff: the moon is red at one moment for the whole world */
#endif
#include "clockscene_in.h"

/* ---- the day -------------------------------------------------------------------- */

long clockmore_days(const struct tm *tm)
{
	const int y = tm->tm_year + 1900 - (tm->tm_mon < 2), m = (tm->tm_mon + 10) % 12;

	return 365L * y + y / 4 - y / 100 + y / 400 + (m * 306L + 5) / 10 + tm->tm_mday - 730426L;
}

bool clockmore_night(const struct tm *tm)
{
	const int m = tm->tm_hour * 60 + tm->tm_min;

	return m >= 21 * 60 + 30 || m < 6 * 60 + 36;
}

/* Easter Sunday of a year: the month from 0, and the day */
static void easter(int year, int *mon, int *mday)
{
	const int a = year % 19, b = year / 100, c = year % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
	const int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7, m = (a + 11 * h + 22 * l) / 451;

	*mon = (h + l - 7 * m + 114) / 31 - 1;
	*mday = (h + l - 7 * m + 114) % 31 + 1;
}

static int day_of(const struct tm *tm, bool south)
{
	const int m = tm->tm_mon, d = tm->tm_mday;
	int em, ed;

	if ((m == 11 && d == 31 && tm->tm_hour >= 23) || (m == 0 && d == 1 && tm->tm_hour == 0 && tm->tm_min < 30)) return DAY_NEWYEAR;
	if (m == 11 && (d == 24 || d == 25)) return DAY_XMAS;
	if (south && m == 5 && (d == 13 || d == 24 || d == 29)) return DAY_JUNINA;
	if (m == 9 && d == 31) return DAY_HALLOWEEN;
	if (m == 10 && d == 5) return DAY_BIRTHDAY;
	if (m == 7 && d == 26) return DAY_DOG;
	if (south && m == 4 && d == 10) return DAY_CITY;
	if (m == 4 && d == 23) return DAY_FRIEND;
	easter(tm->tm_year + 1900, &em, &ed);
	return m == em && d == ed ? DAY_EASTER : DAY_NONE;
}

static int season_of(int mon, bool south)
{
	static const signed char NORTH[12] = { SEASON_WINTER, SEASON_WINTER, SEASON_SPRING, SEASON_SPRING, SEASON_SPRING, SEASON_SUMMER,
	                                       SEASON_SUMMER, SEASON_SUMMER, SEASON_AUTUMN, SEASON_AUTUMN, SEASON_AUTUMN, SEASON_WINTER };

	return NORTH[(mon + (south ? 6 : 0)) % 12];
}

/* ---- the weather ------------------------------------------------------------------
 *
 * Two hours at a time. Maringa's share of wet spells follows its year: January the wettest month and
 * August the driest. The valley has rain three seasons and snow the fourth. */
static int spell_kind(long spell, int mon, int hour, bool south, int season)
{
	static const unsigned char WET[12] = { 30, 26, 22, 16, 16, 14, 10, 8, 16, 22, 22, 28 };
	const int r = (int)(roll((uint32_t)spell, 301) % 100), q = (int)(roll((uint32_t)spell, 302) % 100);
	const bool dawn = hour >= 4 && hour < 8;

	if (south) {
		if (r < WET[mon]) return (mon == 11 || mon <= 2) && q < 50 ? WX_STORM : WX_RAIN;
		if (r < WET[mon] + 12) return WX_CLOUD;
		return season == SEASON_WINTER && dawn && q < 25 ? WX_FOG : WX_CLEAR;
	}
	if (season == SEASON_WINTER) return r < 28 ? WX_SNOW : r < 40 ? WX_CLOUD : WX_CLEAR;
	if (r < 16) return season == SEASON_SUMMER && q < 34 ? WX_STORM : WX_RAIN;
	if (r < 30) return WX_CLOUD;
	return season == SEASON_AUTUMN && dawn && q < 22 ? WX_FOG : WX_CLEAR;
}

static int weather_of(const struct tm *tm, bool south, int season, float *much)
{
	const long spell = (clockmore_days(tm) * 24 + tm->tm_hour) / 2;
	const int hour = tm->tm_hour & ~1;
	const float into = (float)((tm->tm_hour & 1) * 3600 + tm->tm_min * 60 + tm->tm_sec) / 7200;
	const int was = spell_kind(spell - 1, tm->tm_mon, (hour + 22) % 24, south, season), is = spell_kind(spell, tm->tm_mon, hour, south, season),
	          next = spell_kind(spell + 1, tm->tm_mon, (hour + 2) % 24, south, season);
	float k = 1;

	/* After rain, with the sun up, a rainbow for half an hour */
	if (is == WX_CLEAR && (was == WX_RAIN || was == WX_STORM) && hour >= 7 && hour < 17 && into < .25f) {
		*much = fminf(1, fminf(into / .02f, (.25f - into) / .04f));
		return WX_RAINBOW;
	}
	/* It comes and goes over seven minutes */
	if (was != is) k = fminf(k, into / .06f);
	if (next != is) k = fminf(k, (1 - into) / .06f);
	*much = is == WX_CLEAR ? 0 : k;
	return is;
}

/* ---- what is in the sky that night -------------------------------------------------- */

/* The total eclipses of the moon to 2044, from NASA's Five Millennium Catalog: the middle of each in UTC,
 * and how many minutes the moon is whole in the earth's shadow, which is when it is red */
static const struct { short year; unsigned char mon, mday, hour, min, whole; } ECLIPSE[] = {
	{ 2026, 3, 3, 11, 34, 58 }, { 2028, 12, 31, 16, 52, 71 }, { 2029, 6, 26, 3, 22, 102 }, { 2029, 12, 20, 22, 42, 54 }, { 2032, 4, 25, 15, 14, 66 },
	{ 2032, 10, 18, 19, 2, 47 }, { 2033, 4, 14, 19, 13, 49 }, { 2033, 10, 8, 10, 55, 79 }, { 2036, 2, 11, 22, 12, 74 }, { 2036, 8, 7, 2, 51, 95 },
	{ 2037, 1, 31, 14, 0, 64 }, { 2040, 5, 26, 11, 45, 92 }, { 2040, 11, 18, 19, 3, 88 }, { 2043, 3, 25, 14, 31, 53 }, { 2043, 9, 19, 1, 50, 72 },
	{ 2044, 3, 13, 19, 37, 66 }, { 2044, 9, 7, 11, 19, 34 },
};

static bool eclipsed(const struct tm *tm)
{
	const long now = clockmore_days(tm) * 1440 + tm->tm_hour * 60 + tm->tm_min - tm->tm_gmtoff / 60;

	for (size_t i = 0; i < sizeof ECLIPSE / sizeof *ECLIPSE; i++) {
		const struct tm at = { .tm_year = ECLIPSE[i].year - 1900, .tm_mon = ECLIPSE[i].mon - 1, .tm_mday = ECLIPSE[i].mday };
		const long mid = clockmore_days(&at) * 1440 + ECLIPSE[i].hour * 60 + ECLIPSE[i].min;

		if (labs(now - mid) * 2 <= ECLIPSE[i].whole) return true;
	}
	return false;
}

static unsigned sky_of(const scene *s)
{
	const struct tm *tm = &s->now->tm;
	const int m = tm->tm_mon, d = tm->tm_mday, year = tm->tm_year + 1900;
	const long eve = clockmore_days(tm) - (tm->tm_hour < 12);   /* a night is its evening's */
	const uint32_t turn = s->ms / CLOCKSCENE_TURN_MS;
	unsigned sky = 0;

	/* Northern lights: one winter night in twenty, over the valley */
	if (!s->now->south && s->season == SEASON_WINTER && s->stars > .6f && roll((uint32_t)eve, 311) % 20 == 0) sky |= SKY_AURORA;
	/* A comet: two nights running, about twice a year; and all through July and August of 2061 */
	if (roll((uint32_t)(eve / 2), 312) % 90 == 0 || (year == 2061 && (m == 6 || m == 7))) sky |= SKY_COMET;
	if (eclipsed(tm)) sky |= SKY_BLOOD;
	/* The nights the showers are at their most */
	if ((m == 11 && (d == 13 || d == 14)) || (!s->now->south && m == 7 && (d == 12 || d == 13)) || (s->now->south && m == 4 && (d == 5 || d == 6))) sky |= SKY_METEORS;
	/* A balloon over the valley, one clear hour in five, from ten past */
	if (!s->now->south && !s->night && s->wx == WX_CLEAR && tm->tm_min >= 10 && tm->tm_min < 16 && roll((uint32_t)(eve * 24 + tm->tm_hour), 313) % 5 == 0) sky |= SKY_BALLOON;
	/* One turn in 512 his coat is gold */
	if (roll(turn, 315) % 512 == 0) sky |= SKY_SHINY;
	/* A cloud in five is a bone, by day */
	{
		const int room = s->w + 60, y = s->h * 49 / 100 + (int)(part(1u, 31) * (float)s->h * .06f);
		const long lap = ((long)(part(1u, 32) * (float)room) + (long)((float)s->ms / (900 + 14 * (float)y))) / room;

		if (s->stars < .3f && roll((uint32_t)lap, 314) % 5 == 0) sky |= SKY_BONECLOUD;
	}
	return sky;
}

static rgb dull(rgb c, float k)
{
	const int g = (c.r * 3 + c.g * 6 + c.b) / 10;

	return mix(c, (rgb){ g * 92 / 100, g * 96 / 100, g * 104 / 100 > 255 ? 255 : g * 104 / 100 }, k);
}

void clockmore_setup(scene *s)
{
	const struct tm *tm = &s->now->tm;
	const bool south = s->now->south;

	s->month = tm->tm_mon;
	s->night = clockmore_night(tm);
	s->egg = -1;
	s->season = season_of(tm->tm_mon, south);
	s->day = day_of(tm, south);
	s->wx = weather_of(tm, south, s->season, &s->much);
	/* His friend's day is a fair one */
	if (s->day == DAY_FRIEND) s->wx = WX_CLEAR, s->much = 0;
	/* No snow where it does not snow */
	if (south && s->wx == WX_SNOW) s->wx = WX_CLOUD;
	if (s->wx == WX_RAINBOW && (s->hour < 6.6f || s->hour > 18)) s->wx = WX_CLEAR, s->much = 0;
	{
		/* Under the weather the day is grey, and darker under a storm */
		const float k = s->much * (s->wx == WX_STORM ? .66f : s->wx == WX_RAIN ? .52f : s->wx == WX_SNOW ? .42f : s->wx == WX_CLOUD ? .36f : s->wx == WX_FOG ? .24f : 0);
		const float dark = s->wx == WX_STORM ? .30f : s->wx == WX_RAIN ? .16f : s->wx == WX_FOG ? 0 : .08f;

		if (k > 0) {
			s->top = mix(dull(s->top, k), (rgb){ 0, 0, 0 }, dark * s->much);
			s->mid = mix(dull(s->mid, k), (rgb){ 0, 0, 0 }, dark * s->much * .8f);
			s->low = mix(dull(s->low, k), (rgb){ 0, 0, 0 }, dark * s->much * .5f);
			s->far = dull(s->far, k * .7f);
			s->near = dull(s->near, k * .6f);
			s->hill = dull(s->hill, k * .4f);
			s->grass = dull(s->grass, k * .3f);
			s->light = mix(dull(s->light, k), (rgb){ 0, 0, 0 }, dark * s->much);
			s->stars *= 1 - .85f * s->much * (s->wx == WX_FOG ? .4f : 1);
		}
	}
	if (!south) {
		const rgb snow = lit(INK(SNOW), mix(s->light, (rgb){ 255, 255, 255 }, .35f));

		if (s->season == SEASON_WINTER) {
			s->grass = mix(s->grass, snow, .9f);
			s->hill = mix(s->hill, snow, .72f);
			s->near = mix(s->near, snow, .3f);
		} else if (s->season == SEASON_AUTUMN) {
			s->grass = mix(s->grass, lit(INK(AUTUMN_GRASS), s->light), .42f);
			s->hill = mix(s->hill, lit(INK(AUTUMN_HILL), s->light), .40f);
		}
	} else if (tm->tm_mon == 6 || tm->tm_mon == 7) {
		/* The dry months: the lawn goes a little yellow */
		s->grass = mix(s->grass, lit(INK(DRY_LAWN), s->light), .16f);
	}
	s->sky = sky_of(s);
	/* A storm's lightning, about every nine seconds */
	if (s->wx == WX_STORM && s->much > .5f) {
		const uint32_t slot = s->ms / 9000u, at = 1200 + roll(slot, 321) % 6000u, in = s->ms % 9000u;

		if (in >= at && in - at < 1400) s->flash = (float)(in - at);
	}
	s->hat = s->day == DAY_XMAS ? HAT_SANTA : s->day == DAY_JUNINA ? HAT_STRAW : s->day == DAY_BIRTHDAY ? HAT_PARTY : s->day == DAY_DOG ? HAT_CROWN
	         : tm->tm_hour == 13 && tm->tm_min == 37 ? HAT_SHADES : HAT_NONE;
	s->egg = clockzyper_pick(s->now, s, &s->egg_t);
}

/* ---- behind the time ------------------------------------------------------------------ */

void clockmore_sky(scene *s)
{
	/* A comet, its tail away from where the sun went down */
	if ((s->sky & SKY_COMET) && s->stars > .5f) {
		const int cx = s->w * 15 / 100, cy = s->h * 57 / 100;
		const rgb head = INK(COMET), tail = INK(COMET_TAIL);

		for (int k = 0; k < 22; k++)
			for (int j = -k / 6; j <= k / 6; j++) {
				const float a = s->stars * (1 - (float)k / 22) * (j ? .32f : .7f) * (.8f + .2f * sinf((float)s->ms / 700 + (float)k));

				if ((k + j) & 1 || k < 6) over(s, cx - k + j / 2, cy - k * 2 / 3 - j, tail, a);
			}
		for (int y = -1; y <= 1; y++)
			for (int x = -1; x <= 1; x++) over(s, cx + x, cy + y, head, s->stars * (x && y ? .5f : 1));
	}
}

static rgb hue(uint32_t k)
{
	static const rgb HUE[] = { { PIXEL_CLOCK_INK_FIRE_1 }, { PIXEL_CLOCK_INK_FIRE_2 }, { PIXEL_CLOCK_INK_LIME }, { PIXEL_CLOCK_INK_FIRE_4 }, { PIXEL_CLOCK_INK_FIRE_5 }, { PIXEL_CLOCK_INK_FIRE_6 }, { 255, 255, 255 } };

	return HUE[k % (sizeof HUE / sizeof *HUE)];
}

/* A night of fireworks: a shell every `every` ms, up in a line, then a ring that falls as it fades */
static void fireworks(scene *s, uint32_t every)
{
	const uint32_t now = s->ms, slot = now / every;

	for (uint32_t n = slot > 5 ? slot - 5 : 0; n <= slot; n++) {
		const float age = (float)(now - n * every) - (float)(roll(n, 331) % (every / 2));
		/* To the sides of the time or under it, never behind it */
		const bool side = roll(n, 332) % 3 == 0;
		const int x0 = side ? (roll(n, 333) & 1 ? s->w * 6 / 100 + (int)(roll(n, 334) % 8) : s->w * 94 / 100 - (int)(roll(n, 334) % 8)) : s->w * 8 / 100 + (int)(roll(n, 333) % (uint32_t)(s->w * 84 / 100));
		const int top = side ? s->h * 18 / 100 + (int)(roll(n, 335) % 20) : s->h * 50 / 100 + (int)(roll(n, 335) % (uint32_t)(s->h * 12 / 100));
		const int from = s->h * 76 / 100, parts = 24 + (int)(roll(n, 336) % 3) * 8;
		const float R = 10 + (float)(roll(n, 337) % 8);
		const rgb c = hue(roll(n, 338)), c2 = roll(n, 339) % 3 ? c : hue(roll(n, 340));

		if (age < 0 || age > 2700) continue;
		if (age < 520) {
			const float k = age / 520, y = (float)from + (float)(top - from) * (1 - (1 - k) * (1 - k));

			for (int j = 0; j < 4; j++) over(s, x0, (int)y + j, INK(SPARK), (1 - (float)j / 4) * .9f);
			continue;
		}
		{
			const float t = age - 520, out = 1 - expf(-t / 300), fade = t > 1300 ? 1 - (t - 1300) / 880 : 1;

			if (t < 110) for (int k = -2; k <= 2; k++) {
				over(s, x0 + k, top, (rgb){ 255, 255, 255 }, .9f);
				over(s, x0, top + k, (rgb){ 255, 255, 255 }, .9f);
			}
			for (int i = 0; i < parts; i++) {
				const float a = (float)i / (float)parts * TAU + part(n, 341), r = R * out * (i & 1 ? 1 : .62f);
				const int x = x0 + (int)lroundf(cosf(a) * r * 1.15f), y = top + (int)lroundf(sinf(a) * r + t * t / 480000);
				const bool twinkle = t > 1100 && (roll((uint32_t)i + n * 64u, 342 + (uint32_t)t / 110) & 1);

				if (twinkle) continue;
				over(s, x, y, i & 1 ? c : c2, fade);
				if (!(i & 3) && t < 1300) over(s, x + 1, y, i & 1 ? c : c2, fade * .6f);
				/* Each leaves a short tail on its way out */
				if (t < 500) over(s, x0 + (int)lroundf(cosf(a) * r * .86f), top + (int)lroundf(sinf(a) * r * .75f), i & 1 ? c : c2, .4f);
			}
		}
	}
}

static void rainbow(scene *s, float much)
{
	static const rgb BAND[6] = { { PIXEL_CLOCK_INK_RAINBOW_1 }, { PIXEL_CLOCK_INK_RAINBOW_2 }, { PIXEL_CLOCK_INK_RAINBOW_3 }, { PIXEL_CLOCK_INK_RAINBOW_4 }, { PIXEL_CLOCK_INK_RAINBOW_5 }, { PIXEL_CLOCK_INK_RAINBOW_6 } };
	const float cx = (float)s->w * .58f, cy = (float)s->h * .87f, R = (float)s->h * .62f;

	for (int y = (int)(cy - R) - 1; y < (int)cy; y++)
		for (int x = (int)(cx - R) - 1; x <= (int)(cx + R) + 1; x++) {
			const float d = R - sqrtf(((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy));
			const int k = (int)floorf(d);

			if (k < 0 || k >= 6) continue;
			/* Two cells in three, so the sky is seen through it */
			if (weave(x, y) < .68f) over(s, x, y, BAND[k], .42f * much);
		}
}

static void aurora(scene *s)
{
	const rgb green = INK(AURORA_GREEN), violet = INK(AURORA_VIOLET);
	const float t = (float)s->ms;

	for (int x = 0; x < s->w; x++) {
		const float fx = (float)x, live = .5f + .5f * sinf(fx / 31 + t / 11000) * sinf(fx / 13 - t / 17000 + 1);
		const float y0 = (float)s->h * .07f + 6 * sinf(fx / 23 + t / 9000) + 4 * sinf(fx / 9 - t / 5200);
		const int len = 20 + (int)(9 * sinf(fx / 15 + t / 7000));
		/* Its rays: some columns are brighter, and the bright ones wander */
		const float ray = .55f + .45f * part((uint32_t)(x / 2) + (uint32_t)(t / 1900) * 131u, 351);

		if (live < .22f) continue;
		for (int y = 0; y < len; y++) {
			const float k = (float)y / (float)len, a = live * ray * (k < .2f ? k / .2f : 1 - (k - .2f) / .8f);

			if (a * 1.1f > weave(x, (int)y0 + y)) over(s, x, (int)y0 + y, mix(violet, green, fminf(1, k * 2.2f)), .5f * s->stars);
		}
	}
}

static void put_sprite(scene *s, const char *const *rows, int w, int h, int x0, int y0, rgb light);

static void balloon(scene *s, float k)
{
	/* Over the valley from left to right, in six minutes */
	const int cx = (int)(-12 + k * (float)(s->w + 24)), cy = s->h * 55 / 100 + (int)lroundf(2 * sinf(k * 40));

	put_sprite(s, PIXEL_THINGS_CLOCK_BALLOON, PIXEL_THINGS_CLOCK_BALLOON_W, PIXEL_THINGS_CLOCK_BALLOON_H, cx - 6, cy - 7, s->light);
	/* Its burner, now and then: dark between */
	if (s->ms / 400u % 5u >= 2) put(s, cx, cy + 5, lit(INK(BASKET), s->light));
	else put(s, cx, cy + 5, INK(EMBER));
}

static void sleigh(scene *s, float k)
{
	/* Across the top of the night, once */
	const int w = PIXEL_THINGS_CLOCK_SLEIGH_W, x0 = (int)(-(float)w + k * (float)(s->w + 2 * w)), y0 = s->h * 52 / 100 - (int)(sinf(k * TAU / 2) * 8);
	const rgb dark = mix(s->top, (rgb){ 0, 0, 0 }, .55f);

	for (int y = 0; y < PIXEL_THINGS_CLOCK_SLEIGH_H; y++)
		for (int x = 0; x < w; x++)
			if (PIXEL_THINGS_CLOCK_SLEIGH[y][x] != '.') put(s, x0 + x, y0 + y - (int)((float)x * .12f), dark);
	/* A little light behind it */
	for (int i = 0; i < 6; i++) over(s, x0 - 2 - i * 3, y0 + 5 + (int)(roll((uint32_t)i, s->ms / 200u) % 3), INK(SPARK), .8f - (float)i * .12f);
}

static void plane(scene *s, float k)
{
	/* Maringa's airport is a few minutes from its middle: one goes over on the hour */
	const int x = (int)(-10 + k * (float)(s->w + 20)), y = s->h * 52 / 100 - (int)(k * 6);
	if (s->stars < .5f) {
		put_sprite(s, PIXEL_THINGS_CLOCK_PLANE, PIXEL_THINGS_CLOCK_PLANE_W, PIXEL_THINGS_CLOCK_PLANE_H, x, y - 1, s->light);
		for (int i = 1; i < 26; i++) over(s, x - i, y + i / 9, (rgb){ 255, 255, 255 }, .5f * (1 - (float)i / 26));
	} else {
		over(s, x + 6, y, (rgb){ 255, 255, 255 }, s->ms / 250u % 4u ? .25f : 1);
		over(s, x, y, INK(LAMP_RED), s->ms / 500u % 2u ? 1 : .2f);
		over(s, x + 3, y + 1, INK(LAMP_GREEN), .9f);
	}
}

/* How far a thing that takes `ms` is, 0 to 1, in the minute that begins an hour, or -1 */
static float on_the_hour(const scene *s, uint32_t ms)
{
	const struct tm *tm = &s->now->tm;
	const uint32_t t = (uint32_t)tm->tm_sec * 1000u + s->now->sub;

	return tm->tm_min == 0 && t < ms ? (float)t / (float)ms : -1;
}

void clockmore_back(scene *s)
{
	float k;

	if ((s->sky & SKY_AURORA) && s->stars > .4f) aurora(s);
	if (s->wx == WX_RAINBOW) rainbow(s, s->much);
	if (s->sky & SKY_BALLOON) balloon(s, ((float)(s->now->tm.tm_min - 10) * 60 + (float)s->now->tm.tm_sec) / 360);
	if (s->now->south && (k = on_the_hour(s, 30000)) >= 0) plane(s, k);
	/* Lightning: a bolt for a moment, then the sky lit twice */
	if (s->flash >= 0 && s->flash < 260) {
		const uint32_t slot = s->ms / 9000u;
		int x = s->w / 8 + (int)(roll(slot, 361) % (uint32_t)(s->w * 3 / 4)), y = 0;

		while (y < s->h * 72 / 100) {
			const int step = (int)(roll(slot * 97u + (uint32_t)y, 362) % 5) - 2;

			for (int j = 0; j < 3; j++, y++) {
				put(s, x, y, INK(WHITE));
				over(s, x - 1, y, INK(ICE), .4f);
				over(s, x + 1, y, INK(ICE), .4f);
			}
			x += step;
			if (step) put(s, x - (step > 0), y - 1, INK(WHITE));
		}
	}
	if (s->day == DAY_NEWYEAR || s->day == DAY_CITY) {
		const struct tm *tm = &s->now->tm;
		/* A few before midnight, all of them after it; on the city's day, from eight to ten past */
		const bool full = s->day == DAY_NEWYEAR ? tm->tm_hour == 0 && tm->tm_min < 15 : tm->tm_hour == 20 && tm->tm_min < 10;

		if (full || s->day == DAY_NEWYEAR) fireworks(s, full ? 620u : 4200u);
	}
	if (s->day == DAY_XMAS) {
		const struct tm *tm = &s->now->tm;

		if (tm->tm_mday == 25 && tm->tm_hour == 0 && tm->tm_min == 0 && tm->tm_sec < 40) sleigh(s, ((float)tm->tm_sec * 1000 + (float)s->now->sub) / 40000);
	}
}

/* ---- on the land ------------------------------------------------------------------------ */

/* The valley's train on the hour: along the hill, behind its pines */
void clockmore_far(scene *s)
{
	const float k = s->now->south ? -1 : on_the_hour(s, 40000);
	const rgb dark = mix(s->near, (rgb){ 0, 0, 0 }, .45f), lamp = INK(WINDOW);
	const int head = (int)((float)s->w + 8 - k * (float)(s->w + 60));

	if (k < 0) return;
	for (int car = 0; car < 5; car++) {
		const char *const *rows = car ? PIXEL_THINGS_CLOCK_TRAIN_CAR : PIXEL_THINGS_CLOCK_TRAIN_ENGINE;
		const int x0 = head + car * 9, len = car ? PIXEL_THINGS_CLOCK_TRAIN_CAR_W : PIXEL_THINGS_CLOCK_TRAIN_ENGINE_W, high = car ? PIXEL_THINGS_CLOCK_TRAIN_CAR_H : PIXEL_THINGS_CLOCK_TRAIN_ENGINE_H;

		for (int x = 0; x < len; x++) {
			const int gx = x0 + x, foot = (int)clockplace_hill(gx < 0 ? 0 : gx >= s->w ? s->w - 1 : gx, s->h) - 1;

			for (int y = 0; y < high; y++) {
				const char l = rows[y][x];
				rgb c;

				if (!letter(l, &c)) continue;
				/* Its windows are lit by night; the engine is as dark as the hills */
				if (l == 'y') c = s->stars > .08f ? lamp : mix(dark, s->light, .3f);
				else c = car ? lit(c, s->light) : dark;
				put(s, gx, foot - (high - 1 - y), c);
			}
			put(s, gx, foot + 1, mix(dark, (rgb){ 0, 0, 0 }, .3f));
		}
	}
	/* Its smoke, a puff a second, left behind where it was */
	for (int i = 0; i < 7; i++) {
		const float age = fmodf((float)s->ms / 1000 + (float)i * .37f, 2.6f) / 2.6f;
		const int px = head + 1 + (int)(age * 24), py = (int)clockplace_hill(head + 1 < 0 ? 0 : head + 1 >= s->w ? s->w - 1 : head + 1, s->h) - 7 - (int)(age * 9);

		over(s, px, py, mix(lit(INK(SMOKE), s->light), s->mid, .3f), (1 - age) * .75f);
		if (age > .3f) over(s, px + 1, py, mix(lit(INK(SMOKE), s->light), s->mid, .3f), (1 - age) * .5f);
	}
}

static void put_sprite(scene *s, const char *const *rows, int w, int h, int x0, int y0, rgb light)
{
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			rgb c;

			if (letter(rows[y][x], &c)) put(s, x0 + x, y0 + y, lit(c, light));
		}
}

static int land_row(const scene *s, int x)
{
	return (int)grass_top(x < 0 ? 0 : x >= s->w ? s->w - 1 : x, s->w, s->h) + 3;
}

/* A string of small lights that take turns */
static void fairy(scene *s, int x, int y, int i)
{
	const rgb c = hue((uint32_t)i);
	const bool on = (s->ms / 500u + (uint32_t)i) % 3u != 0;

	put(s, x, y, on ? c : mix(c, (rgb){ 0, 0, 0 }, .6f));
	if (on && s->stars > .3f)
		for (int k = 0; k < 4; k++) over(s, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), c, .28f);
}

void clockmore_land(scene *s)
{
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, .3f);
	const int hx = s->w * 27 / 100;

	if (s->day == DAY_XMAS) {
		if (s->now->south) {
			/* Round the two palms before the cathedral */
			for (int i = 0; i < 2; i++) {
				const int cx = s->w * 78 / 100, px = i ? cx + PIXEL_THINGS_CLOCK_CATHEDRAL_W / 2 + 6 : cx - PIXEL_THINGS_CLOCK_CATHEDRAL_W / 2 - 7, foot = (int)grass_top(cx, s->w, s->h) - 4;

				for (int k = 0; k < 6; k++) fairy(s, px + (k & 1 ? 1 : -1), foot - 1 - k * 2, k + i * 3);
			}
		} else {
			/* Along the cabin's roof, and a pine beside it with a star */
			const int x0 = s->w * 76 / 100, foot = (int)clockplace_hill(x0 + PIXEL_THINGS_CLOCK_CABIN_W / 2, s->h) + 3, y0 = foot - PIXEL_THINGS_CLOCK_CABIN_H;
			const int tx = x0 - 9, tf = (int)clockplace_hill(tx, s->h) + 2;

			for (int k = 0; k < 8; k++) fairy(s, x0 + 1 + k * 2, y0 + 8, k);
			for (int k = 0; k < 6; k++) fairy(s, tx + ((k * 5) % 7) - 3 + k / 3, tf - 3 - k * 2 + (k & 1), k + 2);
			put(s, tx, tf - 17, INK(SPARK));
			for (int k = 0; k < 4; k++) over(s, tx + (k == 0) - (k == 1), tf - 17 + (k == 2) - (k == 3), INK(SPARK), .6f);
		}
	}
	if (s->day == DAY_HALLOWEEN && !s->now->south) {
		const int x0 = s->w * 76 / 100, foot = (int)clockplace_hill(x0 + PIXEL_THINGS_CLOCK_CABIN_W / 2, s->h) + 3;

		for (int i = 0; i < 2; i++) {
			const int px = x0 + (i ? PIXEL_THINGS_CLOCK_CABIN_W + 1 : -11), py = foot - PIXEL_THINGS_CLOCK_PUMPKIN_H + 2 + i;

			for (int y = 0; y < PIXEL_THINGS_CLOCK_PUMPKIN_H; y++)
				for (int x = 0; x < PIXEL_THINGS_CLOCK_PUMPKIN_W; x++) {
					const char l = PIXEL_THINGS_CLOCK_PUMPKIN[y][x];
					rgb c;

					if (!letter(l, &c)) continue;
					/* Its face is a candle's light from dusk */
					if (l == 's' && s->stars > .08f) c = s->ms / 130u % 7u ? INK(FLAME_2) : INK(EMBER);
					else c = lit(c, light);
					put(s, px + x, py + y, c);
				}
		}
	}
	if (s->day == DAY_JUNINA) {
		static const rgb FLAG[5] = { { PIXEL_CLOCK_INK_RED }, { PIXEL_CLOCK_INK_IPE_YELLOW }, { PIXEL_CLOCK_INK_BLUE }, { PIXEL_CLOCK_INK_LIME }, { PIXEL_CLOCK_INK_WHITE } };
		const int a = s->w * 40 / 100, b = s->w * 66 / 100, top = land_row(s, a) - 34;
		const rgb pole = lit(INK(POLE), light);

		/* Little flags on a line between two bamboo poles */
		for (int y = top; y < land_row(s, a); y++) put(s, a, y, pole);
		for (int y = top; y < land_row(s, b); y++) put(s, b, y, pole);
		for (int x = a + 1; x < b; x++) {
			const float k = (float)(x - a) / (float)(b - a);
			const int y = top + 1 + (int)lroundf(4 * k * (1 - k) * 6), i = (x - a - 1) / 4, in = (x - a - 1) % 4;
			const int lean = sinf((float)s->ms / 600 + (float)i * .8f) > .6f;

			put(s, x, y, lit(INK(CORD), light));
			if (in == 3) continue;
			for (int j = 1; j <= (in == 1 ? 3 : 2); j++) put(s, x + (j == 3 ? lean : 0), y + j, lit(FLAG[i % 5], light));
		}
		/* The bonfire */
		{
			const int cx = hx + 52, gy = land_row(s, cx);

			if (s->stars > .08f)
				for (int y = -16; y <= 4; y++)
					for (int x = -18; x <= 18; x++) {
						const float d = sqrtf((float)(x * x) + (float)(y * y) * 2.2f);

						if (d > 2 && (1 - d / 19) * .6f > weave(cx + x, gy + y)) over(s, cx + x, gy + y, INK(EMBER), .26f * s->stars);
					}
			put_sprite(s, PIXEL_THINGS_CLOCK_LOGS, PIXEL_THINGS_CLOCK_LOGS_W, PIXEL_THINGS_CLOCK_LOGS_H, cx - 4, gy - 2, light);
			for (int x = -3; x <= 3; x++) {
				const int high = 3 + (int)(roll((uint32_t)(x + 9) + s->ms / 110u * 31u, 371) % 5) + (3 - abs(x)) * 2;

				for (int y = 0; y < high; y++) {
					const float k = (float)y / (float)high;

					put(s, cx + x, gy - 2 - y, k < .3f && abs(x) < 2 ? INK(FLAME_1) : k < .55f ? INK(FLAME_2) : k < .8f ? INK(FLAME_3) : INK(FLAME_4));
				}
			}
			for (int i = 0; i < 5; i++) {
				const float k = fmodf((float)s->ms / 1700 + (float)i * .23f, 1);

				over(s, cx + (int)(6 * sinf(k * 9 + (float)i * 2)), gy - 12 - (int)(k * 22), INK(EMBER), (1 - k) * .9f);
			}
		}
	}
	if (s->day == DAY_EASTER) {
		/* Eggs in the meadow, half in the grass */
		for (int i = 0; i < 7; i++) {
			const int x = (int)((.06f + .9f * part((uint32_t)i, 381)) * (float)s->w), y = land_row(s, x) + 1 + (int)(roll((uint32_t)i, 382) % 6);
			const rgb own = lit(hue((uint32_t)i + 1), light);

			if (abs(x - hx) < 26) continue;
			for (int r = 0; r < PIXEL_THINGS_CLOCK_EGG_H - 1; r++)
				for (int k = 0; k < PIXEL_THINGS_CLOCK_EGG_W; k++) {
					const char l = PIXEL_THINGS_CLOCK_EGG[r][k];
					rgb c;

					if (letter(l, &c)) put(s, x - 2 + k, y - 3 + r, l == 'l' ? own : lit(c, light));
				}
			over(s, x - 2, y, mix(s->grass, s->light, .2f), 1);
			over(s, x + 2, y, mix(s->grass, s->light, .2f), 1);
		}
	}
	if (s->day == DAY_BIRTHDAY) {
		const int w = PIXEL_THINGS_CLOCK_CAKE_W, h = PIXEL_THINGS_CLOCK_CAKE_H, cx = hx + 30, y0 = land_row(s, cx) - h + 1;

		put_sprite(s, PIXEL_THINGS_CLOCK_CAKE, w, h, cx - w / 2, y0, light);
		/* Its candle's flame */
		put(s, cx, y0, s->ms / 140u % 5u ? INK(FLAME_2) : INK(EMBER));
		over(s, cx, y0 - 1, INK(SPARK), s->ms / 140u % 3u ? .8f : .3f);
		/* Two balloons on a string each */
		for (int i = 0; i < 2; i++) {
			const int bx = cx + 9 + i * 7 + (int)lroundf(sinf((float)s->ms / 900 + (float)i * 2)), by = y0 - 16 + i * 4;
			const rgb c = lit(i ? INK(WHITE) : INK(LIME), light);

			for (int y = -3; y <= 3; y++)
				for (int x = -2; x <= 2; x++)
					if (x * x * 2 + y * y <= 10) put(s, bx + x, by + y, x > 0 && y > 0 ? mix(c, (rgb){ 0, 0, 0 }, .16f) : c);
			for (int y = 4; by + y < land_row(s, bx); y++) over(s, cx + 9 + i * 7 + (y < 8 ? (bx - cx - 9 - i * 7) : 0), by + y, lit(INK(CORD), light), .8f);
		}
	}
}

/* ---- in front of it all ---------------------------------------------------------------------- */

/* The day's words are read on the sky: no drop and no flake goes behind them, as no star does */
static bool on_words(const scene *s, int x, int y)
{
	return abs(y - clockscene_words_row(s->h) - 4) < 8 && abs(x - s->w / 2) < 60;
}

void clockmore_front(scene *s)
{
	if ((s->wx == WX_RAIN || s->wx == WX_STORM) && s->much > 0) {
		const int n = (int)((float)s->w * (s->wx == WX_STORM ? 1.5f : .95f) * s->much), room = s->h + 12;
		const rgb drop = mix(s->light, INK(RAIN), .6f);

		for (int i = 0; i < n; i++) {
			const float speed = 64 + 34 * part((uint32_t)i, 391);
			const int y = (int)fmodf((float)s->ms * speed / 1000 + part((uint32_t)i, 392) * (float)room, (float)room) - 6;
			const int x = (int)(part((uint32_t)i, 393) * (float)(s->w + 30)) - y / 4;
			const int foot = (int)((float)s->h * (.82f + .18f * part((uint32_t)i, 394)));

			if (y >= foot) {
				/* Where it lands, a cell each side for a moment */
				if (y < foot + 4 && y > s->h * 86 / 100) over(s, x - 1, foot, drop, .3f), over(s, x + 1, foot, drop, .3f);
				continue;
			}
			if (on_words(s, x, y)) continue;
			over(s, x, y, drop, .42f);
			over(s, x, y - 1, drop, .34f);
			over(s, x + (y & 1), y - 2, drop, .22f);
		}
	}
	if (s->wx == WX_SNOW && s->much > 0) {
		const int n = (int)((float)s->w * .8f * s->much);

		for (int i = 0; i < n; i++) {
			const float speed = 5 + 5 * part((uint32_t)i, 401);
			const int y = (int)fmodf((float)s->ms * speed / 1000 + part((uint32_t)i, 402) * (float)s->h, (float)s->h);
			const int x = (int)(part((uint32_t)i, 403) * (float)s->w + 3 * sinf((float)s->ms / (700 + 600 * part((uint32_t)i, 404)) + (float)i));

			if (on_words(s, x, y)) continue;
			over(s, x, y, (rgb){ 255, 255, 255 }, part((uint32_t)i, 405) > .4f ? .95f : .6f);
			if (part((uint32_t)i, 406) > .86f) over(s, x + 1, y, (rgb){ 255, 255, 255 }, .7f), over(s, x, y + 1, (rgb){ 255, 255, 255 }, .7f);
		}
	}
	if (s->wx == WX_FOG && s->much > 0) {
		const rgb mist = mix(lit(INK(SMOKE), s->light), s->low, .3f);

		/* Long thin banks of it along the foot of the hills, each drifting at its own pace */
		for (int b = 0; b < 5; b++) {
			const int y0 = s->h * (64 + b * 6) / 100;

			for (int x = 0; x < s->w; x++) {
				const float n = ridge((float)x + (float)s->ms / (float)(500 + 170 * b) + (float)b * 53, 29, 411 + (uint32_t)b);
				const int high = (int)((n - .3f) * 9 * s->much);

				for (int y = 0; y < high; y++) over(s, x, y0 - y / 2 + (y & 1 ? y / 2 + 1 : 0), mist, y == high - 1 || y == high - 2 ? .3f : .62f);
			}
		}
	}
	/* What the trees let go of: Maringa's flowers in their months, the valley's leaves in autumn */
	{
		const bool leaves = !s->now->south && s->season == SEASON_AUTUMN;
		rgb c = { 0, 0, 0 };
		int n = 0;

		if (leaves) n = 9;
		else if (s->now->south) {
			const int m = s->month;

			n = 8;
			if (m >= 5 && m <= 7) c = INK(IPE_PINK);          /* ipe-roxo and ipe-rosa */
			else if (m == 8) c = INK(IPE_YELLOW);                 /* ipe-amarelo */
			else if (m == 9 || m == 10) c = INK(IPE_YELLOW);      /* sibipiruna */
			else if (m == 11 || m == 0) c = INK(FLAMBOYANT);       /* flamboyant */
			else n = 0;
		}
		for (int i = 0; i < n; i++) {
			const float k = fmodf((float)s->ms / (6000 + 3000 * part((uint32_t)i, 421)) + part((uint32_t)i, 422), 1);
			const int x = (int)(part((uint32_t)i, 423) * (float)s->w + 5 * sinf(k * 11 + (float)i) + k * (leaves ? 16 : 5));
			const int y = (int)((float)s->h * (leaves ? .70f : .74f) + k * (float)s->h * .2f);

			if (leaves) c = i % 3 ? INK(LEAF_1) : INK(LEAF_2);
			over(s, x, y, lit(c, s->light), k > .85f ? (1 - k) / .15f : 1);
		}
	}
	/* Lightning lights everything, twice */
	if (s->flash >= 0 && (s->flash < 110 || (s->flash > 200 && s->flash < 290))) {
		for (int y = 0; y < s->h; y++)
			for (int x = 0; x < s->w; x++) over(s, x, y, INK(NOTE), y < s->h * 80 / 100 ? .34f : .2f);
	}
}
