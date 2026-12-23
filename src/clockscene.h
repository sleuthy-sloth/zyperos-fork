/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLOCKSCENE_H
#define ZYPEROS_CLOCKSCENE_H

/* The clock screensaver's picture (DESIGN.md 11.37): the time in large
 * digits over a place that keeps the same hour. The sky goes through the
 * day's colors, the sun and the moon cross it, the moon in the phase it has
 * tonight; clouds and birds pass by day, stars, fireflies and a shooting
 * star by night, when the cabin's window is lit and Zyper sleeps. The place
 * has the season of its half of the world, weather of its own, and the days
 * and the minutes that are not as the others (src/clockmore.c).
 *
 * Pixel art on cells, one pixel of `px` each, for whoever shows it to scale
 * by a whole number of the panel's. Its sprites and its colors are
 * design/pixel/'s (src/clockart.h, by make design); the rest is drawn here
 * by rule, so it fills any width. No SDL, no clock of its own and nothing
 * asked of a network: the same date, time, place and `ms` are the same
 * picture, cell for cell (tools/clockscene-check.c). */
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "clockrules.h"

/* About how many cells high it is: the scale is the whole number of panel
 * pixels nearest to that */
#define CLOCKSCENE_ROWS 120
#define CLOCKSCENE_MOST 480     /* cells a side, at most */

typedef struct {
	struct tm tm;           /* the time to tell */
	bool h24;               /* ...in 24 hours, or 12 */
	bool south;             /* the player is in the southern half of the world (src/hemisphere.h): the
	                         * place is Maringa in Parana, where Zyper is from, under the south's moon
	                         * and the Cross; else a mountain valley */
	uint32_t ms;            /* any clock that only goes up, for what moves */
	uint16_t sub;           /* how far into the second the time is, ms: what a minute of its own does (12:34)
	                         * begins on the wall's second, not on `ms` */
} clockscene_now;

/* `px` is w * h of 0xFFRRGGBB */
void clockscene_draw(uint32_t *px, int w, int h, const clockscene_now *now);

/* Now and then Zyper is up to something: one of CLOCKSCENE_EGGS things, once
 * every turn of CLOCKSCENE_TURN_MS, from CLOCKSCENE_EGG_AT into it. Which ones
 * take turns is the hour's, the place's, the season's, the weather's and the
 * day's, and all of those play before one comes again. Two of them are a
 * minute's own (12:34, 11:11): those begin CLOCKSCENE_OWN_AT into that minute
 * of the wall's clock, whatever the turn. The list, each one's length and
 * the pace are design/pixel/clock-scenes.txt's (src/clockrules.h and
 * src/clockart.h, by make design). */
/* Which one is on then, or -1; `t` how far into it, ms */
int clockscene_egg(const clockscene_now *now, uint32_t *t);
/* How long one of them is, ms */
uint32_t clockscene_egg_ms(int egg);

/* How long the picture holds then: a frame each this many ms, more often
 * while he is up to something */
uint32_t clockscene_frame_ms(const clockscene_now *now);


/* The row under the digits, for the day in words, and its ink over the sky
 * there: 0xRRGGBB */
int clockscene_words_row(int h);
uint32_t clockscene_words_ink(const clockscene_now *now);

/* The moon's age that day, 0 new to 0.5 full to 1 */
float clockscene_moon(const struct tm *tm);

#endif
