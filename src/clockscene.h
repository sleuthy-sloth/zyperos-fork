/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLOCKSCENE_H
#define ZYPEROS_CLOCKSCENE_H

/* The clock screensaver's picture (DESIGN.md 11.37): the time in large
 * digits over a place that keeps the same hour. The sky goes through the
 * day's colors, the sun and the moon cross it, the moon in the phase it has
 * tonight; clouds and birds pass by day, stars, fireflies and a shooting
 * star by night, when the cabin's window is lit and Zyper sleeps.
 *
 * Pixel art on cells, one pixel of `px` each, for whoever shows it to scale
 * by a whole number of the panel's. Its sprites and its colors are
 * design/pixel/'s (src/clockart.h, by make design); the rest is drawn here
 * by rule, so it fills any width. No SDL and no clock of its own: the same
 * time and the same `ms` are the same picture, cell for cell
 * (tools/clockscene-check.c). */
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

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
} clockscene_now;

/* `px` is w * h of 0xFFRRGGBB */
void clockscene_draw(uint32_t *px, int w, int h, const clockscene_now *now);

/* Now and then Zyper is up to something: one of CLOCKSCENE_EGGS_DAY while he
 * is up, of CLOCKSCENE_EGGS_NIGHT while he sleeps, once every turn of
 * CLOCKSCENE_TURN_MS, from CLOCKSCENE_EGG_AT into it, and all of them before
 * one comes again. */
#define CLOCKSCENE_TURN_MS    90000u
#define CLOCKSCENE_EGG_AT     14000u
#define CLOCKSCENE_EGGS_DAY   6
#define CLOCKSCENE_EGGS_NIGHT 4
/* Which one is on at `ms` for that time, or -1; `t` how far into it, ms */
int clockscene_egg(const struct tm *tm, uint32_t ms, uint32_t *t);

/* How long the picture at `ms` holds: a frame each this many ms, more often
 * while he runs or flies */
uint32_t clockscene_frame_ms(const struct tm *tm, uint32_t ms);

/* The row under the digits, for the day in words, and its ink over the sky
 * there: 0xRRGGBB */
int clockscene_words_row(int h);
uint32_t clockscene_words_ink(const struct tm *tm);

/* The moon's age that day, 0 new to 0.5 full to 1 */
float clockscene_moon(const struct tm *tm);

#endif
