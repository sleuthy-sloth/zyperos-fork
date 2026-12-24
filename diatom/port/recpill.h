/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/recpill.h, which is where it is changed. Copy it
 * back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
/* The pill over a game that is being recorded (DESIGN.md 11.61), as pixels:
 * a dot that blinks, how long it is so far, and for its first moments how to
 * stop it, the words and the handheld's own buttons. Drawn by Diatom, at the
 * top right of the screen, over the game and never in the recording; and by
 * the launcher for its shots.
 *
 * As the level bar (src/osdbar.h) and On-Screen Stats (src/hud.h) are, and
 * for their reason: Diatom's overlay has no font. Its digits are the stats'
 * own (src/hudglyphs.h). The words are a picture the launcher makes in the
 * language that is on (src/record.h), laid in here at the panel's scale, so
 * they open and close as one with the pill.
 *
 * The geometry is in design units, the launcher's 1024x768 drawing space;
 * `scale` is output pixels per unit.
 *
 * Under either license above, as src/osdbar.c: ZyperOS is under GPL-3.0-only
 * and Diatom, which carries a copy of these files in its port/, is MPL. Plain
 * C, no allocation, nothing but libm. */
#ifndef ZYPEROS_RECPILL_H
#define ZYPEROS_RECPILL_H

#include <stdbool.h>
#include <stdint.h>

#include "design.h"

/* The words' picture, at most, in its own pixels: a pixel a unit */
#define RECPILL_WORDS_W DS_REC_WORDS
#define RECPILL_WORDS_H DS_REC_PILL

/* What it shows at a moment */
typedef struct {
	uint32_t secs;       /* the time: 0:00, 1:23, 1:02:03 */
	bool     lit;        /* the dot */
	bool     hidden;     /* a private screen: a padlock in the dot's place, still */
	float    open;       /* how much of the words' width is there, 0 to 1 */
} recpill_look;

/* `ms` into the recording: the words whole for **hold-rec-words**, then
 * closing in **quick**; the dot by **rec-blink**; not `hidden` */
void recpill_at(uint32_t ms, recpill_look *l);
/* Other words after those, `from` ms into it: they open in **quick**, are
 * whole as long as the first and close as they do. After recpill_at. */
void recpill_again(uint32_t ms, uint32_t from, recpill_look *l);
/* How long until the words are another width: 0 while they move, -1 for never */
int recpill_words_wait(uint32_t ms, uint32_t from);

/* Its size in pixels with words `ww` wide (0 for none yet) */
void recpill_size(float scale, const recpill_look *l, int ww, int *w, int *h);
/* Where its top left goes on a surface `sw` pixels wide. The right edge
 * stays as the words close. Under `under` (the bottom of On-Screen Stats, in
 * pixels, where they are in that corner; 0 for not), and beside the
 * low-battery disc while that is up (`disc`). */
void recpill_place(float scale, int w, int sw, int under, bool disc, int *x, int *y);
/* Into px, w x h from recpill_size, `stride` pixels a row: 0xAARRGGBB,
 * straight alpha. `words` is ww x wh pixels, BGRA with straight alpha, NULL
 * for none. `t` is the theme's colors. */
void recpill_render(uint32_t *px, int w, int h, int stride, float scale, const recpill_look *l,
                    const uint8_t *words, int ww, int wh, const ds_theme *t);

#endif
