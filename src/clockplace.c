/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock screensaver's places: a valley under mountains, and Maringa, where
 * Zyper is from. See src/clockscene_in.h. */
#include "clockscene_in.h"

/* ---- the valley ------------------------------------------------------------- */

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

float clockplace_hill(int x, int h)
{
	return hill_top(x, h);
}

static void pine(scene *s, int x, int foot, int high, rgb c)
{
	const rgb light = mix(c, s->light, .22f), dark = mix(c, (rgb){ 0, 0, 0 }, .22f);
	const rgb snow = lit(INK(SNOW), mix(s->light, (rgb){ 255, 255, 255 }, .35f));

	put(s, x, foot - 1, dark);
	put(s, x, foot, dark);
	for (int y = 0; y < high; y++) {
		/* Three skirts, each wider than the one over it */
		const int tier = high / 3 + 1, half = y / tier + (y % tier) * 3 / (tier + 1);

		for (int k = -half; k <= half; k++) {
			/* Snow lies on each skirt's top, and down its side to the light */
			const bool white = s->season == SEASON_WINTER && (y % tier == 0 || (k < 0 && y % tier == 1) || y == 0);

			put(s, x + k, foot - 1 - high + y, white ? (k > 0 ? mix(snow, c, .3f) : snow) : k < 0 ? light : k > half / 2 ? dark : c);
		}
	}
}

static void mountains(scene *s)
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
		/* One in four is a larch, which goes gold in autumn and bare-brown in winter */
		if (roll((uint32_t)x, 64) % 4 == 0 && (s->season == SEASON_AUTUMN || s->season == SEASON_WINTER))
			pine(s, at, (int)hill_top(at, s->h) + 2, high, s->season == SEASON_AUTUMN ? lit(INK(LARCH_GOLD), s->light) : lit(INK(LARCH_BARE), s->light));
		else
			pine(s, at, (int)hill_top(at, s->h) + 2, high, mix(s->season == SEASON_WINTER ? lit(INK(PINE_WINTER), s->light) : s->hill, (rgb){ 10, 26, 34 }, .34f));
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
			else if (l == 'B' && s->season == SEASON_WINTER && x != 12 && x != 13 && (PIXEL_THINGS_CLOCK_CABIN[y - 1][x] == '.' || PIXEL_THINGS_CLOCK_CABIN[y - 2][x] == '.' || PIXEL_THINGS_CLOCK_CABIN[y - 1][x] == 'd'))
				c = lit(INK(SNOW), mix(s->light, (rgb){ 255, 255, 255 }, .35f));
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
		const rgb c = mix(lit(INK(SMOKE), s->light), s->mid, .3f);

		for (int dy = -r; dy <= r; dy++)
			for (int dx = -r; dx <= r; dx++)
				if (!(dx && dy)) over(s, x + dx, y + dy, c, (1 - up) * .7f);
	}
}

/* ---- Maringa, Parana ------------------------------------------------------------
 *
 * A city planted in a forest: the towers of its middle over the trees that
 * line every street, the cathedral's cone, imperial palms, and flamboyants,
 * which are red with flowers in December. */

/* The towers, `row` 0 the far ones: each its own width, height and windows */
static void towers(scene *s, int row)
{
	const int foot = s->h * 80 / 100, step = row ? 13 : 9;
	const rgb lamp = { 255, 214, 130 }, wall = row ? mix(s->near, s->far, .35f) : mix(s->far, s->low, .30f);

	for (int k = -1; k * step < s->w + step; k++) {
		const uint32_t id = (uint32_t)(k + 50) + (uint32_t)row * 1000u;
		const int w = step - 3 - (int)(roll(id, 91) % 3), x0 = k * step + (int)(roll(id, 92) % 3);
		/* The middle of the city is higher than its edges */
		const float mid = 1 - fabsf((float)x0 / (float)s->w - .52f) * 1.1f;
		const int high = (int)((float)s->h * (row ? .10f + .10f * part(id, 93) : .12f + .15f * part(id, 93)) * mid), y0 = foot - high;

		if (part(id, 94) < (row ? .42f : .12f)) continue;
		for (int y = y0; y <= foot; y++)
			for (int x = 0; x < w; x++) {
				const bool pane = x > 0 && x < w - 1 && (x & 1) && y > y0 + 1 && ((y - y0) & 1);
				rgb c = x == 0 ? mix(wall, s->light, .22f) : x >= w - 2 ? mix(wall, (rgb){ 0, 0, 0 }, .10f) : wall;

				if (pane) {
					/* A window or two goes on or off in a minute */
					const uint32_t win = id * 977u + (uint32_t)(y - y0) * 31u + (uint32_t)x;
					const bool on = s->stars > .08f && part(win, 95 + (s->ms / 1000u + roll(win, 96) % 60u) / 60u) < (s->hour > 1 && s->hour < 5.5f ? .10f : .42f);

					c = on ? mix(c, lamp, .35f + .55f * s->stars) : mix(c, s->top, .22f);
				}
				put(s, x0 + x, y, c);
			}
		/* An aerial on some */
		if (part(id, 97) > .7f) {
			put(s, x0 + w / 2, y0 - 1, wall);
			put(s, x0 + w / 2, y0 - 2, wall);
		}
	}
}

/* A round tree with its foot at `foot`; `bloom` is its flowers', or its own
 * green's lighter */
static void tree(scene *s, int cx, int foot, int r, rgb leaf, rgb bloom, float much, uint32_t seed)
{
	const rgb dark = mix(leaf, (rgb){ 0, 0, 0 }, .26f), trunk = lit((rgb){ 104, 78, 60 }, s->light);
	const int cy = foot - r - 2;

	for (int y = cy; y <= foot; y++) put(s, cx, y, trunk);
	for (int y = -r; y <= r * 3 / 4; y++)
		for (int x = -r - 2; x <= r + 2; x++) {
			/* Wider than it is high, its edge in clumps */
			const float d = sqrtf((float)(x * x) * .72f + (float)(y * y)) + 1.3f * (part((uint32_t)((x + 40) / 2) * 41u + (uint32_t)((y + 40) / 2), seed) - .5f);
			rgb c;

			if (d > (float)r) continue;
			c = (float)(x + 2 * y) > (float)r * .9f ? dark : leaf;
			if (y < r / 3 && part((uint32_t)(x + 64) * 131u + (uint32_t)(y + 64), seed + 7) < much) c = (x + y) > 1 ? mix(bloom, (rgb){ 0, 0, 0 }, .16f) : bloom;
			put(s, cx + x, cy + y, c);
		}
}

static void streets(scene *s)
{
	const rgb green = mix(s->hill, s->near, .45f), far = mix(s->near, s->hill, .35f);
	const rgb red = lit(INK(FLAMBOYANT), s->light), gold = lit(INK(IPE_YELLOW), s->light);

	/* The far trees are one long crown */
	for (int x = 0; x < s->w; x++) {
		const int top = (int)((float)s->h * .765f - 5 * ridge((float)x, 7, 98) - 2 * ridge((float)x, 3, 99));

		for (int y = top; y < s->h * 87 / 100; y++) put(s, x, y, y - top < 2 ? mix(far, s->light, .10f) : part((uint32_t)(x * 7 + y * 131), 100) > .8f ? mix(far, (rgb){ 0, 0, 0 }, .10f) : far);
	}
	/* The near ones stand apart, one in three in flower */
	for (int k = 0; k * 15 < s->w + 10; k++) {
		const uint32_t id = (uint32_t)k;
		const int x = k * 15 + (int)(roll(id, 101) % 6), foot = (int)((float)s->h * .855f), r = 5 + (int)(roll(id, 102) % 3);
		const int kind = (int)(roll(id, 103) % 6), m = s->month;
		const rgb leaf = mix(green, s->light, .16f);

		/* Each kind in the months it flowers in Maringa: flamboyants from November to January, yellow ipes
		 * from July to September, pink ipes from June to September, sibipirunas and jacarandas in spring */
		if (kind < 2 && (m >= 10 || m == 0)) tree(s, x, foot, r, green, red, m == 11 ? .78f : .6f, 110u + id);
		else if (kind == 2 && m >= 6 && m <= 8) tree(s, x, foot, r, mix(green, gold, .25f), gold, m == 7 ? .86f : .6f, 110u + id);
		else if (kind == 3 && m >= 5 && m <= 8) tree(s, x, foot, r, mix(green, lit(INK(IPE_PINK), s->light), .25f), lit(INK(IPE_PINK), s->light), m == 6 || m == 7 ? .86f : .6f, 110u + id);
		else if (kind == 4 && m >= 8 && m <= 10) tree(s, x, foot, r, green, lit(INK(IPE_YELLOW), s->light), .5f, 110u + id);
		else if (kind == 5 && m >= 8 && m <= 10) tree(s, x, foot, r, green, lit(INK(JACARANDA), s->light), .62f, 110u + id);
		else tree(s, x, foot, r, green, leaf, .20f, 110u + id);
	}
}

static void lawn(scene *s)
{
	const rgb stone = lit((rgb){ 214, 190, 164 }, s->light), earth = lit((rgb){ 168, 84, 54 }, s->light);

	for (int x = 0; x < s->w; x++) {
		const int h0 = (int)((float)s->h * .855f), g0 = (int)grass_top(x, s->w, s->h);

		for (int y = h0; y < s->h; y++) {
			rgb c;

			if (y >= g0) c = y == g0 ? mix(s->grass, s->light, .28f) : (float)(y - g0 - 5) / 3 > weave(x, y) ? mix(s->grass, (rgb){ 0, 0, 0 }, (float)(y - g0 - 10) / 3 > weave(x, y) ? .20f : .11f) : s->grass;
			else if (y == h0) c = mix(s->hill, s->light, .2f);
			/* The square before the cathedral, edged with the region's red earth */
			else if (y >= g0 - 3) c = y == g0 - 1 ? earth : ((x + y * 3) % 9) ? stone : mix(stone, (rgb){ 0, 0, 0 }, .10f);
			else c = s->hill;
			put(s, x, y, c);
		}
	}
}

#define CATHEDRAL_W PIXEL_THINGS_CLOCK_CATHEDRAL_W
#define CATHEDRAL_H PIXEL_THINGS_CLOCK_CATHEDRAL_H

#define FLOOD_MS 10000u   /* each of its floodlights' colors */
#define CROSS_H 4   /* the sprite's rows that are its cross, and its steps */
#define STEPS_H 2

/* The color of its floodlights, which goes slowly from one to the next */
static rgb floodlight(uint32_t ms)
{
	static const rgb COLOR[] = { { 40, 104, 255 }, { 172, 88, 240 }, { 248, 80, 160 }, { 255, 150, 64 }, { 60, 208, 140 }, { 44, 190, 236 } };
	const uint32_t n = sizeof COLOR / sizeof *COLOR, at = ms / FLOOD_MS;
	const float t = (float)(ms % FLOOD_MS) / FLOOD_MS, k = t < .6f ? 0 : (t - .6f) / .4f;

	return mix(COLOR[at % n], COLOR[(at + 1) % n], k * k * (3 - 2 * k));
}

static void cathedral(scene *s)
{
	const int cx = s->w * 78 / 100, x0 = cx - CATHEDRAL_W / 2, foot = (int)grass_top(cx, s->w, s->h) - 4, y0 = foot - CATHEDRAL_H + 1;
	const float night = s->stars > .08f ? .35f + .65f * s->stars : 0;
	const rgb flood = floodlight(s->now->ms);

	for (int i = 0; i < 2; i++) {
		const int px = i ? cx + CATHEDRAL_W / 2 + 6 : cx - CATHEDRAL_W / 2 - 7;

		sprite(s, PIXEL_THINGS_CLOCK_PALM, PIXEL_THINGS_CLOCK_PALM_W, PIXEL_THINGS_CLOCK_PALM_H, px - PIXEL_THINGS_CLOCK_PALM_W / 2, foot - PIXEL_THINGS_CLOCK_PALM_H + 1, 1);
	}
	/* By night the floodlights' color is on it, and a glow of it round it */
	for (int y = -4; night > 0 && y < CATHEDRAL_H; y++)
		for (int x = -9; x < CATHEDRAL_W + 9; x++) {
			const float up = (float)(CATHEDRAL_H - y) / CATHEDRAL_H, side = fabsf((float)(x - CATHEDRAL_W / 2)) / (5 + 15 * (1 - up));

			if ((1.15f - side) * .42f * (1.1f - up * .6f) > weave(x0 + x, y0 + y)) over(s, x0 + x, y0 + y, flood, .2f * night);
		}
	for (int y = 0; y < CATHEDRAL_H; y++)
		for (int x = 0; x < CATHEDRAL_W; x++) {
			const char l = PIXEL_THINGS_CLOCK_CATHEDRAL[y][x];
			const float up = 1 - (float)y / CATHEDRAL_H;
			float face;
			rgb c;

			if (!letter(l, &c)) continue;
			if (strchr("pytL", l)) {
				/* Its stained glass: dark from outside, lit from inside by night */
				const rgb g = l == 'p' ? (rgb){ 224, 74, 58 } : l == 'y' ? (rgb){ 255, 184, 72 } : l == 't' ? (rgb){ 92, 158, 236 } : (rgb){ 120, 196, 104 };

				put(s, x0 + x, y0 + y, mix(lit(mix((rgb){ 74, 98, 134 }, g, .1f), s->light), g, night * .95f));
				continue;
			}
			c = lit(c, s->light);
			if (y < CROSS_H) {
				c = mix(c, (rgb){ 244, 244, 255 }, night);
			} else if (y < CATHEDRAL_H - STEPS_H && l != 's') {
				/* The middle face takes the light the most, the far one the least */
				face = (l == 'w' ? 1 : l == 'W' ? .74f : l == 'g' ? .56f : .38f) * (1.04f - .3f * up);
				c = mix(c, mix((rgb){ 8, 8, 24 }, flood, face), night * .95f);
			}
			put(s, x0 + x, y0 + y, c);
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
		if (p < (s->season == SEASON_SPRING ? .22f : s->season == SEASON_WINTER && !s->now->south ? 0 : .10f)) {
			const int y = g0 + 3 + (int)(roll((uint32_t)x, 72) % 8);
			const rgb c = lit(BLOOM[roll((uint32_t)x, 73) % 3], s->light);

			put(s, x, y, c);
			put(s, x, y + 1, mix(s->grass, (rgb){ 0, 0, 0 }, .3f));
		}
	}
	/* Fireflies: not in the valley's winter, nor in the rain, nor while they are busy with him */
	if (s->stars > .5f && !(s->season == SEASON_WINTER && !s->now->south) && !((s->wx == WX_RAIN || s->wx == WX_STORM || s->wx == WX_SNOW) && s->much > .3f) && !clockzyper_has_flies(s->egg))
		for (int i = 0; i < FIREFLIES; i++) {
			float glow;
			int x, y;

			clockplace_firefly(s, i, &x, &y, &glow);
			if (glow <= 0) continue;
			over(s, x, y, INK(FIREFLY), glow);
			for (int k = 0; k < 4; k++) over(s, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), INK(LIME), glow * .3f);
		}
}

void clockplace_firefly(const scene *s, int i, int *x, int *y, float *glow)
{
	const float t = (float)s->ms / 2600 + (float)i * 1.7f;

	*glow = sinf(t * 1.9f + (float)i);
	*x = (int)((.06f + .88f * part((uint32_t)i, 74)) * (float)s->w + 7 * sinf(t * .7f));
	*y = (int)((float)s->h * .87f - 9 * part((uint32_t)i, 75) + 3 * sinf(t));
}

void clockplace_draw(scene *s)
{
	if (s->now->south) {
		towers(s, 0);
		towers(s, 1);
		streets(s);
		lawn(s);
		cathedral(s);
	} else {
		mountains(s);
		clockmore_far(s);
		woods(s);
		cabin(s);
	}
	meadow(s);
}
