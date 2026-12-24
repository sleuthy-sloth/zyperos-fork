/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLOCKSCENE_IN_H
#define ZYPEROS_CLOCKSCENE_IN_H

/* What the clock screensaver's parts share (src/clockscene.h is what the
 * launcher uses): its cells, their colors, chance that is the same each time,
 * a sprite in the hour's light, and the ground's line. */
#include "clockart.h"
#include "clockscene.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TAU 6.28318530718f

typedef struct { int r, g, b; } rgb;

/* One of the clock's own colors, by its name in design/pixel/clock-colors.txt */
#define INK(name) ((rgb){ PIXEL_CLOCK_INK_##name })

typedef struct {
	uint32_t *px;
	int w, h;
	uint32_t ms;
	float hour;                  /* 0 to 24 */
	rgb top, mid, low, far, near, hill, grass, light;
	float stars;                 /* 0 by day to 1 by night */
	const clockscene_now *now;
	int lift[5];                 /* each digit's, and the colon's: cells up, when he bumps it */
	/* The season, the weather and the day (src/clockmore.c) */
	int month, season, wx, day, hat, egg;
	unsigned sky;
	float much;                  /* how far the weather is in, 0 to 1 */
	float flash;                 /* ms since lightning, or -1 */
	float glint;                 /* a light that goes over the digits: its cell from their left, or -1 */
	uint32_t egg_t;
	bool night;
} scene;

enum { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER };
enum { WX_CLEAR, WX_CLOUD, WX_RAIN, WX_STORM, WX_SNOW, WX_FOG, WX_RAINBOW };
enum { DAY_NONE, DAY_NEWYEAR, DAY_XMAS, DAY_JUNINA, DAY_HALLOWEEN, DAY_EASTER, DAY_BIRTHDAY, DAY_DOG, DAY_CITY, DAY_FRIEND };
enum { SKY_AURORA = 1, SKY_COMET = 2, SKY_BLOOD = 4, SKY_SHINY = 8, SKY_BALLOON = 16, SKY_METEORS = 32, SKY_BONECLOUD = 64 };
enum { HAT_NONE, HAT_SANTA, HAT_STRAW, HAT_PARTY, HAT_CROWN, HAT_SHADES };

/* ---- colors -------------------------------------------------------------- */

static inline rgb of(uint32_t c)
{
	return (rgb){ (int)(c >> 16 & 255), (int)(c >> 8 & 255), (int)(c & 255) };
}

static inline rgb mix(rgb a, rgb b, float t)
{
	if (t <= 0) return a;
	if (t >= 1) return b;
	return (rgb){ a.r + (int)lroundf((float)(b.r - a.r) * t), a.g + (int)lroundf((float)(b.g - a.g) * t), a.b + (int)lroundf((float)(b.b - a.b) * t) };
}

/* A sprite's color in the hour's light */
static inline rgb lit(rgb c, rgb light)
{
	return (rgb){ c.r * light.r / 255, c.g * light.g / 255, c.b * light.b / 255 };
}

/* How bright a color is to the eye, 0 to 1 (WCAG's relative luminance) */
static inline float bright(rgb c)
{
	return .2126f * powf((float)c.r / 255, 2.2f) + .7152f * powf((float)c.g / 255, 2.2f) + .0722f * powf((float)c.b / 255, 2.2f);
}

static inline uint32_t pack(rgb c)
{
	return 0xFF000000u | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | (uint32_t)c.b;
}

static inline void put(scene *s, int x, int y, rgb c)
{
	if (x >= 0 && y >= 0 && x < s->w && y < s->h) s->px[y * s->w + x] = pack(c);
}

static inline rgb at(const scene *s, int x, int y)
{
	return of(s->px[y * s->w + x]);
}

static inline void over(scene *s, int x, int y, rgb c, float a)
{
	if (x >= 0 && y >= 0 && x < s->w && y < s->h) put(s, x, y, mix(at(s, x, y), c, a));
}

/* ---- chance that is the same each time ----------------------------------- */

static inline uint32_t roll(uint32_t x, uint32_t seed)
{
	x ^= seed * 0x9E3779B1u;
	x ^= x >> 15;
	x *= 0x85EBCA77u;
	x ^= x >> 13;
	x *= 0xC2B2AE3Du;
	return x ^ x >> 16;
}

static inline float part(uint32_t x, uint32_t seed)
{
	return (float)(roll(x, seed) & 0xFFFF) / 65535.0f;
}

/* A line of hills: heights every `step` cells, smooth between them */
static inline float ridge(float x, float step, uint32_t seed)
{
	float k = floorf(x / step), t = x / step - k;

	t = t * t * (3 - 2 * t);
	return part((uint32_t)(int)k + 1000u, seed) * (1 - t) + part((uint32_t)(int)k + 1001u, seed) * t;
}

/* The order a 4 x 4 of cells turns from one color to the next: a gradient
 * in pixel art is two colors woven, never a blur */
static inline float weave(int x, int y)
{
	static const unsigned char B[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

	return ((float)B[y & 3][x & 3] + .5f) / 16;
}

static inline bool letter(char l, rgb *c)
{
	for (size_t k = 0; k < sizeof PIXEL_PALETTE / sizeof *PIXEL_PALETTE; k++)
		if (PIXEL_PALETTE[k].letter == l && PIXEL_PALETTE[k].rgb >= 0) {
			*c = of((uint32_t)PIXEL_PALETTE[k].rgb);
			return true;
		}
	return false;
}

static inline void sprite(scene *s, const char *const *rows, int w, int h, int x0, int y0, float a)
{
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			rgb c;

			if (letter(rows[y][x], &c)) over(s, x0 + x, y0 + y, lit(c, s->light), a);
		}
}

static inline float grass_top(int x, int w, int h)
{
	/* A rise at the left, where Zyper is, and down to the right */
	return (float)h * .905f - 3 * cosf(((float)x / (float)w - .27f) * 4.2f);
}

/* The land and what stands on it, by the place (src/clockplace.c) */
void clockplace_draw(scene *s);
float clockplace_hill(int x, int h);
/* One of the meadow's fireflies: where, and how bright */
void clockplace_firefly(const scene *s, int i, int *x, int *y, float *glow);
#define FIREFLIES 9

/* The sky's own color at a cell, and where a digit's middle is: 0 and 1 the hour's, 2 the colon, 3 and 4
 * the minute's; -1 for an hour's first digit that is not there */
rgb clockscene_sky_cell(const scene *s, int x, int y);
int clockscene_digit_x(const scene *s, int i);
int clockscene_digit_y(const scene *s);
#define DIGITS_H 34

/* The season, the weather and the day (src/clockmore.c): what they are now, then what they draw, from
 * the back of the picture to its front */
void clockmore_setup(scene *s);
void clockmore_sky(scene *s);
void clockmore_back(scene *s);
void clockmore_far(scene *s);
void clockmore_land(scene *s);
void clockmore_front(scene *s);
long clockmore_days(const struct tm *tm);
bool clockmore_night(const struct tm *tm);
/* Which thing he gets up to, as clockscene_egg, and whether a minute of its own is on */
int clockzyper_pick(const clockscene_now *now, const scene *s, uint32_t *t);
bool clockzyper_has_flies(int egg);
/* His friend and his friend's car (src/clockfriend.c): a frame of src/clockfriend.h, his middle at `cx`, his
 * paws on row `foot`, the ground under him darker by `shade`; the car's middle at `cx`, its wheels on row
 * `foot`, `gone` the cells it has come, for their turn, `lamp` how far its lamp is on, 0 to 1 */
void clockfriend_him(scene *s, int frame, int cx, int foot, bool left, float shade);
void clockfriend_car(scene *s, int cx, int foot, float gone, float lamp);
int clockscene_bonecloud_x(const scene *s);

/* Zyper, and what he is up to (src/clockzyper.c): what is behind the digits,
 * after the land, where he says how far each digit is lifted */
void clockzyper_draw(scene *s);

#endif
