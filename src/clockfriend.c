/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's friend on the clock screensaver, and his car: their cells, put on
 * the picture. See src/clockscene_in.h.
 *
 * He is Shurastey, a golden retriever, and what he looks like is
 * design/tools/shurasteydef.py's alone: design/tools/genclockfriend.py asks it
 * for the poses his visit needs and writes src/clockfriend.h. What he does
 * here is in src/clockzyper.c, with all that Zyper gets up to. */
#include "clockscene_in.h"

#include "clockfriend.h"
#include "zyper.h"

/* The light on him and his car: the hour's, and never as far as the land, as on Zyper */
static rgb light_of(const scene *s)
{
	return mix(s->light, (rgb){ 255, 255, 255 }, s->night ? .22f : .4f);
}

static rgb ink(int color)
{
	const int c = FRIEND_RGB[color];

	return of(c == FRIEND_INK ? zy_rgb[ZY_INK] : c == FRIEND_TONGUE ? zy_rgb[ZY_TONGUE] : c == FRIEND_OUT ? zy_rgb[ZY_OUT] : c == FRIEND_SHINE ? zy_rgb[ZY_SHINE] : (uint32_t)c);
}

/* A frame's runs onto the picture: its grid `cols` wide, that grid's left at x0 and its top at y0, turned to
 * face left when `left` */
static void runs(scene *s, int frame, int cols, int x0, int y0, bool left)
{
	const unsigned char *r = FRIEND_RUNS + FRIEND_FRAME[frame].at;
	const rgb light = light_of(s);

	for (int y = 0; y < FRIEND_FRAME[frame].h; y++) {
		int x = FRIEND_FRAME[frame].x;

		for (int n = *r++; n > 0; n--, r += 2) {
			if (r[1]) {
				const rgb c = lit(ink(r[1]), light);

				for (int k = 0; k < r[0]; k++) put(s, x0 + (left ? cols - 1 - (x + k) : x + k), y0 + FRIEND_FRAME[frame].y + y, c);
			}
			x += r[0];
		}
	}
}

void clockfriend_him(scene *s, int frame, int cx, int foot, bool left, float shade)
{
	/* What he stands on is darker under him */
	for (int dx = -19; shade > 0 && dx <= 19; dx++)
		for (int y = 0; y < 2; y++)
			if (abs(dx) + y * 5 <= 19) over(s, cx + dx, foot - 1 + y, (rgb){ 0, 0, 0 }, shade);
	runs(s, frame, FRIEND_COLS, cx - FRIEND_COLS / 2, foot - (FRIEND_ROWS - 1), left);
}

void clockfriend_car(scene *s, int cx, int foot, float gone, float lamp)
{
	for (int dx = -44; dx <= 44; dx++)
		for (int y = 0; y < 2; y++) over(s, cx + dx, foot - 1 + y, (rgb){ 0, 0, 0 }, abs(dx) > 40 ? .1f : .2f);
	/* Its nose is to the left here: it comes in from the right. Its wheels turn with the ground it covers */
	runs(s, FRIEND_CAR + ((int)(fabsf(gone) / 4) & 1), FRIEND_CAR_COLS, cx - FRIEND_CAR_COLS / 2, foot - (FRIEND_CAR_ROWS - 1), true);
	if (lamp > 0) {
		/* By night its lamp is on while it goes, and lights the grass before it */
		const int lx = cx - FRIEND_LAMP_X, ly = foot - FRIEND_LAMP_UP;

		for (int d = 2; d < 44; d++)
			for (int y = -1 - d / 5; y <= 2 + d / 3; y++)
				if (weave(lx - d, ly + y) < .6f) over(s, lx - d, ly + y, INK(LAMP_BEAM), .3f * lamp * (1 - (float)d / 44));
		for (int y = -1; y <= 1; y++)
			for (int k = 0; k <= 2; k++) over(s, lx - k, ly + y, INK(LAMP_LIT), lamp);
	}
}
